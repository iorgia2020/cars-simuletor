"""Engine bay of the BMW M4 (G82): the S58 with two turbochargers and everything around it. The source model has nothing under the hood.
Puts the part `bay` into game/data/cars/bmw_m4_competition_2022/car.gcm; a second run replaces it. Run it after build_car.py, cut_doors.py and build_e46.py
(the signs stand in the picture of the E46).  build_bay.py [rays]"""
import json
import os
import struct
import sys

import numpy as np
from scipy.sparse import coo_matrix
from scipy.sparse.csgraph import connected_components

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import build_car as bc  # noqa: E402
import build_e46 as e46  # noqa: E402
import e46_cabin as cab  # noqa: E402
import raytrace  # noqa: E402
from cut_doors import FILE, VERTEX  # noqa: E402

box, turned, frame, put, out, tube, spline, sheet = e46.box, e46.turned, cab.frame, cab.put, cab.out, cab.tube, cab.spline, cab.sheet


class Bay:
    def __init__(self):
        self.t, self.n, self.m, self.uv = [], [], [], []

    def make(self, t, mat, part='bay', cabin=False, uv=None, angle=35):
        t = np.asarray(t, float)
        self.t.append(t), self.n.append(bc.smooth_normals(t, angle)), self.m.append(np.full(len(t), bc.MAT[mat]))
        self.uv.append(np.zeros((len(t), 3, 2)) if uv is None else np.asarray(uv, float))


def scroll(make, at, size, mat, toward=1):
    """Housing of a turbocharger: a pipe that winds around the wheel and grows."""
    a = np.linspace(0.3, 2 * np.pi + 0.5, 60)
    k = (a - a[0]) / (a[-1] - a[0])
    line = np.array(at) + np.stack([size * (0.92 + 0.22 * k) * np.cos(a), size * (0.92 + 0.22 * k) * np.sin(a), 0 * a], 1)
    line = np.r_[line, line[-1:] + np.array([[-np.sin(a[-1]), np.cos(a[-1]), 0]]) * size * 0.9]
    make(out(tube(line, np.r_[size * (0.24 + 0.24 * k), size * 0.48], 22)), mat, 60)
    make(turned([(0.004, -0.6 * size), (0.40 * size, -0.6 * size), (0.46 * size, -0.52 * size), (0.80 * size, -0.30 * size), (0.92 * size, 0.0), (0.80 * size, 0.34 * size), (0.30 * size, 0.42 * size), (0.004, 0.42 * size)], 44) * [1, 1, toward] + at, mat, 40)


