"""Makes the BMW M3 (E46) of the game from the model of Márcio Meireles (CC BY 4.0): real measures, parts that open, materials,
instruments and controls that the source does not have, number plates, badges, baked light.
Writes game/data/cars/bmw_m3_e46_2003/car.gcm.  build_e46.py [rays per point]"""
import json
import os
import struct
import sys

import numpy as np
from scipy.spatial import cKDTree

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import build_car as bc  # noqa: E402
import e46_cabin  # noqa: E402
import raytrace  # noqa: E402

ROOT, MAT, GLASS = bc.ROOT, bc.MAT, bc.GLASS
NAME = 'bmw_m3_e46_2003'
SOURCE = os.path.join(ROOT, 'assets', 'cars', NAME, 'source.glb')
OUT = os.path.join(ROOT, 'game', 'data', 'cars', NAME)
WHEELBASE = 2.731
TYRE = {'f': (0.3300, 0.232), 'r': (0.3306, 0.262)}  # 225/45 ZR18, 255/40 ZR18: radius, width
FACE = {'f': 0.850, 'r': 0.868}  # outer side of the tyres
PARTS = ['body', 'door_l', 'door_r', 'hood', 'trunk', 'bumper_f', 'bumper_r', 'mirror_l', 'mirror_r', 'steering', 'wheel_fl', 'wheel_fr', 'wheel_rl', 'wheel_rr', *e46_cabin.DIALS,
         'splitter_0', 'spoiler_0', 'diffuser_0', 'skirts_0', 'cooler_0', 'hood_2', 'trunk_2', 'boot_0', 'door_rl', 'door_rr']  # of the factory, make room for other ones (other cars)
PN = {n: i for i, n in enumerate(PARTS)}


def read(path):
    """The triangles of a .glb file: name, material, corners, directions."""
    f = open(path, 'rb').read()
    n = struct.unpack('<I', f[12:16])[0]
    j, b = json.loads(f[20:20 + n]), f[28 + n:]
    kind = {5121: 'u1', 5123: '<u2', 5125: '<u4', 5126: '<f4'}
    width = {'SCALAR': 1, 'VEC2': 2, 'VEC3': 3, 'VEC4': 4}

    def read(i):
        a = j['accessors'][i]
        v = j['bufferViews'][a['bufferView']]
        t, k = np.dtype(kind[a['componentType']]), width[a['type']]
        return np.ndarray((a['count'], k), t, b, v.get('byteOffset', 0) + a.get('byteOffset', 0), (v.get('byteStride') or t.itemsize * k, t.itemsize)).copy()

    def matrix(q):
        if 'matrix' in q:
            return np.array(q['matrix']).reshape(4, 4).T
        m = np.eye(4)
        x, y, z, w = q.get('rotation', [0, 0, 0, 1])
        r = np.array([[1 - 2 * (y * y + z * z), 2 * (x * y - z * w), 2 * (x * z + y * w)], [2 * (x * y + z * w), 1 - 2 * (x * x + z * z), 2 * (y * z - x * w)], [2 * (x * z - y * w), 2 * (y * z + x * w), 1 - 2 * (x * x + y * y)]])
        m[:3, :3] = r * np.array(q.get('scale', [1, 1, 1]))
        m[:3, 3] = q.get('translation', [0, 0, 0])
        return m

    out = []

    def walk(i, above, name):
        q = j['nodes'][i]
        t = above @ matrix(q)
        own = q.get('name', '')
        name = own if own and not own.startswith('Object_') else name
        if 'mesh' in q:
            for p in j['meshes'][q['mesh']]['primitives']:
                v = read(p['attributes']['POSITION']) @ t[:3, :3].T + t[:3, 3]
                nn = read(p['attributes']['NORMAL']) @ np.linalg.inv(t[:3, :3])
                nn /= np.maximum(np.linalg.norm(nn, axis=1, keepdims=True), 1e-9)
                tri = read(p['indices']).reshape(-1, 3).astype(np.int64)
                if np.linalg.det(t[:3, :3]) < 0:
                    tri = tri[:, ::-1]
                out.append((name.rsplit('_', 1)[0], j['materials'][p['material']]['name'], v[tri], nn[tri]))
        for c in q.get('children', []):
            walk(c, t, name)

    for r in j['scenes'][j.get('scene', 0)]['nodes']:
        walk(r, np.eye(4), '')
    return out


def load():
    out = read(SOURCE)
    rear = [(p.reshape(-1, 3).min(0) + p.reshape(-1, 3).max(0)) / 2 for n, m, p, _ in out if n.startswith('tire-rear')]
    front = [(p.reshape(-1, 3).min(0) + p.reshape(-1, 3).max(0)) / 2 for n, m, p, _ in out if n in ('shock-absorber', 'shock-absorber.001')]
    back = [(p.reshape(-1, 3).min(0) + p.reshape(-1, 3).max(0)) / 2 for n, m, p, _ in out if n in ('shock-absorber.002', 'shock-absorber.003')]
    scale = WHEELBASE / abs(front[0][2] - back[0][2])
    zero = np.array([0, min(p[..., 1].min() for n, m, p, _ in out if n.startswith('tire')), (front[0][2] + back[0][2]) / 2])
    print('scale %.4f' % scale, 'rear axle', ((rear[0] - zero) * scale).round(3))
    turn = np.array([-1, 1, -1.0])
    return [(n, m, (p - zero) * scale * turn, q * turn) for n, m, p, q in out]


