"""Cabin, engine bay and boot of the BMW M3 (E46), made from measures: metres, x to the right, y up, z backwards."""
import numpy as np

import build_car as bc
import symbols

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


STACK = frame((0, 0.752, -0.412), (1, 0, 0.05), (0, 1.0, -0.26))  # middle of the dashboard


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
    """Turning knob with a ribbed side and a white pointer."""
    a = np.linspace(0, 2 * np.pi, 96, endpoint=False)
    rib = 1 - 0.035 * (np.sin(a * 24) > 0)
    rings = [np.stack([q * w * np.cos(a), q * w * np.sin(a), np.full(96, z)], 1) for q, z, w in ((r * 1.10, 0, 1), (r * 1.08, depth * 0.22, 1), (r, depth * 0.26, rib), (r * 0.97, depth * 0.86, rib), (r * 0.90, depth, 1), (r * 0.80, depth * 1.02, 1))]
    B.make(put(out(bc.extrude(rings)), f), mat, part, angle=30)
    sign(B, f, 0, r * 0.52, r * 0.12, r * 0.55, 'full', part, depth * 1.02 + 0.0003)


def holed(B, t, holes, mat, angle, part='body'):
    """A body with openings for the vents: frames with width and height."""
    n = bc.smooth_normals(t, angle)
    for f, w, h in holes:
        local = (t - f[1]) @ f[0].T
        near = (np.abs(local[..., 2]).min(1) < 0.035) & (local[..., 0].max(1) > -w / 2) & (local[..., 0].min(1) < w / 2) & (local[..., 1].max(1) > -h / 2) & (local[..., 1].min(1) < h / 2)
        a, b, _ = bc.subdivide(t[near], n[near], np.zeros((near.sum(), 1)), 0.0045, 9)
        c = (a.mean(1) - f[1]) @ f[0].T
        keep = ~((np.abs(c[:, 0]) < w / 2 + 0.002) & (np.abs(c[:, 1]) < h / 2 + 0.002) & (np.abs(c[:, 2]) < 0.035))
        t, n = np.concatenate([t[~near], a[keep]]), np.concatenate([n[~near], b[keep]])
    B.add(t, n, bc.MAT[mat], B.number(part), True)


SIGNS = []


def sign(B, f, x, y, w, h, name, part='body', lift=0.0, cabin=True):
    """A print lying on the plane of a frame. The picture is made at the end, when all sizes are known."""
    t, q = quad((f[0], f[1] + np.array([x, y, lift]) @ f[0]), w, h)
    SIGNS.append((name, w * 1000, h * 1000, t, q, part, cabin))


def key(B, f, x, y, w, h, name=None, mat='TRIM', part='body', lift=0.0, up=0.0035, fill=0.66, wide=0.80):
    """One button: dark gap around it, rounded cap, its sign."""
    B.make(put(box_((x - w / 2 - 0.0009, y - h / 2 - 0.0009, lift - 0.003), (x + w / 2 + 0.0009, y + h / 2 + 0.0009, lift + 0.0003)), f), 'RUBBER', part)
    B.make(put(box_((x - w / 2, y - h / 2, lift - 0.003), (x + w / 2, y + h / 2, lift + up), min(0.0016, up * 0.45)), f), mat, part)
    if name:
        sign(B, f, x, y, w * wide, h * fill, name, part, lift + up + 0.0002)


COLOURS = {'red': (198, 26, 38), 'blue': (24, 44, 128), 'light': (62, 150, 214), 'grey': (74, 75, 78), 'black': (13, 13, 14)}
M_THREAD = ('light', 'blue', 'red')


def seam(B, line, up, colours=('black',), part='body', step=0.0056, long_=0.0040, r=0.00050, slant=0.0):
    """A row of real stitches along a line; up: away from the leather."""
    p = np.asarray(line, float)
    up = np.broadcast_to(np.asarray(up, float), p.shape)
    s = np.r_[0, np.cumsum(np.linalg.norm(np.diff(p, axis=0), axis=1))]
    at = np.arange(step, s[-1] - step / 2, step)
    f = lambda q, v: np.stack([np.interp(q, s, v[:, i]) for i in range(3)], 1)
    c, u = f(at, p), f(at, up)
    u /= np.linalg.norm(u, axis=1, keepdims=True)
    way = f(at + 0.001, p) - f(at - 0.001, p)
    way /= np.linalg.norm(way, axis=1, keepdims=True)
    side = np.cross(way, u)
    way = way * np.cos(slant) + side * np.sin(slant)
    side = np.cross(way, u)
    ring = []
    for t, h, w in ((-0.5, -0.9, 0.7), (-0.32, 0.45, 1.0), (0, 0.75, 1.05), (0.32, 0.45, 1.0), (0.5, -0.9, 0.7)):
        for a in np.arange(5) * 2 * np.pi / 5:
            ring.append(c + way * (t * long_) + u * (r * (h + w * np.sin(a))) + side * (r * w * np.cos(a)))
    g = np.stack(ring, 1).reshape(len(c), 5, 5, 3)
    t = []
    for i in range(4):
        for j in range(5):
            a, b, d, e = g[:, i, j], g[:, i, (j + 1) % 5], g[:, i + 1, (j + 1) % 5], g[:, i + 1, j]
            t += [np.stack([a, b, d], 1), np.stack([a, d, e], 1)]
    t = np.stack(t, 1)
    if (np.cross(t[:, 10, 1] - t[:, 10, 0], t[:, 10, 2] - t[:, 10, 0]) * (t[:, 10].mean(1) - g.mean((1, 2)))).sum() < 0:
        t = t[:, :, ::-1]
    for k, name in enumerate(colours):
        q = t[k::len(colours)].reshape(-1, 3, 3)
        if len(q):
            SIGNS.append(('colour ' + name, 3, 3, q, np.full((len(q), 3, 2), 0.5), part, True))


