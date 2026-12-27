"""Makes the Smart fortwo (first generation, as Brabus tuned it) of the game from the model of rufus33 (CC BY 4.0): real measures, rounder panels,
parts that open, materials, a new cabin with the round instruments, engine in the back, baked light.
Writes game/data/cars/smart_fortwo_brabus_2004/car.gcm.  build_smart.py [rays per point]"""
import os
import sys

import numpy as np
from scipy.ndimage import minimum_filter
from scipy.sparse import coo_matrix
from scipy.sparse.csgraph import connected_components

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import build_car as bc  # noqa: E402
import build_e46 as e46  # noqa: E402
import e46_cabin as cab  # noqa: E402
import raytrace  # noqa: E402
import smart_cabin as inside  # noqa: E402

ROOT, MAT = e46.ROOT, e46.MAT
NAME = 'smart_fortwo_brabus_2004'
SOURCE = os.path.join(ROOT, 'assets', 'cars', NAME, 'source.glb')
OUT = os.path.join(ROOT, 'game', 'data', 'cars', NAME)
WHEELBASE, SCALE = 1.812, 0.00912
RADIUS, RIM, WIDTH = 0.2868, 0.1905, {'f': 0.182, 'r': 0.200}  # 175/55 R15, 195/50 R15
OUTER = {'f': 0.727, 'r': 0.735}  # outer side of the tyres
box, turned = e46.box, e46.turned
sheet, spline, tube, frame, put, out, sign, key, seam, move, knob = cab.sheet, cab.spline, cab.tube, cab.frame, cab.put, cab.out, cab.sign, cab.key, cab.seam, cab.move, cab.knob


def pieces(P, grain=1e-4):
    """Number of the piece every triangle belongs to, the largest is 0."""
    k = np.unique(np.round(P.reshape(-1, 3) / grain).astype(np.int64), axis=0, return_inverse=True)[1].reshape(-1, 3)
    g = coo_matrix((np.ones(len(k) * 2), (np.r_[k[:, 0], k[:, 1]], np.r_[k[:, 1], k[:, 2]])), shape=(k.max() + 1,) * 2)
    c = connected_components(g, False)[1][k[:, 0]]
    u, count = np.unique(c, return_counts=True)
    order = np.argsort(-count, kind='stable')
    rank = np.empty(len(u), int)
    rank[order] = np.arange(len(u))
    return rank[np.searchsorted(u, c)]


def curved(P, N, steps=3):
    """Rounds the panels: every triangle becomes a curved one (after Vlachos), neighbours share their edges, so nothing gapes."""
    N = N / (np.linalg.norm(N, axis=2, keepdims=True) + 1e-12)
    ids = np.unique(np.round(P.reshape(-1, 3) / 1e-5).astype(np.int64), axis=0, return_inverse=True)[1].reshape(-1, 3)
    ends = np.empty((len(P), 3, 2, 3))  # edge k from corner k to k + 1: control points near its first and its second end
    keys = np.empty((len(P), 3, 2), np.int64)
    top = ids.max() + 1
    for k in range(3):
        a, b = k, (k + 1) % 3
        for e, (i, j) in enumerate(((a, b), (b, a))):
            d = P[:, j] - P[:, i]
            ends[:, k, e] = (2 * P[:, i] + P[:, j] - (d * N[:, i]).sum(1, keepdims=True) * N[:, i]) / 3
            keys[:, k, e] = ids[:, i] * top + ids[:, j]
    u, inv = np.unique(keys.reshape(-1), return_inverse=True)
    n = np.bincount(inv)
    flat = ends.reshape(-1, 3)
    mean = np.stack([np.bincount(inv, flat[:, i]) / n for i in range(3)], 1)
    ends = mean[inv].reshape(ends.shape)
    middle = ends.reshape(len(P), 6, 3).mean(1) * 1.5 - P.mean(1) * 0.5
    grid = [(i, j) for i in range(steps + 1) for j in range(steps + 1 - i)]
    at = {q: m for m, q in enumerate(grid)}
    pts, nor = [], []
    for i, j in grid:
        v, w = i / steps, j / steps
        t = 1 - v - w
        p = (P[:, 0] * t ** 3 + P[:, 1] * v ** 3 + P[:, 2] * w ** 3 + 3 * ends[:, 0, 0] * t * t * v + 3 * ends[:, 0, 1] * t * v * v + 3 * ends[:, 1, 0] * v * v * w + 3 * ends[:, 1, 1] * v * w * w
             + 3 * ends[:, 2, 0] * w * w * t + 3 * ends[:, 2, 1] * w * t * t + 6 * middle * t * v * w)
        q = N[:, 0] * t + N[:, 1] * v + N[:, 2] * w
        pts.append(p), nor.append(q / (np.linalg.norm(q, axis=1, keepdims=True) + 1e-12))
    pts, nor = np.stack(pts, 1), np.stack(nor, 1)
    tri = []
    for i in range(steps):
        for j in range(steps - i):
            tri.append((at[i, j], at[i + 1, j], at[i, j + 1]))
            if i + j < steps - 1:
                tri.append((at[i + 1, j], at[i + 1, j + 1], at[i, j + 1]))
    tri = np.array(tri)
    return pts[:, tri].reshape(-1, 3, 3), nor[:, tri].reshape(-1, 3, 3)


