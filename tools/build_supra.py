"""Makes the Toyota Supra Twin Turbo (A80) of the game from the model of IZZ08 (CC BY 4.0): real measures, doors, hood and hatch that open, round
panels, projector lamps, the round lamps of the back, 17 inch five-spoke wheels, an own cabin with 3D instruments and three gauges, the engine
2JZ-GTE, a boot, plates, badges, baked light. Writes game/data/cars/toyota_supra_a80_1997/car.gcm.  build_supra.py [rays per point]"""
import os
import sys

import numpy as np
import shapely

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import build_car as bc  # noqa: E402
import build_e46 as e46  # noqa: E402
import build_evo as evo  # noqa: E402
import build_skyline as sky  # noqa: E402
import e46_cabin as cab  # noqa: E402
import evo_shell as shell  # noqa: E402
import raytrace  # noqa: E402
import supra_bay  # noqa: E402
import symbols  # noqa: E402

ROOT, MAT = e46.ROOT, e46.MAT
NAME = 'toyota_supra_a80_1997'
SOURCE = os.path.join(ROOT, 'assets', 'cars', NAME, 'source.glb')
OUT = os.path.join(ROOT, 'game', 'data', 'cars', NAME)
WHEELBASE = 2.550
SCALE = WHEELBASE / 354.25  # the source is in its own measure and a little too wide
RIM = 0.2159
TYRES = {'f': (0.3217, 0.235, 0.858), 'r': (0.3179, 0.255, 0.862)}  # radius, width, outer side: 235/45 and 255/40 R17
box, turned = e46.box, e46.turned
sheet, spline, tube, frame, put, out, sign, key, seam, move, knob = cab.sheet, cab.spline, cab.tube, cab.frame, cab.put, cab.out, cab.sign, cab.key, cab.seam, cab.move, cab.knob
EYE = np.array([-0.365, 1.085, 0.290])
FACE = frame((-0.3650, 0.8480, -0.3300), (1, 0, 0), (0, 1, -0.30))
PIXEL = 0.400 / 1280
DIALS = {'needle_speed': (838, 262, 180, 130, 32, 2), 'needle_rpm': (440, 262, 180, 130, 18, 2), 'needle_fuel': (158, 300, 78, 60, 4, 2), 'needle_oil': (1120, 300, 78, 60, 4, 2)}
PIVOTS = {n: np.array([(d[0] - 640) * PIXEL, (268 - d[1]) * PIXEL, 0]) @ FACE[0] + FACE[1] for n, d in DIALS.items()}


def load():
    parts = []
    for name, material, p, n in e46.read(SOURCE):
        p = (p - [0, 0, 7.075]) * [SCALE * 0.971, SCALE, SCALE] + [0, 0.6426, 0]
        n = n / (np.linalg.norm(n, axis=2, keepdims=True) + 1e-12)
        wrong = (np.cross(p[:, 1] - p[:, 0], p[:, 2] - p[:, 0]) * n.sum(1)).sum(1) < 0
        p[wrong], n[wrong] = p[wrong][:, ::-1], n[wrong][:, ::-1]
        parts.append([name, material, p, n])
    return parts


def flat(p):
    """Middle of a round thing and the way it looks."""
    q = p.reshape(-1, 3)
    c = (q.min(0) + q.max(0)) / 2
    return c, np.linalg.svd(q - q.mean(0), full_matrices=False)[2][2]


# ---- wheels
def rim(own, wide, face_x):
    """The 17 inch wheel of the Twin Turbo: five broad spokes that lean, open between them. Its face looks to -x."""
    r0 = RIM + 0.0165
    s = r0 / 0.2324
    o = face_x
    own(shell.lathe([(r * s, o - w) for r, w in ((0.2324, 0.000), (0.2324, 0.0078), (0.2314, 0.0098), (0.2294, 0.0106), (0.2272, 0.0102), (0.2256, 0.0088), (0.2242, 0.0050), (0.2215, -0.0020), (0.2170, -0.0070), (0.2110, -0.0105),
                                                 (0.2085, -0.0160), (0.2062, -0.0300), (0.2020, -0.0480), (0.1985, -0.0750), (0.1980, -0.1350), (0.2010, -0.1650), (0.2090, -wide + 0.028), (0.2160, -wide + 0.010), (0.2250, -wide), (0.2300, -wide - 0.004))], 192, (0, 0.05)), 'RIM', 40)
    dish = lambda r: o - np.interp(r, [0.0, 0.040, 0.070, 0.120, 0.170, 0.205, 0.225], [-0.0140, -0.0130, -0.0080, 0.0010, 0.0045, 0.0020, -0.0050])
    for k in range(5):
        a0 = k * 2 * np.pi / 5
        rows, back = [], []
        for r in np.linspace(0.030, 0.2185 * s, 34):
            q = (r - 0.030) / 0.19
            half = np.interp(r, [0.030, 0.060, 0.085, 0.120, 0.165, 0.200, 0.2185], [0.0195, 0.0300, 0.0285, 0.0265, 0.0290, 0.0350, 0.0470])
            a = a0 + 0.16 * q ** 1.4  # the spokes lean
            c, t = np.array([0, np.cos(a), np.sin(a)]), np.array([0, -np.sin(a), np.cos(a)])
            line = []
            for u in np.r_[np.linspace(-1, -0.82, 6), np.linspace(-0.70, 0.70, 15), np.linspace(0.82, 1, 6)]:
                crown = -0.0042 * (1 - u * u) + 0.0085 * max(abs(u) - 0.80, 0) ** 1.5 / 0.09  # round face, soft edges
                line.append(c * r + t * half * u + [dish(r) + crown, 0, 0])
            rows.append(line)
            back.append([line[-1], line[-1] + np.array([0.012, 0, 0]) - t * half * 0.05, line[-1] + np.array([0.030, 0, 0]) - t * half * 0.22, line[0] + np.array([0.030, 0, 0]) + t * half * 0.22, line[0] + np.array([0.012, 0, 0]) + t * half * 0.05, line[0]])
        own(sheet(rows, (-3, 0, 0)), 'RIM', 60)
        c = np.array([0, np.cos(a0), np.sin(a0)])
        b = np.array(back)
        t = np.array([0, -np.sin(a0), np.cos(a0)]) * 3 + c * 0.1
        own(sheet(b[:, :3], t + [o, 0, 0]), 'RIM', 50), own(sheet(b[:, 2:4], (3, 0, 0)), 'RIM', 50), own(sheet(b[:, 3:], -t + [o, 0, 0] + c * 0.2), 'RIM', 50)
    own(shell.lathe([(0.0295, o + 0.030), (0.0295, o + 0.0125), (0.0310, o + 0.0105), (0.0660, o + 0.0125), (0.0700, o + 0.0160), (0.0710, o + 0.0450)], 96, (0.05, -0.4)), 'RIM', 35)
    own(shell.lathe([(0.0292, o + 0.012), (0.0292, o + 0.0070), (0.0284, o + 0.0052), (0.0262, o + 0.0044), (0.0160, o + 0.0034), (0.0006, o + 0.0030)], 64, (0.01, -0.4)), 'RIM', 35)
    for w, h, dy in ((0.0175, 0.0115, 0), (0.0068, 0.0108, 0), (0.0110, 0.0048, 0.0062)):  # the three ovals
        e = np.linspace(0, 2 * np.pi, 49)
        own(out(tube([(o + 0.0030, dy + h * np.sin(t), w * np.cos(t)) for t in e], 0.0013, 8)), 'CHROME', 60)
    for j in range(5):
        a = (j + 0.5) * 2 * np.pi / 5
        c = np.array([0, 0.0515 * np.cos(a), 0.0515 * np.sin(a)])
        own(shell.lathe([(0.0148, o + 0.0122), (0.0138, o + 0.0116), (0.0128, o + 0.0126), (0.0126, o + 0.0160)], 32, (0.0142, -0.4)) + c, 'RIM', 40)
        own(shell.lathe([(0.0127, o + 0.0135), (0.0002, o + 0.0135)], 24, (0.005, -0.4)) + c, 'RUBBER', 40)
        own(shell.lathe([(0.0104, o + 0.0130), (0.0104, o + 0.0030), (0.0092, o - 0.0004), (0.0066, o - 0.0030), (0.0004, o - 0.0040)], 6, (0.02, o)) + c, 'CHROME', 20)
    a = 0.70
    c, w = np.array([o - 0.0020, 0.2060 * np.cos(a), 0.2060 * np.sin(a)]), np.array([-0.8, -0.6 * np.cos(a), -0.6 * np.sin(a)])
    own(out(tube([c, c + w * 0.016, c + w * 0.0162, c + w * 0.026], [0.0030, 0.0030, 0.0044, 0.0040], 14)), 'RUBBER', 40)