def picture(name, w, h):
    """Signs that only this car has; everything else comes from symbols.py."""
    name = name.strip()
    if name.startswith('colour '):
        p = symbols.Pen(w, h)
        p.box(0, 0, w, h, 0, COLOURS[name.split()[1]])
    elif name == 'gears':  # six speeds
        p = symbols.Pen(w, h)
        x, y, t = (0.20, 0.44, 0.68), (0.30, 0.70), 0.035 * w
        for a in x:
            p.line([(a * w, y[0] * h), (a * w, y[1] * h)], t)
        p.line([(x[0] * w, h / 2), (0.88 * w, h / 2)], t)
        p.line([(0.88 * w, h / 2), (0.88 * w, y[1] * h)], t)
        for a, n in zip(x, ((1, 2), (3, 4), (5, 6))):
            p.text(str(n[0]), a * w, 0.16 * h, 0.2 * w, 0.17 * h)
            p.text(str(n[1]), a * w, 0.85 * h, 0.2 * w, 0.17 * h)
        p.text('R', 0.88 * w, 0.85 * h, 0.2 * w, 0.17 * h)
    elif name == 'mstripes':
        p = symbols.Pen(w, h)
        for k, c in enumerate(('light', 'blue', 'red')):
            a = 0.02 + k * 0.13
            p.area([((a + 0.10) * w, 0.12 * h), ((a + 0.21) * w, 0.12 * h), ((a + 0.11) * w, 0.88 * h), (a * w, 0.88 * h)], COLOURS[c])
        p.text('M', 0.72 * w, 0.5 * h, 0.48 * w, 0.74 * h)
    elif name == 'MPOWER':  # on the engine: stripes and letters
        p = symbols.Pen(w, h)
        for k, c in enumerate(('light', 'blue', 'red')):
            a = 0.02 + k * 0.055
            p.area([((a + 0.045) * w, 0.10 * h), ((a + 0.092) * w, 0.10 * h), ((a + 0.047) * w, 0.90 * h), (a * w, 0.90 * h)], COLOURS[c])
        p.text('M', 0.285 * w, 0.5 * h, 0.17 * w, 0.80 * h)
        p.text('POWER', 0.69 * w, 0.5 * h, 0.58 * w, 0.62 * h)
    elif name == 'TWINPOWER':
        p = symbols.Pen(w, h)
        p.text('BMW M TwinPower Turbo')
    elif name == 'FUSES':
        p = symbols.Pen(w, h)
        p.box(0, 0, w, h, 0.08 * h, (208, 206, 196))
        for k in range(12):
            p.box(w * (0.04 + 0.078 * k), 0.16 * h, w * (0.095 + 0.078 * k), 0.46 * h, 0.4, (40, 40, 44) if k % 3 else (180, 40, 30))
        p.text('FUSES  30  15  10  7.5  5 A', y=0.72 * h, w=0.9 * w, h=0.22 * h, c=(30, 30, 34))
    elif name == 'warning':
        p = symbols.Pen(w, h)
        p.box(0, 0, w, h, 0.10 * h, (232, 178, 20))
        p.line([(0.13 * w, 0.18 * h), (0.05 * w, 0.82 * h), (0.21 * w, 0.82 * h)], 0.6, (20, 20, 20), True)
        p.text('!', 0.13 * w, 0.58 * h, 0.05 * w, 0.34 * h, (20, 20, 20))
        p.text('HIGH VOLTAGE', 0.61 * w, 0.32 * h, 0.66 * w, 0.24 * h, (20, 20, 20))
        p.text('HOT PARTS', 0.61 * w, 0.70 * h, 0.66 * w, 0.24 * h, (20, 20, 20))
    elif name == 'WBSBL9':
        p = symbols.Pen(w, h)
        for k, t in enumerate(('BMW M GmbH', 'E46  S54B32  252 kW', '6 CYL  3246 ccm')):
            p.text(t, y=h * (0.20 + 0.30 * k), w=0.94 * w, h=0.20 * h, c=(24, 24, 26))
    elif name == 'dots':  # the scale around a turning knob
        p = symbols.Pen(w, h)
        for k in range(11):
            a = np.radians(-225 + 27 * k)
            p.disc(w / 2 + 0.44 * w * np.cos(a), h / 2 + 0.44 * h * np.sin(a), 0.018 * w * (1.5 if k in (0, 5, 10) else 1), (70, 130, 220) if k < 4 else (214, 40, 40) if k > 6 else symbols.WHITE)
    elif name == 'grille':  # holes of a loudspeaker
        p = symbols.Pen(w, h)
        p.disc(w / 2, h / 2, 0.497 * w, (26, 26, 28))
        n = 25
        for i in range(-n, n + 1):
            for j in range(-n, n + 1):
                x, y = (i + 0.5 * (j % 2)) / n * 0.5, j / n * 0.5 * 0.866
                if x * x + y * y < 0.235:
                    p.disc(w * (0.5 + x), h * (0.5 + y), w * 0.0058, (3, 3, 3))
    elif name == 'press':
        p = symbols.Pen(w, h)
        p.box(0, 0, w, h, 0.15 * h, (190, 20, 22))
        p.text('PRESS', w=0.8 * w, h=0.4 * h)
    else:
        return symbols.draw(name, w, h)
    return p.im.resize((p.im.width // symbols.OVER, p.im.height // symbols.OVER), symbols.Image.LANCZOS)


def prints(B, name='e46', picture=picture, sizes=None):
    """Draws all signs into one picture and gives every one its place in it."""
    sizes, keys = dict(sizes or {'TWINPOWER': (170, 16), 'S58': (60, 14)}), []  # signs of the bay of the M4 (tools/build_bay.py) stand in the same picture
    for text, w, h, *_ in SIGNS:
        k = text
        while k in sizes and abs(np.log(sizes[k][0] / sizes[k][1] / (w / h))) > 0.12:
            k += ' '
        if k not in sizes or sizes[k][0] < w:
            sizes[k] = (w, h)
        keys.append(k)
    symbols.DENSITY = 11  # small signs: a finer picture would only be blurred
    places = symbols.build(sizes, name + '_symbols_a.png', 1024, picture)
    import json
    json.dump({k.strip(): [*places[k], sizes[k][0] / sizes[k][1]] for k in sorted(sizes, key=lambda k: -len(k))}, open(symbols.os.path.join(symbols.ROOT, 'assets', 'textures', name + '_symbols.json'), 'w'), indent=0)
    for (_, w, h, t, q, part, cabin), k in zip(SIGNS, keys):
        x0, y0, x1, y1 = places[k]
        B.make(t, 'SYMBOL', part, cabin, np.stack([x0 + q[..., 0] * (x1 - x0), y0 + q[..., 1] * (y1 - y0)], -1), 60)
    print(len(SIGNS), 'signs,', len(sizes), 'pictures')
    SIGNS.clear()


box_ = turned_ = None


def move(f, x, y, z=0.0):
    return f[0], f[1] + np.array([x, y, z]) @ f[0]


def cabin(B, box, turned):
    global box_, turned_
    box_, turned_ = box, turned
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
    wheel(B, box, turned)
    seats(B, box, turned)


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

    xs = np.r_[np.linspace(-0.715, 0.715, 121)]
    grid = np.array([[(x, q[1], q[0]) for q in profile(x)] for x in xs])
    sides = [frame((s * 0.634, 0.868, -0.431), (1, 0, -s * 0.10), (0, 1, 0.20)) for s in (-1, 1)]
    holed(B, sheet(grid, (0, 1.2, 0.8)), [(f, 0.103, 0.042) for f in sides] + [(move(STACK, x, 0.112), 0.108, 0.060) for x in (-0.060, 0.060)], 'TRIM', 50)
    for s in (-1, 1):  # side of the footwell
        x = s * 0.738
        B.make(sheet([[(x, y, behind(y, z)) for z in np.linspace(-0.92, -0.585, 6)] for y in np.linspace(0.29, 0.885, 6)], (0, 0.6, -0.7)), 'CARPET')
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
    # light switch left of the wheel: turning switch, keys for the fog lamps, dimmer
    f = frame((-0.630, 0.752, -0.4345), (1, 0, 0.05), (0, 1, 0.12))
    B.make(put(turned_([(0.0165, -0.002), (0.0180, 0.0012), (0.0168, 0.0022), (0.001, 0.0022)], 40), move(f, -0.012, 0.004)), 'TRIM')
    knob(B, turned_, move(f, -0.012, 0.004, 0.002), 0.0125, 0.014)
    for x, y, n in ((-0.032, 0.004, 'OFF'), (-0.0265, 0.0205, 'parklamp'), (-0.006, 0.0225, 'lowbeam')):
        sign(B, f, x, y, 0.0080, 0.0060, n, lift=0.0024)
    key(B, f, 0.0215, 0.0125, 0.0210, 0.0125, 'foglamp', lift=0.002)
    key(B, f, 0.0215, -0.0035, 0.0210, 0.0125, 'reardefrost', lift=0.002)
    key(B, f, 0.0215, -0.0185, 0.0210, 0.0100, 'dimmer', lift=0.002)
    # airbag of the passenger: line around its lid, print; lock of the glove box; line under the strip
    def lid(x, v):  # place on the dashboard, 0 at the windscreen, 1 below
        q = profile(x)
        k = np.linspace(0, 1, len(q))
        return x, np.interp(v, k, q[:, 1]) + 0.0008, np.interp(v, k, q[:, 0])

    edge = [lid(x, 0.13) for x in np.linspace(0.20, 0.61, 24)] + [lid(0.61, v) for v in np.linspace(0.14, 0.33, 12)] + [lid(x, 0.34) for x in np.linspace(0.61, 0.20, 24)] + [lid(0.20, v) for v in np.linspace(0.33, 0.13, 12)]
    B.make(out(tube(edge, 0.0009, 6)), 'RUBBER')
    line = [lid(x, v) for v in (0.385,) for x in np.linspace(-0.13, 0.700, 60)]
    B.make(out(tube(line, 0.0009, 6)), 'RUBBER')
    g = frame((0.420, 0.7800, -0.4360), (1, 0, 0.03), (0, 1, 0.12))
    B.make(put(turned_([(0.0052, -0.002), (0.0058, 0.0008), (0.0048, 0.0016), (0.001, 0.0016)], 24), move(g, 0.052, -0.005)), 'CHROME')
    g = frame((0.632, 0.8215, -0.4245), (1, 0, -0.10), (0, 1, 0.10))
    sign(B, g, 0, -0.030, 0.030, 0.0055, 'AIRBAG', lift=0.0010)
    # outlets for the windscreen
    for x in (-0.36, 0.36):
        B.make(box((x - 0.22, 0.912, -0.845), (x + 0.22, 0.9185, -0.825), 0.002), 'PLASTIC')
    f = frame((0.52, 0.8565, -0.4495), (1, 0, -0.04), (0, 1, 0.1))
    B.make(put(box((-0.052, -0.006, -0.004), (0.052, 0.006, 0.0006), 0.001), f), 'TRIM')


def cluster(B, box):
    """Hood over the instruments; the picture on the glass is drawn by the game."""
    c = np.array([-0.350, 0.908])
    n = 121
    a = np.linspace(-0.20, 1.20, n) * np.pi  # its feet stand in the dashboard

    def arch(w, h, k=0.42):
        return np.stack([-w * np.sign(np.cos(a)) * np.abs(np.cos(a)) ** k, h * np.sign(np.sin(a)) * np.abs(np.sin(a)) ** 0.62], 1)

    rows = []
    for z, w, h, y in ((-0.70, 0.165, 0.020, 0.0), (-0.63, 0.182, 0.060, 0.0), (-0.56, 0.190, 0.082, 0.0), (-0.49, 0.192, 0.088, 0.0), (-0.452, 0.191, 0.086, 0.0), (-0.446, 0.187, 0.082, 0.0), (-0.448, 0.181, 0.076, 0.0), (-0.47, 0.178, 0.074, 0.0), (-0.54, 0.174, 0.070, 0.0)):
        rows.append([(c[0] + p[0], c[1] + y + p[1], z + 0.10 * max(p[1], 0) * (1 if z > -0.5 else 0) + 1.3 * min(p[1], 0)) for p in arch(w, h)])
    B.make(sheet(rows[:6], (-0.35, 1.6, -0.5)), 'TRIM', angle=60)
    B.make(sheet(rows[5:], (-0.35, 0.90, -0.40)), 'PLASTIC', angle=60)
    instruments(B, box)


# Instruments: measures in pixels of the picture that the game draws (1280 x 536, see CarScreens::dials), middle of the dials, radius of the scale
FACE = frame((-0.350, 0.911, -0.536), (1, 0, 0), (0, 1, -0.30))
PIXEL = 0.336 / 1280
DIALS = {'needle_speed': (430, 250, 198, 135, 36, 2), 'needle_rpm': (850, 250, 198, 135, 45, 5), 'needle_fuel': (118, 285, 84, 60, 4, 2), 'needle_oil': (1162, 285, 84, 60, 6, 2)}
PIVOTS = {n: np.array([(d[0] - 640) * PIXEL, (268 - d[1]) * PIXEL, 0]) @ FACE[0] + FACE[1] for n, d in DIALS.items()}


def dial_set(make, f, pixel, dials, plate, depth=1.0, ring_mat='ALU', bezel=1.0):
    """Deep dials with raised marks, metal rings and pointers that turn. The print on them comes from the picture the game draws (1280 x 536).
    dials: name of the pointer -> x, y, radius, half of the angle of the scale, marks, every which is large, on the floor of another dial"""
    def on(t):  # pixels and metres of depth -> car, with the place in the picture
        t = np.asarray(t, float)
        p = np.stack([(t[..., 0] - 640) * pixel, (268 - t[..., 1]) * pixel, t[..., 2]], -1)
        uv = t[..., :2] / [1280, 536]
        g = np.cross(p[:, 1] - p[:, 0], p[:, 2] - p[:, 0])
        keep = np.linalg.norm(g, axis=1) > 1e-12
        return p[keep], uv[keep]

    def show(t, outward, part='body', angle=30, uv=None):
        p, q = on(t)
        q = q if uv is None else np.broadcast_to(np.array(uv) / [1280, 536], q.shape).copy()
        g = np.cross(p[:, 1] - p[:, 0], p[:, 2] - p[:, 0])
        turn = (g * outward(p.mean(1))).sum(1) < 0
        p[turn], q[turn] = p[turn][:, ::-1], q[turn][:, ::-1]
        make(put(p, f), 'SCREEN_DIAL', part, q, angle)

    def strip(rows):  # rows of points, closed around
        g = np.asarray(rows, float)
        a, b, c, d = g[:-1], g[1:], np.roll(g, -1, 1)[1:], np.roll(g, -1, 1)[:-1]
        return np.concatenate([np.stack([a, b, c], 2).reshape(-1, 3, 3), np.stack([a, c, d], 2).reshape(-1, 3, 3)])

    # plate with a hole for every dial
    import shapely
    e = np.linspace(0, 2 * np.pi, 128, endpoint=False)
    for x, y, r, *_ in [d for d in dials.values() if len(d) < 7 or not d[6]]:
        plate = plate.difference(shapely.Polygon(np.stack([x + (r + 7) * np.cos(e), y + (r + 7) * np.sin(e)], 1)))
    t = np.array([np.array(g.exterior.coords)[:3] for g in shapely.constrained_delaunay_triangles(plate).geoms])
    show(np.concatenate([t, np.zeros((*t.shape[:2], 1))], 2), lambda m: np.array([0, 0, 1.0]))
    for name, (x, y, r, most, marks, small, *more) in dials.items():
        inner_dial = bool(more and more[0])  # a small one on the floor of a large one
        R, big = r + 7, r > 100
        deep = (1.0 if big else 0.75) * depth
        base = 0.0
        if inner_dial:
            deep, base = 0.22, -0.0086 * depth
        ring = lambda q, z: np.stack([x + q * np.cos(e), y + q * np.sin(e), np.full(128, base + z * deep)], 1)
        mid = np.array([(x - 640) * pixel, (268 - y) * pixel, 0.05])
        rows = [ring(R, 0.0004), ring(R, -0.0050), ring(R * 0.83, -0.0062), ring(R * 0.805, -0.0108), ring(R * 0.45, -0.0110), ring(0.5, -0.0110)]
        if not inner_dial:
            show(strip(rows), lambda m: mid - m)
        # ring of metal around it
        rows = [np.stack([mid[0] + (R + a) * pixel * np.cos(e), mid[1] + (R + a) * pixel * np.sin(e), np.full(128, base + z * (0.5 if inner_dial else 1) - (0.0014 if inner_dial else 0))], 1) for a, z in ((-2.5, -0.0030), (-2.5, 0.0010), (-1.2, 0.0020), (1.5 * bezel, 0.0024), (4.0 * bezel, 0.0018), (5.0 * bezel, 0.0002), (5.0 * bezel, -0.0010))]
        t = strip(rows)
        g = np.cross(t[:, 1] - t[:, 0], t[:, 2] - t[:, 0])
        middle = (t.mean(1) - mid) * [1, 1, 0]
        middle *= (R * pixel / np.linalg.norm(middle, axis=1))[:, None]
        turn = (g * (t.mean(1) - mid * [1, 1, 0] - middle)).sum(1) < 0
        t[turn] = t[turn][:, ::-1]
        make(put(t, f), ring_mat, 'body', None, 25)
        # raised marks
        for k in range(0 if inner_dial else marks + 1):
            a = np.radians(-most + 2 * most * k / marks)
            w, inner = (r * 0.0125, r * 0.87) if k % small == 0 else (r * 0.0065, r * 0.93)
            way, side = np.array([np.sin(a), -np.cos(a)]), np.array([np.cos(a), np.sin(a)])
            z = lambda q, up: ((-0.0050 - 0.0012 * (R - q) / (R * 0.17)) + up) * deep
            c = lambda q, s_, up: (*(np.array([x, y]) + way * q + side * s_ * w), z(q, up))
            low = [c(r - 2, -1, -0.0004), c(r - 2, 1, -0.0004), c(inner, 1, -0.0004), c(inner, -1, -0.0004)]
            top = [c(r - 2.4, -0.8, 0.0007), c(r - 2.4, 0.8, 0.0007), c(inner + 0.4, 0.8, 0.0007), c(inner + 0.4, -0.8, 0.0007)]
            t = [(top[0], top[1], top[2]), (top[0], top[2], top[3])]
            for i in range(4):
                n = (i + 1) % 4
                t += [(low[i], low[n], top[n]), (low[i], top[n], top[i])]
            m0 = np.array([*((np.array([x, y]) + way * (r + inner) / 2 - [640, 268]) * [pixel, -pixel]), z(r, -0.002)])
            show(t, lambda m: m - m0, angle=20)
        # pointer: a blade with a ridge, longer than the middle, and its cap
        h = lambda q, s_, z_: (x + s_, y - q, base + z_ * deep)
        rows = []
        for q, w in ((-0.17 * r, 0.026 * r), (-0.15 * r, 0.030 * r), (0.10 * r, 0.026 * r), (0.60 * r, 0.017 * r), (0.90 * r, 0.0075 * r), (0.925 * r, 0.002 * r)):
            rows.append([h(q, -w, -0.0030), h(q, -w, -0.0024), h(q, 0, -0.0012), h(q, w, -0.0024), h(q, w, -0.0030)])
        t = strip(rows)
        line = lambda m: m - np.stack([np.full(len(m), mid[0]), m[:, 1], np.full(len(m), base - 0.0024 * deep)], 1)
        show(t, line, name, 20, (6, 6))
        cap = [ring(q * r, z_) for q, z_ in ((0.120, -0.0100), (0.130, -0.0040), (0.130, 0.0002), (0.122, 0.0011), (0.100, 0.0016), (0.060, 0.0014), (0.002, 0.0013))]
        show(strip(cap), lambda m: m - np.array([mid[0], mid[1], base - 0.004 * deep]), name, 40, (1274, 6))


def instruments(B, box):
    """The instruments of the M3, a pane in front of them."""
    import shapely
    f = FACE
    dial_set(lambda t, mat, part, uv, angle: B.make(t, mat, part, uv=uv, angle=angle), f, PIXEL, DIALS, shapely.box(60, 60, 1220, 476).buffer(60, 12))
    # the pane in front, bowed a little; foot of the hood
    B.make(put(sheet([[(x, y, 0.0085 + 0.0050 * (1 - (x / 0.17) ** 2) - 0.010 * (y / 0.07)) for x in np.linspace(-0.170, 0.170, 25)] for y in np.linspace(-0.0725, 0.0705, 8)], (0, 0, 1)), f), 'HEADGLASS', angle=60)
    B.make(put(box((-0.169, -0.085, -0.030), (0.169, 0.066, -0.022)), f), 'PLASTIC')
    B.make(put(box((-0.180, -0.082, -0.002), (0.180, -0.0705, 0.018), 0.004), f), 'TRIM')


def stack(B, box, turned):
    f = STACK
    move = lambda x, y, z=0.0: (f[0], f[1] + np.array([x, y, z]) @ f[0])
    holed(B, put(box((-0.128, -0.155, -0.080), (0.128, 0.150, 0.000), 0.010), f), [(move(x, 0.112), 0.098, 0.050) for x in (-0.060, 0.060)], 'TRIM', 35)
    vent(B, box, move(-0.060, 0.112, 0.004), 0.098, 0.050)
    vent(B, box, move(0.060, 0.112, 0.004), 0.098, 0.050)
    # radio: frame, screen, CD slot and keys
    B.make(put(box((-0.114, -0.016, -0.002), (0.114, 0.078, 0.0022), 0.0020), f), 'PLASTIC')
    B.make(put(box((-0.112, -0.014, 0.000), (0.112, 0.076, 0.0034), 0.0015), f), 'TRIM')
    B.make(put(box((-0.078, 0.0085, 0.002), (0.078, 0.0675, 0.0042), 0.0012), f), 'GLOSS')
    t, uv = quad(move(0, 0.038, 0.0045), 0.150, 0.0546)
    B.make(t, 'SCREEN_MID', uv=uv)
    B.make(put(box((-0.060, 0.0702, 0.002), (0.060, 0.0730, 0.0040), 0.0008), f), 'RUBBER')
    for i in range(6):
        key(B, f, -0.063 + i * 0.0252, -0.0035, 0.0215, 0.0105, str(i + 1), lift=0.0034, up=0.0028, fill=0.62)
    for x, n in ((-0.095, ('FM', 'AM', 'CD')), (0.095, ('MODE', 'TONE', 'SCAN'))):
        for k, name in enumerate(n):
            key(B, f, x, 0.0665 - k * 0.0135, 0.026, 0.0108, name, lift=0.0034, up=0.0028, fill=0.46)
    knob(B, turned, move(-0.095, 0.0130, 0.0032), 0.0125, 0.014)
    sign(B, f, -0.095, -0.0062, 0.016, 0.0040, 'VOL', lift=0.0036)
    key(B, f, 0.0875, 0.0130, 0.011, 0.017, 'minus', lift=0.0034, up=0.0028)
    key(B, f, 0.1015, 0.0130, 0.011, 0.017, 'plus', lift=0.0034, up=0.0028)
    # climate: a temperature wheel on both sides, keys between them
    B.make(put(box((-0.114, -0.0765, -0.002), (0.114, -0.0185, 0.0018), 0.0015), f), 'PLASTIC')
    B.make(put(box((-0.112, -0.0745, 0.000), (0.112, -0.0205, 0.0030), 0.0012), f), 'TRIM')
    for x in (-0.086, 0.086):
        knob(B, turned, move(x, -0.0475, 0.0028), 0.0175, 0.013)
        sign(B, f, x, -0.0475, 0.0500, 0.0500, 'dots', lift=0.0032)
    for k, row in enumerate((('defrost', 'reardefrost', 'recirculate', 'A/C', 'AUTO', 'OFF'), ('airflow', 'fan', 'minus', 'plus', 'MAX', 'REAR'))):
        for i, name in enumerate(row):
            key(B, f, -0.0475 + i * 0.0190, -0.0365 - k * 0.0222, 0.0165, 0.0185, name, lift=0.0030, up=0.0028, fill=0.52 if len(name) > 5 or name in ('fan', 'minus', 'plus') else 0.30, wide=0.72)
    # switches: seat heating, stability, sport, tyre pressure
    for i, name in enumerate(('seatheat', 'SPORT', 'skid', 'sonar', 'seatheat')):
        key(B, f, -0.078 + i * 0.039, -0.0895, 0.0345, 0.0165, name, up=0.0045, fill=0.62 if name != 'SPORT' else 0.34, wide=0.62)
    # lid of the ash tray with its line and handle
    B.make(put(box((-0.111, -0.1525, -0.002), (0.111, -0.1025, 0.0012), 0.001), f), 'RUBBER')
    B.make(put(box((-0.109, -0.1505, 0.000), (0.109, -0.1045, 0.0060), 0.0035), f), 'ALU')
    B.make(put(box((-0.030, -0.1135, 0.0040), (0.030, -0.1075, 0.0085), 0.0022), f), 'TRIM')


def console(B, box, turned):
    # tunnel cover from the dashboard to between the seats
    rows = []
    for z, w, y in ((-0.40, 0.125, 0.600), (-0.33, 0.118, 0.575), (-0.25, 0.108, 0.548), (-0.12, 0.100, 0.530), (0.05, 0.096, 0.520), (0.22, 0.092, 0.518), (0.34, 0.090, 0.520), (0.50, 0.088, 0.500), (0.62, 0.080, 0.40)):
        rows.append([(-w - 0.012, 0.29, z), (-w - 0.008, y - 0.06, z), (-w, y - 0.016, z), (-w + 0.010, y - 0.004, z), (-w + 0.022, y, z), (0, y + 0.002, z), (w - 0.022, y, z), (w - 0.010, y - 0.004, z), (w, y - 0.016, z), (w + 0.008, y - 0.06, z), (w + 0.012, 0.29, z)])
    r = np.array(rows)
    fine = np.stack([np.stack([spline(r[:, j], 41)[:, k] for k in range(3)], 1) for j in range(r.shape[1])], 1)
    B.make(sheet(fine, (0, 2.5, 0.1)), 'TRIM', angle=40)
    flat = lambda x, y, z: frame((x, y, z), (1, 0, 0), (0, 0, -1))  # lies on the console, read from behind
    # frame of the gear lever, boot with folds, M stitching along its corners
    B.make(box((-0.069, 0.524, -0.283), (0.069, 0.5405, -0.107), 0.006), 'TRIM')
    ring = np.array([(0.064 * np.sign(c) * abs(c) ** 0.42, 0.5435, -0.195 + 0.084 * np.sign(q) * abs(q) ** 0.42) for c, q in ((np.cos(a), np.sin(a)) for a in np.linspace(0, 2 * np.pi, 73))])
    B.make(out(tube(ring, 0.0036, 10)), 'ALU', angle=60)
    m = 96
    a = np.linspace(0, 2 * np.pi, m, endpoint=False)
    c, q = np.cos(a), np.sin(a)
    rings, corner = [], [[] for _ in range(4)]
    top = np.array([0, 0.648, -0.186])
    for k in np.linspace(0, 1, 26):
        square = 1 - 0.75 * k  # from a rectangle to round
        e = 1 - 0.56 * square
        w = 0.0605 * (1 - k) ** 0.80 * (1 - 0.10 * np.sin(k * np.pi)) + 0.0125
        fold = 1 + (0.055 * np.sin(k * np.pi) * np.cos(a * 4 + 3.0 * k) + 0.075 * np.sin(k * 21 + 0.8 * np.cos(2 * a)) * np.sin(k * np.pi))
        x, z = w * np.sign(c) * np.abs(c) ** e * fold, w * 1.24 * np.sign(q) * np.abs(q) ** e * fold
        y = 0.541 + (top[1] - 0.541) * k ** 1.25
        rings.append(np.stack([x, np.full(m, y), -0.195 + (top[2] + 0.195) * k + z], 1))
        for j in range(4):
            i = m // 8 + j * m // 4
            corner[j].append(rings[-1][i] + 0.0006 * np.array([c[i], 0.4, q[i]]))
    B.make(out(bc.extrude(rings)), 'LEATHER', angle=60)
    for j in range(4):
        i = m // 8 + j * m // 4
        seam(B, spline(corner[j][:-2], 60), (c[i], 0.5, q[i]), M_THREAD, slant=0.6)
    # knob of the M models: leather, seams, the gears in a shining ring
    f = frame((0, 0.640, -0.186), (1, 0, 0), (0, 0.16, -1))
    B.make(put(turned([(0.004, 0), (0.0135, 0.001), (0.0150, 0.008), (0.0160, 0.020), (0.0200, 0.034), (0.0240, 0.047), (0.0252, 0.057), (0.0240, 0.066), (0.0205, 0.0725), (0.0165, 0.0752), (0.001, 0.0757)], 48), f), 'LEATHER')
    B.make(put(turned([(0.0165, 0.0745), (0.0178, 0.0757), (0.0170, 0.0768), (0.0158, 0.0764), (0.0010, 0.0762)], 48), f), 'CHROME')
    B.make(put(turned([(0.0010, 0.0764), (0.0156, 0.0764), (0.0150, 0.0772), (0.0010, 0.0776)], 48), f), 'GLOSS')
    sign(B, f, 0, 0.0022, 0.0215, 0.0190, 'gears', lift=0.0779)
    sign(B, f, 0, -0.0108, 0.0130, 0.0040, 'mstripes', lift=0.0779)
    for x in (-1, 1):
        line = np.array([(x * (rr + 0.0004), 0, z) for rr, z in ((0.0150, 0.008), (0.0160, 0.020), (0.0200, 0.034), (0.0240, 0.047), (0.0252, 0.057), (0.0240, 0.066))])
        seam(B, put(spline(line, 40), f), np.array([x, 0, 0]) @ f[0], M_THREAD, slant=0.6)
    B.make(put(turned([(0.0100, -0.004), (0.0152, -0.004), (0.0156, 0.001), (0.0140, 0.003)], 32), f), 'CHROME')
    # hand brake: lever with seam, button, boot with folds
    lever = spline([(-0.040, 0.548, 0.215), (-0.040, 0.566, 0.170), (-0.040, 0.590, 0.100), (-0.040, 0.602, 0.040)], 28)
    k = np.linspace(0, 1, len(lever))
    B.make(out(tube(lever, 0.0125 + 0.0040 * np.sin(k * 2.7) + 0.0006 * np.sin(k * 44) * (k > 0.25) * (k < 0.9), 24)), 'LEATHER', angle=60)
    B.make(out(tube([lever[-1] + [0, 0, 0.004], lever[-1] + [0, 0.0018, -0.004]], 0.0142, 24)), 'CHROME')
    B.make(out(tube([lever[-1], lever[-1] + [0, 0.0035, -0.016]], [0.0078, 0.0070], 20)), 'ALU')
    seam(B, lever[4:-2] + [0, -0.0155, 0], (0, -1, 0.2), M_THREAD, slant=0.6)
    rings = []
    for q_ in np.linspace(0, 1, 16):
        w, l_ = 0.030 * (1 - q_) ** 0.8 + 0.0145, 0.078 * (1 - q_) ** 0.85 + 0.0155
        fold = 1 + 0.07 * np.sin(q_ * 19 + np.cos(a)) * np.sin(q_ * np.pi)
        rings.append(np.stack([-0.040 + w * np.sign(c) * np.abs(c) ** 0.6 * fold, 0.520 + 0.046 * q_ - 0.010 * q_ * q * 0, 0.200 - 0.030 * q_ + l_ * np.sign(q) * np.abs(q) ** 0.6 * fold], 1))
    B.make(out(bc.extrude(rings)), 'LEATHER', angle=60)
    # switches: windows beside the lever, hazard lights and central locking behind it
    for x in (-1, 1):
        g = flat(x * 0.0835, 0.532, -0.165)
        B.make(put(box((-0.0115, -0.024, -0.010), (0.0115, 0.024, 0.0014), 0.0016), g), 'PLASTIC')
        key(B, g, 0, 0, 0.0185, 0.040, None, lift=0.0014, up=0.0045)
        sign(B, g, 0, 0.0080, 0.0120, 0.0105, 'window', lift=0.0061)
    g = flat(0.0, 0.5300, -0.072)
    B.make(put(box((-0.040, -0.0150, -0.012), (0.040, 0.0150, 0.0014), 0.002), g), 'PLASTIC')
    key(B, g, -0.0185, 0, 0.0330, 0.0230, 'hazard', lift=0.0014, up=0.0040, wide=0.50)
    key(B, g, 0.0185, 0, 0.0330, 0.0230, 'lock', lift=0.0014, up=0.0040, wide=0.42)
    # coin tray with a rubber mat, lighter, arm rest with seams
    B.make(box((0.006, 0.512, 0.020), (0.074, 0.5300, 0.200), 0.005), 'TRIM')
    B.make(box((0.011, 0.522, 0.026), (0.069, 0.5306, 0.194), 0.003), 'RUBBER')
    for z in np.linspace(0.036, 0.184, 16):
        B.make(box((0.014, 0.530, z - 0.0016), (0.066, 0.5318, z + 0.0016), 0.0008), 'RUBBER')
    g = flat(0.0, 0.5265, -0.022)
    B.make(put(turned([(0.0130, -0.004), (0.0145, 0.001), (0.0135, 0.0030), (0.0112, 0.0026), (0.0108, 0.0004), (0.001, 0.0004)], 32), g), 'CHROME')
    B.make(put(turned([(0.0104, -0.002), (0.0104, 0.0028), (0.0090, 0.0040), (0.001, 0.0044)], 32), g), 'GLOSS')
    rows = []
    for z in np.linspace(0, 1, 26):
        e = 1 - abs(2 * z - 1) ** 9
        rows.append([(0.083 * np.sign(np.cos(t)) * abs(np.cos(t)) ** 0.55 * (0.94 + 0.06 * e), 0.548 + 0.040 * np.sign(np.sin(t)) * abs(np.sin(t)) ** 0.55 * (0.45 + 0.55 * e), 0.285 + 0.245 * z) for t in np.linspace(0, 2 * np.pi, 48, endpoint=False)])
    B.make(out(bc.extrude(rows)), 'LEATHER', angle=50)
    for x in (-0.066, 0.066):
        seam(B, [(x, 0.5872, z) for z in np.linspace(0.305, 0.512, 30)], (0, 1, 0), ('grey',))


def out(t):
    f = np.cross(t[:, 1] - t[:, 0], t[:, 2] - t[:, 0])
    return t[:, ::-1] if (f * (t.mean(1) - t.reshape(-1, 3).mean(0))).sum() < 0 else t


def column(B, box, turned):
    axis = AXIS
    hub = HUB
    # cover of the column: flat oval, wider towards the dashboard, a line around it
    r, u = np.array([1.0, 0, 0]), np.cross(axis, [1.0, 0, 0])
    f = (np.stack([r, u, axis]), hub)
    rings = []
    for z, w, h, y in ((-0.330, 0.062, 0.060, -0.010), (-0.200, 0.060, 0.056, -0.008), (-0.120, 0.057, 0.050, -0.004), (-0.082, 0.053, 0.045, 0), (-0.074, 0.049, 0.041, 0), (-0.072, 0.040, 0.034, 0)):
        rings.append([(w * np.sign(np.cos(a)) * abs(np.cos(a)) ** 0.7, y + h * np.sign(np.sin(a)) * abs(np.sin(a)) ** 0.7, z) for a in np.linspace(0, 2 * np.pi, 56, endpoint=False)])
    B.make(put(out(bc.extrude(rings)), f), 'TRIM', angle=40)
    B.make(put(out(tube([(0.0585 * np.sign(np.cos(a)) * abs(np.cos(a)) ** 0.7, -0.004 + 0.0522 * np.sign(np.sin(a)) * abs(np.sin(a)) ** 0.7, -0.142) for a in np.linspace(0, 2 * np.pi, 57)], 0.0008, 6)), f), 'RUBBER')
    for s, names in ((-1, ('right', 'highbeam', 'BC')), (1, ('AUTO', 'drop', 'OFF'))):  # stalks: indicators left, wipers right
        a = np.array([s * 0.050, 0.004, -0.098])
        line = spline([a, a + [s * 0.040, 0.006, 0.004], a + [s * 0.085, 0.012, 0.012], a + [s * 0.128, 0.016, 0.022]], 24)
        k = np.linspace(0, 1, len(line))
        B.make(put(out(tube(line, 0.0052 + 0.0042 * k ** 1.5, 20)), f), 'TRIM', angle=60)
        end = line[-1] - line[-2]
        end /= np.linalg.norm(end)
        B.make(put(out(tube([line[-1], line[-1] + end * 0.0015, line[-1] + end * 0.002, line[-1] + end * 0.013, line[-1] + end * 0.0155], [0.0084, 0.0084, 0.0098, 0.0098, 0.0080], 20)), f), 'GLOSS')
        for i, name in enumerate(names):
            q = line[10 + i * 5]
            sign(B, (f[0], q @ f[0] + f[1]), 0, 0, 0.0090, 0.0052, name, lift=0.0100 + 0.0006 * i)
    # ignition lock with the key in it
    lock = np.array([hub + np.array([0.052, -0.042, -0.110]), hub + np.array([0.076, -0.044, -0.098])])
    B.make(out(tube([lock[0], lock[1]], 0.0145, 28)), 'TRIM')
    way = (lock[1] - lock[0]) / np.linalg.norm(lock[1] - lock[0])
    B.make(out(tube([lock[1] - way * 0.001, lock[1] + way * 0.0016], [0.0150, 0.0138], 28)), 'CHROME')
    g = frame(lock[1] + way * 0.016, way, (0, 1, 0))
    B.make(put(box((-0.016, -0.0035, -0.0010), (0.004, 0.0035, 0.0010), 0.0005), g), 'CHROME')
    B.make(put(box((0.002, -0.0125, -0.0050), (0.040, 0.0125, 0.0050), 0.0040), g), 'PLASTIC')


HUB, AXIS = np.array([-0.345, 0.878, -0.253]), np.array([0, 0.42571, 0.90486])


def wheel(B, box, turned):
    """Steering wheel of the M3: thick leather rim with thumb rests and M stitching, three spokes, cover of the airbag, keys."""
    r, u = np.array([1.0, 0, 0]), np.cross(AXIS, [1.0, 0, 0])
    f = (np.stack([r, u, AXIS]), HUB)
    part = 'steering'
    R = 0.170
    cuts = np.radians([24, 156, 205, 335])  # where the pieces of leather meet
    bump = lambda a: np.exp(-((np.degrees(np.abs(np.abs(np.angle(np.exp(1j * (a - np.pi / 2)))))) - 52) / 11) ** 2)
    a = np.unique(np.concatenate([np.linspace(0, 2 * np.pi, 181)[:-1]] + [c + np.radians([-1.0, -0.45, 0, 0.45, 1.0]) for c in cuts]))
    a = a[np.r_[True, np.diff(a) > 1e-4]]
    phi = np.linspace(0, 2 * np.pi, 28, endpoint=False)

    def section(t, p, lift=0.0):  # a point on the skin of the rim
        g = bump(t)
        groove = sum(np.exp(-((np.degrees(np.angle(np.exp(1j * (t - c))))) / 0.38) ** 2) for c in cuts)
        n = np.maximum(-np.cos(p), 0) ** 2
        w = 0.0162 + 0.0036 * g * n - 0.0011 * groove + lift
        h = 0.0170 + 0.0020 * g - 0.0011 * groove + lift
        d = R + w * np.cos(p)
        return np.array([d * np.cos(t), d * np.sin(t), h * np.sin(p)])

    ring = np.array([[section(t, p) for p in phi] for t in a])
    n, m = ring.shape[:2]
    q = np.stack([ring, np.roll(ring, -1, 0), np.roll(np.roll(ring, -1, 0), -1, 1), np.roll(ring, -1, 1)], 2)
    t = np.concatenate([q[:, :, [0, 1, 2]].reshape(-1, 3, 3), q[:, :, [0, 2, 3]].reshape(-1, 3, 3)])
    mid = np.tile(np.repeat(np.stack([R * np.cos(a), R * np.sin(a), 0 * a], 1), m, 0), (2, 1))
    if (np.cross(t[:, 1] - t[:, 0], t[:, 2] - t[:, 0]) * (t.mean(1) - mid)).sum() < 0:
        t = t[:, ::-1]
    B.make(put(t, f), 'LEATHER', part, angle=60)
    # M stitching on the inner side, turned a little to the driver
    p = np.pi - 0.62
    for t0, t1 in ((25.5, 154.5), (157.5, 169), (191, 203.5), (206.5, 258), (282, 333.5), (336.5, 349), (371, 382.5)):
        ts = np.radians(np.linspace(t0, t1, 90))
        line = np.array([section(t, p, 0.0003) for t in ts])
        up = np.array([(np.cos(p) * np.cos(t), np.cos(p) * np.sin(t), np.sin(p)) for t in ts])
        for side in (-1, 1):  # crossed like the real one
            seam(B, put(line, f), up @ f[0], M_THREAD, part, 0.0052, 0.0050, 0.00042, 0.95 * side)

    def spoke(points, half, thick, mat='TRIM', front=1.0):
        """Body along a line; half: half width, thick: half thickness."""
        c_ = spline(points, 24)
        k = np.linspace(0, 1, len(c_))
        x = np.linspace(0, 1, len(points))
        w, h = np.interp(k, x, half), np.interp(k, x, thick)
        way = np.gradient(c_, axis=0)
        way /= np.linalg.norm(way, axis=1, keepdims=True)
        side = np.cross([0, 0, 1.0], way)
        side /= np.linalg.norm(side, axis=1, keepdims=True)
        e = np.linspace(0, 2 * np.pi, 40, endpoint=False)
        rings = [c_[i] + np.outer(w[i] * np.sign(np.cos(e)) * np.abs(np.cos(e)) ** 0.45, side[i]) + np.outer(h[i] * np.sign(np.sin(e)) * np.abs(np.sin(e)) ** 0.62, [0, 0, 1.0]) for i in range(len(c_))]
        B.make(put(out(bc.extrude(rings)), f), mat, part, angle=45)

    for s in (-1, 1):
        spoke([(s * 0.040, -0.004, 0.002), (s * 0.090, -0.004, 0.001), (s * 0.130, 0.000, -0.001), (s * 0.158, 0.003, -0.001)], (0.034, 0.029, 0.029, 0.037), (0.014, 0.0105, 0.0095, 0.0120))
        spoke([(s * 0.012, -0.050, 0.000), (s * 0.019, -0.095, 0.000), (s * 0.024, -0.130, -0.001), (s * 0.030, -0.160, -0.001)], (0.017, 0.0125, 0.0115, 0.0160), (0.013, 0.0095, 0.0085, 0.0115))
    B.make(put(box((-0.0140, -0.152, -0.0060), (0.0140, -0.072, 0.0045), 0.0035), f), 'ALU', part)
    sign(B, f, 0, -0.138, 0.0200, 0.0062, 'mstripes', part, 0.0048)
    # cover of the airbag: rounded shape, soft dome, a line where it opens
    e = np.linspace(0, 2 * np.pi, 60, endpoint=False)
    c, q = np.cos(e), np.sin(e)
    out_x = 0.078 * np.sign(c) * np.abs(c) ** 0.80 * (1 - 0.16 * np.clip(-q, 0, 1) ** 1.5)
    out_y = np.where(q > 0, 0.056, 0.078) * np.sign(q) * np.abs(q) ** 0.84
    dome = [(1.0, -0.016), (1.0, 0.002), (0.992, 0.0085), (0.972, 0.0135), (0.935, 0.0175), (0.86, 0.0215), (0.74, 0.0255), (0.58, 0.0290), (0.42, 0.0312), (0.27, 0.0322)]
    top = [np.stack([out_x * k, out_y * k - 0.004, np.full(60, z)], 1) for k, z in dome]
    B.make(put(out(bc.extrude(top)), f), 'TRIM', part, angle=60)
    back = [np.stack([out_x * k, out_y * k - 0.004, np.full(60, z)], 1) for k, z in ((0.60, -0.070), (0.74, -0.048), (0.95, -0.022), (1.025, -0.012), (1.028, -0.0035), (1.004, -0.0025))]
    B.make(put(out(bc.extrude(back)), f), 'PLASTIC', part, angle=50)
    edge = np.stack([out_x * 1.004, out_y * 1.004 - 0.004, np.full(60, -0.0015)], 1)
    B.make(put(out(tube(np.r_[edge, edge[:2]], 0.0010, 6)), f), 'RUBBER', part)
    # sign in a ring
    g = (f[0], f[1] + np.array([0, -0.004, 0.0318]) @ f[0])
    B.make(put(turned([(0.0205, -0.004), (0.0226, 0.0000), (0.0226, 0.0012), (0.0214, 0.0018), (0.0207, 0.0010)], 64), g), 'CHROME', part, angle=30)
    x0, y0, x1, y1 = [v / 1024 for v in bc.CELLS['roundel']]
    n, t, uv = 36, [], []
    a = np.linspace(0, 2 * np.pi, n + 1)
    for i in range(n):
        for r0, r1, z0, z1 in ((0, 0.012, 0.0026, 0.0021), (0.012, 0.0212, 0.0021, 0.0012)):
            v = [(rr * np.cos(a[j]), rr * np.sin(a[j]), z) for rr, z, j in ((r0, z0, i), (r1, z1, i), (r1, z1, i + 1), (r0, z0, i + 1))]
            w = [((x0 + x1) / 2 + b[0] / 0.0430 * (x1 - x0), (y0 + y1) / 2 - b[1] / 0.0430 * (y1 - y0)) for b in v]
            t += [[v[0], v[1], v[2]]] + ([[v[0], v[2], v[3]]] if r0 else [])
            uv += [[w[0], w[1], w[2]]] + ([[w[0], w[2], w[3]]] if r0 else [])
    B.make(put(np.array(t), g), 'BADGE', part, uv=np.array(uv), angle=60)
    sign(B, f, 0, -0.0575, 0.0240, 0.0042, 'AIRBAG', part, 0.0246)
    # keys: radio and telephone left, cruise control right
    for s, names in ((-1, ('up', 'plus', 'phone', 'minus')), (1, ('RES', 'plus', 'OFF', 'minus'))):
        rows = []
        B.make(put(box((min(s * 0.093, s * 0.127), -0.0200, 0.004), (max(s * 0.093, s * 0.127), 0.0165, 0.0118), 0.0055), f), 'GLOSS', part)
        for k, name in enumerate(names):
            x, y = s * (0.1022 + 0.0156 * (k % 2)), 0.0072 - 0.0178 * (k // 2)
            key(B, f, x, y, 0.0136, 0.0156, name, 'TRIM', part, 0.0118, 0.0024, 0.50, 0.62)


def seats(B, box, turned):
    """Belts with their locks, switches of the seats. The seats themselves come from the source model."""
    for s in (-1, 1):
        line = spline([(s * 0.660, 1.030, 0.640), (s * 0.690, 0.980, 0.625), (s * 0.705, 0.800, 0.610), (s * 0.700, 0.560, 0.590), (s * 0.690, 0.360, 0.560)], 24)
        rows = [[p + np.array([0, 0, -0.023]), p + np.array([-s * 0.0012, 0, -0.022]), p + np.array([-s * 0.0012, 0, 0.022]), p + np.array([0, 0, 0.023])] for p in line]
        B.make(sheet(rows, (0, 0.8, 0.6)), 'BELT', angle=50)
        B.make(box((min(s * 0.640, s * 0.690), 1.015, 0.608), (max(s * 0.640, s * 0.690), 1.050, 0.670), 0.010), 'PLASTIC')
        x = s * 0.112
        g = frame((x, 0.560, 0.235), (0, 0, 1), (-s * 0.12, 1, 0.25)) if s > 0 else frame((x, 0.560, 0.235), (0, 0, -1), (-s * 0.12, 1, -0.0))
        B.make(put(box((-0.017, -0.085, -0.009), (0.017, 0.022, 0.009), 0.005), g), 'PLASTIC')
        h = (np.stack([g[0][0], -g[0][2], g[0][1]]), g[1] + 0.0222 * g[0][1])
        B.make(put(box((-0.0125, -0.0065, -0.004), (0.0125, 0.0065, 0.0008), 0.0010), h), 'RUBBER')
        sign(B, h, 0, 0, 0.0230, 0.0110, 'press', lift=0.0011)


# ---------------------------------------------------------------- floor and doors
def behind(y, z):  # on the side of the cabin of the fire wall
    return max(z, np.interp(y, [0.18, 0.25, 0.60, 0.86], [-0.70, -0.74, -0.80, -0.83]) + 0.028)


def floor(B, box):
    def height(x, z):
        a = abs(x)
        tunnel = 0.205 * np.exp(-(a / 0.115) ** 4)
        sill = 0.10 * np.clip((a - 0.68) / 0.06, 0, 1) ** 2
        wall = 0.0 if z > -0.60 else (-(z + 0.60)) ** 0.85 * 1.75
        bench = 0.10 * np.clip((z - 0.45) / 0.15, 0, 1)
        return min(0.300 + max(tunnel, wall * (0.9 if a < 0.74 else 1)) + sill + bench, 0.86)

    xs = np.linspace(-0.755, 0.755, 61)
    zs = np.r_[np.linspace(-0.88, -0.60, 12), np.linspace(-0.55, 1.20, 30)]
    B.make(sheet([[(x, height(x, z), behind(height(x, z), z)) for x in xs] for z in zs], (0, 3, 0.2)), 'CARPET', angle=60)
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
    B.make(put(box((-0.034, -0.105, -0.010), (0.034, 0.090, 0.004), 0.004), f), 'ALU')
    for k in range(9):
        B.make(put(box((-0.025, -0.0905 + k * 0.0195, 0.003), (0.025, -0.0825 + k * 0.0195, 0.0068), 0.0015), f), 'RUBBER')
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
    B.make(put(turned([(0.0745, 0.0072), (0.0800, 0.0060), (0.0790, 0.0098), (0.0750, 0.0104)], 64), f), 'TRIM', part)
    sign(B, f, 0, 0, 0.146, 0.146, 'grille', part, 0.0122)
    # seams of the leather, line of the pocket, lock pin, opener in a tray
    for v in (0.8262, 0.7030):
        line = np.array([(s * (np.interp(v, section(z)[::-1, 1], section(z)[::-1, 0]) - 0.0006), v, z) for z in np.linspace(-0.50, 0.49, 60)])
        seam(B, line, (-s, 0.1, 0), ('grey',), part)
    line = np.array([(s * (np.interp(0.545, section(z)[::-1, 1], section(z)[::-1, 0]) - 0.0004), 0.545, z) for z in np.linspace(-0.58, 0.53, 40)])
    B.make(out(tube(line, 0.0011, 6)), 'RUBBER', part)
    B.make(out(tube([(s * 0.733, 0.912, 0.440), (s * 0.733, 0.926, 0.440), (s * 0.733, 0.932, 0.440)], [0.0044, 0.0048, 0.0030], 16)), 'TRIM', part)
    g = (np.stack([[0, 0, s * 1.0], [0, 1.0, 0], [-s * 1.0, 0, 0]]), np.array([s * (section(-0.30)[0, 0] - 0.022), 0.780, -0.290]))
    B.make(put(box((-0.066, -0.024, -0.010), (0.066, 0.024, 0.0010), 0.0040), g), 'PLASTIC', part)
    B.make(put(turned([(0.004, -0.004), (0.026, -0.004), (0.024, 0.005), (0.002, 0.007)], 24), (f[0], np.array([s * (section(-0.55)[4, 0] + 0.002), 0.895, -0.545]))), 'PLASTIC', part)
    if s < 0:
        g = frame((-0.700, 0.6750, -0.350), (1, 0, 0), (0, 0.22, -1))  # adjusts the mirrors
        B.make(put(box((-0.020, -0.026, -0.012), (0.020, 0.026, 0.0012), 0.003), g), 'PLASTIC', part)
        knob(B, turned, move(g, 0, 0.007, 0.001), 0.0090, 0.009, 'TRIM', part)
        key(B, g, 0, -0.0165, 0.0230, 0.0100, 'mirrorside', 'TRIM', part, 0.0012, 0.0024)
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
    sign(B, frame((s * 0.7425, 0.3283, 0.0), (0, 0, -s), (s, 0, 0)), 0, 0, 0.110, 0.030, 'mstripes', lift=0.0)


def overhead(B, box, turned):
    f = frame((0.0, 1.205, -0.290), (1, 0, 0.10), (0, 1, 0.12))
    B.make(put(box((-0.128, -0.032, -0.030), (0.128, 0.032, 0.000), 0.012), f), 'TRIM')
    t, uv = quad(f, 0.236, 0.050, 0.0012)
    B.make(t, 'MIRROR')
    B.make(out(tube([(0, 1.215, -0.315), (0, 1.262, -0.335), (0, 1.290, -0.300)], [0.010, 0.009, 0.014], 12)), 'TRIM')
    for s in (-1, 1):  # glass of the outside mirrors
        a = np.linspace(0, 2 * np.pi, 41)
        f = frame((s * 0.834, 0.963, -0.348), (1, 0, s * 0.16), (0, 1, -0.05))
        t = np.array([[(0, 0, 0), (0.090 * np.cos(a[i]) , 0.050 * np.sin(a[i]), 0), (0.090 * np.cos(a[i + 1]), 0.050 * np.sin(a[i + 1]), 0)] for i in range(40)])
        B.make(put(t, f), 'MIRROR', 'mirror_l' if s < 0 else 'mirror_r', cabin=False)
    for s in (-1, 1):  # sun visors, handles
        f = frame((s * 0.300, 1.262, -0.150), (1, 0, -s * 0.10), (0, 0.42, -0.90))
        B.make(put(box((-0.165, -0.070, -0.006), (0.165, 0.070, 0.008), 0.006), f), 'CLOTH')
    B.make(box((-0.075, 1.292, -0.105), (0.075, 1.312, 0.020), 0.008), 'TRIM')
    B.make(box((-0.045, 1.2890, -0.080), (0.045, 1.2935, -0.020), 0.002), 'AMBIENT')
    down = (np.stack([[1.0, 0, 0], [0, 0, 1.0], [0, -1.0, 0]]), np.array([0, 1.2915, 0.002]))  # seen from below
    for x, n in ((-0.045, 'lamp'), (0.0, 'sunroof'), (0.045, 'lamp')):
        key(B, down, x, 0, 0.030, 0.016, n, lift=0.0, up=0.0030)
    for s in (-1, 1):  # cover of the pillar beside the windscreen: from the edge of its glass to the frame of the door
        glass = np.array([(0.700, 0.930, -0.660), (0.682, 0.985, -0.590), (0.655, 1.050, -0.480), (0.628, 1.100, -0.420), (0.597, 1.150, -0.328), (0.570, 1.200, -0.236), (0.545, 1.240, -0.160), (0.505, 1.284, -0.095)])
        side = np.array([(0.738, 0.925, -0.600), (0.716, 0.985, -0.520), (0.690, 1.050, -0.415), (0.664, 1.100, -0.350), (0.635, 1.150, -0.255), (0.606, 1.200, -0.150), (0.584, 1.240, -0.055), (0.556, 1.290, 0.055)])
        rows = []
        smooth = lambda q: np.stack([np.polyval(np.polyfit(q[:, 1], q[:, 0], 2), y), y, np.polyval(np.polyfit(q[:, 1], q[:, 2], 2), y)], 1) if len(y := np.linspace(q[0, 1], q[-1, 1], 30)) else q
        for a, b in zip(smooth(glass), smooth(side)):
            mid = (a + b) / 2 + np.array([-0.034, -0.004, 0.020])
            t = np.linspace(0, 1, 11)[:, None]
            rows.append(((1 - t) ** 2 * (a + [-0.027, -0.004, 0.006]) + 2 * t * (1 - t) * mid + t ** 2 * (b + [-0.012, 0, 0.004])) * [s, 1, 1])
        B.make(sheet(rows, (0, 1.05, 0.2)), 'CLOTH', angle=60)


# ---------------------------------------------------------------- engine bay
def scroll(make, at, size, mat, toward=1):
    """Housing of a turbocharger: a pipe that winds around the wheel and grows."""
    a = np.linspace(0.3, 2 * np.pi + 0.5, 60)
    k = (a - a[0]) / (a[-1] - a[0])
    line = np.array(at) + np.stack([size * (0.92 + 0.22 * k) * np.cos(a), size * (0.92 + 0.22 * k) * np.sin(a), 0 * a], 1)
    line = np.r_[line, line[-1:] + np.array([[-np.sin(a[-1]), np.cos(a[-1]), 0]]) * size * 0.9]
    make(out(tube(line, np.r_[size * (0.24 + 0.24 * k), size * 0.48], 22)), mat, 60)
    make(turned_([(0.004, -0.6 * size), (0.40 * size, -0.6 * size), (0.46 * size, -0.52 * size), (0.80 * size, -0.30 * size), (0.92 * size, 0.0), (0.80 * size, 0.34 * size), (0.30 * size, 0.42 * size), (0.004, 0.42 * size)], 44) * [1, 1, toward] + at, mat, 40)


def kit(B, box, turned):
    """What every engine bay is made of: bolts, hoses with clamps, wires, tanks, a fan."""
    def make(t, m, angle=35, part='body'):
        if m == 'RED':  # painted red, not a lamp
            return SIGNS.append(('colour red', 3, 3, np.asarray(t, float), np.full((len(t), 3, 2), 0.5), part, False))
        B.make(t, m, part, cabin=False, angle=angle)

    up = lambda x, y, z: frame((x, y, z), (1, 0, 0), (0, 0, -1))  # lies flat, read from the front of the car
    up = lambda x, y, z: (np.array([[-1.0, 0, 0], [0, 0, 1.0], [0, 1.0, 0]]), np.array([x, y, z], float))
    mark = lambda f, w, h, name, x=0.0, y=0.0, lift=0.0004: sign(B, f, x, y, w, h, name, 'body', lift, False)

    def bolt(at, way, size=0.0055, high=0.006, mat='CHROME'):
        at, way = np.asarray(at, float), np.asarray(way, float) / np.linalg.norm(way)
        make(out(tube([at - way * 0.002, at + way * 0.0012], size * 1.6, 14)), mat)
        make(out(tube([at, at + way * high], size, 6)), mat, 20)

    def hose(points, radius, n=26, clamps=(0.05, 0.95), mat='RUBBER', sides=18):
        line = spline(points, n)
        make(out(tube(line, radius, sides)), mat, 60)
        for c in clamps:  # worm clamps
            k = int(c * (len(line) - 1))
            way = line[min(k + 1, len(line) - 1)] - line[max(k - 1, 0)]
            way /= np.linalg.norm(way)
            make(out(tube([line[k] - way * 0.005, line[k] + way * 0.005], radius * 1.07 + 0.0008, 22)), 'CHROME')
            side = np.cross(way, [0.3, 0.2, 1.0])
            side /= np.linalg.norm(side)
            make(out(tube([line[k] + side * radius * 1.12 - np.cross(side, way) * 0.008, line[k] + side * radius * 1.12 + np.cross(side, way) * 0.008], 0.0036, 8)), 'CHROME')

    def wire(points, radius=0.0022, mat='RUBBER', n=24):
        make(out(tube(spline(points, n), radius, 7)), mat, 60)

    def corrugated(points, radius, rings=16):  # flexible intake hose
        line = spline(points, rings * 6)
        k = np.arange(len(line))
        make(out(tube(line, radius * (1 + 0.075 * np.sign(np.sin(k * 2 * np.pi / 6 + 0.5))), 24)), 'RUBBER', 30)

    def rounded(rows_, mat, angle=40):  # rows: centre x y, half width, half height, z, how square
        rings = []
        for x, y, w, h, z, e in rows_:
            a = np.linspace(0, 2 * np.pi, 64, endpoint=False)
            c, q = np.cos(a), np.sin(a)
            rings.append(np.stack([x + w * np.sign(c) * np.abs(c) ** e, y + h * np.sign(q) * np.abs(q) ** e, np.full(64, z)], 1))
        return out(bc.extrude(rings))

    tank = lambda lo_, hi_: (make(box(lo_, hi_, 0.020), 'LAMP_REVERSE'), make(box((lo_[0] - 0.002, (lo_[1] + hi_[1]) / 2 - 0.004, lo_[2] - 0.002), (hi_[0] + 0.002, (lo_[1] + hi_[1]) / 2 + 0.004, hi_[2] + 0.002), 0.003), 'LAMP_REVERSE'))

    def fan_of(fan):
        hoop = [(0.196, -0.022), (0.203, -0.022), (0.205, 0.0), (0.203, 0.022), (0.196, 0.022), (0.194, 0.0), (0.196, -0.022)]
        e = np.linspace(0, 2 * np.pi, 72)
        g = np.array([[fan + [q * np.cos(t), q * np.sin(t), z] for t in e] for q, z in hoop])
        make(sheet(g[2:], fan), 'PLASTIC', 60), make(sheet(g[:4], fan + [0, 0, 5]), 'PLASTIC', 60)
        make(put(turned([(0.002, -0.012), (0.052, -0.012), (0.056, 0.0), (0.052, 0.020), (0.030, 0.026), (0.002, 0.026)], 40), (np.eye(3), fan)), 'PLASTIC')
        for k in range(9):
            t0 = k * 2 * np.pi / 9
            rows_ = [[fan + [q * np.cos(t0 + w * 0.30 + 0.5 * (q - 0.05)), q * np.sin(t0 + w * 0.30 + 0.5 * (q - 0.05)), 0.013 * (2 * w - 1) * (1.1 - 2 * q)] for w in np.linspace(0, 1, 6)] for q in np.linspace(0.048, 0.188, 8)]
            make(sheet(rows_, fan + [0, 0, 1]), 'PLASTIC', 60)
            make(sheet(rows_, fan - [0, 0, 1]), 'PLASTIC', 60)
        for k in range(4):  # arms of the shroud
            t = k * np.pi / 2 + 0.78
            make(out(tube([fan + [0.05 * np.cos(t), 0.05 * np.sin(t), 0.030], fan + [0.275 * np.cos(t), 0.235 * np.sin(t), 0.012]], 0.0075, 8)), 'PLASTIC')

    from types import SimpleNamespace
    return SimpleNamespace(make=make, up=up, mark=mark, bolt=bolt, hose=hose, wire=wire, corrugated=corrugated, rounded=rounded, tank=tank, fan=fan_of)


def engine(B, box, turned):
    """S54: straight six, leaned to the right; intake with six throttles on the left, exhaust on the right, and everything around it."""
    k_ = kit(B, box, turned)
    make, up, mark, bolt, hose, wire, corrugated, rounded, tank = k_.make, k_.up, k_.mark, k_.bolt, k_.hose, k_.wire, k_.corrugated, k_.rounded, k_.tank
    lean = 0.16
    r = np.array([[np.cos(lean), np.sin(lean), 0], [-np.sin(lean), np.cos(lean), 0], [0, 0, 1]])
    shift = np.array([0.02, 0, 0])
    tilt = lambda t: np.asarray(t, float) @ r + shift
    leant = lambda f: (f[0] @ r, f[1] @ r + shift)  # a frame on the leaning engine
    cylinder = [-1.535 + k * 0.121 for k in range(6)]

    # ---- block, head, sump: cast aluminium with ribs
    make(tilt(box((-0.150, 0.300, -1.580), (0.150, 0.505, -0.860), 0.014)), 'ALU')
    make(tilt(box((-0.140, 0.505, -1.590), (0.140, 0.606, -0.856), 0.010)), 'ALU')
    make(tilt(box((-0.152, 0.501, -1.585), (0.152, 0.507, -0.858), 0.001)), 'RUBBER')  # gasket
    for k in range(12):
        z = -1.555 + k * 0.061
        for s in (-1, 1):
            make(tilt(box((s * 0.153 - 0.006, 0.330, z - 0.0035), (s * 0.153 + 0.006, 0.490, z + 0.0035), 0.002)), 'ALU')
    # ---- valve cover, crackle black: soft shoulders, a flange with bolts, ribs, channel with the coils
    ends = [(0.95, 0.0), (0.985, 0.006), (1.0, 0.016)]
    zs = [(-1.606 + d, k) for k, d in ends] + [(z, 1.0) for z in np.linspace(-1.55, -0.90, 6)] + [(-0.846 - d, k) for k, d in ends[::-1]]
    a = np.linspace(0, np.pi, 45)
    rings = []
    for z, k in zs:
        c, q = np.cos(a), np.sin(a)
        x, y = 0.120 * k * np.sign(c) * np.abs(c) ** 0.30, 0.604 + 0.094 * k * np.abs(q) ** 0.42
        rings.append(np.concatenate([np.stack([x, y, np.full(45, z)], 1), [[-0.120 * k, 0.602, z], [0.120 * k, 0.602, z]]]))
    make(tilt(out(bc.extrude(rings))), 'PLASTIC', 45)
    make(tilt(box((-0.131, 0.602, -1.612), (0.131, 0.611, -0.840), 0.003)), 'PLASTIC')
    for s in (-1, 1):
        for z in np.linspace(-1.585, -0.867, 8):
            bolt(tilt([s * 0.1255, 0.611, z]), np.array([0, 1.0, 0]) @ r, 0.0046, 0.006)
        for x in (0.052, 0.062, 0.072, 0.082, 0.092):
            make(tilt(box((s * x - 0.0016, 0.694, -1.570), (s * x + 0.0016, 0.7025, -0.882), 0.0008)), 'PLASTIC')
    make(tilt(box((-0.041, 0.695, -1.572), (0.041, 0.7075, -0.880), 0.004)), 'ALU')  # plate over the coils
    make(tilt(box((-0.037, 0.7070, -1.568), (0.037, 0.7090, -0.884), 0.0010)), 'PLASTIC')
    f = leant((np.array([[0, 0, 1.0], [1.0, 0, 0], [0, 1.0, 0]]), np.array([0, 0.7092, -1.215])))  # along the engine, read from the right side of the car
    f = (f[0] * [[-1], [-1], [1]], f[1])
    mark(f, 0.250, 0.040, 'MPOWER')
    for z in (-1.545, -1.400, -1.030, -0.905):
        for x in (-0.028, 0.028):
            bolt(tilt([x, 0.709, z]), np.array([0, 1.0, 0]) @ r, 0.0040, 0.0035)
    # oil filler cap with its sign, breather, dipstick
    cap = leant(up(0.078, 0.700, -1.520))
    make(put(turned([(0.030, -0.006), (0.030, 0.004), (0.0275, 0.005), (0.0275, 0.018), (0.0250, 0.021), (0.001, 0.021)], 40), cap), 'PLASTIC')
    for k in range(12):
        t = k * np.pi / 6
        make(put(box((0.0262, -0.0022, 0.006), (0.0295, 0.0022, 0.018), 0.0008) @ np.array([[np.cos(t), np.sin(t), 0], [-np.sin(t), np.cos(t), 0], [0, 0, 1]]), cap), 'PLASTIC')
    mark(cap, 0.034, 0.018, 'OIL', lift=0.0213)
    hose([tilt([-0.085, 0.690, -0.930]), tilt([-0.120, 0.735, -0.945]), (-0.235, 0.720, -0.960)], 0.0095, 16)
    wire([tilt([0.150, 0.500, -1.100]), tilt([0.185, 0.620, -1.105]), tilt([0.188, 0.700, -1.110])], 0.0040, 'CHROME')
    make(out(tube([tilt([0.188, 0.700, -1.110]) + 0.012 * np.array([np.cos(t), np.sin(t), 0]) + [0, 0.012, 0] for t in np.linspace(0, 2 * np.pi, 25)], 0.0030, 8)), 'RED', 60)

    # ---- intake side: throttles with boots and clamps, rail with injectors, plenum
    for k, z in enumerate(cylinder):
        a0 = tilt([-0.138, 0.560, z])
        way = np.array([-0.93, 0.36, 0.0])
        make(out(tube([a0 + way * d for d in (-0.005, 0.012, 0.013, 0.040, 0.041, 0.052)], [0.034, 0.034, 0.0275, 0.0275, 0.031, 0.031], 28)), 'ALU')
        make(out(tube([a0 + way * d for d in (0.052, 0.058, 0.066, 0.074, 0.082, 0.100)], [0.0285, 0.0310, 0.0285, 0.0315, 0.0290, 0.0290], 26)), 'RUBBER', 60)
        for d in (0.055, 0.094):
            make(out(tube([a0 + way * d, a0 + way * (d + 0.006)], 0.0325, 26)), 'CHROME')
        for s in (-1, 1):
            bolt(a0 + [0.004, 0.004, s * 0.040] + way * 0.012, way, 0.0042, 0.006)
        # injector and its plug
        q = tilt([-0.120, 0.596, z + 0.018])
        w = np.array([-0.42, 0.90, 0])
        make(out(tube([q, q + w * 0.016, q + w * 0.017, q + w * 0.038], [0.0060, 0.0060, 0.0082, 0.0082], 16)), 'PIPING')
        make(box(q + w * 0.026 + [-0.020, -0.006, -0.007], q + w * 0.026 + [-0.006, 0.007, 0.007], 0.002), 'RUBBER')
        wire([q + w * 0.026 + [-0.018, 0, 0], q + w * 0.03 + [-0.030, 0.010, -0.012], q + w * 0.034 + [-0.022, 0.012, -0.030]], 0.0020)
        # coil plug between the ribs
        make(tilt(box((-0.050, 0.700, z - 0.016), (-0.038, 0.716, z + 0.016), 0.003)), 'RUBBER')
        wire([tilt([-0.049, 0.711, z]), tilt([-0.066, 0.722, z + 0.012]), tilt([-0.098, 0.708, z + 0.030])], 0.0026)
    rail = [tilt([-0.120, 0.596, z]) + np.array([-0.42, 0.90, 0]) * 0.043 for z in (-1.565, -0.885)]
    make(out(tube(rail, 0.0085, 18)), 'CHROME')
    for q in rail:
        make(out(tube([q - [0, 0, 0.004], q + [0, 0, 0.004]], 0.0115, 6)), 'CHROME', 20)
    make(out(tube([tilt([-0.100, 0.7065, -1.590]), tilt([-0.100, 0.7065, -0.865])], 0.0075, 12)), 'PLASTIC')  # channel of the coil wires
    make(out(tube([tilt([-0.176, 0.548, -1.580]), tilt([-0.176, 0.548, -0.870])], 0.0045, 10)), 'CHROME')  # shaft of the throttles
    x0, y0 = -0.308, 0.655
    body = [(x0, y0, w * 0.074, w * 0.062, z, 0.62) for z, w in [(-1.640, 0.86), (-1.634, 0.95), (-1.622, 1.0)] + [(z, 1.0) for z in np.linspace(-1.60, -0.90, 5)] + [(-0.878, 1.0), (-0.866, 0.95), (-0.860, 0.86)]]
    make(rounded(body, 'PLASTIC'), 'PLASTIC', 45)
    for k in range(7):  # ribs of the plenum between the throttles
        z = -1.596 + k * 0.121
        make(rounded([(x0, y0, 0.0765, 0.0645, z - 0.004, 0.62), (x0, y0, 0.0775, 0.0655, z, 0.62), (x0, y0, 0.0765, 0.0645, z + 0.004, 0.62)], 'PLASTIC'), 'PLASTIC', 45)
    make(box((x0 - 0.0757, y0 - 0.0015, -1.630), (x0 + 0.0757, y0 + 0.0015, -0.870), 0.0007), 'RUBBER')
    f = (np.array([[0, 0, -1.0], [0.35, 0.937, 0], [-0.0, 1.0, 0]]), np.array([x0, y0 + 0.0662, -1.253]))
    f = (np.stack([[0, 0, -1.0], [-1.0, 0, 0], [0, 1.0, 0]]), f[1])
    make(put(box((-0.085, -0.022, -0.004), (0.085, 0.022, 0.0006), 0.0015), f), 'ALU')
    mark(f, 0.150, 0.030, 'MPOWER', lift=0.0009)
    # ---- air filter: box with a lid, clips, meter for the air, corrugated hose, snorkel
    lo, hi = np.array([-0.625, 0.430, -1.865]), np.array([-0.385, 0.690, -1.600])
    make(box(lo, (hi[0], 0.600, hi[2]), 0.018), 'PLASTIC')
    make(box((lo[0] - 0.004, 0.596, lo[2] - 0.004), (hi[0] + 0.004, 0.606, hi[2] + 0.004), 0.003), 'PLASTIC')
    make(box((lo[0], 0.604, lo[2]), hi, 0.020), 'PLASTIC')
    for k in range(6):
        x = -0.600 + k * 0.038
        make(box((x - 0.004, 0.688, -1.840), (x + 0.004, 0.6945, -1.625), 0.002), 'PLASTIC')
    for x, z, dx, dz in ((-0.45, -1.598, 0, 1), (-0.56, -1.598, 0, 1), (-0.383, -1.70, 1, 0), (-0.383, -1.80, 1, 0)):
        make(box((x - 0.010 * dz - 0.002 * dx, 0.578, z - 0.010 * dx - 0.002 * dz), (x + 0.010 * dz + 0.003 * dx, 0.624, z + 0.010 * dx + 0.003 * dz), 0.0012), 'CHROME')
    make(out(tube([(-0.392, 0.640, -1.735), (-0.350, 0.646, -1.735)], 0.043, 28)), 'PLASTIC')
    make(out(tube([(-0.378, 0.642, -1.735), (-0.370, 0.643, -1.735)], 0.0455, 28)), 'CHROME')
    corrugated([(-0.352, 0.646, -1.735), (-0.318, 0.651, -1.728), (-0.306, 0.655, -1.690), (-0.307, 0.655, -1.640)], 0.041, 9)
    make(box((-0.372, 0.683, -1.752), (-0.350, 0.700, -1.722), 0.003), 'RUBBER')
    wire([(-0.361, 0.698, -1.736), (-0.350, 0.722, -1.70), (-0.290, 0.724, -1.655), (-0.225, 0.705, -1.62)], 0.0042)
    make(rounded([(-0.505, 0.640, 0.060, 0.030, z, 0.5) for z in (-1.99, -1.86)], 'PLASTIC'), 'PLASTIC', 45)

    # ---- exhaust side: six long pipes into two collectors, flange, heat shield, lambda probe
    for k, z in enumerate(cylinder):
        p = tilt([0.142, 0.540, z])
        c = np.array([0.268, 0.315, -1.300 if k < 3 else -1.000])
        q = c + [0.022 * np.cos(k % 3 * 2.094 + 0.5), 0, 0.022 * np.sin(k % 3 * 2.094 + 0.5)]
        make(tilt(box((0.138, 0.505, z - 0.040), (0.149, 0.578, z + 0.040), 0.004)), 'ALU')
        for s in (-1, 1):
            bolt(tilt([0.149, 0.541 + s * 0.027, z + s * 0.029]), np.array([1.0, 0, 0]) @ r, 0.0050, 0.007)
        make(out(tube(spline([p, p + [0.050, 0.020, 0], p + [0.098, 0.002, (q[2] - z) * 0.12], p + [0.112, -0.090, (q[2] - z) * 0.62], q + [0, 0.045, 0], q], 34), 0.0200, 20)), 'EXHAUST', 60)
    for z in (-1.300, -1.000):
        make(out(tube([(0.268, 0.330, z), (0.268, 0.290, z), (0.268, 0.245, z + 0.02), (0.262, 0.215, z + 0.06)], [0.046, 0.042, 0.031, 0.031], 24)), 'EXHAUST', 60)
        make(out(tube([(0.300, 0.300, z), (0.330, 0.312, z - 0.012)], 0.0085, 6)), 'CHROME')
        wire([(0.330, 0.312, z - 0.012), (0.365, 0.350, z - 0.02), (0.350, 0.470, z + 0.02), (0.300, 0.640, -0.90)], 0.0030)

    # ---- front of the engine: cover of the chain, pulleys, one belt around them, generator, pumps
    make(tilt(box((-0.128, 0.320, -1.612), (0.128, 0.604, -1.578), 0.010)), 'ALU')
    for x, y in ((-0.112, 0.585), (0.112, 0.585), (-0.115, 0.480), (0.115, 0.480), (-0.110, 0.360), (0.110, 0.360), (0, 0.590)):
        bolt(tilt([x, y, -1.612]), (0, 0, -1), 0.0055, 0.006)
    wheels = [(0.045, 0.385, 0.078, 'RUBBER'), (0.055, 0.555, 0.056, 'PLASTIC'), (-0.150, 0.545, 0.034, 'ALU'), (0.200, 0.500, 0.050, 'PLASTIC'), (-0.105, 0.400, 0.036, 'PLASTIC')]
    front = lambda x, y, z: (np.array([[-1.0, 0, 0], [0, 1.0, 0], [0, 0, -1.0]]), np.array([x, y, z]))
    for x, y, rad, mat in wheels:
        groove = [(0.010, 0.000)] + [(rad - 0.002 * (k % 2), 0.002 + 0.0022 * k) for k in range(11)] + [(rad + 0.003, 0.0265), (rad + 0.003, 0.0285), (rad * 0.86, 0.0285), (rad * 0.80, 0.0200), (rad * 0.40, 0.0200), (rad * 0.36, 0.0300), (0.006, 0.0310)]
        make(put(turned(groove, 48), front(x, y, -1.628)), mat, 30)
        make(out(tube([(x, y, -1.60), (x, y, -1.63)], rad * 0.42, 24)), 'ALU')
        bolt((x, y, -1.659), (0, 0, -1), 0.0075, 0.007)
        for k in range(4 if rad > 0.045 else 0):
            t = k * np.pi / 2 + 0.6
            bolt((x + rad * 0.60 * np.cos(t), y + rad * 0.60 * np.sin(t), -1.648), (0, 0, -1), 0.0042, 0.004)
    import shapely
    loop = np.array(shapely.union_all([shapely.Point(x, y).buffer(rad + 0.0012, 24) for x, y, rad, _ in wheels]).convex_hull.exterior.segmentize(0.01).coords)[:-1]
    way = np.roll(loop, -1, 0) - np.roll(loop, 1, 0)
    n = np.stack([way[:, 1], -way[:, 0]], 1) / np.linalg.norm(way, axis=1)[:, None]
    n *= np.sign((n * (loop - loop.mean(0))).sum())
    ring = lambda d, z: np.c_[loop + n * d, np.full(len(loop), z)]
    g = np.array([ring(0, -1.6310), ring(0.0042, -1.6310), ring(0.0042, -1.6520), ring(0, -1.6520), ring(0, -1.6310)])
    q0, q1, q2, q3 = g[:-1], g[1:], np.roll(g, -1, 1)[1:], np.roll(g, -1, 1)[:-1]
    t = np.concatenate([np.stack([q0, q1, q2], 2).reshape(-1, 3, 3), np.stack([q0, q2, q3], 2).reshape(-1, 3, 3)])
    middle = np.r_[loop.mean(0), 0]
    k = np.cross(t[:, 1] - t[:, 0], t[:, 2] - t[:, 0])
    if (k * (t.mean(1) * [1, 1, 0] - middle)).sum() < 0:
        t = t[:, ::-1]
    make(t, 'RUBBER', 30)
    # generator: body with slots
    make(put(turned([(0.02, 0), (0.055, 0), (0.060, 0.006), (0.060, 0.022), (0.056, 0.024), (0.056, 0.058), (0.060, 0.060), (0.060, 0.076), (0.050, 0.082), (0.01, 0.082)], 40), (np.eye(3), np.array([-0.150, 0.470, -1.620]))), 'ALU', 25)
    for k in range(18):
        t = k * 2 * np.pi / 18
        make(box((-0.0022, 0.050, 0.026), (0.0022, 0.0585, 0.056), 0.0006) @ np.array([[np.cos(t), np.sin(t), 0], [-np.sin(t), np.cos(t), 0], [0, 0, 1]]) + [-0.150, 0.470, -1.620], 'ALU')
    make(out(tube([(0.200, 0.500, -1.605), (0.200, 0.500, -1.500)], 0.043, 26)), 'ALU')  # pump of the steering
    make(put(turned([(0.004, 0), (0.030, 0), (0.030, 0.045), (0.022, 0.050), (0.022, 0.066), (0.004, 0.068)], 28), up(0.205, 0.575, -1.560)), 'PLASTIC')
    mark(up(0.205, 0.575, -1.560), 0.026, 0.012, 'ATF', lift=0.0684)

    # ---- radiator with fins, fan with nine blades in its ring, hoses
    make(box((-0.320, 0.655, -1.905), (0.320, 0.700, -1.850), 0.012), 'PLASTIC')
    make(box((-0.345, 0.250, -1.900), (-0.300, 0.690, -1.855), 0.010), 'PLASTIC')
    make(box((0.300, 0.250, -1.900), (0.345, 0.690, -1.855), 0.010), 'PLASTIC')
    make(box((-0.300, 0.250, -1.885), (0.300, 0.660, -1.870), 0.0), 'RUBBER')
    for k in range(40):
        make(box((-0.300, 0.255 + k * 0.0101, -1.8700), (0.300, 0.2575 + k * 0.0101, -1.8655), 0.0), 'ALU')
    fan = np.array([0.02, 0.455, -1.835])
    k_.fan(fan)
    hose([(0.255, 0.675, -1.860), (0.245, 0.712, -1.800), (0.170, 0.700, -1.715), (0.095, 0.640, -1.645), (0.080, 0.610, -1.605)], 0.0215, 34, (0.07, 0.93))
    hose([(-0.270, 0.300, -1.860), (-0.240, 0.330, -1.780), (-0.140, 0.350, -1.690), (-0.090, 0.370, -1.600)], 0.0215, 24, (0.08, 0.92))
    for s in (-1, 1):  # front beam with the lock of the hood
        make(box((min(s * 0.20, s * 0.205), 0.700, -1.93), (max(s * 0.20, s * 0.205) + 0.001, 0.712, -1.89), 0.002), 'ALU')
    make(box((-0.055, 0.700, -1.915), (0.055, 0.716, -1.880), 0.004), 'ALU')
    make(out(tube([(-0.018, 0.716, -1.898), (-0.018, 0.735, -1.898), (0.018, 0.735, -1.898), (0.018, 0.716, -1.898)], 0.0040, 10)), 'CHROME', 60)

    # ---- tanks: cooling water with its blue cap, washer, brake fluid
    tank((0.365, 0.500, -1.865), (0.485, 0.690, -1.735))
    lid = up(0.425, 0.690, -1.800)
    make(put(turned([(0.030, -0.004), (0.030, 0.006), (0.027, 0.008), (0.027, 0.026), (0.024, 0.029), (0.001, 0.029)], 36), lid), 'PIPING')
    mark(lid, 0.034, 0.012, 'COOLANT', y=0.006, lift=0.0293), mark(lid, 0.030, 0.007, 'HOT!', y=-0.009, lift=0.0293)
    hose([(0.400, 0.672, -1.735), (0.360, 0.690, -1.690), (0.290, 0.690, -1.690), (0.235, 0.700, -1.770)], 0.0075, 18)
    tank((0.505, 0.470, -1.830), (0.610, 0.640, -1.690))
    lid = up(0.560, 0.640, -1.760)
    make(put(turned([(0.026, -0.004), (0.026, 0.004), (0.024, 0.014), (0.001, 0.016)], 32), lid), 'PIPING')
    mark(lid, 0.024, 0.024, 'drop', lift=0.0163)
    # brake booster, master cylinder, pipes to the block of the ABS
    c = np.array([-0.430, 0.640, -0.830])
    make(put(turned([(0.010, 0), (0.118, 0), (0.123, 0.008), (0.123, 0.020), (0.112, 0.032), (0.085, 0.060), (0.050, 0.074), (0.004, 0.076)], 56), (np.array([[-1.0, 0, 0], [0, 1.0, 0], [0, 0, -1.0]]), c)), 'PLASTIC', 30)
    make(out(tube([c + [0, 0, -0.070], c + [0, 0, -0.105], c + [0, 0, -0.106], c + [0, 0, -0.205], c + [0, 0, -0.215]], [0.026, 0.026, 0.0190, 0.0190, 0.014], 24)), 'ALU')
    make(box(c + [-0.034, 0.022, -0.195], c + [0.034, 0.082, -0.095], 0.012), 'LAMP_REVERSE')
    lid = up(c[0], c[1] + 0.082, c[2] - 0.145)
    make(put(turned([(0.025, -0.003), (0.025, 0.012), (0.022, 0.016), (0.001, 0.016)], 30), lid), 'PLASTIC')
    mark(lid, 0.030, 0.010, 'DOT 4', lift=0.0163)
    make(box((-0.640, 0.560, -1.150), (-0.560, 0.640, -1.030), 0.006), 'ALU')  # ABS
    make(box((-0.636, 0.640, -1.140), (-0.564, 0.672, -1.050), 0.006), 'PLASTIC')
    for k in range(5):
        x = -0.632 + k * 0.014
        make(out(tube([(x, 0.640, -1.036), (x, 0.650, -1.036)], 0.0052, 6)), 'CHROME', 20)
        wire([(x, 0.648, -1.036), (x + 0.004, 0.672 + 0.004 * k, -1.010), (-0.520 + 0.012 * k, 0.690, -0.985 - 0.006 * k), (c[0] - 0.020, 0.655 - 0.004 * k, c[2] - 0.12 - 0.018 * k)], 0.0024, 'CHROME')

    # ---- box of the control unit and fuses, terminal for starting help
    make(box((0.355, 0.590, -1.020), (0.615, 0.715, -0.860), 0.012), 'PLASTIC')
    make(box((0.350, 0.712, -1.025), (0.620, 0.722, -0.855), 0.004), 'PLASTIC')
    for k in range(9):
        make(box((0.372 + k * 0.0275, 0.721, -1.010), (0.379 + k * 0.0275, 0.7265, -0.950), 0.0015), 'PLASTIC')
    mark(up(0.485, 0.7222, -0.900), 0.150, 0.034, 'FUSES')
    make(box((0.300, 0.665, -0.905), (0.345, 0.700, -0.860), 0.006), 'RED')
    mark(up(0.3225, 0.7002, -0.8825), 0.024, 0.024, 'plus')
    wire([(0.322, 0.690, -0.905), (0.310, 0.660, -0.960), (0.285, 0.560, -1.05), (0.240, 0.400, -1.30)], 0.0070, 'RED')
    # looms: from the box along the fire wall to the engine, along the wing to the lamps
    wire([(0.360, 0.660, -0.880), (0.250, 0.740, -0.850), (0.060, 0.755, -0.845), (-0.150, 0.745, -0.850), (-0.215, 0.720, -0.880)], 0.0105)
    for s in (-1, 1):
        wire([(s * 0.620, 0.690, -0.860), (s * 0.655, 0.706, -1.05), (s * 0.668, 0.712, -1.365), (s * 0.650, 0.700, -1.60), (s * 0.600, 0.640, -1.72)], 0.0080)
        for z in (-1.02, -1.20, -1.52):
            make(out(tube([(s * 0.660, 0.706, z - 0.004), (s * 0.660, 0.706, z + 0.004)], 0.0112, 12)), 'PLASTIC')

    # ---- wings, strut towers with bearing and nuts, brace with its plates
    for s in (-1, 1):
        c = np.array([s * 0.555, 0.715, -1.365])
        make(put(turned([(0.004, 0.030), (0.052, 0.030), (0.062, 0.026), (0.098, 0.022), (0.112, 0.010), (0.122, -0.030), (0.130, -0.110)], 64)[:], up(*c)), 'PAINT', 40)
        make(put(turned([(0.002, 0.052), (0.018, 0.052), (0.034, 0.046), (0.040, 0.034), (0.040, 0.026)], 40), up(*c)), 'RUBBER', 40)
        for k in range(3):
            t = k * 2.094 + 0.5
            bolt(c + [0.074 * np.cos(t), 0.0370, 0.074 * np.sin(t)], (0, 1, 0), 0.0078, 0.010)
        rows_ = []
        for z in np.linspace(-1.70, -0.80, 48):
            b_ = 0.130 * np.exp(-((z + 1.365) / 0.17) ** 4)
            rows_.append([(s * p[0], p[1], z) for p in spline([(0.715, 0.722), (0.690, 0.716), (0.668 - b_ * 0.15, 0.700), (0.640 - b_ * 0.75, 0.640), (0.610 - b_, 0.540), (0.585 - b_, 0.400), (0.520, 0.240), (0.450, 0.195)], 28)])
        make(sheet(rows_, (0, 0.9, -1.25)), 'PAINT', 60)
        x = s * 0.500
        plate_ = [(c[0] + 0.092 * np.cos(t), 0.7475, c[2] + 0.092 * np.sin(t)) for t in np.linspace(0, 2 * np.pi, 40, endpoint=False)]
        make(out(bc.extrude([plate_, [(q[0], 0.7515, q[2]) for q in plate_]])), 'ALU')
        make(out(tube([(s * 0.500, 0.750, -1.365), (s * 0.470, 0.774, -1.362)], [0.022, 0.0145], 20)), 'ALU', 60)
    brace = spline([(-0.480, 0.768, -1.363), (-0.36, 0.792, -1.355), (-0.15, 0.802, -1.350), (0.15, 0.802, -1.350), (0.36, 0.792, -1.355), (0.480, 0.768, -1.363)], 46)
    make(out(tube(brace, 0.0140, 24)), 'ALU', 60)
    mark((np.array([[-1.0, 0, 0], [0, 0.55, 0.83], [0, 0.83, -0.55]]), np.array([0.0, 0.8135, -1.3580])), 0.090, 0.017, 'mstripes', lift=0.0012)
    # plate with the number of the car, sticker of the workshop
    f = up(-0.10, 0.7005, -1.902)
    make(put(box((-0.045, -0.015, -0.001), (0.045, 0.015, 0.0006), 0.0004), (f[0], f[1] + [-0.12, 0.0, 0.028])), 'ALU')
    mark((f[0], f[1] + np.array([-0.12, 0.0, 0.028])), 0.080, 0.022, 'WBSBL9', lift=0.0009)
    mark((f[0], f[1] + np.array([0.33, 0.0, 0.028])), 0.090, 0.024, 'warning', lift=0.0006)

    # ---- fire wall with quilted insulation, heater hoses, floor
    rows_ = []
    for y in np.linspace(0.18, 0.885, 48):
        rows_.append([(x, y, np.interp(y, [0.18, 0.25, 0.60, 0.86, 0.885], [-0.70, -0.74, -0.80, -0.83, -0.90]) - 0.008 * abs(np.sin(x * 21)) ** 0.6 * abs(np.sin(y * 21)) ** 0.6) for x in np.linspace(-0.70, 0.70, 96)])
    make(sheet(rows_, (0, 0.7, -2)), 'CLOTH', 60)
    for k in range(5):
        for y in (0.46, 0.74):
            make(put(turned([(0.0005, 0.010), (0.012, 0.010), (0.013, 0.0085), (0.013, 0.004)], 18), front(-0.45 + k * 0.224, y, np.interp(y, [0.6, 0.86], [-0.80, -0.83]))), 'PLASTIC')
    for x in (0.030, 0.085):
        hose([(x, 0.700, -0.815), (x, 0.722, -0.850), (x + 0.06, 0.690, -0.875), (x + 0.115, 0.560, -0.900)], 0.0100, 18, (0.10,))
    make(sheet([[(x, 0.20, z) for x in np.linspace(-0.62, 0.62, 10)] for z in np.linspace(-1.95, -0.66, 12)], (0, 1, -1.4)), 'PLASTIC')
    for s in (-1, 1):  # gas springs of the hood
        a_, b_ = np.array([s * 0.672, 0.735, -0.985]), np.array([s * 0.672, 0.770, -0.840])
        make(out(tube([a_, a_ + (b_ - a_) * 0.62], 0.0078, 14)), 'PLASTIC'), make(out(tube([a_ + (b_ - a_) * 0.6, b_], 0.0036, 12)), 'CHROME')


def boot(B, box):
    """Boot: carpet all around, back of the rear seats, cover of the battery, tools, first aid, covers of the lamps in the lid, lock, lamp."""
    k = kit(B, box, turned_)
    make = lambda t, m, angle=35, part='body': k.make(t, m, angle) if m == 'RED' else B.make(t, m, part, cabin=False, angle=angle)
    rows = []
    for z in np.linspace(1.27, 2.24, 40):
        q = np.clip((z - 1.27) / 0.97, 0, 1)
        arch = 0.17 * np.exp(-((z - 1.3655) / 0.36) ** 4)
        w = 0.690 - 0.115 * q ** 3
        side = spline([(w + 0.030, 0.930), (w, 0.880), (w - 0.012, 0.700), (w - 0.032 - arch, 0.580), (w - 0.052 - arch, 0.455), (w - 0.080 - arch, 0.428), (0.3, 0.425)], 30)
        rows.append([(-x, y, z) for x, y in side] + [(0, 0.425, z)] + [(x, y, z) for x, y in side[::-1]])
    make(sheet(rows, (0, 1.6, 1.8)), 'CARPET', 60)
    make(sheet([[(x, y, z) for x in np.linspace(-0.740, 0.740, 25)] for y, z in ((0.42, 1.285), (0.60, 1.290), (0.80, 1.300), (0.985, 1.312))], (0, 0.8, 3)), 'CARPET')
    for x0, x1 in ((-0.560, -0.075), (-0.055, 0.560)):  # backs of the seats that fold down, their edges and releases
        make(box((x0, 0.445, 1.296), (x1, 0.925, 1.318), 0.008), 'CARPET')
        make(box((x0 + 0.03, 0.470, 1.314), (x1 - 0.03, 0.900, 1.322), 0.004), 'CLOTH')
        x = (x0 + x1) / 2
        make(box((x - 0.045, 0.885, 1.316), (x + 0.045, 0.915, 1.330), 0.004), 'PLASTIC')
        make(box((x - 0.030, 0.893, 1.326), (x + 0.030, 0.907, 1.336), 0.003), 'TRIM')
    # floor that can be lifted, with its handle; rings to tie things down
    make(box((-0.480, 0.427, 1.400), (0.480, 0.440, 2.130), 0.005), 'CARPET')
    f = k.up(0, 0.4405, 2.050)
    make(put(box((-0.055, -0.022, -0.002), (0.055, 0.022, 0.0020), 0.0015), f), 'PLASTIC')
    make(out(tube(spline([(-0.040, 0.443, 2.050), (-0.036, 0.452, 2.050), (0.036, 0.452, 2.050), (0.040, 0.443, 2.050)], 20), 0.0035, 10)), 'CHROME', 60)
    for x in (-0.455, 0.455):
        for z in (1.430, 2.100):
            make(put(turned_([(0.002, 0.003), (0.016, 0.003), (0.018, 0.001), (0.018, -0.002)], 24), k.up(x, 0.4400, z)), 'PLASTIC')
            make(out(tube([(x + 0.0125 * np.cos(t), 0.4445 + 0.0125 * abs(np.sin(t)), z + 0.004 * np.sin(t)) for t in np.linspace(0, 2 * np.pi, 25)], 0.0023, 8)), 'CHROME', 60)
    # right: cover of the battery; left: tools with the sign, first aid, warning triangle
    make(box((0.385, 0.438, 1.640), (0.535, 0.640, 2.000), 0.022), 'CARPET')
    make(box((0.381, 0.500, 1.700), (0.387, 0.590, 1.940), 0.003), 'PLASTIC')
    f = (np.array([[0, 0, 1.0], [0, 1.0, 0], [-1.0, 0, 0]]), np.array([0.3808, 0.545, 1.820]))
    sign(B, f, 0, 0, 0.150, 0.040, 'warning', lift=0.0004, cabin=False)
    make(box((-0.520, 0.440, 1.560), (-0.360, 0.545, 1.900), 0.020), 'CLOTH')
    f = (np.array([[0, 0, -1.0], [0, 1.0, 0], [1.0, 0, 0]]), np.array([-0.3598, 0.492, 1.730]))
    sign(B, f, 0, 0, 0.170, 0.0265, 'MPOWER', lift=0.0006, cabin=False)
    make(box((-0.522, 0.488, 1.558), (-0.358, 0.493, 1.902), 0.001), 'CHROME')
    make(box((-0.500, 0.440, 1.950), (-0.340, 0.500, 2.110), 0.012), 'RED')
    f = k.up(-0.420, 0.5003, 2.030)
    sign(B, f, 0, 0, 0.060, 0.060, 'plus', lift=0.0005, cabin=False)
    make(box((-0.130, 0.440, 2.145), (0.330, 0.475, 2.190), 0.006), 'RED')
    # net between two bars on the left side
    for y in (0.520, 0.660):
        make(out(tube(spline([(-0.560, y, 1.70), (-0.585, y, 1.90), (-0.560, y, 2.12)], 16), 0.0045, 10)), 'RUBBER', 60)
    for i in range(12):
        z = 1.72 + i * 0.034
        for d in (0.034, -0.034):
            make(out(tube([(-0.578, 0.520, z), (-0.578, 0.660, z + d)], 0.0014, 6)), 'RUBBER')
    # sill with grooves and the striker of the lock
    rows = [[(x, y, z) for x in np.linspace(-0.600, 0.600, 41)] for y, z in ((0.425, 2.200), (0.600, 2.214), (0.655, 2.222), (0.668, 2.236), (0.668, 2.262))]
    make(sheet(rows, (0, 1.5, 0)), 'PLASTIC', 40)
    for i in range(17):
        x = -0.480 + i * 0.060
        make(box((x - 0.018, 0.666, 2.242), (x + 0.018, 0.6705, 2.256), 0.0018), 'TRIM')
    make(box((-0.045, 0.560, 2.200), (0.045, 0.640, 2.212), 0.004), 'ALU')
    make(out(tube(spline([(-0.018, 0.640, 2.205), (-0.018, 0.672, 2.200), (0.018, 0.672, 2.200), (0.018, 0.640, 2.205)], 20), 0.0045, 10)), 'CHROME', 60)
    # lid: backs of the lamps, handle, its lock, lamp
    for s in (-1, 1):
        a, b = sorted((s * 0.285, s * 0.556))
        make(box((a, 0.668, 1.935), (b, 0.850, 2.165), 0.016), 'CARPET', part='trunk')
        x = s * 0.420
        make(box((x - 0.060, 0.720, 1.928), (x + 0.060, 0.800, 1.940), 0.005), 'PLASTIC', part='trunk')
        make(box((x - 0.016, 0.752, 1.922), (x + 0.016, 0.768, 1.932), 0.003), 'TRIM', part='trunk')
        make(out(tube([(s * 0.640, 0.900, 1.520), (s * 0.610, 0.950, 1.640)], 0.0075, 12)), 'PLASTIC')  # spring of the lid
    make(box((-0.055, 0.700, 2.140), (0.055, 0.780, 2.190), 0.010), 'PLASTIC', part='trunk')
    make(box((-0.070, 0.8450, 1.985), (0.070, 0.8550, 2.045), 0.004), 'PLASTIC', part='trunk')
    make(box((0.470, 0.848, 1.560), (0.560, 0.862, 1.610), 0.004), 'LAMP_REVERSE')
