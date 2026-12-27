"""Makes what can be mounted on the Smart: the BRABUS kit and its wide version, loudspeakers in the doors, in the luggage space, in the front panel and on
the roof, spoilers, neon tubes, rims, other engines. They follow the measured body of car.gcm. Writes game/data/cars/smart_fortwo_brabus_2004/tuning.gcm.
Cones of loudspeakers (material CONE): uv.x is how far they move with the bass, uv.y 1 the cap in the middle; the direction stands where others keep their light.
usage: build_smart_parts.py [rays per point]"""
import os
import struct
import sys

import numpy as np

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import build_car as bc  # noqa: E402
import build_e46 as e46  # noqa: E402
import build_tuning as bt  # noqa: E402
import e46_cabin as cab  # noqa: E402
import raytrace  # noqa: E402
import smart_cabin  # noqa: E402
import symbols  # noqa: E402

NAME = 'smart_fortwo_brabus_2004'
CAR = os.path.join(bc.ROOT, 'game', 'data', 'cars', NAME)
MAT = bc.MAT
box, turned = e46.box, e46.turned
sheet, spline, tube, frame, put, out, move = cab.sheet, cab.spline, cab.tube, cab.frame, cab.put, cab.out, cab.move
hoop = smart_cabin.hoop
THROW = 0.006  # m, of a large cone


class Part:
    """One thing that is mounted: triangles with their material, picture coordinates and the direction in which they swing."""
    def __init__(self):
        self.t, self.n, self.m, self.uv, self.a = [], [], [], [], []
        self.holes = []  # what the shader cuts out of the panels in front of a loudspeaker: middle, radius

    def add(self, t, mat, angle=35, uv=None, axis=None, n=None):
        t = np.asarray(t, float).reshape(-1, 3, 3)
        keep = np.linalg.norm(np.cross(t[:, 1] - t[:, 0], t[:, 2] - t[:, 0]), axis=1) > 1e-10
        uv = np.zeros((len(t), 3, 2)) if uv is None else np.asarray(uv, float)
        t, uv = t[keep], uv[keep]
        self.t.append(t), self.uv.append(uv), self.m.append(np.full(len(t), MAT[mat]))
        self.n.append(bc.smooth_normals(t, angle) if n is None else np.asarray(n)[keep])
        self.a.append(np.broadcast_to(np.zeros(3) if axis is None else np.asarray(axis, float), (len(t), 3)))

    def take(self, other):
        for k in ('t', 'n', 'm', 'uv', 'a', 'holes'):
            getattr(self, k).extend(getattr(other, k))


SIGNS = None


def sign(p, f, w, h, name, lift=0.0008):
    """A print with the picture that the cabin of the car already has."""
    x0, y0, x1, y1, _ = SIGNS[name]
    t, uv = cab.quad(move(f, 0, 0, lift), w, h)
    p.add(t, 'SYMBOL', uv=np.stack([x0 + uv[..., 0] * (x1 - x0), y0 + uv[..., 1] * (y1 - y0)], -1))


def letters(p, f, w, h, name, deep=0.003):
    """Raised plate with the name of the tuner."""
    p.add(put(box((-w / 2 - 0.006, -h / 2 - 0.005, -0.004), (w / 2 + 0.006, h / 2 + 0.005, deep), 0.002), f), 'GLOSS')
    sign(p, f, w, h, name, deep + 0.0006)


def ring(profile, f, sides=56):
    return put(turned(profile, sides), f)


def speaker(p, f, r, led=False, throw=None, cap=True):
    """Loudspeaker with its middle on the plane of a frame: rim of metal, soft edge, cone, cap, screws. f: right, up, towards the listener."""
    throw = THROW * r / 0.15 if throw is None else throw
    p.holes.append((f[1], r * 0.90))
    axis = f[0][2]
    p.add(hoop([(r * 0.885, -0.006), (r * 1.0, -0.006), (r * 1.0, 0.003), (r * 0.985, 0.0065), (r * 0.93, 0.0085), (r * 0.895, 0.0060), (r * 0.885, -0.002), (r * 0.885, -0.006)], f, 72), 'CHROME', 30)
    a = np.linspace(0, 2 * np.pi, 73)

    def skin(rows, mat='CONE'):  # rows: radius, height, share of the throw, 1 for the cap
        g = np.array([[(q * np.cos(t), q * np.sin(t), z) for t in a] for q, z, *_ in rows])
        u = np.array([[(k * throw, c)] * len(a) for q, z, k, c in rows], float)
        t, uv = [], []
        for i, j, k in ((0, 0, 0),):
            q00, q10, q11, q01 = g[:-1, :-1], g[1:, :-1], g[1:, 1:], g[:-1, 1:]
            v00, v10, v11, v01 = u[:-1, :-1], u[1:, :-1], u[1:, 1:], u[:-1, 1:]
            t += [np.stack([q00, q10, q11], 2).reshape(-1, 3, 3), np.stack([q00, q11, q01], 2).reshape(-1, 3, 3)]
            uv += [np.stack([v00, v10, v11], 2).reshape(-1, 3, 2), np.stack([v00, v11, v01], 2).reshape(-1, 3, 2)]
        t, uv = np.concatenate(t), np.concatenate(uv)
        turn = np.cross(t[:, 1] - t[:, 0], t[:, 2] - t[:, 0])[:, 2] < 0  # the front looks to the listener
        t[turn], uv[turn] = t[turn][:, ::-1], uv[turn][:, ::-1]
        p.add(put(t, f), mat, 50, uv, axis)

    b = r * 0.055
    roll = [(r * (0.885 - 0.145 * k), 0.002 + b * np.sin(np.pi * k), k, 0) for k in np.linspace(0, 1, 9)]
    skin(roll)
    deep = r * 0.30
    skin([(r * 0.74, 0.002, 1, 0), (r * 0.72, -0.001, 1, 0), (r * 0.60, -deep * 0.34, 1, 0), (r * 0.45, -deep * 0.68, 1, 0), (r * 0.32, -deep * 0.92, 1, 0), (r * 0.30, -deep * 0.95, 1, 0)])
    if cap:
        skin([(r * 0.33, -deep * 0.90, 1, 1), (r * 0.31, -deep * 0.62, 1, 1), (r * 0.26, -deep * 0.40, 1, 1), (r * 0.18, -deep * 0.24, 1, 1), (r * 0.09, -deep * 0.16, 1, 1), (r * 0.004, -deep * 0.14, 1, 1)])
    for k in range(8 if r > 0.10 else 6):
        t = 2 * np.pi * (k + 0.5) / (8 if r > 0.10 else 6)
        c = move(f, r * 0.945 * np.cos(t), r * 0.945 * np.sin(t), 0.0075)
        p.add(put(turned([(0.0005, 0.0020), (r * 0.024, 0.0020), (r * 0.028, 0.0006), (r * 0.028, -0.002)], 10), c), 'GLOSS', 20)
    if led:
        w = max(r * 0.024, 0.0022)
        line = [np.array([r * 1.045 * np.cos(t), r * 1.045 * np.sin(t), 0.004]) for t in np.linspace(0, 2 * np.pi, 73)]
        p.add(put(out(tube(line, w, 8)), f), 'NEON', 60)


