"""Makes the Mitsubishi Lancer Evolution IX MR of the game from the model of Benit Kibabu (CC BY 4.0): real measures, parts that open, the wheel
on the left as in the cars sold in Greece, materials, instruments, three gauges, the engine 4G63, a boot, plates, badges, baked light.
Writes game/data/cars/mitsubishi_lancer_evo_ix_2006/car.gcm.  build_evo.py [rays per point]"""
import os
import sys

import numpy as np
import shapely

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import build_car as bc  # noqa: E402
import build_e46 as e46  # noqa: E402
import build_skyline as sky  # noqa: E402
import e46_cabin as cab  # noqa: E402
import evo_bay  # noqa: E402
import evo_shell as shell  # noqa: E402
import raytrace  # noqa: E402
import symbols  # noqa: E402

ROOT, MAT = e46.ROOT, e46.MAT
NAME = 'mitsubishi_lancer_evo_ix_2006'
SOURCE = os.path.join(ROOT, 'assets', 'cars', NAME, 'source.glb')
OUT = os.path.join(ROOT, 'game', 'data', 'cars', NAME)
WHEELBASE, SCALE = 2.625, 2.625 / 2.565
DROP = 0.030  # the source stands too high above its wheels
RADIUS, RIM = 0.3217, 0.2159  # 235/45 R17
OUTER = 0.872  # outer side of the tyres
box, turned = e46.box, e46.turned
sheet, spline, tube, frame, put, out, sign, key, seam, move, knob = cab.sheet, cab.spline, cab.tube, cab.frame, cab.put, cab.out, cab.sign, cab.key, cab.seam, cab.move, cab.knob
EYE = np.array([-0.372, 1.182, 0.040])
AXIS = np.array([0, 0.41706, 0.90888])
HUB = np.array([-0.3779, 0.9037, -0.4907])
FACE = frame((-0.3920, 0.9250, -0.7430), (0.9864, 0, -0.1646), (0, 0.8134, -0.5656))
PIXEL = 0.408 / 1280
DIALS = {'needle_speed': (816, 262, 190, 130, 34, 2), 'needle_rpm': (404, 262, 190, 130, 18, 2), 'needle_fuel': (1094, 178, 71, 60, 4, 2), 'needle_oil': (1094, 360, 71, 60, 4, 2)}
PIVOTS = {n: np.array([(d[0] - 640) * PIXEL, (268 - d[1]) * PIXEL, 0]) @ FACE[0] + FACE[1] for n, d in DIALS.items()}
MIRROR = {*range(50, 56), 61, 76, 77, 92, 93, 94, 95, 101, 102, 107, 108, 109, 110, 112, 113, 114, 115}  # the driver sits on the left


def load():
    parts = []
    for i, (name, material, p, n) in enumerate(e46.read(SOURCE)):
        way = np.array([1.0, 1, -1]) if i in MIRROR else np.array([-1.0, 1, -1])
        p, n = p * way * SCALE, n * way
        if i in MIRROR:
            p, n = p[:, ::-1], n[:, ::-1]
        n = n / (np.linalg.norm(n, axis=2, keepdims=True) + 1e-12)
        wrong = (np.cross(p[:, 1] - p[:, 0], p[:, 2] - p[:, 0]) * n.sum(1)).sum(1) < 0
        p[wrong], n[wrong] = p[wrong][:, ::-1], n[wrong][:, ::-1]
        parts.append([name, material, p, n])
    return parts


def cut(P, N, ys):
    """Cuts the triangles along level planes, so that two materials meet in a clean line."""
    for y in ys:
        d = P[..., 1] - y
        cross = (d.min(1) < -1e-5) & (d.max(1) > 1e-5)
        keep_p, keep_n = [P[~cross]], [N[~cross]]
        for p, n, e in zip(P[cross], N[cross], d[cross]):
            for side in (1, -1):
                q, m = [], []
                for i in range(3):
                    j = (i + 1) % 3
                    if e[i] * side >= 0:
                        q.append(p[i]), m.append(n[i])
                    if e[i] * e[j] < 0:
                        t = e[i] / (e[i] - e[j])
                        q.append(p[i] + t * (p[j] - p[i])), m.append(n[i] + t * (n[j] - n[i]))
                for k in range(1, len(q) - 1):
                    keep_p.append(np.array([[q[0], q[k], q[k + 1]]])), keep_n.append(np.array([[m[0], m[k], m[k + 1]]]))
        P, N = np.concatenate(keep_p), np.concatenate(keep_n)
    return P, N


def pieces(P):
    """Number of the piece that every triangle belongs to, their corners."""
    from scipy.sparse import coo_matrix
    from scipy.sparse.csgraph import connected_components
    k = np.unique(np.round(P.reshape(-1, 3) / 1e-4).astype(np.int64), axis=0, return_inverse=True)[1].reshape(-1, 3)
    g = coo_matrix((np.ones(len(k) * 2), (np.r_[k[:, 0], k[:, 1]], np.r_[k[:, 1], k[:, 2]])), shape=(k.max() + 1,) * 2)
    c = connected_components(g, False)[1][k[:, 0]]
    c = np.unique(c, return_inverse=True)[1].reshape(-1)
    lo, hi = np.full((c.max() + 1, 3), 9.0), np.full((c.max() + 1, 3), -9.0)
    np.minimum.at(lo, c, P.min(1)), np.maximum.at(hi, c, P.max(1))
    return c, lo, hi


