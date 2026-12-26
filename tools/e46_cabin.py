"""Cabin, engine bay and boot of the BMW M3 (E46), made from measures: metres, x to the right, y up, z backwards."""
import numpy as np

import build_car as bc

EYE = np.array([-0.35, 1.10, 0.20])


def sheet(grid, toward):
    """Surface through a grid of points (rows x columns); its front looks to the point `toward`."""
    g = np.asarray(grid, float)
    a, b, c, d = g[:-1, :-1], g[1:, :-1], g[1:, 1:], g[:-1, 1:]
    t = np.concatenate([np.stack([a, b, c], 2).reshape(-1, 3, 3), np.stack([a, c, d], 2).reshape(-1, 3, 3)])
    t = t[np.linalg.norm(np.cross(t[:, 1] - t[:, 0], t[:, 2] - t[:, 0]), axis=1) > 1e-9]
    f = np.cross(t[:, 1] - t[:, 0], t[:, 2] - t[:, 0])
    return t[:, ::-1] if (f * (np.asarray(toward) - t.mean(1))).sum() < 0 else t


def spline(points, n):
    """n points on a smooth line through the given ones (centripetal Catmull-Rom)."""
    p = np.asarray(points, float)
    p = np.concatenate([[2 * p[0] - p[1]], p, [2 * p[-1] - p[-2]]])
    out = []
    k = len(p) - 3
    for i in range(k):
        a, b, c, d = p[i:i + 4]
        ts = np.linspace(0, 1, n // k + 1, endpoint=i == k - 1)
        for t in ts:
            out.append(0.5 * (2 * b + (c - a) * t + (2 * a - 5 * b + 4 * c - d) * t * t + (3 * b - a - 3 * c + d) * t ** 3))
    return np.array(out)


def tube(line, radius, sides=12):
    """Round pipe along a line."""
    p = np.asarray(line, float)
    r = np.broadcast_to(np.asarray(radius, float), (len(p),))
    way = np.gradient(p, axis=0)
    way /= np.linalg.norm(way, axis=1, keepdims=True)
    u = np.cross(way[0], [0.3, 0.9, 0.31])
    rings = []
    for q, w, k in zip(p, way, r):
        u = u - w * (u @ w)
        u /= np.linalg.norm(u)
        v = np.cross(w, u)
        a = np.linspace(0, 2 * np.pi, sides, endpoint=False)
        rings.append(q + k * (np.cos(a)[:, None] * u + np.sin(a)[:, None] * v))
    return bc.extrude(rings)


def frame(at, right, up):
    """Matrix whose rows are right, up and towards the viewer, and the place: local -> car."""
    r = np.array(right, float) / np.linalg.norm(right)
    u = np.array(up, float) - r * (np.array(up, float) @ r)
    u /= np.linalg.norm(u)
    return np.stack([r, u, np.cross(r, u)]), np.array(at, float)


def put(t, f):
    return t @ f[0] + f[1]


def quad(f, w, h, lift=0.0):
    """Rectangle in the plane of a frame, with its picture upright."""
    x, y = w / 2, h / 2
    p = np.array([(-x, y, lift), (-x, -y, lift), (x, -y, lift), (x, y, lift)]) @ f[0] + f[1]
    uv = np.array([(0, 0), (0, 1), (1, 1), (1, 0)], float)
    return np.array([[p[0], p[1], p[2]], [p[0], p[2], p[3]]]), np.array([[uv[0], uv[1], uv[2]], [uv[0], uv[2], uv[3]]])


def vent(B, box, f, w, h, slats=5, part='body'):
    b = 0.008
    for lo, hi in (((-w / 2 - b, h / 2, -0.012), (w / 2 + b, h / 2 + b, 0.006)), ((-w / 2 - b, -h / 2 - b, -0.012), (w / 2 + b, -h / 2, 0.006)), ((-w / 2 - b, -h / 2, -0.012), (-w / 2, h / 2, 0.006)), ((w / 2, -h / 2, -0.012), (w / 2 + b, h / 2, 0.006))):
        B.make(put(box(lo, hi, 0.0025), f), 'TRIM', part)
    B.make(put(box((-w / 2, -h / 2, -0.040), (w / 2, h / 2, -0.034)), f), 'PLASTIC', part)
    for i in range(slats):
        y = -h / 2 + h * (i + 0.5) / slats
        t = box((-w / 2, -0.0011, -0.013), (w / 2, 0.0011, 0.004), 0.0008)
        c, s = np.cos(0.32), np.sin(0.32)
        t = t @ np.array([[1, 0, 0], [0, c, s], [0, -s, c]]) + [0, y, -0.004]
        B.make(put(t, f), 'TRIM', part)
    for x in (-w / 4, 0, w / 4):
        B.make(put(box((x - 0.0012, -h / 2, -0.028), (x + 0.0012, h / 2, -0.016)), f), 'TRIM', part)
    B.make(put(box((-0.010, -0.0045, 0.002), (0.010, 0.0045, 0.010), 0.002), f), 'GLOSS', part)


def knob(B, turned, f, r, depth, mat='TRIM', part='body'):
    B.make(put(turned([(r * 0.02, 0), (r * 1.08, 0), (r * 1.05, depth * 0.35), (r, depth * 0.85), (r * 0.90, depth), (r * 0.02, depth)], 28), f), mat, part)
    B.make(put(np.asarray(box_((-0.0010, r * 0.35, depth), (0.0010, r * 0.85, depth + 0.0006))), f), 'CHROME', part)


box_ = None


def cabin(B, box, turned):
    global box_
    box_ = box
    dash(B, box)
    cluster(B, box)
    stack(B, box, turned)
    console(B, box, turned)
    column(B, box, turned)
    floor(B, box)
    for s in (-1, 1):
        door(B, box, turned, s)
        rear_side(B, box, s)
    overhead(B, box, turned)


# ---------------------------------------------------------------- dashboard
def dash(B, box):
    def profile(x):
        a = abs(x)
        crown = 0.012 * (1 - (a / 0.71) ** 2)
        back = 0.030 * (a / 0.71) ** 2  # the ends run towards the doors
        z = lambda v: v + back
        y = lambda v: v + crown
        mid = np.exp(-(x / 0.16) ** 4) * 0.028  # the middle leans to the back
        dip = 0.078 * np.exp(-((x + 0.35) / 0.185) ** 8)  # room for the instruments
        return spline([(z(-0.905), y(0.895)), (z(-0.80), y(0.908)), (z(-0.66), y(0.918)), (z(-0.55) + mid, y(0.920 - dip)), (z(-0.495) + mid, y(0.910 - dip)), (z(-0.470) + mid, y(0.885 - dip * 0.75)), (z(-0.462) + mid, y(0.845 - dip * 0.35)), (z(-0.458) + mid, y(0.800)),
                       (z(-0.462) + mid, y(0.750)), (z(-0.485) + mid, y(0.700)), (z(-0.540), y(0.665)), (z(-0.640), y(0.650)), (z(-0.780), y(0.640))], 60)

    xs = np.r_[np.linspace(-0.715, 0.715, 49)]
    grid = np.array([[(x, q[1], q[0]) for q in profile(x)] for x in xs])
    B.make(sheet(grid, (0, 1.2, 0.8)), 'TRIM', angle=50)
    # trim strip across the dashboard, soft edges
    for x0, x1 in ((-0.700, -0.560), (0.150, 0.700)):
        rows = []
        for x in np.linspace(x0, x1, 24):
            p = profile(x)
            k = [np.interp(v, p[::-1, 1], p[::-1, 0]) for v in (0.838, 0.833, 0.808, 0.803)]
            rows.append([(x, 0.838, k[0] - 0.001), (x, 0.834, k[1] + 0.0035), (x, 0.807, k[2] + 0.0035), (x, 0.803, k[3] - 0.001)])
        B.make(sheet(rows, (0, 0.85, 0.8)), 'ALU', angle=20)
    # glove box: a raised lid with a gap around it, its handle, the lamp switch on the left
    rows = []
    for x in np.linspace(0.175, 0.665, 24):
        p = profile(x)
        rows.append([(x, v, np.interp(v, p[::-1, 1], p[::-1, 0]) + d) for v, d in zip(np.linspace(0.785, 0.690, 9), [-0.002] + [0.0045] * 7 + [-0.002])])
    B.make(sheet(rows, (0.4, 0.8, 0.8)), 'TRIM', angle=25)
    B.make(box((0.385, 0.768, -0.452), (0.455, 0.782, -0.438), 0.004), 'GLOSS')
    f = frame((-0.630, 0.752, -0.437), (1, 0, 0.05), (0, 1, 0.12))
    B.make(put(box((-0.040, -0.028, -0.010), (0.040, 0.028, 0.002), 0.004), f), 'GLOSS')
    # vents at the ends
    vent(B, box, frame((-0.634, 0.868, -0.431), (1, 0, 0.10), (0, 1, 0.20)), 0.105, 0.048)
    vent(B, box, frame((0.634, 0.868, -0.431), (1, 0, -0.10), (0, 1, 0.20)), 0.105, 0.048)
    # outlets for the windscreen
    for x in (-0.36, 0.36):
        B.make(box((x - 0.22, 0.912, -0.845), (x + 0.22, 0.9185, -0.825), 0.002), 'PLASTIC')
    f = frame((0.52, 0.8565, -0.4495), (1, 0, -0.04), (0, 1, 0.1))
    B.make(put(box((-0.052, -0.006, -0.004), (0.052, 0.006, 0.0006), 0.001), f), 'TRIM')


def cluster(B, box):
    """Hood over the instruments; the picture on the glass is drawn by the game."""
    c = np.array([-0.350, 0.908])
    n = 41
    a = np.linspace(-0.06, 1.06, n) * np.pi

    def arch(w, h, k=0.42):
        return np.stack([-w * np.sign(np.cos(a)) * np.abs(np.cos(a)) ** k, h * np.sign(np.sin(a)) * np.abs(np.sin(a)) ** 0.62], 1)

    rows = []
    for z, w, h, y in ((-0.70, 0.165, 0.020, 0.0), (-0.63, 0.182, 0.060, 0.0), (-0.56, 0.190, 0.082, 0.0), (-0.49, 0.192, 0.088, 0.0), (-0.452, 0.191, 0.086, 0.0), (-0.446, 0.187, 0.082, 0.0), (-0.448, 0.181, 0.076, 0.0), (-0.47, 0.178, 0.074, 0.0), (-0.54, 0.174, 0.070, 0.0)):
        rows.append([(c[0] + p[0], c[1] + y + p[1], z + 0.10 * max(p[1], 0) * (1 if z > -0.5 else 0)) for p in arch(w, h)])
    B.make(sheet(rows[:6], (-0.35, 1.6, -0.5)), 'TRIM', angle=60)
    B.make(sheet(rows[5:], (-0.35, 0.90, -0.40)), 'PLASTIC', angle=60)
    f = frame((-0.350, 0.911, -0.536), (1, 0, 0), (0, 1, -0.30))
    t, uv = quad(f, 0.336, 0.1407)
    B.make(t, 'SCREEN_DIAL', uv=uv)
    B.make(put(box((-0.182, -0.085, -0.014), (0.182, 0.085, -0.002)), f), 'PLASTIC')
    B.make(put(box((-0.180, -0.082, -0.002), (0.180, -0.0705, 0.018), 0.004), f), 'TRIM')


def stack(B, box, turned):
    lean = np.array([0, 1.0, -0.26])
    f = frame((0, 0.752, -0.412), (1, 0, 0.05), lean)
    B.make(put(box((-0.128, -0.155, -0.080), (0.128, 0.150, 0.000), 0.010), f), 'TRIM')
    vent(B, box, (f[0], f[1] + np.array([-0.060, 0.112, 0.004]) @ f[0]), 0.098, 0.050)
    vent(B, box, (f[0], f[1] + np.array([0.060, 0.112, 0.004]) @ f[0]), 0.098, 0.050)
    # radio: screen and keys
    B.make(put(box((-0.112, -0.012, 0.000), (0.112, 0.072, 0.003), 0.0015), f), 'GLOSS')
    t, uv = quad((f[0], f[1] + np.array([0, 0.038, 0.0036]) @ f[0]), 0.150, 0.0546)
    B.make(t, 'SCREEN_MID', uv=uv)
    for i in range(6):
        B.make(put(box((-0.074 + i * 0.0252, -0.0085, 0.002), (-0.0525 + i * 0.0252, 0.0035, 0.0062), 0.0015), f), 'TRIM')
    for s in (-1, 1):
        for k in range(3):
            B.make(put(box((s * 0.094 - 0.013, 0.004 + k * 0.022, 0.002), (s * 0.094 + 0.013, 0.021 + k * 0.022, 0.0062), 0.0015), f), 'TRIM')
    # climate: two wheels, small screen, keys
    B.make(put(box((-0.112, -0.074, 0.000), (0.112, -0.020, 0.0025), 0.001), f), 'GLOSS')
    for s in (-1, 1):
        knob(B, turned, (f[0], f[1] + np.array([s * 0.088, -0.047, 0.002]) @ f[0]), 0.0185, 0.013)
    for i in range(7):
        for k in range(2):
            B.make(put(box((-0.0600 + i * 0.0175, -0.070 + k * 0.024, 0.002), (-0.0450 + i * 0.0175, -0.054 + k * 0.024, 0.0050), 0.0012), f), 'TRIM')
    # switches and ash tray
    for i in range(5):
        B.make(put(box((-0.090 + i * 0.037, -0.099, 0.000), (-0.058 + i * 0.037, -0.082, 0.0048), 0.002), f), 'TRIM')
    B.make(put(box((-0.108, -0.150, 0.000), (0.108, -0.106, 0.006), 0.003), f), 'ALU')


def console(B, box, turned):
    # tunnel cover from the dashboard to between the seats
    rows = []
    for z, w, y in ((-0.40, 0.125, 0.600), (-0.33, 0.118, 0.575), (-0.25, 0.108, 0.548), (-0.12, 0.100, 0.530), (0.05, 0.096, 0.520), (0.22, 0.092, 0.518), (0.34, 0.090, 0.520), (0.50, 0.088, 0.500), (0.62, 0.080, 0.40)):
        rows.append([(-w - 0.012, 0.29, z), (-w - 0.008, y - 0.06, z), (-w, y - 0.016, z), (-w + 0.010, y - 0.004, z), (-w + 0.022, y, z), (0, y + 0.002, z), (w - 0.022, y, z), (w - 0.010, y - 0.004, z), (w, y - 0.016, z), (w + 0.008, y - 0.06, z), (w + 0.012, 0.29, z)])
    fine = []
    r = np.array(rows)
    for i in range(len(r) - 1):
        for t in np.linspace(0, 1, 4, endpoint=False):
            fine.append(r[i] * (1 - t) + r[i + 1] * t)
    fine.append(r[-1])
    B.make(sheet(fine, (0, 2.5, 0.1)), 'TRIM', angle=40)
    # gear lever: plate, boot, lever, knob with the picture of the gears
    B.make(box((-0.066, 0.528, -0.275), (0.066, 0.543, -0.115), 0.006), 'ALU')
    rings = []
    for k, (h, w) in enumerate(((0.540, 0.050), (0.552, 0.049), (0.566, 0.036), (0.580, 0.031), (0.592, 0.021), (0.606, 0.017), (0.618, 0.011))):
        a = np.linspace(0, 2 * np.pi, 24, endpoint=False)
        wave = 1 + 0.06 * np.cos(a * 6 + k)
        rings.append(np.stack([w * wave * np.cos(a), np.full(24, h), -0.195 + w * 1.15 * wave * np.sin(a) + (h - 0.54) * 0.10], 1))
    t = bc.extrude(rings)
    B.make(out(t), 'LEATHER', angle=50)
    B.make(out(tube([(0, 0.60, -0.189), (0, 0.66, -0.183)], 0.0065)), 'CHROME')
    a = [(0.004, 0), (0.0125, 0.001), (0.0150, 0.010), (0.0165, 0.024), (0.0215, 0.040), (0.0245, 0.054), (0.0225, 0.066), (0.0150, 0.0735), (0.001, 0.0752)]
    f = frame((0, 0.645, -0.185), (1, 0, 0), (0, 0.10, -1))
    B.make(put(turned(a, 32), f), 'LEATHER')
    B.make(put(turned([(0.001, 0.0752), (0.0125, 0.0750), (0.0120, 0.0768), (0.001, 0.0774)], 28), f), 'CHROME')
    # hand brake
    lever = spline([(-0.045, 0.532, 0.235), (-0.045, 0.560, 0.180), (-0.045, 0.588, 0.100), (-0.045, 0.600, 0.045)], 16)
    B.make(out(tube(lever, 0.013 + 0.0035 * np.sin(np.linspace(0, 2.6, len(lever))))), 'LEATHER')
    B.make(out(tube([(-0.045, 0.600, 0.047), (-0.045, 0.6025, 0.034)], 0.0075)), 'CHROME')
    # window and mirror switches, coin tray, arm rest
    for s in (-1, 1):
        for k in range(2):
            B.make(box((s * 0.050 - 0.014, 0.529, -0.090 + k * 0.040), (s * 0.050 + 0.014, 0.541, -0.060 + k * 0.040), 0.003), 'GLOSS')
    B.make(box((0.005, 0.515, 0.045), (0.070, 0.531, 0.190), 0.004), 'RUBBER')
    B.make(box((-0.080, 0.520, 0.285), (0.080, 0.585, 0.520), 0.020), 'LEATHER')


def out(t):
    f = np.cross(t[:, 1] - t[:, 0], t[:, 2] - t[:, 0])
    return t[:, ::-1] if (f * (t.mean(1) - t.reshape(-1, 3).mean(0))).sum() < 0 else t


def column(B, box, turned):
    axis = np.array([0, 0.426, 0.905])
    hub = np.array([-0.345, 0.856, -0.253])
    B.make(out(tube([hub - axis * 0.330, hub - axis * 0.18, hub - axis * 0.075, hub - axis * 0.060], [0.050, 0.050, 0.046, 0.040], 24)), 'TRIM')
    for s, y in ((-1, 0.004), (1, 0.004)):  # stalks: indicators left, wipers right
        a = hub - axis * 0.100 + np.array([s * 0.040, y, 0])
        b = a + np.array([s * 0.140, 0.016, 0.016])
        B.make(out(tube([a, a + (b - a) * 0.35, a + (b - a) * 0.7, b], [0.0060, 0.0068, 0.0080, 0.0088], 14)), 'TRIM')
        B.make(out(tube([b, b + (b - a) * 0.03], 0.0092, 14)), 'PLASTIC')
    B.make(out(tube([hub + np.array([0.055, -0.035, -0.130]), hub + np.array([0.075, -0.035, -0.120])], 0.013, 20)), 'CHROME')  # ignition lock
    # BMW sign and buttons on the wheel are part of it
    r, u = np.array([1.0, 0, 0]), np.cross(axis, [1.0, 0, 0])
    f = (np.stack([r, u, axis]), hub + axis * 0.041)
    x0, y0, x1, y1 = [v / 1024 for v in bc.CELLS['roundel']]
    n = 20
    a = np.linspace(0, 2 * np.pi, n + 1)
    t, uv = [], []
    for i in range(n):
        q = [(0, 0, 0.0015), (0.021 * np.cos(a[i]), 0.021 * np.sin(a[i]), 0), (0.021 * np.cos(a[i + 1]), 0.021 * np.sin(a[i + 1]), 0)]
        t.append(q)
        uv.append([((x0 + x1) / 2 + p[0] / 0.0425 * (x1 - x0), (y0 + y1) / 2 - p[1] / 0.0425 * (y1 - y0)) for p in q])
    B.make(put(np.array(t), f), 'BADGE', 'steering', uv=np.array(uv))
    for s in (-1, 1):
        for k in range(3):
            B.make(put(box((s * 0.094 - 0.009, -0.016 + k * 0.0135, -0.026), (s * 0.094 + 0.009, -0.005 + k * 0.0135, -0.012), 0.002), f), 'GLOSS', 'steering')


# ---------------------------------------------------------------- floor and doors
def floor(B, box):
    def height(x, z):
        a = abs(x)
        tunnel = 0.205 * np.exp(-(a / 0.115) ** 4)
        sill = 0.10 * np.clip((a - 0.68) / 0.06, 0, 1) ** 2
        wall = 0.0 if z > -0.60 else (-(z + 0.60)) ** 0.85 * 1.75
        bench = 0.10 * np.clip((z - 0.45) / 0.15, 0, 1)
        return 0.300 + max(tunnel, wall * (0.9 if a < 0.74 else 1)) + sill + bench

    xs = np.linspace(-0.755, 0.755, 61)
    zs = np.r_[np.linspace(-0.88, -0.60, 12), np.linspace(-0.55, 1.20, 30)]
    B.make(sheet([[(x, height(x, z), z) for x in xs] for z in zs], (0, 3, 0.2)), 'CARPET', angle=60)
    for s in (-1, 1):  # mats with an edge
        for z0, z1, x0, x1 in ((-0.56, -0.20, 0.155, 0.60), (0.50, 0.70, 0.17, 0.58)):
            a, b = sorted((s * x0, s * x1))
            y = 0.301 if z0 < 0 else 0.40
            B.make(box((a, y, z0), (b, y + 0.012, z1), 0.005), 'CARPET')
    # pedals and foot rest
    for x, w, h, y, z in ((-0.450, 0.052, 0.058, 0.450, -0.575), (-0.345, 0.062, 0.060, 0.450, -0.580), (-0.250, 0.046, 0.165, 0.400, -0.600)):
        f = frame((x, y, z), (1, 0, 0), (0, 0.80, -0.60))
        B.make(put(box((-w / 2, -h / 2, -0.008), (w / 2, h / 2, 0.004), 0.003), f), 'ALU')
        for k in range(int(h / 0.014)):
            q = -h / 2 + 0.010 + k * 0.014
            B.make(put(box((-w * 0.38, q - 0.0028, 0.003), (w * 0.38, q + 0.0028, 0.0062), 0.0012), f), 'RUBBER')
        B.make(out(tube([np.array([x, y, z]) + [0, 0.02, -0.01], (x, y + 0.13, z - 0.11), (x, y + 0.25, z - 0.13)], 0.0065, 10)), 'PLASTIC')
    f = frame((-0.585, 0.375, -0.585), (1, 0, 0), (0, 0.72, -0.69))
    B.make(put(box((-0.040, -0.105, -0.010), (0.040, 0.105, 0.006), 0.004), f), 'ALU')
    # shelf behind the rear seats, wall to the boot
    B.make(sheet([[(x, 0.945 + 0.055 * (z - 1.20) / 0.6, z) for x in np.linspace(-0.62, 0.62, 21)] for z in np.linspace(1.18, 1.80, 10)], (0, 2, 1.4)), 'CLOTH')
    for x in (-0.36, 0.36):
        B.make(box((x - 0.075, 0.965, 1.42), (x + 0.075, 0.985, 1.60), 0.008), 'PLASTIC')
    B.make(sheet([[(x, y, z) for x in (-0.70, 0, 0.70)] for y, z in ((0.40, 1.16), (0.70, 1.22), (0.96, 1.26))], (0, 0.8, 0)), 'CARPET')
    B.make(box((-0.16, 0.962, 1.765), (0.16, 0.985, 1.80), 0.006), 'LAMP_THIRD')


def door(B, box, turned, s):
    part = 'door_l' if s < 0 else 'door_r'
    # section from the window down: how far the panel stands from the middle of the car
    def section(z):
        k = np.clip((z + 0.60) / 1.15, 0, 1)
        bow = 0.018 * np.sin(k * np.pi)
        arm = np.clip((z + 0.42) / 0.12, 0, 1) * np.clip((0.50 - z) / 0.08, 0, 1)
        o = 0.742 + bow
        return spline([(o - 0.012, 0.915), (o - 0.030, 0.905), (o - 0.034, 0.880), (o - 0.020, 0.830), (o - 0.016, 0.760), (o - 0.020 - 0.004 * arm, 0.700), (o - 0.022 - 0.062 * arm, 0.668), (o - 0.024 - 0.070 * arm, 0.640), (o - 0.020 - 0.040 * arm, 0.606), (o - 0.014, 0.560),
                       (o - 0.012, 0.500), (o - 0.030, 0.440), (o - 0.040, 0.380), (o - 0.030, 0.330), (o + 0.010, 0.300)], 56)

    zs = np.linspace(-0.610, 0.560, 40)
    grid = np.array([[(s * p[0], p[1], z) for p in section(z)] for z in zs])
    t = sheet(grid, (0, 0.7, 0))
    y = t.mean(1)[:, 1]
    c = t.mean(1)
    cloth = (y < 0.825) & (y > 0.705) & (c[:, 2] > -0.50) & (c[:, 2] < 0.50)
    n = bc.smooth_normals(t, 50)
    m = np.where(cloth, bc.MAT['SEAT'], np.where(y > 0.60, bc.MAT['LEATHER'], bc.MAT['TRIM']))
    B.add(t, n, m, B.number(part), True)
    B.make(sheet([[(s * p[0], p[1], zs[-1]) for p in section(zs[-1])], [(s * 0.80, p[1], zs[-1] + 0.01) for p in section(zs[-1])]], (0, 0.7, 2)), 'PLASTIC', part)
    # strip, handle, speaker, pocket edge
    rows = []
    for z in np.linspace(-0.52, 0.48, 30):
        q = section(z)
        at = lambda v: np.interp(v, q[::-1, 1], q[::-1, 0])
        rows.append([(s * (at(0.846) + 0.001), 0.846, z), (s * (at(0.843) - 0.0035), 0.843, z), (s * (at(0.830) - 0.0035), 0.830, z), (s * (at(0.827) + 0.001), 0.827, z)])
    B.make(sheet(rows, (0, 0.85, 0)), 'ALU', part, angle=20)
    x = s * (section(-0.30)[0, 0] - 0.030)
    B.make(box((min(x, x - s * 0.012), 0.765, -0.345), (max(x, x - s * 0.012), 0.795, -0.235), 0.004), 'CHROME', part)
    B.make(out(tube(spline([(s * 0.722, 0.690, -0.30), (s * 0.680, 0.700, -0.27), (s * 0.672, 0.702, -0.17), (s * 0.680, 0.700, -0.07), (s * 0.722, 0.690, -0.04)], 24), 0.0115, 12)), 'LEATHER', part)
    f = (np.stack([[0, 0, s * 1.0], [0, 1.0, 0], [-s * 1.0, 0, 0]]), np.array([s * (section(-0.40)[28, 0] - 0.010), 0.455, -0.40]))
    B.make(put(turned([(0.004, -0.004), (0.082, -0.006), (0.080, 0.004), (0.072, 0.008), (0.002, 0.010)], 36), f), 'PLASTIC', part)
    for r in (0.022, 0.040, 0.058, 0.072):
        B.make(put(turned([(r - 0.0016, 0.0075), (r + 0.0016, 0.0070), (r + 0.0012, 0.0112), (r - 0.0012, 0.0115)], 36), f), 'TRIM', part)
    B.make(put(turned([(0.004, -0.004), (0.026, -0.004), (0.024, 0.005), (0.002, 0.007)], 24), (f[0], np.array([s * (section(-0.55)[4, 0] + 0.002), 0.895, -0.545]))), 'PLASTIC', part)
    if s < 0:
        for k in range(4):
            B.make(box((-0.712 + (k % 2) * 0.026, 0.672, -0.245 + (k // 2) * 0.036), (-0.690 + (k % 2) * 0.026, 0.684, -0.217 + (k // 2) * 0.036), 0.003), 'GLOSS', part)
    # the metal frame of the door that is seen when it stands open, seal around it
    for z0, z1 in ((-0.66, -0.612), (0.560, 0.590)):
        a, b = sorted((s * 0.745, s * 0.835))
        B.make(box((a, 0.32, z0), (b, 0.90, z1), 0.008), 'PAINT', part, cabin=False)


def rear_side(B, box, s):
    rows = []
    for z in np.linspace(0.590, 1.20, 20):
        k = (z - 0.59) / 0.61
        o = 0.742 - 0.05 * k
        rows.append([(s * p[0], p[1], z) for p in spline([(o, 0.925), (o - 0.026, 0.905), (o - 0.030, 0.860), (o - 0.026, 0.720), (o - 0.070, 0.660), (o - 0.075, 0.620), (o - 0.030, 0.570), (o - 0.026, 0.380)], 28)])
    B.make(sheet(rows, (0, 0.8, 0.9)), 'LEATHER', angle=50)
    a, b = sorted((s * 0.740, s * 0.810))
    B.make(box((a, 0.30, 0.592), (b, 0.92, 0.625), 0.008), 'PAINT', cabin=False)  # the pillar the door closes against
    a, b = sorted((s * 0.690, s * 0.800))
    B.make(box((a, 0.285, -0.66), (b, 0.325, 0.60), 0.010), 'PLASTIC')  # door sill
    B.make(box((min(s * 0.700, s * 0.785), 0.324, -0.30), (max(s * 0.700, s * 0.785), 0.328, 0.30), 0.001), 'ALU')


def overhead(B, box, turned):
    f = frame((0.0, 1.205, -0.290), (1, 0, 0.10), (0, 1, 0.12))
    B.make(put(box((-0.128, -0.032, -0.030), (0.128, 0.032, 0.000), 0.012), f), 'TRIM')
    t, uv = quad(f, 0.236, 0.050, 0.0012)
    B.make(t, 'MIRROR')
    B.make(out(tube([(0, 1.215, -0.315), (0, 1.262, -0.335), (0, 1.290, -0.300)], [0.010, 0.009, 0.014], 12)), 'TRIM')
    for s in (-1, 1):  # glass of the outside mirrors
        a = np.linspace(0, 2 * np.pi, 41)
        f = frame((s * 0.853, 0.961, -0.345), (1, 0, s * 0.16), (0, 1, -0.05))
        t = np.array([[(0, 0, 0), (0.080 * np.cos(a[i]) , 0.047 * np.sin(a[i]), 0), (0.080 * np.cos(a[i + 1]), 0.047 * np.sin(a[i + 1]), 0)] for i in range(40)])
        B.make(put(t, f), 'MIRROR', 'mirror_l' if s < 0 else 'mirror_r', cabin=False)
    for s in (-1, 1):  # sun visors, handles
        f = frame((s * 0.300, 1.262, -0.150), (1, 0, -s * 0.10), (0, 0.42, -0.90))
        B.make(put(box((-0.165, -0.070, -0.006), (0.165, 0.070, 0.008), 0.006), f), 'CLOTH')
    B.make(box((-0.075, 1.292, -0.105), (0.075, 1.312, 0.020), 0.008), 'TRIM')
    B.make(box((-0.045, 1.2890, -0.080), (0.045, 1.2935, -0.020), 0.002), 'AMBIENT')


# ---------------------------------------------------------------- engine bay
def engine(B, box, turned):
    """S54: straight six, leaned to the right; intake with six throttles on the left, exhaust on the right."""
    make = lambda t, m: B.make(t, m, cabin=False)
    lean = 0.16
    r = np.array([[np.cos(lean), np.sin(lean), 0], [-np.sin(lean), np.cos(lean), 0], [0, 0, 1]])
    tilt = lambda t: np.asarray(t) @ r + [0.02, 0, 0]
    make(tilt(box((-0.15, 0.30, -1.58), (0.15, 0.60, -0.86), 0.02)), 'ALU')              # block
    make(tilt(box((-0.115, 0.60, -1.60), (0.115, 0.700, -0.85), 0.022)), 'PLASTIC')       # valve cover, crackle black
    for k in range(6):  # coil covers and ribs
        z = -1.535 + k * 0.121
        make(tilt(box((-0.030, 0.698, z - 0.038), (0.030, 0.712, z + 0.038), 0.006)), 'PLASTIC')
        make(tilt(turned([(0.004, 0), (0.017, 0), (0.017, 0.010), (0.013, 0.013), (0.002, 0.013)], 20)[:, :, [0, 2, 1]][:, ::-1] + [0.0, 0.711, z]), 'ALU')
        for s in (-1, 1):
            make(tilt(box((s * 0.080 - 0.004, 0.697, z - 0.050), (s * 0.080 + 0.004, 0.706, z + 0.050), 0.002)), 'ALU')
        # throttle bodies with trumpets
        a = np.array([-0.125, 0.585, z])
        make(out(tube([a, a + [-0.075, 0.035, 0], a + [-0.115, 0.050, 0]], [0.026, 0.026, 0.029], 18)), 'ALU')
        make(out(tube([a + [-0.055, 0.026, 0], a + [-0.070, 0.033, 0]], 0.032, 18)), 'CHROME')
        p = np.array([0.150, 0.545, z])  # manifold: six pipes into two
        q = np.array([0.245, 0.30, -1.26 if k < 3 else -0.98])
        make(out(tube(spline([p, p + [0.060, 0.005, 0], p + [0.095, -0.080, (q[2] - z) * 0.3], q], 18), 0.0195, 14)), 'EXHAUST')
        make(box((0.135, 0.520, z - 0.034), (0.150, 0.572, z + 0.034), 0.004), 'ALU')
    make(tilt(box((-0.045, 0.700, -1.30), (-0.018, 0.7045, -1.12), 0.001)), 'ALU')
    make(out(tube([(-0.300, 0.655, -1.62), (-0.300, 0.655, -0.88)], 0.068, 28)), 'PLASTIC')  # plenum
    for z in (-1.62, -0.88):
        make(turned([(0.002, 0), (0.066, 0), (0.060, 0.012), (0.002, 0.018)], 28) * [1, 1, -1 if z < -1.2 else 1] + [-0.300, 0.655, z], 'PLASTIC') if z > -1.2 else None
    make(out(tube(spline([(-0.300, 0.655, -1.60), (-0.315, 0.660, -1.70), (-0.42, 0.640, -1.72)], 14), 0.044, 18)), 'RUBBER')
    make(box((-0.62, 0.42, -1.86), (-0.38, 0.70, -1.58), 0.025), 'PLASTIC')                 # air filter
    make(out(tube([(0.06, 0.745, -1.645), (0.06, 0.745, -1.630)], 0.034, 24)), 'CHROME')     # oil cap
    for x, y, rad, z in ((0.03, 0.40, 0.075, -1.64), (-0.12, 0.53, 0.042, -1.64), (0.15, 0.50, 0.050, -1.64), (0.02, 0.58, 0.040, -1.64)):  # pulleys
        make(turned([(0.004, 0), (rad, 0), (rad * 0.94, -0.006), (rad, -0.012), (rad * 0.94, -0.018), (rad, -0.024), (0.004, -0.024)], 32) + [x, y, z], 'ALU')
    belt = np.array([(0.10, 0.36), (0.20, 0.49), (0.17, 0.55), (0.03, 0.625), (-0.12, 0.575), (-0.165, 0.53), (-0.05, 0.38), (0.03, 0.322)])
    n = len(belt)
    for i in range(n):
        a, b = belt[i], belt[(i + 1) % n]
        w = np.array([b[1] - a[1], a[0] - b[0]]) / np.linalg.norm(b - a) * 0.003
        make(out(bc.extrude([[(a[0] - w[0], a[1] - w[1], z), (a[0] + w[0], a[1] + w[1], z), (b[0] + w[0], b[1] + w[1], z), (b[0] - w[0], b[1] - w[1], z)] for z in (-1.664, -1.642)])), 'RUBBER')
    # fan shroud, hoses, tanks, brace, brake booster, fuse box
    make(box((-0.30, 0.26, -1.862), (0.30, 0.69, -1.835), 0.010), 'PLASTIC')
    make(turned([(0.02, 0), (0.195, 0), (0.200, 0.010), (0.195, 0.022), (0.02, 0.022)], 40) + [0.02, 0.47, -1.835], 'PLASTIC')
    make(out(tube(spline([(0.24, 0.66, -1.85), (0.22, 0.70, -1.77), (0.12, 0.66, -1.68), (0.08, 0.60, -1.62)], 20), 0.021, 14)), 'RUBBER')
    make(out(tube(spline([(-0.24, 0.32, -1.85), (-0.20, 0.36, -1.75), (-0.10, 0.40, -1.62)], 14), 0.021, 14)), 'RUBBER')
    make(box((0.36, 0.52, -1.86), (0.52, 0.70, -1.70), 0.020), 'LAMP_REVERSE')              # washer and cooling water: milky plastic
    make(out(tube([(0.44, 0.69, -1.78), (0.44, 0.722, -1.78)], 0.024, 20)), 'PIPING')
    for s in (-1, 1):  # strut towers with three nuts, inner wings
        c = np.array([s * 0.555, 0.735, -1.365])
        make(out(turned([(0.012, 0), (0.105, 0), (0.090, 0.030), (0.040, 0.042), (0.004, 0.042)], 36)[:, :, [0, 2, 1]] + c - [0, 0.02, 0]), 'PAINT')
        for k in range(3):
            a = k * 2.094 + 0.5
            make(out(tube([c + [0.062 * np.cos(a), 0.010, 0.062 * np.sin(a)], c + [0.062 * np.cos(a), 0.034, 0.062 * np.sin(a)]], 0.0085, 6)), 'CHROME')
        rows = []
        for z in np.linspace(-1.70, -0.80, 32):  # further ahead are the headlamps
            bump = 0.14 * np.exp(-((z + 1.3655) / 0.24) ** 4)
            rows.append([(s * (0.70 - 0.0), 0.72, z), (s * (0.665 - bump * 0.4), 0.70, z), (s * (0.600 - bump), 0.60, z), (s * (0.560 - bump), 0.36, z), (s * 0.44, 0.20, z)])
        make(sheet(rows, (0, 0.9, -1.4)), 'PAINT')
    make(out(tube(spline([(-0.52, 0.775, -1.365), (-0.30, 0.800, -1.350), (0.30, 0.800, -1.350), (0.52, 0.775, -1.365)], 30), 0.0135, 16)), 'ALU')
    make(sheet([[(x, y, z) for x in np.linspace(-0.68, 0.68, 12)] for y, z in ((0.25, -0.74), (0.60, -0.80), (0.86, -0.83), (0.885, -0.90))], (0, 0.7, -2)), 'PLASTIC')  # fire wall
    make(out(turned([(0.01, 0), (0.115, 0), (0.120, 0.035), (0.100, 0.060), (0.03, 0.070), (0.004, 0.070)], 36) * [1, 1, -1] + [-0.42, 0.64, -0.82]), 'PLASTIC')
    make(box((-0.455, 0.655, -0.985), (-0.385, 0.735, -0.895), 0.010), 'LAMP_REVERSE')
    make(out(tube([(-0.42, 0.734, -0.94), (-0.42, 0.752, -0.94)], 0.022, 20)), 'PLASTIC')
    make(box((0.34, 0.60, -1.02), (0.62, 0.74, -0.86), 0.014), 'PLASTIC')
    make(sheet([[(x, 0.20, z) for x in np.linspace(-0.5, 0.5, 8)] for z in np.linspace(-1.95, -0.78, 10)], (0, 1, -1.4)), 'PLASTIC')


def boot(B, box):
    """Floor, sides and wheel well of the boot."""
    rows = []
    for z in np.linspace(1.27, 2.24, 24):
        k = np.clip((z - 1.27) / 0.97, 0, 1)
        arch = 0.17 * np.exp(-((z - 1.3655) / 0.36) ** 4)
        w = 0.66 - 0.10 * k ** 3
        rows.append([(-w, 0.88, z), (-w + 0.01, 0.70, z), (-w + 0.03 + arch, 0.58, z), (-w + 0.05 + arch, 0.44, z), (-0.3, 0.425, z), (0, 0.425, z), (0.3, 0.425, z), (w - 0.05 - arch, 0.44, z), (w - 0.03 - arch, 0.58, z), (w - 0.01, 0.70, z), (w, 0.88, z)])
    B.make(sheet(rows, (0, 1.6, 1.8)), 'CARPET', cabin=False, angle=50)
    B.make(sheet([[(x, y, z) for x in np.linspace(-0.60, 0.60, 9)] for y, z in ((0.42, 1.27), (0.70, 1.28), (0.95, 1.30))], (0, 0.8, 3)), 'CARPET', cabin=False)
    B.make(sheet([[(x, y, z) for x in np.linspace(-0.58, 0.58, 9)] for y, z in ((0.42, 2.22), (0.60, 2.235), (0.655, 2.25))], (0, 0.8, 1)), 'PLASTIC', cabin=False)
    B.make(box((-0.45, 0.426, 1.45), (0.45, 0.434, 2.10), 0.003), 'CARPET', cabin=False)