def box(lo, hi, bevel=0.0):
    """A box with rounded edges as triangles."""
    lo, hi = np.array(lo, float), np.array(hi, float)
    b = min(bevel, 0.49 * (hi - lo).min())
    if b <= 0:
        s = [[(lo[0] if a else hi[0], lo[1] if c else hi[1], z) for a, c in ((0, 0), (1, 0), (1, 1), (0, 1))] for z in (lo[2], hi[2])]
        return fix(bc.extrude(s))
    rings = []
    k = np.linspace(0, np.pi / 2, 4)
    for z, w in [(lo[2] + b * (1 - np.sin(a)), b * (1 - np.cos(a))) for a in k[::-1]] + [(hi[2] - b * (1 - np.sin(a)), b * (1 - np.cos(a))) for a in k]:
        ring = []
        for cx, cy, a0 in ((hi[0] - b, hi[1] - b, 0), (lo[0] + b, hi[1] - b, 90), (lo[0] + b, lo[1] + b, 180), (hi[0] - b, lo[1] + b, 270)):
            for a in np.radians(a0 + np.linspace(0, 90, 4)):
                ring.append((cx + (b - w) * np.cos(a), cy + (b - w) * np.sin(a), z))
        rings.append(ring)
    return fix(bc.extrude(rings))


def fix(t):
    """Turns the triangles of a closed body outwards."""
    f = np.cross(t[:, 1] - t[:, 0], t[:, 2] - t[:, 0])
    return t[:, ::-1] if (f * (t.mean(1) - t.reshape(-1, 3).mean(0))).sum() < 0 else t


def turned(profile, steps=32):
    """Body turned around the z axis: profile of (radius, z)."""
    a = np.linspace(0, 2 * np.pi, steps, endpoint=False)
    return fix(bc.extrude([[(r * np.cos(q), r * np.sin(q), z) for q in a] for r, z in profile]))


def tyre(radius, rim, width, sides=96):
    """Tyre around the x axis: beads, bulging side walls, round shoulders, tread; its middle at 0."""
    h, w = radius - rim, width / 2
    half = [(w - 0.015, rim + 0.002), (w - 0.006, rim + 0.10 * h), (w - 0.0005, rim + 0.32 * h), (w, rim + 0.48 * h), (w - 0.0035, rim + 0.68 * h), (w - 0.0120, rim + 0.86 * h), (w - 0.0230, rim + 0.945 * h), (w - 0.0420, rim + 0.980 * h), (w * 0.38, rim + 0.996 * h)]
    line = [(-x, r) for x, r in half] + [(0, radius)] + half[::-1]
    line = e46_cabin.spline([(x, r, 0) for x, r in line], 54)[:, :2]
    a = np.linspace(0, 2 * np.pi, sides, endpoint=False)
    g = np.stack([np.stack([np.full(sides, x), r * np.cos(a), r * np.sin(a)], 1) for x, r in line])
    p0, p1, p2, p3 = g[:-1], g[1:], np.roll(g, -1, 1)[1:], np.roll(g, -1, 1)[:-1]
    t = np.concatenate([np.stack([p0, p1, p2], 2).reshape(-1, 3, 3), np.stack([p0, p2, p3], 2).reshape(-1, 3, 3)])
    c = t.mean(1)
    out_ = c * [0, 1, 1]
    out_ -= out_ / np.linalg.norm(out_, axis=1, keepdims=True) * (rim + 0.3 * h)  # away from the middle of the section
    f = np.cross(t[:, 1] - t[:, 0], t[:, 2] - t[:, 0])
    return t[:, ::-1] if (f * (out_ + c * [1, 0, 0])).sum() < 0 else t


def place(t, at, axis, up=(0, 1, 0)):
    """Moves a body made around z so that z points along axis."""
    z = np.array(axis, float)
    z /= np.linalg.norm(z)
    x = np.cross(np.array(up, float), z)
    x /= np.linalg.norm(x)
    return t @ np.stack([x, np.cross(z, x), z]) + np.array(at, float)