def tweeter(p, f, r=0.024):
    p.add(hoop([(r * 0.70, -0.004), (r, -0.004), (r, 0.004), (r * 0.90, 0.007), (r * 0.72, 0.006), (r * 0.70, 0.0), (r * 0.70, -0.004)], f, 40), 'CHROME', 30)
    p.add(ring([(0.0005, 0.007), (r * 0.30, 0.006), (r * 0.52, 0.002), (r * 0.70, 0.001)], f, 36), 'ALU', 60)


def rounded_plate(points, thick, f):
    """Flat body with the given outline (x, y) and round edges, its face towards the listener."""
    s = np.asarray(points, float)
    c = s.mean(0)
    shrink = lambda k: [(*(c + (q - c) * (1 - k / np.linalg.norm(q - c))), 0) for q in s]
    rows = []
    for k, z in ((0.0, -thick), (0.0, -0.006), (0.0025, -0.0018), (0.0065, 0.0)):
        rows.append([(x, y, z) for x, y, _ in shrink(k)])
    return put(out(bc.extrude(rows)), f)


def oval(w, h, e=0.35, n=72):
    a = np.linspace(0, 2 * np.pi, n, endpoint=False)
    return np.stack([w * np.sign(np.cos(a)) * np.abs(np.cos(a)) ** e, h * np.sign(np.sin(a)) * np.abs(np.sin(a)) ** e], 1)


class Skin:
    def __init__(self, parts, names, mats):
        p = []
        for n in names:
            v, i, _ = parts[n]
            q = v['p'][i].astype(float)
            p.append(q[np.isin(v['c'][i][:, 0, 1], [MAT[m] for m in mats])])
        p = np.concatenate(p).astype(np.float32)
        b, l, o = raytrace.build_bvh(p)
        self.s = (b, l, p[o])

    def hit(self, o, d):
        t, _ = raytrace.nearest(*self.s, np.array(o, np.float32), np.array(d, np.float32))
        return np.array(o, float) + np.array(d, float) * t if t < 9 else None


# ---------------------------------------------------------------- loudspeakers
def doors(option, parts):
    """1: three in every door, seen from the cabin; 2: three more look out through the metal of the door."""
    res = {}
    skin = Skin(parts, ('door_l', 'door_r'), ('PAINT',))
    for s, side in ((-1, 'l'), (1, 'r')):
        p = Part()
        inward = (np.stack([[0, 0, s * 1.0], [0, 1.0, 0], [-s * 1.0, 0, 0]]), np.array([s * 0.572, 0.520, -0.215]))
        shape = oval(0.215, 0.118, 0.45)
        shape[:, 1] += 0.012
        p.add(rounded_plate(shape, 0.060, inward), 'LEATHER', 40)
        p.add(put(out(tube([(*q, 0.0002) for q in np.r_[shape * [0.955, 0.925], shape[:1] * [0.955, 0.925]]], 0.0014, 6)), inward), 'SEAT', 60)
        for x, r in ((-0.105, 0.088), (0.092, 0.088)):
            speaker(p, move(inward, x * s * 1.0, 0.004, 0.0015), r, led=option == 2)
        up = (np.stack([[0, 0, s * 1.0], [0, 1.0, 0], [-s * 1.0, 0, 0]]), np.array([s * 0.606, 1.012, -0.420]))
        tweeter(p, up)
        f = move(inward, 0, -0.092, 0.001)
        sign(p, f, 0.090, 0.014, 'BRABUS')
        if option == 2:
            for z, y, r in ((-0.330, 0.640, 0.098), (-0.095, 0.625, 0.098), (0.115, 0.690, 0.066)):
                c = skin.hit((s * 1.5, y, z), (-s, 0, 0))
                d = [skin.hit((s * 1.5, y + a, z + b), (-s, 0, 0)) for a, b in ((0.03, 0), (-0.03, 0), (0, 0.03), (0, -0.03))]
                n = np.cross(d[0] - d[1], d[2] - d[3])
                n *= np.sign(n[0] * s) / np.linalg.norm(n)
                f = frame(c + n * 0.007, np.cross([0, 1.0, 0], n), np.cross(n, np.cross([0, 1.0, 0], n)))
                p.add(hoop([(0.001, -0.050), (r * 0.98, -0.050), (r * 1.10, -0.016), (r * 1.12, -0.006), (r * 1.08, -0.002), (r * 0.99, -0.002)], f, 64), 'GLOSS', 40)
                p.add(ring([(0.001, -0.046), (r * 0.90, -0.046)], f, 48), 'RUBBER')
                speaker(p, f, r, led=True)
            c = skin.hit((s * 1.5, 0.462, -0.130), (-s, 0, 0))
            f = frame(c + np.array([s * 0.002, 0, 0]), (0, 0, -s), (0, 1, 0))
            sign(p, f, 0.230, 0.036, 'BRABUS')
        res['doors%d_%s' % (option, side)] = p
    return res