def wheels(B):
    centres = {}
    for part, left, f in (('wheel_fl', True, 'f'), ('wheel_fr', False, 'f'), ('wheel_rl', True, 'r'), ('wheel_rr', False, 'r')):
        radius, wide, outer = TYRES[f]
        front, shapes = f == 'f', []
        own = lambda t, m, angle=40: shapes.append((m, t, bc.smooth_normals(t, angle), False))
        own(e46.tyre(radius, RIM, wide, 176), 'TYRE')
        rim(own, wide - 0.012, -(wide / 2 - 0.0175))
        size, thick, x = (0.1615, 0.030, 0.000) if front else (0.1620, 0.016, 0.004)
        for m, t in shell.disc(size, thick, x):
            own(t, m, 35)
        bodies, name = shell.caliper(front, size, np.radians(90 if front else -90), x)
        shapes += [(m, t, bc.smooth_normals(t, 45), True) for m, t in bodies]
        centre = np.array([(-1 if left else 1) * (outer - wide / 2), radius, (-1 if front else 1) * WHEELBASE / 2])
        centres[part] = centre
        for m, p, n, on_body in shapes:
            if not left:
                p, n = (p * [-1, 1, 1])[:, ::-1], (n * [-1, 1, 1])[:, ::-1]
            B.add(p + centre, n, MAT[m], B.number('body' if on_body else part))
    return centres


# ---- outside
SIDED = {120: 'r', 122: 'l'}
RULES = {**{i: ('LAMP_INSIDE', 'body') for i in (2, 4, 85, 86, 87, 88, 89, 90, 93, 95, 96, 97, 101, 102)}, 59: ('LAMP_TURN', 'body'), 60: ('LAMP_TURN', 'body'), 61: ('RUBBER', 'trunk'), 62: ('PLASTIC', 'body'), 63: ('PLASTIC', 'trunk'),
         65: ('PLASTIC', 'hood'), 66: ('PLASTIC', 'hood'), 67: ('LAMP_TURN', 'bumper_f'), 68: ('LAMP_TURN', 'bumper_f'), 69: ('CHROME', 'door_r'), 71: ('CHROME', 'door_l'), 70: ('PAINT', 'door_r'), 72: ('PAINT', 'door_l'),
         37: ('PAINT', 'mirror_r'), 74: ('PAINT', 'mirror_l'), 36: ('MIRROR', 'mirror_r'), 73: ('MIRROR', 'mirror_l'), 75: ('EXHAUST', 'body'), 76: ('CHROME', 'bumper_f'), 77: ('CHROME', 'trunk'), 78: ('LAMP_THIRD', 'trunk'),
         79: ('HEADGLASS', 'body'), 104: ('HEADGLASS', 'body'), 80: ('RUBBER', 'body'), 105: ('RUBBER', 'body'), 92: ('RUBBER', 'body'), 103: ('RUBBER', 'body'), 107: ('RUBBER', 'body'), 115: ('RUBBER', 'body'), 106: ('RUBBER', 'body'), 108: ('RUBBER', 'body'),
         109: ('PLASTIC', 'body'), 118: ('RUBBER', 'body'), 119: ('RUBBER', 'trunk'), 110: ('PLASTIC', 'body'), 111: ('PLASTIC', 'body'), 112: ('PLASTIC', 'bumper_f'), 113: ('PLASTIC', 'bumper_f'), 114: ('RUBBER', 'bumper_f'), 116: ('PLASTIC', 'bumper_f'),
         117: ('PAINT', 'spoiler_0'), 121: ('WINDOW', 'trunk'), 123: ('WINDSCREEN', 'body'), 124: ('RUBBER', 'body'), 120: ('WINDOW', 'body'), 122: ('WINDOW', 'body')}