class Builder:
    def __init__(self):
        self.p, self.n, self.mat, self.part, self.cabin, self.uv = [], [], [], [], [], []

    def add(self, p, n, mat, part, cabin=False, uv=None):
        if not len(p):
            return
        self.p.append(np.asarray(p, float))
        self.n.append(np.asarray(n, float))
        self.mat.append(np.broadcast_to(np.asarray(mat), (len(p),)).astype(int).copy())
        self.part.append(np.broadcast_to(np.asarray(part), (len(p),)).astype(int).copy())
        self.cabin.append(np.broadcast_to(np.asarray(cabin), (len(p),)).astype(bool).copy())
        self.uv.append(np.zeros((len(p), 3, 2)) if uv is None else uv)

    def make(self, t, mat, part='body', cabin=True, uv=None, angle=35):
        self.add(t, bc.smooth_normals(t, angle), MAT[mat], PN[part], cabin, uv)

    def number(self, part):
        return PN[part]

    def done(self):
        return [np.concatenate(a) for a in (self.p, self.n, self.mat, self.part, self.cabin, self.uv)]


RULES = {  # name in the source: material, part; {s}: l or r by the side
    'exhaust-tip': ('EXHAUST', 'bumper_r'), 'exhaust': ('ALU', 'body'), 'floor': ('PLASTIC', 'body'), 'internals-wheel-bg': ('PLASTIC', 'body'),
    'door': ('PAINT', 'door_{s}'), 'door-handle': ('PAINT', 'door_{s}'), 'side-trim': ('PAINT', 'door_{s}'), 'door-interior': ('LEATHER', 'door_{s}'),
    'glass-side-front': ('WINDOW', 'door_{s}'), 'side-windows-rubber-trim': ('RUBBER', 'body'), 'glass-side-trim': ('RUBBER', 'body'),
    'mirror': ('PAINT', 'mirror_{s}'), 'mirror-lid': ('PLASTIC', 'mirror_{s}'),
    'fog-light-bg': ('CHROME', 'bumper_f'), 'fog-light-cover': ('HEADGLASS', 'bumper_f'), 'fog-light-frame': ('LAMP_INSIDE', 'bumper_f'), 'headlight-bulb.001': ('LED_LOW', 'bumper_f'),
    'front-bumper': ('PAINT', 'bumper_f'), 'front-bumper-grill': ('PLASTIC', 'bumper_f'), 'front-bumper-grill-frame': ('PLASTIC', 'bumper_f'), 'brake-grill-cover': ('PLASTIC', 'bumper_f'),
    'headlight-washer-lid': ('PAINT', 'bumper_f'), 'headlight-washer-cap': ('PAINT', 'bumper_f'),
    'hood': ('PAINT', 'hood'), 'front-grill.001': ('CHROME', 'hood'), 'grill-l': ('GLOSS', 'hood'), 'grill-r': ('GLOSS', 'hood'), 'hood-grill-frame': ('GLOSS', 'hood'), 'hood-grill-mesh': ('PLASTIC', 'hood'),
    'hood-plastic-trim': ('PLASTIC', 'body'), 'rear-bumper': ('PAINT', 'bumper_r'), 'side-fender': ('PAINT', 'body'), 'side-skirt': ('PAINT', 'body'),
    'trunk': ('PAINT', 'trunk'), 'trunk-lid': ('PAINT', 'trunk'), 'roof': ('PAINT', 'body'), 'roof-trim': ('RUBBER', 'body'), 'body-frame': ('PAINT', 'body'),
    'side-trim.001': ('PAINT', 'body'), 'side-trim.002': ('PAINT', 'body'), 'side-grill-frame': ('GLOSS', 'body'), 'side-grill-honeycomb': ('PLASTIC', 'body'),
    'side-grill-fillet-01': ('CHROME', 'body'), 'side-grill-fillet-02': ('CHROME', 'body'), 'side-grill-fillet-03': ('CHROME', 'body'), 'side-grill-fillet-04': ('CHROME', 'body'),
    'air-intake-rough': ('PLASTIC', 'body'), 'engine-rough': ('PLASTIC', 'body'), 'radiator-frame': ('PLASTIC', 'body'), 'radiator-grill': ('ALU', 'body'),
    'glass-rear': ('WINDOW', 'body'), 'rear-glass-rubber-trim': ('RUBBER', 'body'), 'glass-windshield': ('WINDSCREEN', 'body'), 'windshield-rubber-trim': ('RUBBER', 'body'),
    'glass-side-internal-trim': ('RUBBER', 'body'), 'glass-windshield-internal-trim': ('RUBBER', 'body'), 'glass-rear-internal-trim': ('RUBBER', 'body'), 'glass-side-rear': ('WINDOW', 'body'),
    'headlight-cover': ('HEADGLASS', 'body'), 'headlight-bg': ('LAMP_INSIDE', 'body'), 'headlight-frame': ('LAMP_INSIDE', 'body'), 'headlight-frame-inside': ('CHROME', 'body'), 'headlight-indicator-bg': ('CHROME', 'body'),
    'headlight-bulb-indicator': ('LAMP_TURN', 'body'), 'headlight-bulb': ('LED_HIGH', 'body'), 'headlight-projector': ('CHROME', 'body'), 'angel-eyes-01': ('LED_DAY', 'body'), 'angel-eyes-02': ('LED_DAY', 'body'),
    'headlight-high-beam-bg': ('CHROME', 'body'), 'headlight-hg-beam': ('LAMP_INSIDE', 'body'), 'headlight-indicator-bumps': ('LAMP_TURN', 'body'),
    'steering-wheel-rim': ('LEATHER', 'steering'), 'steering-wheel-center': ('LEATHER', 'steering'), 'dashboard': ('TRIM', 'body'), 'gear-knob': ('LEATHER', 'body'), 'handbrake': ('LEATHER', 'body'),
    'interior-floor': ('CARPET', 'body'), 'seats-front': ('SEAT', 'body'), 'seats-rear': ('SEAT', 'body'), 'led-tail-light': ('LAMP_REAR', 'body'), 'led-reverse-light': ('LAMP_TURN', 'body'), 'reverse-light': ('LAMP_REVERSE', 'trunk')}
