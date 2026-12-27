"""Makes the Nissan Skyline GT-R V·spec II (R34) of the game from the model of ARjun.JS (CC BY 4.0): real measures, parts that open,
materials, instruments, the engine RB26DETT, a boot, plates, badges, baked light. The wheel is on the right, like in the real one.
Writes game/data/cars/nissan_skyline_gtr_r34_1999/car.gcm.  build_skyline.py [rays per point]"""
import os
import sys

import fast_simplification
import numpy as np
from scipy.sparse import coo_matrix
from scipy.sparse.csgraph import connected_components

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import build_car as bc  # noqa: E402
import build_e46 as e46  # noqa: E402
import e46_cabin as cab  # noqa: E402
import raytrace  # noqa: E402
import skyline_bay  # noqa: E402
import symbols  # noqa: E402

ROOT, MAT = e46.ROOT, e46.MAT
NAME = 'nissan_skyline_gtr_r34_1999'
SOURCE = os.path.join(ROOT, 'assets', 'cars', NAME, 'source.glb')
OUT = os.path.join(ROOT, 'game', 'data', 'cars', NAME)
WHEELBASE, SCALE, NARROW = 2.665, 0.4992, 0.980  # the source is a little too wide
MIDDLE = 0.195  # of the axles in the source
RADIUS, RIM = 0.3266, 0.2286  # 245/40 ZR18
OUTER = {'f': 0.866, 'r': 0.870}  # outer side of the tyres


def load():
    turn = np.array([-SCALE * NARROW, SCALE, -SCALE])
    way = np.array([-1 / NARROW, 1, -1])
    out = []
    for name, material, p, n in e46.read(SOURCE):
        q = n * way
        q /= np.linalg.norm(q, axis=2, keepdims=True) + 1e-12
        p = (p - [0, -0.01, MIDDLE]) * turn
        wrong = (np.cross(p[:, 1] - p[:, 0], p[:, 2] - p[:, 0]) * q.sum(1)).sum(1) < 0  # some parts of the source are turned inside out
        p[wrong], q[wrong] = p[wrong][:, ::-1], q[wrong][:, ::-1]
        out.append((name, material, p, q))
    return out


def fewer(P, share, angle=40):
    """The same shape with a share of its triangles; new normals."""
    key, tri = np.unique(np.round(P.reshape(-1, 3) / 2e-5).astype(np.int64), axis=0, return_inverse=True)
    tri = tri.reshape(-1, 3)
    tri = tri[(tri[:, 0] != tri[:, 1]) & (tri[:, 1] != tri[:, 2]) & (tri[:, 0] != tri[:, 2])]
    v, t = fast_simplification.simplify((key * 2e-5).astype(np.float32), tri.astype(np.int32), 1 - share)
    q = v[t].astype(float)
    return q, bc.smooth_normals(q, angle)


# number in the source: material, part, share of the triangles that is kept
RULES = {
    38: ('PLASTIC', 'body', 0.6), 39: ('PAINT', 'door_{s}', 1), 40: ('PAINT', 'mirror_{s}', 1), 41: ('PLASTIC', 'door_{s}', 1), 42: ('PAINT', 'door_{s}', 1), 43: ('CHROME', 'door_{s}', 1),
    44: ('MIRROR', 'mirror_{s}', 1), 46: ('WINDOW', 'door_{s}', 1), 47: ('WINDOW', 'body', 1), 48: ('WINDSCREEN', 'body', 1), 49: ('WINDOW', 'body', 1),
    50: ('HEADGLASS', 'body', 1), 51: ('LAMP_REAR', 'body', 1), 52: ('LAMP_TURN', 'body', 1), 53: ('LAMP_TURN', 'bumper_f', 1), 54: ('LAMP_TURN', 'body', 1), 55: ('REFLECTOR', 'bumper_r', 1), 56: ('LAMP_REVERSE', 'bumper_r', 1),
    57: ('LAMP_INSIDE', 'body', 1), 58: ('CHROME', 'body', 1), 59: ('CHROME', 'body', 1), 60: ('LED_LOW', 'body', 1), 61: ('GLOSS', 'bumper_f', 1), 62: ('CHROME', 'bumper_f', 1), 63: ('REFLECTOR', 'bumper_f', 1),
    66: ('PAINT', 'bumper_r', 1), 67: ('CARBON', 'diffuser_0', 1), 68: ('PAINT', 'body', 1), 69: ('PAINT', 'trunk', 1), 70: ('PAINT', 'body', 1), 71: ('PAINT', 'hood', 1), 72: ('PAINT', 'body', 1), 73: ('PAINT', 'bumper_f', 1),
    74: ('CARBON', 'splitter_0', 1), 75: ('PAINT', 'spoiler_0', 1), 76: ('EXHAUST', 'body', 1), 77: ('PAINT', 'body', 1), 78: ('PLASTIC', 'body', 1), 79: ('RUBBER', 'body', 1), 80: ('PLASTIC', 'bumper_f', 1), 81: ('PLASTIC', 'bumper_f', 1),
    82: ('PLASTIC', 'bumper_f', 1), 83: ('PLASTIC', 'bumper_f', 1), 84: ('ALU', 'cooler_0', 1), 85: ('GLOSS', 'body', 1), 86: ('LAMP_INSIDE', 'body', 1), 99: ('ALU', 'cooler_0', 1), 108: ('CHROME', 'trunk', 0.5)}