RULES = {  # number in the source: material, part
    8: ('PLASTIC', 'body'), 9: ('RUBBER', 'body'), 10: ('LAMP_REAR', 'body'), 11: ('LAMP_REVERSE', 'body'), 12: ('LAMP_REAR', 'body'), 13: ('LAMP_TURN', 'body'), 14: ('LAMP_INSIDE', 'body'), 15: ('LAMP_INSIDE', 'body'), 16: ('CHROME', 'body'),
    17: ('LAMP_INSIDE', 'body'), 18: ('LAMP_REAR', 'body'), 19: ('LAMP_REVERSE', 'body'), 20: ('LAMP_REAR', 'body'), 21: ('LAMP_TURN', 'body'), 22: ('LAMP_INSIDE', 'body'), 23: ('LAMP_INSIDE', 'body'), 24: ('CHROME', 'body'), 25: ('LAMP_INSIDE', 'body'),
    26: ('CHROME', 'body'), 27: ('LAMP_TURN', 'body'), 28: ('LAMP_TURN', 'body'), 29: ('CHROME', 'body'), 30: ('LAMP_INSIDE', 'body'), 31: ('LAMP_INSIDE', 'body'), 32: ('CHROME', 'body'), 33: ('LED_DAY', 'body'), 34: ('CHROME', 'body'), 35: ('LED_LOW', 'body'),
    36: ('CHROME', 'body'), 37: ('LED_HIGH', 'body'), 38: ('CHROME', 'body'), 39: ('LAMP_TURN', 'body'), 40: ('LAMP_TURN', 'body'), 41: ('CHROME', 'body'), 42: ('LAMP_INSIDE', 'body'), 43: ('LAMP_INSIDE', 'body'), 44: ('CHROME', 'body'), 45: ('LED_DAY', 'body'),
    46: ('CHROME', 'body'), 47: ('LED_LOW', 'body'), 48: ('CHROME', 'body'), 49: ('LED_HIGH', 'body'),
    56: ('PAINT', 'mirror_{s}'), 57: ('MIRROR', 'mirror_{s}'), 104: ('PAINT', 'mirror_{s}'), 105: ('MIRROR', 'mirror_{s}'),
    58: ('WINDOW', 'door_{s}'), 74: ('WINDOW', 'door_{s}'), 60: ('WINDOW', 'door_r{s}'), 73: ('WINDOW', 'door_r{s}'), 62: ('WINDSCREEN', 'body'),
    63: ('PAINT', 'hood'), 64: ('PLASTIC', 'hood'), 65: ('PAINT', 'trunk'), 66: ('CARBON', 'spoiler_0'), 67: ('CHROME', 'trunk'), 68: ('PAINT', 'body'), 69: ('EXHAUST', 'body'), 70: ('PLASTIC', 'body'), 71: ('PLASTIC', 'bumper_f'), 75: ('RUBBER', 'body'),
    59: ('RUBBER', 'door_{s}'), 97: ('GLOSS', 'door_{s}'), 98: ('PAINT', 'door_{s}'), 99: ('PAINT', 'door_{s}'), 100: ('GLOSS', 'door_{s}'), 103: ('RUBBER', 'door_{s}'), 101: ('PLASTIC', 'body'), 102: ('PLASTIC', 'body'), 106: ('HEADGLASS', 'body'),
    139: ('PAINT', 'door_r{s}'), 140: ('GLOSS', 'door_r{s}'), 141: ('PAINT', 'door_r{s}'), 142: ('GLOSS', 'door_r{s}')}
CABIN = {50: ('PLASTIC', 'body'), 51: ('GLOSS', 'steering'), 52: ('GLOSS', 'steering'), 53: ('PLASTIC', 'body'), 54: ('PLASTIC', 'body'), 55: ('CHROME', 'body'), 61: ('PLASTIC', 'body'), 77: ('PLASTIC', 'body'), 78: ('TRIM', 'door_{s}'), 85: ('TRIM', 'door_{s}'),
         83: ('TRIM', 'door_r{s}'), 90: ('TRIM', 'door_r{s}'), 92: ('LEATHER', 'body'), 93: ('CHROME', 'body'), 94: ('GLOSS', 'body'), 95: ('LEATHER', 'steering'), 96: ('SEAT', 'body'), 108: ('PLASTIC', 'body'), 109: ('CARBON', 'body'), 110: ('TRIM', 'body'),
         112: ('MIRROR', 'body'), 113: ('CLOTH', 'body'), 114: ('TRIM', 'body'), 115: ('PLASTIC', 'body')}