INSIDE = ('dashboard', 'gear-knob', 'handbrake', 'interior-floor', 'seats-front', 'seats-rear', 'door-interior', 'steering-wheel-rim', 'steering-wheel-center')
SKIP = ('steering-wheel-rim', 'steering-wheel-center', 'gauges', 'dashboard', 'interior-floor', 'door-interior', 'gear-knob', 'handbrake', 'floor', 'engine-rough', 'air-intake-rough')  # rough shapes: tools/e46_cabin.py has better ones


def source(B):
    wheel = []
    places = {}
    for name, material, P, N in load():
        if name in SKIP:
            continue
        x = P[..., 0].mean(1)
        side = np.where(x < 0, 'l', 'r')
        c, n = P.mean(1), N.mean(1)
        n /= np.linalg.norm(n, axis=1, keepdims=True) + 1e-12
        if name.startswith(('tire', 'wheels-bbs', 'Brake', 'Empty')):
            if x.mean() < 0 and c[:, 2].mean() > 0:  # the left rear wheel is the pattern of all
                m = 'TYRE' if name.startswith('tire') else 'RIM' if name.startswith('wheels') else 'CALIPER' if 'Caliper' in name else 'DISC' if material == 'Brake_Disc' else 'ALU'
                wheel.append((m, P, N))
            continue
        if name.startswith(('Windshield Wiper',)):
            B.add(P, N, MAT['RUBBER' if 'Rubber' in name else 'PLASTIC'], PN['body'])
            continue
        if name.startswith(('shock', 'spring')):
            B.add(P, N, MAT['ALU' if name.startswith('shock') else 'CALIPER'], PN['body'])
            continue
        if name.startswith('exhaust-pipe'):
            continue
        if name == 'side-indicator-light':
            B.add(P, N, MAT['LAMP_TURN' if material.startswith('Glass') else 'CHROME'], PN['body'])
            continue
        if name.startswith('tail-light-cover'):
            B.add(P, N, MAT['REARGLASS'], PN['trunk' if name.endswith('.001') else 'body'])
            continue
        if name == 'tail-light-frame':
            m = MAT['LAMP_REAR'] if 'Red' in material else MAT['LAMP_TURN']
            m = np.where((n[:, 2] > 0.20) | (np.abs(x) > 0.545), m, MAT['PLASTIC'])  # in the lid only what looks to the back shines
            B.add(P, N, m, np.where(np.abs(x) < 0.545, PN['trunk'], PN['body']))
            continue
        if name not in RULES:
            raise SystemExit('no rule for ' + name)
        m, part = RULES[name]
        mat = np.full(len(P), MAT[m])
        cabin = np.zeros(len(P), bool) | (name in INSIDE)
        parts = np.array([PN[part.format(s=s)] for s in side])
        if name == 'body-frame':  # its inner side is seen from the cabin
            inner = (n[:, 0] * np.sign(c[:, 0]) < -0.25) & (c[:, 1] > 0.80) & (c[:, 2] > -0.6) & (c[:, 2] < 1.7) | (n[:, 1] < -0.4) & (c[:, 1] > 1.0) | (n[:, 2] > 0.25) & (c[:, 1] > 0.90) & (c[:, 2] > -0.80) & (c[:, 2] < 0.10)
            mat[inner], cabin[inner] = MAT['CLOTH'], True
        if name == 'roof':
            inner = n[:, 1] < -0.2
            mat[inner], cabin[inner] = MAT['CLOTH'], True
        if name == 'door':
            inner = (n[:, 0] * np.sign(c[:, 0]) < -0.3)
            mat[inner] = MAT['PLASTIC']
        if name in ('mirror', 'mirror-lid'):
            glass = (n[:, 2] > 0.93) & (np.abs(c[:, 0]) > 0.80)
            mat[glass] = MAT['MIRROR']
        if name == 'headlight-projector':
            r = np.hypot(np.abs(c[:, 0]) - 0.592, c[:, 1] - 0.632)
            lens = (n[:, 2] < -0.35) & (r < 0.034)
            mat[lens] = MAT['LED_LOW']
        if name == 'headlight-cover':
            mat[:] = MAT['HEADGLASS']
        if name == 'side-windows-rubber-trim':  # below the window it sits on the door
            low = (c[:, 2] < 0.585) & (c[:, 1] < 0.955 + 0.03 * np.clip(c[:, 2], 0, 1))
            parts[low] = np.where(side[low] == 'l', PN['door_l'], PN['door_r'])
        places[name] = (P, N)
        if name == 'internals-wheel-bg':  # must not stand in the engine bay
            q = (P[..., 1] > 0.33) & (P[..., 2] < -0.75)
            P = P.copy()
            P[..., 0] = np.where(q, np.sign(P[..., 0]) * np.maximum(np.abs(P[..., 0]), 0.70), P[..., 0])
        if name == 'side-fender':  # its inner side is seen with the hood open
            q = (c[:, 2] < -0.72) & (c[:, 1] > 0.50)
            B.add((P[q] - N[q] * 0.002)[:, ::-1], -N[q][:, ::-1], MAT['PAINT'], PN['body'])
        B.add(P, N, mat, parts, cabin)
    return wheel, places