def bay(B):
    k = cab.kit(B, box, turned)
    make, up, mark, bolt, hose, wire = k.make, k.up, k.mark, k.bolt, k.hose, k.wire
    cylinder = [-1.600 + i * 0.118 for i in range(6)]
    y0 = 0.060  # the engine stands higher than in the older car
    # ---- block, head, valve cover
    make(box((-0.150, 0.300, -1.660), (0.150, 0.560, -0.950), 0.014), 'ALU')
    make(box((-0.142, 0.555, -1.665), (0.142, 0.665, -0.945), 0.010), 'ALU')
    for i in range(12):
        for s in (-1, 1):
            make(box((s * 0.152 - 0.006, 0.340, -1.630 + i * 0.058), (s * 0.152 + 0.006, 0.540, -1.624 + i * 0.058), 0.002), 'ALU')
    make(k.rounded([(0, 0.700, 0.128 * w, 0.050 * w, z, 0.35) for z, w in ((-1.672, 0.93), (-1.660, 0.98), (-1.640, 1), (-1.300, 1), (-0.970, 1), (-0.950, 0.98), (-0.938, 0.93))], 'PLASTIC'), 'PLASTIC', 45)
    for s in (-1, 1):
        for z in np.linspace(-1.630, -0.980, 8):
            bolt((s * 0.134, 0.672, z), (0, 1, 0), 0.0050, 0.008)
    # ---- the cover: carbon between two black wings, letters of M, sign of BMW
    a = np.linspace(0, 2 * np.pi, 96, endpoint=False)
    c, q = np.cos(a), np.sin(a)
    plate = lambda w, l, y, e, z0=-1.285: np.stack([w * np.sign(c) * np.abs(c) ** e, np.full(96, y), z0 + l * np.sign(q) * np.abs(q) ** e], 1)
    make(out(bc.extrude([plate(0.176, 0.316, 0.748, 0.34), plate(0.186, 0.326, 0.754, 0.34), plate(0.188, 0.328, 0.768, 0.34), plate(0.182, 0.322, 0.780, 0.34), plate(0.170, 0.310, 0.7865, 0.34)])), 'TRIM', 40)
    make(out(bc.extrude([plate(0.112, 0.286, 0.783, 0.26), plate(0.112, 0.286, 0.7905, 0.26), plate(0.106, 0.280, 0.7945, 0.26)])), 'CARBON', 40)
    for s in (-1, 1):
        for i in range(9):
            z = -1.530 + i * 0.061
            make(box((min(s * 0.122, s * 0.166), 0.784, z - 0.006), (max(s * 0.122, s * 0.166), 0.7915, z + 0.006), 0.003), 'TRIM')
        make(out(tube([(s * 0.1165, 0.7895, -1.560), (s * 0.1165, 0.7895, -1.010)], 0.0028, 10)), 'ALU', 60)
    make(box((-0.090, 0.7935, -1.520), (0.090, 0.7955, -1.462), 0.0008), 'GLOSS')
    mark(up(0, 0.7957, -1.491), 0.166, 0.0156, 'TWINPOWER')
    along = (np.stack([[0, 0, -1.0], [-1.0, 0, 0], [0, 1.0, 0]]), np.array([0.0, 0.7947, -1.290]))
    mark(along, 0.270, 0.043, 'MPOWER')
    g = up(0, 0.7947, -1.070)
    make(put(turned([(0.0385, -0.003), (0.0420, 0.0010), (0.0418, 0.0030), (0.0395, 0.0040), (0.0385, 0.0020)], 64), g), 'CHROME', 30)
    x0, v0, x1, v1 = [v / 1024 for v in bc.CELLS['roundel']]
    t, uv = [], []
    for i in range(48):
        p = [(0, 0, 0.0040), (0.0390 * np.cos(i * np.pi / 24), 0.0390 * np.sin(i * np.pi / 24), 0.0022), (0.0390 * np.cos((i + 1) * np.pi / 24), 0.0390 * np.sin((i + 1) * np.pi / 24), 0.0022)]
        t.append(p), uv.append([((x0 + x1) / 2 + b[0] / 0.0790 * (x1 - x0), (v0 + v1) / 2 - b[1] / 0.0790 * (v1 - v0)) for b in p])
    B.make(put(np.array(t), g), 'BADGE', uv=np.array(uv), angle=60)
    cap = up(0.085, 0.742, -1.625)
    make(put(turned([(0.030, -0.01), (0.030, 0.008), (0.027, 0.010), (0.027, 0.026), (0.024, 0.029), (0.001, 0.029)], 40), cap), 'PLASTIC')
    mark(cap, 0.036, 0.018, 'OIL', lift=0.0293)

    # ---- left: runners, plenum with the cooler for the charged air in it, throttle, rail
    for z in cylinder:
        make(out(tube(spline([(-0.140, 0.615, z), (-0.185, 0.630, z), (-0.225, 0.660, z), (-0.250, 0.690, z)], 14), 0.026, 18)), 'PLASTIC', 60)
        make(box((-0.158, 0.578, z - 0.042), (-0.143, 0.652, z + 0.042), 0.005), 'ALU')
        for s in (-1, 1):
            bolt((-0.158, 0.615 + s * 0.028, z + s * 0.030), (-1, 0, 0), 0.0048, 0.007)
        make(out(tube([(-0.150, 0.668, z + 0.03), (-0.172, 0.706, z + 0.03)], 0.0075, 14)), 'CHROME')
        wire([(-0.172, 0.706, z + 0.03), (-0.186, 0.726, z + 0.022), (-0.182, 0.732, z - 0.01)], 0.0026)
    make(out(tube([(-0.163, 0.692, -1.640), (-0.163, 0.692, -0.960)], 0.0100, 18)), 'CHROME')
    make(k.rounded([(-0.300, 0.715, 0.078 * w, 0.058 * w, z, 0.42) for z, w in ((-1.655, 0.90), (-1.645, 0.97), (-1.630, 1), (-1.300, 1), (-0.990, 1), (-0.975, 0.97), (-0.965, 0.90))], 'ALU'), 'ALU', 45)
    for i in range(22):  # cooling ribs
        z = -1.610 + i * 0.029
        make(box((-0.360, 0.768, z - 0.0030), (-0.240, 0.7790, z + 0.0030), 0.0012), 'ALU')
    make(box((-0.352, 0.7765, -1.385), (-0.248, 0.7825, -1.225), 0.0025), 'GLOSS')
    mark((along[0], np.array([-0.300, 0.7827, -1.305])), 0.140, 0.032, 'S58')
    make(out(tube([(-0.300, 0.712, -1.655), (-0.300, 0.712, -1.700)], 0.045, 30)), 'ALU')
    make(box((-0.352, 0.690, -1.695), (-0.335, 0.745, -1.660), 0.004), 'PLASTIC')
    for x in (-0.335, -0.270):  # water of the cooler
        hose([(x, 0.758, -0.968), (x, 0.780, -0.930), (x - 0.04, 0.775, -0.890), (x - 0.110, 0.720, -0.880)], 0.0110, 18, (0.12, 0.9))

    # ---- right: two turbochargers with their heat shields, pipe across the front, manifolds
    for i, z in enumerate((-1.505, -1.165)):
        at = np.array([0.300, 0.600, z])
        scroll(make, at, 0.056, 'ALU', 1)
        scroll(make, at + [0, 0, 0.135], 0.054, 'EXHAUST', -1)
        make(out(tube([at + [0, 0, 0.03], at + [0, 0, 0.10]], 0.030, 26)), 'ALU')
        for j in range(8):
            w = j * np.pi / 4
            bolt(at + [0.054 * np.cos(w), 0.054 * np.sin(w), 0.030], (0, 0, 1), 0.0038, 0.006)
        # shield: pressed sheet with ribs
        rows = []
        for h in np.linspace(0, 1, 14):
            rows.append([at + [0.090 * np.cos(w), 0.012 + 0.086 * np.sin(w) + 0.0035 * np.sin(h * 40), 0.075 + 0.125 * h] for w in np.linspace(0.12, np.pi - 0.05, 26)])
        make(sheet(rows, at + [0, 0.6, 0.1]), 'ALU', 60), make(sheet(rows, at + [0, -0.2, 0.1]), 'ALU', 60)
        for j in range(3):  # exhaust of three cylinders
            p = np.array([0.150, 0.600, cylinder[i * 3 + j]])
            make(out(tube(spline([p, p + [0.045, -0.010, 0], (0.225, 0.545, (p[2] + z + 0.135) / 2), (0.265, 0.540, z + 0.135)], 18), 0.020, 16)), 'EXHAUST', 60)
        k.corrugated([at + [0, 0, -0.034], at + [0.004, 0.006, -0.085], at + [0.055, 0.030, -0.150], (0.430, 0.665, z - 0.215)], 0.036, 9)  # fresh air
        make(out(tube([at + [0, 0, -0.030], at + [0, 0, -0.046]], 0.0395, 28)), 'CHROME')
        make(out(tube(spline([at + [0.020, -0.05, 0.19], (0.330, 0.460, z + 0.22), (0.300, 0.330, z + 0.26), (0.250, 0.250, z + 0.32)], 20), 0.034, 20)), 'EXHAUST', 60)
        wire([at + [-0.02, 0.060, 0.05], at + [-0.05, 0.110, 0.05], (0.190, 0.735, z + 0.05), (0.150, 0.742, z + 0.08)], 0.0055, 'CHROME')
        make(out(tube([at + [0.075, -0.012, 0.055], at + [0.110, -0.012, 0.055]], 0.026, 22)), 'PLASTIC')  # actuator of the wastegate
        make(out(tube([at + [0.095, -0.012, 0.055], at + [0.095, 0.0, 0.135]], 0.0032, 8)), 'CHROME')
    hose([(0.350, 0.640, -1.505), (0.330, 0.700, -1.600), (0.220, 0.735, -1.735), (0.0, 0.742, -1.760), (-0.200, 0.735, -1.750), (-0.300, 0.712, -1.690)], 0.0400, 56, (0.05, 0.26, 0.80, 0.97), 'PLASTIC', 28)
    mark(up(0.0, 0.7828, -1.760), 0.110, 0.017, 'MPOWER')

    # ---- front of the engine: chain cover, pulleys, belt
    front = lambda x, y, z: (np.array([[-1.0, 0, 0], [0, 1.0, 0], [0, 0, -1.0]]), np.array([x, y, z]))
    make(box((-0.132, 0.320, -1.690), (0.132, 0.660, -1.655), 0.010), 'ALU')
    wheels = [(0.0, 0.390, 0.078, 'RUBBER'), (0.060, 0.560, 0.050, 'PLASTIC'), (-0.150, 0.520, 0.032, 'ALU'), (0.185, 0.430, 0.052, 'PLASTIC')]
    for x, y, rad, mat in wheels:
        groove = [(0.010, 0.000)] + [(rad - 0.002 * (i % 2), 0.002 + 0.0022 * i) for i in range(11)] + [(rad + 0.003, 0.0265), (rad + 0.003, 0.0285), (rad * 0.86, 0.0285), (rad * 0.80, 0.0200), (rad * 0.40, 0.0200), (rad * 0.36, 0.0300), (0.006, 0.0310)]
        make(put(turned(groove, 48), front(x, y, -1.700)), mat, 30)
        make(out(tube([(x, y, -1.66), (x, y, -1.702)], rad * 0.42, 24)), 'ALU')
        bolt((x, y, -1.731), (0, 0, -1), 0.0075, 0.007)
    import shapely
    loop = np.array(shapely.union_all([shapely.Point(x, y).buffer(rad + 0.0012, 24) for x, y, rad, _ in wheels]).convex_hull.exterior.segmentize(0.01).coords)[:-1]
    way = np.roll(loop, -1, 0) - np.roll(loop, 1, 0)
    n = np.stack([way[:, 1], -way[:, 0]], 1) / np.linalg.norm(way, axis=1)[:, None]
    n *= np.sign((n * (loop - loop.mean(0))).sum())
    make(out(bc.extrude([np.c_[loop + n * 0.0042, np.full(len(loop), z)] for z in (-1.7240, -1.7030)])), 'RUBBER', 30)

    # ---- radiator, its cover, fan; two boxes for the air with their mouths
    make(box((-0.360, 0.300, -1.955), (0.360, 0.690, -1.915), 0.008), 'PLASTIC')
    k.fan(np.array([0.0, 0.480, -1.880]))
    rows = [[(x, y - 0.018 * (abs(x) / 0.60) ** 3, z) for x in np.linspace(-1, 1, 41) * np.interp(z, [-2.12, -2.04], [0.41, 0.62])] for y, z in ((0.690, -2.190), (0.722, -2.165), (0.733, -2.100), (0.740, -2.020), (0.744, -1.940), (0.742, -1.880), (0.728, -1.850), (0.700, -1.842))]
    make(sheet(rows, (0, 3, -1.95)), 'PLASTIC', 50)
    for x in np.linspace(-0.52, 0.52, 9):
        make(put(turned([(0.0005, 0.0045), (0.007, 0.0045), (0.0095, 0.0030), (0.0095, -0.004)], 20), up(x, 0.7425 - 0.018 * (abs(x) / 0.60) ** 3, -1.905)), 'GLOSS')
    for s in (-1, 1):  # locks of the hood
        make(box((s * 0.330 - 0.040, 0.730, -2.010), (s * 0.330 + 0.040, 0.7480, -1.965), 0.004), 'ALU')
        make(out(tube([(s * 0.330 - 0.014, 0.747, -1.987), (s * 0.330 - 0.014, 0.768, -1.987), (s * 0.330 + 0.014, 0.768, -1.987), (s * 0.330 + 0.014, 0.747, -1.987)], 0.0042, 10)), 'CHROME', 60)
        x = s * 0.470  # air boxes
        lo, hi = (x - 0.105, 0.560, -1.830), (x + 0.105, 0.765, -1.560)
        make(box(lo, (hi[0], 0.700, hi[2]), 0.022), 'PLASTIC')
        make(box((lo[0] - 0.004, 0.697, lo[2] - 0.004), (hi[0] + 0.004, 0.706, hi[2] + 0.004), 0.003), 'PLASTIC')
        make(box((lo[0], 0.704, lo[2]), hi, 0.024), 'PLASTIC')
        for i in range(5):
            make(box((x - 0.080 + i * 0.040 - 0.004, 0.763, -1.800), (x - 0.080 + i * 0.040 + 0.004, 0.7700, -1.590), 0.002), 'PLASTIC')
        for z in (-1.76, -1.63):
            make(box((x - s * 0.107 - 0.002, 0.682, z - 0.010), (x - s * 0.107 + 0.002, 0.722, z + 0.010), 0.001), 'CHROME')
        make(k.rounded([(x, 0.700, 0.080, 0.028, z, 0.45) for z in (-1.990, -1.900, -1.825)], 'PLASTIC'), 'PLASTIC', 45)
        k.corrugated([(x - s * 0.02, 0.690, -1.565), (x - s * 0.03, 0.690, -1.520), (x - s * 0.045, 0.680, -1.470)] if s > 0 else [(x + 0.03, 0.680, -1.570), (x + 0.05, 0.655, -1.520), (x + 0.10, 0.600, -1.480)], 0.034, 6)
    mark(up(-0.20, 0.7447, -1.945), 0.100, 0.026, 'warning'), mark(up(0.17, 0.7447, -1.945), 0.086, 0.023, 'mstripes')

    # ---- wings, towers, braces
    top = lambda z: float(np.interp(z, [-2.0, -1.9, -1.7, -1.5, -1.3, -1.1, -0.9, -0.8], [0.700, 0.735, 0.800, 0.835, 0.860, 0.875, 0.890, 0.895]))
    for s in (-1, 1):
        rows = []
        for z in np.linspace(-1.98, -0.80, 60):
            b = 0.105 * np.exp(-((z + 1.40) / 0.20) ** 4)
            y = top(z)
            rows.append([(s * p[0], p[1], z) for p in spline([(0.800, y + 0.004), (0.765, y), (0.735 - b * 0.10, y - 0.016), (0.700 - b * 0.55, y - 0.080), (0.665 - b, y - 0.180), (0.640 - b, 0.480), (0.600, 0.300), (0.520, 0.215)], 28)])
        make(sheet(rows, (0, 1.1, -1.4)), 'PAINT', 60)
        make(sheet((np.array(rows) + [s * 0.004, 0, 0])[:, 2:], (s * 3, 0.5, -1.4)), 'PLASTIC', 60)  # seen from the wheel
        c = np.array([s * 0.585, 0.812, -1.385])
        make(put(turned([(0.004, 0.030), (0.052, 0.030), (0.066, 0.026), (0.100, 0.020), (0.114, 0.006), (0.122, -0.040), (0.128, -0.200)], 64), up(*c)), 'PAINT', 40)
        make(put(turned([(0.030, 0.0340), (0.098, 0.0340), (0.100, 0.0320), (0.100, 0.0260), (0.030, 0.0260)], 64), up(*c)), 'ALU', 30)
        make(put(turned([(0.002, 0.056), (0.020, 0.056), (0.036, 0.050), (0.042, 0.038), (0.042, 0.026)], 40), up(*c)), 'RUBBER', 40)
        for i in range(3):
            w = i * 2.094 + 0.9
            bolt(c + [0.074 * np.cos(w), 0.0350, 0.074 * np.sin(w)], (0, 1, 0), 0.0080, 0.010)
        # flat braces: to the front panel and to the middle of the fire wall
        for a_, b_ in ((c + [-s * 0.055, 0.044, -0.070], np.array([s * 0.255, 0.760, -1.900])), (c + [-s * 0.060, 0.044, 0.065], np.array([s * 0.060, 0.880, -0.880]))):
            d = (b_ - a_) / np.linalg.norm(b_ - a_)
            side = np.cross(d, [0, 1.0, 0])
            side /= np.linalg.norm(side)
            nrm = np.cross(side, d)
            e = np.linspace(0, 2 * np.pi, 28, endpoint=False)
            ring = [side * 0.0200 * np.sign(np.cos(w)) * abs(np.cos(w)) ** 0.6 + nrm * 0.0105 * np.sign(np.sin(w)) * abs(np.sin(w)) ** 0.6 for w in e]
            make(out(bc.extrude([[a_ + d * h * np.linalg.norm(b_ - a_) + v * f for v in ring] for h, f in ((0, 0.75), (0.06, 1.0), (0.5, 1.12), (0.94, 1.0), (1, 0.75))])), 'GLOSS', 45)
            for q_ in (a_, b_):
                bolt(q_ + nrm * 0.009, nrm, 0.0085, 0.008)
        wire([(s * 0.690, top(-0.86) - 0.02, -0.86), (s * 0.715, top(-1.1) - 0.012, -1.10), (s * 0.716, top(-1.4) - 0.012, -1.40), (s * 0.700, top(-1.65) - 0.03, -1.65), (s * 0.640, 0.700, -1.84)], 0.0085)
        # gas springs
        a_, b_ = np.array([s * 0.728, 0.850, -1.060]), np.array([s * 0.728, 0.880, -0.880])
        make(out(tube([a_, a_ + (b_ - a_) * 0.62], 0.0080, 14)), 'PLASTIC'), make(out(tube([a_ + (b_ - a_) * 0.6, b_], 0.0038, 12)), 'CHROME')
    make(box((-0.095, 0.862, -0.920), (0.095, 0.884, -0.850), 0.008), 'ALU')
    mark(up(0, 0.8843, -0.885), 0.100, 0.018, 'mstripes')

    # ---- fire wall, covers in the corners, tanks, floor
    wall = lambda y: np.interp(y, [0.18, 0.35, 0.60, 0.86, 0.930], [-0.930, -0.950, -0.900, -0.860, -0.830])
    rows = [[(x, y, wall(y) - 0.008 * abs(np.sin(x * 21)) ** 0.6 * abs(np.sin(y * 21)) ** 0.6) for x in np.linspace(-0.78, 0.78, 100)] for y in np.linspace(0.18, 0.930, 50)]
    make(sheet(rows, (0, 0.7, -3)), 'CLOTH', 60)
    make(box((-0.780, 0.860, -0.875), (0.780, 0.905, -0.835), 0.010), 'RUBBER')
    make(sheet([[(x, 0.215, z) for x in np.linspace(-0.62, 0.62, 12)] for z in np.linspace(-2.02, -0.90, 14)], (0, 2, -1.4)), 'PLASTIC')
    # brake fluid in the left corner, with the booster below
    make(box((-0.560, 0.620, -1.110), (-0.350, 0.800, -0.905), 0.030), 'PLASTIC')
    k.tank((-0.520, 0.790, -1.085), (-0.420, 0.845, -0.985))
    lid = up(-0.470, 0.845, -1.035)
    make(put(turned([(0.026, -0.003), (0.026, 0.012), (0.023, 0.016), (0.001, 0.016)], 30), lid), 'PLASTIC')
    mark(lid, 0.032, 0.011, 'DOT 4', lift=0.0163)
    # control units and fuses in the right corner, terminal
    make(box((0.330, 0.620, -1.120), (0.580, 0.815, -0.905), 0.016), 'PLASTIC')
    make(box((0.325, 0.811, -1.125), (0.585, 0.823, -0.900), 0.005), 'PLASTIC')
    for i in range(8):
        make(box((0.350 + i * 0.029, 0.822, -1.105), (0.358 + i * 0.029, 0.8275, -1.040), 0.0015), 'PLASTIC')
    mark(up(0.455, 0.8232, -0.965), 0.160, 0.036, 'FUSES')
    make(box((0.270, 0.780, -0.960), (0.318, 0.815, -0.910), 0.007), 'RED')
    mark(up(0.294, 0.8152, -0.935), 0.026, 0.026, 'plus')
    wire([(0.294, 0.800, -0.960), (0.270, 0.770, -1.02), (0.225, 0.640, -1.03), (0.190, 0.460, -1.10)], 0.0075, 'RED')
    wire([(0.330, 0.770, -0.915), (0.200, 0.822, -0.895), (0.0, 0.835, -0.890), (-0.180, 0.822, -0.895), (-0.215, 0.770, -0.950), (-0.205, 0.735, -1.050)], 0.0120)
    # cooling water of the engine and of the charged air, washer
    for x, z, name in ((0.400, -1.400, 'HOT!'), (-0.480, -1.480, 'HOT!')):
        k.tank((x - 0.058, 0.590, z - 0.060), (x + 0.058, 0.755, z + 0.060))
        lid = up(x, 0.755, z)
        make(put(turned([(0.030, -0.004), (0.030, 0.006), (0.027, 0.008), (0.027, 0.026), (0.024, 0.029), (0.001, 0.029)], 36), lid), 'PIPING')
        mark(lid, 0.034, 0.012, 'COOLANT', y=0.006, lift=0.0293), mark(lid, 0.030, 0.007, name, y=-0.009, lift=0.0293)
        hose([(x + 0.02, 0.735, z - 0.060), (x + 0.03, 0.740, z - 0.090), (x * 0.86, 0.690, z - 0.130), (x * 0.74, 0.600, -1.750)], 0.0095, 20)
    lid = up(0.640, 0.815, -1.640)
    make(out(tube([(0.640, 0.700, -1.640), (0.640, 0.815, -1.640)], 0.020, 24)), 'LAMP_REVERSE')
    make(put(turned([(0.027, -0.004), (0.027, 0.004), (0.025, 0.014), (0.001, 0.016)], 32), lid), 'PIPING')
    mark(lid, 0.026, 0.026, 'drop', lift=0.0163)
    # upper water hoses
    hose([(0.300, 0.655, -1.915), (0.290, 0.680, -1.840), (0.215, 0.660, -1.770), (0.120, 0.610, -1.690)], 0.0210, 26, (0.08, 0.92))
    hose([(-0.300, 0.340, -1.915), (-0.260, 0.370, -1.830), (-0.170, 0.400, -1.760), (-0.120, 0.420, -1.690)], 0.0210, 26, (0.08, 0.92))
    make(put(box((-0.045, -0.015, -0.001), (0.045, 0.015, 0.0006), 0.0004), up(0.330, 0.7440, -1.905)), 'ALU')
    mark(up(0.330, 0.7446, -1.905), 0.082, 0.024, 'BMWMGMBH')