for i in (79, 80, 81, 82, 84, 86, 87, 88, 89, 91):
    CABIN[i] = ('GLOSS', 'door_r{s}' if i in (84, 91) else 'door_{s}')


NAMES = []  # places of the names on the calipers


def number(B, part, P):
    if '{s}' not in part:
        return B.number(part)
    return np.where(P[..., 0].mean() < 0, B.number(part.format(s='l')), B.number(part.format(s='r'))).item()


def wheels(B, parts):
    """The left rear wheel is the pattern of all four; the tyres are made here, in the real size."""
    tyre = parts[129][2].reshape(-1, 3)
    mid = (tyre.min(0) + tyre.max(0)) / 2
    shapes = []
    own = lambda t, m, angle=40: shapes.append((m, t, bc.smooth_normals(t, angle), False))
    own(e46.tyre(RADIUS, RIM, 0.235, 160), 'TYRE')
    shell.rim(own, RIM + 0.0165)
    brakes = {}
    for front, i in ((True, 122), (False, 128)):
        P, N = parts[i][2], parts[i][3]
        q = P[..., 0].mean(1) < 0
        P, N = P[q], N[q]
        c, lo, hi = pieces(P)
        centre = np.array([mid[0], mid[1], (-1 if front else 1) * abs(mid[2])])
        brakes[front] = []
        for u in range(len(lo)):
            size = hi[u] - lo[u]
            if size[1] > 0.33:  # a finer disc in the same place
                for m, t in shell.disc(0.160 if front else 0.150, 0.032 if front else 0.022, ((lo[u] + hi[u]) / 2 - centre)[0]):
                    brakes[front].append((m, t, bc.smooth_normals(t, 35), False))
        bodies, name = shell.caliper(front, 0.160 if front else 0.150, np.radians(-90 if front else 38), 0)
        brakes[front] += [(m, t, bc.smooth_normals(t, 45), True) for m, t in bodies]
        for s in (-1, 1):  # its name, upright on both sides
            q = name * [-s, 1, 1] + centre * [-s, 1, 1] + [0, DROP, 0]
            f = frame(q, np.cross(np.r_[0, name[1:]], [s, 0, 0]), np.r_[0, name[1:]])
            NAMES.append((f, front))
    centres = {}
    for part, left, front in (('wheel_fl', True, True), ('wheel_fr', False, True), ('wheel_rl', True, False), ('wheel_rr', False, False)):
        centre = np.array([(-1 if left else 1) * (OUTER - 0.1175), RADIUS, (-1 if front else 1) * WHEELBASE / 2])
        centres[part] = centre
        for m, p, n, on_body in shapes + brakes[front]:
            if not left:
                p, n = (p * [-1, 1, 1])[:, ::-1], (n * [-1, 1, 1])[:, ::-1]
            if on_body:
                p = p + [0, DROP, 0]
            B.add(p + centre, n, MAT[m], B.number('body' if on_body else part))
    return centres


