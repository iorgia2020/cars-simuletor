"""Makes the parts that can be mounted on the BMW M4, the BMW M3 (E46) and the Skyline GT-R: front splitter and wings on the bumper, side skirts,
two spoilers, rear diffuser, three rims, intercoolers, superchargers, turbochargers and other engines under the hood (not for the M4).
They follow the measured body of car.gcm, so they lie on it without gaps. Writes game/data/cars/<car>/tuning.gcm.
usage: build_tuning.py [rays per point] [m3|m4|gtr]"""
import os
import re
import struct
import sys

import numpy as np

ROOT = os.path.normpath(os.path.join(os.path.dirname(os.path.abspath(__file__)), '..'))
sys.path.insert(0, os.path.join(ROOT, 'tools'))
import raytrace  # noqa: E402

CARS = os.path.join(ROOT, 'game', 'data', 'cars')
CAR = ''  # chosen in main()
E46 = GTR = EVO = SUPRA = False
MOVE = np.zeros(3)  # of the things under the hood against those of the M3
MAT = {m: i for i, m in enumerate(re.findall(r'^CAR_MATERIAL\((\w+)\)', open(os.path.join(ROOT, 'shaders', 'carmaterials.inc')).read(), re.M))}
VERTEX = np.dtype([('p', '<f4', 3), ('n', '<i2', 2), ('c', 'u1', 4), ('a', '<f4', 2), ('b', '<f4', 2)])


def octahedral(n):
    n = n / np.maximum(np.abs(n).sum(1, keepdims=True), 1e-9)
    s = np.where(n[:, :2] >= 0, 1.0, -1.0)
    return np.where(n[:, 2:3] < 0, (1 - np.abs(n[:, 1::-1])) * s, n[:, :2])


def read_car():
    b = open(os.path.join(CAR, 'car.gcm'), 'rb').read()
    _, _, n, nv, ni = struct.unpack('<5I', b[:20])
    v = np.frombuffer(b, VERTEX, nv, 20 + n * 152)
    i = np.frombuffer(b, '<u4', ni, 20 + n * 152 + nv * 36)
    parts = {}
    for k in range(n):
        r = b[20 + k * 152:20 + (k + 1) * 152]
        fi, ci, fv, cv = struct.unpack('<4I', r[96:112])
        parts[r[:48].split(b'\0')[0].decode()] = (v[fv:fv + cv], i[fi:fi + ci].reshape(-1, 3).astype(np.int64), np.array(struct.unpack('<3f', r[136:148])))
    return parts


class Shape:
    """Triangles with a material and picture coordinates"""
    def __init__(self):
        self.p, self.m, self.uv, self.s = [], [], [], []

    def add(self, tris, material, uv=None, smooth=0.75):
        tris = np.asarray(tris, float).reshape(-1, 3, 3)
        area = np.linalg.norm(np.cross(tris[:, 1] - tris[:, 0], tris[:, 2] - tris[:, 0]), axis=1)
        keep = area > 1e-10
        self.p.append(tris[keep])
        self.m.append(np.full(keep.sum(), MAT[material]))
        self.uv.append(np.zeros((keep.sum(), 3, 2)) if uv is None else np.asarray(uv, float).reshape(-1, 3, 2)[keep])
        self.s.append(np.full(keep.sum(), smooth))

    def grid(self, rows, material, closed=True, caps=True, smooth=0.75):
        """rows: sections (n, m, 3) one after the other, joined to a skin. Seen from the first section the points go to the left around"""
        r = np.asarray(rows, float)
        n, m = r.shape[:2]
        k = m if closed else m - 1
        a, b = r[:-1], r[1:]
        j, l = np.arange(k), (np.arange(k) + 1) % m
        self.add(np.stack([a[:, j], b[:, j], b[:, l]], 2), material, smooth=smooth)
        self.add(np.stack([a[:, j], b[:, l], a[:, l]], 2), material, smooth=smooth)
        if caps:
            for s, turn in ((r[0], False), (r[-1], True)):
                mid = s.mean(0)
                f = np.stack([np.broadcast_to(mid, (m, 3)), s, np.roll(s, -1, 0)], 1)
                self.add(f[:, ::-1] if turn else f, material, smooth=smooth)

    def outward(self, first=0):
        """turns the skin so that its volume is positive"""
        p = np.concatenate(self.p[first:])
        if (np.cross(p[:, 0], p[:, 1]) * p[:, 2]).sum() < 0:
            for i in range(first, len(self.p)):
                self.p[i], self.uv[i] = self.p[i][:, ::-1], self.uv[i][:, ::-1]

    def arrays(self):
        p, m, uv, s = np.concatenate(self.p), np.concatenate(self.m), np.concatenate(self.uv), np.concatenate(self.s)
        f = np.cross(p[:, 1] - p[:, 0], p[:, 2] - p[:, 0])  # smooth normals where the surface bends less than about 40 degrees
        area = np.linalg.norm(f, axis=1, keepdims=True)
        d = f / area
        key = np.unique(np.round(p.reshape(-1, 3) / 2e-5).astype(np.int64), axis=0, return_inverse=True)[1].reshape(-1)
        order = np.argsort(key, kind='stable')
        start = np.r_[np.nonzero(np.diff(key[order], prepend=-1))[0], len(order)]
        n = np.zeros((len(key), 3))
        for a, b in zip(start[:-1], start[1:]):
            c = order[a:b]
            t = c // 3
            near = d[t] @ d[t].T > s[t][:, None]
            n[c] = near @ f[t]
        n /= np.linalg.norm(n, axis=1, keepdims=True) + 1e-12
        return p, n.reshape(-1, 3, 3), m, uv



def rounded(outline, thick, bevel):
    """section of a plate that is cut out of a sheet: outline (n, 2) at four depths"""
    c = outline.mean(0)
    d = outline - c
    inner = c + d * (1 - bevel / np.maximum(np.linalg.norm(d, axis=1, keepdims=True), 1e-6))
    return [(inner, -thick / 2), (outline, -thick / 2 + bevel), (outline, thick / 2 - bevel), (inner, thick / 2)]


def plate(shape, outline, thick, place, material, bevel=0.0012):
    """outline in (z, y), pushed across the car; place: x of its middle"""
    rows = [np.c_[np.full(len(o), place + x), o[:, 1], o[:, 0]] for o, x in rounded(np.asarray(outline, float), thick, bevel)]
    at = len(shape.p)
    shape.grid(rows, material, smooth=0.8)
    shape.outward(at)


def bezier(points, n):
    t = np.linspace(0, 1, n)[:, None]
    a, b, c, d = [np.asarray(q, float) for q in points]
    return a * (1 - t) ** 3 + 3 * b * t * (1 - t) ** 2 + 3 * c * t * t * (1 - t) + d * t ** 3