def main():
    rays = int(sys.argv[1]) if len(sys.argv) > 1 else 64
    B = Bay()
    cab.box_, cab.turned_ = box, turned
    cab.SIGNS.clear()
    bay(B)
    places = json.load(open(os.path.join(bc.ROOT, 'assets', 'textures', 'e46_symbols.json')))
    for name, w, h, t, q, *_ in cab.SIGNS:
        if name == 'BMWMGMBH':
            name = 'WBSBL9'
        fits = [p for n, p in places.items() if n.strip() == name]
        if not fits:
            raise SystemExit('the picture of the signs has no ' + name + ': run build_e46.py')
        x0, y0, x1, y1, _ = min(fits, key=lambda p: abs(np.log(p[4] / (w / h))))
        B.make(t, 'SYMBOL', uv=np.stack([2 + x0 + q[..., 0] * (x1 - x0), y0 + q[..., 1] * (y1 - y0)], -1), angle=60)
    T, N, M, U = (np.concatenate(x) for x in (B.t, B.n, B.m, B.uv))
    print(len(T), 'triangles')

    b = open(FILE, 'rb').read()
    _, _, count, nv, ni = struct.unpack('<5I', b[:20])
    V, I = np.frombuffer(b, VERTEX, nv, 20 + count * 152), np.frombuffer(b, '<u4', ni, 20 + count * 152 + nv * 36)
    parts, hood = [], None
    for i in range(count):
        r = b[20 + i * 152:172 + i * 152]
        name = r[:48].split(b'\0')[0].decode()
        fi, ci, fv, cv = struct.unpack('<4I', r[96:112])
        if name == 'bay':
            continue
        v, i_ = V[fv:fv + cv], I[fi:fi + ci]
        if name == 'body':  # loose scraps of the source where the engine stands now
            t = i_.reshape(-1, 3)
            c = v['p'][t].mean(1)
            high = np.interp(c[:, 2], [-2.0, -1.9, -1.7, -1.5, -1.3, -1.1, -0.9], [0.700, 0.735, 0.800, 0.835, 0.860, 0.875, 0.890]) - 0.065
            scrap = (np.abs(c[:, 0]) < 0.70) & (c[:, 2] > -1.84) & (c[:, 2] < -0.96) & (c[:, 1] > 0.225) & (c[:, 1] < high) & np.isin(v['c'][t[:, 0], 1], [bc.MAT[m] for m in ('PAINT', 'PLASTIC', 'GLOSS')])
            # and small pieces that hang together with nothing
            weld = np.unique(np.round(v['p'] / 1e-4).astype(int), axis=0, return_inverse=True)[1].reshape(-1)
            w = weld[t]
            label = connected_components(coo_matrix((np.ones(len(w) * 2), (np.r_[w[:, 0], w[:, 1]], np.r_[w[:, 1], w[:, 2]])), shape=(weld.max() + 1,) * 2))[1][w[:, 0]]
            lo, hi = np.full((label.max() + 1, 3), 9.0), np.full((label.max() + 1, 3), -9.0)
            np.minimum.at(lo, label, v['p'][t].min(1)), np.maximum.at(hi, label, v['p'][t].max(1))
            small = (hi - lo).max(1) < 0.07
            scrap |= small[label] & (np.abs(c[:, 0]) < 0.80) & (c[:, 2] > -2.16) & (c[:, 2] < -0.90) & (c[:, 1] > 0.225) & (c[:, 1] < high + 0.04) & np.isin(v['c'][t[:, 0], 1], [bc.MAT[m] for m in ('PAINT', 'PLASTIC', 'GLOSS')])
            print('%d scraps taken out' % scrap.sum())
            i_ = t[~scrap].reshape(-1)
            t = i_.reshape(-1, 3)
            c = v['p'][t].mean(1)
            lining = (v['c'][t[:, 0], 1] == bc.MAT['PLASTIC']) & (v['c'][t[:, 0], 2] < 128) & (c[:, 1] > 0.79) & (c[:, 2] < -0.84) & (np.abs(c[:, 0]) < 0.84)
            if lining.any():  # the inner side of the hood was a piece of the body and stayed when it opened
                hood = v, t[lining].reshape(-1)
                i_ = t[~lining].reshape(-1)
                print('%d triangles go with the hood' % lining.sum())
        if name == 'hood_lining':
            hood = v, i_
            continue
        parts.append((name, r, v, i_))
    # ---- light, as it is with the hood open
    around = []
    for name, r, v, i in parts:
        if not len(i) or name.endswith('glass') or name == 'steering':
            continue
        t = v['p'][i.reshape(-1, 3)].astype(float) + (np.frombuffer(r[136:148], '<f4') if name.startswith('wheel') else 0)
        c = t.mean(1)
        around.append(t[~((np.abs(c[:, 0]) < 0.82) & (c[:, 2] < -0.80) & (c[:, 1] > 0.72)) & (c[:, 2] < 0)])
    solid = np.concatenate(around + [T]).astype(np.float32)
    v = np.zeros(len(T) * 3, VERTEX)
    v['p'], v['n'] = T.reshape(-1, 3), np.round(np.clip(bc.octahedral(N.reshape(-1, 3)), -1, 1) * 32767)
    v['c'][:, 1], v['a'] = np.repeat(M, 3), U.reshape(-1, 2)
    u, back = np.unique(v, return_inverse=True)
    n = np.zeros((len(u), 3))
    np.add.at(n, back.reshape(-1), N.reshape(-1, 3))
    n /= np.linalg.norm(n, axis=1, keepdims=True) + 1e-12
    bx, lk, od = raytrace.build_bvh(solid)
    vis = raytrace.sky_visibility(bx, lk, solid[od], np.zeros(len(solid), np.float32), u['p'].astype(np.float32), n.astype(np.float32), raytrace.cosine_directions(rays), 0.0, np.array([-0.9, 0.9, -2.2, 2.35], np.float32))
    from scipy.spatial import cKDTree
    away, near = cKDTree(u['p']).query(u['p'], 16, distance_upper_bound=0.016)
    near = np.where(np.isfinite(away), near, np.arange(len(u))[:, None])
    w = np.clip((n[near] * n[:, None]).sum(2) - 0.80, 0, 1) * np.exp(-(np.where(np.isfinite(away), away, 1) / 0.009) ** 2) + 1e-9
    vis = (vis[near] * w[..., None]).sum(1) / w.sum(1, keepdims=True)
    u['c'][:, 0] = u['c'][:, 3] = np.round(np.sqrt(np.clip(vis[:, 0], 0, 1)) * 255)
    u['b'] = bc.octahedral(vis[:, 1:4])
    print('light %.2f' % vis[:, 0].mean())
    parts.append(('bay', struct.pack('<48s48s4I3f3f4f', b'bay', b'', 0, 0, 0, 0, *u['p'].min(0), *u['p'].max(0), 0, 0, 0, 0), u, back.reshape(-1).astype('<u4')))
    if hood is not None:
        used, back = np.unique(hood[1], return_inverse=True)
        v = hood[0][used]
        parts.append(('hood_lining', struct.pack('<48s48s4I3f3f4f', b'hood_lining', b'', 0, 0, 0, 0, *v['p'].min(0), *v['p'].max(0), 0, 0, 0, 0), v, back.reshape(-1).astype('<u4')))
    records, vb, ib, nv, ni = [], [], [], 0, 0
    for name, r, v, i in parts:
        records.append(r[:96] + struct.pack('<4I', ni, len(i), nv, len(v)) + r[112:])
        vb.append(v.tobytes()), ib.append(np.asarray(i, '<u4').tobytes())
        nv, ni = nv + len(v), ni + len(i)
    open(FILE, 'wb').write(struct.pack('<5I', 0x4D534347, 1, len(records), nv, ni) + b''.join(records) + b''.join(vb) + b''.join(ib))
    print('car.gcm %.1f MB' % (os.path.getsize(FILE) / 1e6))


if __name__ == '__main__':
    main()