def wheels(B, wheel, TYRE=TYRE, FACE=FACE, WHEELBASE=WHEELBASE, rim=0.2286):
    """wheel: material, triangles, normals of the left rear wheel, the pattern of all four; rim: radius to which the tyre is not moved."""
    P = np.concatenate([p for _, p, _ in wheel])
    tyre = np.concatenate([p for m, p, _ in wheel if m == 'TYRE']).reshape(-1, 3)
    lo, hi = tyre.min(0), tyre.max(0)
    mid, radius, width = (lo + hi) / 2, (hi[1] - lo[1]) / 2, hi[0] - lo[0]
    centres = {}
    for part, left, front in (('wheel_fl', True, True), ('wheel_fr', False, True), ('wheel_rl', True, False), ('wheel_rr', False, False)):
        r, w = TYRE['f' if front else 'r']
        k = r / radius
        side = -1 if left else 1
        centre = np.array([side * (FACE['f' if front else 'r'] - w / 2), r, (-1 if front else 1) * WHEELBASE / 2])
        centres[part] = centre
        for m, p, n in wheel:
            q = (p - mid) * np.array([w / width if m in ('TYRE', 'RIM') else k, k, k])  # the left side of the car is the pattern: outside is -x
            if m == 'TYRE':  # to the size of the real rim: 18 inches
                d = np.linalg.norm(q[..., 1:], axis=-1, keepdims=True)
                e = np.where(d < rim + 0.02, d, r - (r - d))
                q[..., 1:] *= e / np.maximum(d, 1e-6)
            nn = n.copy()
            if not left:
                q, nn = q * [-1, 1, 1], nn * [-1, 1, 1]
                q, nn = q[:, ::-1], nn[:, ::-1]
            if m == 'CALIPER':
                if front:  # in front of the axle at the rear, behind it at the front
                    q, nn = q * [1, 1, 1], nn
                B.add(q + centre, nn, MAT[m], PN['body'])
            else:
                B.add(q + centre, nn, MAT[m], PN[part])
    return centres


def cockpit(B, places):
    e46_cabin.cabin(B, box, turned)
    e46_cabin.engine(B, box, turned)
    e46_cabin.boot(B, box)
    e46_cabin.prints(B)
    # Lining: the inner side of hood, boot lid and roof, a little behind the metal
    for name, part, lift, material, cabin in (('hood', 'hood', 0.022, 'PLASTIC', False), ('trunk', 'trunk', 0.020, 'PLASTIC', False), ('roof', 'body', 0.030, 'CLOTH', True)):
        P, N = places[name]
        top = N.mean(1)[:, 1] > (0.25 if name != 'trunk' else -0.2)
        P, N = P[top], N[top]
        mid = P.reshape(-1, 3).mean(0)
        shrink = 0.985 if name != 'roof' else 1.06
        P = (P - mid) * [shrink, 1, shrink] + mid - N * lift
        B.add(P[:, ::-1], -N[:, ::-1], MAT[material], PN[part], cabin)


