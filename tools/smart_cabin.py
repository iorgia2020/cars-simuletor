"""Cabin, engine and luggage space of the Smart fortwo: metres, x to the right, y up, z backwards."""
import numpy as np

import build_car as bc
import build_e46 as e46
import e46_cabin as cab
import symbols

box, turned = e46.box, e46.turned
sheet, spline, tube, frame, put, out, sign, key, seam, move, knob, scroll = cab.sheet, cab.spline, cab.tube, cab.frame, cab.put, cab.out, cab.sign, cab.key, cab.seam, cab.move, cab.knob, cab.scroll
EYE = np.array([-0.300, 1.285, 0.330])
HUB, AXIS = np.array([-0.290, 1.000, -0.165]), np.array([0, 0.4100, 0.9121])
FACE = frame((-0.290, 1.002, -0.440), (1, 0, 0), (0, 1, -0.42))  # the round instrument on its foot
PIXEL = 0.00030
# picture 1280 x 536: speed in the middle, engine speed and clock left and right of it; those two stand on the console
DIALS = {'needle_speed': (640, 290, 214, 112, 18, 2)}
PODS = {'needle_rpm': (170, 268, 126, 130, 14, 2, (-0.062, 1.118, -0.330)), 'needle_fuel': (1110, 268, 126, 180, 12, 3, (0.030, 1.112, -0.292))}
POD = 0.0365 / 133  # metres for one pixel in the small ones
PIVOTS = {'needle_speed': np.array([(640 - 640) * PIXEL, (268 - 290) * PIXEL, 0]) @ FACE[0] + FACE[1], **{n: np.array(d[6]) for n, d in PODS.items()}}


def hoop(profile, f, sides=56, inside=False):
    """Turned skin without ends: rings, and boxes that are open at the front. inside: it is seen from its inner side."""
    a = np.linspace(0, 2 * np.pi, sides + 1)
    g = np.array([[(r * np.cos(t), r * np.sin(t), z) for t in a] for r, z in profile])
    p, q, u, v = g[:-1, :-1], g[1:, :-1], g[1:, 1:], g[:-1, 1:]
    t = np.concatenate([np.stack([p, q, u], 2).reshape(-1, 3, 3), np.stack([p, u, v], 2).reshape(-1, 3, 3)])
    t = t[np.linalg.norm(np.cross(t[:, 1] - t[:, 0], t[:, 2] - t[:, 0]), axis=1) > 1e-12]
    e = np.asarray(profile, float)
    closed = np.allclose(e[0], e[-1])
    if closed:  # outwards from the middle of the section
        m = t.mean(1)
        away = m - np.concatenate([m[:, :2] / np.linalg.norm(m[:, :2], axis=1, keepdims=True) * e[:-1, 0].mean(), np.full((len(m), 1), e[:-1, 1].mean())], 1)
        n = np.cross(t[:, 1] - t[:, 0], t[:, 2] - t[:, 0])
        wrong = (n * away).sum() < 0
    else:
        n = np.cross(t[:, 1] - t[:, 0], t[:, 2] - t[:, 0])
        wrong = (n[:, :2] * t.mean(1)[:, :2]).sum() < 0
    return put(t[:, ::-1] if wrong != inside else t, f)