def amplifier(p, f, w, h):
    """Finned box of aluminium with its plugs and a light. f: lies on the plane of the frame."""
    p.add(put(box((-w / 2, -h / 2, 0.0), (w / 2, h / 2, 0.034), 0.004), f), 'ALU')
    for k in range(int(w / 0.012)):
        x = -w / 2 + 0.008 + k * 0.012
        p.add(put(box((x - 0.0016, -h / 2 + 0.006, 0.032), (x + 0.0016, h / 2 - 0.030, 0.042), 0.0006), f), 'ALU')
    p.add(put(box((-w / 2 + 0.006, h / 2 - 0.024, 0.033), (w / 2 - 0.006, h / 2 - 0.018, 0.0375), 0.0015), f), 'NEON')
    sign(p, move(f, 0, h / 2 - 0.0095, 0.0345), 0.060, 0.0095, 'BRABUS')
    for k, m in enumerate(('REFLECTOR', 'RUBBER', 'PIPING')):
        x = -0.030 + k * 0.030
        p.add(put(out(tube(spline([(x, -h / 2, 0.018), (x, -h / 2 - 0.030, 0.020), (x + 0.01, -h / 2 - 0.050, 0.004)], 12), 0.0045, 10)), f), m, 60)


def boot(option):
    """1: a woofer in its box; 2: a wall with two large ones, amplifiers and light."""
    p = Part()
    back = lambda x, y, z: (np.eye(3), np.array([x, y, z], float))  # looks to the open flap
    floor = 0.668
    if option == 1:
        p.add(rounded_plate(oval(0.300, 0.172, 0.22), 0.250, back(0.070, floor + 0.176, 1.050)), 'CARPET', 40)
        speaker(p, back(0.070, floor + 0.178, 1.0520), 0.152, throw=0.010)
        letters(p, back(0.265, floor + 0.040, 1.0510), 0.110, 0.017, 'BRABUS')
        amplifier(p, (np.stack([[0, 0, -1.0], [0, 1.0, 0], [1.0, 0, 0]]), np.array([-0.415, floor + 0.110, 0.930])), 0.200, 0.150)
        p.add(box((-0.425, floor, 0.810), (-0.415, floor + 0.200, 1.050), 0.003), 'CARPET')
        return p
    p.add(rounded_plate(oval(0.505, 0.238, 0.16), 0.270, back(0, floor + 0.242, 1.050)), 'CARPET', 40)
    p.add(rounded_plate(oval(0.470, 0.206, 0.16), 0.006, back(0, floor + 0.244, 1.0560)), 'GLOSS', 40)
    line = np.array([(*q, 0.0) for q in oval(0.486, 0.221, 0.16)])
    p.add(put(out(tube(np.r_[line, line[:1]], 0.0042, 8)), back(0, floor + 0.243, 1.0545)), 'NEON', 60)
    for s in (-1, 1):
        speaker(p, back(s * 0.226, floor + 0.250, 1.0580), 0.186, led=True, throw=0.013)
        amplifier(p, (np.stack([[1.0, 0, 0], [0, 0, -1.0], [0, 1.0, 0]]), np.array([s * 0.240, floor + 0.482, 0.905])), 0.300, 0.160)
    letters(p, back(0, floor + 0.062, 1.0570), 0.190, 0.029, 'BRABUS')
    for y in (floor + 0.170, floor + 0.330):
        tweeter(p, back(0, y, 1.0575), 0.026)
    return p


def front(parts):
    """Four in the panel at the front, with rings of light."""
    p = Part()
    skin = Skin(parts, ('hood',), ('PAINT',))
    for x, y, r in ((-0.235, 0.782, 0.092), (0.235, 0.782, 0.092), (-0.075, 0.830, 0.058), (0.075, 0.830, 0.058)):
        d = [skin.hit((x + a, y + b, -2.0), (0, 0, 1.0)) for a, b in ((0.03, 0), (-0.03, 0), (0, 0.03), (0, -0.03))]
        c = sum(d) / 4
        n = np.cross(d[0] - d[1], d[2] - d[3])
        n *= -np.sign(n[2]) / np.linalg.norm(n)
        right = np.cross([0, 1.0, 0], n)
        f = frame(c + n * 0.008, right, np.cross(n, right))
        p.add(hoop([(0.001, -0.048), (r * 0.98, -0.048), (r * 1.10, -0.018), (r * 1.12, -0.007), (r * 1.08, -0.002), (r * 0.99, -0.002)], f, 64), 'GLOSS', 40)
        p.add(ring([(0.001, -0.044), (r * 0.90, -0.044)], f, 48), 'RUBBER')
        speaker(p, f, r, led=True)
    return p