def load():
    turn = np.array([[0, 0, -1.0], [0, 1.0, 0], [1.0, 0, 0]])  # its front looks to +x
    a = 0.0100  # it stands a little askew
    skew = np.array([[np.cos(a), 0, np.sin(a)], [0, 1, 0], [-np.sin(a), 0, np.cos(a)]])
    raw = e46.read(SOURCE)
    move_ = lambda p: (p @ turn) * SCALE @ skew
    hub = lambda i: (lambda q: (q.min(0) + q.max(0)) / 2)(move_(raw[i][2]).reshape(-1, 3))
    fl, fr, rr, rl = hub(47), hub(48), hub(49), hub(50)
    zero = np.array([(fl[0] + fr[0] + rr[0] + rl[0]) / 4, move_(raw[47][2])[..., 1].min(), (fl[2] + fr[2] + rl[2] + rr[2]) / 4])
    print('hubs', *(np.round(q - zero, 3).tolist() for q in (fl, fr, rl, rr)))
    parts = []
    for name, material, p, n in raw:
        p, n = move_(p) - zero, n @ turn @ skew
        n /= np.linalg.norm(n, axis=2, keepdims=True) + 1e-12
        wrong = (np.cross(p[:, 1] - p[:, 0], p[:, 2] - p[:, 0]) * n.sum(1)).sum(1) < 0
        p[wrong], n[wrong] = p[wrong][:, ::-1], n[wrong][:, ::-1]
        parts.append((material, p, n))
    return parts


def middle_of(P, c):
    lo, hi = np.full((c.max() + 1, 3), 9.0), np.full((c.max() + 1, 3), -9.0)
    np.minimum.at(lo, c, P.min(1)), np.maximum.at(hi, c, P.max(1))
    return lo, hi


