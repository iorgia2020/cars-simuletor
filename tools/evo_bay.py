"""Engine bay and boot of the Mitsubishi Lancer Evolution IX: the 4G63 with its red cover stands across the car, the turbocharger in front, the
intake towards the cabin. Metres, x to the right, y up, z backwards. The driver sits on the left."""
import numpy as np
import shapely

import build_car as bc
import build_e46 as e46
import e46_cabin as cab

box, turned = e46.box, e46.turned
sheet, spline, tube, frame, put, out, sign, scroll = cab.sheet, cab.spline, cab.tube, cab.frame, cab.put, cab.out, cab.sign, cab.scroll
Z = -1.470  # middle of the engine


def engine(B, hood):
    """hood: height of its underside at a place (x, z)."""
    k_ = cab.kit(B, box, turned)
    make, up, mark, bolt, hose, wire, corrugated, rounded, tank = k_.make, k_.up, k_.mark, k_.bolt, k_.hose, k_.wire, k_.corrugated, k_.rounded, k_.tank
    front = lambda x, y, z: (np.array([[-1.0, 0, 0], [0, 1.0, 0], [0, 0, -1.0]]), np.array([x, y, z], float))
    right = lambda x, y, z: (np.array([[0, 0, -1.0], [0, 1.0, 0], [1.0, 0, 0]]), np.array([x, y, z], float))  # looks to the right side of the car
    cylinder = [-0.135 + k * 0.0935 for k in range(4)]

    # ---- block of iron, head, sump, gearbox on the left
    make(box((-0.215, 0.300, Z - 0.125), (0.235, 0.560, Z + 0.125), 0.014), 'PLASTIC')
    make(box((-0.225, 0.230, Z - 0.110), (0.225, 0.302, Z + 0.110), 0.020), 'ALU')
    make(box((-0.222, 0.556, Z - 0.138), (0.242, 0.690, Z + 0.138), 0.010), 'ALU')
    make(box((-0.224, 0.552, Z - 0.140), (0.244, 0.558, Z + 0.140), 0.001), 'RUBBER')
    for k in range(7):
        x = -0.180 + k * 0.060
        for s in (-1, 1):
            make(box((x - 0.0035, 0.325, Z + s * 0.127 - 0.006), (x + 0.0035, 0.540, Z + s * 0.127 + 0.006), 0.002), 'PLASTIC')
    make(rounded([(0, 0, 0.115, 0.120, 0, 0.7), (0, 0, 0.130, 0.140, 0.04, 0.6), (0, 0, 0.120, 0.120, 0.09, 0.6), (0, 0, 0.100, 0.095, 0.15, 0.7), (0, 0, 0.080, 0.080, 0.185, 0.8)], 'ALU') @ np.array([[0, 0, 1.0], [0, 1.0, 0], [-1.0, 0, 0]]) + [-0.222, 0.400, Z], 'ALU', 45)
    for k in range(6):
        t = k * np.pi / 3
        bolt((-0.232, 0.400 + 0.118 * np.sin(t), Z + 0.108 * np.cos(t)), (-1, 0, 0), 0.006, 0.009)

    # ---- the red cover: one piece over both camshafts, a black valley with the coils between
    a = np.linspace(0, np.pi, 41)
    xs = [(-0.226 + d, k) for k, d in ((0.88, 0.0), (0.96, 0.006), (1.0, 0.018))] + [(x, 1.0) for x in np.linspace(-0.18, 0.20, 6)] + [(0.246 - d, k) for k, d in ((1.0, 0.018), (0.96, 0.006), (0.88, 0.0))]
    for s in (-1, 1):
        z0, rings = Z + s * 0.082, []
        for x, k in xs:
            c, q = np.cos(a), np.sin(a)
            z, y = z0 + 0.0560 * k * np.sign(c) * np.abs(c) ** 0.40, 0.690 + 0.092 * k * np.abs(q) ** 0.46
            rings.append(np.concatenate([np.stack([np.full(41, x), y, z], 1), [[x, 0.686, z0 - 0.0560 * k], [x, 0.686, z0 + 0.0560 * k]]]))
        make(out(bc.extrude(rings)), 'RED', 45)
        for k in range(6):
            bolt((-0.205 + k * 0.086, 0.692, Z + s * 0.143), (0, 1, 0), 0.0044, 0.006)
    make(box((-0.230, 0.684, Z - 0.146), (0.250, 0.696, Z + 0.146), 0.004), 'RED')
    make(box((-0.215, 0.690, Z - 0.030), (0.236, 0.752, Z + 0.030), 0.006), 'RED')
    make(box((-0.200, 0.7505, Z - 0.0250), (0.222, 0.7620, Z + 0.0250), 0.004), 'PLASTIC')  # plate over the coils
    for x in (-0.188, 0.010, 0.210):
        bolt((x, 0.762, Z), (0, 1, 0), 0.0040, 0.0035)
    for s in (-1, 1):  # ribs along the cover
        for d in (-0.024, 0.0, 0.024):
            make(out(tube([(x, 0.7815 - abs(d) * 0.16, Z + s * 0.082 + d) for x in np.linspace(-0.190, 0.208, 12)], 0.0020, 8)), 'RED', 60)
    mark(up(0.012, 0.7625, Z), 0.190, 0.026, 'DOHC 16V')
    mark((up(0, 0, 0)[0], np.array([0.020, 0.7847, Z - 0.082])), 0.230, 0.026, 'MITSUBISHI')
    cap = up(0.185, 0.779, Z + 0.082)
    make(put(turned([(0.024, -0.010), (0.024, 0.006), (0.0225, 0.008), (0.0225, 0.018), (0.020, 0.021), (0.001, 0.021)], 40), cap), 'PLASTIC')
    mark(cap, 0.028, 0.015, 'OIL', lift=0.0213)
    hose([(-0.190, 0.775, Z + 0.082), (-0.205, 0.808, Z + 0.090), (-0.240, 0.800, Z + 0.130), (-0.250, 0.740, Z + 0.190)], 0.0085, 18, (0.12, 0.92))

    # ---- toothed belt under its cover on the right, pulleys, belt, generator, pump
    shape = np.array([(-0.118, 0.300), (0.118, 0.300), (0.128, 0.520), (0.146, 0.690), (0.146, 0.740), (0.128, 0.778), (0.082, 0.786), (0.030, 0.770), (0, 0.762), (-0.030, 0.770), (-0.082, 0.786), (-0.128, 0.778), (-0.146, 0.740), (-0.146, 0.690), (-0.128, 0.520)])
    grow = lambda k, x: [(x, 0.545 + (y - 0.545) * k, Z + z * k) for z, y in shape]
    make(out(bc.extrude([grow(1.0, 0.248), grow(1.0, 0.292), grow(0.985, 0.299), grow(0.93, 0.303)])), 'PLASTIC', 30)
    for z, y in ((-0.110, 0.330), (0.110, 0.330), (-0.130, 0.700), (0.130, 0.700), (0, 0.750), (-0.118, 0.520), (0.118, 0.520)):
        bolt((0.299, y, Z + z), (1, 0, 0), 0.0048, 0.007)
    mark(right(0.3040, 0.640, Z), 0.120, 0.034, 'MIVEC', lift=0.0003)
    wheels = [(0.000, 0.365, 0.070, 'RUBBER'), (0.020, 0.505, 0.052, 'ALU'), (-0.155, 0.600, 0.032, 'ALU'), (0.140, 0.620, 0.046, 'PLASTIC')]
    on = lambda t, x, y, z: t @ right(0, 0, 0)[0] + np.array([x, y, z])
    for z, y, rad, mat in wheels:
        groove = [(0.010, 0.000)] + [(rad - 0.002 * (k % 2), 0.002 + 0.0022 * k) for k in range(11)] + [(rad + 0.003, 0.0265), (rad + 0.003, 0.0285), (rad * 0.86, 0.0285), (rad * 0.80, 0.0200), (rad * 0.40, 0.0200), (rad * 0.36, 0.0290), (0.002, 0.0290)]
        make(on(turned(groove, 48), 0.312, y, Z + z), mat, 30)
        make(out(tube([(0.285, y, Z + z), (0.316, y, Z + z)], rad * 0.42, 24)), 'ALU')
        bolt((0.341, y, Z + z), (1, 0, 0), 0.0075, 0.007)
    loop = np.array(shapely.union_all([shapely.Point(z, y).buffer(rad + 0.0012, 24) for z, y, rad, _ in wheels]).convex_hull.exterior.segmentize(0.01).coords)[:-1]
    way = np.roll(loop, -1, 0) - np.roll(loop, 1, 0)
    n = np.stack([way[:, 1], -way[:, 0]], 1) / np.linalg.norm(way, axis=1)[:, None]
    n *= np.sign((n * (loop - loop.mean(0))).sum())
    ring = lambda d, x: np.c_[np.full(len(loop), x), (loop + n * d)[:, 1], Z + (loop + n * d)[:, 0]]
    g = np.array([ring(0, 0.3150), ring(0.0042, 0.3150), ring(0.0042, 0.3370), ring(0, 0.3370), ring(0, 0.3150)])
    q0, q1, q2, q3 = g[:-1], g[1:], np.roll(g, -1, 1)[1:], np.roll(g, -1, 1)[:-1]
    make(e46.fix(np.concatenate([np.stack([q0, q1, q2], 2).reshape(-1, 3, 3), np.stack([q0, q2, q3], 2).reshape(-1, 3, 3)])), 'RUBBER', 30)
    make(on(turned([(0.02, -0.10), (0.052, -0.10), (0.056, -0.094), (0.056, -0.030), (0.052, -0.024), (0.010, -0.022)], 40), 0.330, 0.600, Z - 0.155), 'ALU')  # generator
    make(on(turned([(0.01, -0.07), (0.048, -0.07), (0.050, -0.03), (0.030, -0.022)], 40), 0.330, 0.620, Z + 0.140), 'ALU')
    lid = up(0.255, 0.720, Z + 0.190)  # oil of the steering
    make(out(tube([(0.255, 0.630, Z + 0.190), (0.255, 0.712, Z + 0.190)], 0.034, 28)), 'LAMP_REVERSE')
    make(put(turned([(0.028, -0.008), (0.028, 0.004), (0.024, 0.010), (0.001, 0.010)], 30), lid), 'PLASTIC')

    # ---- behind: four intake pipes of cast aluminium, the collector, throttle on the left, injectors
    y0, z0 = 0.742, Z + 0.300
    for x in cylinder:
        make(out(tube(spline([(x, 0.628, Z + 0.135), (x, 0.650, Z + 0.185), (x, 0.705, Z + 0.240), (x, y0, z0)], 24), 0.0245, 22)), 'ALU', 60)
        make(box((x - 0.036, 0.600, Z + 0.136), (x + 0.036, 0.656, Z + 0.148), 0.004), 'ALU')
        for s in (-1, 1):
            bolt((x + s * 0.030, 0.628 + s * 0.012, Z + 0.148), (0, 0, 1), 0.0044, 0.006)
        q, w = np.array([x + 0.010, 0.672, Z + 0.160]), np.array([0, 0.90, 0.42])
        make(out(tube([q, q + w * 0.018, q + w * 0.019, q + w * 0.040], [0.0062, 0.0062, 0.0084, 0.0084], 16)), 'PIPING')
        wire([q + w * 0.030 + [0.010, 0, 0], q + w * 0.034 + [0.030, 0.012, 0], q + w * 0.04 + [0.040, 0.006, 0.02]], 0.0020)
    make(out(tube([(-0.170, 0.714, Z + 0.180), (0.190, 0.714, Z + 0.180)], 0.0095, 18)), 'CHROME')  # petrol rail
    make(out(tube([(0.190, 0.714, Z + 0.180), (0.225, 0.714, Z + 0.180)], 0.0150, 18)), 'CHROME')
    turnx = np.array([[0, 0, 1.0], [0, 1.0, 0], [-1.0, 0, 0]])  # local z -> x of the car, mirrored so that it stays closed
    body = [(0, 0, w * 0.050, w * 0.050, z, 0.7) for z, w in [(-0.215, 0.82), (-0.208, 0.95), (-0.195, 1.0), (-0.05, 1.0), (0.08, 1.0), (0.185, 0.98), (0.200, 0.90), (0.206, 0.78)]]
    make(e46.fix(rounded(body, 'ALU')[..., [2, 1, 0]] + [0.006, y0, z0]), 'ALU', 45)
    make(e46.fix(turned([(0.020, 0), (0.040, 0), (0.044, 0.004), (0.044, 0.012), (0.036, 0.014), (0.036, 0.060), (0.041, 0.062), (0.041, 0.070), (0.020, 0.070)], 36)[..., [2, 1, 0]] * [-1, 1, 1] + [-0.205, y0, z0]), 'ALU', 40)  # throttle
    make(box((-0.262, y0 - 0.020, z0 - 0.072), (-0.222, y0 + 0.020, z0 - 0.034), 0.006), 'PLASTIC')
    mark((up(0, 0, 0)[0], np.array([0.010, y0 + 0.0502, z0])), 0.150, 0.020, '4G63')

    # ---- in front: exhaust manifold under a shield, the turbocharger, its pipes
    for x in cylinder:
        make(box((x - 0.036, 0.575, Z - 0.150), (x + 0.036, 0.645, Z - 0.138), 0.004), 'ALU')
        c = np.array([0.010, 0.500, Z - 0.225])
        make(out(tube(spline([(x, 0.610, Z - 0.146), (x, 0.610, Z - 0.185), (x + (c[0] - x) * 0.35, 0.585, Z - 0.215), c + [0, 0.030, 0], c], 26), 0.0195, 20)), 'EXHAUST', 60)
    t0 = np.array([-0.020, 0.455, Z - 0.250])
    turn = lambda t, at: e46.fix((t - at)[..., [2, 1, 0]] + at)  # the shaft of the turbocharger lies across
    scroll(lambda t, m, *a_: make(turn(t, t0 + [0.060, 0, 0]), m), t0 + [0.060, 0, 0], 0.070, 'EXHAUST')
    scroll(lambda t, m, *a_: make(turn(t, t0 - [0.075, 0, 0]), m), t0 - [0.075, 0, 0], 0.074, 'ALU')
    make(out(tube([t0 + [0.040, 0, 0], t0 - [0.060, 0, 0]], 0.032, 26)), 'ALU')
    make(out(tube([t0 + [-0.030, 0.090, -0.040], t0 + [0.030, 0.090, -0.040]], 0.023, 22)), 'CHROME')  # waste gate
    make(out(tube([t0 + [0.030, 0.090, -0.040], t0 + [0.085, 0.050, -0.030]], 0.0030, 8)), 'CHROME')
    rows = []  # shield with ribs
    for x in np.linspace(-0.165, 0.180, 46):
        w = 0.0025 * np.sin(x * 2 * np.pi / 0.040)
        rows.append([(x, y + w, z) for y, z in ((0.660, Z - 0.150), (0.672, Z - 0.185), (0.664, Z - 0.235), (0.630, Z - 0.272), (0.585, Z - 0.284))])
    make(sheet(rows, (0, 1.2, Z - 0.8)), 'ALU', 60)
    for x in (-0.150, 0.010, 0.165):
        bolt((x, 0.675, Z - 0.180), (0, 1, 0), 0.0050, 0.005)
    make(out(tube(spline([t0 + [0.095, -0.010, 0], t0 + [0.150, -0.040, 0.010], t0 + [0.175, -0.120, 0.050], t0 + [0.170, -0.220, 0.140]], 30), 0.032, 24)), 'EXHAUST', 60)
    # the pipe from the cooler up to the throttle, blow-off valve
    pipe = spline([(-0.350, 0.260, -1.900), (-0.350, 0.420, -1.890), (-0.352, 0.560, -1.830), (-0.350, 0.680, -1.670), (-0.345, 0.752, -1.480), (-0.340, 0.765, -1.330), (-0.330, 0.755, z0 - 0.050), (-0.300, y0, z0), (-0.270, y0, z0)], 90)
    make(out(tube(pipe, 0.0320, 28)), 'ALU', 60)
    for i in (30, 58, 84):
        w = (pipe[i + 1] - pipe[i - 1]) / np.linalg.norm(pipe[i + 1] - pipe[i - 1])
        make(out(tube([pipe[i] - w * 0.028, pipe[i] + w * 0.028], 0.0355, 28)), 'RUBBER')
        for d in (-0.019, 0.019):
            make(out(tube([pipe[i] + w * (d - 0.004), pipe[i] + w * (d + 0.004)], 0.0372, 28)), 'CHROME')
    q = np.array([-0.385, 0.765, -1.545])
    make(out(tube([q + [0.045, -0.015, 0], q], 0.016, 20)), 'ALU')
    make(out(tube([q, q + [-0.020, 0.008, 0], q + [-0.021, 0.0084, 0], q + [-0.034, 0.013, 0], q + [-0.050, 0.019, 0], q + [-0.056, 0.022, 0]], [0.017, 0.017, 0.028, 0.030, 0.030, 0.018], 28)), 'ALU')
    wire([q + [-0.055, 0.024, 0], q + [-0.040, 0.060, 0.02], (-0.250, 0.810, Z + 0.10), (-0.120, 0.800, z0 - 0.02), (-0.060, 0.790, z0)], 0.0034)

    # ---- air filter at the front on the left, meter, pipe to the turbocharger; battery behind it
    lo, hi = np.array([-0.625, 0.690, -1.805]), np.array([-0.435, 0.782, -1.625])
    make(box(lo, (hi[0], 0.735, hi[2]), 0.012), 'PLASTIC')
    make(box((lo[0] - 0.004, 0.732, lo[2] - 0.004), (hi[0] + 0.004, 0.741, hi[2] + 0.004), 0.003), 'PLASTIC')
    make(box((lo[0], 0.740, lo[2]), hi, 0.018), 'PLASTIC')
    for k in range(5):
        x = -0.600 + k * 0.035
        make(box((x - 0.004, 0.780, -1.785), (x + 0.004, 0.7855, -1.645), 0.002), 'PLASTIC')
    for x, z in ((-0.58, -1.622), (-0.48, -1.622), (-0.58, -1.808), (-0.48, -1.808)):
        make(box((x - 0.010, 0.718, z - 0.003), (x + 0.010, 0.756, z + 0.003), 0.0012), 'CHROME')
    make(out(tube([(-0.436, 0.745, -1.745), (-0.420, 0.745, -1.745), (-0.419, 0.745, -1.745), (-0.375, 0.745, -1.745), (-0.374, 0.745, -1.745), (-0.355, 0.745, -1.745)], [0.036, 0.036, 0.032, 0.032, 0.037, 0.037], 30)), 'ALU')
    make(box((-0.415, 0.772, -1.763), (-0.379, 0.795, -1.727), 0.004), 'PLASTIC')
    corrugated([(-0.360, 0.745, -1.745), (-0.290, 0.738, -1.765), (-0.215, 0.660, -1.800), (-0.175, 0.540, -1.780), (-0.130, 0.455, Z - 0.250)], 0.037, 20)
    make(box((-0.480, 0.520, -1.625), (-0.395, 0.700, -1.400), 0.010), 'PLASTIC')
    make(box((-0.483, 0.699, -1.628), (-0.392, 0.714, -1.397), 0.006), 'GLOSS')
    mark((np.array([[0, 0, -1.0], [-1.0, 0, 0], [0, 1.0, 0]]), np.array([-0.4375, 0.7145, -1.512])), 0.130, 0.060, 'battery')
    for z, m in ((-1.600, 'RED'), (-1.425, 'PLASTIC')):
        make(out(tube([(-0.455, 0.712, z), (-0.455, 0.732, z)], 0.0090, 18)), 'ALU')
        make(box((-0.472, 0.716, z - 0.014), (-0.438, 0.736, z + 0.014), 0.005), m)
        wire([(-0.462, 0.730, z), (-0.500, 0.752, z + 0.02), (-0.540, 0.740, z + 0.06), (-0.590, 0.700, z + 0.09)], 0.0056, 'RED' if m == 'RED' else 'RUBBER')
    make(out(tube([(-0.437, 0.720, -1.632), (-0.437, 0.720, -1.393)], 0.0035, 10)), 'CHROME')

    # ---- radiator with two fans, hoses, the large cooler behind the bumper, front beam with the lock
    make(box((-0.360, 0.640, -2.000), (0.360, 0.680, -1.950), 0.012), 'PLASTIC')
    make(box((-0.345, 0.270, -1.985), (0.345, 0.645, -1.968), 0.0), 'RUBBER')
    for k in range(36):
        make(box((-0.345, 0.275 + k * 0.0101, -1.9685), (0.345, 0.2775 + k * 0.0101, -1.9640), 0.0), 'ALU')
    for x, rad in ((0.175, 0.150), (-0.165, 0.130)):
        e = np.linspace(0, 2 * np.pi, 56)
        c = np.array([x, 0.460, -1.930])
        g = np.array([[c + [q * np.cos(t), q * np.sin(t), z] for t in e] for q, z in ((rad - 0.004, -0.025), (rad + 0.004, -0.025), (rad + 0.005, 0.0), (rad + 0.004, 0.022), (rad - 0.004, 0.022), (rad - 0.006, 0.0), (rad - 0.004, -0.025))])
        make(sheet(g[2:], c), 'PLASTIC', 60), make(sheet(g[:4], c + [0, 0, 5]), 'PLASTIC', 60)
        make(put(turned([(0.002, -0.012), (0.040, -0.012), (0.044, 0.0), (0.040, 0.030), (0.002, 0.034)], 36), (np.eye(3), c)), 'PLASTIC')
        for k in range(7):
            t0_ = k * 2 * np.pi / 7
            rows_ = [[c + [q * np.cos(t0_ + w * 0.34 + 0.5 * q), q * np.sin(t0_ + w * 0.34 + 0.5 * q), 0.011 * (2 * w - 1)] for w in np.linspace(0, 1, 5)] for q in np.linspace(0.038, rad - 0.012, 7)]
            make(sheet(rows_, c + [0, 0, 1]), 'PLASTIC', 60), make(sheet(rows_, c - [0, 0, 1]), 'PLASTIC', 60)
        for k in range(4):
            t = k * np.pi / 2 + 0.78
            make(out(tube([c + [0.04 * np.cos(t), 0.04 * np.sin(t), 0.026], c + [(rad + 0.01) * np.cos(t), (rad + 0.01) * np.sin(t), 0.016]], 0.0065, 8)), 'PLASTIC')
    hose([(0.300, 0.660, -1.955), (0.300, 0.700, -1.900), (0.280, 0.706, -1.780), (0.262, 0.690, -1.690), (0.232, 0.660, Z - 0.140)], 0.0190, 34, (0.07, 0.93))
    hose([(-0.300, 0.310, -1.955), (-0.270, 0.330, -1.860), (-0.180, 0.350, -1.700), (-0.120, 0.370, Z - 0.13)], 0.0190, 24, (0.08, 0.92))
    lid = up(0.230, 0.680, -1.975)
    make(put(turned([(0.024, -0.004), (0.024, 0.006), (0.020, 0.010), (0.001, 0.011)], 32), lid), 'CHROME')
    mark(lid, 0.030, 0.010, 'HOT!', lift=0.0113)
    make(box((-0.330, 0.300, -2.090), (0.330, 0.520, -2.035), 0.010), 'ALU', part='body') if False else None
    make(box((-0.270, 0.650, -2.030), (0.270, 0.672, -1.985), 0.004), 'PAINT')
    make(box((-0.055, 0.673, -2.050), (0.055, 0.690, -2.010), 0.004), 'ALU')
    make(out(tube([(-0.018, 0.688, -2.030), (-0.018, 0.702, -2.030), (0.018, 0.702, -2.030), (0.018, 0.688, -2.030)], 0.0040, 10)), 'CHROME', 60)
    make(out(tube(spline([(0.380, 0.690, -1.985), (0.250, 0.692, -1.985), (-0.150, 0.692, -1.985), (-0.330, 0.690, -1.980)], 24), 0.0042, 10)), 'CHROME', 60)
    mark(up(-0.200, 0.6805, -1.975), 0.090, 0.024, 'warning', lift=0.0006)

    # ---- tanks on the right, brakes on the left at the fire wall, fuses, plate of the car
    tank((0.430, 0.700, -1.810), (0.570, 0.782, -1.700))
    lid = up(0.500, 0.782, -1.755)
    make(put(turned([(0.026, -0.004), (0.026, 0.004), (0.024, 0.018), (0.001, 0.020)], 32), lid), 'PIPING')
    mark(lid, 0.030, 0.011, 'COOLANT', lift=0.0203)
    c = np.array([-0.350, 0.745, -1.085])
    make(put(turned([(0.010, 0), (0.108, 0), (0.113, 0.008), (0.113, 0.020), (0.102, 0.032), (0.080, 0.056), (0.050, 0.068), (0.004, 0.070)], 56), front(*c)), 'PLASTIC', 30)
    make(out(tube([c + [0, 0, -0.064], c + [0, 0, -0.095], c + [0, 0, -0.096], c + [0, 0, -0.180]], [0.026, 0.026, 0.0190, 0.0170], 24)), 'ALU')
    make(box(c + [-0.032, 0.020, -0.170], c + [0.032, 0.070, -0.080], 0.012), 'LAMP_REVERSE')
    lid = up(c[0], c[1] + 0.070, c[2] - 0.125)
    make(put(turned([(0.024, -0.003), (0.024, 0.012), (0.021, 0.016), (0.001, 0.016)], 30), lid), 'PLASTIC')
    mark(lid, 0.030, 0.010, 'DOT 4', lift=0.0163)
    make(box((0.480, 0.690, -1.660), (0.630, 0.788, -1.575), 0.010), 'PLASTIC')
    make(box((0.476, 0.786, -1.664), (0.634, 0.796, -1.571), 0.004), 'PLASTIC')
    mark(up(0.555, 0.7962, -1.6175), 0.120, 0.034, 'FUSES')
    make(box((0.300, 0.720, -1.170), (0.390, 0.800, -1.090), 0.006), 'ALU')  # block of the brakes
    for k in range(5):
        x = 0.312 + k * 0.016
        make(out(tube([(x, 0.798, -1.130), (x, 0.810, -1.130)], 0.0052, 6)), 'CHROME', 20)
        wire([(x, 0.808, -1.130), (x - 0.02, 0.850 + 0.003 * k, -1.105), (0.0, 0.875 - 0.004 * k, -1.085), (-0.250, 0.850 - 0.004 * k, -1.120), (c[0] + 0.020, 0.750 - 0.003 * k, c[2] - 0.11 - 0.014 * k)], 0.0024, 'CHROME', 40)
    f = front(0.150, 0.820, -1.088)
    make(put(box((-0.052, -0.030, -0.001), (0.052, 0.030, 0.0010), 0.0004), f), 'ALU')
    mark(f, 0.098, 0.056, 'CT9A', lift=0.0013)
    wire([(0.560, 0.780, -1.580), (0.480, 0.820, -1.420), (0.420, 0.860, -1.180), (0.200, 0.900, -1.100), (-0.180, 0.895, -1.100)], 0.0105, n=40)
    wire([(-0.590, 0.700, -1.500), (-0.640, 0.740, -1.60), (-0.690, 0.700, -1.70), (-0.690, 0.640, -1.86)], 0.0080, n=30)

    # ---- inner wings with the towers of the suspension, the brace between them
    for s in (-1, 1):
        c = np.array([s * 0.560, 0.800, -1.270])
        make(put(turned([(0.004, 0.030), (0.050, 0.030), (0.060, 0.026), (0.092, 0.022), (0.106, 0.010), (0.116, -0.020), (0.126, -0.060)], 64), up(*c)), 'PAINT', 40)
        make(put(turned([(0.002, 0.050), (0.018, 0.050), (0.032, 0.044), (0.038, 0.034), (0.038, 0.026)], 40), up(*c)), 'RUBBER', 40)
        for k in range(3):
            t = k * 2.094 + 0.5
            bolt(c + [0.072 * np.cos(t), 0.0350, 0.072 * np.sin(t)], (0, 1, 0), 0.0078, 0.010)
        rows_, low = [], []
        for z in np.linspace(-1.560, -1.010, 40):  # not into the head lamp, that is seen through its glass
            top = min(np.interp(z, [-1.98, -1.7, -1.4, -1.01], [0.655, 0.760, 0.835, 0.885]), hood(0.70, z) - 0.030)
            wheel = np.interp(z, [-1.72, -1.60, -1.45, -1.27, -1.10, -1.00], [0.20, 0.625, 0.735, 0.765, 0.690, 0.565]) + 0.012
            wide = np.interp(z, [-1.72, -1.60, -1.02], [0.640, 0.455, 0.440])
            low.append([(s * wide, 0.205, z), (s * wide, wheel - 0.020, z), (s * (wide + 0.020), wheel, z)])
            rows_.append([(s * (wide + 0.020), wheel, z), (s * 0.640, min(wheel, top - 0.03), z), (s * 0.672, top - 0.030, z), (s * 0.690, top - 0.006, z), (s * 0.712, top, z), (s * 0.735, top + 0.004, z)])
        make(sheet(rows_, (0, 1.6, -1.45)), 'PAINT', 50), make(sheet(low, (0, 1.6, -1.45)), 'PLASTIC', 50)
        rows_ = []  # cover over the head lamp
        for z in np.linspace(-2.050, -1.590, 14):
            a_, b_ = np.interp(z, [-2.06, -1.60], [0.388, 0.402]), np.interp(z, [-2.06, -1.95, -1.80, -1.66], [0.440, 0.610, 0.735, 0.790])
            rows_.append([(s * x, min(0.7285, min(hood(x + e, z + f) for e in (-0.02, 0, 0.02) for f in (-0.02, 0, 0.02)) - 0.012), z) for x in np.linspace(a_, b_, 9)])
        make(sheet(rows_, (0, 1.6, -1.8)), 'PLASTIC')
        plate = [(c[0] + 0.086 * np.cos(t), 0.8315, c[2] + 0.086 * np.sin(t)) for t in np.linspace(0, 2 * np.pi, 40, endpoint=False)]
        make(out(bc.extrude([plate, [(q[0], 0.8355, q[2]) for q in plate]])), 'ALU')
        make(out(tube([(s * 0.505, 0.836, -1.270), (s * 0.475, 0.862, -1.266)], [0.020, 0.0135], 20)), 'ALU', 60)
    brace = spline([(-0.480, 0.858, -1.267), (-0.36, 0.884, -1.262), (-0.15, 0.892, -1.258), (0.15, 0.892, -1.258), (0.36, 0.884, -1.262), (0.480, 0.858, -1.267)], 46)
    make(out(tube(brace, 0.0125, 24)), 'ALU', 60)
    mark((np.array([[-1.0, 0, 0], [0, 0.55, 0.83], [0, 0.83, -0.55]]), np.array([0.0, 0.9025, -1.2650])), 0.090, 0.015, 'EVOLUTION', lift=0.0012)

    # ---- fire wall with its mat, heater hoses, floor
    wall = lambda y: np.interp(y, [0.20, 0.60, 0.86, 0.925], [-1.000, -1.020, -1.062, -1.075])
    rows_ = [[(x, y, wall(y) - 0.008 * abs(np.sin(x * 21)) ** 0.6 * abs(np.sin(y * 21)) ** 0.6) for x in np.linspace(-1, 1, 96) * np.interp(y, [0.58, 0.76], [0.440, 0.700])] for y in np.linspace(0.20, 0.925, 48)]
    make(sheet(rows_, (0, 0.7, -2)), 'CLOTH', 60)
    for x in (0.030, 0.085):
        hose([(x, 0.700, -1.060), (x, 0.725, -1.085), (x + 0.03, 0.720, -1.120), (x + 0.06, 0.660, -1.150)], 0.0095, 18, (0.10,))
    make(sheet([[(x, 0.215, z) for x in np.linspace(-0.62, 0.62, 10)] for z in np.linspace(-2.00, -1.00, 12)], (0, 1, -1.4)), 'PLASTIC')