def roof(option, parts):
    """Bar above the windscreen: four round boxes; option 2 with trumpets and lamps too."""
    p = Part()
    skin = Skin(parts, ('body',), ('SHELL',))
    z0, y0 = -0.040, 1.655
    ahead = lambda x, y, z: (np.array([[-1.0, 0, 0], [0, 1.0, 0], [0, 0, -1.0]]), np.array([x, y, z], float))
    p.add(out(tube(spline([(-0.520, y0 - 0.115, z0 + 0.04), (-0.500, y0 - 0.050, z0 + 0.02), (-0.440, y0 - 0.008, z0), (0, y0, z0), (0.440, y0 - 0.008, z0), (0.500, y0 - 0.050, z0 + 0.02), (0.520, y0 - 0.115, z0 + 0.04)], 60), 0.0150, 20)), 'CHROME', 60)
    for s in (-1, 1):
        c = skin.hit((s * 0.520, 2.0, z0 + 0.04), (0, -1.0, 0))
        y = c[1] if c is not None else 1.49
        p.add(out(tube([(s * 0.520, y - 0.004, z0 + 0.04), (s * 0.520, y + 0.004, z0 + 0.04), (s * 0.520, y + 0.0045, z0 + 0.04), (s * 0.520, y0 - 0.108, z0 + 0.04)], [0.034, 0.034, 0.020, 0.0165], 28)), 'GLOSS', 40)
    xs = (-0.360, -0.120, 0.120, 0.360)
    for x in xs:
        f = ahead(x, y0 + 0.030, z0 - 0.045)
        r = 0.098
        p.add(hoop([(0.001, -0.150), (r * 0.40, -0.146), (r * 0.80, -0.115), (r * 1.02, -0.060), (r * 1.07, -0.010), (r * 1.06, 0.004), (r * 1.00, 0.006)], f, 64), 'PAINT', 50)
        p.add(ring([(0.001, -0.050), (r * 0.94, -0.050)], f, 48), 'RUBBER')
        speaker(p, move(f, 0, 0, 0.004), r, led=True)
        p.add(out(tube([(x, y0, z0), (x, y0 - 0.026, z0)], 0.022, 20)), 'CHROME', 40)
    if option == 2:
        for x in (-0.240, 0.0, 0.240):  # lamps between them, on with the main beam
            f = ahead(x, y0 + 0.050, z0 - 0.055)
            p.add(hoop([(0.001, -0.050), (0.022, -0.046), (0.036, -0.022), (0.039, 0.0), (0.0385, 0.006), (0.035, 0.007), (0.034, 0.002)], f, 40), 'CHROME', 50)
            p.add(ring([(0.001, 0.0050), (0.020, 0.0042), (0.034, 0.0020)], f, 40), 'LED_HIGH', 60)
        for x, long_ in ((-0.115, 0.42), (-0.045, 0.34), (0.045, 0.30), (0.115, 0.38)):  # trumpets of the air horn
            y = 1.600
            k = np.linspace(0, 1, 26)
            z = 0.560 - long_ * k
            r = 0.0075 + 0.0040 * k + 0.030 * k ** 9
            p.add(hoop([(r_, -q) for q, r_ in zip(z, r)], (np.array([[-1.0, 0, 0], [0, 1.0, 0], [0, 0, -1.0]]), np.array([x, y, 0.0])), 28), 'CHROME', 60)
            p.add(ring([(0.001, -0.004), (0.034, -0.002), (0.0405, 0.002)], ahead(x, y, z[-1]), 32), 'RUBBER', 40)
            p.add(box((x - 0.013, y - 0.020, 0.545), (x + 0.013, y + 0.013, 0.580), 0.004), 'REFLECTOR')
        for z in (0.300, 0.520):
            p.add(box((-0.150, 1.580, z - 0.006), (0.150, 1.588, z + 0.006), 0.002), 'GLOSS')
            for x in (-0.140, 0.140):
                c = skin.hit((x, 2.0, z), (0, -1.0, 0))
                p.add(out(tube([(x, 1.545 if c is None else c[1], z), (x, 1.584, z)], 0.006, 12)), 'GLOSS')
    return p


# ---------------------------------------------------------------- kit
def sweep(rows, mat, p, angle=50):
    p.add(out(bc.extrude(rows)), mat, angle)


