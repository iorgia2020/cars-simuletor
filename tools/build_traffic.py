"""Prepares the cars that stand and drive on the streets, in four steps of detail, with light baked into every corner.
The models are real cars from CARLA (CC BY 4.0) and a Tesla Model 3 by Ameer Studio (CC BY 4.0), see CREDITS.txt.
usage: build_traffic.py <folder with .car files> <folder with their pictures> [names]
writes game/data/props/traffic.gcm, traffic.bin and game/data/textures/car_*.dds"""
import concurrent.futures
import ctypes
import glob
import json
import multiprocessing
import os
import struct
import subprocess
import sys
import tempfile
import zlib

import meshoptimizer as mo
import numpy as np
from scipy.spatial import cKDTree
from PIL import Image

# the package does not tell Python the types of this function
_simplify = mo.simplifier.lib.meshopt_simplifyWithAttributes
_simplify.argtypes = [ctypes.POINTER(ctypes.c_uint)] * 2 + [ctypes.c_size_t, ctypes.POINTER(ctypes.c_float), ctypes.c_size_t, ctypes.c_size_t, ctypes.POINTER(ctypes.c_float),
                                                            ctypes.c_size_t, ctypes.POINTER(ctypes.c_float), ctypes.c_size_t, ctypes.POINTER(ctypes.c_ubyte), ctypes.c_size_t,
                                                            ctypes.c_float, ctypes.c_uint, ctypes.POINTER(ctypes.c_float)]
_simplify.restype = ctypes.c_size_t

ROOT = os.path.normpath(os.path.join(os.path.dirname(os.path.abspath(__file__)), '..'))
sys.path.insert(0, os.path.join(ROOT, 'tools'))
import raytrace  # noqa: E402
import traffic_cabin  # noqa: E402
import traffic_lids  # noqa: E402
import traffic_repair  # noqa: E402
from build_props import VERTEX, octahedral  # noqa: E402

# name in the files, name, how often it is seen in Greek streets
CARS = [('c3', 'Citroen C3', 10), ('micra', 'Nissan Micra', 10), ('leon', 'Seat Leon', 9), ('a2', 'Audi A2', 4), ('gran', 'BMW 2 Series Gran Tourer', 6), ('minis', 'Mini Cooper S', 3),
        ('mini21', 'Mini Cooper S 2021', 3), ('niro', 'Kia Niro', 5), ('prius', 'Toyota Prius', 5), ('tt', 'Audi TT', 2), ('beetle', 'VW New Beetle', 2), ('ccc', 'Mercedes C-Class Coupe', 4),
        ('mercc', 'Mercedes Coupe', 4), ('etron', 'Audi e-tron', 2), ('tesla', 'Tesla Model 3', 3), ('patrol', 'Nissan Patrol', 3), ('wrangler', 'Jeep Wrangler', 2)]
# some models are larger or smaller than the real car: factor that gives the published wheelbase
SIZE = {'c3': 0.917, 'micra': 0.984, 'leon': 0.951, 'a2': 0.960, 'gran': 0.9475, 'minis': 0.993, 'mini21': 0.829, 'niro': 0.978, 'prius': 0.958, 'tt': 0.934, 'ccc': 1.003, 'mercc': 0.839, 'etron': 1.010,
        'patrol': 1.046, 'wrangler': 1.028}
