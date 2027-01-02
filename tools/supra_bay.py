"""Engine bay and boot of the Toyota Supra A80: the 2JZ-GTE stands along the car, one large collector with six pipes on the left, two turbochargers
on the right. After tools/skyline_bay.py. Metres, x to the right, y up, z backwards. The driver sits on the left."""
import numpy as np
from scipy.ndimage import gaussian_filter, maximum_filter

import build_car as bc
import build_e46 as e46
import e46_cabin as cab
import raytrace

box, turned = e46.box, e46.turned
sheet, spline, tube, frame, put, out, sign, scroll = cab.sheet, cab.spline, cab.tube, cab.frame, cab.put, cab.out, cab.sign, cab.scroll


def engine(B, hood, housing):
    """hood: height of its underside at (x, z). housing: triangles of the wheel housings, the inner wings lie on them."""
    start, signs = len(B.p), len(cab.SIGNS)
    k_ = cab.kit(B, box, turned)
    make, up, mark, bolt, hose, wire, corrugated, rounded, tank = k_.make, k_.up, k_.mark, k_.bolt, k_.hose, k_.wire, k_.corrugated, k_.rounded, k_.tank
    front = lambda x, y, z: (np.array([[-1.0, 0, 0], [0, 1.0, 0], [0, 0, -1.0]]), np.array([x, y, z], float))  # looks to the front of the car
    own = set()  # already in the measures of this car
    cylinder = [-1.500 + k * 0.0965 for k in range(6)]
    along = np.array([[0, 0, -1.0], [-1.0, 0, 0], [0, 1.0, 0]])  # lies on the engine, read from the left side of the car

    # ---- iron block with ribs, head of aluminium, gasket, sump
    make(box((-0.140, 0.290, -1.575), (0.140, 0.560, -0.935), 0.014), 'PLASTIC')
    make(box((-0.150, 0.556, -1.590), (0.150, 0.695, -0.925), 0.010), 'ALU')
    make(box((-0.152, 0.552, -1.585), (0.152, 0.558, -0.930), 0.001), 'RUBBER')
    for k in range(11):
        z = -1.545 + k * 0.058
        for s in (-1, 1):
            make(box((s * 0.142 - 0.006, 0.320, z - 0.0035), (s * 0.142 + 0.006, 0.540, z + 0.0035), 0.002), 'PLASTIC')
    # ---- two red covers over the camshafts, their bolts, between them the black plate over the coils
    a = np.linspace(0, np.pi, 41)
    for s in (-1, 1):
        x0 = s * 0.0880
        ends = [(0.90, 0.0), (0.965, 0.006), (1.0, 0.018)]
        zs = [(-1.606 + d, k) for k, d in ends] + [(z, 1.0) for z in np.linspace(-1.55, -0.98, 7)] + [(-0.916 - d, k) for k, d in ends[::-1]]
        rings = []
        for z, k in zs:
            c, q = np.cos(a), np.sin(a)
            x, y = x0 + 0.0560 * k * np.sign(c) * np.abs(c) ** 0.42, 0.694 + 0.108 * k * np.abs(q) ** 0.50
            rings.append(np.concatenate([np.stack([x, y, np.full(41, z)], 1), [[x0 - 0.0560 * k, 0.690, z], [x0 + 0.0560 * k, 0.690, z]]]))
        make(out(bc.extrude(rings)), 'ALU', 45)
        make(box((x0 - 0.064, 0.690, -1.612), (x0 + 0.064, 0.699, -0.910), 0.003), 'ALU')
        for k in range(7):  # ribs across the cover
            z = -1.535 + k * 0.093
            make(out(tube([(x0 + 0.0565 * np.sign(np.cos(t)) * abs(np.cos(t)) ** 0.42, 0.694 + 0.1090 * np.sin(t) ** 0.50, z) for t in np.linspace(0.10, np.pi - 0.10, 29)], 0.0022, 8)), 'ALU', 60)
        for z in np.linspace(-1.588, -0.934, 8):
            bolt([s * 0.1470, 0.699, z], (0, 1, 0), 0.0044, 0.006)
    make(box((-0.0480, 0.740, -1.595), (0.0480, 0.7940, -0.920), 0.010), 'PLASTIC')
    make(box((-0.0400, 0.7930, -1.560), (0.0400, 0.7990, -0.955), 0.0025), 'GLOSS')
    for k in range(5):
        make(box((-0.0330 + k * 0.0165 - 0.0022, 0.798, -1.545), (-0.0330 + k * 0.0165 + 0.0022, 0.8015, -1.395), 0.001), 'PLASTIC')
    for z in (-1.545, -1.330, -1.180, -0.970):
        for x in (-0.0205, 0.0205):
            bolt([x * 1.7, 0.7985, z], (0, 1, 0), 0.0036, 0.0030)
    f = (along * [[-1], [-1], [1]], np.array([0, 0.7994, -1.170]))
    mark(f, 0.300, 0.058, 'TWIN CAM')
    cap = up(-0.088, 0.797, -1.485)  # oil filler
    make(put(turned([(0.026, -0.010), (0.026, 0.006), (0.0240, 0.008), (0.0240, 0.020), (0.0215, 0.023), (0.001, 0.023)], 40), cap), 'PLASTIC')
    for k in range(12):
        t = k * np.pi / 6
        make(put(box((0.0228, -0.0020, 0.008), (0.0258, 0.0020, 0.020), 0.0008) @ np.array([[np.cos(t), np.sin(t), 0], [-np.sin(t), np.cos(t), 0], [0, 0, 1]]), cap), 'PLASTIC')
    mark(cap, 0.030, 0.016, 'OIL', lift=0.0233)
    for s, z in ((-1, -0.975), (1, -0.975), (1, -1.560)):  # breathers
        hose([(s * 0.088, 0.798, z), (s * 0.090, 0.830, z), (s * 0.120, 0.836, z + 0.02), (s * 0.170, 0.790, z + 0.04)], 0.0085, 18, (0.12, 0.92))

    # ---- cover of the toothed belt, sensor of the camshaft
    shape = np.array([(-0.150, 0.330), (0.150, 0.330), (0.158, 0.560), (0.166, 0.690), (0.156, 0.760), (0.125, 0.795), (0.070, 0.800), (0.028, 0.782), (0, 0.776), (-0.028, 0.782), (-0.070, 0.800), (-0.125, 0.795), (-0.156, 0.760), (-0.166, 0.690), (-0.158, 0.560)])
    grow = lambda k, z: [(x * k, 0.565 + (y - 0.565) * k, z) for x, y in shape]
    make(out(bc.extrude([grow(1.0, -1.596), grow(1.0, -1.650), grow(0.985, -1.657), grow(0.93, -1.661)])), 'PLASTIC', 30)
    for s in (-1, 1):
        make(put(turned([(0.004, 0.012), (0.046, 0.012), (0.050, 0.008), (0.052, 0.0), (0.054, -0.006)], 48), front(s * 0.086, 0.712, -1.660)), 'PLASTIC')
        for x, y in ((0.146, 0.360), (0.150, 0.560), (0.140, 0.770), (0.040, 0.772)):
            bolt((s * x, y, -1.655), (0, 0, -1), 0.0048, 0.008)
    mark((front(0, 0.640, -1.6612)[0], np.array([0, 0.640, -1.6613])), 0.120, 0.052, 'TWIN CAM')
    make(out(tube([(0.086, 0.712, -1.660), (0.086, 0.712, -1.690), (0.086, 0.712, -1.691), (0.086, 0.712, -1.722), (0.086, 0.712, -1.727)], [0.030, 0.030, 0.034, 0.034, 0.028], 32)), 'ALU')
    make(box((0.108, 0.722, -1.722), (0.136, 0.748, -1.696), 0.004), 'RUBBER')
    wire([(0.134, 0.735, -1.709), (0.165, 0.760, -1.690), (0.170, 0.790, -1.600), (0.166, 0.770, -1.450)], 0.0036)

    # ---- left side: six throttles, their shaft, injectors, the collector of cast aluminium
    x0, y0 = -0.345, 0.728
    for k, z in enumerate(cylinder):
        a0 = np.array([-0.150, 0.628, z])
        way = np.array([-0.93, 0.36, 0.0]) / np.hypot(0.93, 0.36)
        make(box((-0.172, 0.596, z - 0.040), (-0.150, 0.662, z + 0.040), 0.005), 'ALU')
        line = spline([a0, a0 + way * 0.035, a0 + way * 0.080 + [0, 0.010, 0], (x0 + 0.050, y0 + 0.004, z), (x0 + 0.020, y0, z)], 22)
        make(out(tube(line, np.linspace(0.0245, 0.0290, len(line)), 30)), 'ALU', 60)
        for s in (-1, 1):
            bolt((-0.172, 0.630, z + s * 0.034), (-1, 0, 0), 0.0044, 0.006)
        q = np.array([-0.158, 0.676, z + 0.022])
        w = np.array([-0.42, 0.90, 0])
        make(out(tube([q, q + w * 0.018, q + w * 0.019, q + w * 0.040], [0.0062, 0.0062, 0.0084, 0.0084], 16)), 'PIPING')
        make(box(q + w * 0.028 + [-0.020, -0.006, -0.007], q + w * 0.028 + [-0.006, 0.007, 0.007], 0.002), 'RUBBER')
        wire([q + w * 0.028 + [-0.018, 0, 0], q + w * 0.03 + [-0.030, 0.010, -0.012], q + w * 0.034 + [-0.024, 0.014, -0.032]], 0.0020)
        make(rounded([(x0 + 0.0635, y0 - 0.020, 0.0345, 0.034, z - 0.030, 0.6), (x0 + 0.0635, y0 - 0.020, 0.0365, 0.036, z, 0.6), (x0 + 0.0635, y0 - 0.020, 0.0345, 0.034, z + 0.030, 0.6)], 'ALU'), 'ALU', 45)
    make(out(tube([(-0.216, 0.632, -1.560), (-0.216, 0.632, -0.955)], 0.0046, 12)), 'CHROME')
    for z in cylinder:
        make(box((-0.226, 0.612, z + 0.034), (-0.206, 0.640, z + 0.040), 0.002), 'CHROME')
    rail = [np.array([-0.158, 0.676, z]) + np.array([-0.42, 0.90, 0]) * 0.045 for z in (-1.535, -0.950)]
    make(out(tube(rail, 0.0090, 18)), 'CHROME')
    for q in rail:
        make(out(tube([q - [0, 0, 0.004], q + [0, 0, 0.004]], 0.0120, 6)), 'CHROME', 20)
    body = [(x0, y0, w * 0.062, w * 0.056, z, 0.55) for z, w in [(-1.590, 0.80), (-1.584, 0.92), (-1.570, 1.0)] + [(z, 1.0) for z in np.linspace(-1.55, -0.96, 5)] + [(-0.940, 1.0), (-0.927, 0.92), (-0.921, 0.80)]]
    make(rounded(body, 'ALU'), 'ALU', 45)
    make(box((x0 - 0.0640, y0 - 0.0040, -1.586), (x0 + 0.0640, y0 + 0.0040, -0.926), 0.002), 'ALU')  # flange between the halves
    for k in range(8):
        for s in (-1, 1):
            bolt((x0 + s * 0.0600, y0 + 0.004, -1.560 + k * 0.0870), (0, 1, 0), 0.0036, 0.004)
    for k in range(5):
        make(rounded([(x0, y0, 0.0625, 0.0565, z - 0.003, 0.55), (x0, y0, 0.0640, 0.0580, z, 0.55), (x0, y0, 0.0625, 0.0565, z + 0.003, 0.55)], 'ALU'), 'ALU', 45) if (z := -1.530 + k * 0.136) not in (-1.394, -1.122) else None
    mark((np.stack([[0, 0, -1.0], [-1.0, 0, 0], [0, 1.0, 0]]), np.array([x0, y0 + 0.0592, -1.255])), 0.170, 0.030, '2JZ-GTE')
    make(out(tube([(x0, y0, -1.585), (x0, y0, -1.592), (x0, y0, -1.593), (x0, y0, -1.625), (x0, y0, -1.626), (x0, y0, -1.634)], [0.046, 0.046, 0.0385, 0.0385, 0.042, 0.042], 36)), 'ALU', 35)  # throttle
    make(turned([(0.004, 0), (0.030, 0), (0.030, 0.012), (0.026, 0.016), (0.004, 0.016)], 32) @ np.array([[0, 0, 1.0], [0, 1.0, 0], [-1.0, 0, 0]]) + [x0 - 0.036, y0, -1.609], 'PLASTIC')
    # from the cooler up to the collector
    make(out(tube(spline([(-0.480, 0.300, -1.930), (-0.500, 0.470, -1.880), (-0.475, 0.630, -1.830), (-0.400, 0.715, -1.730), (x0, y0, -1.640), (x0, y0, -1.585)], 40), 0.0330, 28)), 'ALU', 60)
    for p0, p1 in (((-0.497, 0.500, -1.872), (-0.493, 0.545, -1.858)), ((-0.352, 0.7265, -1.655), (-0.346, 0.7278, -1.635))):
        make(out(tube([p0, p1], 0.0368, 28)), 'RUBBER'), make(out(tube([np.array(p0) * 0.7 + np.array(p1) * 0.3, np.array(p0) * 0.3 + np.array(p1) * 0.7], 0.0378, 28)), 'CHROME')

    # ---- right side: exhaust manifolds under a ribbed shield, two turbochargers, their pipes
    for k, z in enumerate(cylinder):
        make(box((0.146, 0.578, z - 0.036), (0.158, 0.652, z + 0.036), 0.004), 'ALU')
        for s in (-1, 1):
            bolt((0.158, 0.615 + s * 0.026, z + s * 0.026), (1, 0, 0), 0.0048, 0.007)
        c = np.array([0.270, 0.500, -1.385 if k < 3 else -1.095])
        make(out(tube(spline([(0.154, 0.615, z), (0.200, 0.620, z), (0.240, 0.585, z + (c[2] - z) * 0.35), c + [0, 0.030, 0], c], 26), 0.0205, 20)), 'EXHAUST', 60)
    for z in (-1.385, -1.095):
        make(out(tube([(0.270, 0.505, z), (0.272, 0.470, z), (0.275, 0.430, z + 0.03)], [0.040, 0.044, 0.050], 26)), 'EXHAUST', 60)
        scroll(lambda t, m, *a_: make(t, m), np.array([0.285, 0.440, z + 0.045]), 0.062, 'EXHAUST')
        scroll(lambda t, m, *a_: make(t, m), np.array([0.285, 0.440, z - 0.055]), 0.066, 'ALU')
        make(out(tube([(0.285, 0.440, z - 0.050), (0.285, 0.440, z + 0.040)], 0.030, 24)), 'ALU')
        make(out(tube([(0.330, 0.500, z - 0.02), (0.330, 0.500, z + 0.035)], 0.021, 20)), 'CHROME')  # waste gate
        make(out(tube([(0.330, 0.500, z + 0.035), (0.318, 0.470, z + 0.060)], 0.0030, 8)), 'CHROME')
    rows = []  # the shield
    for z in np.linspace(-1.560, -0.940, 60):
        w = 0.003 * np.sin((z + 1.56) * 2 * np.pi / 0.048)
        rows.append([(x + w * nx, y + w * ny, z) for x, y, nx, ny in ((0.168, 0.664, 0, 1), (0.200, 0.676, 0.1, 1), (0.250, 0.672, 0.3, 0.9), (0.300, 0.645, 0.8, 0.6), (0.326, 0.600, 1, 0.2), (0.332, 0.545, 1, 0))])
    make(sheet(rows, (0.60, 1.1, -1.25)), 'ALU', 60)
    for z in (-1.530, -1.250, -0.970):
        bolt((0.205, 0.678, z), (0, 1, 0), 0.0050, 0.005)
        bolt((0.332, 0.560, z), (1, 0, 0), 0.0050, 0.005)
    # the pipe of both turbochargers forward to the cooler, with the two valves that let the pressure go
    make(out(tube(spline([(0.355, 0.470, -1.140), (0.385, 0.560, -1.200), (0.390, 0.640, -1.330), (0.385, 0.665, -1.500), (0.350, 0.670, -1.660), (0.330, 0.640, -1.800), (0.345, 0.500, -1.930), (0.350, 0.360, -2.020)], 60), 0.0310, 28)), 'ALU', 60)
    make(out(tube(spline([(0.350, 0.440, -1.440), (0.385, 0.520, -1.450), (0.392, 0.610, -1.480), (0.386, 0.660, -1.530)], 24), 0.0260, 24)), 'ALU', 60)
    for k, z in enumerate((-1.575, -1.650)):
        q = np.array([0.372 - 0.012 * k, 0.690, z])
        make(out(tube([q, q + [0, 0.020, 0], q + [0, 0.021, 0], q + [0, 0.036, 0], q + [0, 0.037, 0], q + [0, 0.052, 0], q + [0, 0.056, 0]], [0.017, 0.017, 0.028, 0.030, 0.030, 0.026, 0.018], 28)), 'ALU')
        make(out(tube([q + [0, 0.056, 0], q + [0, 0.066, 0]], 0.0050, 10)), 'CHROME')
        wire([q + [0, 0.064, 0], q + [-0.03, 0.080, 0.01], (0.250, 0.770, z + 0.06), (0.120, 0.820, -1.40), (-0.180, 0.790, -1.30), (-0.330, 0.775, -1.22)], 0.0034)
        hose([q + [0.020, 0.010, 0], q + [0.055, 0.010, 0.005], q + [0.080, -0.030, 0.01]], 0.0150, 14, (0.12, 0.9))

    # ---- air filter at the front on the right, two meters for the air, pipes back to the turbochargers
    lo, hi = np.array([0.420, 0.420, -1.880]), np.array([0.655, 0.672, -1.715])
    make(box(lo, (hi[0], 0.585, hi[2]), 0.018), 'PLASTIC')
    make(box((lo[0] - 0.004, 0.581, lo[2] - 0.004), (hi[0] + 0.004, 0.592, hi[2] + 0.004), 0.003), 'PLASTIC')
    make(box((lo[0], 0.590, lo[2]), hi, 0.022), 'PLASTIC')
    for k in range(5):
        x = 0.450 + k * 0.036
        make(box((x - 0.004, 0.670, -1.862), (x + 0.004, 0.6765, -1.735), 0.002), 'PLASTIC')
    for x, z, dx, dz in ((0.47, -1.713, 0, 1), (0.59, -1.713, 0, 1), (0.418, -1.80, 1, 0)):
        make(box((x - 0.010 * dz - 0.002 * dx, 0.565, z - 0.010 * dx - 0.002 * dz), (x + 0.010 * dz + 0.003 * dx, 0.610, z + 0.010 * dx + 0.003 * dz), 0.0012), 'CHROME')
    for k, x in enumerate((0.475, 0.575)):
        y = 0.625
        make(out(tube([(x, y, -1.720), (x, y, -1.700), (x, y, -1.699), (x, y, -1.645), (x, y, -1.644), (x, y, -1.625)], [0.042, 0.042, 0.038, 0.038, 0.042, 0.042], 30)), 'ALU')
        make(box((x - 0.020, y + 0.030, -1.697), (x + 0.020, y + 0.056, -1.655), 0.004), 'PLASTIC')
        make(box((x - 0.012, y + 0.036, -1.655), (x + 0.012, y + 0.052, -1.636), 0.003), 'RUBBER')
        wire([(x, y + 0.046, -1.640), (x + 0.01, y + 0.060, -1.60), (0.640, 0.710, -1.560)], 0.0040)
        corrugated([(x, y, -1.628), (x - 0.02, y - 0.002, -1.560), (0.455 - 0.01 * k, 0.590 - 0.02 * k, -1.470 + 0.10 * k), (0.400, 0.500, -1.440 + 0.26 * k), (0.352, 0.442, -1.440 + 0.29 * k)], 0.039, 22)

    # ---- pulleys and belts, generator, pumps, fan on its clutch
    wheels = [(0.000, 0.385, 0.078, 'RUBBER'), (0.000, 0.535, 0.062, 'ALU'), (-0.190, 0.470, 0.036, 'ALU'), (0.185, 0.455, 0.056, 'PLASTIC'), (0.110, 0.560, 0.030, 'PLASTIC')]
    for x, y, rad, mat in wheels:
        groove = [(0.010, 0.000)] + [(rad - 0.002 * (k % 2), 0.002 + 0.0022 * k) for k in range(11)] + [(rad + 0.003, 0.0265), (rad + 0.003, 0.0285), (rad * 0.86, 0.0285), (rad * 0.80, 0.0200), (rad * 0.40, 0.0200), (rad * 0.36, 0.0300), (0.006, 0.0310)]
        make(put(turned(groove, 48), front(x, y, -1.672)), mat, 30)
        make(out(tube([(x, y, -1.64), (x, y, -1.675)], rad * 0.42, 24)), 'ALU')
        bolt((x, y, -1.703), (0, 0, -1), 0.0075, 0.007)
    import shapely
    loop = np.array(shapely.union_all([shapely.Point(x, y).buffer(rad + 0.0012, 24) for x, y, rad, _ in wheels]).convex_hull.exterior.segmentize(0.01).coords)[:-1]
    way = np.roll(loop, -1, 0) - np.roll(loop, 1, 0)
    n = np.stack([way[:, 1], -way[:, 0]], 1) / np.linalg.norm(way, axis=1)[:, None]
    n *= np.sign((n * (loop - loop.mean(0))).sum())
    ring = lambda d, z: np.c_[loop + n * d, np.full(len(loop), z)]
    g = np.array([ring(0, -1.6750), ring(0.0042, -1.6750), ring(0.0042, -1.6960), ring(0, -1.6960), ring(0, -1.6750)])
    q0, q1, q2, q3 = g[:-1], g[1:], np.roll(g, -1, 1)[1:], np.roll(g, -1, 1)[:-1]
    t = np.concatenate([np.stack([q0, q1, q2], 2).reshape(-1, 3, 3), np.stack([q0, q2, q3], 2).reshape(-1, 3, 3)])
    middle = np.r_[loop.mean(0), 0]
    k = np.cross(t[:, 1] - t[:, 0], t[:, 2] - t[:, 0])
    if (k * (t.mean(1) * [1, 1, 0] - middle)).sum() < 0:
        t = t[:, ::-1]
    make(t, 'RUBBER', 30)
    make(put(turned([(0.02, 0), (0.055, 0), (0.060, 0.006), (0.060, 0.022), (0.056, 0.024), (0.056, 0.058), (0.060, 0.060), (0.060, 0.076), (0.050, 0.082), (0.01, 0.082)], 40), (np.eye(3), np.array([-0.190, 0.470, -1.660]))), 'ALU', 25)
    for k in range(18):
        t = k * 2 * np.pi / 18
        make(box((-0.0022, 0.050, 0.026), (0.0022, 0.0585, 0.056), 0.0006) @ np.array([[np.cos(t), np.sin(t), 0], [-np.sin(t), np.cos(t), 0], [0, 0, 1]]) + [-0.190, 0.470, -1.660], 'ALU')
    make(out(tube([(0.185, 0.455, -1.650), (0.185, 0.455, -1.540)], 0.054, 28)), 'ALU')  # compressor of the air conditioning
    fan = np.array([0.0, 0.480, -1.915])
    make(out(tube([(0, 0.535, -1.700), (0, 0.535, -1.735), (0, 0.533, -1.736), (0, 0.500, -1.880)], [0.050, 0.050, 0.020, 0.018], 26)), 'ALU')
    k_.fan(fan)
    # ---- radiator, hoses, front beam with the lock
    make(box((-0.330, 0.655, -2.030), (0.330, 0.695, -1.975), 0.012), 'PLASTIC')
    for s in (-1, 1):
        a_, b_ = sorted((s * 0.310, s * 0.355))
        make(box((a_, 0.250, -2.025), (b_, 0.690, -1.980), 0.010), 'PLASTIC')
    make(box((-0.310, 0.250, -2.010), (0.310, 0.660, -1.995), 0.0), 'RUBBER')
    for k in range(40):
        make(box((-0.310, 0.255 + k * 0.0101, -1.9950), (0.310, 0.2575 + k * 0.0101, -1.9905), 0.0), 'ALU')
    hose([(-0.240, 0.672, -1.985), (-0.235, 0.712, -1.930), (-0.200, 0.716, -1.830), (-0.140, 0.690, -1.730), (-0.120, 0.655, -1.650)], 0.0205, 34, (0.07, 0.93))
    hose([(0.280, 0.300, -1.985), (0.250, 0.330, -1.900), (0.170, 0.360, -1.780), (0.090, 0.390, -1.660)], 0.0205, 24, (0.08, 0.92))
    lid = up(0.200, 0.695, -2.002)
    make(put(turned([(0.024, -0.004), (0.024, 0.006), (0.020, 0.010), (0.001, 0.011)], 32), lid), 'CHROME')
    mark(lid, 0.030, 0.010, 'HOT!', lift=0.0113)
    make(box((-0.270, 0.668, -2.062), (0.270, 0.686, -2.030), 0.004), 'PAINT')
    make(box((-0.055, 0.684, -2.060), (0.055, 0.700, -2.031), 0.004), 'ALU')
    make(out(tube([(-0.018, 0.698, -2.045), (-0.018, 0.712, -2.045), (0.018, 0.712, -2.045), (0.018, 0.698, -2.045)], 0.0040, 10)), 'CHROME', 60)
    make(out(tube(spline([(0.345, 0.700, -2.000), (0.200, 0.702, -1.985), (-0.150, 0.702, -1.985), (-0.300, 0.700, -1.980)], 24), 0.0042, 10)), 'CHROME', 60)  # the rod that holds the hood

    # ---- tanks: cooling water and washer on the left at the front, brake and clutch on the right at the back
    tank((-0.660, 0.440, -1.800), (-0.560, 0.640, -1.650))
    lid = up(-0.610, 0.640, -1.725)
    make(put(turned([(0.026, -0.004), (0.026, 0.004), (0.024, 0.018), (0.001, 0.020)], 32), lid), 'PIPING')
    mark(lid, 0.030, 0.011, 'COOLANT', lift=0.0203)
    tank((0.420, 0.500, -1.560), (0.420 + 0.10, 0.500 + 0.09, -1.480))
    c = np.array([-0.430, 0.665, -0.800])
    make(put(turned([(0.010, 0), (0.118, 0), (0.123, 0.008), (0.123, 0.020), (0.112, 0.032), (0.085, 0.060), (0.050, 0.074), (0.004, 0.076)], 56), front(*c)), 'PLASTIC', 30)
    make(out(tube([c + [0, 0, -0.070], c + [0, 0, -0.105], c + [0, 0, -0.106], c + [0, 0, -0.205], c + [0, 0, -0.215]], [0.026, 0.026, 0.0190, 0.0190, 0.014], 24)), 'ALU')
    make(box(c + [-0.034, 0.022, -0.195], c + [0.034, 0.078, -0.095], 0.012), 'LAMP_REVERSE')
    lid = up(c[0], c[1] + 0.078, c[2] - 0.145)
    make(put(turned([(0.025, -0.003), (0.025, 0.012), (0.022, 0.016), (0.001, 0.016)], 30), lid), 'PLASTIC')
    mark(lid, 0.030, 0.010, 'DOT 4', lift=0.0163)
    c2 = np.array([-0.255, 0.690, -0.800])
    make(out(tube([c2, c2 + [0, 0, -0.100]], 0.0150, 20)), 'ALU')
    make(out(tube([c2 + [0, 0.010, -0.050], c2 + [0, 0.062, -0.050]], 0.0210, 24)), 'LAMP_REVERSE')
    make(put(turned([(0.0235, 0), (0.0235, 0.010), (0.020, 0.013), (0.001, 0.013)], 28), up(c2[0], c2[1] + 0.062, c2[2] - 0.050)), 'PLASTIC')
    # block of the brakes with its pipes, fuses, plate of the car
    make(box((0.460, 0.560, -1.010), (0.560, 0.650, -0.890), 0.006), 'ALU')
    make(box((0.464, 0.650, -1.005), (0.556, 0.690, -0.900), 0.006), 'PLASTIC')
    for k in range(5):
        x = 0.550 - k * 0.018
        make(out(tube([(x, 0.640, -0.884), (x, 0.652, -0.884)], 0.0052, 6)), 'CHROME', 20)
        wire([(x, 0.650, -0.884), (x - 0.006, 0.720 + 0.004 * k, -0.850), (0.0, 0.850 - 0.005 * k, -0.835), (-0.250, 0.780 - 0.004 * k, -0.850), (c[0] + 0.020, 0.690 - 0.004 * k, c[2] - 0.12 - 0.018 * k)], 0.0024, 'CHROME', 40)
    make(box((-0.660, 0.590, -1.560), (-0.500, 0.690, -1.420 + 0.02), 0.012), 'PLASTIC')
    make(box((-0.664, 0.688, -1.564), (-0.496, 0.697, -1.396), 0.004), 'PLASTIC')
    mark(up(-0.580, 0.6972, -1.480), 0.130, 0.034, 'FUSES')
    f = front(0.250, 0.800, -0.775)
    make(put(box((-0.052, -0.030, -0.001), (0.052, 0.030, 0.0010), 0.0004), f), 'ALU')
    mark(f, 0.098, 0.056, 'JZA80', lift=0.0013)
    mark(up(-0.22, 0.6955, -2.002), 0.090, 0.024, 'warning', lift=0.0006)
    # looms
    wire([(-0.560, 0.690, -1.420), (-0.480, 0.740, -1.180), (-0.300, 0.800, -0.880), (-0.060, 0.835, -0.860), (0.180, 0.830, -0.865)], 0.0105, n=40)
    for s in (-1, 1):
        wire([(s * 0.640, 0.740, -0.860), (s * 0.680, 0.735, -1.05), (s * 0.688, 0.725, -1.365), (s * 0.672, 0.705, -1.62), (s * 0.640, 0.650, -1.90)], 0.0080, n=36)

    # ---- inner wings with the towers of the suspension, the brace between them
    bx, lk, od = raytrace.build_bvh(housing.astype(np.float32))
    seen = (bx, lk, housing[od].astype(np.float32))
    for s in (-1, 1):
        c = np.array([s * 0.565, 0.728, -1.300])
        make(put(turned([(0.004, 0.030), (0.052, 0.030), (0.062, 0.026), (0.098, 0.022), (0.112, 0.010), (0.122, -0.020), (0.132, -0.050)], 64), up(*c)), 'PAINT', 40)
        make(put(turned([(0.002, 0.050), (0.018, 0.050), (0.034, 0.044), (0.040, 0.034), (0.040, 0.026)], 40), up(*c)), 'RUBBER', 40)
        for k in range(3):
            t = k * 2.094 + 0.5
            bolt(c + [0.074 * np.cos(t), 0.0350, 0.074 * np.sin(t)], (0, 1, 0), 0.0078, 0.010)
        zs = np.linspace(-1.800, -0.700, 66)
        edge = np.interp(zs, [-1.84, -1.50, -1.10, -0.55], [0.628, 0.690, 0.736, 0.762])
        rows_ = []
        for z, e in zip(zs, edge):
            top = hood(e - 0.02, z) - 0.020
            xs = np.r_[np.linspace(0.200, 0.460, 27), np.linspace(0.480, e - 0.085, 8)]
            h = [2 - min(raytrace.nearest(*seen, np.array([s * x, 2.0, z], np.float32), np.array([0, -1, 0], np.float32))[0], 1.81) for x in xs]
            rows_.append([[s * x, max(y, 0.19), z] for x, y in zip(xs, h)] + [[s * (e - 0.066), 0, z], [s * (e - 0.044), top - 0.022, z], [s * (e - 0.026), top - 0.004, z], [s * (e - 0.002), top, z], [s * (e + 0.012), top + 0.004, z]])
        g = np.array(rows_)
        g[:, :35, 1] = gaussian_filter(maximum_filter(g[:, :35, 1], 3), (1.2, 0.9)) + 0.010
        g[:, :35, 1] = np.minimum(g[:, :35, 1], g[:, 36, 1:2] - 0.030)
        g[:, 35, 1] = np.minimum(np.maximum(g[:, 34, 1], g[:, 36, 1] - 0.14), g[:, 36, 1] - 0.022)
        make(sheet(g, (0, 1.6, -1.25)), 'PAINT', 60)
        own.add(len(B.p) - 1)
        plate = [(c[0] + 0.092 * np.cos(t), 0.7600, c[2] + 0.092 * np.sin(t)) for t in np.linspace(0, 2 * np.pi, 40, endpoint=False)]
        make(out(bc.extrude([plate, [(q[0], 0.7640, q[2]) for q in plate]])), 'ALU')
        make(out(tube([(s * 0.510, 0.764, -1.300), (s * 0.478, 0.800, -1.296)], [0.022, 0.0145], 20)), 'ALU', 60)
    brace = spline([(-0.485, 0.794, -1.297), (-0.36, 0.832, -1.290), (-0.15, 0.846, -1.285), (0.15, 0.846, -1.285), (0.36, 0.832, -1.290), (0.485, 0.794, -1.297)], 46)
    make(out(tube(brace, 0.0135, 24)), 'ALU', 60)
    mark((np.array([[-1.0, 0, 0], [0, 0.55, 0.83], [0, 0.83, -0.55]]), np.array([0.0, 0.8575, -1.2925])), 0.090, 0.017, 'SUPRA', lift=0.0012)

    # ---- fire wall with its mat, heater hoses, floor
    wall = lambda y: np.interp(y, [0.18, 0.25, 0.60, 0.86, 0.900], [-0.725, -0.725, -0.735, -0.745, -0.750])
    rows_ = []
    for y in np.linspace(0.18, 0.880, 48):
        rows_.append([(x, y, wall(y) - 0.008 * abs(np.sin(x * 21)) ** 0.6 * abs(np.sin(y * 21)) ** 0.6) for x in np.linspace(-0.72, 0.72, 96) * np.interp(y, [0.70, 0.88], [1, 0.86])])
    make(sheet(rows_, (0, 0.7, -2)), 'CLOTH', 60)
    for x in (0.030, 0.085):
        hose([(x, 0.720, -0.815), (x, 0.745, -0.840), (x - 0.06, 0.740, -0.872), (x - 0.115, 0.660, -0.900)], 0.0100, 18, (0.10,))
    make(sheet([[(x, 0.185, z) for x in np.linspace(-0.62, 0.62, 10)] for z in np.linspace(-2.02, -0.70, 12)], (0, 1, -1.4)), 'PLASTIC')

    def fit(p):
        q = p.reshape(-1, 3).copy()
        q[:, 2] = np.where(q[:, 2] < -1.70, np.interp(q[:, 2], [-2.07, -1.90, -1.70], [-1.990, -1.850, -1.700]), q[:, 2])
        down = np.interp(q[:, 2], [-1.99, -1.80, -1.50, -1.20, -0.70], [0.060, 0.044, 0.030, 0.026, 0.020])
        q[:, 1] -= down * np.clip((q[:, 1] - 0.18) / 0.5, 0, 1)
        return q.reshape(p.shape)

    for i in range(start, len(B.p)):
        if i not in own:
            B.p[i] = fit(B.p[i])
    cab.SIGNS[signs:] = [(a_, w, h, fit(t), *more) for a_, w, h, t, *more in cab.SIGNS[signs:]]