def on_surface(P, at, way, right, up, half, lift, cells):
    """A flat picture lying on the body: a grid of points thrown onto it. cells: uv rectangle."""
    bx, lk, od = raytrace.build_bvh(P.astype(np.float32))
    T = P[od].astype(np.float32)
    n = 9
    grid = np.zeros((n, n, 3))
    way = np.array(way, float) / np.linalg.norm(way)
    for i, a in enumerate(np.linspace(-1, 1, n)):
        for j, b in enumerate(np.linspace(-1, 1, n)):
            o = np.array(at) + np.array(right) * a * half[0] + np.array(up) * b * half[1] - way * 0.5
            t, _ = raytrace.nearest(bx, lk, T, o.astype(np.float32), way.astype(np.float32))
            grid[i, j] = o + way * (min(t, 0.62) - lift)
    tris, uvs = [], []
    u0, v0, u1, v1 = cells
    uv = lambda i, j: (u0 + (u1 - u0) * i / (n - 1), v1 + (v0 - v1) * j / (n - 1))
    for i in range(n - 1):
        for j in range(n - 1):
            q = [(i, j), (i + 1, j), (i + 1, j + 1), (i, j + 1)]
            for t in ((0, 1, 2), (0, 2, 3)):
                tris.append([grid[q[k]] for k in t])
                uvs.append([uv(*q[k]) for k in t])
    tris, uvs = np.array(tris), np.array(uvs)
    f = np.cross(tris[:, 1] - tris[:, 0], tris[:, 2] - tris[:, 0])
    if (f @ way).sum() > 0:
        tris, uvs = tris[:, ::-1], uvs[:, ::-1]
    return tris, uvs


def cell(name):
    x0, y0, x1, y1 = bc.CELLS[name]
    return x0 / 1024, y0 / 1024, x1 / 1024, y1 / 1024


def outside(B, places):
    """Badges and number plates."""
    P = np.concatenate([p for p, m in zip(B.p, B.mat) if not bc.glassy(m[0])])
    outer = P
    for at, way, up, half, lift, name, part in (
            ((0, 0.735, -1.985), (0, -0.75, 0.66), (0, 0.66, 0.75), (0.041, 0.041), 0.0035, 'roundel', 'hood'),
            ((0, 0.925, 2.245), (0, -0.25, -0.97), (0, 0.97, -0.25), (0.041, 0.041), 0.0035, 'roundel', 'trunk'),
            ((0.445, 0.905, 2.245), (0, -0.2, -0.98), (0, 0.98, -0.2), (0.060, 0.0225), 0.003, 'm3', 'trunk')):
        right = np.array([-1.0, 0, 0]) if part == 'hood' else np.array([1.0, 0, 0])
        t, uv = on_surface(outer, at, way, right, up, half, lift, cell(name))
        B.make(t, 'BADGE', part, False, uv, 60)
    plates(B, outer, (('bumper_f', (0, 0.445, -2.10), (0, 0, 1), (-1, 0, 0)), ('trunk', (0, 0.765, 2.26), (0, 0, -1), (1, 0, 0))))


def plates(B, outer, where, scale=1.0):
    """Number plates on the triangles `outer`: part, place, way from outside to the car, right."""
    x0, y0, x1, y1 = cell('plate')
    for part, at, way, right in where:
        bx, lk, od = raytrace.build_bvh(outer.astype(np.float32))
        T = outer[od].astype(np.float32)
        best = []
        for a in np.linspace(-0.24, 0.24, 13):
            for b in np.linspace(-0.05, 0.05, 5):
                o = np.array(at) + np.array(right, float) * a + np.array([0, b, 0]) - np.array(way, float) * 0.6
                t, _ = raytrace.nearest(bx, lk, T, o.astype(np.float32), np.array(way, np.float32))
                best.append(t)
        d = np.sort(best)[2] - 0.6 - 0.006
        mid = np.array(at) + np.array(way, float) * d
        r, u, w = np.array(right, float) * 0.26 * scale, np.array([0, 0.056 * scale, 0]), np.array(way, float)
        q = [mid - r + u, mid - r - u, mid + r - u, mid + r + u]
        uv = np.array([(x0 + 0.004, y0 + 0.002), (x0 + 0.004, y1 - 0.002), (x1 - 0.004, y1 - 0.002), (x1 - 0.004, y0 + 0.002)])
        t = np.array([[q[0], q[1], q[2]], [q[0], q[2], q[3]]])
        tu = np.array([[uv[0], uv[1], uv[2]], [uv[0], uv[2], uv[3]]])
        if (np.cross(t[0, 1] - t[0, 0], t[0, 2] - t[0, 0]) @ w) > 0:
            t, tu = t[:, ::-1], tu[:, ::-1]
        B.make(t, 'BADGE', part, False, tu)
        b = box(np.array([-0.262 * scale, -0.058 * scale, 0.001]), np.array([0.262 * scale, 0.058 * scale, 0.012]), 0.003)
        B.make(place(b, mid, way), 'PLASTIC', part, False)
        print('plate', part, mid.round(3))