def kit(wide, parts):
    """Lip, skirts, apron with three pipes in the middle, names; the wide one also has arches screwed on, a scoop on the roof and fins."""
    res = {k: Part() for k in 'fsrthb'}
    p = res['f']
    line = lambda x: -1.2560 + 1.5 * max(abs(x) - 0.560, 0) ** 1.6 + (0.10 * max(abs(x) - 0.62, 0) / 0.05)
    xs = np.linspace(-0.668, 0.668, 97)
    grow = 0.018 if wide else 0.0
    rows, blade = [], []
    for x in xs:
        e = np.clip((0.668 - abs(x)) / 0.06, 0, 1) ** 0.5
        z = line(x)
        shape = [(0.012, 0.352), (-0.012 * e, 0.338), (-0.034 * e, 0.306), (-0.046 * e, 0.262), (-0.046 * e, 0.222), (-0.038 * e, 0.200), (-0.022 * e, 0.192), (0.040, 0.192), (0.040, 0.345)]
        rows.append([(x, y, z + d) for d, y in shape])
        reach = (0.064 + grow * 2) * e
        blade.append([(x, y - 0.006 * e, z + d) for d, y in ((0.045, 0.194), (-reach + 0.006, 0.190), (-reach, 0.186), (-reach, 0.182), (-reach + 0.008, 0.179), (0.045, 0.181))])
    sweep(rows, 'PAINT', p), sweep(blade, 'CARBON', p, 40)
    ahead = lambda x, y, z: (np.array([[-1.0, 0, 0], [0, 1.0, 0], [0, 0, -1.0]]), np.array([x, y, z], float))
    for s in (-1, 1):  # openings with a grid, daytime lamps
        f = ahead(s * 0.430, 0.262, line(0.43) - 0.0445)
        p.add(rounded_plate(oval(0.115, 0.034, 0.5), 0.02, move(f, 0, 0, 0.0030)), 'GLOSS', 40)
        for k in range(7):
            p.add(put(box((-0.105 + 0.030 * k, -0.026, 0.003), (-0.102 + 0.030 * k, 0.026, 0.0055), 0.0006), f), 'RUBBER')
        p.add(put(box((-0.095, 0.0385, -0.004), (0.095, 0.0455, 0.0055), 0.002), f), 'LED_DAY')
    letters(p, ahead(0, 0.262, line(0) - 0.0450), 0.200, 0.031, 'BRABUS')
    p = res['h']
    letters(p, frame((0, 0.7170, -1.2445), (-1.0, 0, 0), (0, 0.92, 0.39)), 0.138, 0.0215, 'BRABUS', 0.007)
    p = res['f']
    f = ahead(0, 0.552, -1.2660)  # letter in the grille
    p.add(ring([(0.001, -0.010), (0.034, -0.010), (0.034, 0.003), (0.031, 0.0045), (0.001, 0.0045)], f, 48), 'GLOSS', 30)
    sign(p, f, 0.062, 0.062, 'B', 0.0050)
    p = res['s']
    for s in (-1, 1):
        rows = []
        for z in np.linspace(-0.612, 0.590, 60):
            e = np.clip(min(z + 0.612, 0.590 - z) / 0.10, 0, 1)
            o = 0.012 * (1 - e) + (0.030 if wide else 0.0)
            shape = [(0.655, 0.342), (0.694 + o, 0.336), (0.716 + o, 0.306), (0.726 + o, 0.262), (0.722 + o, 0.214), (0.708 + o, 0.182), (0.690, 0.166), (0.600, 0.164), (0.600, 0.330)]
            rows.append([(s * x, y, z) for x, y in shape])
        at = Part()
        sweep(rows, 'PAINT', at)
        p.take(at)
        rows = [[(s * x, y, z) for x, y in ((0.62, 0.166), (0.742 + (0.030 if wide else 0), 0.162), (0.748 + (0.030 if wide else 0), 0.156), (0.742 + (0.030 if wide else 0), 0.150), (0.62, 0.152))] for z in np.linspace(-0.580, 0.560, 40)]
        sweep(rows, 'CARBON', p, 40)
        f = frame((s * (0.7265 + (0.030 if wide else 0)), 0.260, 0.050), (0, 0, -s), (0, 1, 0))
        sign(p, f, 0.300, 0.046, 'BRABUS', 0.0012)
    p = res['r']
    line = lambda x: 1.2640 - 1.4 * max(abs(x) - 0.560, 0) ** 1.6 - (0.09 * max(abs(x) - 0.62, 0) / 0.05)
    rows = []
    for x in xs:
        e = np.clip((0.668 - abs(x)) / 0.06, 0, 1) ** 0.5
        z = line(x)
        rows.append([(x, y, z + d) for d, y in [(-0.014, 0.402), (0.010 * e, 0.388), (0.032 * e, 0.348), (0.042 * e, 0.290), (0.036 * e, 0.232), (0.020 * e, 0.200), (-0.050, 0.194), (-0.050, 0.396)]])
    sweep(rows, 'PAINT', p)
    back = lambda x, y, z: (np.eye(3), np.array([x, y, z], float))
    p.add(rounded_plate(oval(0.205, 0.064, 0.32), 0.030, back(0, 0.268, line(0) + 0.0445)), 'CARBON', 40)
    pipes = (-0.112, -0.037, 0.037, 0.112) if wide else (-0.092, 0.0, 0.092)
    r = 0.0340 if wide else 0.0385
    for x in pipes:
        c = back(x, 0.266, line(0) + 0.0445)
        p.add(hoop([(r * 0.90, -0.060), (r, -0.060), (r, 0.050), (r * 1.04, 0.056), (r * 1.03, 0.060), (r * 0.93, 0.058), (r * 0.90, 0.045), (r * 0.90, -0.055), (r * 0.90, -0.060)], c, 48), 'EXHAUST', 40)
        p.add(ring([(0.001, -0.040), (r * 0.90, -0.040)], c, 40), 'RUBBER')
    for x in ((-0.50, -0.42, -0.34, -0.26, 0.26, 0.34, 0.42, 0.50) if wide else (-0.46, -0.34, 0.34, 0.46)):  # fins
        z = line(x)
        bt_plate = [(z - 0.10, 0.190), (z + 0.030, 0.214), (z + 0.050, 0.196), (z + 0.044, 0.160), (z - 0.02, 0.150), (z - 0.10, 0.158)]
        rows = [[(x + d, y, q) for q, y in bt_plate] for d in (-0.003, 0.003)]
        p.add(out(bc.extrude(rows)), 'CARBON', 30)
    p = res['t']  # on the flap
    letters(p, frame((0.330, 0.758, 1.2140), (1, 0, 0), (0, 1, 0.10)), 0.150, 0.023, 'BRABUS')
    f = frame((-0.375, 0.760, 1.2130), (1, 0, 0), (0, 1, 0.10))
    p.add(ring([(0.001, -0.006), (0.026, -0.006), (0.026, 0.002), (0.001, 0.0035)], f, 40), 'GLOSS', 30)
    sign(p, f, 0.047, 0.047, 'B', 0.0040)
    if not wide:
        del res['b']
        return res
    p = res['b']
    for s in (-1, 1):
        for z0, first, last in ((-0.906, -14, 196), (0.906, -16, 194)):
            rows = []
            for t in np.radians(np.linspace(first, last, 58)):
                e = np.clip(min(np.degrees(t) - first, last - np.degrees(t)) / 18, 0, 1) ** 0.6
                rows.append([(s * x, 0.287 + r_ * np.sin(t), z0 + r_ * np.cos(t) * (1 if s > 0 else 1)) for x, r_ in
                             ((0.660, 0.372), (0.722 + 0.012 * e, 0.374), (0.770 + 0.030 * e, 0.352), (0.782 + 0.034 * e, 0.334), (0.780 + 0.034 * e, 0.318), (0.768 + 0.030 * e, 0.312), (0.735, 0.314), (0.660, 0.322))])
            sweep(rows, 'PAINT', p, 60)
            for t in np.radians(np.linspace(first + 16, last - 16, 9)):  # screws
                n = np.array([s * 0.62, 0.78 * np.sin(t), 0.78 * np.cos(t)])
                c = np.array([s * 0.7585, 0.287 + 0.3640 * np.sin(t), z0 + 0.3640 * np.cos(t)])
                f = frame(c, np.cross([0.1, 0.9, 0.3], n), np.cross(n, np.cross([0.1, 0.9, 0.3], n)))
                p.add(put(turned([(0.0005, 0.0075), (0.0050, 0.0072), (0.0085, 0.0050), (0.0095, 0.0010), (0.0095, -0.004)], 14), f), 'CHROME', 30)
    # scoop on the roof
    rows = []
    for k in np.linspace(0, 1, 26):
        z = 0.620 + 0.360 * k
        h = 0.082 * (1 - k ** 1.8) + 0.004
        w = 0.200 * (1 - 0.45 * k ** 2)
        y = np.interp(z, [0.60, 0.75, 0.90, 1.05], [1.546, 1.537, 1.526, 1.512]) - 0.004
        rows.append([(w * np.sign(np.cos(t)) * abs(np.cos(t)) ** 0.5, y + h * max(np.sin(t), 0) ** 0.45, z) for t in np.linspace(0, np.pi, 41)])
    p.add(sheet(rows, (0, 3.0, 0.9)), 'CARBON', 50)
    rows = [[(x * 0.93, y - 0.006, z + 0.030) for x, y, z in rows[0]], [(x * 0.2, 1.565, 0.700) for x, y, z in rows[0]]]
    p.add(sheet(rows, (0, 1.58, -1)), 'RUBBER', 50)
    return res