def picture(name, w, h):
    name = name.strip()
    p = symbols.Pen(w, h)
    if name == 'smart':
        p.text('smart', w=0.94 * w, h=0.80 * h)
    elif name == 'BRABUS':
        p.text('BRABUS', w=0.96 * w, h=0.84 * h, c=(206, 208, 212))
    elif name == 'HAYABUSA':
        p.text('HAYABUSA', 0.40 * w, 0.5 * h, 0.76 * w, 0.62 * h, (214, 160, 40))
        p.text('1300', 0.89 * w, 0.5 * h, 0.18 * w, 0.46 * h, (206, 208, 212))
    elif name == 'B':  # letter in a double ring
        for r, c in ((0.49, (206, 208, 212)), (0.43, (10, 10, 12)), (0.38, (206, 208, 212)), (0.34, (10, 10, 12))):
            p.disc(w / 2, h / 2, r * w, c)
        p.text('B', w=0.42 * w, h=0.46 * h, c=(206, 208, 212))
    elif name == 'gears':  # one behind the other
        p.text('+', 0.5 * w, 0.17 * h, 0.30 * w, 0.20 * h)
        p.text('A/M', 0.5 * w, 0.50 * h, 0.80 * w, 0.20 * h)
        p.text('-', 0.5 * w, 0.83 * h, 0.30 * w, 0.20 * h)
    elif name == 'temp':
        for k in range(12):
            a = np.radians(-215 + 23 * k)
            p.disc(w / 2 + 0.44 * w * np.cos(a), h / 2 + 0.44 * h * np.sin(a), 0.022 * w, (70, 130, 220) if k < 5 else (214, 40, 40) if k > 6 else symbols.WHITE)
    elif name == 'steps':
        for k in range(5):
            a = np.radians(-200 + 55 * k)
            p.text(str(k), w / 2 + 0.42 * w * np.cos(a), h / 2 + 0.42 * h * np.sin(a), 0.13 * w, 0.15 * h)
    elif name == 'TURBO3':
        p.text('smart', 0.5 * w, 0.32 * h, 0.60 * w, 0.44 * h, (212, 214, 218))
        p.text('3 CYLINDER TURBO', 0.5 * w, 0.76 * h, 0.92 * w, 0.24 * h, (212, 214, 218))
    else:
        return cab.picture(name, w, h)
    return p.im.resize((p.im.width // symbols.OVER, p.im.height // symbols.OVER), symbols.Image.LANCZOS)


def smooth(a, b, x):
    t = np.clip((x - a) / (b - a), 0, 1)
    return t * t * (3 - 2 * t)


def cabin(B, seats):
    cab.box_, cab.turned_ = box, turned
    seats_(B, seats)
    dash(B)
    instruments(B)
    console(B)
    helm(B)
    floor(B)
    for s in (-1, 1):
        door(B, s)
    above(B)


def seats_(B, pieces):
    """pieces: the shells of the source, rounded: material, corners, directions."""
    for m, p, n in pieces:
        B.add(p, n, bc.MAT[m], B.number('body'), True)
    for s in (-1, 1):
        x = s * 0.305
        # rails, lever of the back, belts with their locks
        for d in (-0.17, 0.17):
            B.make(box((x + d - 0.015, 0.415, -0.060), (x + d + 0.015, 0.500, 0.430), 0.004), 'PLASTIC')
        B.make(box((min(x + s * 0.225, x + s * 0.262), 0.560, 0.300), (max(x + s * 0.225, x + s * 0.262), 0.600, 0.440), 0.008), 'PLASTIC')
        for y0, y1, z0, z1 in ((0.700, 1.080, 0.4535, 0.6165),):  # seams beside the middle of the back
            for d in (-0.148, 0.148):
                line = np.array([(x + d, y0 + (y1 - y0) * k, z0 + (z1 - z0) * k - 0.012 - 0.010 * np.sin(k * np.pi)) for k in np.linspace(0, 1, 40)])
                seam(B, line, (0, 0.3, -1), ('grey',))
        line = spline([(s * 0.560, 1.300, 0.780), (s * 0.565, 1.230, 0.760), (s * 0.575, 1.000, 0.730), (s * 0.575, 0.760, 0.700), (s * 0.560, 0.500, 0.640)], 24)
        rows = [[p + np.array([0, 0, -0.023]), p + np.array([-s * 0.0012, 0, -0.022]), p + np.array([-s * 0.0012, 0, 0.022]), p + np.array([0, 0, 0.023])] for p in line]
        B.make(sheet(rows, (0, 0.9, 0.7)), 'BELT', angle=50)
        B.make(box((min(s * 0.545, s * 0.590), 1.285, 0.750), (max(s * 0.545, s * 0.590), 1.325, 0.810), 0.010), 'PLASTIC')
        g = frame((s * 0.032, 0.640, 0.330), (0, 0, s * 1.0), (-s * 0.10, 1, 0.05))
        B.make(put(box((-0.015, -0.110, -0.008), (0.015, 0.020, 0.008), 0.005), g), 'PLASTIC')
        h = (np.stack([g[0][0], -g[0][2], g[0][1]]), g[1] + 0.0202 * g[0][1])
        sign(B, h, 0, 0, 0.0220, 0.0110, 'press', lift=0.0006)


def edge(x):
    """Where the shelf of the dashboard ends towards the seats: a soft wave, further back before the passenger."""
    return -0.305 - 0.175 * (np.abs(x) / 0.60) ** 2.6 + 0.045 * np.exp(-((x - 0.26) / 0.20) ** 2)


def dash(B):
    """Shelf covered with cloth, a thick soft edge, below it the recess and the knee part."""
    xs = np.linspace(-0.598, 0.598, 97)

    def profile(x):
        e = edge(x)
        y = 0.985
        back = -0.985 + 0.10 * (abs(x) / 0.60) ** 2
        return spline([(back, 1.035), (back + 0.10, 1.012), (-0.70, 0.992), (e - 0.10, y - 0.002), (e - 0.035, y + 0.002), (e - 0.008, y - 0.006), (e, y - 0.026), (e - 0.010, y - 0.047), (e - 0.040, y - 0.054), (e - 0.120, y - 0.054)], 54)

    grid = np.array([[(x, q[1], q[0]) for q in profile(x)] for x in xs])
    B.make(sheet(grid, (0, 1.4, 0.4)), 'SEAT', angle=60)
    seam(B, np.array([(x, 0.9885, edge(x) - 0.046) for x in np.linspace(-0.585, 0.585, 150)]), (0, 1, 0), ('grey',))

    def lower(x):  # recess, then the part before the knees
        e = edge(x)
        k = 0.05 * (abs(x) / 0.60) ** 2
        return spline([(e - 0.115, 0.930), (e - 0.150, 0.905), (-0.555 - k, 0.880), (-0.545 - k, 0.850), (-0.500 - k, 0.835), (-0.455 - k, 0.815), (-0.445 - k, 0.770), (-0.470 - k, 0.710), (-0.540 - k, 0.670), (-0.680, 0.655)], 44)

    grid = np.array([[(x, q[1], q[0]) for q in lower(x)] for x in xs])
    B.make(sheet(grid, (0, 0.8, 0.8)), 'TRIM', angle=50)
    for s in (-1, 1):  # ends beside the doors
        rows = [[(s * 0.598, q[1], q[0]) for q in np.r_[profile(0.598), lower(0.598)]], [(s * 0.606, q[1], q[0] - 0.02) for q in np.r_[profile(0.598), lower(0.598)]]]
        B.make(sheet(rows, (0, 0.9, 3)), 'TRIM')
        # round nozzle on a foot, its slats
        c = np.array([s * 0.505, 1.052, -0.560])
        way = np.array([-s * 0.18, 0.22, 0.96])
        f = frame(c, np.cross([0, 1.0, 0], way), np.cross(way, np.cross([0, 1.0, 0], way)))
        B.make(put(turned([(0.004, -0.058), (0.030, -0.052), (0.050, -0.032), (0.058, -0.004), (0.056, 0.016), (0.050, 0.024), (0.046, 0.022)], 56), f), 'TRIM')
        B.make(put(turned([(0.0465, 0.0215), (0.0505, 0.0245), (0.0530, 0.0200), (0.0500, 0.0180)], 56), f), 'ALU')
        B.make(put(turned([(0.0010, -0.004), (0.0460, -0.004)] + [(0.0460, 0.0)], 40), f), 'RUBBER')
        for k in range(5):
            y = -0.030 + 0.015 * k
            w = np.sqrt(0.0455 ** 2 - y ** 2)
            B.make(put(box((-w, y - 0.0016, 0.002), (w, y + 0.0016, 0.019), 0.0010), f), 'TRIM')
        B.make(put(box((-0.0060, -0.008, 0.016), (0.0060, 0.008, 0.026), 0.003), f), 'GLOSS')
        B.make(out(tube([c - way * 0.03, c + [0, -0.040, -0.02], c + [0, -0.075, -0.030]], [0.020, 0.022, 0.030], 24)), 'TRIM')
    # outlets under the windscreen, lid before the passenger, handle
    for x in (-0.26, 0.26):
        B.make(box((x - 0.19, 1.018, -0.915), (x + 0.19, 1.030, -0.890), 0.002), 'PLASTIC')
    f = frame((0.330, 0.772, -0.458), (1, 0, 0.02), (0, 1, 0.04))
    B.make(put(box((-0.165, -0.036, -0.010), (0.165, 0.036, 0.0025), 0.004), f), 'TRIM')
    B.make(put(box((-0.030, 0.0180, 0.001), (0.030, 0.0280, 0.0060), 0.003), f), 'GLOSS')
    sign(B, f, 0.105, -0.022, 0.030, 0.0055, 'AIRBAG', lift=0.0030)


def instruments(B):
    """The half moon behind the wheel, its hood; two round instruments on stalks."""
    import shapely
    n = 97
    a = np.linspace(-0.12, 1.12, n) * np.pi

    def arch(w, h):
        return np.stack([-w * np.sign(np.cos(a)) * np.abs(np.cos(a)) ** 0.80, h * np.sign(np.sin(a)) * np.abs(np.sin(a)) ** 0.80], 1)

    c = np.array([-0.290, 0.986])
    rows = []
    for z, w, h, y in ((-0.660, 0.060, 0.010, -0.010), (-0.610, 0.105, 0.052, -0.004), (-0.550, 0.124, 0.084, 0), (-0.470, 0.128, 0.098, 0), (-0.405, 0.127, 0.100, 0), (-0.396, 0.124, 0.097, 0), (-0.396, 0.119, 0.092, 0), (-0.410, 0.115, 0.088, 0), (-0.480, 0.110, 0.084, 0)):
        rows.append([(c[0] + p[0], c[1] + y + p[1], z + 0.26 * max(p[1], 0) * (z > -0.5) - 0.02) for p in arch(w, h)])
    B.make(sheet(rows[:7], (-0.29, 1.8, -0.4)), 'TRIM', angle=60)
    B.make(sheet(rows[6:], (-0.29, 1.03, -0.2)), 'PLASTIC', angle=60)
    f = FACE
    make = lambda t, mat, part, uv, angle: B.make(t, mat, part, uv=uv, angle=angle)
    moon = shapely.Point(640, 290).buffer(262, 64).intersection(shapely.box(300, 0, 980, 470))
    cab.dial_set(make, f, PIXEL, DIALS, moon, 0.8, 'CHROME', 0.6)
    B.make(put(box((-0.105, -0.062, -0.030), (0.105, 0.075, -0.012)), f), 'PLASTIC')
    B.make(put(sheet([[(x, y, 0.0100 + 0.0080 * (1 - (x / 0.11) ** 2) - 0.012 * (y / 0.08)) for x in np.linspace(-0.108, 0.108, 25)] for y in np.linspace(-0.060, 0.078, 9)], (0, 0, 1)), f), 'HEADGLASS', angle=60)
    B.make(put(box((-0.120, -0.086, -0.020), (0.120, -0.058, 0.030), 0.012), f), 'TRIM')
    # foot of the hood
    B.make(out(bc.extrude([[(-0.290 + w * np.cos(t), y, -0.500 + d * np.sin(t)) for t in np.linspace(0, 2 * np.pi, 40, endpoint=False)] for y, w, d in ((0.900, 0.120, 0.120), (0.940, 0.112, 0.110), (0.980, 0.118, 0.105))])), 'TRIM', angle=50)
    for name, (x, y, r, half, marks, large, at) in PODS.items():
        g = (FACE[0], np.array(at))
        shifted = (g[0], g[1] - np.array([(x - 640) * POD, (268 - y) * POD, 0]) @ g[0])
        cab.dial_set(make, shifted, POD, {name: (x, y, r, half, marks, large)}, shapely.Point(x, y).buffer(r + 9, 32), 0.45, 'CHROME', 0.9)
        R = (r + 12) * POD
        B.make(hoop([(0.0005, -0.044), (R * 0.55, -0.042), (R * 0.86, -0.032), (R * 1.02, -0.014), (R * 1.08, 0.000), (R * 1.07, 0.004), (R * 0.99, 0.0046), (R * 0.97, 0.001)], g, 56), 'TRIM')
        B.make(put(turned([(0.0010, 0.0052), (R * 0.70, 0.0044), (R * 0.98, 0.0030), (R * 0.98, 0.0020), (0.0010, 0.0040)], 48), g), 'HEADGLASS')
        low = np.array(at) + np.array([0, -R * 0.9, -0.020])
        B.make(out(tube([low + [0, 0.012, 0], low + [0, -0.012, -0.002], low + [0, -0.030, -0.004], low + [0, -0.036, -0.004]], [0.0075, 0.0070, 0.0095, 0.0180], 24)), 'ALU')


def console(B):
    """The upright middle part: radio with its display, three wheels for the climate, switches; tunnel with the short lever."""
    f = frame((-0.015, 0.900, -0.262), (1, 0, 0.06), (0, 1, -0.24))
    rows = []
    for y, w, z0, z1 in ((-0.250, 0.090, -0.20, -0.050), (-0.200, 0.112, -0.20, -0.022), (-0.130, 0.126, -0.20, -0.006), (0.000, 0.130, -0.20, 0.0), (0.100, 0.130, -0.20, 0.0), (0.145, 0.126, -0.20, -0.004), (0.160, 0.112, -0.20, -0.020), (0.164, 0.080, -0.18, -0.050)):
        ring = [(w * np.sign(c) * abs(c) ** 0.35, y, (z0 + z1) / 2 + (z1 - z0) / 2 * np.sign(s) * abs(s) ** 0.35) for c, s in ((np.cos(t), np.sin(t)) for t in np.linspace(0, 2 * np.pi, 64, endpoint=False))]
        rows.append(ring)
    B.make(put(out(bc.extrude(rows)), f), 'TRIM', angle=45)
    # radio
    g = move(f, 0, 0.092, 0.0)
    B.make(put(box((-0.104, -0.042, -0.004), (0.104, 0.042, 0.0045), 0.004), g), 'PLASTIC')
    B.make(put(box((-0.068, -0.010, 0.002), (0.068, 0.0375, 0.0062), 0.002), g), 'GLOSS')
    t, uv = cab.quad(move(g, 0, 0.01375, 0.0065), 0.1300, 0.0440)
    B.make(t, 'SCREEN_MID', uv=uv)
    for s in (-1, 1):
        knob(B, turned, move(g, s * 0.0860, 0.0120, 0.0040), 0.0125, 0.015)
        sign(B, g, s * 0.0860, 0.0320, 0.018, 0.0046, 'VOL' if s < 0 else 'BASS', lift=0.0049)
    for k in range(6):
        key(B, g, -0.0615 + k * 0.0246, -0.0275, 0.0215, 0.0130, str(k + 1), lift=0.0045, up=0.0030, fill=0.58)
    for s, name in ((-1, 'FM'), (1, 'CD')):
        key(B, g, s * 0.0890, -0.0275, 0.0200, 0.0130, name, lift=0.0045, up=0.0030, fill=0.46)
    # climate
    g = move(f, 0, -0.012, 0.0)
    B.make(put(box((-0.104, -0.034, -0.004), (0.104, 0.034, 0.0030), 0.004), g), 'PLASTIC')
    for x, name, icon in ((-0.066, 'temp', None), (0.0, 'steps', None), (0.066, 'temp', None)):
        knob(B, turned, move(g, x, 0, 0.0028), 0.0170, 0.016)
        sign(B, g, x, 0, 0.0560, 0.0560, name, lift=0.0034)
    for k, name in enumerate(('hazard', 'lock', 'reardefrost', 'foglamp')):
        key(B, f, -0.0690 + k * 0.0460, -0.0720, 0.0400, 0.0230, name, lift=0.001, up=0.0045, fill=0.56, wide=0.42)
    B.make(put(box((-0.085, -0.150, -0.020), (0.085, -0.098, 0.0020), 0.006), f), 'RUBBER')
    # tunnel: tray, lever with its boot, hand brake
    rows = []
    for z, w, y in ((-0.330, 0.070, 0.560), (-0.200, 0.066, 0.545), (-0.050, 0.060, 0.530), (0.120, 0.055, 0.525), (0.300, 0.050, 0.530), (0.470, 0.046, 0.540), (0.560, 0.040, 0.480)):
        rows.append([(-w - 0.010, 0.375, z), (-w - 0.006, y - 0.05, z), (-w, y - 0.014, z), (-w + 0.014, y, z), (0, y + 0.002, z), (w - 0.014, y, z), (w, y - 0.014, z), (w + 0.006, y - 0.05, z), (w + 0.010, 0.375, z)])
    r = np.array(rows)
    fine = np.stack([np.stack([spline(r[:, j], 36)[:, k] for k in range(3)], 1) for j in range(r.shape[1])], 1)
    B.make(sheet(fine, (0, 2.5, 0.1)), 'TRIM', angle=40)
    B.make(box((-0.044, 0.532, -0.120), (0.044, 0.5440, 0.030), 0.005), 'GLOSS')
    a = np.linspace(0, 2 * np.pi, 72, endpoint=False)
    c, q = np.cos(a), np.sin(a)
    rings = []
    for k in np.linspace(0, 1, 22):
        w = 0.0370 * (1 - k) ** 0.80 + 0.0110
        fold = 1 + 0.075 * np.sin(k * 20 + 0.8 * np.cos(2 * a)) * np.sin(k * np.pi)
        rings.append(np.stack([w * c * fold, np.full(72, 0.543 + 0.095 * k ** 1.2), -0.045 + w * 1.25 * q * fold], 1))
    B.make(out(bc.extrude(rings)), 'LEATHER', angle=60)
    g = frame((0, 0.630, -0.045), (1, 0, 0), (0, 0.14, -1))
    B.make(put(turned([(0.004, 0), (0.0125, 0.001), (0.0150, 0.012), (0.0205, 0.030), (0.0245, 0.046), (0.0245, 0.058), (0.0200, 0.067), (0.0140, 0.0700), (0.001, 0.0705)], 48), g), 'LEATHER')
    B.make(put(turned([(0.001, 0.0700), (0.0145, 0.0700), (0.0160, 0.0712), (0.0145, 0.0722), (0.001, 0.0726)], 48), g), 'CHROME')
    sign(B, g, 0, 0, 0.0190, 0.0190, 'gears', lift=0.0729)
    B.make(put(turned([(0.0100, -0.004), (0.0150, -0.004), (0.0155, 0.001), (0.0140, 0.003)], 32), g), 'CHROME')
    lever = spline([(0.0, 0.545, 0.300), (0.0, 0.572, 0.250), (0.0, 0.605, 0.170), (0.0, 0.618, 0.110)], 24)
    k = np.linspace(0, 1, len(lever))
    B.make(out(tube(lever, 0.0125 + 0.0035 * np.sin(k * 2.7), 20)), 'LEATHER', angle=60)
    B.make(out(tube([lever[-1], lever[-1] + [0, 0.002, -0.014]], [0.0078, 0.0070], 18)), 'CHROME')


def helm(B):
    """Sports wheel with three spokes, cover of the column, stalks, key."""
    r, u = np.array([1.0, 0, 0]), np.cross(AXIS, [1.0, 0, 0])
    f = (np.stack([r, u, AXIS]), HUB)
    part = 'steering'
    R = 0.1745
    a = np.linspace(0, 2 * np.pi, 160, endpoint=False)
    phi = np.linspace(0, 2 * np.pi, 26, endpoint=False)

    def section(t, p, lift=0.0):
        g = np.exp(-((np.degrees(np.abs(np.angle(np.exp(1j * (t - np.pi / 2))))) - 62) / 12) ** 2)
        w, h = 0.0150 + 0.0030 * g * np.maximum(-np.cos(p), 0) ** 2 + lift, 0.0165 + 0.0015 * g + lift
        d = R + w * np.cos(p)
        return np.array([d * np.cos(t), d * np.sin(t), h * np.sin(p)])

    ring = np.array([[section(t, p) for p in phi] for t in a])
    q = np.stack([ring, np.roll(ring, -1, 0), np.roll(np.roll(ring, -1, 0), -1, 1), np.roll(ring, -1, 1)], 2)
    t = np.concatenate([q[:, :, [0, 1, 2]].reshape(-1, 3, 3), q[:, :, [0, 2, 3]].reshape(-1, 3, 3)])
    mid = np.tile(np.repeat(np.stack([R * np.cos(a), R * np.sin(a), 0 * a], 1), len(phi), 0), (2, 1))
    if (np.cross(t[:, 1] - t[:, 0], t[:, 2] - t[:, 0]) * (t.mean(1) - mid)).sum() < 0:
        t = t[:, ::-1]
    top = np.degrees(np.arctan2(t.mean(1)[:, 1], t.mean(1)[:, 0]))
    n = bc.smooth_normals(put(t, f), 60)
    B.add(put(t, f), n, np.where((top > 60) & (top < 120), bc.MAT['SEAT'], bc.MAT['LEATHER']), B.number(part), True)  # the top in the colour of the seats
    p = np.pi - 0.62
    for t0, t1 in ((14, 60), (61, 119), (120, 166), (194, 258), (282, 346)):
        ts = np.radians(np.linspace(t0, t1, 80))
        line = np.array([section(t_, p, 0.0003) for t_ in ts])
        up = np.array([(np.cos(p) * np.cos(t_), np.cos(p) * np.sin(t_), np.sin(p)) for t_ in ts])
        for side in (-1, 1):
            seam(B, put(line, f), up @ f[0], ('grey',), part, 0.0054, 0.0050, 0.00042, 0.95 * side)
    for angle, w in ((180, 0.030), (0, 0.030), (270, 0.026)):  # spokes of metal
        d = np.array([np.cos(np.radians(angle)), np.sin(np.radians(angle)), 0])
        e = np.array([-d[1], d[0], 0])
        line = spline([d * 0.040 + [0, 0, 0.004], d * 0.090 + [0, 0, 0.002], d * 0.135 + [0, 0, -0.001], d * (R - 0.006) + [0, 0, -0.002]], 20)
        k = np.linspace(0, 1, 20)
        half = w * (1.10 - 0.35 * np.sin(k * np.pi) + 0.12 * k ** 4)
        rings = []
        for q_, h_ in zip(line, half):
            rings.append([q_ + e * h_ * np.sign(np.cos(t_)) * abs(np.cos(t_)) ** 0.4 + np.array([0, 0, 0.0065 * np.sign(np.sin(t_)) * abs(np.sin(t_)) ** 0.6]) for t_ in np.linspace(0, 2 * np.pi, 36, endpoint=False)])
        B.make(put(out(bc.extrude(rings)), f), 'ALU', part, angle=45)
    e = np.linspace(0, 2 * np.pi, 64, endpoint=False)
    c, q = np.cos(e), np.sin(e)
    ox, oy = 0.072 * np.sign(c) * np.abs(c) ** 0.85 * (1 - 0.14 * np.clip(-q, 0, 1) ** 1.5), np.where(q > 0, 0.058, 0.066) * np.sign(q) * np.abs(q) ** 0.85
    dome = [np.stack([ox * k, oy * k, np.full(64, z)], 1) for k, z in ((1.0, -0.020), (1.0, 0.006), (0.99, 0.0125), (0.965, 0.0175), (0.92, 0.0215), (0.84, 0.0250), (0.70, 0.0285), (0.50, 0.0312), (0.28, 0.0325))]
    B.make(put(out(bc.extrude(dome)), f), 'TRIM', part, angle=60)
    B.make(put(out(tube(np.r_[np.stack([ox * 1.004, oy * 1.004, np.full(64, 0.0)], 1), [[ox[0] * 1.004, oy[0] * 1.004, 0]]], 0.0010, 6)), f), 'RUBBER', part)
    B.make(put(turned([(0.0190, 0.024), (0.0212, 0.0310), (0.0212, 0.0334), (0.0200, 0.0342), (0.0010, 0.0338)], 56), f), 'CHROME', part, angle=30)
    B.make(put(turned([(0.0010, 0.0338), (0.0186, 0.0340), (0.0186, 0.0346), (0.0010, 0.0348)], 56), f), 'GLOSS', part)
    sign(B, f, 0, 0, 0.0350, 0.0350, 'B', part, 0.0350)
    sign(B, f, 0, -0.0430, 0.0230, 0.0042, 'AIRBAG', part, 0.0262)
    # column
    rings = []
    for z, w, h, y in ((-0.260, 0.060, 0.060, -0.012), (-0.170, 0.058, 0.055, -0.010), (-0.110, 0.054, 0.048, -0.004), (-0.078, 0.050, 0.044, 0), (-0.070, 0.044, 0.038, 0)):
        rings.append([(w * np.sign(np.cos(t_)) * abs(np.cos(t_)) ** 0.7, y + h * np.sign(np.sin(t_)) * abs(np.sin(t_)) ** 0.7, z) for t_ in np.linspace(0, 2 * np.pi, 56, endpoint=False)])
    B.make(put(out(bc.extrude(rings)), f), 'TRIM', angle=40)
    for s, names in ((-1, ('right', 'highbeam')), (1, ('AUTO', 'drop'))):
        b = np.array([s * 0.048, 0.004, -0.092])
        line = spline([b, b + [s * 0.040, 0.006, 0.004], b + [s * 0.085, 0.012, 0.012], b + [s * 0.124, 0.016, 0.022]], 24)
        k = np.linspace(0, 1, len(line))
        B.make(put(out(tube(line, 0.0050 + 0.0045 * k ** 1.5, 20)), f), 'TRIM', angle=60)
        for i, name in enumerate(names):
            z = line[12 + i * 6]
            sign(B, (f[0], z @ f[0] + f[1]), 0, 0, 0.0090, 0.0052, name, lift=0.0098 + 0.0006 * i)
    # the key sits between the seats, like in the real one
    B.make(put(turned([(0.004, -0.004), (0.0150, -0.004), (0.0155, 0.001), (0.0130, 0.0025), (0.0010, 0.0025)], 32), frame((0.028, 0.5305, 0.060), (1, 0, 0), (0, 0, -1))), 'CHROME')
    g = frame((0.028, 0.5330, 0.060), (0, 1, 0), (0, 0, 1))
    B.make(put(box((0.0, -0.0040, -0.0010), (0.016, 0.0040, 0.0010), 0.0005), g), 'CHROME')
    B.make(put(box((0.012, -0.0120, -0.0050), (0.046, 0.0120, 0.0050), 0.0040), g), 'PLASTIC')


def floor(B):
    def height(x, z):
        wall = 0.0 if z > -0.62 else (-(z + 0.62)) ** 0.85 * 1.9
        sill = 0.06 * np.clip((abs(x) - 0.55) / 0.05, 0, 1) ** 2
        return min(0.372 + wall + sill, 0.94)

    xs, zs = np.linspace(-0.612, 0.612, 49), np.r_[np.linspace(-0.96, -0.62, 14), np.linspace(-0.58, 0.60, 24)]
    B.make(sheet([[(x, height(x, z), z) for x in xs] for z in zs], (0, 3, 0.2)), 'CARPET', angle=60)
    B.make(sheet([[(x, y, z) for x in np.linspace(-0.62, 0.62, 25)] for y, z in ((0.372, 0.600), (0.500, 0.640), (0.640, 0.690), (0.665, 0.720))], (0, 0.8, -1)), 'CARPET')
    for s in (-1, 1):
        a, b = sorted((s * 0.080, s * 0.540))
        B.make(box((a, 0.374, -0.540), (b, 0.387, 0.020), 0.005), 'CARPET')
        sign(B, frame((s * 0.300, 0.3875, -0.050), (1, 0, 0), (0, 0, -1)), 0, 0, 0.120, 0.034, 'smart', lift=0.0006)
        a, b = sorted((s * 0.560, s * 0.665))
        B.make(box((a, 0.360, -0.52), (b, 0.392, 0.56), 0.010), 'PLASTIC')
        B.make(box((min(s * 0.575, s * 0.650), 0.3915, -0.30), (max(s * 0.575, s * 0.650), 0.3945, 0.30), 0.001), 'ALU')
        sign(B, frame((s * 0.6125, 0.3948, 0.0), (0, 0, -s), (s, 0, 0)), 0, 0, 0.170, 0.036, 'smart', lift=0.0002)
        # kick panel
        B.make(sheet([[(s * 0.612, y, z) for z in np.linspace(-0.95, -0.50, 8)] for y in np.linspace(0.38, 0.95, 8)], (0, 0.7, -0.4)), 'CARPET')
    for x, w, h, y, z in ((-0.360, 0.062, 0.062, 0.560, -0.560), (-0.235, 0.050, 0.150, 0.500, -0.575)):
        g = frame((x, y, z), (1, 0, 0), (0, 0.80, -0.60))
        B.make(put(box((-w / 2, -h / 2, -0.008), (w / 2, h / 2, 0.004), 0.003), g), 'ALU')
        for k in range(int(h / 0.014)):
            q = -h / 2 + 0.010 + k * 0.014
            B.make(put(box((-w * 0.38, q - 0.0028, 0.003), (w * 0.38, q + 0.0028, 0.0062), 0.0012), g), 'RUBBER')
        B.make(out(tube([np.array([x, y, z]) + [0, 0.02, -0.01], (x, y + 0.13, z - 0.11), (x, y + 0.22, z - 0.13)], 0.0065, 10)), 'PLASTIC')
    g = frame((-0.500, 0.480, -0.600), (1, 0, 0), (0, 0.72, -0.69))
    B.make(put(box((-0.034, -0.105, -0.010), (0.034, 0.090, 0.004), 0.004), g), 'ALU')
    for k in range(9):
        B.make(put(box((-0.025, -0.0905 + k * 0.0195, 0.003), (0.025, -0.0825 + k * 0.0195, 0.0068), 0.0015), g), 'RUBBER')


def door(B, s):
    part = 'door_l' if s < 0 else 'door_r'

    def section(z):
        k = np.clip((z + 0.56) / 1.20, 0, 1)
        o = 0.612 + 0.010 * np.sin(k * np.pi)
        sill = 0.978 + 0.052 * k  # the window line rises
        arm = np.clip((z + 0.34) / 0.14, 0, 1) * np.clip((0.44 - z) / 0.12, 0, 1)
        low = 0.355 + 0.20 * np.clip((z - 0.18) / 0.44, 0, 1) ** 1.7  # the door runs up in front of the rear wheel
        ys = lambda t: low + (sill - low) * t
        return spline([(o + 0.026, ys(1.0)), (o + 0.004, ys(1.0) + 0.004), (o - 0.014, ys(0.980)), (o - 0.020, ys(0.930)), (o - 0.010, ys(0.860)), (o - 0.004, ys(0.780)), (o - 0.008 - 0.030 * arm, ys(0.735)), (o - 0.010 - 0.062 * arm, ys(0.705)), (o - 0.010 - 0.058 * arm, ys(0.665)), (o - 0.004 - 0.014 * arm, ys(0.620)),
                       (o, ys(0.540)), (o - 0.004, ys(0.440)), (o - 0.026, ys(0.390)), (o - 0.034, ys(0.270)), (o - 0.024, ys(0.120)), (o + 0.004, ys(0.0))], 64), sill, low

    zs = np.linspace(-0.545, 0.635, 44)
    secs = [section(z) for z in zs]
    t = sheet(np.array([[(s * p[0], p[1], z) for p in q[0]] for z, q in zip(zs, secs)]), (0, 0.7, 0))
    c = t.mean(1)
    rel = (c[:, 1] - np.interp(c[:, 2], zs, [q[2] for q in secs])) / (np.interp(c[:, 2], zs, [q[1] for q in secs]) - np.interp(c[:, 2], zs, [q[2] for q in secs]))
    cloth = (rel > 0.42) & (rel < 0.86) & ((rel > 0.745) | (rel < 0.60)) & (c[:, 2] > -0.46) & (c[:, 2] < 0.54)
    B.add(t, bc.smooth_normals(t, 50), np.where(cloth, bc.MAT['SEAT'], bc.MAT['TRIM']), B.number(part), True)
    for i, d in ((0, -0.008), (-1, 0.008)):
        q = secs[i][0]
        B.make(sheet([[(s * p[0], p[1], zs[i]) for p in q], [(s * 0.655, p[1], zs[i] + d) for p in q]], (0, 0.7, 3 * np.sign(d))), 'PLASTIC', part)

    def at(r_, z):
        q, sill, low = section(z)
        y = low + (sill - low) * r_
        return np.interp(y, q[::-1, 1], q[::-1, 0]), y

    for r_ in (0.86, 0.42):
        line = np.array([(s * (at(r_, z)[0] - 0.0005), at(r_, z)[1], z) for z in np.linspace(-0.50, 0.58, 40)])
        B.make(out(tube(line, 0.0012, 6)), 'RUBBER', part)
    # opener, grip
    x, y = at(0.900, -0.30)
    side = lambda q: (np.stack([[0, 0, s * 1.0], [0, 1.0, 0], [-s * 1.0, 0, 0]]), np.array(q, float))
    g = side([s * (x + 0.001), y, -0.300])
    B.make(put(box((-0.058, -0.019, -0.010), (0.058, 0.019, 0.0030), 0.0040), g), 'GLOSS', part)
    B.make(put(box((-0.036, -0.0085, 0.0030), (0.028, 0.0085, 0.0120), 0.0040), g), 'CHROME', part)
    ga, gb = at(0.72, -0.22), at(0.72, 0.10)
    line = spline([(s * (ga[0] + 0.004), ga[1] + 0.010, -0.24), (s * (ga[0] - 0.030), ga[1] + 0.034, -0.20), (s * (gb[0] - 0.032), gb[1] + 0.036, -0.05), (s * (gb[0] - 0.030), gb[1] + 0.034, 0.08), (s * (gb[0] + 0.004), gb[1] + 0.010, 0.12)], 26)
    B.make(out(tube(line, 0.0105, 14)), 'ALU', part, angle=60)
    # loudspeaker as from the factory
    x, y = at(0.270, -0.235)
    g = side([s * (x - 0.004), y, -0.235])
    B.make(put(turned([(0.004, -0.010), (0.074, -0.012), (0.072, 0.004), (0.065, 0.008), (0.002, 0.010)], 40), g), 'PLASTIC', part)
    sign(B, g, 0, 0, 0.130, 0.130, 'grille', part, 0.0122)
    # window switch
    x, y = at(0.715, -0.30)
    g = frame((s * (x - 0.004), y + 0.004, -0.285), (1, 0, 0), (0, 0.10, -1))
    key(B, g, 0, 0, 0.026, 0.040, 'window', 'TRIM', part, 0.001, 0.0040, 0.36, 0.52)
    for z0, z1 in ((-0.575, -0.550), (0.640, 0.662)):  # its metal that is seen when it stands open
        q, sill, low = section(np.clip(z0, -0.545, 0.635))
        a, b = sorted((s * 0.632, s * (0.656 if z0 < 0 else 0.664)))
        B.make(box((a, low + 0.05 if z0 < 0 else 0.830, z0), (b, sill - 0.05, z1), 0.006), 'SHELL', part, cabin=False)


def above(B):
    f = frame((0.0, 1.372, -0.235), (1, 0, 0.10), (0, 1, 0.12))
    a = np.linspace(0, 2 * np.pi, 56, endpoint=False)
    oval = lambda k, z: [(0.112 * k * np.sign(np.cos(t)) * abs(np.cos(t)) ** 0.8, 0.034 * k * np.sign(np.sin(t)) * abs(np.sin(t)) ** 0.8, z) for t in a]
    B.make(put(out(bc.extrude([oval(0.55, -0.034), oval(0.86, -0.026), oval(1.0, -0.010), oval(1.0, -0.001), oval(0.955, 0.0)])), f), 'TRIM', angle=50)
    t, uv = [], []
    ring = np.array(oval(0.945, 0.0006))
    for i in range(56):
        t.append([(0, 0, 0.0006), ring[i], ring[(i + 1) % 56]])
    B.make(put(np.array(t), f), 'MIRROR')
    B.make(out(tube([(0, 1.386, -0.262), (0, 1.425, -0.290), (0, 1.452, -0.262)], [0.010, 0.009, 0.014], 14)), 'TRIM')
    for s in (-1, 1):
        g = frame((s * 0.290, 1.455, -0.140), (1, 0, 0), (0, 0.40, -0.92))
        B.make(put(box((-0.150, -0.066, -0.005), (0.150, 0.066, 0.007), 0.005), g), 'CLOTH')
    B.make(box((-0.060, 1.478, -0.115), (0.060, 1.500, -0.060), 0.007), 'TRIM')
    B.make(box((-0.040, 1.4755, -0.105), (0.040, 1.4800, -0.070), 0.002), 'AMBIENT')


# ---------------------------------------------------------------- front box, engine, boot
def front(B, line):
    """What lies behind the panel at the front: cooler, tanks, fuses. line: z of the panel for an x."""
    k = cab.kit(B, box, turned)
    make, up, mark, hose, wire, tank = k.make, k.up, k.mark, k.hose, k.wire, k.tank
    make(sheet([[(x, y, -0.985 - 0.10 * (y < 0.42) + 0.9 * max(abs(x) - 0.31, 0)) for x in np.linspace(-0.60, 0.60, 41)] for y in np.linspace(0.36, 0.96, 16)], (0, 0.7, -3)), 'PLASTIC', 60)
    make(sheet([[(x, 0.470, z) for x in np.linspace(-0.400, 0.400, 21)] for z in np.linspace(-1.180, -0.980, 8)], (0, 3, -1.1)), 'PLASTIC')
    tank((-0.250, 0.500, -1.130), (-0.060, 0.740, -1.010))
    lid = up(-0.155, 0.740, -1.070)
    make(put(turned([(0.026, -0.004), (0.026, 0.004), (0.024, 0.016), (0.001, 0.018)], 32), lid), 'PIPING')
    mark(lid, 0.026, 0.026, 'drop', lift=0.0183)
    tank((0.060, 0.560, -1.110), (0.180, 0.700, -1.010))
    lid = up(0.120, 0.700, -1.060)
    make(put(turned([(0.025, -0.003), (0.025, 0.012), (0.022, 0.016), (0.001, 0.016)], 30), lid), 'PLASTIC')
    mark(lid, 0.030, 0.010, 'DOT 4', lift=0.0163)
    make(box((0.230, 0.500, -1.120), (0.340, 0.660, -1.000), 0.012), 'PLASTIC')
    make(box((0.226, 0.655, -1.124), (0.344, 0.668, -0.996), 0.004), 'PLASTIC')
    mark(up(0.285, 0.6684, -1.060), 0.096, 0.026, 'FUSES')
    hose([(-0.290, 0.520, -1.05), (-0.330, 0.600, -1.03), (-0.335, 0.720, -1.01), (-0.310, 0.820, -1.00)], 0.0140, 20)
    hose([(0.360, 0.520, -1.05), (0.375, 0.600, -1.01), (0.360, 0.760, -0.99)], 0.0140, 20)
    wire([(-0.33, 0.86, -1.000), (-0.20, 0.880, -1.02), (0.10, 0.872, -1.02), (0.33, 0.85, -1.000)], 0.0085)
    make(box((-0.30, 0.890, -1.055), (0.30, 0.905, -1.020), 0.004), 'SHELL')
    make(out(tube([(-0.018, 0.905, -1.040), (-0.018, 0.920, -1.040), (0.018, 0.920, -1.040), (0.018, 0.905, -1.040)], 0.0040, 10)), 'CHROME', 60)


def engine(B):
    """Three cylinders lying across, leaned to the back: valve cover, intake, turbocharger, cooler with its fan, exhaust box."""
    k_ = cab.kit(B, box, turned)
    make, mark, bolt, hose, wire = k_.make, k_.mark, k_.bolt, k_.hose, k_.wire
    up = lambda x, y, z: frame((x, y, z), (1, 0, 0), (0, 0, -1))  # read from behind the car
    make(box((-0.260, 0.270, 0.740), (0.150, 0.470, 0.960), 0.016), 'ALU')
    for i in range(9):
        make(box((-0.240 + i * 0.044, 0.290, 0.955), (-0.234 + i * 0.044, 0.450, 0.968), 0.002), 'ALU')
    make(box((-0.250, 0.468, 0.770), (0.140, 0.548, 0.935), 0.018), 'PLASTIC')
    make(box((-0.225, 0.546, 0.795), (0.115, 0.560, 0.910), 0.006), 'PLASTIC')
    mark(up(-0.055, 0.5602, 0.852), 0.220, 0.058, 'TURBO3')
    for x in (-0.205, -0.055, 0.095):
        make(box((x - 0.018, 0.546, 0.905), (x + 0.018, 0.572, 0.935), 0.004), 'RUBBER')
        wire([(x, 0.566, 0.925), (x + 0.02, 0.590, 0.960), (x + 0.05, 0.570, 1.000)], 0.0036)
    for x in np.linspace(-0.235, 0.125, 5):
        bolt((x, 0.548, 0.782), (0, 1, 0), 0.0045, 0.005)
    cap = up(0.080, 0.560, 0.815)
    make(put(turned([(0.024, -0.004), (0.024, 0.006), (0.022, 0.016), (0.001, 0.018)], 32), cap), 'PIPING')
    mark(cap, 0.028, 0.014, 'OIL', lift=0.0183)
    # turbocharger, pipe to the cooler, cooler with its fan on the right
    scroll(make, np.array([-0.330, 0.420, 1.000]), 0.050, 'EXHAUST')
    scroll(make, np.array([-0.330, 0.420, 0.905]), 0.052, 'ALU')
    make(out(tube([(-0.330, 0.420, 0.915), (-0.330, 0.420, 0.995)], 0.026, 24)), 'ALU')
    hose([(-0.330, 0.480, 0.900), (-0.300, 0.560, 0.880), (-0.100, 0.590, 0.985), (0.160, 0.570, 0.990), (0.270, 0.545, 0.930)], 0.0210, 40, (0.05, 0.95))
    make(box((0.220, 0.330, 0.800), (0.260, 0.560, 1.010), 0.008), 'ALU')
    for i in range(18):
        make(box((0.258, 0.340 + i * 0.0120, 0.810), (0.264, 0.3435 + i * 0.0120, 1.000), 0.0), 'ALU')
    hose([(0.240, 0.350, 0.800), (0.180, 0.420, 0.720), (0.0, 0.500, 0.715), (-0.160, 0.500, 0.750)], 0.0200, 30, (0.06, 0.94))
    for i, x in enumerate((-0.180, -0.055, 0.070)):
        make(out(tube(spline([(x, 0.500, 0.780), (x, 0.520, 0.740), (x, 0.505, 0.712)], 12), 0.0150, 18)), 'ALU', 60)
    make(out(tube([(-0.240, 0.500, 0.700), (0.130, 0.500, 0.700)], 0.0260, 22)), 'ALU')
    make(box((0.300, 0.430, 0.760), (0.480, 0.560, 0.960), 0.014), 'PLASTIC')  # air filter
    mark(up(0.390, 0.5602, 0.860), 0.120, 0.040, 'smart')
    make(box((-0.540, 0.420, 0.740), (-0.400, 0.560, 0.900), 0.010), 'PLASTIC')
    make(box((-0.300, 0.230, 1.020), (0.300, 0.330, 1.120), 0.030), 'EXHAUST')


def boot(B, high=0.660):
    """Luggage space behind the seats, the cover of the engine in its floor (opens with the hood), lining of the flap."""
    k = cab.kit(B, box, turned)
    make = lambda t, m, angle=35, part='body': k.make(t, m, angle, part) if m == 'RED' else B.make(t, m, part, cabin=False, angle=angle)
    z0, z1, w = 0.700, 1.165, 0.560
    for x0, x1, a, b in ((-w - 0.06, w + 0.06, z0, 0.745), (-w - 0.06, w + 0.06, 1.055, z1), (-w - 0.06, -0.500, 0.745, 1.055), (0.500, w + 0.06, 0.745, 1.055)):  # frame of the floor
        make(box((x0, high - 0.018, a), (x1, high, b)), 'CARPET')
    make(box((-0.496, high - 0.012, 0.748), (0.496, high + 0.006, 1.052), 0.006), 'CARPET', part='hood_2')
    make(box((-0.490, high - 0.022, 0.754), (0.490, high - 0.012, 1.046), 0.002), 'ALU', part='hood_2')
    make(box((-0.045, high + 0.004, 1.010), (0.045, high + 0.009, 1.034), 0.002), 'PLASTIC', part='hood_2')
    sign(B, frame((0, high + 0.0063, 0.900), (1, 0, 0), (0, 0, -1)), 0, 0, 0.180, 0.050, 'smart', 'hood_2', lift=0.0006, cabin=False)
    for s in (-1, 1):  # walls of the engine room and sides of the luggage space
        a, b = sorted((s * 0.500, s * 0.512))
        make(box((a, 0.300, 0.745), (b, high - 0.01, 1.055)), 'PLASTIC')
        rows = []
        for z in np.linspace(z0, z1 - 0.02, 16):
            q = (z - z0) / (z1 - z0)
            rows.append([(s * x, y, z) for x, y in spline([(0.555 - 0.02 * q, high), (0.590 - 0.03 * q, high + 0.05), (0.606 - 0.045 * q, 0.860), (0.606 - 0.060 * q, 1.060), (0.612 - 0.075 * q, 1.100)], 18)])
        make(sheet(rows, (0, 0.9, 0.9)), 'CARPET', 60)
        make(out(tube(spline([(s * 0.560, 1.420, 1.020), (s * 0.545, 1.250, 1.080), (s * 0.540, 1.120, 1.120)], 12), 0.0065, 10)), 'PLASTIC')  # gas spring
    for z in (0.740, 1.060):
        make(box((-0.512, 0.300, z - 0.004), (0.512, high - 0.01, z + 0.004)), 'PLASTIC')
    make(sheet([[(x, 0.262, z) for x in np.linspace(-0.55, 0.55, 9)] for z in np.linspace(0.70, 1.14, 7)], (0, 1, 0.9)), 'PLASTIC')
    make(box((-0.500, high, 1.100), (-0.330, high + 0.090, 1.150), 0.012), 'RED', part='boot_0')  # goes when loudspeakers come
    make(box((-0.045, high + 0.002, 1.120), (0.045, high + 0.030, 1.150), 0.006), 'PLASTIC')