def outside(B, parts):
    """The panels of the source with their materials. What belongs together is told by the places of its pieces."""
    S = lambda s: 'l' if s < 0 else 'r'
    m_z = lambda lo, hi: hi[2] < -0.5 and lo[1] > 0.93  # wipers: too thin to be rounded

    def add(i, rule, round_=0):
        """rule: middle, lowest, highest corner of a piece, its number -> material, part, cabin; None: away"""
        m, P, N = parts[i]
        c = pieces(P)
        lo, hi = middle_of(P, c)
        for k in range(c.max() + 1):
            q = c == k
            r = rule((lo[k] + hi[k]) / 2, lo[k], hi[k], k)
            if r is None:
                continue
            p, n = P[q], N[q]
            if round_ and not (i == 3 and m_z(lo[k], hi[k])):
                p, n = curved(p, n, round_)
            B.add(p, n, MAT[r[0]], B.number(r[1]), r[2] if len(r) > 2 else False)

    def panels(m, lo, hi, k):  # painted plastic panels
        if hi[1] - lo[1] < 0.13 and hi[2] < -1.2:
            return None  # holder of the plate
        if m[2] > 0.3:
            if lo[2] > 0.95 and hi[1] > 1.0:
                return 'LAMP_INSIDE', 'body'
            return 'PAINT', 'bumper_r'
        if abs(m[0]) < 0.15:
            return ('PAINT', 'hood') if m[1] > 0.6 else ('PAINT', 'bumper_f')
        return 'PAINT', 'body'

    add(7, panels, 3)
    add(9, lambda m, lo, hi, k: ('SHELL', 'body') if k < 4 or m[2] < 0 else ('CHROME', 'body'), 3)  # the safety cell
    P, N = parts[10][1:]
    c, up = pieces(P), P[..., 1].min(1) > 1.040  # the flap; the thin frame around the glass goes up with it
    for q, part in ((~up, 'trunk_2'), (up, 'trunk')):
        q = q & (c == 0)
        B.add(*curved(P[q], N[q], 3), MAT['PAINT'], B.number(part), False)
    add(37, lambda m, lo, hi, k: ('PAINT', 'door_' + S(m[0])), 3)
    add(8, lambda m, lo, hi, k: ('PLASTIC', 'trunk'), 2)
    add(31, lambda m, lo, hi, k: ('WINDOW', 'trunk'), 2)
    add(51, lambda m, lo, hi, k: ('WINDSCREEN' if k == 0 else 'WINDOW', 'body'), 2)
    add(52, lambda m, lo, hi, k: ('WINDOW', 'door_' + S(m[0])), 2)
    add(5, lambda m, lo, hi, k: ('PLASTIC', 'body'))
    add(16, lambda m, lo, hi, k: ('RUBBER', 'bumper_f'))
    add(13, lambda m, lo, hi, k: ('CHROME', 'bumper_f'), 2)
    add(28, lambda m, lo, hi, k: ('LAMP_REAR', 'body'), 2), add(29, lambda m, lo, hi, k: ('LAMP_TURN', 'body'), 2), add(30, lambda m, lo, hi, k: ('LAMP_REVERSE', 'body'), 2)
    add(17, lambda m, lo, hi, k: ('HEADGLASS', 'body' if m[1] > 0.65 else 'bumper_f'), 2)

    def black(m, lo, hi, k):  # grilles, frames, skirts, wipers; the rest stands in the cabin
        if hi[2] < -1.12:
            return 'PLASTIC', 'bumper_f'
        if hi[1] < 0.40:
            return 'PLASTIC', 'skirts_0' if abs(m[0]) > 0.5 else 'body'
        if hi[1] - lo[1] > 0.3 and lo[2] < -0.9:
            return 'GLOSS', 'body'
        if m[2] < -0.62 and lo[1] > 0.93:
            return 'PLASTIC', 'body'
        if m[2] > 0.95:
            return 'PLASTIC', 'trunk' if abs(m[0]) < 0.5 else 'body'
        if abs(m[0]) > 0.60:
            return 'PLASTIC', 'body'
        return None

    add(3, black, 2)
    add(36, lambda m, lo, hi, k: ('PLASTIC', 'mirror_' + S(m[0])) if abs(m[0]) > 0.70 and hi[2] < -0.3 else ('PLASTIC', 'door_' + S(m[0])), 2)

    def metal(m, lo, hi, k):
        if abs(m[0]) > 0.64 and m[2] < -0.3 and lo[1] > 0.9:
            return 'GLOSS', 'mirror_' + S(m[0])
        return None

    add(40, metal, 3)
    add(43, lambda m, lo, hi, k: ('MIRROR', 'mirror_' + S(m[0])), 2)

    def lamps(m, lo, hi, k):
        if hi[2] < -0.85 and lo[1] > 0.90:
            return 'PLASTIC', 'body'  # wipers, slots before the windscreen
        if hi[2] < -0.85 and abs(m[0]) > 0.28 and lo[1] > 0.66:
            return 'CHROME', 'body'
        if hi[2] < -1.15:
            return 'CHROME', 'hood' if m[1] > 0.62 else 'bumper_f'
        return None

    add(11, lamps, 2)

    def bright(m, lo, hi, k):
        if m[2] > 0.8 and hi[1] < 0.33:
            return 'EXHAUST', 'diffuser_0'
        if hi[2] < -0.85 and lo[1] > 0.6 and abs(m[0]) > 0.3:
            return 'LAMP_INSIDE', 'body'
        return ('PLASTIC', 'bumper_f') if hi[2] < -1.1 else None

    add(12, bright, 2)
    add(15, lambda m, lo, hi, k: ('CHROME', 'trunk') if m[1] < 1.1 else ('PLASTIC', 'trunk'), 2)
    add(21, lambda m, lo, hi, k: ('CLOTH', 'trunk_2'), 2)