def lip():
    p = Part()
    rows = []
    for x in np.linspace(-0.500, 0.500, 61):
        k = max(1 - (abs(x) / 0.505) ** 8, 0.02)
        z, y = 1.090 - 0.10 * (abs(x) / 0.5) ** 4, 1.498 - 0.028 * (abs(x) / 0.5) ** 3
        rows.append([(x, y - 0.004, z - 0.045), (x, y + 0.004 * k, z - 0.040), (x, y + 0.016 * k, z + 0.010), (x, y + 0.040 * k, z + 0.075), (x, y + 0.043 * k, z + 0.085), (x, y + 0.038 * k, z + 0.087), (x, y + 0.008 * k, z + 0.055), (x, y - 0.008, z + 0.020)])
    p.add(out(bc.extrude(rows)), 'CARBON', 45)
    return p


def aerofoil(p, middle, height, chord, half, angle, mat='CARBON'):
    t = (1 - np.cos(np.linspace(0, np.pi, 23))) / 2
    thick = 5 * 0.115 * (0.2969 * np.sqrt(t) - 0.1260 * t - 0.3516 * t ** 2 + 0.2843 * t ** 3 - 0.1036 * t ** 4)
    camber = -0.075 * 4 * t * (1 - t)
    loop = np.r_[np.c_[t, camber + thick], np.c_[t, camber - thick][-2:0:-1]]
    rows = []
    for x in np.linspace(-half, half, 61):
        a = np.radians(angle - 4 * bt.smoothstep(half * 0.6, half * 0.85, abs(x)))
        q = np.c_[(loop[:, 0] - 0.5) * chord, loop[:, 1] * chord]
        rows.append(np.c_[np.full(len(q), x), height + q[:, 1] * np.cos(a) + q[:, 0] * np.sin(a), middle + q[:, 0] * np.cos(a)])
    p.add(out(bc.extrude(rows)), mat, 40)


def wing(double):
    """Much too large for this car, that is the point."""
    p = Part()
    levels = ((1.735, 0.300, 11), (1.930, 0.250, 15)) if double else ((1.760, 0.300, 11),)
    half, z = 0.745, 1.090
    for y, chord, a in levels:
        aerofoil(p, z, y, chord, half, a)
    top, low = levels[-1][0] + 0.075, levels[0][0] - 0.105
    for s in (-1, 1):
        o = np.array([(z - 0.165, low + 0.060), (z - 0.120, low + 0.012), (z + 0.120, low), (z + 0.180, low + 0.030), (z + 0.195, top - 0.050), (z + 0.160, top), (z - 0.060, top - 0.010), (z - 0.150, top - 0.060)])
        p.add(out(bc.extrude([[(s * (half + d), y, q) for q, y in o] for d in (0.0, 0.007)])), 'PAINT' if double else 'CARBON', 30)
        f = frame((s * (half + 0.008), (top + low) / 2, z + 0.010), (0, 0, -s), (0, 1, 0))
        sign(p, f, 0.230, 0.035, 'BRABUS')
        x = s * 0.360  # legs from the roof
        for d in (-0.060, 0.060):
            c = np.array([x, 1.490 - 0.012 * (d > 0), 1.000 + d])
            p.add(out(tube(spline([c, c + [0, 0.06, 0.010], (x, levels[0][0] - 0.080, z + d * 0.8 - 0.01), (x, levels[0][0] - 0.020, z + d * 0.7)], 20), 0.0085, 14)), 'CHROME', 60)
        p.add(box((x - 0.030, 1.482, 0.915), (x + 0.030, 1.500, 1.080), 0.005), 'GLOSS')
    if double:
        for y, chord, a in levels:
            p.add(out(tube([(-half + 0.01, y + 0.034, z + chord * 0.47), (half - 0.01, y + 0.034, z + chord * 0.47)], 0.0050, 10)), 'NEON', 60)
        for x in (-0.250, 0.250):
            p.add(box((x - 0.004, levels[0][0], z - 0.060), (x + 0.004, levels[1][0] - 0.010, z + 0.060), 0.002), 'CARBON')
    return p