class Body:
    def __init__(self, parts):
        p, t, m, n = [], [], [], 0  # the body with everything that is closed on it
        for name in ('body', 'hood', 'trunk', 'bumper_f', 'bumper_r', 'door_l', 'door_r'):
            if name in parts:
                v, i, _ = parts[name]
                p.append(v['p'].astype(float)), t.append(i + n), m.append(v['c'][:, 1])
                n += len(v)
        self.p, self.t, self.m = np.concatenate(p), np.concatenate(t), np.concatenate(m)
        i = self.t
        self.box, self.link, order = raytrace.build_bvh(self.p[i].astype(np.float32))
        self.tri = self.p[i][order].astype(np.float32)

    def hit(self, o, d):
        t, _ = raytrace.nearest(self.box, self.link, self.tri, np.array(o, np.float32), np.array(d, np.float32))
        return t if t < 1e8 else None

    def top(self, x, z, above=1.35):
        t = self.hit((x, above, z), (0, -1, 0))
        return None if t is None else above - t

    def trunk_edge(self, x):
        """z of the edge where the boot lid falls down to the lamps"""
        z = np.arange(2.02, 2.34 if E46 or GTR else 2.21 if EVO or SUPRA else 2.50, 0.004)
        h = np.array([self.top(x, q) or 0 for q in z])
        fall = np.nonzero((h[:-1] - h[1:] > 0.012) | (h[1:] < 0.93))[0]
        return z[fall[0]] if len(fall) else z[-1]


def even_curve(x, y, degree=8):
    """symmetrical smooth curve through measured points"""
    a = np.stack([np.abs(x) ** k for k in range(0, degree + 1, 2)], 1)
    c = np.linalg.lstsq(a, y, rcond=None)[0]
    return lambda q: sum(c[i] * np.abs(q) ** (2 * i) for i in range(len(c)))


def smoothstep(a, b, x):
    t = np.clip((x - a) / (b - a), 0, 1)
    return t * t * (3 - 2 * t)


def splitter(body):
    half, up = (0.795, 0.020) if E46 else (0.865, 0.066) if GTR else (0.800, 0.031) if EVO else (0.790, 0.016) if SUPRA else (0.905, 0.0)
    low = body.p[(body.p[:, 1] < (0.235 if E46 else 0.245 if GTR or EVO or SUPRA else 0.21)) & (body.p[:, 2] < -1.5)]
    xs = np.arange(-half + 0.005, half - 0.004, 0.03)
    q = [(x, low[np.abs(low[:, 0] - x) < 0.03][:, 2].min()) for x in xs if (np.abs(low[:, 0] - x) < 0.03).any()]
    q = np.array(q)
    line = even_curve(q[:, 0], q[:, 1])
    x = np.linspace(-half, half, 121)
    path = np.c_[x, line(x)]
    way = np.gradient(path, axis=0)
    way /= np.linalg.norm(way, axis=1, keepdims=True)
    out = np.c_[way[:, 1], -way[:, 0]]  # away from the car
    out *= np.sign(-out[:, 1:2] + 1e-9)
    s = Shape()
    rows = []
    for i in range(len(x)):
        end = smoothstep(half, half - 0.105, abs(x[i]))
        reach, back, lift = 0.020 + 0.042 * end, 0.16, 0.030 * (1 - smoothstep(half + 0.025, half - 0.105, abs(x[i])))
        profile = [(-back, 0.1515), (reach - 0.014, 0.1440 + lift), (reach - 0.004, 0.1425 + lift), (reach, 0.1385 + lift), (reach - 0.003, 0.1345 + lift), (reach - 0.012, 0.1325 + lift), (-back, 0.1380)]
        rows.append([(path[i, 0] + out[i, 0] * a, y + up, path[i, 1] + out[i, 1] * a) for a, y in profile])
    s.grid(rows, 'CARBON')
    s.outward()
    # small wings at the ends that lead the air around the wheels
    for side in (-1, 1):
        z = line(half - 0.035)
        plate(s, [(a, b + up) for a, b in [(z - 0.055, 0.150), (z + 0.12, 0.146), (z + 0.125, 0.172), (z + 0.09, 0.212), (z + 0.055, 0.218), (z - 0.03, 0.180)][::side]], 0.006, side * (half + 0.013), 'CARBON')
    # two thin steel rods hold it at the bumper
    for side in (-1, 1):
        a, b = np.array([side * 0.30, 0.143 + up, line(0.30) - 0.030]), np.array([side * 0.30, 0.262 + up * 1.5, line(0.30) + (0.012 if E46 or GTR or EVO or SUPRA else 0.035)])
        rod(s, a, b, 0.0032, 'ALU')
    return s


def rod(s, a, b, r, material, n=10):
    d = (b - a) / np.linalg.norm(b - a)
    u = np.cross(d, [0, 1, 0] if abs(d[0]) > 0.9 else [1, 0, 0])
    u /= np.linalg.norm(u)
    v = np.cross(d, u)
    t = np.arange(n) * 2 * np.pi / n
    ring = np.cos(t)[:, None] * u + np.sin(t)[:, None] * v
    at = len(s.p)
    s.grid([a + ring * r, b + ring * r], material)
    s.outward(at)


def skirts(body):
    s = Shape()
    z0, z1, wide, up = (-0.93, 0.91, 0.795, 0.022) if E46 else (-0.92, 0.93, 0.872, -0.022) if GTR else (-0.94, 0.92, 0.858, -0.002) if EVO else (-0.88, 0.86, 0.832, 0.004) if SUPRA else (-1.00, 0.99, 0.918, 0.0)
    z = np.linspace(z0, z1, 90)
    for side in (-1, 1):
        rows = []
        for q in z:
            y = 0.1545 + up + (q + 1) * 0.0062
            ends = smoothstep(z0, z0 + 0.14, q)
            fin = 0.062 * smoothstep(z1 - 0.37, z1 - 0.06, q)
            out = wide + (0.052 if E46 else 0.034) * ends
            profile = [(wide - 0.138, y), (out - 0.010, y - 0.001), (out - 0.004, y + 0.004 + fin * 0.8), (out - 0.001, y + 0.010 + fin), (out + 0.003, y + 0.010 + fin), (out + 0.004, y - 0.004), (out - 0.004, y - 0.010), (0.78, y - 0.009)]
            rows.append([(side * a, h, q) for a, h in profile])
        at = len(s.p)
        s.grid(rows, 'CARBON')
        s.outward(at)
    return s


def lip(body):
    w = 0.605 if E46 else 0.600 if GTR else 0.560 if EVO or SUPRA else 0.725
    xs = np.linspace(-w + 0.005, w - 0.005, 97)
    probe = np.linspace(-w + 0.025, w - 0.025, 57)
    edge = even_curve(probe, np.array([body.trunk_edge(q) for q in probe]))
    s, rows = Shape(), []
    for x in xs:
        e = edge(x) - 0.006
        k = max(1 - (abs(x) / w) ** 7, 0.02)
        top = [body.top(x, e + d) for d in (-0.085, -0.055, -0.025, -0.002)]
        top = [q if q is not None else 1.0 for q in top]
        h = 0.034 * k
        profile = [(-0.085, top[0] - 0.003), (-0.082, top[0] + 0.0012), (-0.055, top[1] + 0.12 * h), (-0.025, top[2] + 0.50 * h), (-0.004, top[3] + 0.93 * h), (0.007, top[3] + h + 0.002 * k), (0.0095, top[3] + h - 0.001), (0.007, top[3] + 0.78 * h),
                   (0.001, top[3] + 0.35 * h), (-0.001, top[3] - 0.003), (-0.025, top[2] - 0.004), (-0.055, top[1] - 0.004)]
        rows.append([(x, y, e + d) for d, y in profile])
    s.grid(rows, 'CARBON', smooth=0.70)
    s.outward()
    return s