WHEEL = {87: ('REFLECTOR', 1), 88: ('CHROME', 0.6), 89: ('RIM', 1), 90: ('RIM', 1), 96: ('DISC', 0.5), 97: ('DISC', 1), 106: ('ALU', 1), 28: ('CALIPER', 0.22), 29: ('PLASTIC', 1), 30: ('CHROME', 1), 31: ('ALU', 1)}
SKIP = (25, 45, 64, 65, 100, 101, 102)  # ground, a lock with too many corners, the cabin (below), stickers


def wheels(B, parts):
    """The left rear wheel is the pattern of all four. The rims of the source are too large, its tyres turned inside out: they are made here."""
    tyre = parts[26][2].reshape(-1, 3)
    lo, hi = tyre.min(0), tyre.max(0)
    mid, width = (lo + hi) / 2, hi[0] - lo[0]
    rim = np.linalg.norm((parts[89][2].reshape(-1, 3) - mid)[:, 1:], axis=1).max()
    k = (RIM + 0.0165) / rim
    shapes = []
    for i, (m, share) in WHEEL.items():
        p, n = parts[i][2], parts[i][3]
        if share < 1:
            p, n = fewer(p, share)
        brake = i in (28, 29, 30, 31)
        shapes.append((m, (p - mid) * [0.255 / width, k, k], n, brake, brake or i in (96, 97)))
    own = lambda t, m, angle=40, larger=False: shapes.append((m, t, bc.smooth_normals(t, angle), False, larger))
    own(e46.tyre(RADIUS, RIM, 0.255), 'TYRE')
    side = np.array([[0, 0, -1.0], [0, 1.0, 0], [1.0, 0, 0]])  # turned around the axle, outside is -x
    own(e46.turned([(0.030, 0.014), (0.080, 0.014), (0.082, 0.010), (0.080, -0.020), (0.076, -0.024), (0.020, -0.024)], 48) @ side, 'ALU', larger=True)
    for j in range(5):  # nuts
        a = np.pi / 2 + j * 2 * np.pi / 5
        at = np.array([-0.0300, 0.0575 * np.sin(a), 0.0575 * np.cos(a)])
        own(e46.turned([(0.0105, 0.012), (0.0105, -0.008), (0.0085, -0.0110), (0.0070, -0.0112), (0.0064, -0.0170), (0.0040, -0.0205), (0.001, -0.0215)], 6) @ side + at, 'CHROME', 20)
    centres = {}
    for part, left, front in (('wheel_fl', True, True), ('wheel_fr', False, True), ('wheel_rl', True, False), ('wheel_rr', False, False)):
        side = -1 if left else 1
        centre = np.array([side * (OUTER['f' if front else 'r'] - 0.1275), RADIUS, (-1 if front else 1) * WHEELBASE / 2])
        centres[part] = centre
        for m, p, n, on_body, brake in shapes:
            q = p * [1, 1.07, 1.07] if front and brake else p  # larger discs at the front
            if not left:
                q, n = (q * [-1, 1, 1])[:, ::-1], (n * [-1, 1, 1])[:, ::-1]
            B.add(q + centre, n, MAT[m], B.number('body' if on_body else part))
    return centres


def middles(P):
    """For every triangle the middle of the piece it belongs to."""
    k = np.unique(np.round(P.reshape(-1, 3) / 1e-4).astype(np.int64), axis=0, return_inverse=True)[1].reshape(-1, 3)
    g = coo_matrix((np.ones(len(k) * 2), (np.r_[k[:, 0], k[:, 1]], np.r_[k[:, 1], k[:, 2]])), shape=(k.max() + 1,) * 2)
    c = connected_components(g, False)[1][k[:, 0]]
    lo, hi = np.full((c.max() + 1, 3), 9.0), np.full((c.max() + 1, 3), -9.0)
    np.minimum.at(lo, c, P.min(1)), np.maximum.at(hi, c, P.max(1))
    return ((lo + hi) / 2)[c]