def wheels(B, parts):
    """The left rear wheel is the pattern. Its rim is brought down to 15 inches, tyres, discs and nuts are made here."""
    P, N = parts[46][1], parts[46][2]
    q = (P[..., 0].mean(1) < 0)
    P, N = P[q], N[q]
    lo, hi = P.reshape(-1, 3).min(0), P.reshape(-1, 3).max(0)
    mid = np.array([-0.643, (lo[1] + hi[1]) / 2, (lo[2] + hi[2]) / 2])
    k = (RIM + 0.0130) / ((hi[1] - lo[1]) / 2)
    shapes = [('RIM', *curved((P - mid) * [1, k, k], N, 2), 0)]
    P, N = parts[41][1], parts[41][2]  # bed of the rim
    q = (P[..., 0].mean(1) < 0) & (P[..., 2].mean(1) > 0)
    shapes.append(('RIM', *curved((P[q] - mid) * [0.98, k * 0.985, k * 0.985], N[q], 2), 0))
    side = np.array([[0, 0, -1.0], [0, 1.0, 0], [1.0, 0, 0]])  # turned around the axle, outside is -x
    own = lambda t, m, angle=40, on=0: shapes.append((m, t, bc.smooth_normals(t, angle), on))
    own(e46.turned([(0.062, -0.012), (0.136, -0.012), (0.138, -0.010), (0.138, 0.000), (0.136, 0.002), (0.062, 0.002)], 72) @ side + [-0.012, 0, 0], 'DISC')
    own(e46.turned([(0.020, 0.004), (0.066, 0.004), (0.068, 0.0), (0.066, -0.040), (0.062, -0.044), (0.010, -0.044)], 48) @ side + [-0.012, 0, 0], 'ALU')
    for t, m in ((bc.caliper(False) * [-0.72, 0.755, 0.755] + [-0.006, 0, 0], 'CALIPER'),):
        own(e46.fix(t), m, 35, 1)
    for part, left, front in (('wheel_fl', True, True), ('wheel_fr', False, True), ('wheel_rl', True, False), ('wheel_rr', False, False)):
        f = 'f' if front else 'r'
        sgn = -1 if left else 1
        centre = np.array([sgn * (OUTER[f] - WIDTH[f] / 2), RADIUS, (-1 if front else 1) * WHEELBASE / 2])
        CENTRES[part] = centre
        for m, p, n, on in shapes + [('TYRE', *(lambda t: (t, bc.smooth_normals(t, 40)))(e46.tyre(RADIUS, RIM, WIDTH[f])), 0)]:
            if not left:
                p, n = (p * [-1, 1, 1])[:, ::-1], (n * [-1, 1, 1])[:, ::-1]
            B.add(p + centre, n, MAT[m], B.number('body' if on else part))