REAR = {81: 'LAMP_TURN', 98: 'LAMP_TURN', 82: 'LAMP_REAR', 83: 'LAMP_REAR', 99: 'LAMP_REAR', 100: 'LAMP_REAR', 84: 'LAMP_REVERSE', 94: 'LAMP_REVERSE'}


def lining(B, P, N, where, mat, lift, cabin):
    """The inner side of a panel."""
    B.add((P - N * lift)[:, ::-1], -N[:, ::-1], MAT[mat], where, cabin)


def outside(B, parts):
    lens = shapely.union_all([shapely.MultiPoint(parts[i][2].reshape(-1, 3)[:, :2]).convex_hull for i in (92, 103)])
    behind = lambda P: ~((P.mean(1)[:, 2] > 1.95) & shapely.contains_xy(lens.buffer(0.004), P.mean(1)[:, :2]))
    for i, (m, part) in RULES.items():
        P, N = parts[i][2], parts[i][3]
        if m == 'RUBBER' and i not in (92, 103):  # the seams end at the lamps
            for _ in range(4):  # long strips cross the lamp in one triangle
                near = (P[:, :, 2].max(1) > 1.95) & shapely.intersects(shapely.polygons(P[:, :, :2]), lens)
                quarter = lambda t: np.concatenate([np.stack(k, 1) for k in ((t[:, 0], t[:, 0] + t[:, 1], t[:, 0] + t[:, 2]), (t[:, 0] + t[:, 1], t[:, 1], t[:, 1] + t[:, 2]), (t[:, 0] + t[:, 2], t[:, 1] + t[:, 2], t[:, 2]), (t[:, 0] + t[:, 1], t[:, 1] + t[:, 2], t[:, 0] + t[:, 2]))])
                half = lambda t: quarter(t) * np.where(np.isin(np.arange(12).reshape(4, 3), (0, 4, 8)), 1, 0.5).repeat(len(t), 0)[..., None]
                n_ = half(N[near])
                P, N = np.concatenate([P[~near], half(P[near])]), np.concatenate([N[~near], n_ / np.linalg.norm(n_, axis=2, keepdims=True)])
            q = behind(P)
            P, N = P[q], N[q]
        where = np.full(len(P), B.number(part))
        c = P.mean(1)
        if i in SIDED:
            where[c[:, 2] < 0.652] = B.number('door_' + SIDED[i])
        if i in (79, 104):  # rear glass of the lamps is 90 and 102
            N = bc.smooth_normals(P, 40)
        if i in (90, 102):
            m = 'REARGLASS'
        if m in ('RUBBER', 'PLASTIC', 'EXHAUST', 'MIRROR'):
            B.add(P, N, MAT[m], where)
            continue
        p, n, e = shell.bend(P, N, where[:, None], 0.00020, 0.070)
        B.add(p, n, MAT[m], e[:, 0])
    P, N = parts[125][2], parts[125][3]
    u, lo, hi = evo.pieces(P)
    q = behind(P) | (np.bincount(u)[u] > 1000)
    P, N, u = P[q], N[q], u[q]
    c, n = P.mean(1), N.mean(1)
    where = np.full(len(P), B.number('body'))
    mat = np.full(len(P), MAT['PAINT'])
    for j in range(len(lo)):
        q, size = u == j, hi[j] - lo[j]
        side = 'l' if lo[j][0] + hi[j][0] < 0 else 'r'
        if q.sum() > 30000:
            main = q
        elif q.sum() > 4000:
            where[q], hood = B.number('hood'), q
        elif q.sum() > 3000:
            where[q], hatch = B.number('trunk'), q
        elif q.sum() > 1000 or q.sum() == 304:
            where[q] = B.number('door_' + side)
        elif q.sum() == 214:
            where[q] = B.number('trunk')
    x, y, z = c.T
    housing = np.zeros(len(P), bool)
    for axle in (-1.275, 1.275):
        r = np.hypot(y - 0.32, z - axle)
        inward = -(n[:, 1] * (y - 0.32) + n[:, 2] * (z - axle)) / (r + 1e-6)
        housing |= main & (r < 0.45) & (y < 0.80) & (z > -1.70) & ((np.abs(x) < 0.60) | (inward > 0.55))
    under = main & (n[:, 1] < -0.85) & (y < 0.235)
    mat[housing | under] = MAT['PLASTIC']
    skin = main & ~housing & ~under
    where[skin & (((z < -1.543) & (y < 0.564)) | (z < -1.84))] = B.number('bumper_f')
    where[skin & (z > 2.052 - 0.133 * np.clip(y - 0.27, 0, 0.6))] = B.number('bumper_r')
    p, m_, e = shell.bend(P, N, np.stack([mat, where], 1), 0.00010, 0.050)
    print('body: %d triangles from %d' % (len(p), len(P)))
    B.add(p, m_, e[:, 0], e[:, 1])
    # inner sides: roof, pillars and quarters in the cabin, the rest dark
    roof = main & (y > 0.86) & (z > -0.72)
    lining(B, P[roof], N[roof], where[roof], 'CLOTH', 0.014, True)
    rest = skin & ~roof & (y > 0.24)
    rest[rest] = ~((P[rest][:, :, 2].max(1) > 1.95) & shapely.intersects(shapely.polygons(P[rest][:, :, :2]), lens.buffer(0.045)))  # nothing may stick out beside the lamps
    lining(B, P[rest], N[rest], where[rest], 'PLASTIC', 0.006, False)
    for q, k, lift in ((hood, 0.25, 0.016), (hatch, 0.1, 0.006)):
        up = q & (n[:, 1] > k)
        p, m_ = P[up], N[up]
        mid = p.reshape(-1, 3).mean(0)
        lining(B, (p - mid) * ([0.985, 1, 0.985] if q is hood else [1, 1, 1]) + mid, m_, where[up], 'PLASTIC', lift, False)
    # the large cooler behind the opening
    B.make(box((-0.330, 0.250, -2.030), (0.330, 0.490, -1.985), 0.012), 'ALU', 'cooler_0', False)
    for k in range(18):
        B.make(box((-0.320, 0.258 + k * 0.0128, -2.0345), (0.320, 0.2615 + k * 0.0128, -2.029), 0.0), 'ALU', 'cooler_0', False)
    q = parts[114][2]
    B.make(shell.mesh(q + [0, 0, 0.010]), 'PLASTIC', 'bumper_f', False, angle=20)
    lamps(B, parts)
    return P[hood], P[housing | under], hood