def outside(B, parts):
    for i, (name, material, P, N) in enumerate(parts):
        if i in WHEEL or i in SKIP or i < 38 or i in (26, 98) or (87 <= i <= 98 or 101 <= i <= 107) and i not in RULES:
            continue
        m, part, share = RULES[i]
        if share < 1:
            P, N = fewer(P, share)
        side = np.where(P[..., 0].mean(1) < 0, 'l', 'r')
        mat = np.full(len(P), MAT[m])
        c, n = P.mean(1), N.mean(1)
        n /= np.linalg.norm(n, axis=1, keepdims=True) + 1e-12
        if i == 51:  # the lamp between is the third brake light, in the lid
            third = np.abs(c[:, 0]) < 0.30
            mat[third] = MAT['LAMP_THIRD']
        if i == 60:  # inner lamp: main beam, middle: dipped beam, outer: parking light
            a = np.abs(middles(P)[:, 0])
            mat[a < 0.540], mat[a > 0.690] = MAT['LED_HIGH'], MAT['LED_DAY']
        if '{s}' in part:
            where = np.where(side == 'l', B.number(part.format(s='l')), B.number(part.format(s='r')))
        else:
            where = np.full(len(P), B.number(part))
        if i == 51:
            where[third] = B.number('trunk')
        B.add(P, N, mat, where)
        if i in (71, 69):  # lining under the hood and in the lid of the boot
            up = n[:, 1] > (0.25 if i == 71 else -0.2)
            p, q = P[up], N[up]
            mid = p.reshape(-1, 3).mean(0)
            p = (p - mid) * [0.985, 1, 0.985] + mid - q * 0.020
            B.add(p[:, ::-1], -q[:, ::-1], MAT['PLASTIC'], where[up])
    # dark walls behind the openings of the bumper
    for x0, x1, y0, y1, z in ((-0.345, 0.345, 0.505, 0.655, -2.145), (-0.345, 0.345, 0.225, 0.480, -2.062)):
        B.make(box((x0, y0, z), (x1, y1, z + 0.008)), 'RUBBER', 'bumper_f', False)
    for s in (-1, 1):
        line = np.array([(0.345, -2.090), (0.450, -2.075), (0.560, -2.030), (0.660, -1.965), (0.750, -1.880)])
        B.make(sheet([[(s * x, y, z) for x, z in line] for y in np.linspace(0.150, 0.445, 4)], (s * 0.8, 0.3, -4)), 'RUBBER', 'bumper_f', False)
        front = np.array([(0.375, -1.945), (0.470, -1.925), (0.560, -1.885), (0.640, -1.840), (0.715, -1.780)])
        shape = np.r_[front, front[::-1] + [0, 0.060]] * [s, 1]  # back of the lamps
        B.make(out(bc.extrude([[(x, y, z) for x, z in (shape if y < 0.66 else shape * [1, 1] + [0, 0.004])] for y in (0.500, 0.640, 0.664)])), 'PLASTIC', cabin=False)
        B.make(sheet([[(s * x, 0.6655, z0 + (z1 - z0) * k) for k in (0, 0.5, 1)] for x, z0, z1 in ((0.375, -2.020, -1.890), (0.470, -2.010, -1.870), (0.560, -1.970, -1.830), (0.640, -1.915, -1.785), (0.715, -1.850, -1.725))], (0, 3, -1.9)), 'PLASTIC', cabin=False)


def badges(B):
    """Signs on the paint, number plates."""
    outer = np.concatenate([p for p, m, q in zip(B.p, B.mat, B.part) if not bc.glassy(m[0]) and q[0] != B.number('spoiler_0')])
    for name, at, half, part in (('GT-R', (0.262, 0.778, 2.36), (0.056, 0.0155), 'trunk'), ('V.spec II', (0.268, 0.744, 2.36), (0.038, 0.0080), 'trunk')):
        t, uv = e46.on_surface(outer, at, (0, 0, -1), (1, 0, 0), (0, 1, 0), half, 0.0022, (0, 0, 1, 1))
        cab.SIGNS.append((name, half[0] * 2000, half[1] * 2000, t, uv, part, False))
    e46.plates(B, outer, (('bumper_f', (0, 0.487, -2.30), (0, 0, 1), (-1, 0, 0)), ('bumper_r', (0, 0.432, 2.38), (0, 0, -1), (1, 0, 0))))


def pieces(parts):
    """The cabin of the source: what hangs together is a piece; the largest comes first."""
    P, N = np.concatenate([parts[64][2], parts[65][2]]), np.concatenate([parts[64][3], parts[65][3]])
    k = np.unique(np.round(P.reshape(-1, 3) / 1e-4).astype(np.int64), axis=0, return_inverse=True)[1].reshape(-1, 3)
    n = k.max() + 1
    g = coo_matrix((np.ones(len(k) * 2), (np.r_[k[:, 0], k[:, 1]], np.r_[k[:, 1], k[:, 2]])), shape=(n, n))
    c = connected_components(g, False)[1][k[:, 0]]
    u, count = np.unique(c, return_counts=True)
    order = np.argsort(-count, kind='stable')
    rank = np.empty(len(u), int)
    rank[order] = np.arange(len(u))
    return P, N, rank[np.searchsorted(u, c)]


CABIN = {'SEAT': (2, 3, 4, 5, 13, 19), 'CLOTH': (26, 27, 31, 32, 36, 37, 54, 66, 67, 78, 82, 83), 'LEATHER': (6, 7, 8, 28, 62), 'RUBBER': (9, 10, 34, 35, 16, 20, 51, 52, 134, 63), 'CHROME': (45, 68, 71, 98, 100, 101, 60),
         'PAINT': (40, 41), 'CARPET': (127, 128, 129), 'ALU': (50, 75, 80, 81, 46), 'PLASTIC': (24, 93, 38, 39, 47, 48, 55, 74, 73, 79, 85, 86, 87, 88, 91, 92, 103, 146, *range(107, 122)), 'GLOSS': (89, 133, 42, 53)}