def boot(B):
    """Carpet, wheel housings, tool box, lock, the tank of the water spray for the cooler."""
    k = cab.kit(B, box, turned)
    make = lambda t, m, angle=35, part='body': k.make(t, m, angle) if m == 'RED' else B.make(t, m, part, cabin=False, angle=angle)
    rows = []
    for z in np.linspace(1.400, 2.060, 40):
        q = np.clip((z - 1.40) / 0.66, 0, 1)
        arch = 0.170 * np.exp(-((z - 1.390) / 0.30) ** 4)
        w = 0.660 - 0.060 * q ** 3
        side = spline([(w + 0.010, 0.930), (w - 0.006, 0.880), (w - 0.012, 0.780), (w - 0.022 - arch * 0.8, 0.705), (w - 0.034 - arch, 0.590), (w - 0.050 - arch, 0.462), (0.3, 0.456)], 30)
        rows.append([(-x, y, z) for x, y in side] + [(0, 0.456, z)] + [(x, y, z) for x, y in side[::-1]])
    make(sheet(rows, (0, 1.6, 1.8)), 'CARPET', 60)
    make(sheet([[(x, y, z) for x in np.linspace(-0.70, 0.70, 25)] for y, z in ((0.450, 1.405), (0.62, 1.400), (0.85, 1.390), (1.055, 1.380))], (0, 0.8, 3)), 'CARPET')
    make(sheet([[(x, 1.060, z) for x in np.linspace(-0.66, 0.66, 12)] for z in np.linspace(1.380, 1.690, 6)], (0, -3, 1.5)), 'PLASTIC')
    make(box((-0.400, 0.456, 1.440), (0.400, 0.470, 2.010), 0.005), 'CARPET')
    f = k.up(0, 0.4705, 1.950)
    make(put(box((-0.055, -0.022, -0.002), (0.055, 0.022, 0.0020), 0.0015), f), 'PLASTIC')
    make(out(tube(spline([(-0.040, 0.473, 1.950), (-0.036, 0.482, 1.950), (0.036, 0.482, 1.950), (0.040, 0.473, 1.950)], 20), 0.0035, 10)), 'CHROME', 60)
    k.tank((0.290, 0.472, 1.830), (0.400, 0.640, 1.980))  # water for the spray on the cooler
    lid = k.up(0.345, 0.640, 1.905)
    make(put(turned([(0.026, -0.004), (0.026, 0.004), (0.024, 0.018), (0.001, 0.020)], 32), lid), 'PIPING')
    make(box((-0.400, 0.470, 1.800), (-0.270, 0.580, 1.990), 0.016), 'CLOTH')
    make(box((-0.380, 0.470, 1.480), (-0.160, 0.538, 1.620), 0.012), 'RED')
    sign(B, k.up(-0.270, 0.5383, 1.550), 0, 0, 0.060, 0.060, 'plus', lift=0.0005, cabin=False)
    make(box((0.080, 0.470, 1.480), (0.360, 0.518, 1.590), 0.014), 'CLOTH')
    make(sheet([[(x, y, z) for x in np.linspace(-0.560, 0.560, 41)] for y, z in ((0.456, 2.040), (0.640, 2.050), (0.690, 2.060), (0.704, 2.074), (0.706, 2.096))], (0, 1.5, 0)), 'PLASTIC', 40)
    make(out(tube(spline([(-0.018, 0.680, 2.058), (-0.018, 0.716, 2.052), (0.018, 0.716, 2.052), (0.018, 0.680, 2.058)], 20), 0.0045, 10)), 'CHROME', 60)
    make(box((-0.055, 0.735, 2.040), (0.055, 0.800, 2.085), 0.010), 'PLASTIC', part='trunk')
    make(box((0.300, 1.040, 1.480), (0.390, 1.052, 1.530), 0.004), 'LAMP_REVERSE')