def wing(body):
    s = Shape()
    chord, middle, height, angle = (0.255, 2.120, 1.235, np.radians(9)) if E46 or GTR else (0.255, 2.075, 1.330, np.radians(9)) if EVO else (0.255, 2.060, 1.245, np.radians(9)) if SUPRA else (0.265, 2.235, 1.268, np.radians(9))
    dz, dy, half = middle - 2.235, height - 1.268, 0.70 if E46 or GTR or EVO or SUPRA else 0.755
    # section of the wing: the flat side is above, the curved side below
    t = (1 - np.cos(np.linspace(0, np.pi, 23))) / 2
    thick = 5 * 0.115 * (0.2969 * np.sqrt(t) - 0.1260 * t - 0.3516 * t ** 2 + 0.2843 * t ** 3 - 0.1036 * t ** 4)
    camber = -0.075 * 4 * t * (1 - t)
    loop = np.r_[np.c_[t, camber + thick], np.c_[t, camber - thick][-2:0:-1]]
    rows = []
    for x in np.linspace(-half, half, 61):
        c = chord * (1 - 0.10 * (abs(x) / half) ** 3)
        a = angle + np.radians(4) * smoothstep(0.42, 0.60, abs(x)) * -1
        q = np.c_[(loop[:, 0] - 0.5) * c, loop[:, 1] * c]
        z = q[:, 0] * np.cos(a) - q[:, 1] * np.sin(a) * -1 * 0
        y = q[:, 1] * np.cos(a) + q[:, 0] * np.sin(a)
        rows.append(np.c_[np.full(len(q), x), height + y, middle + z])
    s.grid(rows, 'CARBON', smooth=0.80)
    s.outward()
    for side in (-1, 1):  # end plates
        z0, z1, y0, y1 = middle - 0.150, middle + 0.160, height - 0.085, height + 0.055
        r = 0.018
        corner = lambda cz, cy, a: [(cz + r * np.cos(np.radians(a + b)), cy + r * np.sin(np.radians(a + b))) for b in (0, 22.5, 45, 67.5, 90)]
        o = corner(z1 - r, y1 - r, 0) + corner(z0 + 0.05, y1 - r - 0.012, 90) + corner(z0 + r, y0 + 0.045, 180) + corner(z1 - 0.05, y0 + r, 270)
        plate(s, o, 0.006, side * (half + 0.003), 'CARBON')
        x = side * 0.36  # supports: cut from aluminium, they stand on the boot lid
        foot = [(q, body.top(x, q)) for q in (2.010 + dz, 2.055 + dz, 2.100 + dz, 2.145 + dz)]
        front = bezier([(2.030 + dz, foot[0][1] - 0.004), (2.060 + dz, 1.14 + dy), (2.120 + dz, 1.18 + dy), (2.165 + dz, height - 0.018)], 14)
        rear = bezier([(2.255 + dz, height - 0.012), (2.215 + dz, 1.17 + dy), (2.165 + dz, 1.13 + dy), (2.140 + dz, foot[3][1] - 0.004)], 14)
        plate(s, np.r_[front, rear], 0.010, x, 'GLOSS', 0.0018)
        base = np.array([(q, y) for q, y in foot])  # plate on the lid
        at = len(s.p)
        s.grid([[(x + d, y + up, q) for q, y in base] + [(x + d, y - 0.003, q) for q, y in base[::-1]] for d, up in ((-0.026, 0.001), (-0.024, 0.004), (0.024, 0.004), (0.026, 0.001))], 'GLOSS')
        s.outward(at)
        for q in (2.030 + dz, 2.125 + dz):
            y = np.interp(q, base[:, 0], base[:, 1])
            for d in (-0.017, 0.017):
                a = np.array([x + d, y + 0.003, q])
                rod(s, a, a + [0, 0.0045, 0], 0.0048, 'ALU', 6)
    return s


def diffuser(body):
    """lies below the rising floor behind the axle, between the exhausts"""
    if E46:
        return diffuser_e46()
    if GTR or EVO or SUPRA:
        return diffuser_gtr()
    s = Shape()
    floor = [(2.05, 0.172), (2.12, 0.177), (2.19, 0.191), (2.25, 0.212), (2.31, 0.241), (2.36, 0.262), (2.41, 0.272), (2.440, 0.276)]
    under = lambda z: np.interp(z, [q[0] for q in floor], [q[1] for q in floor])
    rows = []
    for x in np.linspace(-0.50, 0.50, 41):
        k = 0.03 * (abs(x) / 0.5) ** 4
        lower = [(z - k * (z - 2.05) / 0.39, y) for z, y in floor]
        profile = lower + [(2.448 - k, 0.279), (2.449 - k, 0.284), (2.445 - k, 0.288)] + [(z, y + 0.009) for z, y in lower[-2::-1]]
        rows.append([(x, y, z) for z, y in profile])
    s.grid(rows, 'CARBON')
    s.outward()
    for x in (-0.49, -0.335, -0.20, -0.067, 0.067, 0.20, 0.335, 0.49):
        r = 0.03 * (abs(x) / 0.5) ** 4
        z = np.array([2.07, 2.13, 2.19, 2.25, 2.31, 2.36, 2.41, 2.436])
        top = np.c_[z - r * (z - 2.05) / 0.39, under(z) + 0.003]
        low = [(2.452 - r, 0.262), (2.456 - r, 0.215), (2.450 - r, 0.178), (2.430 - r, 0.158), (2.36, 0.146), (2.22, 0.150), (2.12, 0.160)]
        plate(s, np.r_[top, low], 0.007, x, 'CARBON')
    return s


def diffuser_e46():
    """a tray that rises below the bumper, fins between the pairs of exhausts and beside them"""
    s = Shape()
    path = [(1.90, 0.196), (2.00, 0.196), (2.08, 0.202), (2.15, 0.214), (2.21, 0.230), (2.255, 0.243), (2.285, 0.250)]
    rows = []
    for x in np.linspace(-0.62, 0.62, 61):
        k = 0.055 * (abs(x) / 0.62) ** 3
        lift = 0.012 * smoothstep(0.19, 0.24, abs(x)) * smoothstep(0.40, 0.35, abs(x))  # room for the exhausts
        low = [(z - k * (z - 1.90) / 0.385, y - lift * smoothstep(2.1, 2.25, z)) for z, y in path]
        rows.append([(x, y, z) for z, y in low + [(low[-1][0] + 0.006, low[-1][1] + 0.004), (low[-1][0] + 0.002, low[-1][1] + 0.010)] + [(z, y + 0.008) for z, y in low[-2::-1]]])
    s.grid(rows, 'CARBON')
    s.outward()
    for x in (-0.55, -0.45, -0.17, -0.085, 0.0, 0.085, 0.17, 0.45, 0.55):
        k = 0.055 * (abs(x) / 0.62) ** 3
        zz = np.array([1.93, 2.02, 2.10, 2.16, 2.21, 2.25, 2.280])
        top = np.c_[zz - k * (zz - 1.90) / 0.385, np.interp(zz, [q[0] for q in path], [q[1] for q in path]) + 0.003]
        low = [(2.297 - k, 0.238), (2.302 - k, 0.205), (2.292 - k, 0.176), (2.26 - k, 0.164), (2.14, 0.160), (2.00, 0.172)]
        plate(s, np.r_[top, low], 0.006, x, 'CARBON')
    return s