GONE = (12, 23, 56, 57, 58, 59, 122, 123, 124, 125, 240)  # the instruments: they get real ones; 146 becomes the wall behind them
EYE = np.array([0.318, 1.090, 0.205])
AXIS = np.array([0, 0.2250, 0.9744])
HUB = np.array([0.3155, 0.7870, -0.2640])
FACE = cab.frame((0.3160, 0.8290, -0.4860), (1, 0, 0), (0, 1, -0.40))
PIXEL = 0.352 / 1280
DIALS = {'needle_speed': (985, 285, 170, 130, 32, 2), 'needle_rpm': (590, 262, 205, 130, 20, 2), 'needle_fuel': (214, 428, 76, 60, 4, 2), 'needle_oil': (214, 262, 76, 60, 6, 2)}
PIVOTS = {n: np.array([(d[0] - 640) * PIXEL, (268 - d[1]) * PIXEL, 0]) @ FACE[0] + FACE[1] for n, d in DIALS.items()}
box, turned = e46.box, e46.turned
sheet, spline, tube, frame, put, out, sign, key, seam, move, knob = cab.sheet, cab.spline, cab.tube, cab.frame, cab.put, cab.out, cab.sign, cab.key, cab.seam, cab.move, cab.knob


def picture(name, w, h):
    """Signs of this car; the others come from e46_cabin.py and symbols.py."""
    name = name.strip()
    p = symbols.Pen(w, h)
    if name == 'gtr':  # the red R under the GT
        p.text('GT', 0.36 * w, 0.27 * h, 0.66 * w, 0.44 * h, (206, 208, 212))
        p.text('R', 0.62 * w, 0.66 * h, 0.62 * w, 0.62 * h, (196, 14, 24))
    elif name == 'GT-R':
        p.text('GT-R', w=0.96 * w, h=0.86 * h, c=(206, 208, 212))
    elif name == 'V.spec II':
        p.text('V·spec II', w=0.96 * w, h=0.80 * h, c=(206, 208, 212))
    elif name == 'gears':  # Getrag: reverse beside the first
        x, y, t = (0.38, 0.62, 0.86), (0.30, 0.70), 0.035 * w
        for a in x:
            p.line([(a * w, y[0] * h), (a * w, y[1] * h)], t)
        p.line([(0.14 * w, h / 2), (x[2] * w, h / 2)], t)
        p.line([(0.14 * w, y[0] * h), (0.14 * w, h / 2)], t)
        for a, n in zip(x, ((1, 2), (3, 4), (5, 6))):
            p.text(str(n[0]), a * w, 0.16 * h, 0.2 * w, 0.17 * h)
            p.text(str(n[1]), a * w, 0.85 * h, 0.2 * w, 0.17 * h)
        p.text('R', 0.14 * w, 0.16 * h, 0.2 * w, 0.17 * h)
    elif name == 'climate':
        p.text('AUTO', 0.16 * w, 0.30 * h, 0.24 * w, 0.30 * h, (255, 158, 60))
        p.text('24.0', 0.52 * w, 0.52 * h, 0.34 * w, 0.76 * h, (255, 158, 60))
        p.text('C', 0.75 * w, 0.34 * h, 0.06 * w, 0.32 * h, (255, 158, 60))
        for k in range(5):
            p.box((0.82 + 0.032 * k) * w, (0.74 - 0.10 * k) * h, (0.842 + 0.032 * k) * w, 0.84 * h, 0, (255, 158, 60))
    elif name == 'radio':
        p.text('NISSAN', 0.13 * w, 0.24 * h, 0.20 * w, 0.22 * h, (150, 152, 156))
        p.text('CD 3  TR 07', 0.56 * w, 0.52 * h, 0.52 * w, 0.52 * h, (110, 220, 160))
        p.text('ST', 0.90 * w, 0.30 * h, 0.08 * w, 0.24 * h, (110, 220, 160))
    elif name == 'TWIN CAM':
        p.text('NISSAN', 0.5 * w, 0.30 * h, 0.90 * w, 0.40 * h, (214, 216, 220))
        p.text('TWIN CAM 24VALVE', 0.5 * w, 0.76 * h, 0.94 * w, 0.30 * h, (214, 216, 220))
    elif name == 'RB26DETT':
        p.text('RB26DETT', w=0.96 * w, h=0.86 * h, c=(22, 22, 24))
    elif name == 'BNR34':
        for k, t in enumerate(('NISSAN MOTOR CO., LTD.', 'BNR34   RB26DETT', '2568 ccm   206 kW', 'MADE IN JAPAN')):
            p.text(t, y=h * (0.15 + 0.235 * k), w=0.92 * w, h=0.16 * h, c=(24, 24, 26))
    elif name == 'battery':
        p.box(0, 0, w, h, 0.05 * h, (24, 52, 140))
        p.text('12V 60Ah', 0.5 * w, 0.32 * h, 0.80 * w, 0.30 * h)
        p.text('+             -', 0.5 * w, 0.72 * h, 0.84 * w, 0.30 * h)
    else:
        return cab.picture(name, w, h)
    return p.im.resize((p.im.width // symbols.OVER, p.im.height // symbols.OVER), symbols.Image.LANCZOS)


def face(P, way=(0, 0, 1), least=0.0):
    """Frame of the largest flat side of a piece that looks along `way`, read upright."""
    f = np.cross(P[:, 1] - P[:, 0], P[:, 2] - P[:, 0])
    a = np.linalg.norm(f, axis=1) + 1e-15
    n = f / a[:, None]
    q = n @ np.asarray(way, float) > 0.6
    keys = np.round(n[q] * 12)
    u, i = np.unique(keys, axis=0, return_inverse=True)
    i = i.reshape(-1)
    best = np.argmax(np.bincount(i, a[q]))
    k = i == best
    m = (n[q][k] * a[q][k][:, None]).sum(0)
    m /= np.linalg.norm(m)
    c = P[q][k].reshape(-1, 3)
    mid = (c.min(0) + c.max(0)) / 2
    d = (c @ m).max()
    return frame(mid + m * (d - mid @ m), (1, 0, 0), (0, m[2], -m[1])), c.min(0), c.max(0)


def cabin(B, parts):
    P, N, rank = pieces(parts)
    kind = np.full(rank.max() + 1, MAT['TRIM'])
    for m, k in CABIN.items():
        kind[list(k)] = MAT[m]
    mat = kind[rank]
    P = np.where((rank == 146)[:, None, None], P - 0.015 * FACE[0][2], P)
    c = P.mean(1)
    tub = rank == 0
    mat[tub] = np.where(c[tub, 1] < 0.52, MAT['CARPET'], MAT['CLOTH'])
    mat[rank == 1] = MAT['LEATHER']
    where = np.where((rank == 1) | (rank == 49), B.number('steering'), B.number('body'))
    keep = ~np.isin(rank, GONE) & ~(tub & (c[:, 2] > 1.25) & (c[:, 1] < 0.95))
    # exhaust, pipes and wheel housings hang under the car
    lo, hi = np.full((rank.max() + 1, 3), 9.0), np.full((rank.max() + 1, 3), -9.0)
    np.minimum.at(lo, rank, P.min(1)), np.maximum.at(hi, rank, P.max(1))
    below = (lo[:, 2] > 1.21) | (hi[:, 2] < -0.95) | (hi[:, 1] < 0.262)
    mat[below[rank] & (rank > 134)] = MAT['PLASTIC']
    print('below the floor:', np.nonzero(below)[0].tolist())
    B.add(P[keep], N[keep], mat[keep], where[keep], (mat[keep] != MAT['PAINT']) & ~below[rank[keep]])
    piece = lambda i: P[rank == i]
    cab.box_, cab.turned_ = box, turned
    instruments(B)
    middle(B, piece)
    helm(B, piece)
    for s in (-1, 1):
        door_card(B, s)
    fittings(B, piece)


def instruments(B):
    import shapely
    f = FACE
    make = lambda t, mat, part, uv, angle: B.make(t, mat, part, uv=uv, angle=angle)
    cab.dial_set(make, f, PIXEL, DIALS, shapely.box(60, 60, 1220, 476).buffer(60, 12), 0.9, 'CHROME', 0.7)
    B.make(put(sheet([[(x, y, 0.0100 + 0.0060 * (1 - (x / 0.18) ** 2) - 0.012 * (y / 0.07)) for x in np.linspace(-0.180, 0.180, 25)] for y in np.linspace(-0.0740, 0.0740, 8)], (0, 0, 1)), f), 'HEADGLASS', angle=60)
    B.make(put(box((-0.180, -0.082, -0.030), (0.180, 0.072, -0.022)), f), 'PLASTIC')


def middle(B, piece):
    """Screen for the values of the engine, radio, climate, switches, ash tray, gear lever."""
    f, lo, hi = face(piece(61))
    # the screen lies deep in its frame
    n = f[0][2]
    d = (piece(61).reshape(-1, 3) - f[1]) @ n
    x0, x1, y0, y1 = -0.0905, 0.0205, -0.0285, 0.0245
    q = put(np.array([[x0, y0, 0], [x1, y1, 0]]), f)
    print('screen', f[1].round(3), d.min().round(4))
    t, uv = cab.quad(move(f, (x0 + x1) / 2 - f[1][0], 0.0005, -0.0040), x1 - x0, y1 - y0)
    B.make(t, 'SCREEN_MID', uv=uv * [0.7617, 1])
    g = move(f, 0.052 - f[1][0], 0.022, 0.0004)
    for k, name in enumerate(('MODE', 'DISP')):
        sign(B, g, 0, 0.0090 - 0.0065 * k, 0.018, 0.0042, name)
    # climate: display, ten keys, wheel for the temperature
    g, lo, hi = face(piece(89))
    sign(B, g, 0, 0, (hi - lo)[0] * 0.90, 0.0165, 'climate', lift=0.0004)
    names = {131: 'AUTO', 132: 'defrost', 135: 'OFF', 136: 'reardefrost', 137: 'recirculate', 138: 'airflow', 139: 'minus', 140: 'fan', 141: 'A/C', 142: 'plus'}
    for i, name in names.items():
        g, lo, hi = face(piece(i))
        sign(B, g, 0, 0, (hi - lo)[0] * 0.62, 0.0052 if len(name) < 5 and name.isupper() else 0.0078, name, lift=0.0004)
    g, lo, hi = face(piece(25))
    sign(B, g, 0, 0, 0.022, 0.0060, 'TEMP', lift=0.0004)
    sign(B, move(g, 0, 0, -0.012), 0, 0, 0.0520, 0.0520, 'dots')
    # radio in the upper slot
    g, lo, hi = face(piece(133))
    w, h = (hi - lo)[0], 0.049
    B.make(put(box((-w / 2 + 0.001, -h / 2, -0.010), (w / 2 - 0.001, h / 2, 0.0030), 0.0025), g), 'PLASTIC')
    B.make(put(box((-0.045, 0.0005, 0.002), (0.055, 0.0205, 0.0040), 0.0012), g), 'GLOSS')
    sign(B, g, 0.005, 0.0105, 0.094, 0.0175, 'radio', lift=0.0043)
    for k in range(6):
        key(B, g, -0.036 + k * 0.0178, -0.0148, 0.0155, 0.0095, str(k + 1), lift=0.0030, up=0.0025, fill=0.62)
    knob(B, turned, move(g, -0.0635, 0.004, 0.0028), 0.0105, 0.012)
    sign(B, g, -0.0635, -0.0135, 0.013, 0.0036, 'VOL', lift=0.0034)
    for k, name in enumerate(('FM', 'AM')):
        key(B, g, 0.0665, 0.0105 - 0.0125 * k, 0.013, 0.0100, name, lift=0.0030, up=0.0025, fill=0.42)
    # hazard lights beside the vents
    g, lo, hi = face(piece(121))
    sign(B, g, 0, 0.008, 0.0125, 0.0115, 'hazard', lift=0.0004)
    # switches under the wheel: mirrors, dimmer, fog lamps, snow programme
    for i, name in ((94, 'mirrorside'), (95, 'foglamp'), (96, 'dimmer')):
        g, lo, hi = face(piece(i))
        sign(B, g, 0, 0, 0.016, 0.0062, name, lift=0.0004)
    g, lo, hi = face(piece(8), (0, 1, 0.2))
    top = piece(8).reshape(-1, 3)
    top = top[np.argmax(top[:, 1])]
    g = frame((-0.0125, top[1] + 0.0006, (piece(8).reshape(-1, 3)[:, 2].min() + piece(8).reshape(-1, 3)[:, 2].max()) / 2 - 0.004), (1, 0, 0), (0, 0.12, -1))
    B.make(put(turned([(0.0010, -0.004), (0.0150, -0.004), (0.0160, -0.0010), (0.0150, 0.0008), (0.0010, 0.0014)], 40), g), 'GLOSS')
    sign(B, g, 0, 0, 0.0230, 0.0200, 'gears', lift=0.0017)
    g, lo, hi = face(piece(45), (0, 0.4, 0.9))
    sign(B, g, 0, 0, 0.012, 0.012, 'lamp', lift=0.0004)


def helm(B, piece):
    """Seams, the sign and the horn of the steering wheel."""
    r, u = np.array([1.0, 0, 0]), np.cross(AXIS, [1.0, 0, 0])
    f = (np.stack([r, u, AXIS]), HUB)
    q = (piece(1).reshape(-1, 3) - HUB) @ f[0].T
    away = np.linalg.norm(q[:, :2], axis=1)
    k = away > away.max() - 0.030
    print('rim: radius %.4f tube %.4f plane %.4f' % ((away[k].max() + away[k].min()) / 2, (q[k, 2].max() - q[k, 2].min()) / 2, q[k, 2].mean()), 'centre', q[k, :2].mean(0).round(4))
    R, T = away.max() - 0.0145, 0.0148
    for t0, t1 in ((20, 160), (200, 250), (290, 340)):
        ts = np.radians(np.linspace(t0, t1, 90))
        a = np.pi - 0.75
        line = np.array([((R + T * np.cos(a)) * np.cos(t), (R + T * np.cos(a)) * np.sin(t), T * np.sin(a) + q[k, 2].mean()) for t in ts])
        up = np.array([(np.cos(a) * np.cos(t), np.cos(a) * np.sin(t), np.sin(a)) for t in ts])
        for side in (-1, 1):
            seam(B, put(line, f), up @ f[0], ('red',), 'steering', 0.0056, 0.0050, 0.00042, 0.95 * side)
    hub = q[(away < 0.022)]
    top = hub[:, 2].max()
    sign(B, f, 0, 0, 0.0300, 0.0230, 'gtr', 'steering', top + 0.0010)
    sign(B, f, 0, -0.0480, 0.0230, 0.0042, 'AIRBAG', 'steering', q[(np.abs(q[:, 1] + 0.048) < 0.01) & (np.abs(q[:, 0]) < 0.02), 2].max() + 0.0008)


def door_card(B, s):
    """Panel of the door: cloth in the middle, an arm rest with the switches, handle, loudspeaker, pocket."""
    part = 'door_l' if s < 0 else 'door_r'

    def section(z):
        k = np.clip((z + 0.72) / 1.30, 0, 1)
        bow = 0.012 * np.sin(k * np.pi)
        arm = np.clip((z + 0.50) / 0.14, 0, 1) * np.clip((0.50 - z) / 0.10, 0, 1)
        o = 0.716 + bow
        return spline([(o + 0.030, 0.892), (o + 0.012, 0.897), (o - 0.006, 0.886), (o - 0.012, 0.862), (o - 0.004, 0.815), (o - 0.001, 0.760), (o - 0.004, 0.706), (o - 0.006 - 0.050 * arm, 0.676), (o - 0.007 - 0.064 * arm, 0.654), (o - 0.006 - 0.056 * arm, 0.622), (o - 0.004 - 0.012 * arm, 0.592),
                       (o - 0.002, 0.548), (o - 0.004, 0.495), (o - 0.022, 0.455), (o - 0.030, 0.395), (o - 0.020, 0.340), (o + 0.006, 0.305)], 64)

    zs = np.linspace(-0.700, 0.585, 44)
    t = sheet(np.array([[(s * p[0], p[1], z) for p in section(z)] for z in zs]), (0, 0.7, 0))
    c = t.mean(1)
    y = c[:, 1]
    cloth = (y < 0.812) & (y > 0.700) & (c[:, 2] > -0.52) & (c[:, 2] < 0.52)
    B.add(t, bc.smooth_normals(t, 50), np.where(cloth, MAT['CLOTH'], np.where((y > 0.60) & (y < 0.70), MAT['LEATHER'], MAT['TRIM'])), B.number(part), True)
    for z, d in ((zs[0], -0.010), (zs[-1], 0.010)):  # ends of the panel
        B.make(sheet([[(s * p[0], p[1], z) for p in section(z)], [(s * 0.795, p[1], z + d) for p in section(z)]], (0, 0.7, 3 * np.sign(d))), 'PLASTIC', part)
    at = lambda v, z: np.interp(v, section(z)[::-1, 1], section(z)[::-1, 0])
    # edges of the cloth, line of the pocket
    for v, lift in ((0.812, 0.0005), (0.700, 0.0005), (0.520, 0.0005)):
        B.make(out(tube([(s * (at(v, z) - lift), v, z) for z in np.linspace(-0.62, 0.53, 40)], 0.0012, 6)), 'RUBBER', part)
    seam(B, np.array([(s * (at(0.690, z) - 0.0006), 0.690, z) for z in np.linspace(-0.36, 0.40, 50)]), (-s, 0.4, 0), ('red',), part)
    # opener in its tray
    g = (np.stack([[0, 0, s * 1.0], [0, 1.0, 0], [-s * 1.0, 0, 0]]), np.array([s * (at(0.835, -0.43) + 0.001), 0.838, -0.430]))
    B.make(put(box((-0.062, -0.022, -0.010), (0.062, 0.022, 0.0040), 0.0040), g), 'GLOSS', part)
    B.make(put(box((-0.038, -0.0095, 0.0040), (0.030, 0.0095, 0.0130), 0.0040), g), 'CHROME', part)
    # grip
    line = spline([(s * 0.690, 0.700, -0.300), (s * 0.660, 0.716, -0.270), (s * 0.650, 0.720, -0.180), (s * 0.660, 0.716, -0.090), (s * 0.690, 0.700, -0.060)], 26)
    B.make(out(tube(line, 0.0115, 14)), 'LEATHER', part, angle=60)
    # loudspeaker
    g = (np.stack([[0, 0, s * 1.0], [0, 1.0, 0], [-s * 1.0, 0, 0]]), np.array([s * (at(0.440, -0.515) - 0.004), 0.430, -0.515]))
    B.make(put(turned([(0.004, -0.010), (0.082, -0.012), (0.080, 0.004), (0.072, 0.008), (0.002, 0.010)], 40), g), 'PLASTIC', part)
    B.make(put(turned([(0.0745, 0.0072), (0.0800, 0.0060), (0.0790, 0.0098), (0.0750, 0.0104)], 64), g), 'TRIM', part)
    sign(B, g, 0, 0, 0.146, 0.146, 'grille', part, 0.0122)
    # switches of the windows on the arm rest; the driver has two and the lock
    top = lambda x, z: (np.array([[0, 0, -1.0 * -s], [s * -1.0 * -1.0 * -1.0, 0, 0], [0, 1.0, 0]]), np.array([s * x, 0.6815, z]))
    g = frame((s * 0.674, 0.6780, -0.300), (1, 0, 0), (0, 0.10, -1))
    B.make(put(box((-0.022, -0.055, -0.012), (0.022, 0.055, 0.0020), 0.0030), g), 'PLASTIC', part)
    for k, name in enumerate(('window', 'window', 'lock') if s > 0 else ('window',)):
        key(B, g, 0, 0.034 - 0.032 * k, 0.030, 0.026, name, 'TRIM', part, 0.0020, 0.0036, 0.44, 0.46)
    # sill plate with the sign of the car
    a, b = sorted((s * 0.700, s * 0.775))
    B.make(box((a, 0.2880, -0.36), (b, 0.2915, 0.26), 0.001), 'ALU')
    sign(B, frame((s * 0.7375, 0.2917, -0.05), (0, 0, -s), (s, 0, 0)), 0, 0, 0.150, 0.034, 'GT-R', lift=0.0002)
    for z0, z1 in ((-0.742, -0.704), (0.585, 0.607)):  # the metal of the door that is seen when it stands open
        a, b = sorted((s * 0.735, s * (0.800 if z0 < 0 else 0.785)))
        B.make(box((a, 0.330, z0), (b, 0.850 if z0 < 0 else 0.800, z1), 0.006), 'PAINT', part, cabin=False)


def fittings(B, piece):
    """Mirror, visors, lamp, belts, mats, the wall behind the rear seats."""
    f = frame((0.0, 1.178, -0.215), (1, 0, -0.10), (0, 1, 0.12))
    B.make(put(box((-0.124, -0.031, -0.030), (0.124, 0.031, 0.000), 0.012), f), 'TRIM')
    t, uv = cab.quad(f, 0.228, 0.048, 0.0012)
    B.make(t, 'MIRROR')
    B.make(out(tube([(0, 1.188, -0.240), (0, 1.222, -0.262), (0, 1.240, -0.236)], [0.010, 0.009, 0.014], 12)), 'TRIM')
    for s in (-1, 1):
        f = frame((s * 0.280, 1.224, -0.120), (1, 0, -s * 0.10), (0, 0.30, -0.95))
        B.make(put(box((-0.165, -0.068, -0.005), (0.165, 0.068, 0.007), 0.005), f), 'CLOTH')
        line = spline([(s * 0.640, 1.000, 0.660), (s * 0.665, 0.960, 0.645), (s * 0.690, 0.780, 0.625), (s * 0.690, 0.560, 0.600), (s * 0.670, 0.330, 0.560)], 24)
        rows = [[p + np.array([0, 0, -0.023]), p + np.array([-s * 0.0012, 0, -0.022]), p + np.array([-s * 0.0012, 0, 0.022]), p + np.array([0, 0, 0.023])] for p in line]
        B.make(sheet(rows, (0, 0.8, 0.6)), 'BELT', angle=50)
        x = s * 0.118
        g = frame((x, 0.500, 0.300), (0, 0, s * 1.0), (-s * 0.12, 1, 0.10))
        B.make(put(box((-0.016, -0.090, -0.008), (0.016, 0.020, 0.008), 0.005), g), 'PLASTIC')
        h = (np.stack([g[0][0], -g[0][2], g[0][1]]), g[1] + 0.0202 * g[0][1])
        sign(B, h, 0, 0, 0.0230, 0.0110, 'press', lift=0.0006)
        a, b = sorted((s * 0.160, s * 0.600))
        B.make(box((a, 0.268, -0.560), (b, 0.280, -0.170), 0.005), 'CARPET')
        sign(B, frame((s * 0.380, 0.2805, -0.250), (1, 0, 0), (0, 0, -1)), 0, 0, 0.120, 0.026, 'GT-R', lift=0.0006)
    B.make(box((-0.070, 1.262, 0.000), (0.070, 1.282, 0.120), 0.008), 'TRIM')
    B.make(box((-0.042, 1.2600, 0.030), (0.042, 1.2640, 0.090), 0.002), 'AMBIENT')
    B.make(sheet([[(x, y, z) for x in np.linspace(-0.66, 0.66, 9)] for y, z in ((0.30, 1.060), (0.60, 1.130), (0.90, 1.190), (0.975, 1.205))], (0, 0.8, 0)), 'CARPET')
    for x in (-0.36, 0.36):  # loudspeakers in the shelf
        B.make(box((x - 0.080, 0.985, 1.36), (x + 0.080, 1.004, 1.54), 0.008), 'PLASTIC')
        sign(B, frame((x, 1.0045, 1.45), (1, 0, 0), (0, 0, -1)), 0, 0, 0.140, 0.140, 'grille', lift=0.0004)


def main():
    rays = int(sys.argv[1]) if len(sys.argv) > 1 else 128
    B = e46.Builder()
    parts = load()
    centres = wheels(B, parts)
    outside(B, parts)
    cabin(B, parts)
    skyline_bay.engine(B, parts[78][2])
    skyline_bay.boot(B)
    badges(B)
    cab.prints(B, 'r34', picture, {'gtr': (60, 46)})
    # places: lamps in the middle of their lenses, the ends of the exhaust
    marks = [('steering_axis', HUB, AXIS), ('eye', EYE), ('dials', FACE[1], FACE[0][2])]
    lens = middles(parts[60][2])
    for name, lo, hi in (('low', 0.540, 0.690), ('high', 0.0, 0.540)):
        q = lens[(lens[:, 0] > lo) & (lens[:, 0] < hi)]
        m = (q.min(0) + q.max(0)) / 2 - [0, 0, 0.02]
        marks += [(name + '_l', m * [-1, 1, 1]), (name + '_r', m)]
        print(name, m.round(3))
    pipe = parts[76][2].reshape(-1, 3)
    end = pipe[pipe[:, 2] > pipe[:, 2].max() - 0.02]
    mid = (end[:, 0].min() + end[:, 0].max()) / 2
    for k, q in enumerate((end[end[:, 0] < mid], end[end[:, 0] >= mid])):
        m = (q.min(0) + q.max(0)) / 2
        marks.append(('exhaust_%d' % (k + 1), m + [0, 0, 0.01]))
        print('exhaust', m.round(3))
    marks += [('hinge_hood', (0, 0.915, -0.790), (1, 0, 0)), ('hinge_trunk', (0, 0.985, 1.550), (1, 0, 0)), ('hinge_door_l', (-0.835, 0.55, -0.690), (0, 1, 0)), ('hinge_door_r', (0.835, 0.55, -0.690), (0, 1, 0))]
    if rays:
        e46.finish(B, centres, OUT, marks, {B.number(k): c for k, c in PIVOTS.items()}, (-0.88, 0.88, -2.2, 2.3),
                   (('hood', (-0.75, 0.16, -2.07), (0.75, 0.94, -0.76), 0.45), ('trunk', (-0.77, 0.42, 1.22), (0.77, 1.02, 2.25), 0.40)), rays)
    return B, centres, rays


if __name__ == '__main__':
    main()
