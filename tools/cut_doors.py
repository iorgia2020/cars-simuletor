"""Gives the BMW M4 doors that open: cuts them out of car.gcm along the real gaps of the model, with the inner panel, the glass and a rim between both skins.
Run it after build_car.py; running it again changes nothing.
usage: cut_doors.py"""
import os
import re
import struct
import sys

import numpy as np
import shapely
from scipy.ndimage import gaussian_filter1d, median_filter

ROOT = os.path.normpath(os.path.join(os.path.dirname(os.path.abspath(__file__)), '..'))
sys.path.insert(0, os.path.join(ROOT, 'tools'))
import raytrace  # noqa: E402
FILE = os.path.join(ROOT, 'game', 'data', 'cars', 'bmw_m4_competition_2022', 'car.gcm')
MAT = {m: i for i, m in enumerate(re.findall(r'^CAR_MATERIAL\((\w+)\)', open(os.path.join(ROOT, 'shaders', 'carmaterials.inc')).read(), re.M))}
VERTEX = np.dtype([('p', '<f4', 3), ('n', '<i2', 2), ('c', 'u1', 4), ('a', '<f4', 2), ('b', '<f4', 2)])
# The gaps, measured in pictures of the depth: (z, y)
px = lambda q, s, z0=-0.95, y0=1.40: np.array([(z0 + a * s, y0 - b * s) for a, b in q])
OUTER = px([(183, 317), (160, 340), (136, 373), (127, 430), (123, 505), (126, 590), (132, 660), (139, 725), (146, 752), (300, 749), (450, 746), (650, 742), (750, 738), (830, 734), (890, 727), (940, 715), (969, 693),
            (990, 660), (1015, 610), (1035, 550), (1050, 490), (1062, 421), (1052, 355), (1040, 315), (1023, 265), (1000, 266), (425, 300), (425, 190), (385, 205), (300, 262), (215, 314)], 0.0015)
INNER = px([(225, 226), (277, 273), (240, 330), (200, 380), (166, 405), (163, 440), (175, 475), (200, 497), (225, 500), (420, 495), (620, 490), (660, 476), (690, 450), (720, 370), (725, 260), (742, 200), (285, 226)], 0.002)
ANCHOR = {'outer': (0, 8, 16, 24), 'inner': (0, 8, 11, 15)}  # corners of the rim that belong together: top front, bottom front, bottom rear, top rear


def octahedral(n):
    n = n / np.maximum(np.abs(n).sum(1, keepdims=True), 1e-9)
    s = np.where(n[:, :2] >= 0, 1.0, -1.0)
    return np.where(n[:, 2:3] < 0, (1 - np.abs(n[:, 1::-1])) * s, n[:, :2])


def floats(v):
    return np.concatenate([v['p'], v['n'].astype('f4'), v['c'].astype('f4'), v['a'], v['b']], 1).astype(float)


def packed(f):
    v = np.zeros(len(f), VERTEX)
    v['p'], v['n'], v['c'], v['a'], v['b'] = f[:, :3], np.round(f[:, 3:5]), np.round(f[:, 5:9]), f[:, 9:11], f[:, 11:13]
    return v