def diffuser_gtr():
    """from the axle up into the opening of the bumper, lower where the exhaust comes out on the left"""
    s = Shape()
    path = [(1.80, 0.205), (1.92, 0.212), (2.02, 0.232), (2.10, 0.262), (2.17, 0.294), (2.23, 0.318), (2.285, 0.332)]
    if EVO:  # the exhaust comes out on the right
        path = [(1.62, 0.176), (1.75, 0.180), (1.87, 0.192), (1.97, 0.212), (2.04, 0.234), (2.10, 0.252), (2.150, 0.262)]
    if SUPRA:  # on the left
        path = [(1.62, 0.166), (1.75, 0.174), (1.87, 0.194), (1.97, 0.218), (2.04, 0.238), (2.10, 0.252), (2.150, 0.260)]
    room = lambda x, z: 0.050 * smoothstep(-0.670, -0.625, x) * smoothstep(-0.420, -0.465, x) * smoothstep(1.76, 1.92, z) if SUPRA else 0.045 * smoothstep(0.380, 0.425, x) * smoothstep(0.640, 0.595, x) * smoothstep(1.92, 2.08, z) if EVO else 0.092 * smoothstep(-0.590, -0.545, x) * smoothstep(-0.210, -0.255, x) * smoothstep(2.02, 2.22, z)
    rows = []
    for x in np.linspace(-0.68, 0.68, 91):
        k = 0.060 * (abs(x) / 0.68) ** 3
        low = [(z - k * (z - 1.80) / 0.485, y - room(x, z)) for z, y in path]
        rows.append([(x, y, z) for z, y in low + [(low[-1][0] + 0.006, low[-1][1] + 0.004), (low[-1][0] + 0.002, low[-1][1] + 0.010)] + [(z, y + 0.008) for z, y in low[-2::-1]]])
    s.grid(rows, 'CARBON')
    s.outward()
    for x in (-0.62, -0.17, -0.06, 0.06, 0.17, 0.30, 0.43, 0.62):
        k = 0.060 * (abs(x) / 0.68) ** 3
        zz = np.array([1.84, 1.95, 2.04, 2.11, 2.17, 2.23, 2.280])
        top = np.c_[zz - k * (zz - 1.80) / 0.485, np.interp(zz, [q[0] for q in path], [q[1] for q in path]) + 0.003]
        low = [(2.300 - k, 0.318), (2.310 - k, 0.262), (2.302 - k, 0.205), (2.265 - k, 0.182), (2.12, 0.170), (1.93, 0.176)]
        if EVO or SUPRA:
            zz -= 0.140
            top = np.c_[zz - k * (zz - 1.62) / 0.530, np.interp(zz, [q[0] for q in path], [q[1] for q in path]) + 0.003]
            low = [(a - 0.140, b - 0.042 + 0.026 * (b < 0.2)) for a, b in low]
        plate(s, np.r_[top, low], 0.006, x, 'CARBON')
    return s


def canards(body):
    """two small wings on each side of the front bumper"""
    s = Shape()
    a, b = (-1.965, -1.70) if E46 else (-1.995, -1.70) if GTR else (-1.930, -1.68) if EVO or SUPRA else (-2.12, -1.80)
    for side in (-1, 1):
        for n, (y0, rise, reach) in enumerate(((0.285, 0.050, 0.048), (0.395, 0.045, 0.038))):
            rows = []
            for t in np.linspace(0, 1, 26):
                z = a + (b - a) * (t if n == 0 else 0.10 + 0.86 * t)
                y = y0 + rise * t ** 1.5
                d = body.hit((side * 1.6, y, z), (-side, 0, 0))
                x = 1.6 - d if d is not None else 0.0
                if x < 0.45:
                    continue
                w = reach * min(t / 0.45, 1) ** 0.7 + 0.004
                rows.append([(side * q, y + h, z) for q, h in ((x - 0.012, -0.002), (x + w - 0.002, -0.002), (x + w, 0.0), (x + w, 0.009), (x + w - 0.003, 0.009), (x + w - 0.004, 0.003), (x - 0.012, 0.0025))])
            if len(rows) > 3:
                at = len(s.p)
                s.grid(rows, 'CARBON')
                s.outward(at)
    return s


def block(s, lo, hi, material, bevel=0.004):
    lo, hi = np.array(lo, float), np.array(hi, float)
    x0, y0, z0 = lo
    x1, y1, z1 = hi
    e = min(bevel, (hi - lo).min() * 0.4)
    ring = lambda z, i: [(x0 + i, y0 + i + e, z), (x0 + i + e, y0 + i, z), (x1 - i - e, y0 + i, z), (x1 - i, y0 + i + e, z), (x1 - i, y1 - i - e, z), (x1 - i - e, y1 - i, z), (x0 + i + e, y1 - i, z), (x0 + i, y1 - i - e, z)]
    at = len(s.p)
    s.grid([ring(z0, e), ring(z0 + e, 0), ring(z1 - e, 0), ring(z1, e)], material, smooth=0.8)
    s.outward(at)


def pipe(s, points, r, material, n=60, sides=20):
    """a bent pipe through the points"""
    p = np.asarray(points, float)
    t = np.linspace(0, len(p) - 1, n)
    q = []
    for u in t:  # Catmull-Rom
        i = min(int(u), len(p) - 2)
        f = u - i
        a, b, c, d = p[max(i - 1, 0)], p[i], p[i + 1], p[min(i + 2, len(p) - 1)]
        q.append(0.5 * (2 * b + (c - a) * f + (2 * a - 5 * b + 4 * c - d) * f * f + (3 * b - a - 3 * c + d) * f ** 3))
    q = np.array(q)
    way = np.gradient(q, axis=0)
    way /= np.linalg.norm(way, axis=1, keepdims=True)
    u = np.cross(way[0], [0, 1, 0.1])
    rows = []
    ang = np.arange(sides) * 2 * np.pi / sides
    for i in range(n):
        u = u - way[i] * (u @ way[i])
        u /= np.linalg.norm(u)
        v = np.cross(way[i], u)
        rows.append(q[i] + r * (np.cos(ang)[:, None] * u + np.sin(ang)[:, None] * v))
    at = len(s.p)
    s.grid(rows, material)
    s.outward(at)