def lamps(B, parts):
    marks = {}
    for i in (1, 3):  # three round lamps in every niche
        P = parts[i][2]
        u, lo, hi = evo.pieces(P)
        big = sorted([j for j in range(len(lo)) if (hi[j] - lo[j]).max() > 0.05], key=lambda j: abs(lo[j][0] + hi[j][0]))
        for kind, j in zip(('high', 'low', 'turn'), big):
            c, way = flat(P[u == j])
            way = way * -np.sign(way[2])
            r = np.ptp(P[u == j].reshape(-1, 3)[:, 0]) / 2
            x = np.cross([0, 1.0, 0], way)
            f = frame(c + way * 0.004, x, np.cross(way, x))
            f = f if f[0][2] @ way > 0 else (f[0] * np.array([[-1], [1], [-1]]), f[1])
            on = lambda t, m, angle=50: B.make(put(t, f), m, cabin=False, angle=angle)
            z = lambda *k: shell.lathe(*k)[..., [1, 2, 0]]
            on(z([(r * 1.10, 0.004), (r * 1.10, 0.0105), (r * 1.05, 0.0130), (r * 0.99, 0.0115), (r * 0.965, 0.0060)], 72, (r, 1)), 'CHROME')
            if kind == 'low':  # projector
                d = r * 0.66
                on(z([(r * 0.97, 0.0070), (r * 0.90, 0.0010), (d + 0.0040, -0.0030)], 72, (r * 0.8, 1)), 'CHROME')
                on(z([(d * np.cos(a), 0.006 + d * 0.50 * np.sin(a)) for a in np.linspace(0, np.pi / 2 * 0.97, 16)], 64, (0.01, 1)), 'LED_LOW')
                on(z([(d + 0.0002, -0.004), (d + 0.0002, 0.0070), (d + 0.0024, 0.0088), (d + 0.0050, 0.0075), (d + 0.0058, -0.006)], 64, (d + 0.003, 1)), 'LAMP_INSIDE', 40)
            else:  # pressed reflector with its bulb
                bowl = [(r * q, 0.0060 - 0.020 * (1 - q ** 2)) for q in np.linspace(0.97, 0.20, 12)]
                on(z(bowl, 72, (r * 0.5, 1)), 'CHROME', 30)
                for a in np.arange(0, 2 * np.pi, np.pi / 6):
                    on(out(tube([(np.cos(a) * r * q, np.sin(a) * r * q, 0.0063 - 0.020 * (1 - q ** 2)) for q in np.linspace(0.93, 0.30, 8)], 0.0006, 6)), 'CHROME')
                on(z([(r * 0.24, -0.016), (r * 0.24, 0.0010), (r * 0.18, 0.0050), (0.0003, 0.0070)], 32, (r, 1)), 'LED_HIGH' if kind == 'high' else 'LAMP_TURN')
                if kind == 'high':
                    on(shell.ring(np.array([0, 0, 0.0080]), r * 0.90, 0.0014, (0, 0, 1)), 'LED_DAY')
            marks[kind, 'l' if c[0] < 0 else 'r'] = c + way * 0.01
    for i, m in REAR.items():
        c, way = flat(parts[i][2])
        way = way * np.sign(way[2])
        q = parts[i][2].reshape(-1, 3)
        r = np.ptp(q[:, 0]) / 2
        x = np.cross([0, 1.0, 0], way)
        f = frame(c, x, np.cross(way, x))
        f = f if f[0][2] @ way > 0 else (f[0] * np.array([[-1], [1], [-1]]), f[1])
        B.make(put(shell.lens(np.zeros(3), r * 0.985, r * 0.16, 9), f), m, cabin=False, angle=60)
        B.make(put(shell.ring(np.array([0, 0, 0.001]), r * 1.02, 0.0024, (0, 0, 1)), f), 'CHROME', cabin=False, angle=60)
        print('rear lamp', i, m, c.round(3), round(r, 3), way.round(2))
    lamps.marks = marks


def badges(B):
    outer = np.concatenate([p for p, m, q in zip(B.p, B.mat, B.part) if not bc.glassy(m[0]) and q[0] != B.number('spoiler_0')])
    for name, at, half, part in (('SUPRA', (0.300, 0.728, 2.40), (0.070, 0.0125), 'bumper_r'), ('TOYOTA', (-0.300, 0.728, 2.40), (0.062, 0.0110), 'bumper_r')):
        t, uv = e46.on_surface(outer, at, (0, 0, -1), (1, 0, 0), (0, 1, 0), half, 0.0022, (0, 0, 1, 1))
        cab.SIGNS.append((name, half[0] * 2000, half[1] * 2000, t, uv, part, False))
    e46.plates(B, outer, (('bumper_f', (0, 0.262, -2.40), (0, 0, 1), (-1, 0, 0)), ('bumper_r', (0, 0.605, 2.38), (0, 0, -1), (1, 0, 0))))