def divide(t, polygon, choose):
    """t: triangles (n, 3, 13). Those of choose are cut along the edges of the polygon in the side view"""
    n = len(polygon)
    for k in range(n):
        a, b = polygon[k], polygon[(k + 1) % n]
        d = b - a
        l = np.linalg.norm(d)
        nrm = np.array([-d[1], d[0]]) / l
        side = (t[:, :, 2] - a[0]) * nrm[0] + (t[:, :, 1] - a[1]) * nrm[1]
        along = ((t[:, :, 2] - a[0]) * d[0] + (t[:, :, 1] - a[1]) * d[1]) / l
        hit = choose(t) & (side.min(1) < -1e-5) & (side.max(1) > 1e-5) & (along.max(1) > -0.004) & (along.min(1) < l + 0.004)
        out = [t[~hit]]
        for tri, s in zip(t[hit], side[hit]):
            up = s > 0
            lone = int(np.nonzero(up == (up.sum() == 1))[0][0])
            i, j, m = lone, (lone + 1) % 3, (lone + 2) % 3
            if abs(s[i]) < 1e-6:
                out.append(tri[None])
                continue
            p = tri[i] + (tri[j] - tri[i]) * (s[i] / (s[i] - s[j]) if s[i] != s[j] else 0)
            q = tri[i] + (tri[m] - tri[i]) * (s[i] / (s[i] - s[m]) if s[i] != s[m] else 0)
            p[6], q[6] = tri[i][6], tri[i][6]  # the material stays a number
            p[7], q[7] = tri[i][7], tri[i][7]
            out.append(np.stack([np.stack([tri[i], p, q]), np.stack([p, tri[j], tri[m]]), np.stack([p, tri[m], q])]))
        t = np.concatenate(out)
    return t


def ring(poly, anchor, count):
    """the polygon from the first to the last anchor (front, bottom, rear) in equal steps between the anchors"""
    out = []
    for a, b, n in zip(anchor[:-1], anchor[1:], count):
        q = poly[a:b + 1]
        s = np.concatenate([[0], np.cumsum(np.linalg.norm(np.diff(q, axis=0), axis=1))])
        u = np.linspace(0, s[-1], n, endpoint=False)
        out.append(np.stack([np.interp(u, s, q[:, 0]), np.interp(u, s, q[:, 1])], 1))
    out.append(poly[anchor[-1]][None])
    return np.concatenate(out)