def outside(B, parts):
    for i, (m, part) in RULES.items():
        P, N = parts[i][2], parts[i][3]
        mat = np.full(len(P), MAT[m])
        where = np.full(len(P), number(B, part, P))
        c = P.mean(1)
        if i in (64, 65, 68, 70, 106):
            u, lo, hi = pieces(P)
        if i == 62:
            mat[c[:, 2] > 0] = MAT['WINDOW']
        elif i == 106:
            mat[c[:, 2] > 0] = MAT['REARGLASS']
        elif i == 65:  # the feet of the wing
            where[hi[u][:, 1] > 1.2] = B.number('spoiler_0')
        elif i == 68:
            for j in range(len(lo)):
                q = u == j
                if lo[j][2] > 1.4:
                    where[q] = B.number('bumper_r')
                elif (hi[j] - lo[j]).max() < 0.10:
                    mat[q] = MAT['LAMP_TURN']
            front = (c[:, 2] < -1.56) & ((c[:, 1] < 0.578) | (np.abs(c[:, 0]) < 0.395))
            where[front] = B.number('bumper_f')
        elif i == 70:
            for j in range(len(lo)):
                if lo[j][1] > 0.8:
                    where[u == j] = B.number('door_l' if lo[j][0] < 0 else 'door_r')
                    mat[u == j] = MAT['GLOSS']
        if i == 66 or i in (10, 11, 12, 18, 19, 20, 34, 46):
            continue  # made new in evo_shell.py
        if i == 71:
            u = pieces(P)[0]
            for j in range(u.max() + 1):
                p, n = P[u == j], N[u == j]
                face = n.mean(1)[:, 2] < -0.3
                r = p.reshape(-1, 3)
                if np.ptp(r[:, 1]) > 0.45:
                    continue  # a plate that hid the cooler
                if face.any() and len(p) != 0:
                    t = shell.mesh(p[face])
                    B.make(t, 'PLASTIC', part, False, angle=20)
                    print('mesh', j, len(t), r.min(0).round(3), r.max(0).round(3))
                if r[:, 1].max() > 0.60:  # dark behind the upper opening
                    B.add(p + [0, 0, 0.022], n, MAT['RUBBER'], B.number(part))
            continue
        if m in ('HEADGLASS', 'LED_LOW', 'LED_HIGH', 'LAMP_TURN') or i in (26, 38, 29, 31, 41, 43):
            N = bc.smooth_normals(P, 38)
        p, n, e = shell.bend(P, N, np.stack([mat, where], 1), longest=0.075)
        B.add(p, n, e[:, 0], e[:, 1])
        if i in (63, 65):  # lining under the hood and in the lid of the boot
            n = N.mean(1)
            n /= np.linalg.norm(n, axis=1, keepdims=True) + 1e-12
            up = (n[:, 1] > (0.25 if i == 63 else -0.2)) & (True if i == 63 else hi[u][:, 1] < 1.2)
            p, q = P[up], N[up]
            mid = p.reshape(-1, 3).mean(0)
            p = (p - mid) * [0.985, 1, 0.985] + mid - q * 0.018
            B.add(p[:, ::-1], -q[:, ::-1], MAT['PLASTIC'], where[up])
    cab.SIGNS.append(('colour red', 3, 3, parts[72][2], np.full((len(parts[72][2]), 3, 2), 0.5), 'bumper_f', False))
    # the large cooler behind the opening, dark walls beside it
    B.make(box((-0.345, 0.295, -2.062), (0.345, 0.520, -2.010), 0.012), 'ALU', 'cooler_0', False)
    for k in range(17):
        B.make(box((-0.335, 0.302 + k * 0.0128, -2.0665), (0.335, 0.3055 + k * 0.0128, -2.061), 0.0), 'ALU', 'cooler_0', False)
    for s in (-1, 1):
        B.make(box(np.minimum((s * 0.345, 0.300, -2.070), (s * 0.420, 0.515, -2.000)), np.maximum((s * 0.345, 0.300, -2.070), (s * 0.420, 0.515, -2.000)), 0.016), 'ALU', 'cooler_0', False)
    B.make(sheet([[(x, y, -1.945 + 0.38 * max(abs(x) - 0.42, 0)) for x in np.linspace(-0.76, 0.76, 30)] for y in np.linspace(0.210, 0.560, 6)], (0, 0.4, -5)), 'RUBBER', 'bumper_f', False)
    B.make(sheet([[(x, y, -1.990) for x in np.linspace(-0.40, 0.40, 6)] for y in np.linspace(0.555, 0.700, 4)], (0, 0.6, -5)), 'RUBBER', 'bumper_f', False)
    # carpet behind the lamps of the back, metal of the doors that is seen when they stand open
    for s in (-1, 1):
        for part, zs in (('door_l' if s < 0 else 'door_r', (-0.850, 0.238)), ('door_rl' if s < 0 else 'door_rr', (0.262, 1.120))):
            for k, z in enumerate(zs):
                a, b = sorted((s * 0.776, s * (0.800 if part.startswith('door_r') and len(part) > 6 and k else 0.832)))
                d = 0.022 if k == 0 else -0.022
                B.make(box((a, 0.400 if not (len(part) > 6 and k) else 0.700, min(z, z + d)), (b, 0.800, max(z, z + d)), 0.006), 'PAINT', part, cabin=False)


def badges(B):
    outer = np.concatenate([p for p, m, q in zip(B.p, B.mat, B.part) if not bc.glassy(m[0]) and q[0] != B.number('spoiler_0')])
    for name, at, half, part in (('Lancer', (-0.330, 0.790, 2.36), (0.060, 0.0120), 'trunk'), ('EVOLUTION IX', (0.310, 0.790, 2.36), (0.090, 0.0120), 'trunk')):
        t, uv = e46.on_surface(outer, at, (0, 0, -1), (1, 0, 0), (0, 1, 0), half, 0.0022, (0, 0, 1, 1))
        cab.SIGNS.append((name, half[0] * 2000, half[1] * 2000, t, uv, part, False))
    e46.plates(B, outer, (('bumper_f', (0, 0.485, -2.40), (0, 0, 1), (-1, 0, 0)), ('bumper_r', (0, 0.560, 2.38), (0, 0, -1), (1, 0, 0))))