# wheels that are only a black disc in the source are replaced by those of another car
WHEELS = {'wrangler': 'patrol', 'minis': 'mini21', 'c3': 'micra', 'beetle': 'micra', 'a2': 'micra', 'mercc': 'gran', 'prius': 'gran'}
# cars whose panes have two sheets
DOUBLE = ('ccc', 'etron', 'niro', 'mini21', 'tesla')
CAPS = {'c3': 'badge_citroen', 'a2': 'badge_audi', 'beetle': 'badge_vw', 'minis': None}  # signs on their hubs, None: the wheels are of the same maker
# kinds, must match shaders/prop.hlsl
PAINT, SOLID, TEXTURED, GLASS, LENS, PLATE, LAMP = range(7)
# colour (linear), roughness, metal
PLAIN = {'black': ((0.017, 0.017, 0.018), 0.62, 0), 'dark': ((0.030, 0.031, 0.033), 0.55, 0), 'chrome': ((0.62, 0.63, 0.64), 0.10, 1), 'rim': ((0.42, 0.43, 0.45), 0.28, 1), 'tire': ((0.018, 0.018, 0.019), 0.86, 0),
         'in1': ((0.032, 0.032, 0.034), 0.78, 0), 'in3': ((0.045, 0.044, 0.043), 0.72, 0), 'carpet': ((0.022, 0.022, 0.023), 0.95, 0), 'headliner': ((0.16, 0.16, 0.165), 0.95, 0), 'mirror': ((0.80, 0.81, 0.82), 0.03, 1),
         'screen': ((0.006, 0.006, 0.007), 0.10, 0), 'trim': ((0.022, 0.022, 0.024), 0.40, 0), 'caliper': ((0.30, 0.30, 0.31), 0.45, 1), 'disc': ((0.30, 0.30, 0.31), 0.35, 1), 'amber': ((0.62, 0.20, 0.015), 0.15, 0),
         'white': ((0.72, 0.72, 0.72), 0.30, 0)}


def load(path, size):
    b = open(path, 'rb').read()
    a, _, c = struct.unpack('<III', b[:12])
    h, raw = json.loads(b[12:12 + a]), zlib.decompress(b[12 + a:12 + a + c])
    parts = []
    for group, material, nv, ni, o, *_ in h['parts']:
        p = np.frombuffer(raw, '<f4', nv * 3, o).reshape(-1, 3).astype(float) * size
        n = np.frombuffer(raw, '<f4', nv * 3, o + nv * 12).reshape(-1, 3).astype(float)
        uv = np.frombuffer(raw, '<f4', nv * 2, o + nv * 24).reshape(-1, 2).astype(float)
        t = np.frombuffer(raw, '<u4', ni, o + nv * 32).reshape(-1, 3).astype(np.int64)[:, ::-1]
        parts.append((group, material, p, n, uv, t))
    h['wheel'] = [[x * size for x in w] for w in h['wheel']]
    if h['name'] == 'gran':  # the model is 12 cm wider than the car, see traffic_repair.mend
        h['wheel'] = [[w[0] * 0.915, *w[1:]] for w in h['wheel']]
        h['eye'] = [h['eye'][0] * 0.935, *h['eye'][1:]]
    h['wr'] *= size
    if 'steer' in h:
        h['steer']['c'] = [x * size for x in h['steer']['c']]
    return h, parts


class Materials:
    def __init__(self):
        self.list, self.number, self.pictures = [], {}, set()

    def get(self, car, group, name, h):
        key = (car if name.startswith('tx_') or name == 'paint' or (name == 'glass' and car in DOUBLE) else '', group[:6] if group.startswith('lamp') else '', name)
        if key in self.number:
            return self.number[key]
        lamp = 1 if group.startswith('lamp_f') else 2 if group.startswith('lamp_r') else 0
        if name in ('paint', 'paint2'):
            m = (PAINT, 0, ('', '', ''), (1, 1, 1), 0.16, 0)
            if h.get('mask'):
                m = (PAINT, 0, (h['mask'], '', ''), (1, 1, 1), 0.16, 0)
        elif 'Lights_Normal' in name:  # had only a picture of its bumps
            m = (LAMP, lamp, ('', '', ''), (0.55, 0.56, 0.58), 0.10, 0.7)
        elif name.startswith('tx_'):
            t = h['mats'].get(name, {})
            m = (LAMP if lamp else TEXTURED, lamp, (t.get('a', ''), t.get('n', ''), t.get('o', '')), (1, 1, 1) if t.get('a') else (0.10, 0.10, 0.105), 0.12 if lamp else 0.42, 0.75 if 'heel' in name and not t.get('o') else 0)
        elif name == 'cabin_signs':
            m = (TEXTURED, 3, ('cabin_signs', '', ''), (1, 1, 1), 0.34, 0)
        elif name.startswith('c:'):  # colour, roughness, metal of a part of traffic_cabin.py
            c, rough, metal = name[2:].split(':')
            m = (SOLID, 0, ('', '', ''), [((int(c[k:k + 2], 16) / 255 + 0.055) / 1.055) ** 2.4 for k in (0, 2, 4)], int(rough) / 100, float(metal))
        elif name == 'glass':
            m = (GLASS, 0, ('', '', ''), (0.86, 0.88, 0.87) if car in DOUBLE else (0.72, 0.76, 0.74), 0.03, 0)
        elif name in ('lens', 'lens_r'):
            m = (LENS, 0, ('', '', ''), (0.90, 0.92, 0.92) if name == 'lens' else (0.45, 0.02, 0.02), 0.03, 0)
        elif name in ('led_f', 'led_r'):
            m = (LAMP, 1 if name == 'led_f' else 2, ('', '', ''), (0.60, 0.62, 0.65) if name == 'led_f' else (0.30, 0.012, 0.012), 0.12, 0)
        elif name == 'plate':
            m = (PLATE, 0, ('', '', ''), (0.8, 0.8, 0.8), 0.35, 0)
        else:
            c, r, metal = PLAIN.get(name, PLAIN['black'])
            m = (SOLID, 0, ('', '', ''), c, r, metal)
        self.pictures.update(x for x in m[2] if x)
        self.number[key] = len(self.list)
        self.list.append(m)
        return len(self.list) - 1