CENTRES = {}


def liner(B, parts):
    """Dark strips right behind the two gaps in the panel at the back."""
    P = np.concatenate([p for p, m in zip(B.p, B.mat) if m[0] == MAT['PAINT']])
    bx, lk, od = raytrace.build_bvh(P.astype(np.float32))
    T = P[od].astype(np.float32)
    for s in (-1, 1):
        xs, ys = s * np.linspace(0.400, 0.530, 14), np.linspace(0.360, 0.690, 23)
        z = np.array([[2.0 - raytrace.nearest(bx, lk, T, np.array([x, y, 2.0], np.float32), np.array([0, 0, -1], np.float32))[0] for x in xs] for y in ys])
        z = np.where((z < 1.0) | (z > 1.5), np.nan, z)
        for r in z:
            ok = ~np.isnan(r)
            r[:] = np.interp(np.arange(len(r)), np.nonzero(ok)[0], r[ok]) if ok.any() else np.nan
        z = np.where(np.isnan(z), np.nanmin(z), z)
        z = minimum_filter(z, (3, 3), mode='nearest') - 0.016
        B.make(sheet([[(x, y, z[i, j]) for j, x in enumerate(xs)] for i, y in enumerate(ys)], (0, 0.5, 9)), 'RUBBER', 'bumper_r', False)


def details(B, parts):
    """Lenses, lamps, badges, plates, cap of the tank."""
    B.make(e46.box((-0.160, 1.4900, 1.132), (0.160, 1.5030, 1.150), 0.003), 'LAMP_THIRD', cabin=False)
    m, P, N = parts[25]
    B.add(*curved(P, N, 2), MAT['SHELL'], B.number('body'))
    m, P, N = parts[1]
    B.add(*curved(P, N, 2), MAT['CHROME'], B.number('body'))
    m, P, N = parts[22]
    B.add(P, N, MAT['EXHAUST'], B.number('diffuser_0'))
    for s in (-1, 1):
        for y, z in ((1.026, 1.150), (0.926, 1.158), (0.830, 1.166)):  # dark cups behind the round lamps
            g = (np.eye(3), np.array([s * 0.608, y, z - 0.022]))
            B.make(put(turned([(0.001, 0.0), (0.048, 0.0), (0.050, 0.006)], 32), g), 'LAMP_INSIDE', cabin=False)
        # main beam: a lens in the large reflector; the small round one is the dipped beam
        g = (np.array([[-1.0, 0, 0], [0, 1.0, 0], [0, 0, -1.0]]), np.array([s * 0.495, 0.835, -1.000]))
        B.make(put(turned([(0.001, 0.034), (0.018, 0.031), (0.032, 0.022), (0.040, 0.008), (0.041, 0.0)], 40), g), 'LED_HIGH', cabin=False)
        B.make(put(turned([(0.0405, 0.0), (0.0425, 0.010), (0.0465, 0.010), (0.0480, 0.0)], 40), g), 'CHROME', cabin=False)
        g = (g[0], np.array([s * 0.405, 0.762, -1.090]))
        B.make(put(turned([(0.001, 0.026), (0.016, 0.024), (0.028, 0.017), (0.035, 0.004)], 40), g), 'LED_LOW', cabin=False)
        g = (g[0], np.array([s * 0.565, 0.850, -0.945]))
        B.make(put(turned([(0.001, 0.016), (0.012, 0.014), (0.019, 0.004), (0.020, 0.0)], 32), g), 'LAMP_TURN', cabin=False)
        g = (g[0], np.array([s * 0.340, 0.555, -1.205]))
        B.make(put(turned([(0.001, 0.016), (0.016, 0.014), (0.026, 0.006), (0.029, 0.0)], 36), g), 'LED_DAY', 'bumper_f', False)
        # repeater on the wing
        g = (np.array([[0, 0, s * 1.0], [0, 1.0, 0], [-s * -1.0, 0, 0]]), np.array([s * 0.700, 0.800, -0.640]))
        t = turned([(0.001, 0.010), (0.010, 0.009), (0.018, 0.005), (0.021, 0.0)], 32) * [1.5, 0.8, 1]
        B.make(e46.fix(put(t, g)), 'LAMP_TURN', cabin=False)
    outer = np.concatenate([p for p, m in zip(B.p, B.mat) if m[0] == MAT['PAINT']])
    e46.plates(B, outer, (('bumper_f', (0, 0.420, -1.60), (0, 0, 1), (-1, 0, 0)), ('trunk_2', (0, 0.870, 1.50), (0, 0, -1), (1, 0, 0))), 0.86)