def turnedz(s, profile, at, material, sides=36):
    """turned around an axis along z: (radius, z) from front to back"""
    a = np.arange(sides) * 2 * np.pi / sides
    k = len(s.p)
    s.grid([np.c_[at[0] + r * np.cos(a), at[1] + r * np.sin(a), np.full(sides, at[2] + z)] for r, z in profile], material)
    s.outward(k)


def intercooler(size):
    """core with fins behind the opening of the bumper, tanks at its ends"""
    s = Shape()
    z = -1.925 if E46 else -2.128 if GTR else -2.078 if EVO else -2.040 if SUPRA else -2.045
    w, y0, y1 = (0.34, 0.222, 0.415) if E46 else (0.332, 0.236, 0.470) if GTR else (0.335, 0.262, 0.486) if EVO else (0.325, 0.255, 0.485) if SUPRA else (0.40, 0.235, 0.420)
    if size == 1:
        y0 += 0.03
    block(s, (-w, y0, z), (w, y1, z + 0.055), 'PLASTIC', 0.002)
    rows = int((y1 - y0) / 0.0115)
    for k in range(rows):  # flat tubes
        y = y0 + 0.006 + k * (y1 - y0 - 0.012) / (rows - 1)
        block(s, (-w, y - 0.0022, z - 0.006), (w, y + 0.0022, z + 0.002), 'ALU', 0.0008)
    fins = np.arange(-w + 0.004, w - 0.003, 0.008)
    tri = []
    for x in fins:
        tri += [[(x, y0, z - 0.002), (x + 0.0035, y0, z - 0.002), (x + 0.0035, y1, z - 0.002)], [(x, y0, z - 0.002), (x + 0.0035, y1, z - 0.002), (x, y1, z - 0.002)]]
    tri = np.array(tri)
    s.add(tri[:, ::-1], 'ALU')
    for side in (-1, 1):
        block(s, (side * w, y0 - 0.006, z - 0.010), (side * (w + 0.075), y1 + 0.006, z + 0.060), 'ALU', 0.016)
        pipe(s, [(side * (w + 0.05), y1 - 0.05, z + 0.04), (side * (w + 0.09), y1 + 0.02, z + 0.12), (side * (w + 0.06), y1 + 0.12, z + 0.22)], 0.030, 'RUBBER' if size == 1 else 'ALU', 30)
    if size == 2:  # water lines
        for y in (y0 + 0.03, y1 - 0.03):
            pipe(s, [(-w - 0.07, y, z), (-w - 0.11, y + 0.01, z + 0.05), (-w - 0.10, y + 0.05, z + 0.16)], 0.010, 'CALIPER', 24, 12)
    return s


def scroll(s, at, size, material='ALU'):
    """housing of a turbine or a compressor: a spiral around z, its inlet to the front"""
    c = np.array(at, float)
    rows = []
    for t in np.linspace(0, 1, 60):
        a = t * 2 * np.pi * 0.97
        r = size * (0.62 + 0.10 * t)
        tube_ = size * (0.16 + 0.24 * t)
        m = c + [np.cos(a) * r, np.sin(a) * r, 0]
        b = np.arange(16) * 2 * np.pi / 16
        rows.append([m + np.array([np.cos(a) * np.cos(q) * tube_, np.sin(a) * np.cos(q) * tube_, np.sin(q) * tube_]) for q in b])
    k = len(s.p)
    s.grid(rows, material)
    s.outward(k)
    turnedz(s, [(size * 0.70, 0.02), (size * 0.72, -0.01), (size * 0.52, -size * 0.45), (size * 0.50, -size * 0.80), (size * 0.44, -size * 0.80), (size * 0.40, -size * 0.30), (size * 0.10, -size * 0.25)], c, material)
    for q in range(8):  # blades of the wheel
        a = q * np.pi / 4
        rod(s, c + [np.cos(a) * size * 0.08, np.sin(a) * size * 0.08, -size * 0.34], c + [np.cos(a + 0.6) * size * 0.39, np.sin(a + 0.6) * size * 0.39, -size * 0.42], size * 0.028, 'CHROME', 6)
    return c + [size * 0.72, 0, 0]


def across(s, up, short=1.0):
    """the engine of the Lancer stands across the car: things made for a long one are turned to the front"""
    if EVO:
        for i in range(len(s.p)):
            x, y, z = np.moveaxis(s.p[i], -1, 0)
            s.p[i] = np.stack([0.010 + (z + 1.255) * short, y + up, -1.470 - np.where(x > 0.30, 0.30 + (x - 0.30) * 0.5, x)], -1)
    if SUPRA:  # its hood lies low
        for i in range(len(s.p)):
            x, y, z = np.moveaxis(s.p[i], -1, 0)
            most = np.interp(z, [-1.90, -1.60, -1.30, -0.70], [0.700, 0.785, 0.832, 0.868]) - 0.030 * np.clip((np.abs(x) - 0.30) / 0.20, 0, 1)
            y = y - 0.030
            s.p[i] = np.stack([x, np.where(y > most - 0.05, most - 0.05 * np.exp(-(y - most + 0.05) / 0.05), y), z], -1)
    return s


def supercharger():
    s = Shape()
    if GTR or EVO or SUPRA:  # flat, on the collector of the intake
        block(s, (-0.425, 0.786, -1.46), (-0.270, 0.842, -1.02), 'ALU', 0.018)
        for k in range(8):
            block(s, (-0.418, 0.838, -1.43 + k * 0.053), (-0.277, 0.850, -1.418 + k * 0.053), 'ALU', 0.004)
        turnedz(s, [(0.004, -0.030), (0.046, -0.030), (0.042, -0.024), (0.046, -0.018), (0.042, -0.012), (0.046, -0.006), (0.018, 0.0), (0.018, 0.05)], (-0.348, 0.800, -1.51), 'CHROME')
        pipe(s, [(-0.35, 0.82, -1.02), (-0.36, 0.835, -0.95), (-0.45, 0.800, -0.94), (-0.52, 0.700, -1.02)], 0.030, 'RUBBER', 40)
        return across(s, -0.020)
    block(s, (-0.205, 0.660, -1.55), (-0.060, 0.775, -1.02), 'ALU', 0.022)  # beside the valve cover
    for k in range(9):  # ribs
        z = -1.51 + k * 0.055
        block(s, (-0.200, 0.770, z), (-0.065, 0.786, z + 0.012), 'ALU', 0.004)
    turnedz(s, [(0.004, -0.030), (0.052, -0.030), (0.048, -0.024), (0.052, -0.018), (0.048, -0.012), (0.052, -0.006), (0.020, 0.0), (0.020, 0.06)], (-0.132, 0.715, -1.60), 'CHROME')
    pipe(s, [(-0.13, 0.74, -1.02), (-0.15, 0.775, -0.96), (-0.27, 0.775, -0.98), (-0.33, 0.70, -1.10)], 0.036, 'RUBBER', 40)
    pipe(s, [(-0.20, 0.72, -1.48), (-0.31, 0.745, -1.56), (-0.40, 0.72, -1.66), (-0.46, 0.68, -1.72)], 0.040, 'ALU', 40)
    return s