def boot(B):
    """Carpet, the battery on the right (as in the real one), tank of the four-wheel drive, tools, lock."""
    k = cab.kit(B, box, turned)
    make = lambda t, m, angle=35, part='body': k.make(t, m, angle) if m == 'RED' else B.make(t, m, part, cabin=False, angle=angle)
    FLOOR = 0.600
    rows = []
    for z in np.linspace(0.745, 2.150, 70):
        arch = 0.115 * np.exp(-((z - 1.275) / 0.40) ** 4)
        w = np.interp(z, [0.74, 1.30, 1.70, 1.95, 2.15], [0.690, 0.690, 0.672, 0.640, 0.585])
        y = np.interp(z, [0.74, 1.12, 1.18, 2.15], [0.330, 0.330, FLOOR, FLOOR])
        top = np.interp(z, [0.74, 1.10, 1.60, 1.90, 2.15], [0.862, 0.885, 0.895, 0.860, 0.815])
        side = spline([(w + 0.012, top), (w - 0.004, top - 0.020), (w - 0.012, top - 0.070), (w - 0.022 - arch * 0.7, 0.735), (w - 0.034 - arch, 0.690), (w - 0.044 - arch, min(y + 0.012, 0.66)), (0.3, y)], 34)
        end = lambda x: min(z, 2.120 - 0.05 * (x / 0.59) ** 2 - 0.075 * np.clip((x - 0.16) / 0.10, 0, 1))  # behind the lamps
        rows.append([(-x, y_, end(x)) for x, y_ in side] + [(0, y, end(0))] + [(x, y_, end(x)) for x, y_ in side[::-1]])
    make(sheet(rows, (0, 1.6, 1.5)), 'CARPET', 60)
    make(box((-0.420, 0.598, 1.300), (0.420, 0.612, 2.050), 0.005), 'CARPET')
    first = len(B.p), len(cab.SIGNS)
    f = k.up(0, 0.4525, 2.030)
    make(put(box((-0.055, -0.022, -0.002), (0.055, 0.022, 0.0020), 0.0015), f), 'PLASTIC')
    make(out(tube(spline([(-0.040, 0.455, 2.030), (-0.036, 0.464, 2.030), (0.036, 0.464, 2.030), (0.040, 0.455, 2.030)], 20), 0.0035, 10)), 'CHROME', 60)
    # battery with clamps and cables, in its box
    make(box((0.440, 0.442, 1.740), (0.640, 0.470, 2.030), 0.008), 'PLASTIC')
    make(box((0.455, 0.462, 1.755), (0.625, 0.635, 2.015), 0.010), 'PLASTIC')
    make(box((0.452, 0.634, 1.752), (0.628, 0.650, 2.018), 0.006), 'GLOSS')
    f = k.up(0.540, 0.6505, 1.885)
    sign(B, (np.array([[0, 0, 1.0], [1.0, 0, 0], [0, 1.0, 0]]), f[1]), 0, 0, 0.150, 0.075, 'battery', lift=0.0004, cabin=False)
    for z, m in ((1.785, 'RED'), (1.985, 'PLASTIC')):
        make(out(tube([(0.600, 0.648, z), (0.600, 0.672, z)], 0.0100, 18)), 'ALU')
        make(box((0.582, 0.654, z - 0.016), (0.620, 0.676, z + 0.016), 0.005), m)
        k.wire([(0.612, 0.668, z), (0.650, 0.690, z - 0.02), (0.690, 0.640, z - 0.05), (0.700, 0.560, z - 0.10)], 0.0060, 'RED' if m == 'RED' else 'RUBBER')
    make(out(tube([(0.450, 0.656, 1.885), (0.630, 0.656, 1.885)], 0.0040, 10)), 'CHROME')
    # left: tank and pump of the four-wheel drive under a cover, tools, first aid
    make(box((-0.640, 0.442, 1.740), (-0.450, 0.650, 2.060), 0.022), 'CARPET')
    make(box((-0.448, 0.500, 1.800), (-0.442, 0.600, 2.000), 0.003), 'PLASTIC')
    sign(B, (np.array([[0, 0, -1.0], [0, 1.0, 0], [1.0, 0, 0]]), np.array([-0.4415, 0.550, 1.900])), 0, 0, 0.150, 0.040, 'warning', lift=0.0006, cabin=False)
    make(box((-0.400, 0.452, 1.330), (-0.180, 0.520, 1.470), 0.012), 'RED')
    sign(B, k.up(-0.290, 0.5203, 1.400), 0, 0, 0.060, 0.060, 'plus', lift=0.0005, cabin=False)
    make(box((0.060, 0.452, 1.320), (0.360, 0.500, 1.420), 0.014), 'CLOTH')
    up_ = np.array([0, FLOOR - 0.440, 0])
    for i in range(first[0], len(B.p)):
        B.p[i] = B.p[i] * [0.86, 0.90, 1] + [0, 0.044, 0] + up_
    cab.SIGNS[first[1]:] = [(a_, w, h, t * [0.86, 0.90, 1] + [0, 0.044, 0] + up_, *more) for a_, w, h, t, *more in cab.SIGNS[first[1]:]]
    rows = [[(x, y, z - 0.05 * (x / 0.59) ** 2 - 0.075 * np.clip((abs(x) - 0.16) / 0.10, 0, 1)) for x in np.linspace(-0.590, 0.590, 41)] for y, z in ((0.600, 2.085), (0.740, 2.100), (0.800, 2.112), (0.822, 2.128), (0.826, 2.160))]
    make(sheet(rows, (0, 1.5, 0)), 'PLASTIC', 40)
    make(out(tube(spline([(-0.018, 0.800, 2.112), (-0.018, 0.836, 2.106), (0.018, 0.836, 2.106), (0.018, 0.800, 2.112)], 20), 0.0045, 10)), 'CHROME', 60)
    make(box((-0.055, 0.858, 2.080), (0.055, 0.900, 2.130), 0.010), 'PLASTIC', part='trunk')
    for s in (-1, 1):  # gas springs of the lid
        make(out(tube([(s * 0.590, 0.835, 1.780), (s * 0.580, 0.905, 1.460)], 0.0100, 14)), 'PLASTIC')
        make(out(tube([(s * 0.580, 0.905, 1.460), (s * 0.550, 1.010, 1.120)], 0.0045, 12)), 'CHROME')
    make(box((0.560, 0.800, 1.750), (0.572, 0.830, 1.810), 0.004), 'LAMP_REVERSE')