def neon():
    p = Part()
    for a, b in (((-0.585, 0.160, -0.520), (-0.585, 0.160, 0.500)), ((0.585, 0.160, -0.520), (0.585, 0.160, 0.500)), ((-0.430, 0.186, -1.165), (0.430, 0.186, -1.165)), ((-0.330, 0.188, 1.170), (0.330, 0.188, 1.170))):
        a, b = np.array(a), np.array(b)
        p.add(out(tube([a, b], 0.0085, 14)), 'NEON', 60)
        for q in (a, b):
            d = (b - a) / np.linalg.norm(b - a) * 0.012
            p.add(out(tube([q - d, q + d], 0.0115, 14)), 'GLOSS', 60)
    return p


def hayabusa():
    """Four cylinders of a motorcycle: covers, trumpets, red leads, four pipes."""
    p = Part()
    behind = lambda x, y, z: frame((x, y, z), (1, 0, 0), (0, 0, -1))
    p.add(box((-0.270, 0.440, 0.752), (0.170, 0.585, 0.952), 0.022), 'ALU')
    p.add(box((-0.250, 0.575, 0.800), (0.150, 0.622, 0.930), 0.018), 'GLOSS')
    f = behind(-0.050, 0.6225, 0.866)
    sign(p, f, 0.250, 0.060, 'HAYABUSA')
    for k in range(4):
        x = -0.200 + k * 0.100
        p.add(out(tube([(x, 0.555, 0.790), (x, 0.590, 0.772), (x, 0.612, 0.766), (x, 0.634, 0.764), (x, 0.638, 0.764)], [0.019, 0.018, 0.019, 0.028, 0.031], 26)), 'ALU', 60)
        p.add(ring([(0.001, 0.0), (0.024, 0.0)], (np.array([[1.0, 0, 0], [0, 0, -1.0], [0, 1.0, 0]]), np.array([x, 0.634, 0.764])), 24), 'RUBBER')
        p.add(out(tube(spline([(x, 0.622, 0.900), (x + 0.01, 0.640, 0.925), (x + 0.02, 0.632, 0.955), (x + 0.03, 0.560, 0.975)], 16), 0.0045, 10)), 'REFLECTOR', 60)
        p.add(out(tube(spline([(x, 0.500, 0.950), (x, 0.490, 1.000), (x * 0.6 - 0.02, 0.420, 1.030), (x * 0.3 - 0.02, 0.340, 1.036)], 20), 0.0170, 18)), 'EXHAUST', 60)
    for x in (-0.235, 0.135):
        for z in (0.815, 0.915):
            p.add(ring([(0.0005, 0.005), (0.0055, 0.0045), (0.0060, 0.0)], (np.array([[1.0, 0, 0], [0, 0, -1.0], [0, 1.0, 0]]), np.array([x, 0.6215, z])), 12), 'CHROME')
    p.add(turned([(0.004, 0), (0.062, 0), (0.066, 0.010), (0.060, 0.028), (0.030, 0.034), (0.004, 0.034)], 48) @ np.array([[0, 0, -1.0], [0, 1.0, 0], [1.0, 0, 0]]) + [0.172, 0.500, 0.850], 'GLOSS')
    return p


def four():
    p = Part()
    p.add(box((-0.270, 0.470, 0.765), (0.160, 0.600, 0.945), 0.020), 'PLASTIC')
    p.add(box((-0.235, 0.598, 0.800), (0.125, 0.612, 0.915), 0.006), 'CARBON')
    sign(p, frame((-0.055, 0.6125, 0.858), (1, 0, 0), (0, 0, -1)), 0.200, 0.031, 'BRABUS')
    for x in (-0.200, -0.103, -0.007, 0.090):
        p.add(box((x - 0.017, 0.598, 0.918), (x + 0.017, 0.626, 0.944), 0.004), 'REFLECTOR')
    return p


def turbo():
    p = Part()
    make = lambda t, m, a=35: p.add(t, m, a)
    cab.turned_ = turned
    cab.scroll(make, np.array([0.280, 0.520, 0.900]), 0.066, 'ALU')
    cab.scroll(make, np.array([0.280, 0.520, 1.015]), 0.060, 'EXHAUST')
    p.add(out(tube(spline([(0.280, 0.590, 0.890), (0.220, 0.632, 0.870), (0.0, 0.640, 0.985), (-0.230, 0.632, 0.975), (-0.330, 0.560, 0.900)], 40), 0.0230, 22)), 'ALU', 60)
    p.add(ring([(0.001, 0.030), (0.018, 0.030), (0.024, 0.024), (0.024, 0.0)], (np.array([[1.0, 0, 0], [0, 0, -1.0], [0, 1.0, 0]]), np.array([-0.060, 0.640, 0.990])), 28), 'CHROME')
    return p


def cooler():
    p = Part()
    p.add(box((0.200, 0.360, 0.770), (0.262, 0.600, 1.035), 0.010), 'ALU')
    for i in range(24):
        p.add(box((0.258, 0.372 + i * 0.0092, 0.782), (0.266, 0.3750 + i * 0.0092, 1.022)), 'ALU')
    p.add(box((-0.120, 0.606, 1.000), (0.120, 0.640, 1.040), 0.010), 'PLASTIC')
    return p