def turbos(two):
    s = Shape()
    spots = [((0.345, 0.625, -1.50), 0.066), ((0.345, 0.625, -1.17), 0.066)] if two else [((0.330, 0.630, -1.40), 0.105)]
    if GTR or EVO or SUPRA:
        spots = [((0.285, 0.760, -1.46), 0.058), ((0.285, 0.760, -1.15), 0.058)] if two else [((0.285, 0.752, -1.36), 0.082)]
        for at, size in spots:
            scroll(s, at, size)
            scroll(s, np.array(at) + [0, 0, 0.10 + size], size * 0.92, 'EXHAUST')
            turnedz(s, [(size * 0.35, 0.0), (size * 0.38, 0.03), (size * 0.38, 0.08), (size * 0.35, 0.10)], at, 'ALU')
            pipe(s, [np.array(at) + [0, 0, -size * 0.8], np.array(at) + [0.02, 0.01, -size * 1.4], (0.39, 0.745, at[2] - 0.19), (0.47, 0.690, -1.66)], size * 0.46, 'ALU', 40)
        pipe(s, [(0.27, 0.800, spots[0][0][2] + 0.02), (0.20, 0.832, -1.64), (0.0, 0.826, -1.70), (-0.20, 0.800, -1.72), (-0.34, 0.745, -1.70)], 0.026, 'ALU', 60)
        turnedz(s, [(0.004, -0.028), (0.024, -0.028), (0.026, 0.0), (0.024, 0.028), (0.004, 0.028)], (-0.02, 0.845, -1.70), 'CHROME', 24)  # blow-off valve
        return across(s, -0.072)
    for (at, size) in spots:
        scroll(s, at, size)
        hot = np.array(at) + [0, 0, 0.12 + size]
        scroll(s, hot, size * 0.92, 'EXHAUST')
        turnedz(s, [(size * 0.35, 0.0), (size * 0.38, 0.03), (size * 0.38, 0.09), (size * 0.35, 0.12)], at, 'ALU')
        pipe(s, [np.array(at) + [0, 0, -size * 0.8], np.array(at) + [0.02, 0.02, -size * 1.5], (0.42, 0.64, at[2] - 0.22), (0.45, 0.60, -1.78)], size * 0.48, 'ALU', 40)
    cross = [(0.33, 0.715, spots[0][0][2] + 0.02), (0.22, 0.785, -1.56), (0.0, 0.800, -1.60), (-0.20, 0.770, -1.60), (-0.30, 0.715, -1.62)]
    pipe(s, cross, 0.032, 'ALU', 60)
    for x in (0.17, -0.15):  # hoses with clamps join the pipe
        turned_at = [(0.17, 0.794, -1.572), (-0.15, 0.784, -1.603)][x < 0]
        pipe(s, [(turned_at[0] + 0.035, turned_at[1] - 0.004, turned_at[2] + 0.004), (turned_at[0] - 0.035, turned_at[1] + 0.002, turned_at[2] - 0.004)], 0.0355, 'CALIPER', 12)
    turnedz(s, [(0.004, -0.03), (0.026, -0.03), (0.028, 0.0), (0.026, 0.03), (0.004, 0.03)], (-0.02, 0.835, -1.60), 'CHROME', 24)  # blow-off valve
    return s


def covers(kind):
    """the look of another engine: its cover above the valves"""
    s = Shape()
    if kind == 1:  # four cylinders: short and low
        block(s, (-0.10, 0.712, -1.56), (0.17, 0.752, -1.12), 'PLASTIC', 0.014)
        block(s, (-0.045, 0.750, -1.50), (0.115, 0.757, -1.18), 'GLOSS', 0.003)
    elif kind == 2:
        block(s, (-0.065, 0.714, -1.60), (0.150, 0.742, -0.87), 'GLOSS', 0.010)
    elif kind == 3:  # carbon with two ribs
        block(s, (-0.13, 0.712, -1.61), (0.20, 0.758, -0.88), 'CARBON', 0.016)
        for x in (-0.05, 0.10):
            block(s, (x, 0.756, -1.56), (x + 0.022, 0.766, -0.93), 'ALU', 0.004)
    else:  # V8: two rows of valves and an intake between them
        for side in (-1, 1):
            block(s, (0.03 + side * 0.17 - 0.085, 0.690, -1.60), (0.03 + side * 0.17 + 0.085, 0.752, -0.96), 'CARBON' if kind == 5 else 'CALIPER', 0.016)
            for k in range(4):
                z = -1.52 + k * 0.155
                turnedz(s, [(0.004, -0.02), (0.020, -0.02), (0.022, 0.0), (0.020, 0.02), (0.004, 0.02)], (0.03 + side * 0.17, 0.760, z), 'ALU', 20)
        block(s, (-0.035, 0.720, -1.58), (0.095, 0.790, -0.98), 'ALU', 0.018)
        for k in range(8):
            block(s, (-0.028, 0.788, -1.545 + k * 0.068), (0.088, 0.797, -1.520 + k * 0.068), 'ALU', 0.003)
    for i in range(len(s.p)):
        s.p[i] = s.p[i] + MOVE
    return across(s, 0.043, 0.74)