def seats(parts):
    """The shells of the source, rounded: edges in leather, the middle in the colour of the seats."""
    out_ = []
    m, P, N = parts[19]
    c = pieces(P)
    q = c != 10
    out_.append(('LEATHER', *curved(P[q], N[q], 4)))
    m, P, N = parts[14]
    c = pieces(P)
    q = np.isin(c, (3, 4, 5, 6, 7, 8))
    out_.append(('SEAT', *curved(P[q], N[q], 4)))
    return out_


def main():
    rays = int(sys.argv[1]) if len(sys.argv) > 1 else 128
    B = e46.Builder()
    parts = load()
    outside(B, parts)
    details(B, parts)
    liner(B, parts)
    wheels(B, parts)
    inside.cabin(B, seats(parts))
    m, P, N = parts[14]  # roof lining, covers of the pillars
    c = pieces(P)
    B.add(*curved(P[c == 2], N[c == 2], 3), MAT['CLOTH'], B.number('body'), True)
    m, P, N = parts[20]
    c = pieces(P)
    for k, mat in ((3, 'CLOTH'), (5, 'CLOTH'), (6, 'CLOTH'), (7, 'CLOTH'), (10, 'TRIM')):
        B.add(*curved(P[c == k], N[c == k], 3), MAT[mat], B.number('body'), True)
    inside.front(B, None)
    inside.engine(B)
    inside.boot(B)
    cab.prints(B, 'smart', inside.picture, {'smart': (120, 36), 'BRABUS': (180, 28), 'B': (60, 60), 'HAYABUSA': (120, 29)})
    marks = [('steering_axis', inside.HUB, inside.AXIS), ('eye', inside.EYE), ('dials', inside.FACE[1], inside.FACE[0][2])]
    for s, n in ((-1, 'l'), (1, 'r')):
        marks += [('low_' + n, (s * 0.405, 0.762, -1.120)), ('high_' + n, (s * 0.495, 0.835, -1.050))]
    marks += [('exhaust_%d' % (i + 1), (x, 0.252, 1.245)) for i, x in enumerate((-0.425, 0.425))]
    marks += [('hinge_hood', (0, 0.930, -0.960), (1, 0, 0)), ('hinge_trunk', (0, 1.455, 1.045), (1, 0, 0)), ('hinge_door_l', (-0.665, 0.60, -0.545), (0, 1, 0)), ('hinge_door_r', (0.665, 0.60, -0.545), (0, 1, 0)),
              ('hinge_hood_2', (0, 0.660, 0.748), (1, 0, 0)), ('hinge_trunk_2', (0, 0.680, 1.165), (1, 0, 0))]
    if rays:
        e46.finish(B, CENTRES, OUT, marks, {B.number(k): c for k, c in inside.PIVOTS.items()}, (-0.72, 0.72, -1.2, 1.2),
                   (('hood', (-0.62, 0.36, -1.22), (0.62, 0.95, -0.94), 0.45), ('hood_2', (-0.52, 0.22, 0.70), (0.52, 0.655, 1.12), 0.6), ('trunk', (-0.62, 0.64, 0.69), (0.62, 1.50, 1.20), 0.30)), rays)
    return B, parts, rays


if __name__ == '__main__':
    main()