def main():
    rays = int(sys.argv[1]) if len(sys.argv) > 1 else 128
    B = Builder()
    wheel, places = source(B)
    centres = wheels(B, wheel)
    cockpit(B, places)
    outside(B, places)
    marks = [('steering_axis', e46_cabin.HUB, e46_cabin.AXIS), ('eye', EYE), ('dials', e46_cabin.FACE[1], e46_cabin.FACE[0][2])]
    marks += [(k, q) for k, q in (('low_l', (-0.592, 0.632, -1.90)), ('low_r', (0.592, 0.632, -1.90)), ('high_l', (-0.44, 0.632, -1.93)), ('high_r', (0.44, 0.632, -1.93)))]
    marks += [('exhaust_%d' % (k + 1), (x, 0.275, 2.29)) for k, x in enumerate((-0.33, -0.25, 0.25, 0.33))]
    marks += [('hinge_hood', (0, 0.93, -0.80), (1, 0, 0)), ('hinge_trunk', (0, 1.03, 1.80), (1, 0, 0)), ('hinge_door_l', (-0.835, 0.55, -0.70), (0, 1, 0)), ('hinge_door_r', (0.835, 0.55, -0.70), (0, 1, 0))]
    finish(B, centres, OUT, marks, {PN[k]: c for k, c in e46_cabin.PIVOTS.items()}, (-0.87, 0.87, -2.1, 2.35),
           (('hood', (-0.74, 0.18, -1.96), (0.74, 0.86, -0.70), 0.45), ('trunk', (-0.75, 0.41, 1.27), (0.75, 1.0, 2.27), 0.40)), rays)