def rim(style, r_out, wide, side):
    """Rim for the right side of the car, its face looks to +x. Measures of a 19 inch rim, larger ones are scaled"""
    k, w = r_out / 0.2625, wide / 0.283
    s = Shape()
    # the bed of the tyre: a skin of 5 mm, turned
    face = [(0.128, 0.2625), (0.1325, 0.2600), (0.1335, 0.2550), (0.1310, 0.2495), (0.1230, 0.2455), (0.1080, 0.2425), (0.0800, 0.2350), (0.0300, 0.2270), (-0.0600, 0.2275), (-0.1050, 0.2360), (-0.1230, 0.2450), (-0.1320, 0.2540), (-0.1320, 0.2625)]
    back = [(x * 0.985, r + 0.005) for x, r in face[1:-1]][::-1]
    prof = np.array(face + back)
    n = 160
    t = np.arange(n + 1) * 2 * np.pi / n
    rows = [np.c_[prof[:, 0] * w, prof[:, 1] * k * np.cos(a), prof[:, 1] * k * np.sin(a)] for a in t]
    s.grid(rows, 'RIM', caps=False, smooth=0.75)
    s.outward()

    def turned(profile, material, count=72, smooth=0.75):
        q = np.array(profile, float)
        at = len(s.p)
        a = np.arange(count + 1) * 2 * np.pi / count
        r = np.stack([np.c_[np.full(len(a), x), rr * np.cos(a), rr * np.sin(a)] for x, rr in q], 0)
        s.add(np.stack([r[:-1, :-1], r[1:, :-1], r[1:, 1:]], 2), material, smooth=smooth)
        s.add(np.stack([r[:-1, :-1], r[1:, 1:], r[:-1, 1:]], 2), material, smooth=smooth)
        p = np.concatenate(s.p[at:])
        n_ = np.cross(p[:, 1] - p[:, 0], p[:, 2] - p[:, 0])
        away = p.mean(1) - [-0.02, 0, 0]
        if (n_ * away).sum() < 0:
            for i in range(at, len(s.p)):
                s.p[i], s.uv[i] = s.p[i][:, ::-1], s.uv[i][:, ::-1]

    hub = {'ten': 0.058, 'mesh': 0.050, 'five': 0.066}[style] * w + (0.030 if E46 else 0.014 if GTR else 0.045 if EVO else 0.040 if SUPRA else 0)  # in front of the brake
    turned([(hub - 0.050, 0.0755), (hub - 0.010, 0.0750), (hub - 0.003, 0.0725), (hub, 0.0680), (hub, 0.0400), (hub - 0.002, 0.0362), (hub - 0.008, 0.0345), (hub - 0.008, 0.0)], 'RIM')
    # cap with the emblem
    turned([(hub - 0.008, 0.0325), (hub - 0.003, 0.0322), (hub - 0.0015, 0.0305), (hub - 0.0015, 0.0)], 'GLOSS', 48)
    a = np.arange(49) * 2 * np.pi / 48
    ring = np.c_[np.full(49, hub - 0.0008), 0.0290 * np.cos(a), 0.0290 * np.sin(a)]
    uv = np.c_[0.25 - 0.2495 * np.sin(a) * side, 0.25 - 0.2495 * np.cos(a)] * [1, 1]
    mid = np.broadcast_to([hub - 0.0008, 0, 0], (48, 3))
    s.add(np.stack([mid, ring[:-1], ring[1:]], 1), 'BADGE', np.stack([np.broadcast_to([0.25, 0.25], (48, 2)), uv[:-1], uv[1:]], 1))
    if EVO or GTR or SUPRA:  # that print is the emblem of BMW
        s.m[-1][:] = MAT['CHROME']
    p = s.p[-1]
    if np.cross(p[0, 1] - p[0, 0], p[0, 2] - p[0, 0])[0] < 0:
        s.p[-1], s.uv[-1] = p[:, ::-1], s.uv[-1][:, ::-1]
    for i in range(5):  # wheel bolts in their holes
        c = np.array([0, 0.056 * np.cos(i * 2 * np.pi / 5 + 0.314), 0.056 * np.sin(i * 2 * np.pi / 5 + 0.314)])
        rod(s, c + [hub - 0.002, 0, 0], c + [hub + 0.0008, 0, 0], 0.0125, 'GLOSS', 20)
        rod(s, c + [hub, 0, 0], c + [hub + 0.007, 0, 0], 0.0085, 'CHROME', 6)

    def spoke(points, widths, depths, crown=0.35):
        """points: (radius, angle, x of the face); a bar with slanted flanks along them"""
        q = np.array(points, float)
        c = np.c_[q[:, 2], q[:, 0] * np.cos(q[:, 1]), q[:, 0] * np.sin(q[:, 1])]
        d = np.gradient(c, axis=0)
        d /= np.linalg.norm(d, axis=1, keepdims=True)
        rows = []
        for i in range(len(q)):
            across = np.cross([1, 0, 0], d[i])
            across /= np.linalg.norm(across)
            face = np.cross(d[i], across)
            face *= np.sign(face[0])
            b, h = widths[i] / 2, depths[i]
            sec = [(-b, -0.0035), (-b + 0.0028, -0.0005), (-b * crown, 0.0), (b * crown, 0.0), (b - 0.0028, -0.0005), (b, -0.0035), (b * 0.80, -h * 0.75), (b * 0.45, -h), (-b * 0.45, -h), (-b * 0.80, -h * 0.75)]
            rows.append([c[i] + across * u + face * v for u, v in sec])
        at = len(s.p)
        s.grid(rows, 'RIM', smooth=0.82)
        s.outward(at)

    m = 18
    u = np.linspace(0, 1, m)
    edge = 0.112 * w
    lay = lambda f, e=1.7: hub - 0.001 + (edge - hub) * f ** e  # hollow face
    if style == 'ten':  # five pairs of thin bars
        for i in range(5):
            for g in (-1, 1):
                a0 = i * 2 * np.pi / 5
                spread = g * (0.215 + 0.095 * u - 0.03 * np.sin(u * np.pi))
                r = 0.058 + (0.2440 * k - 0.058) * u
                spoke(np.c_[r, a0 + spread, lay(u)], 0.0265 - 0.0065 * np.sin(u * np.pi) + 0.006 * u ** 6, 0.034 - 0.010 * u)
    elif style == 'mesh':  # ten bars that part like a Y
        for i in range(10):
            a0 = i * 2 * np.pi / 10
            v = np.linspace(0, 1, 9)
            r = 0.060 + 0.072 * v
            spoke(np.c_[r, np.full(9, a0), lay((r - 0.058) / (0.2440 * k - 0.058))], 0.0215 - 0.003 * v, np.full(9, 0.030))
            for g in (-1, 1):
                r = 0.126 + (0.2440 * k - 0.126) * u
                spoke(np.c_[r, a0 + g * (0.012 + 0.150 * u ** 0.85), lay((r - 0.058) / (0.2440 * k - 0.058))], 0.0150 + 0.004 * u ** 5, 0.027 - 0.006 * u)
    else:  # five wide blades with a groove
        for i in range(5):
            a0 = i * 2 * np.pi / 5
            r = 0.058 + (0.2440 * k - 0.058) * u
            for g in (-1, 1):
                spoke(np.c_[r, a0 + g * (0.0165 / r + 0.018 * u), lay(u, 1.45)], 0.0300 + 0.012 * u ** 2, 0.040 - 0.012 * u, 0.7)
            spoke(np.c_[r[2:], np.full(m - 2, a0), lay(u, 1.45)[2:] - 0.012], np.full(m - 2, 0.030), np.full(m - 2, 0.022))
    # valve
    c = np.array([0.104 * w, 0.236 * k * np.cos(0.63), 0.236 * k * np.sin(0.63)])
    rod(s, c, c + [0.012, -0.016 * np.cos(0.63), -0.016 * np.sin(0.63)], 0.0032, 'RUBBER', 8)
    if side < 0:
        for i in range(len(s.p)):
            s.p[i] = (s.p[i] * [-1, 1, 1])[:, ::-1]
            s.uv[i] = s.uv[i][:, ::-1]
    return s