def main():
    global SIGNS
    import json
    rays = int(sys.argv[1]) if len(sys.argv) > 1 else 96
    SIGNS = json.load(open(os.path.join(bc.ROOT, 'assets', 'textures', 'smart_symbols.json')))
    bt.CAR = CAR
    parts = bt.read_car()
    todo = []
    for k in (1, 2):
        for n, p in doors(k, parts).items():
            todo.append((n, p, 'door_' + n[-1]))
        todo.append(('boot%d' % k, boot(k), 'trunk'))
        todo.append(('roof%d' % k, roof(k, parts), None))
        for n, p in kit(k == 2, parts).items():
            todo.append(('kit%d_%s' % (k, n), p, None))
    todo += [('front1', front(parts), 'hood'), ('lip', lip(), None), ('wing', wing(False), None), ('wing2', wing(True), None), ('neon', neon(), None), ('swap1', four(), 'hood_2'), ('swap6', hayabusa(), 'hood_2'), ('turbo', turbo(), 'hood_2'), ('cooler1', cooler(), 'hood_2')]
    for i, style in enumerate(('ten', 'mesh', 'five')):
        for w, side in (('fl', -1), ('fr', 1), ('rl', -1), ('rr', 1)):
            q = bt.rim(style, 0.2240, 0.186, side)
            pp, nn, mm, uv = q.arrays()
            p = Part()
            p.t, p.n, p.m, p.uv, p.a = [pp], [nn], [mm], [uv], [np.zeros((len(pp), 3))]
            todo.append(('rim%d_%s' % (i + 1, w), p, 'wheel_' + w))
    names = [n for n in parts if len(parts[n][1]) and not n.endswith('_glass') and not n.startswith('needle')]
    whole = {n: (parts[n][0]['p'][parts[n][1]] + parts[n][2]).astype(np.float32) for n in names}
    dirs, few = raytrace.cosine_directions(rays), raytrace.cosine_directions(max(32, rays // 3))
    rect = np.array([-0.72, 0.72, -1.2, 1.2], np.float32)
    records, vb, ib, nv, ni = [], [], [], 0, 0
    for name, part, on in todo:
        p, n, m, uv, ax = (np.concatenate(getattr(part, k)) for k in ('t', 'n', 'm', 'uv', 'a'))
        key = np.concatenate([np.round(p.reshape(-1, 3) / 2e-5), np.round(n.reshape(-1, 3) * 512), np.round(uv.reshape(-1, 2) * 1e5), np.repeat(m, 3)[:, None]], 1).astype(np.int64)
        _, first, inv = np.unique(key, axis=0, return_index=True, return_inverse=True)
        t = inv.reshape(-1, 3)
        vp, vn, vuv, vm, va = p.reshape(-1, 3)[first], n.reshape(-1, 3)[first], uv.reshape(-1, 2)[first], np.repeat(m, 3)[first], np.repeat(ax, 3, 0)[first]
        wheel = on if on and on.startswith('wheel') else None
        zero = parts[wheel][2] if wheel else np.zeros(3)
        away = {'trunk': ('trunk', 'trunk_2'), 'hood_2': ('hood_2', 'trunk', 'trunk_2'), 'hood': ()}.get(on, (on,))  # as it is seen: with what covers it open
        around = [q for k, q in whole.items() if k not in away and not (name.startswith('kit') and k in ('skirts_0', 'diffuser_0'))]
        if on and on.startswith('door'):  # the open door stands beside the car: only the door itself takes light away
            around = [whole[on]]
        P = np.concatenate(around + [(p + zero).astype(np.float32)])
        box_, link, order = raytrace.build_bvh(P)
        v = raytrace.sky_visibility(box_, link, P[order], np.zeros(len(P), np.float32), (vp + zero).astype(np.float32), vn.astype(np.float32), few if wheel else dirs, 0.0, rect)
        low = v[:, 0]
        if wheel:
            ring_ = np.round(np.linalg.norm(vp[:, 1:], axis=1) / 0.012).astype(int) * 64 + np.clip(np.round((vp[:, 0] + 0.2) / 0.02), 0, 31).astype(int)
            u, i = np.unique(ring_, return_inverse=True)
            low = (np.bincount(i, low) / np.bincount(i))[i]
        bent = np.where((vm == MAT['CONE'])[:, None], va, vn if wheel else v[:, 1:4])
        w = np.zeros(len(vp), bt.VERTEX)
        w['p'] = vp
        w['n'] = np.round(np.clip(bt.octahedral(vn), -1, 1) * 32767)
        lit = np.round(np.sqrt(np.clip(low, 0, 1)) * 255)
        w['c'] = np.stack([lit, vm, np.zeros(len(vp)), lit], 1)
        w['a'], w['b'] = vuv, bt.octahedral(bent)
        records.append(struct.pack('<48s48s4I3f3f4f', name.encode(), b'', ni, t.size, nv, len(w), *vp.min(0), *vp.max(0), *zero, 0))
        vb.append(w.tobytes()), ib.append(t.astype('<u4').tobytes())
        nv, ni = nv + len(w), ni + t.size
        if on:
            for c, r in part.holes:
                records.append(struct.pack('<48s48s4I3f3f4f', ('@hole_' + name).encode(), b'', 0, 0, 0, 0, *c, *c, 0, 0, 0, r))
        print('%-10s %6d triangles, light %.2f, from %s to %s' % (name, len(t), low.mean(), vp.min(0).round(3), vp.max(0).round(3)), flush=True)
    with open(os.path.join(CAR, 'tuning.gcm'), 'wb') as f:
        f.write(struct.pack('<5I', 0x4D534347, 1, len(records), nv, ni) + b''.join(records) + b''.join(vb) + b''.join(ib))
    print('tuning.gcm %.1f MB' % (os.path.getsize(os.path.join(CAR, 'tuning.gcm')) / 1e6))


if __name__ == '__main__':
    main()