def finish(B, centres, folder, marks, pivots, ground, bays, rays):
    """Bakes the light and writes car.gcm. marks: places with a direction; ground: the car seen from above, x and z;
    bays: lid, lowest and highest corner, darkness: what lies there is seen only with this lid open and gets the light without it."""
    P, N, mat, part, cabin, UV = B.done()
    m = np.array(marks[0][1], float)
    print('steering', m.round(3))

    inside = np.isin(mat, [MAT[k] for k in ('LEATHER', 'CLOTH', 'CARPET', 'SEAT', 'TRIM')]) & ~UV.reshape(len(UV), -1).any(1)
    extra = np.concatenate([mat[:, None] + 256 * cabin[:, None], part[:, None], UV.reshape(-1, 6)], 1)
    a = bc.subdivide(P[inside], N[inside], extra[inside], 0.07)
    P, N, extra = np.concatenate([P[~inside], a[0]]), np.concatenate([N[~inside], a[1]]), np.concatenate([extra[~inside], a[2]])
    mat, part, UV = extra[:, 0].astype(int), extra[:, 1].astype(int), extra[:, 2:].reshape(-1, 3, 2)
    cabin, mat = mat >= 256, mat % 256
    print(len(P), 'triangles')

    # ---- light
    clear = np.where(np.isin(mat, [MAT['HEADGLASS'], MAT['REARGLASS']]), 0.94, np.where(bc.glassy(mat), 0.88, 0.0)).astype(np.float32)
    clear[np.isin(mat, [MAT['LAMP_REVERSE'], MAT['LAMP_TURN']])] = 0.5
    dirs = raytrace.cosine_directions(rays)
    rect = np.array(ground, np.float32)
    fp, fn = P.reshape(-1, 3), N.reshape(-1, 3)
    cp, cm, ci = np.repeat(part, 3), np.repeat(mat, 3), np.repeat(cabin, 3)
    key = np.concatenate([np.round(fp / 2e-5), np.round(fn * 256), np.round(UV.reshape(-1, 2) * 8192), cm[:, None], cp[:, None], ci[:, None]], 1).astype(np.int64)
    _, first, inv = np.unique(key, axis=0, return_index=True, return_inverse=True)
    inv = inv.reshape(-1)
    vp, vn, vm, vpart, vuv, vin = fp[first], fn[first], cm[first], cp[first], UV.reshape(-1, 2)[first], ci[first]
    vn = vn / (np.linalg.norm(vn, axis=1, keepdims=True) + 1e-12)
    cabined = vin
    print(len(vp), 'corners', rays, 'rays each', flush=True)
    bx, lk, od = raytrace.build_bvh(P.astype(np.float32))
    vis = raytrace.sky_visibility(bx, lk, P[od].astype(np.float32), clear[od], vp.astype(np.float32), vn.astype(np.float32), dirs, 0.0, rect)
    # The engine bay is seen only with the hood open: its light is that without the hood
    under = np.zeros(len(vp), bool)
    for lid, lo, hi, dark in bays:
        q = ((vp > lo) & (vp < hi)).all(1) & np.isin(vpart, [PN['body'], PN[lid]]) & ~vin & (vis[:, 0] < dark)
        held = part != PN[lid]
        bx, lk, od = raytrace.build_bvh(P[held].astype(np.float32))
        if q.any():
            vis[q] = raytrace.sky_visibility(bx, lk, P[held][od].astype(np.float32), clear[held][od], vp[q].astype(np.float32), vn[q].astype(np.float32), dirs, 0.0, rect)
        under |= q
    vin = vin | under  # smoothed like the cabin; the finish of the corners is written from `cabined`
    # The rays are few: every corner of the cabin takes the mean of its neighbours that look the same way
    inner = np.nonzero(vin)[0]
    away, near = cKDTree(vp[inner]).query(vp[inner], 16, distance_upper_bound=0.016)
    near = np.where(np.isfinite(away), near, np.arange(len(inner))[:, None])
    w = np.clip((vn[inner][near] * vn[inner][:, None]).sum(2) - 0.80, 0, 1) * np.exp(-(np.where(np.isfinite(away), away, 1) / 0.009) ** 2) + 1e-9
    vis[inner] = (vis[inner][near] * w[..., None]).sum(1) / w.sum(1, keepdims=True)
    low, high = vis[:, 0].copy(), vis[:, 0].copy()
    bent = vis[:, 1:4].copy()
    turning = np.isin(vpart, [PN[k] for k in centres])  # wheels turn: the mean light at their distance from the axle, brighter above
    for k, c in centres.items():
        q = vpart == PN[k]
        d = vp[q] - c
        r = np.linalg.norm(d[:, 1:], axis=1)
        ring = (np.round(r / 0.012).astype(int) * 64 + np.clip(np.round((d[:, 0] + 0.2) / 0.02), 0, 31).astype(int)) * 8 + np.clip(np.round(vn[q][:, 0] * 3 + 3), 0, 6).astype(int)
        u, i, n = np.unique(ring, return_inverse=True, return_counts=True)
        i = i.reshape(-1)
        h = d[:, 1] / (r + 1e-6)
        light = vis[q, 0]
        mean, mh = np.bincount(i, light) / n, np.bincount(i, h) / n
        slope = np.bincount(i, (h - mh[i]) * (light - mean[i])) / (np.bincount(i, (h - mh[i]) ** 2) + 0.5)
        low[q], high[q] = np.clip(mean + slope * (-1 - mh), 0, 1)[i], np.clip(mean + slope * (1 - mh), 0, 1)[i]
    bent[turning] = vn[turning]
    print('light: paint %.2f cabin %.2f' % (low[vm == MAT['PAINT']].mean(), low[vin].mean()), flush=True)

    # ---- file
    pivot = {PN[k]: c for k, c in centres.items()}
    pivot[PN['steering']] = m
    pivot.update(pivots)
    records, vb, ib = [], [], []
    tri = inv.reshape(-1, 3)
    good = (tri[:, 0] != tri[:, 1]) & (tri[:, 1] != tri[:, 2]) & (tri[:, 0] != tri[:, 2])
    tri, tm, tp = tri[good], mat[good], part[good]
    nv = ni = 0

    def record(name, fi, ci_, fv, cv, lo, hi, extra_=(0, 0, 0, 0)):
        records.append(struct.pack('<48s48s4I3f3f4f', name.encode(), b'', fi, ci_, fv, cv, *lo, *hi, *extra_))

    for k, name in enumerate(PARTS):
        for glass in (False, True):
            t = tri[(tp == k) & (bc.glassy(tm) == glass)]
            if not len(t):
                continue
            used, local = np.unique(t, return_inverse=True)
            local = local.reshape(-1, 3)
            seq = np.full(len(used), -1)
            fu = np.unique(local.reshape(-1), return_index=True)
            seq[fu[0][np.argsort(fu[1])]] = np.arange(len(used))
            u2 = np.empty_like(used)
            u2[seq] = used
            local, used = seq[local], u2
            c = pivot.get(k, np.zeros(3))
            v = np.zeros(len(used), np.dtype([('p', '<f4', 3), ('n', '<i2', 2), ('c', 'u1', 4), ('a', '<f4', 2), ('b', '<f4', 2)]))
            v['p'] = vp[used] - c
            v['n'] = np.round(np.clip(bc.octahedral(vn[used]), -1, 1) * 32767)
            v['c'] = np.stack([np.round(np.sqrt(np.clip(low[used], 0, 1)) * 255), vm[used], cabined[used] * 255, np.round(np.sqrt(np.clip(high[used], 0, 1)) * 255)], 1)
            v['a'] = vuv[used]
            v['b'] = bc.octahedral(bent[used])
            vb.append(v.tobytes())
            ib.append(local.astype('<u4').tobytes())
            record(name + ('_glass' if glass else ''), ni, local.size, nv, len(used), v['p'].min(0), v['p'].max(0), (*c, 0))
            print('%-16s %7d triangles %7d corners' % (name + ('_glass' if glass else ''), len(local), len(used)))
            nv += len(used)
            ni += local.size

    for name, at, *way in marks:
        record('@' + name, 0, 0, 0, 0, at, at, (*(way[0] if way else (0, 0, 0)), 0))
    os.makedirs(folder, exist_ok=True)
    with open(os.path.join(folder, 'car.gcm'), 'wb') as f:
        f.write(struct.pack('<5I', 0x4D534347, 1, len(records), nv, ni) + b''.join(records) + b''.join(vb) + b''.join(ib))
    print('car.gcm %.1f MB, %d triangles' % (os.path.getsize(os.path.join(folder, 'car.gcm')) / 1e6, ni // 3))


EYE = (-0.350, 1.110, 0.200)

if __name__ == '__main__':
    main()