def main():
    global CAR, E46, GTR, EVO, SUPRA
    rays = int(sys.argv[1]) if len(sys.argv) > 1 else 128
    E46, GTR = 'm3' in sys.argv[2:], 'gtr' in sys.argv[2:]
    EVO, SUPRA = 'evo' in sys.argv[2:], 'supra' in sys.argv[2:]
    CAR = os.path.join(CARS, 'mitsubishi_lancer_evo_ix_2006' if EVO else 'toyota_supra_a80_1997' if SUPRA else 'bmw_m3_e46_2003' if E46 else 'nissan_skyline_gtr_r34_1999' if GTR else 'bmw_m4_competition_2022')
    MOVE[:] = (-0.030, 0.086, 0.010) if GTR else (-0.030, 0.070, 0.010) if SUPRA else 0
    parts = read_car()
    body = Body(parts)
    dirs, few = raytrace.cosine_directions(rays), raytrace.cosine_directions(max(32, rays // 3))
    rect = np.array([-0.90, 0.90, -2.25, 2.45], np.float32)
    world = [body.p[body.t]] + [parts[w][0]['p'][parts[w][1]] + parts[w][2] for w in ('wheel_fl', 'wheel_fr', 'wheel_rl', 'wheel_rr')]
    around = np.concatenate(world).astype(np.float32)
    low_hood = lambda t: (np.abs(t[:, :, 0]) < 0.76).all(1) & (t[:, :, 1] > 0.80).all(1) & (t[:, :, 2] < -0.75).all(1)
    bay = around[~low_hood(around)]  # as it is seen: with the hood open
    if 'hood' in parts:
        v, i, _ = parts['hood']
        n = len(parts['body'][1])
        keep = np.ones(len(around), bool)
        keep[n:n + len(i)] = False
        bay = around[keep]
    records, vb, ib, nv, ni = [], [], [], 0, 0
    todo = [('splitter', splitter(body), None), ('skirts', skirts(body), None), ('lip', lip(body), None), ('wing', wing(body), None), ('diffuser', diffuser(body), None), ('canards', canards(body), None), ('cooler1', intercooler(1), None), ('cooler2', intercooler(2), None)]
    if E46 or GTR or EVO or SUPRA:
        todo += [('super', supercharger(), None), ('turbo', turbos(False), None), ('turbos', turbos(True), None)] + [('swap%d' % k, covers(k), None) for k in range(1, 6)]
    sizes = (('wheel_fl', 0.2715, 0.232, -1), ('wheel_fr', 0.2715, 0.232, 1), ('wheel_rl', 0.2715, 0.262, -1), ('wheel_rr', 0.2715, 0.262, 1)) if E46 else tuple((q, 0.2660, 0.250, 1 if q[-1] == 'r' else -1) for q in ('wheel_fl', 'wheel_fr', 'wheel_rl', 'wheel_rr')) if GTR else tuple((q, 0.2540, 0.240, 1 if q[-1] == 'r' else -1) for q in ('wheel_fl', 'wheel_fr', 'wheel_rl', 'wheel_rr')) if EVO else tuple((q, 0.2540, 0.240 if q[6] == 'f' else 0.258, 1 if q[-1] == 'r' else -1) for q in ('wheel_fl', 'wheel_fr', 'wheel_rl', 'wheel_rr')) if SUPRA else (('wheel_fl', 0.2625, 0.283, -1), ('wheel_fr', 0.2625, 0.283, 1), ('wheel_rl', 0.2745, 0.293, -1), ('wheel_rr', 0.2745, 0.293, 1))
    for i, style in enumerate(('ten', 'mesh', 'five')):
        for w, r, wide, side in sizes:
            todo.append(('rim%d_%s' % (i + 1, w[6:]), rim(style, r, wide, side), w))
    for name, shape, wheel in todo:
        p, n, m, uv = shape.arrays()
        key = np.concatenate([np.round(p.reshape(-1, 3) / 2e-5), np.round(n.reshape(-1, 3) * 512), np.round(uv.reshape(-1, 2) * 8192), np.repeat(m, 3)[:, None]], 1).astype(np.int64)
        _, first, inv = np.unique(key, axis=0, return_index=True, return_inverse=True)
        t = inv.reshape(-1, 3)
        vp, vn, vuv, vm = p.reshape(-1, 3)[first], n.reshape(-1, 3)[first], uv.reshape(-1, 2)[first], np.repeat(m, 3)[first]
        zero = np.zeros(3) if wheel is None else parts[wheel][2]
        if wheel is None:
            P = np.concatenate([bay if name.startswith(('super', 'turbo', 'swap')) else around, p.astype(np.float32)])
            box, link, order = raytrace.build_bvh(P)
            v = raytrace.sky_visibility(box, link, P[order], np.zeros(len(P), np.float32), vp.astype(np.float32), vn.astype(np.float32), dirs, 0.0, rect)
            low = high = v[:, 0]
            bent = v[:, 1:4]
        else:  # it turns: light in four positions, split into the upper and the lower half as in build_car.py
            tyre_v, tyre_i, _ = parts[wheel]
            keep = tyre_i[(tyre_v['c'][:, 1][tyre_i] != MAT['RIM']).all(1)]
            own = np.concatenate([p, tyre_v['p'][keep]])
            light, height = [], []
            for a in np.arange(4) * np.pi / 2 + 0.2:
                rot = np.array([[1, 0, 0], [0, np.cos(a), -np.sin(a)], [0, np.sin(a), np.cos(a)]])
                P = np.concatenate([world[0], own @ rot.T + zero]).astype(np.float32)
                box, link, order = raytrace.build_bvh(P)
                q = vp @ rot.T
                v = raytrace.sky_visibility(box, link, P[order], np.zeros(len(P), np.float32), (q + zero).astype(np.float32), (vn @ rot.T).astype(np.float32), few, 0.0, rect)
                light.append(v[:, 0]), height.append(q[:, 1] / (np.linalg.norm(q[:, 1:], axis=1) + 1e-6))
            light, height = np.array(light), np.array(height)
            hm, am = height.mean(0), light.mean(0)
            slope = ((height - hm) * (light - am)).sum(0) / (((height - hm) ** 2).sum(0) + 1e-6)
            low, high, bent = np.clip(am + slope * (-1 - hm), 0, 1), np.clip(am + slope * (1 - hm), 0, 1), vn
        v = np.zeros(len(vp), VERTEX)
        v['p'] = vp
        v['n'] = np.round(np.clip(octahedral(vn), -1, 1) * 32767)
        v['c'] = np.stack([np.round(np.sqrt(np.clip(low, 0, 1)) * 255), vm, np.zeros(len(vp)), np.round(np.sqrt(np.clip(high, 0, 1)) * 255)], 1)
        v['a'], v['b'] = vuv, octahedral(bent)
        records.append(struct.pack('<48s48s4I3f3f4f', name.encode(), b'', ni, t.size, nv, len(v), *vp.min(0), *vp.max(0), *zero, 0))
        vb.append(v.tobytes()), ib.append(t.astype('<u4').tobytes())
        nv, ni = nv + len(v), ni + t.size
        print('%-10s %6d triangles, light %.2f, from %s to %s' % (name, len(t), low.mean(), vp.min(0).round(3), vp.max(0).round(3)), flush=True)
    with open(os.path.join(CAR, 'tuning.gcm'), 'wb') as f:
        f.write(struct.pack('<5I', 0x4D534347, 1, len(records), nv, ni) + b''.join(records) + b''.join(vb) + b''.join(ib))
    print('tuning.gcm %.1f MB' % (os.path.getsize(os.path.join(CAR, 'tuning.gcm')) / 1e6))


if __name__ == '__main__':
    main()