def picture(name, w, h):
    name = name.strip()
    p = symbols.Pen(w, h)
    chrome, white = (212, 214, 218), (228, 230, 232)
    if name in ('EVOLUTION IX', 'EVOLUTION', 'Lancer', 'MITSUBISHI MOTORS', 'MIVEC'):
        p.text(name, w=0.97 * w, h=0.90 * h, c=chrome if name != 'MIVEC' else (206, 24, 34))
    elif name == 'brembo':
        p.text('brembo', w=0.96 * w, h=0.90 * h, c=(236, 236, 238))
    elif name == 'MITSUBISHI':
        p.text('MITSUBISHI', w=0.97 * w, h=0.88 * h, c=(226, 226, 228))
    elif name == 'DOHC 16V':
        p.text('DOHC 16VALVE  INTERCOOLER TURBO', w=0.97 * w, h=0.62 * h, c=(210, 212, 216))
    elif name == '4G63':
        p.text('4G63  MIVEC', w=0.96 * w, h=0.86 * h, c=(24, 24, 26))
    elif name == 'CT9A':
        for k, t in enumerate(('MITSUBISHI MOTORS CORP.', 'CT9A   4G63T', '1997 ccm   210 kW', 'MADE IN JAPAN')):
            p.text(t, y=h * (0.15 + 0.235 * k), w=0.92 * w, h=0.16 * h, c=(24, 24, 26))
    elif name == 'diamonds':
        for x, y, turn in ((0.5, 0.27, 0), (0.27, 0.69, 1), (0.73, 0.69, 2)):
            c = np.array([0.5, 0.52])
            tip = np.array([(0.5, 0.04), (0.625, 0.28), (0.5, 0.52), (0.375, 0.28)]) - c
            a = turn * 2 * np.pi / 3
            q = tip @ np.array([[np.cos(a), np.sin(a)], [-np.sin(a), np.cos(a)]]) + c
            shape = np.r_[q, q[:1]] * [w, h]
            for k in np.linspace(0, 1, 24):
                m = shape[0] * (1 - k) + shape[2] * k
                p.line([tuple(shape[1] * (1 - abs(2 * k - 1)) + m * abs(2 * k - 1)), tuple(shape[3] * (1 - abs(2 * k - 1)) + m * abs(2 * k - 1))], 0.030 * w, white)
    elif name == 'gears6':
        x, y, t = (0.24, 0.48, 0.72), (0.30, 0.70), 0.035 * w
        for a in x:
            p.line([(a * w, y[0] * h), (a * w, y[1] * h)], t)
        p.line([(x[0] * w, h / 2), (0.92 * w, h / 2)], t)
        p.line([(0.92 * w, y[1] * h), (0.92 * w, h / 2)], t)
        for a, n in zip(x, ((1, 2), (3, 4), (5, 6))):
            p.text(str(n[0]), a * w, 0.16 * h, 0.2 * w, 0.17 * h)
            p.text(str(n[1]), a * w, 0.85 * h, 0.2 * w, 0.17 * h)
        p.text('R', 0.92 * w, 0.85 * h, 0.14 * w, 0.17 * h)
    elif name == 'radio9':
        p.text('MITSUBISHI', 0.17 * w, 0.24 * h, 0.26 * w, 0.20 * h, (150, 152, 156))
        p.text('CD 2  TR 04', 0.58 * w, 0.55 * h, 0.52 * w, 0.52 * h, (240, 120, 40))
        p.text('ST', 0.91 * w, 0.30 * h, 0.08 * w, 0.24 * h, (240, 120, 40))
    elif name == 'battery':
        p.box(0, 0, w, h, 0.05 * h, (150, 24, 28))
        p.text('12V 52Ah', 0.5 * w, 0.32 * h, 0.80 * w, 0.30 * h)
        p.text('+             -', 0.5 * w, 0.72 * h, 0.84 * w, 0.30 * h)
    else:
        return cab.picture(name, w, h)
    return p.im.resize((p.im.width // symbols.OVER, p.im.height // symbols.OVER), symbols.Image.LANCZOS)


def cabin(B, parts):
    for i, (m, part) in CABIN.items():
        P, N = parts[i][2], parts[i][3]
        if i in (78, 85, 83, 90):
            P, N = cut(P, N, (0.655, 0.718, 0.742, 0.872))
        mat = np.full(len(P), MAT[m])
        where = np.full(len(P), number(B, part, P))
        c = P.mean(1)
        u, lo, hi = pieces(P)
        keep = np.ones(len(P), bool)
        if i in (78, 85, 83, 90):  # panel, cloth in the middle, arm rest, switches
            for j in range(len(lo)):
                size = hi[j] - lo[j]
                q = u == j
                if size[2] > 0.60:
                    inner = np.abs(lo[j][0]) < 0.75 or np.abs(hi[j][0]) < 0.75
                    if inner:
                        mat[q & (c[:, 1] > 0.742) & (c[:, 1] < 0.872)] = MAT['CLOTH']
                        mat[q & (c[:, 1] > 0.655) & (c[:, 1] < 0.718)] = MAT['LEATHER']
                    else:
                        mat[q] = MAT['PLASTIC']
                elif size[1] < 0.04:
                    mat[q] = MAT['PLASTIC']
                elif lo[j][1] > 0.79:
                    mat[q] = MAT['CHROME']
                elif hi[j][1] < 0.62:
                    mat[q] = MAT['PLASTIC']
        elif i == 92:
            for j in range(len(lo)):
                if hi[j][1] > 0.66:
                    mat[u == j] = MAT['ALU'] if hi[j][1] - lo[j][1] < 0.03 else MAT['LEATHER']
                elif 0.60 < lo[j][1] and hi[j][1] < 0.64 and lo[j][2] < -0.3:
                    mat[u == j] = MAT['CHROME']
        elif i == 95:  # the middle of the wheel; the three spokes
            for j in range(len(lo)):
                size = hi[j] - lo[j]
                mat[u == j] = MAT['LEATHER'] if size[0] > 0.30 else MAT['TRIM'] if size[0] > 0.10 else MAT['ALU']
        elif i == 96:  # seats: cloth in the middle, a harder kind at the sides, plastic below
            P = P.copy()
            for j in range(len(lo)):
                size = hi[j] - lo[j]
                if hi[j][2] < 0.535:  # the front seats stand nearer to the wheel
                    P[u == j] -= [0, 0, 0.055]
                if hi[j][1] < 0.66 and max(size) < 0.12:
                    mat[u == j] = MAT['PLASTIC']
                if size.max() < 0.06:
                    mat[u == j] = MAT['PLASTIC']
        elif i == 113:
            for j in range(len(lo)):
                size, q = hi[j] - lo[j], u == j
                if lo[j][1] < 0.36:  # the floor and the walls of the front
                    mat[q] = np.where(c[q, 1] < 0.62, MAT['CARPET'], MAT['TRIM'])
                elif lo[j][1] < 0.45:
                    mat[q] = MAT['TRIM']
                elif abs(lo[j][0] + hi[j][0]) < 0.05 and size[0] < 0.30 and hi[j][2] < -0.38 and lo[j][1] > 1.20:
                    mat[q] = MAT['TRIM']  # inner mirror
                elif size.max() < 0.20:
                    mat[q] = MAT['PLASTIC'] if lo[j][1] < 1.35 else MAT['TRIM']
                elif abs(lo[j][0] + hi[j][0]) < 0.05 and size[0] < 0.30 and lo[j][2] > 1.0:
                    mat[q] = MAT['TRIM']  # housing of the third lamp
                elif size[1] < 0.02:
                    mat[q] = MAT['CARPET']
        elif i == 114:
            for j in range(len(lo)):
                q = u == j
                if hi[j][1] < 0.66 and lo[j][2] < -0.70 and hi[j][0] - lo[j][0] < 0.08:  # pedals: in the order of a car with the wheel on the left
                    P = P.copy()
                    P[q] = P[q] - [2 * (-0.392), 0, 0] * np.array([1, 1, 1]) if False else P[q]
                    mat[q] = MAT['ALU'] if hi[j][1] < 0.55 else MAT['PLASTIC']
                    keep[q] = False
                elif hi[j][0] - lo[j][0] > 0.30 and hi[j][0] - lo[j][0] < 0.40 and lo[j][1] > 0.69:
                    mat[q] = MAT['PLASTIC']  # frame around the radio
        elif i == 77:
            pass
        B.add(P[keep], N[keep], mat[keep], where[keep], True)
        if i == 114 and (~keep).any():
            p, n = P[~keep], N[~keep]
            pedal = -0.392
            way = np.array([-1.0, 1, 1])
            B.add(((p - [pedal, 0, 0]) * way + [pedal, 0, 0])[:, ::-1], (n * way)[:, ::-1], mat[~keep], where[~keep], True)
    P, N = parts[76][2], parts[76][3]
    u, lo, hi = pieces(P)
    plate = None
    for j in range(len(lo)):
        q = u == j
        size = hi[j] - lo[j]
        if size[0] > 0.40:
            plate = P[q]  # the plate of the instruments: gets real ones
            continue
        m = 'PLASTIC'
        B.add(P[q], N[q], MAT[m], B.number('body'), True)
    cab.box_, cab.turned_ = box, turned
    instruments(B, plate)
    middle(B)
    helm(B, parts)
    fittings(B)


def instruments(B, plate):
    q = (plate.reshape(-1, 3) - FACE[1]) @ FACE[0].T
    print('plate of the instruments', q.min(0).round(4), q.max(0).round(4))
    t = q.reshape(-1, 3, 3)[..., :2] / PIXEL * [1, -1] + [640, 268]
    shape = shapely.union_all([shapely.Polygon(k).buffer(0.6) for k in t if abs((k[1] - k[0])[0] * (k[2] - k[0])[1] - (k[1] - k[0])[1] * (k[2] - k[0])[0]) > 1e-3]).buffer(3)
    shape = shapely.Polygon(shape.exterior if shape.geom_type == 'Polygon' else max(shape.geoms, key=lambda g: g.area).exterior).simplify(1.5)
    print('in the picture', np.round(shape.bounds, 0))
    make = lambda t, mat, part, uv, angle: B.make(t, mat, part, uv=uv, angle=angle)
    lift = 0.0
    f = (FACE[0], FACE[1] + lift * FACE[0][2])
    cab.dial_set(make, f, PIXEL, DIALS, shape, 0.9, 'ALU', 0.7)
    x0, y0, x1, y1 = shape.bounds
    B.make(put(box(((x0 - 640) * PIXEL, (268 - y1) * PIXEL, -0.030), ((x1 - 640) * PIXEL, (268 - y0) * PIXEL, -0.022)), f), 'PLASTIC')


GAUGES = frame((0, 0.7415, -0.6610), (1, 0, 0), (0, 0.055, -0.019))


def middle(B):
    """Radio, the three round gauges for boost, oil and volts, climate, gear lever."""
    f = frame((0, 0.8020, -0.6735), (1, 0, 0), (0, 0.059, -0.027))
    B.make(put(box((-0.088, -0.029, -0.006), (0.088, 0.029, 0.0030), 0.0025), f), 'PLASTIC')
    B.make(put(box((-0.045, 0.0005, 0.002), (0.055, 0.0205, 0.0040), 0.0012), f), 'GLOSS')
    sign(B, f, 0.005, 0.0105, 0.094, 0.0175, 'radio9', lift=0.0043)
    for k in range(6):
        key(B, f, -0.036 + k * 0.0178, -0.0148, 0.0155, 0.0095, str(k + 1), lift=0.0030, up=0.0025, fill=0.62)
    for x, name in ((-0.0660, 'VOL'), (0.0735, 'TUNE')):
        knob(B, turned, move(f, x, 0.004, 0.0028), 0.0105, 0.012)
    sign(B, f, -0.0660, -0.0145, 0.013, 0.0036, 'VOL', lift=0.0034)
    # the three gauges are one picture that the game draws
    g = GAUGES
    B.make(put(box((-0.090, -0.0300, -0.010), (0.090, 0.0300, 0.0008), 0.0020), g), 'PLASTIC')
    t, uv = cab.quad(move(g, 0, 0, 0.0014), 0.1600, 0.0582)
    B.make(t, 'SCREEN_MID', uv=uv)
    # climate: three knobs with their scales
    f = frame((0, 0.6325, -0.6570), (1, 0, 0), (0, 0.060, -0.014))
    for x, name in ((-0.0675, 'fan'), (0, 'TEMP'), (0.0675, 'airflow')):
        sign(B, f, x, 0, 0.0460, 0.0460, 'dots', lift=0.0030)
        sign(B, f, x, 0.0235, 0.012 if name != 'TEMP' else 0.018, 0.0066, name, lift=0.0032)
    # hazard lights between the vents
    f = frame((0, 0.905, -0.7205), (1, 0, 0), (0, 0.4, -0.92))
    key(B, f, 0, 0, 0.026, 0.012, 'hazard', lift=0.0010, up=0.0030, fill=0.80, wide=0.44)
    g = frame((0, 0.6985, -0.4345), (1, 0, 0), (0, 0.10, -1))
    B.make(put(turned([(0.0010, -0.003), (0.0170, -0.003), (0.0175, 0.0002), (0.0160, 0.0016), (0.0010, 0.0022)], 40), g), 'GLOSS')
    sign(B, g, 0, 0, 0.0240, 0.0205, 'gears6', lift=0.0025)


def helm(B, parts):
    r, u = np.array([1.0, 0, 0]), np.cross(AXIS, [1.0, 0, 0])
    f = (np.stack([r, u, AXIS]), HUB)
    q = (parts[95][2].reshape(-1, 3) - HUB) @ f[0].T
    away = np.linalg.norm(q[:, :2], axis=1)
    k = away > away.max() - 0.030
    print('rim: radius %.4f tube %.4f plane %.4f' % ((away[k].max() + away[k].min()) / 2, (q[k, 2].max() - q[k, 2].min()) / 2, q[k, 2].mean()), 'centre', q[k, :2].mean(0).round(4), 'x', q[k, 0].min().round(3), q[k, 0].max().round(3), 'y', q[k, 1].min().round(3), q[k, 1].max().round(3))
    R, T = away.max() - 0.0150, 0.0152
    for t0, t1 in ((25, 155), (205, 250), (290, 335)):
        ts = np.radians(np.linspace(t0, t1, 90))
        a = np.pi - 0.75
        line = np.array([((R + T * np.cos(a)) * np.cos(t), (R + T * np.cos(a)) * np.sin(t), T * np.sin(a) + q[k, 2].mean()) for t in ts])
        up = np.array([(np.cos(a) * np.cos(t), np.cos(a) * np.sin(t), np.sin(a)) for t in ts])
        for side in (-1, 1):
            seam(B, put(line, f), up @ f[0], ('red',), 'steering', 0.0056, 0.0050, 0.00042, 0.95 * side)
    hub = q[away < 0.030]
    sign(B, f, 0, 0.004, 0.0400, 0.0360, 'diamonds', 'steering', hub[:, 2].max() + 0.0012)
    sign(B, f, 0, -0.0430, 0.0260, 0.0046, 'AIRBAG', 'steering', q[away < 0.055][:, 2].max() + 0.0012)


def fittings(B):
    """Visors are in the source; belts, mats, the lamp, loudspeakers."""
    for s in (-1, 1):
        line = spline([(s * 0.655, 1.110, 0.262), (s * 0.668, 1.040, 0.255), (s * 0.672, 0.850, 0.245), (s * 0.668, 0.640, 0.235), (s * 0.655, 0.420, 0.215)], 24)
        rows = [[p + np.array([0, 0, -0.023]), p + np.array([-s * 0.0012, 0, -0.022]), p + np.array([-s * 0.0012, 0, 0.022]), p + np.array([0, 0, 0.023])] for p in line]
        B.make(sheet(rows, (0, 0.8, 0.2)), 'BELT', angle=50)
        a, b = sorted((s * 0.180, s * 0.600))
        B.make(box((a, 0.338, -0.760), (b, 0.350, -0.400), 0.005), 'CARPET')
        sign(B, frame((s * 0.390, 0.3505, -0.470), (1, 0, 0), (0, 0, -1)), 0, 0, 0.140, 0.022, 'EVOLUTION', lift=0.0006)
        a, b = sorted((s * 0.792, s * 0.800))
        B.make(box((a, 0.420, -0.960), (b, 0.790, -0.800)), 'PLASTIC')  # no light through the gap in front of the door
        a, b = sorted((s * 0.690, s * 0.765))
        B.make(box((a, 0.3560, -0.50), (b, 0.3595, 0.10), 0.001), 'ALU')
        sign(B, frame((s * 0.7275, 0.3597, -0.20), (0, 0, -s), (s, 0, 0)), 0, 0, 0.170, 0.024, 'EVOLUTION', lift=0.0002)
        B.make(box((s * 0.36 - 0.080, 1.068, 1.40), (s * 0.36 + 0.080, 1.082, 1.56), 0.006), 'PLASTIC')
        sign(B, frame((s * 0.36, 1.0825, 1.48), (1, 0, 0), (0, 0, -1)), 0, 0, 0.140, 0.140, 'grille', lift=0.0004)
    B.make(box((-0.096, 1.0800, 1.612), (0.096, 1.1220, 1.632), 0.004), 'LAMP_THIRD')
    B.make(box((-0.042, 1.4000, -0.210), (0.042, 1.4040, -0.150), 0.002), 'AMBIENT')


def main():
    rays = int(sys.argv[1]) if len(sys.argv) > 1 else 128
    B = e46.Builder()
    parts = load()
    centres = wheels(B, parts)
    outside(B, parts)
    cabin(B, parts)
    P = parts[63][2]
    bx, lk, od = raytrace.build_bvh(P.astype(np.float32))
    T = P[od].astype(np.float32)
    lid = lambda x, z: min(float(raytrace.nearest(bx, lk, T, np.array([x, 0, z], np.float32), np.array([0, 1, 0], np.float32))[0]), 0.95)
    evo_bay.engine(B, lid)
    evo_bay.boot(B)
    shell.lamps(B, parts)
    shell.wing(B)
    shell.fins(B, np.concatenate([parts[68][2], parts[62][2] + [0, -0.5, 0]]))
    badges(B)
    for f, front in NAMES:
        sign(B, f, 0, 0, 0.074 if front else 0.052, 0.0150 if front else 0.0110, 'brembo', cabin=False)
    cab.prints(B, 'evo', picture, {'diamonds': (60, 54)})
    marks = [('steering_axis', HUB, AXIS), ('eye', EYE), ('dials', FACE[1], FACE[0][2])]
    for name, i in (('low', 35), ('high', 37)):
        q = parts[i][2].reshape(-1, 3)
        m = (q.min(0) + q.max(0)) / 2 - [0, 0, 0.03]
        marks += [(name + '_l', m * [-1 if m[0] > 0 else 1, 1, 1]), (name + '_r', m * [1 if m[0] > 0 else -1, 1, 1])]
        print(name, m.round(3))
    q = parts[69][2].reshape(-1, 3)
    q = q[q[:, 2] > q[:, 2].max() - 0.02]
    m = (q.min(0) + q.max(0)) / 2
    marks.append(('exhaust_1', m + [0, 0, 0.01]))
    print('exhaust', m.round(3))
    marks += [('hinge_hood', (0, 0.980, -1.040), (1, 0, 0)), ('hinge_trunk', (0, 1.090, 1.600), (1, 0, 0)), ('hinge_door_l', (-0.838, 0.60, -0.850), (0, 1, 0)), ('hinge_door_r', (0.838, 0.60, -0.850), (0, 1, 0)),
              ('hinge_door_rl', (-0.838, 0.60, 0.262), (0, 1, 0)), ('hinge_door_rr', (0.838, 0.60, 0.262), (0, 1, 0))]
    turning = [B.number(k) for k in centres]
    B.p = [p if q[0] in turning else p - [0, DROP, 0] for p, q in zip(B.p, B.part)]
    marks = [(n, np.array(at, float) - [0, DROP, 0], *more) for n, at, *more in marks]
    e46.finish(B, centres, OUT, marks, {B.number(k): c - [0, DROP, 0] for k, c in PIVOTS.items()}, (-0.88, 0.88, -2.2, 2.25),
               (('hood', (-0.76, 0.16, -2.06), (0.76, 0.97, -1.00), 0.45), ('trunk', (-0.70, 0.41, 1.38), (0.70, 1.07, 2.12), 0.40)), rays)
    return B, centres, rays


if __name__ == '__main__':
    main()