def assemble(car, h, parts, materials, wanted, donor=None, fine=False):
    """All parts in one mesh: position, normal, uv, material, wheel (0 body, 1 front left, 2 front right, 3 rear left, 4 rear right, 5 steering wheel)"""
    if donor:
        other, dh, dp = donor
        grow = h['wr'] / dh['wr']
        parts = [p + (car, h) for p in parts if not p[0].startswith(('wheel', 'tire'))]
        parts += [(g, m, p * [1, grow, grow], n, uv, t, other, dh) for g, m, p, n, uv, t in dp if g.startswith(('wheel', 'tire'))]
        if CAPS.get(car, 0) is not None:  # the sign of the other maker goes under a cap
            for g in ('wheel_f', 'wheel_r'):
                q = np.vstack([p[t] for g2, m, p, n, uv, t in dp if g2 == g]).astype(np.float32)
                box, link, order = raytrace.build_bvh(q)
                hub = 1 - min(raytrace.nearest(box, link, q[order], np.array([1, y, z], np.float32), np.array([-1, 0, 0], np.float32))[0] for y, z in ((0.004, 0.003), (0.02, 0.003), (-0.004, 0.02), (-0.02, -0.004)))
                parts += [(g,) + x[1:] + (car, h) for x in traffic_cabin.cap(hub, 0.046 if other == 'patrol' else 0.034, CAPS.get(car, ''))]
    else:
        parts = [p + (car, h) for p in parts]
    P, N, U, M, W, T, at = [], [], [], [], [], [], 0

    def put(p, n, uv, t, m, w, wheel=None, mirror=False):
        nonlocal at
        if mirror:
            p, n, t = p * [-1, 1, 1], n * [-1, 1, 1], t[:, ::-1]
        if wheel is not None:
            p = p + wheel
        P.append(p), N.append(n), U.append(uv), M.append(np.full(len(p), m)), W.append(np.full(len(p), w)), T.append(t + at)
        at += len(p)
    for group, name, p, n, uv, t, owner, head in parts:
        if not len(t) or group.startswith('cal'):
            continue
        n = n / np.maximum(np.linalg.norm(n, axis=1, keepdims=True), 1e-9)
        # not more triangles than one can see from two metres away
        allowed = min(wanted, 0.00022) if name.startswith(('c:', 'cabin')) else wanted
        if wanted and name != 'cabin_signs' and name != 'plate':
            v = np.c_[p, n, uv].astype(np.float32)
            v, back = np.unique(v, axis=0, return_inverse=True)
            t = back.reshape(-1)[t]
            out = np.zeros(t.size, np.uint32)
            err = np.zeros(1, np.float32)
            scale = float(mo.simplify_scale(v[:, :3].copy()))
            k = mo.simplify_with_attributes(out, t.reshape(-1).astype(np.uint32), v[:, :3].copy(), v[:, 3:].copy(), np.array([0.25, 0.25, 0.25, 0.2, 0.2], np.float32), target_index_count=int(t.size * 0.25) // 3 * 3, target_error=allowed / max(scale, 1e-6), result_error=err)
            t = out[:k].reshape(-1, 3).astype(np.int64)
            used, back = np.unique(t, return_inverse=True)
            t, p, n, uv = back.reshape(-1, 3), v[used, :3].astype(float), v[used, 3:6].astype(float), v[used, 6:8].astype(float)
        if fine and name == 'paint' and not group.startswith('wheel'):
            p, n, uv, t = traffic_repair.rounder(p, n, uv, t)
        m = materials.get(owner, group, name, head)
        if group.startswith('wheel') or group.startswith('tire'):
            e = 1 if group.split('_')[1][0] == 'r' else 0
            c = np.array(h['wheel'][e], float)
            put(p, n, uv, t, m, 2 + 2 * e, c)
            put(p, n, uv, t, m, 1 + 2 * e, c * [-1, 1, 1], True)
        elif group in traffic_lids.LIDS or group == 'keep':
            put(p, n, uv, t, m, traffic_lids.LIDS.get(group, traffic_lids.KEEP))
        elif group == 'steer':
            c = np.array(h['steer']['c'], float)
            put(p, n, uv, t, m, 5, c)
        else:
            put(p, n, uv, t, m, 0)
    return [np.concatenate(x) for x in (P, N, U, M, W)] + [np.vstack(T)]


def shade(mesh, kinds, rays):
    """How much of the sky every corner sees; the car stands on the ground"""
    P, N, U, M, W, T = mesh
    clear = np.where(np.isin(kinds[M[T[:, 0]]], (GLASS, LENS)), 0.72, 0.0).astype(np.float32)
    tri = P[T].astype(np.float32)
    box, link, order = raytrace.build_bvh(tri)
    q = np.round(np.c_[P * 500, N * 6]).astype(np.int64)
    _, first, back = np.unique(q, axis=0, return_index=True, return_inverse=True)
    dirs = raytrace.cosine_directions(rays)
    lo, hi = P.min(0), P.max(0)
    rect = np.array([lo[0], hi[0], lo[2], hi[2]], np.float32)
    vis = raytrace.sky_visibility(box, link, tri[order], clear[order], (P[first] + N[first] * np.where(kinds[M[first]] == PAINT, 0.020, 0.003)[:, None]).astype(np.float32), N[first].astype(np.float32), dirs, 0.0, rect)
    vis = np.asarray(vis)
    vis = vis[:, 0] if vis.ndim > 1 else vis
    return np.clip(vis[back.reshape(-1)], 0, 1)


def pack(mesh, light, first_material, light_open):
    P, N, U, M, W, T = mesh
    v = np.zeros(len(P), VERTEX)
    v['p'], v['n'], v['uv'] = np.round(P * 4096) / 4096, octahedral(N), np.round(U * 4096) / 4096  # short numbers pack better
    v['c'][:, 0] = np.round(np.sqrt(light) * 255)
    v['c'][:, 1] = np.round(np.sqrt(light_open) * 255)  # with everything open
    v['c'][:, 1] = np.maximum(v['c'][:, 1], v['c'][:, 0] * 0.6)
    v['c'][:, 3] = W
    v['uv2'][:, 0] = first_material + M
    u, back = np.unique(v, return_inverse=True)
    t = back.reshape(-1)[T]
    t = t[(t[:, 0] != t[:, 1]) & (t[:, 1] != t[:, 2]) & (t[:, 0] != t[:, 2])]
    t = mo_order(t, len(u))
    return u, t


def mo_order(t, n):
    out = np.zeros(t.size, np.uint32)
    mo.optimize_vertex_cache(out, t.reshape(-1).astype(np.uint32), vertex_count=n)
    return out.reshape(-1, 3)


def scattered(p, t, many, seed=5):
    """Points on the triangles, evenly by area: place, triangle, weights of the corners"""
    r = np.random.default_rng(seed)
    area = np.linalg.norm(np.cross(p[t[:, 1]] - p[t[:, 0]], p[t[:, 2]] - p[t[:, 0]]), axis=1)
    k = np.concatenate([np.arange(len(t)), r.choice(len(t), many, p=area / area.sum())])
    a, b = np.sqrt(r.random(len(k))), r.random(len(k))
    w = np.c_[1 - a, a * (1 - b), a * b]
    return np.einsum('ij,ijk->ik', w, p[t[k]]), k, w


def directions(n):  # from the packed form
    n = n.astype(float) / 32767
    z = 1 - np.abs(n).sum(1)
    f = np.maximum(-z, 0)
    d = np.c_[n - np.where(n >= 0, 1, -1) * f[:, None], z]
    return d / np.maximum(np.linalg.norm(d, axis=1, keepdims=True), 1e-9)


def coarser(v, t, wanted, kinds):
    """Fewer triangles for a car that is far away. The shape is made first; then every new triangle takes over the material that covers most of its place"""
    p = v['p'].astype(np.float32).copy()
    kind = kinds[(v['uv2'][:, 0] - 64).astype(int)]
    look = np.c_[np.where(kind == PAINT, 1, 0), np.where((kind == GLASS), 1, 0), v['c'][:, 0] / 255.0, v['c'][:, 3] > 0].astype(np.float32)
    out, err = np.zeros(t.size, np.uint32), np.zeros(1, np.float32)
    # corners in the same place belong together, whatever their normals are
    _, first, back = np.unique(np.round(p * 2000).astype(np.int64), axis=0, return_index=True, return_inverse=True)
    q = first[back.reshape(-1)][t]
    q = q[(q[:, 0] != q[:, 1]) & (q[:, 1] != q[:, 2]) & (q[:, 0] != q[:, 2])]
    index = q.reshape(-1).astype(np.uint32)
    whole = scattered(p.astype(float), t, 15000)[0]
    best = None
    for way in range(4):  # several ways; the one that leaves the smallest holes wins
        out = np.zeros(index.size, np.uint32)
        if way < 2:
            k = mo.simplify_with_attributes(out, index, p, look, np.array([0.3, 0.3, 0.05, 0.3], np.float32) * (1 - way), target_index_count=wanted * 3, target_error=1.0, result_error=err)
        else:
            k = mo.simplify_sloppy(out, index, p, target_index_count=int(wanted * (1, 1.7)[way - 2]) * 3, target_error=1.0, result_error=err)
        if k > wanted * 3 * 2.2 or k < wanted:
            continue
        far = cKDTree(scattered(p.astype(float), out[:k].reshape(-1, 3).astype(np.int64), 40000)[0]).query(whole)[0]
        worst = np.percentile(far, 98) * (1 + 0.15 * max(k / (wanted * 3) - 1, 0))
        if best is None or worst < best[0]:
            best = worst, out[:k]
    out, k = best[1], len(best[1])
    n = out[:k].reshape(-1, 3).astype(np.int64)
    # what covers the old surface: material and number of the wheel
    P = p.astype(float)
    old = np.cross(P[t[:, 1]] - P[t[:, 0]], P[t[:, 2]] - P[t[:, 0]])
    old /= np.maximum(np.linalg.norm(old, axis=1, keepdims=True), 1e-12)
    place, own, weight = scattered(P, t, 60000)
    tree = cKDTree(place)
    f = np.cross(P[n[:, 1]] - P[n[:, 0]], P[n[:, 2]] - P[n[:, 0]])
    face = f / np.maximum(np.linalg.norm(f, axis=1, keepdims=True), 1e-12)
    code = v['uv2'][:, 0].astype(int) * 256 + v['c'][:, 3]
    votes = {}
    grid = np.array([(a, b, 6 - a - b) for a in range(1, 6) for b in range(1, 6 - a)], float) / 6
    for w in grid:
        d, near = tree.query(np.einsum('j,ijk->ik', w, P[n]), 6)
        same = np.einsum('ijk,ik->ij', old[own[near]], face) > 0.35
        score = np.where(same, 1.0, 0.05) / (d + 0.004)
        best = near[np.arange(len(n)), score.argmax(1)]
        for i, c in enumerate(code[t[own[best], 0]]):
            votes.setdefault(i, []).append(c)
    chosen = np.array([max(set(votes[i]), key=votes[i].count) for i in range(len(n))])
    # corners: one for every place and material; colour and picture come from the nearest old place of that material
    corner = n.reshape(-1)
    pair, back = np.unique(np.c_[corner, np.repeat(chosen, 3)], axis=0, return_inverse=True)
    smooth = np.zeros((len(p), 3))
    for i in range(3):
        np.add.at(smooth, n[:, i], f)
    smooth /= np.maximum(np.linalg.norm(smooth, axis=1, keepdims=True), 1e-12)
    new = v[pair[:, 0]].copy()
    fine = directions(v['n'])
    for c in np.unique(chosen):
        have = np.nonzero(code[t[own, 0]] == c)[0]
        mine = np.nonzero(pair[:, 1] == c)[0]
        near = have[cKDTree(place[have]).query(P[pair[mine, 0]])[1]]
        tri, w = t[own[near]], weight[near]
        new['uv'][mine] = np.einsum('ij,ijk->ik', w, v['uv'][tri])
        new['c'][mine, 0] = np.einsum('ij,ij->i', w, v['c'][tri, 0].astype(float)).round()
        new['c'][mine, 1] = new['c'][mine, 0]
        new['c'][mine, 3], new['uv2'][mine, 0] = c % 256, c // 256
        d = np.einsum('ij,ijk->ik', w, fine[tri])
        s_ = smooth[pair[mine, 0]]
        close = np.einsum('ij,ij->i', d, s_) > 0.6  # keep the exact direction where the surface is still the same
        new['n'][mine] = octahedral(np.where(close[:, None], d / np.maximum(np.linalg.norm(d, axis=1, keepdims=True), 1e-9), s_))
    return new, back.reshape(-1, 3)


def lined(mesh, kinds, materials, car):
    """Painted metal that is seen only from the seats gets the grey lining of a cabin"""
    P, N, U, M, W, T = mesh
    paint = np.nonzero((kinds[M[T[:, 0]]] == PAINT) & (W[T[:, 0]] == 0))[0]
    out = traffic_repair.outside(P, T, paint)
    t = T[paint[~out]]
    if len(t):
        used, back = np.unique(t, return_inverse=True)
        T = T.copy()
        T[paint[~out]] = back.reshape(-1, 3) + len(P)
        m = materials.get('', '', 'c:525251:90:0', {})
        own = np.full(len(used), m)
        P, N, U, W, M = np.r_[P, P[used]], np.r_[N, N[used]], np.r_[U, U[used]], np.r_[W, W[used]], np.r_[M, own]
    return [P, N, U, M, W, T]


def furnish(car, parts, h):
    """New cabin for the cars that had none, screens for the others, doors and hood that open. Returns the parts, the head and the hinges"""
    eye = np.array(h['eye']) * SIZE.get(car, 1)
    if car in ('prius', 'mercc'):  # only on the streets
        return parts, h, None
    new_cabin = car in traffic_cabin.STYLE and not traffic_cabin.STYLE[car].get('doors')
    if new_cabin:
        parts = traffic_repair.without_cabin(car, parts, traffic_cabin.SEATS.get(car), traffic_cabin.colour(traffic_cabin.STYLE[car]['seat'][0], 72))
    parts = traffic_lids.split(car, parts)
    if car == 'tt':
        parts = traffic_lids.lamps_below(parts)
    parts = traffic_lids.clear_boot(car, traffic_lids.short_roof(car, traffic_lids.split_boot(car, parts)), eye)
    edges = {g: traffic_lids.outline(parts, g, [2, 1]) for g in ('door_l', 'door_r', 'rdoor_l', 'rdoor_r') if any(x[0] == g and x[1] == 'paint' for x in parts)}
    if new_cabin:
        new, place, axis = traffic_cabin.build(car, parts, eye, h['wheel'], h['wr'], edges)
        h = {**h, 'steer': {'c': list(place), 'ax': list(axis)}}
    else:
        new = traffic_cabin.screens(car, parts, eye, h['wheel'], h['wr'], edges)
    more, hinges = traffic_lids.finish(car, parts, eye, h['wheel'], h['wr'], parts + new)
    return parts + new + more, h, hinges


def model(source, car):
    """One car in all steps of detail: materials, what traffic.bin says about it, parts"""
    materials, last, sizes, about, parts_ = Materials(), None, [], None, []
    title, often = next(c[1:] for c in CARS if c[0] == car)
    for level in range(4):
        if level < 2:
            h, parts = load(os.path.join(source, car + ('.car' if level == 0 or car == 'gran' else '_lo.car')), SIZE.get(car, 1))
            parts = traffic_repair.mend(car, parts, level == 0)
            if level == 0:
                parts, h, hinges = furnish(car, parts, h)
                lid = tuple(hinges[k][i] for k in ('door', 'rdoor', 'hood') for i in (0, 1)) + tuple(hinges['trunk']) if hinges else (0,) * 10
            error = 0.0011 if level == 0 else 0.004
            donor = WHEELS.get(car)
            donor = donor and (donor,) + load(os.path.join(source, donor + ('.car' if level == 0 else '_lo.car')), SIZE.get(donor, 1))
            mesh = assemble(car, h, parts, materials, error, donor, level == 0)
            while level == 1 and len(mesh[5]) > 18000 and error < 0.05:
                error *= 1.6
                mesh = assemble(car, h, parts, materials, error, donor)
            kinds = np.array([m[0] for m in materials.list])
            if level == 0:  # what nobody can see goes
                eye = np.array(h['eye']) * SIZE.get(car, 1)
                T = mesh[5]
                glass = np.where(np.isin(kinds[mesh[3][T[:, 0]]], (GLASS, LENS)), 0.72, 0.0).astype(np.float32)
                look = traffic_repair.seen(mesh[0], T, glass, [eye + d for d in ([0, 0, 0], [0.12, -0.1, -0.2], [-0.05, 0.02, -0.1], [-2 * eye[0], 0, 0], [-eye[0], 0.02, 0.8], [-eye[0], 0, -0.3])])
                print('%-10s %6d of %6d triangles can be seen' % (car, look.sum(), len(T)))
                mesh[5] = T[look | (mesh[4][T[:, 0]] > 0)]  # lids and what they hide stay
                mesh = lined(mesh, kinds, materials, car)
                kinds = np.array([m[0] for m in materials.list])
            light = shade(mesh, kinds, 40 if level == 0 else 64)
            light_open = shade([traffic_lids.opened(mesh, hinges)] + mesh[1:], kinds, 40) if level == 0 and hinges else light
            light = np.where((mesh[4] > 0) & (mesh[4] < 5), np.maximum(light, 0.40), light)  # flat pictures of rims deep in the tyre
            if car == 'patrol':  # and that of the spare wheel on its door
                spare = (mesh[4] == 11) & (mesh[0][:, 2] > 2.25)
                light, light_open = np.where(spare, np.maximum(light, 0.45), light), np.where(spare, np.maximum(light_open, 0.45), light_open)
            if level == 0:
                lo, hi = mesh[0].min(0), mesh[0].max(0)
                w = h['wheel']
                turns = any(p[0] == 'steer' for p in parts)
                s = SIZE.get(car, 1)
                about = (title, often, w, h['wr'], lo, hi, [x * s for x in h['eye']], h['steer']['c'], h['steer']['ax'] if turns else (0, 0, 0), lid)
            v, t = pack(mesh, light, 64, light_open)
            last = v, t
        else:
            v, t = coarser(*last, (7000, 1500)[level - 2], kinds)
        clear = np.isin(kinds[(v['uv2'][:, 0] - 64).astype(int)], (GLASS, LENS))[t[:, 0]]
        for part, keep in (('', ~clear), ('_glass', clear)) if level < 2 else (('', np.ones(len(t), bool)),):
            q = t[keep]
            if not len(q):
                continue
            used, back = np.unique(q, return_inverse=True)
            vv, tt = v[used], back.reshape(-1, 3)
            parts_.append(('%s_%d%s' % (car, level, part), vv, tt, level, 1 if part else 0))
            sizes.append(len(tt))
    print('%-10s %s triangles' % (car, ' '.join('%6d' % s for s in sizes)), flush=True)
    return materials, about, parts_


def main():
    source, pictures = sys.argv[1:3]
    names = sys.argv[3:] or [c[0] for c in CARS]
    materials, records, vb, ib, nv, ni, cars = Materials(), [], [], [], 0, 0, []
    with concurrent.futures.ProcessPoolExecutor(3, multiprocessing.get_context('spawn')) as pool:
        for own, about, parts in pool.map(model, [source] * len(names), names):
            back = {v: k for k, v in own.number.items()}
            number = np.zeros(len(own.list) + 64, np.int64)
            for i, m in enumerate(own.list):  # the numbers of the materials in the common list
                if back[i] not in materials.number:
                    materials.number[back[i]] = len(materials.list)
                    materials.list.append(m)
                number[64 + i] = 64 + materials.number[back[i]]
            materials.pictures |= own.pictures
            cars.append(about)
            for name, vv, tt, level, glass in parts:
                vv['uv2'][:, 0] = number[vv['uv2'][:, 0].astype(int)]
                records.append(struct.pack('<48s48s4I3f3f4f', name.encode(), b'', ni, tt.size, nv, len(vv), *vv['p'].min(0), *vv['p'].max(0), len(cars) - 1, level, glass, 0))
                vb.append(vv.tobytes())
                ib.append(tt.reshape(-1).astype('<u4').tobytes())
                nv, ni = nv + len(vv), ni + tt.size
    out = os.path.join(ROOT, 'game', 'data', 'props')
    os.makedirs(out, exist_ok=True)
    with open(os.path.join(out, 'traffic.gcm'), 'wb') as f:
        f.write(struct.pack('<5I', 0x4D534347, 1, len(records), nv, ni) + b''.join(records) + b''.join(vb) + b''.join(ib))
    name = lambda s: ('car_' + s if s else '').encode()
    with open(os.path.join(out, 'traffic.bin'), 'wb') as f:
        f.write(struct.pack('<II', len(cars), len(materials.list)))
        for title, often, w, r, lo, hi, eye, centre, axis, _ in cars:
            f.write(struct.pack('<48sf3f3ff3f3f9f', title.encode(), often, *w[0], *w[1], r, *lo, *hi, *eye, *centre, *axis))
        for kind, lamp, tex, colour, rough, metal in materials.list:
            f.write(struct.pack('<II64s64s64s3fff', kind, lamp, name(tex[0]), name(tex[1]), name(tex[2]), *colour, rough, metal))
        for car in cars:  # doors and hood: how far out and where the hinge of the front doors stands, of the rear doors; height and place of that of the hood; the boot: height or how far out, place, angle, 1: hinges at the side
            f.write(struct.pack('<10f', *car[-1]))
    print('traffic.gcm %.1f MB, %d materials, %d pictures' % (os.path.getsize(os.path.join(out, 'traffic.gcm')) / 1e6, len(materials.list), len(materials.pictures)))
    tool = os.path.join(ROOT, 'out', 'texcomp')
    total = 0
    for x in sorted(materials.pictures):
        if x == 'cabin_signs':
            q = [os.path.join(tempfile.gettempdir(), 'cabin_signs.png')]
            traffic_cabin.picture(q[0])
        else:
            q = [p for p in glob.glob(os.path.join(pictures, '**', x + '.*'), recursive=True) if not p.endswith('.import')]
        if not q:
            print('no picture', x)
            continue
        target = os.path.join(ROOT, 'game', 'data', 'textures', 'car_' + x + '.dds')
        normal = x.endswith('_n') or '_n_' in x
        if not os.path.exists(target) or os.path.getmtime(target) < os.path.getmtime(q[0]):
            im = Image.open(q[0]).convert('RGB')  # the graphics card wants powers of two
            most = 512 if normal or 'orm' in x else 1024
            size = [min(2 ** int(np.ceil(np.log2(k))), most) for k in im.size]
            with tempfile.TemporaryDirectory() as folder:
                path = os.path.join(folder, 'picture.png')
                im.resize(size, Image.LANCZOS).save(path)
                r = subprocess.run([tool, path, target, 'normal' if normal else 'data' if 'orm' in x else 'mask' if x.endswith('_mask') else 'colour'], capture_output=True, text=True)
            if r.returncode:
                print(x, 'FAILED', r.stdout, r.stderr)
        total += os.path.getsize(target) if os.path.exists(target) else 0
    print('pictures %.1f MB' % (total / 1e6))


if __name__ == '__main__':
    main()