def main():
    b = open(FILE, 'rb').read()
    _, _, n, nv, ni = struct.unpack('<5I', b[:20])
    v = np.frombuffer(b, VERTEX, nv, 20 + n * 152)
    ix = np.frombuffer(b, '<u4', ni, 20 + n * 152 + nv * 36)
    parts = []
    for k in range(n):
        r = b[20 + k * 152:20 + (k + 1) * 152]
        fi, ci, fv, cv = struct.unpack('<4I', r[96:112])
        parts.append((r[:48].split(b'\0')[0].decode(), r, floats(v[fv:fv + cv]), ix[fi:fi + ci].reshape(-1, 3).astype(np.int64)))
    if any(p[0] == 'left_door' for p in parts):
        print('the doors are cut already')
        return
    soup = {name: f[t] for name, r, f, t in parts if name in ('body', 'body_glass')}
    out, glass = soup['body'], soup['body_glass']
    out[:, :, 6:7] = out[:, :1, 6:7]
    cab = lambda t: t[:, 0, 7] > 127
    mat = lambda t: np.round(t[:, 0, 6]).astype(int)
    skip = [MAT[m] for m in ('BELT', 'SEAT')]
    outside = lambda t: ~cab(t) & (np.abs(t[:, :, 0]).min(1) > 0.60) & (t[:, :, 2].max(1) > -0.80) & (t[:, :, 2].min(1) < 0.70)
    inside = lambda t: cab(t) & (np.abs(t[:, :, 0]).min(1) > 0.62) & (t[:, :, 2].max(1) > -0.70) & (t[:, :, 2].min(1) < 0.62) & ~np.isin(mat(t), skip)
    out = divide(out, OUTER, outside)
    out = divide(out, INNER, inside)
    c = out[:, :, :3].mean(1)
    side = np.stack([c[:, 2], c[:, 1]], 1)
    # Depth of the outer skin: what lies close below it belongs to the door, the rest is the opening of the body
    solid = out[~cab(out)][:, :, :3].astype(np.float32)
    box, link, order = raytrace.build_bvh(solid)
    solid = solid[order]
    near = outside(out) & shapely.contains_xy(shapely.polygons(OUTER), side)
    skin = np.zeros(len(out))
    for i in np.nonzero(near)[0]:
        s = np.sign(c[i, 0])
        t, _ = raytrace.nearest(box, link, solid, np.array([s * 2, c[i, 1], c[i, 2]], np.float32), np.array([-s, 0, 0], np.float32))
        skin[i] = 2 - t
    m = mat(out)
    trim = m == MAT['TRIM']
    door = near & ~trim & (skin - np.abs(c[:, 0]) < 0.055)
    handle = near & (m == MAT['PAINT']) & (c[:, 1] > 0.74) & (c[:, 2] > 0.25) & (np.abs(c[:, 0]) > 0.84)
    door |= handle
    door |= inside(out) & shapely.contains_xy(shapely.polygons(INNER), side) & (np.abs(c[:, 0]) > 0.645)
    mirror = (np.abs(c[:, 0]) > 0.875) & (c[:, 1] > 0.875) & (c[:, 2] > -0.68) & (c[:, 2] < -0.12) & ~cab(out)
    door &= ~mirror
    print('door: %d triangles outside, %d inside' % ((door & ~cab(out)).sum(), (door & cab(out)).sum()))
    # depth of both skins along the rim
    def depth(points, tris, s, inwards):
        bx, lk, o = raytrace.build_bvh(tris.astype(np.float32))
        T = tris.astype(np.float32)[o]
        centre = points.mean(0)
        d = []
        for q in points:
            q = q + (centre - q) / np.linalg.norm(centre - q) * 0.012
            t, _ = raytrace.nearest(bx, lk, T, np.array([s * (0.5 if inwards else 2), q[1], q[0]], np.float32), np.array([s if inwards else -s, 0, 0], np.float32))
            d.append((0.5 + t if inwards else 2 - t) if t < 3 else np.nan)
        d = np.array(d)
        ok = ~np.isnan(d)
        return np.interp(np.arange(len(d)), np.nonzero(ok)[0], d[ok])
    new, openings = [], []
    for s, name in ((-1, 'left_door'), (1, 'right_door')):
        mine = door & (np.sign(c[:, 0]) == s)
        t = out[mine]
        a, i = ring(OUTER, ANCHOR['outer'], (40, 46, 40)), ring(INNER, ANCHOR['inner'], (40, 46, 40))
        xa = depth(a, t[~cab(t)][:, :, :3], s, False) - 0.0015
        xi = depth(i, t[cab(t)][:, :, :3], s, True)
        xa, xi = median_filter(xa, 5, mode='nearest'), gaussian_filter1d(median_filter(xi, 21, mode='nearest'), 5, mode='nearest')
        rows = []
        for u, material, light in ((0.0, 'PAINT', 90), (0.45, 'PAINT', 90), (0.451, 'RUBBER', 70), (0.60, 'RUBBER', 70), (0.601, 'PLASTIC', 70), (1.0, 'PLASTIC', 70)):
            e = u * u * (3 - 2 * u) if u < 1 else 1.0  # first straight inwards, then to the inner panel
            q = a + (i - a) * e
            x = xa + (xi - xa) * u
            rows.append((np.stack([s * x, q[:, 1], q[:, 0]], 1), material, light))
        middle = np.array([s * 0.76, *a.mean(0)[::-1]])
        rim = []
        for (p, ma, la), (q, mb, lb) in zip(rows[:-1], rows[1:]):
            if ma != mb:
                continue
            for k in range(len(p) - 1):
                quad = [p[k], q[k], q[k + 1], p[k + 1]]
                nrm = np.cross(quad[1] - quad[0], quad[3] - quad[0])
                away = quad[0] - middle
                away[0] = 0
                if nrm @ away < 0:
                    quad, nrm = quad[::-1], -nrm
                nrm = nrm / (np.linalg.norm(nrm) + 1e-12)
                o = np.round(octahedral(nrm[None]) * 32767)[0]
                bent = octahedral(nrm[None])[0]
                f = [np.r_[w, o, la, MAT[ma], 0, la, w[2] * 2, w[1] * 2, bent] for w in quad]
                rim += [[f[0], f[1], f[2]], [f[0], f[2], f[3]]]
        new.append((name, np.concatenate([t, np.array(rim)])))
        # The opening of the body: a step inwards behind the gap
        away = a - a.mean(0)
        wide = a + away / np.linalg.norm(away, axis=1, keepdims=True) * 0.0035
        frame = []
        steps = [(xa - 0.004, wide, 'PAINT', 80), (xa - 0.045, wide - away * 0.006, 'PAINT', 55), (xa - 0.050, wide - away * 0.030, 'RUBBER', 40), (xa - 0.140, wide - away * 0.045, 'PLASTIC', 25)]
        for (x0, p, _, la), (x1, q, material, lb) in zip(steps[:-1], steps[1:]):
            for k in range(len(p) - 1):
                quad = [np.array([s * x0[k], p[k, 1], p[k, 0]]), np.array([s * x1[k], q[k, 1], q[k, 0]]), np.array([s * x1[k + 1], q[k + 1, 1], q[k + 1, 0]]), np.array([s * x0[k + 1], p[k + 1, 1], p[k + 1, 0]])]
                nrm = np.cross(quad[1] - quad[0], quad[3] - quad[0])
                to = middle - quad[0]
                to[0] = 0.3 * s
                if nrm @ to < 0:
                    quad, nrm = quad[::-1], -nrm
                nrm = nrm / (np.linalg.norm(nrm) + 1e-12)
                o = np.round(octahedral(nrm[None]) * 32767)[0]
                bent = octahedral(nrm[None])[0]
                f = [np.r_[w, o, lb, MAT[material], 0, lb, w[2] * 2, w[1] * 2, bent] for w in quad]
                frame += [[f[0], f[1], f[2]], [f[0], f[2], f[3]]]
        openings.append(np.array(frame))
        g = glass[(np.sign(glass[:, 0, 0]) == s) & (mat(glass) == MAT['WINDOW']) & (glass[:, :, 2].max(1) < 0.70) & (glass[:, :, 2].min(1) > -0.75) & (np.abs(glass[:, :, 0]).min(1) > 0.55)]
        new.append((name + '_glass', g))
        glass = glass[~((np.sign(glass[:, 0, 0]) == s) & (mat(glass) == MAT['WINDOW']) & (glass[:, :, 2].max(1) < 0.70) & (glass[:, :, 2].min(1) > -0.75) & (np.abs(glass[:, :, 0]).min(1) > 0.55))]
        print(name, len(t), 'triangles, rim', len(rim), 'glass', len(g), 'thickness %.3f..%.3f' % ((xa - xi).min(), (xa - xi).max()))
    soup = {'body': np.concatenate([out[~door]] + openings), 'body_glass': glass}
    records, vb, ib = [], [], []
    nv = ni = 0
    def put(name, r, verts, tri):
        nonlocal nv, ni
        p = verts['p'][tri] if len(tri) else np.zeros((1, 1, 3))
        records.append(name.encode().ljust(48, b'\0') + r[48:96] + struct.pack('<4I6f', ni, tri.size, nv, len(verts), *p.min((0, 1)), *p.max((0, 1))) + r[136:152])
        vb.append(verts.tobytes()), ib.append(tri.astype('<u4').tobytes())
        nv, ni = nv + len(verts), ni + tri.size
    def weld(t):
        verts, inv = np.unique(packed(t.reshape(-1, 13)), return_inverse=True)
        tri = inv.reshape(-1, 3)
        return verts, tri[(tri[:, 0] != tri[:, 1]) & (tri[:, 1] != tri[:, 2]) & (tri[:, 0] != tri[:, 2])]
    first = next(p[1] for p in parts if p[0] == 'body')
    for name, r, f, t in parts:
        if name in soup:
            put(name, r, *weld(soup[name]))
        elif len(t):
            put(name, r, packed(f), t)
        else:
            records.append(r)
    for name, t in new:
        put(name, first, *weld(t))
    with open(FILE, 'wb') as f:
        f.write(struct.pack('<5I', 0x4D534347, 1, len(records), nv, ni) + b''.join(records) + b''.join(vb) + b''.join(ib))
    print('car.gcm %.1f MB, %d triangles' % (os.path.getsize(FILE) / 1e6, ni // 3))


main()