def picture(name, w, h):
    name = name.strip()
    p = symbols.Pen(w, h)
    chrome, black = (214, 216, 220), (24, 24, 26)
    if name in ('GT-R', 'SUPRA'):
        p.text('SUPRA', w=0.97 * w, h=0.90 * h, c=chrome)
    elif name == 'TOYOTA':
        p.text('TOYOTA', w=0.97 * w, h=0.90 * h, c=chrome)
    elif name == 'TWIN CAM':
        p.text('TOYOTA', 0.5 * w, 0.28 * h, 0.62 * w, 0.44 * h, chrome)
        p.text('TWIN CAM 24 VALVE   TURBO', 0.5 * w, 0.76 * h, 0.95 * w, 0.32 * h, chrome)
    elif name == '2JZ-GTE':
        p.text('2JZ-GTE', w=0.96 * w, h=0.86 * h, c=black)
    elif name == 'JZA80':
        for k, t in enumerate(('TOYOTA MOTOR CORPORATION', 'JZA80   2JZ-GTE', '2997 ccm   243 kW', 'MADE IN JAPAN')):
            p.text(t, y=h * (0.15 + 0.235 * k), w=0.92 * w, h=0.16 * h, c=black)
    elif name == 'ovals':
        import math
        for x, y, a, b in ((0.5, 0.5, 0.47, 0.44), (0.5, 0.5, 0.17, 0.43), (0.5, 0.29, 0.30, 0.20)):
            p.line([((x + a * math.cos(t)) * w, (y + b * math.sin(t)) * h) for t in np.linspace(0, 2 * math.pi, 60)], 0.055 * w, chrome)
    elif name == 'gears6':  # Getrag V160: reverse on the right, back
        x, y, t = (0.24, 0.48, 0.72), (0.30, 0.70), 0.035 * w
        for a in x:
            p.line([(a * w, y[0] * h), (a * w, y[1] * h)], t)
        p.line([(x[0] * w, h / 2), (0.92 * w, h / 2)], t)
        p.line([(0.92 * w, y[1] * h), (0.92 * w, h / 2)], t)
        for a, n in zip(x, ((1, 2), (3, 4), (5, 6))):
            p.text(str(n[0]), a * w, 0.16 * h, 0.2 * w, 0.17 * h)
            p.text(str(n[1]), a * w, 0.85 * h, 0.2 * w, 0.17 * h)
        p.text('R', 0.92 * w, 0.85 * h, 0.14 * w, 0.17 * h)
    elif name == 'radio8':
        p.text('TOYOTA', 0.13 * w, 0.24 * h, 0.20 * w, 0.22 * h, (150, 152, 156))
        p.text('CD 1  TR 08', 0.56 * w, 0.52 * h, 0.52 * w, 0.52 * h, (90, 220, 140))
        p.text('ST', 0.90 * w, 0.30 * h, 0.08 * w, 0.24 * h, (90, 220, 140))
    elif name == 'battery':
        p.box(0, 0, w, h, 0.05 * h, (24, 84, 44))
        p.text('12V 60Ah', 0.5 * w, 0.32 * h, 0.80 * w, 0.30 * h)
        p.text('+             -', 0.5 * w, 0.72 * h, 0.84 * w, 0.30 * h)
    else:
        return cab.picture(name, w, h)
    return p.im.resize((p.im.width // symbols.OVER, p.im.height // symbols.OVER), symbols.Image.LANCZOS)


# ---- cabin
def moved(B, make, way, shift):
    """Builds something of another car and brings it to the measures of this one."""
    a, b = len(B.p), len(cab.SIGNS)
    make()
    for i in range(a, len(B.p)):
        p = B.p[i] = B.p[i] * way + shift
        most = np.interp(p[..., 1], [0.78, 0.89], [0.800, 0.728])  # the door of this car leans in above
        p[..., 0] = np.clip(p[..., 0], -most, most)
    cab.SIGNS[b:] = [(n, w, h, t * way + shift, *more) for n, w, h, t, *more in cab.SIGNS[b:]]


def cabin(B, parts):
    def soft(i, m, angle=55, part='body', longest=0.08):
        P = parts[i][2]
        if m == 'BY':  # the upper side of the dashboard is dark, below the knees another cloth
            y, n = P.mean(1)[:, 1], parts[i][3].mean(1)
            m = np.where((y < 0.60) & (np.abs(P.mean(1)[:, 0] - 0.05) > 0.22) & (n[:, 2] > 0.3), MAT['PLASTIC'], MAT['TRIM'])
        else:
            m = np.full(len(P), MAT[m])
        p, n, e = shell.bend(P, bc.smooth_normals(P, angle), m[:, None], 0.00030, longest)
        B.add(p, n, e[:, 0], B.number(part), True)
    soft(52, 'BY'), soft(49, 'PLASTIC'), soft(48, 'TRIM'), soft(43, 'TRIM', 40)
    for i in (53, 54, 55, 56, 57, 58):
        soft(i, 'SEAT', 60)
    for i in (40, 41, 42, 45):
        soft(i, 'PLASTIC', 40)
    for i in (39, 44):
        soft(i, 'RUBBER', 40)
    for i in (47,):
        soft(i, 'PLASTIC', 40)
    cab.box_, cab.turned_ = box, turned
    q = parts[43][2].reshape(-1, 3)
    f = frame(((q[:, 0].min() + q[:, 0].max()) / 2, 1.1585, q[:, 2].max() + 0.0006), (1, 0, 0.05), (0, 1, 0.05))
    t, uv = cab.quad(f, 0.158, 0.040)
    B.make(t, 'MIRROR')
    floor(B)
    instruments(B)
    middle(B, np.concatenate([parts[52][2], parts[48][2]]))
    helm(B, parts[51][2])
    for s in (-1, 1):
        moved(B, lambda: sky.door_card(B, s), np.array([1.0, 0.985, 1.020]), np.array([-s * 0.006, 0.0, 0.070]))
    fittings(B)


def floor(B):
    height = lambda x, z: 0.262 + 0.105 * np.clip((0.185 - abs(x)) / 0.075, 0, 1) ** 0.8 + (0.05 * np.clip((z - 0.52) / 0.12, 0, 1)) + 0.10 * np.clip((-0.56 - z) / 0.14, 0, 1) ** 1.3
    B.make(sheet([[(x, height(x, z), z) for x in np.linspace(-0.700, 0.700, 71)] for z in np.linspace(-0.715, 0.800, 60)], (0, 3, 0)), 'CARPET', angle=60)
    B.make(sheet([[(x * np.interp(y, [0.70, 0.87], [1, 0.86]), y, -0.700) for x in np.linspace(-0.725, 0.725, 12)] for y in np.linspace(0.20, 0.865, 10)], (0, 0.6, 3)), 'CARPET')
    B.make(sheet([[(x, 0.300, z) for x in np.linspace(-0.70, 0.70, 12)] for z in np.linspace(0.70, 1.20, 6)], (0, 3, 1)), 'CARPET')
    for s in (-1, 1):
        B.make(sheet([[(s * x, y, z) for x, y in ((0.690, 0.255), (0.700, 0.300), (0.712, 0.312), (0.745, 0.314), (0.790, 0.304), (0.815, 0.285))] for z in np.linspace(-0.62, 0.74, 20)], (0, 1.2, 0)), 'PLASTIC', angle=40)
        a, b = sorted((s * 0.716, s * 0.724))
        B.make(box((a, 0.255, -0.715), (b, 0.800, -0.600), 0.002), 'PLASTIC')  # beside the feet
        a, b = sorted((s * 0.692, s * 0.722))
        B.make(box((a, 0.262, 0.690), (b, 0.850, 0.770), 0.010), 'TRIM')  # pillar behind the door
    for x, w, h in ((-0.480, 0.026, 0.034), (-0.375, 0.026, 0.034), (-0.265, 0.018, 0.062)):  # pedals
        f = frame((x, 0.400 if h < 0.05 else 0.375, -0.560), (1, 0, 0), (0, 1, -0.55))
        B.make(put(box((-w, -h, -0.006), (w, h, 0.004), 0.004), f), 'ALU')
        for k in range(5):
            y = -h * 0.72 + k * h * 0.36
            B.make(put(box((-w * 0.78, y - 0.0028, 0.003), (w * 0.78, y + 0.0028, 0.0062), 0.0014), f), 'RUBBER')
        B.make(out(tube([(x, 0.405, -0.570), (x, 0.520, -0.640), (x, 0.640, -0.655)], 0.0065, 10)), 'PLASTIC')


def instruments(B):
    f = FACE
    make = lambda t, mat, part, uv, angle: B.make(t, mat, part, uv=uv, angle=angle)
    plate = shapely.union_all([shapely.Point(x, y).buffer(r, 40) for x, y, r in ((440, 268, 208), (838, 268, 208), (158, 300, 104), (1120, 300, 104))]).buffer(70).buffer(-60)
    plate = shapely.Polygon(plate.exterior)
    cab.dial_set(make, f, PIXEL, DIALS, plate.simplify(0.8), 0.9, 'CHROME', 0.7)
    edge = np.array(plate.exterior.segmentize(12).coords)[:-1]
    n = np.roll(edge, -1, 0) - np.roll(edge, 1, 0)
    n = np.stack([n[:, 1], -n[:, 0]], 1) / np.linalg.norm(n, axis=1)[:, None]
    n *= np.sign((n * (edge - edge.mean(0))).sum())
    rows = []
    for d, z in ((0.0, -0.004), (4, 0.012), (10, 0.026), (18, 0.034), (30, 0.036), (42, 0.030), (50, 0.012), (54, -0.022)):  # the hood around the dials
        q = edge + n * d
        lean = np.where(q[:, 1] < 268, 1.0, 0.45)  # it reaches out above
        rows.append(np.stack([(q[:, 0] - 640) * PIXEL, (268 - q[:, 1]) * PIXEL, z * lean], 1))
    g = np.array(rows)
    mid = np.array([0, 0, 0.018])
    a, b, c, d = g[:-1], g[1:], np.roll(g, -1, 1)[1:], np.roll(g, -1, 1)[:-1]
    t = np.concatenate([np.stack([a, b, c], 2).reshape(-1, 3, 3), np.stack([a, c, d], 2).reshape(-1, 3, 3)])
    inner = np.zeros((*a.shape[:2], 2), bool)
    inner[:3] = True
    inner = inner.transpose(2, 0, 1).reshape(-1)
    k = np.cross(t[:, 1] - t[:, 0], t[:, 2] - t[:, 0])
    want = np.where(inner[:, None], (mid - t.mean(1)) * [1, 1, 0.2], (t.mean(1) - mid) * [1, 1, 1.0])
    turn = (k * want).sum(1) < 0
    t[turn] = t[turn][:, ::-1]
    B.make(put(t, f), 'TRIM', angle=50)
    x0, y0, x1, y1 = plate.bounds
    B.make(put(box(((x0 - 640) * PIXEL, (268 - y1) * PIXEL, -0.030), ((x1 - 640) * PIXEL, (268 - y0) * PIXEL, -0.022)), f), 'PLASTIC')


def middle(B, dash):
    """The console leans to the driver: vents, three gauges, radio, climate, switches, gear lever, hand brake."""
    n = np.array([-0.50, 0.03, 0.86])
    n /= np.linalg.norm(n)
    r = np.cross([0, 1.0, 0], n)
    r /= np.linalg.norm(r)
    f = frame((0.048, 0.690, -0.285), r, np.cross(n, r))
    bx, lk, od = raytrace.build_bvh(dash.astype(np.float32))
    T = dash[od].astype(np.float32)
    lift = []
    for x in np.linspace(-0.080, 0.080, 9):
        for y in np.linspace(-0.150, 0.140, 15):
            o = np.array([x, y, 0.30]) @ f[0] + f[1]
            t, _ = raytrace.nearest(bx, lk, T, o.astype(np.float32), (-f[0][2]).astype(np.float32))
            lift.append((0.30 - t, x, y))
    h = np.array(lift)
    print('console: surface', np.percentile(h[:, 0], [5, 50, 90, 100]).round(3))
    f = move(f, 0, 0, np.percentile(h[:, 0], 88) + 0.004)
    middle.frame = f
    B.make(put(box((-0.094, -0.165, -0.060), (0.094, 0.152, 0.0), 0.010), f), 'TRIM')
    B.make(put(box((-0.086, -0.156, -0.004), (0.086, 0.144, 0.0020), 0.0018), f), 'PLASTIC')
    for x in (-0.043, 0.043):
        cab.vent(B, box, move(f, x, 0.1165, 0.012), 0.070, 0.038)
    key(B, f, 0, 0.0770, 0.030, 0.0120, 'hazard', lift=0.0020, up=0.0032, fill=0.80, wide=0.44)
    for x, name in ((-0.052, 'foglamp'), (0.052, 'reardefrost')):
        key(B, f, x, 0.0770, 0.030, 0.0120, name, lift=0.0020, up=0.0030, fill=0.66, wide=0.44)
    g = move(f, 0, 0.0345, 0.0020)  # the three gauges are one picture that the game draws
    B.make(put(box((-0.084, -0.0315, -0.004), (0.084, 0.0315, 0.0018), 0.0016), g), 'GLOSS')
    t, uv = cab.quad(move(g, 0, 0, 0.0024), 0.1600, 0.0582)
    B.make(t, 'SCREEN_MID', uv=uv)
    g = move(f, 0, -0.0300, 0.0020)  # radio
    B.make(put(box((-0.084, -0.0270, -0.006), (0.084, 0.0270, 0.0030), 0.0025), g), 'PLASTIC')
    B.make(put(box((-0.045, 0.0005, 0.002), (0.055, 0.0205, 0.0040), 0.0012), g), 'GLOSS')
    sign(B, g, 0.005, 0.0105, 0.094, 0.0175, 'radio8', lift=0.0043)
    for k in range(6):
        key(B, g, -0.036 + k * 0.0178, -0.0148, 0.0155, 0.0095, str(k + 1), lift=0.0030, up=0.0025, fill=0.62)
    for x, name in ((-0.0640, 'VOL'), (0.0715, 'TUNE')):
        knob(B, turned, move(g, x, 0.004, 0.0028), 0.0100, 0.012)
        sign(B, g, x, -0.0145, 0.014, 0.0036, name, lift=0.0034)
    g = move(f, 0, -0.0900, 0.0020)  # climate: three large knobs
    for x, name in ((-0.0560, 'fan'), (0, 'TEMP'), (0.0560, 'airflow')):
        sign(B, g, x, 0, 0.0480, 0.0480, 'dots', lift=0.0004)
        knob(B, turned, move(g, x, 0, 0.0002), 0.0165, 0.018)
        sign(B, g, x, 0.0262, 0.012 if name != 'TEMP' else 0.018, 0.0062, name, lift=0.0006)
    for k, name in enumerate(('A/C', 'recirculate', 'defrost')):
        key(B, f, -0.052 + k * 0.052, -0.1330, 0.034, 0.0140, name, lift=0.0020, up=0.0030, fill=0.56, wide=0.52)
    # gear lever on its leather, hand brake, ash tray and switches on the tunnel
    top, z0 = 0.512, -0.115
    B.make(box((-0.078, 0.440, -0.205), (0.068, top, 0.020), 0.012), 'TRIM')
    B.make(out(bc.extrude([[(-0.005 + w * np.sign(np.cos(a)) * abs(np.cos(a)) ** 0.6, y, z0 + d * np.sign(np.sin(a)) * abs(np.sin(a)) ** 0.6) for a in np.linspace(0, 2 * np.pi, 48, endpoint=False)]
                           for y, w, d in ((top - 0.002, 0.050, 0.066), (top + 0.004, 0.046, 0.061), (top + 0.010, 0.036, 0.046), (top + 0.016, 0.039, 0.049), (top + 0.026, 0.029, 0.034), (top + 0.032, 0.031, 0.036), (top + 0.044, 0.020, 0.022), (top + 0.050, 0.021, 0.023), (top + 0.066, 0.012, 0.012))])), 'LEATHER', angle=50)
    e = np.linspace(0, 2 * np.pi, 49)
    B.make(out(tube([(-0.005 + 0.052 * np.sign(np.cos(a)) * abs(np.cos(a)) ** 0.6, top + 0.001, z0 + 0.068 * np.sign(np.sin(a)) * abs(np.sin(a)) ** 0.6) for a in e], 0.0024, 8)), 'CHROME', angle=60)
    B.make(out(tube([(-0.005, top + 0.050, z0), (-0.005, top + 0.092, z0 + 0.004)], 0.0070, 16)), 'CHROME')
    c = np.array([-0.005, top + 0.108, z0 + 0.005])
    a = np.linspace(-np.pi / 2, np.pi / 2, 20)
    B.make(turned([(max(0.0225 * np.cos(q), 0.0004), 0.0255 * np.sin(q)) for q in a], 48) @ np.array([[1.0, 0, 0], [0, 0, -1.0], [0, 1.0, 0]]) + c, 'LEATHER', angle=60)
    sign(B, frame(c + [0, 0.0262, 0], (1, 0, 0), (0, 0, -1)), 0, 0, 0.0230, 0.0200, 'gears6', lift=0.0002)
    line = spline([(0.040, 0.500, 0.260), (0.040, 0.545, 0.180), (0.040, 0.575, 0.080), (0.040, 0.585, 0.030)], 24)
    B.make(out(tube(line, np.interp(np.linspace(0, 1, len(line)), [0, 0.35, 0.45, 0.95, 1], [0.0090, 0.0090, 0.0145, 0.0150, 0.0100]), 20)), 'LEATHER', angle=60)
    B.make(out(tube([line[-1], line[-1] + [0, 0.001, -0.010]], 0.0065, 14)), 'CHROME')
    g = frame((-0.040, 0.5135, 0.130), (1, 0, 0), (0, 0, -1))
    for k, name in enumerate(('mirrorside', 'dimmer')):
        B.make(box((-0.058, 0.500, 0.075), (-0.020, 0.5125, 0.185), 0.004), 'PLASTIC') if k == 0 else None
        key(B, g, 0, 0.022 - 0.040 * k, 0.026, 0.030, name, lift=0.0, up=0.0034, fill=0.40, wide=0.60)


def helm(B, P):
    """Steering wheel: the source, made round, with leather, seams and the sign."""
    q = P.reshape(-1, 3)
    far = q[np.linalg.norm(q - q.mean(0), axis=1) > 0.185]
    hub = far.mean(0)
    for _ in range(4):
        way = np.linalg.svd(far - hub, full_matrices=False)[2][2]
        way *= np.sign(way[2])
        hub = hub - ((hub - far.mean(0)) @ way) * way
        hub[0] = (q[:, 0].min() + q[:, 0].max()) / 2
    r = np.array([1.0, 0, 0])
    way[0] = 0
    way /= np.linalg.norm(way)
    u = np.cross(way, r)
    d = (q - hub) @ u
    hub = hub + u * (d.min() + d.max()) / 2
    f = (np.stack([r, u, way]), hub)
    helm.axis, helm.hub = way, hub
    k = (P - hub) @ f[0].T
    away = np.linalg.norm(k.mean(1)[:, :2], axis=1)
    R0 = np.linalg.norm(k.reshape(-1, 3)[:, :2], axis=1).max()
    print('steering wheel', hub.round(4), way.round(3), 'outer radius', R0.round(4))
    mat = np.full(len(P), MAT['LEATHER'])
    p, n, e = shell.bend(P, bc.smooth_normals(P, 50), mat[:, None], 0.00012, 0.03)
    B.add(p, n, e[:, 0], B.number('steering'), True)
    v = k.reshape(-1, 3)
    ring = v[np.linalg.norm(v[:, :2], axis=1) > R0 - 0.014]
    R, T, z = R0 - 0.0150, 0.0152, (ring[:, 2].min() + ring[:, 2].max()) / 2
    for t0, t1 in ((25, 155), (205, 240), (300, 335)):
        ts = np.radians(np.linspace(t0, t1, 90))
        a = np.pi - 0.75
        line = np.array([((R + T * np.cos(a)) * np.cos(t), (R + T * np.cos(a)) * np.sin(t), T * np.sin(a) + z) for t in ts])
        up = np.array([(np.cos(a) * np.cos(t), np.cos(a) * np.sin(t), np.sin(a)) for t in ts])
        for side in (-1, 1):
            seam(B, put(line, f), up @ f[0], ('black',), 'steering', 0.0056, 0.0050, 0.00042, 0.95 * side)
    pad = v[np.linalg.norm(v[:, :2], axis=1) < 0.03][:, 2].max()
    sign(B, f, 0, 0.004, 0.0480, 0.0320, 'ovals', 'steering', pad + 0.0016)
    sign(B, f, 0, -0.0430, 0.0260, 0.0046, 'AIRBAG', 'steering', v[np.linalg.norm(v[:, :2] + [0, 0.043], axis=1) < 0.03][:, 2].max() + 0.0014)
    for s in (-1, 1):  # levers of the lamps and the wipers
        a = hub - way * 0.045
        B.make(out(tube([a + [s * 0.030, 0, 0], a + [s * 0.110, 0.012, 0.006], a + [s * 0.165, 0.020, 0.016]], [0.0070, 0.0062, 0.0085], 14)), 'PLASTIC')


def fittings(B):
    for s in (-1, 1):
        f = frame((s * 0.270, 1.192, 0.090), (1, 0, -s * 0.06), (0, -0.25, -0.97))  # visors
        B.make(put(box((-0.130, -0.058, -0.005), (0.130, 0.058, 0.006), 0.005), f), 'CLOTH')
        line = spline([(s * 0.600, 1.020, 0.760), (s * 0.645, 0.940, 0.745), (s * 0.672, 0.780, 0.720), (s * 0.676, 0.560, 0.690), (s * 0.670, 0.340, 0.640)], 24)
        rows = [[p + np.array([0, 0, -0.023]), p + np.array([-s * 0.0012, 0, -0.022]), p + np.array([-s * 0.0012, 0, 0.022]), p + np.array([0, 0, 0.023])] for p in line]
        B.make(sheet(rows, (0, 0.8, 0.6)), 'BELT', angle=50)
        g = frame((s * 0.112, 0.480, 0.330), (0, 0, s * 1.0), (-s * 0.12, 1, 0.10))
        B.make(put(box((-0.016, -0.080, -0.008), (0.016, 0.020, 0.008), 0.005), g), 'PLASTIC')
        h = (np.stack([g[0][0], -g[0][2], g[0][1]]), g[1] + 0.0202 * g[0][1])
        sign(B, h, 0, 0, 0.0230, 0.0110, 'press', lift=0.0006)
        a, b = sorted((s * 0.200, s * 0.640))
        B.make(box((a, 0.264, -0.520), (b, 0.275, -0.060), 0.005), 'CARPET')
        sign(B, frame((s * 0.420, 0.2755, -0.150), (1, 0, 0), (0, 0, -1)), 0, 0, 0.130, 0.024, 'SUPRA', lift=0.0006)
    B.make(box((-0.060, 1.222, 0.080), (0.060, 1.246, 0.190), 0.008), 'TRIM')
    B.make(box((-0.040, 1.2205, 0.105), (0.040, 1.2240, 0.165), 0.002), 'AMBIENT')


def main():
    rays = int(sys.argv[1]) if len(sys.argv) > 1 else 128
    B = e46.Builder()
    parts = load()
    centres = wheels(B)
    P, housing, _ = outside(B, parts)
    cabin(B, parts)
    bx, lk, od = raytrace.build_bvh(P.astype(np.float32))
    T = P[od].astype(np.float32)
    lid = lambda x, z: min(float(raytrace.nearest(bx, lk, T, np.array([x, 0, z], np.float32), np.array([0, 1, 0], np.float32))[0]), 0.90)
    supra_bay.engine(B, lid, housing)
    supra_bay.boot(B)
    badges(B)
    cab.prints(B, 'supra', picture, {'ovals': (60, 40)})
    marks = [('steering_axis', helm.hub, helm.axis), ('eye', EYE), ('dials', FACE[1], FACE[0][2])]
    for kind in ('low', 'high'):
        for s in 'lr':
            marks.append((kind + '_' + s, lamps.marks[kind, s]))
    q = parts[75][2].reshape(-1, 3)
    q = q[q[:, 2] > q[:, 2].max() - 0.02]
    marks.append(('exhaust_1', (q.min(0) + q.max(0)) / 2 + [0, 0, 0.01]))
    marks += [('hinge_hood', (0, 0.890, -0.590), (1, 0, 0)), ('hinge_trunk', (0, 1.235, 0.860), (1, 0, 0)), ('hinge_door_l', (-0.840, 0.60, -0.640), (0, 1, 0)), ('hinge_door_r', (0.840, 0.60, -0.640), (0, 1, 0))]
    if rays:
        e46.finish(B, centres, OUT, marks, {B.number(k): c for k, c in PIVOTS.items()}, (-0.90, 0.90, -2.23, 2.29),
                   (('hood', (-0.77, 0.16, -2.05), (0.77, 0.92, -0.72), 0.45), ('trunk', (-0.72, 0.56, 1.17), (0.72, 1.23, 2.17), 0.40)), rays)
    return B, centres, rays


if __name__ == '__main__':
    main()
