"""Makes everything that can be mounted on the Scania: bars, lamps, visors, stacks, horns, grilles, mirrors, tanks, stripes, signs, rims.
Names: place_option, then _h flap at the front, _f bumper, _ml _mr mirrors, _fl.. wheels. Option 0 is of the factory.
Writes game/data/cars/scania_r730_2014/tuning.gcm.  build_scania_parts.py [rays per point]"""
import os
import struct
import sys
from multiprocessing import Pool

import numpy as np
import shapely

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import build_scania as car  # noqa: E402
import build_tuning as bt  # noqa: E402
import raytrace  # noqa: E402
import scania_body as sb  # noqa: E402
from scania_body import AXLE, BACK, END, RADIUS, Kit, bc, box, e46, frame, hoop, letters, on_skin, poly, put, round_, s_of_x, s_of_z, sheet, skin, spline  # noqa: E402

Z, MAT = s_of_z, e46.MAT
P = {}


def part(name, on=None):
    k = P[name] = Kit()
    k.on, k.lens = on, False
    return k


def mirror(shape):
    return shapely.affinity.scale(shape, -1, 1, origin=(0, 0))


def front(x, y):  # the place of the skin at the front, x across, y up
    v = float(np.interp(y, sb.Y(sb.V), sb.V))
    return skin(np.array([np.sign(x) * s_of_x(abs(x) / sb.W(v))]), np.array([v]))[0][0]


def grilles():
    g = car.GRILLE
    rows = [(v, v + 0.082) for v in np.linspace(g[1] + 0.022, g[3] - 0.104, 5)]
    for o in range(5):  # 0 factory: black bars with a bright edge; 1 chrome, 2 body colour, 3 honeycomb, 4 light between the bars
        k = part('grille_%d_h' % o, 'hood')
        if o == 3:
            hexes = []
            for i, x in enumerate(np.arange(g[0] + 0.05, g[2] - 0.03, 0.058)):
                for y in np.arange(g[1] + 0.05 + 0.0335 * (i % 2), g[3] - 0.035, 0.067):
                    hexes.append(shapely.Point(x, y).buffer(0.0315, 2).buffer(0))
            k.panel(round_(g[0] + 0.016, g[1] + 0.016, g[2] - 0.016, g[3] - 0.016, 0.035).difference(shapely.union_all(hexes)), 'GLOSS', lift=-0.008, thick=0.040, h=0.03)
            continue
        for a, b in rows:
            k.panel(round_(g[0] + 0.020, a, g[2] - 0.020, b, 0.016), {0: 'GLOSS', 1: 'CHROME', 2: 'PAINT', 4: 'GLOSS'}[o], lift=-0.006, thick=0.045, h=0.022)
            k.panel(round_(g[0] + 0.034, a + 0.006, g[2] - 0.034, a + 0.017, 0.005), {0: 'CHROME', 1: 'GLOSS', 2: 'CHROME', 4: 'NEON'}[o], lift=-0.002, thick=0.006, h=0.03)
            for x in np.arange(-0.60, 0.61, 0.10):
                k.panel(round_(x - 0.007, b + 0.002, x + 0.007, b + 0.020, 0.002), 'GLOSS', lift=-0.030, thick=0.02)


def names():
    word, v8 = letters('SCANIA', 0.125, 1.18, 0.16), letters('V8', 0.11, 1.25, 0.10)
    for o, m in enumerate(('CHROME', 'REFLECTOR', 'GLOSS', 'CALIPER', 'NEON', 'SHELL')):
        k = part('letters_%d_h' % o, 'hood')
        k.panel(on_skin(word, 0, 1.742), m, lift=0.014, thick=0.016, h=0.03)
        k = part('letters_%d' % o)
        for s in (-1, 1):
            k.panel(on_skin(v8 if s > 0 else mirror(mirror(v8)), s * Z(-1.46), 2.78), m, lift=0.012, thick=0.012)
            k.panel(on_skin(letters('R 730', 0.060, 1.2, 0.10), s * Z(-2.38), 1.342 + 0.14), m, lift=0.0, thick=0.0) if False else None


def bars():
    def lowbar(k, m, r=0.034, y=0.42, out_=0.14):
        line = [front(x, y) + np.array([0.5 * np.sign(x) * (abs(x) > 1), 0, -1]) / 1 * [out_ * 0.6, 0, out_] for x in (-1.12, -0.95, -0.5, 0, 0.5, 0.95, 1.12)]
        k.pipe([line[0] + [0, 0, 0.20], *line, line[-1] + [0, 0, 0.20]], r, m, sides=28, n=80)
        for x in (-0.62, 0.62):
            p = front(x, y)
            k.pipe([p + [0, 0.02, 0.05], p + [0, 0, -out_]], 0.022, 'GLOSS')
        return line
    k = part('bull_1_f', 'bumper_f')
    lowbar(k, 'CHROME')
    for o, m in ((2, 'CHROME'), (3, 'GLOSS'), (4, 'CHROME')):  # high bars; 3 black with four lamps; 4 also in front of the lamps
        k = part('bull_%d_f' % o, 'bumper_f')
        lowbar(k, m, 0.038), lowbar(k, m, 0.030, 0.84, 0.15)
        k.pipe([(-0.70, 0.40, -3.50), (-0.70, 1.00, -3.515), (-0.62, 1.52, -3.50), (-0.40, 1.60, -3.50), (0, 1.615, -3.505), (0.40, 1.60, -3.50), (0.62, 1.52, -3.50), (0.70, 1.00, -3.515), (0.70, 0.40, -3.50)], 0.036, m, sides=28, n=110)
        for x in (-0.24, 0.24):
            k.pipe([(x, 0.42, -3.49), (x, 1.605, -3.50)], 0.024, m)
        k.pipe([(-0.69, 1.18, -3.515), (0, 1.18, -3.53), (0.69, 1.18, -3.515)], 0.026, m, n=30)
        if o == 3:
            for x in (-0.50, -0.17, 0.17, 0.50):
                k.lamp((x, 1.34, -3.60), 0.105, shell='GLOSS')
        if o == 4:
            for s in (-1, 1):
                k.pipe([(s * 0.70, 1.28, -3.50), (s * 0.95, 1.26, -3.46), (s * 1.16, 1.20, -3.34), (s * 1.19, 1.05, -3.30), (s * 1.12, 0.88, -3.36), (s * 0.95, 0.84, -3.47)], 0.024, m, n=44)
                k.pipe([(s * 0.70, 1.07, -3.515), (s * 1.0, 1.06, -3.45), (s * 1.19, 1.05, -3.30)], 0.018, m, n=24)
    for o, m in ((1, 'PAINT'), (2, 'CARBON'), (3, 'NEON')):  # lip below the bumper
        k = part('lip_%d_f' % o, 'bumper_f')
        rows = [[skin(np.array([s]), np.array([0.345]), d)[0][0] * [1, 0, 1] + [0, y, 0] for s in np.linspace(-1.60, 1.60, 90)] for d, y in ((0.000, 0.345), (0.014, 0.300), (0.040, 0.235), (0.065, 0.205), (0.062, 0.192), (0.0, 0.200), (-0.10, 0.215))]
        k.add(sheet(rows[:6], (0, 0.15, -9)), 'PAINT' if o == 3 else m, angle=35), k.add(sheet(rows[4:], (0, -9, -3)), 'PLASTIC')
        if o == 3:
            k.pipe([skin(np.array([s]), np.array([0.345]), 0.050)[0][0] * [1, 0, 1] + [0, 0.250, 0] for s in np.linspace(-1.55, 1.55, 80)], 0.008, 'NEON', sides=10)


def lights():
    def rail(k, m, y, d, half=0.90, r=0.027):
        line = [front(x, y) + np.array([0, 0.10 * (1 if d else 0), -d]) for x in np.linspace(-half, half, 9)]
        k.pipe(line, r, m, sides=24, n=64)
        for x in (-0.72, -0.25, 0.25, 0.72):
            p = front(x, y)
            k.pipe([p + [0, 0, 0.03], p + [0, 0.10, -d]], 0.017, m)
        return lambda x: front(x, y) + np.array([0, 0.10, -d])
    for o, m, xs in ((1, 'CHROME', (-0.72, -0.26, 0.26, 0.72)), (2, 'GLOSS', (-0.80, -0.48, -0.16, 0.16, 0.48, 0.80))):
        k = part('rooflamps_%d' % o)
        at = rail(k, m, 3.24, 0.10)
        for x in xs:
            p = at(x)
            k.pipe([p, p + [0, 0.05, -0.03]], 0.014, 'GLOSS'), k.lamp(p + [0, 0.155, -0.045], 0.118, shell=m)
    k = part('rooflamps_3')  # bar of diodes
    a = [front(x, 3.20) + np.array([0, 0.11, -0.10]) for x in np.linspace(-0.84, 0.84, 41)]
    for p, q in zip(a[:-1], a[1:]):
        m = (p + q) / 2
        k.box(m - [0.0215, 0.042, 0.045], m + [0.0215, 0.042, 0.045], 'GLOSS', bevel=0.006)
        for y in (-0.019, 0.019):
            k.turn([(0.0001, 0.006), (0.010, 0.004), (0.016, 0.0)], m + [0, y, -0.046], (0, 0, -1), 'LED_HIGH', sides=14)
    for x in (-0.7, 0, 0.7):
        p = front(x, 3.20)
        k.pipe([p, p + [0, 0.10, -0.06]], 0.020, 'GLOSS')
    k = part('rooflamps_4')  # two rows
    at, up = rail(k, 'CHROME', 3.22, 0.10), rail(k, 'CHROME', 3.52, 0.06, 0.66)
    for x in (-0.72, -0.26, 0.26, 0.72):
        k.lamp(at(x) + [0, 0.15, -0.045], 0.118, shell='CHROME')
    for x in (-0.54, -0.18, 0.18, 0.54):
        k.lamp(up(x) + [0, 0.13, -0.045], 0.100, shell='CHROME')
    for o in (1, 2, 3):  # beacons
        k = part('beacon_%d' % o)
        if o < 3:
            for x in ((-0.72, 0.72) if o == 1 else (-0.72, -0.24, 0.24, 0.72)):
                for s in (x,):
                    k.turn([(0.001, 0), (0.085, 0.0), (0.085, 0.035), (0.070, 0.045), (0.001, 0.045)], (s, 3.735, -1.62), (0, 1, 0), 'PLASTIC')
                    k.turn([(0.066, 0.0), (0.066, 0.10), (0.058, 0.125), (0.030, 0.140), (0.001, 0.142)], (s, 3.778, -1.62), (0, 1, 0), 'LAMP_TURN', angle=50)
        else:
            k.box((-0.74, 3.745, -1.76), (0.74, 3.80, -1.50), 'PLASTIC', bevel=0.02)
            for x in np.linspace(-0.62, 0.62, 7):
                k.pad((x, 3.845, -1.63), (0.098, 0.060, 0.125), 'LAMP_TURN', e=(0.3, 0.4))
    k = part('marker_1')  # orange ones along the cab and the frame
    for z in (-1.70, -1.20):
        k.twin = True
        k.panel(round_(Z(z) - 0.045, 1.95, Z(z) + 0.045, 1.978, 0.012), 'LAMP_TURN', lift=0.012)
    for z in np.linspace(-0.85, 1.05, 5):
        k.box((1.232, 1.000, z - 0.045), (1.250, 1.028, z + 0.045), 'LAMP_TURN', bevel=0.006)
    k = part('marker_2')  # lines of diodes around the roof
    k.panel(shapely.box(-Z(-1.12), 2.940, Z(-1.12), 2.953), 'LED_DAY', lift=0.006, thick=0.008)
    k.twin = True
    k.panel(shapely.box(Z(-1.13), 1.45, Z(-1.117), 2.94), 'LED_DAY', lift=0.006, thick=0.008)
    k = part('marker_3')  # the same in the colour of the neon
    k.panel(shapely.box(-Z(-1.12), 2.938, Z(-1.12), 2.955), 'NEON', lift=0.006, thick=0.008)
    k.twin = True
    k.panel(shapely.box(Z(-1.13), 1.45, Z(-1.115), 2.94), 'NEON', lift=0.006, thick=0.008)
    k.panel(shapely.box(Z(-2.88), 1.272, Z(-1.12), 1.283), 'NEON', lift=0.008, thick=0.008)


def visors():
    for o, m in enumerate(('GLOSS', 'PAINT', 'CHROME', 'CARBON', 'GLOSS')):
        k = part('visor_%d' % o)
        deep = (0.20, 0.24, 0.24, 0.24, 0.30)[o]
        s = np.linspace(-1.33, 1.33, 90)
        low = 1 - 0.55 * np.abs(s / 1.33) ** 6
        top, n = skin(s, np.full(90, 2.975), 0.012)
        edge = top + np.stack([0 * s, -deep * 0.52 * low, -deep * 0.86 * low], 1)
        rows = [top + (edge - top) * q + np.array([0, 0.030 * np.sin(q * np.pi), -0.012 * np.sin(q * np.pi)]) for q in np.linspace(0, 1, 9)]
        under = [r + [0, -0.016, 0.010] for r in rows[::-1]]
        k.add(sheet(rows, (0, 6, -9)), m, angle=50), k.add(sheet(under, (0, 0, -2)), 'GLOSS' if o != 2 else 'CHROME', angle=50), k.add(sheet([rows[-1], under[0]], (0, 1, -20)), m)
        for x in (-0.80, 0.0, 0.80):
            p = front(x, 2.90)
            k.pipe([p, p + [0, 0.02, -0.10]], 0.011, 'GLOSS')
        if o == 4:  # with lamps in it
            for x in np.linspace(-0.78, 0.78, 7):
                i = np.argmin(np.abs(rows[5][:, 0] - x))
                k.turn([(0.0001, 0.012), (0.030, 0.010), (0.040, 0.0), (0.046, -0.02)], rows[5][i] + [0, 0.004, -0.010], (0, 0.62, -0.80), 'LED_DAY', sides=24)


def roof():
    for o in (1, 2, 3):  # box that leads the air
        k = part('roofbox_%d' % o)
        h, w = (0.34, 0.56, 0.44)[o - 1], (0.80, 0.86, 0.84)[o - 1]
        rows = []
        for z, q in zip(np.linspace(-2.28, -1.06, 26), np.linspace(0, 1, 26)):
            up = 3.715 + h * np.sin(min(q * 1.12, 1) * np.pi / 2) ** 0.95
            base = float(np.interp(z, [-2.45, -2.19, -1.06], [3.64, 3.70, 3.715])) - 0.02
            a = np.linspace(0, np.pi, 48)
            rows.append([(w * (0.86 + 0.14 * q) * np.sign(np.cos(t)) * abs(np.cos(t)) ** 0.30, base + (up - base) * np.sin(t) ** 0.34, z) for t in a])
        k.add(sheet(rows, (0, 9, -5)), 'PAINT', angle=60)
        k.add(sheet([rows[-1], [np.array([p[0] * 0.95, max(p[1] - 0.03, 3.69), p[2] + 0.004]) for p in rows[-1]]], (0, 3.8, 9)), 'PAINT')
        k.add(sheet([[(x, y, -1.10) for x in np.linspace(-w * 0.96, w * 0.96, 4)] for y in (3.70, 3.70 + h * 0.96)], (0, 3.8, 9)), 'PLASTIC')
        if o == 3:  # a lit sign on it
            f = frame((0, 3.715 + 0.30, -2.24), (-1, 0, 0), (0, 0.97, 0.20))
            k.add(put(box((-0.66, -0.13, -0.10), (0.66, 0.13, 0.0), 0.03), f), 'GLOSS')
            k.plate(letters('SCANIA V8', 0.15, 1.1, 0.14), (f[0], f[1]), 0.012, 'NEON')
    for o, xs in ((1, (-0.52, 0.52)), (2, (-0.74, -0.48, 0.48, 0.74))):  # trumpets
        k = part('trumpets_%d' % o)
        for i, x in enumerate(xs):
            l, y = 0.72 - 0.12 * (i % 2), 3.800
            k.add(hoop([(0.016, 0), (0.019, l * 0.5), (0.030, l * 0.78), (0.056, l * 0.94), (0.092, l), (0.094, l + 0.004), (0.088, l), (0.050, l * 0.92), (0.020, l * 0.70)], frame((x, y, -1.38), (-1, 0, 0), (0, 1, 0)), 48), 'CHROME', angle=60)
            k.pad((x, y, -1.33), (0.050, 0.045, 0.06), 'CHROME', e=(0.8, 0.7))
            for z in (-1.50, -1.80):
                k.pipe([(x, 3.69, z), (x, y - 0.01, z)], 0.012, 'CHROME')
    for o in (1, 2):  # aerials, flags
        k = part('antenna_%d' % o)
        for s in (-1, 1):
            a = np.array([s * 0.98, 3.50, -1.98])
            k.turn([(0.001, 0.05), (0.018, 0.045), (0.024, 0.0)], a, (0, 1, 0), 'GLOSS')
            line = [a + np.array([s * 0.02 * q, 1.10 * q, 0.34 * q ** 2]) for q in np.linspace(0, 1, 24)]
            k.pipe(line, np.linspace(0.0075, 0.0030, 24), 'GLOSS', sides=10)
            if o == 2:  # the Greek flag: nine stripes and the cross
                t0 = a + [s * 0.016, 0.72, 0.17]
                wave = lambda u, v: t0 + np.array([0.022 * np.sin(u * 7) * u * 2, v * 0.30 - 0.05 * u, 0.02 + u * 0.46])
                for i in range(9):
                    for half in (0, 1):
                        m = 'NEON' if False else ('CALIPER' if i % 2 == 0 else 'SYMBOL')
                        u0, u1 = (0, 0.37) if half == 0 else (0.37, 1)
                        if half == 0 and i >= 4:
                            continue
                        g = [[wave(u, v) for u in np.linspace(u0, u1, 14)] for v in np.linspace(i / 9, (i + 1) / 9, 3)]
                        k.add(sheet(g, (9, 4, 0)), m, angle=60), k.add(sheet(g, (-9, 4, 0)), m, angle=60)
                for (u0, u1, v0, v1, m) in ((0, 0.148, 4 / 9, 6 / 9, 'CALIPER'), (0.222, 0.37, 4 / 9, 6 / 9, 'CALIPER'), (0, 0.148, 7 / 9, 1, 'CALIPER'), (0.222, 0.37, 7 / 9, 1, 'CALIPER'), (0, 0.37, 6 / 9, 7 / 9, 'SYMBOL'), (0.148, 0.222, 4 / 9, 6 / 9, 'SYMBOL'), (0.148, 0.222, 7 / 9, 1, 'SYMBOL')):
                    g = [[wave(u, v) for u in np.linspace(u0, u1, 6)] for v in np.linspace(v0, v1, 4)]
                    k.add(sheet(g, (9, 4, 0)), m, angle=60), k.add(sheet(g, (-9, 4, 0)), m, angle=60)


def behind():
    for o in range(1, 5):  # stacks behind the cab
        k = part('stacks_%d' % o)
        m = 'GLOSS' if o == 4 else 'CHROME'
        r = 0.085 if o != 3 else 0.062
        xs = {1: (1.02,), 2: (-1.02, 1.02), 3: (-1.06, -0.88, 0.88, 1.06), 4: (-1.02, 1.02)}[o]
        for x in xs:
            s, top = np.sign(x), 3.98 if abs(x) > 1 else 3.80
            k.pipe([(x, 1.08, -0.90), (x, top - 0.20, -0.90), (x, top - 0.06, -0.885), (x + s * 0.01, top + 0.06, -0.80), (x + s * 0.02, top + 0.11, -0.70)], r, m, n=44, sides=40)
            k.pipe([(x + s * 0.019, top + 0.105, -0.715), (x + s * 0.020, top + 0.1105, -0.6985)], r * 0.90, 'PLASTIC', sides=36)
            k.turn([(r * 1.02, 0), (r * 1.28, 0.02), (r * 1.28, 1.02), (r * 1.02, 1.04)], (x, 1.52, -0.90), (0, 1, 0), m, sides=40)
            for i in range(9):  # holes of the shield
                for a in np.linspace(0.2, np.pi - 0.2, 5):
                    d = np.array([np.cos(a), 0, np.sin(a)])
                    k.turn([(0.0001, 0.0008), (0.011, 0.0006), (0.012, -0.002)], np.array([x, 1.62 + i * 0.105, -0.90]) + d * r * 1.28, d, 'PLASTIC', sides=12)
            for y in (1.30, 2.75):
                k.box((x - r - 0.01, y, -1.03), (x + r + 0.01, y + 0.035, -0.90 + r + 0.008), 'GLOSS', bevel=0.008)
    k = part('deck_1')  # bright tread plate with a rail
    k.box((-1.16, 1.070, -0.98), (1.16, 1.095, 0.80), 'CHROME', bevel=0.008)
    for x in np.arange(-1.10, 1.12, 0.055):
        for z in np.arange(-0.93, 0.78, 0.075):
            k.box((x - 0.018, 1.094, z - 0.004), (x + 0.018, 1.0985, z + 0.004), 'CHROME', bevel=0)
    k = part('deck_2')  # rack with working lamps
    for x in (-0.92, 0.92):
        k.pipe([(x, 1.05, -0.86), (x, 2.55, -0.86), (x * 0.93, 2.70, -0.86), (0, 2.72, -0.86)], 0.030, 'GLOSS', n=50)
    for y in (1.55, 2.05):
        k.pipe([(-0.92, y, -0.86), (0.92, y, -0.86)], 0.022, 'GLOSS')
    for x in (-0.60, -0.20, 0.20, 0.60):
        k.lamp((x, 2.58, -0.77), 0.085, (0, -0.25, 1), shell='GLOSS', light='LAMP_REVERSE')
    k = part('deck_3')  # box for tools
    k.box((-0.95, 1.075, -0.94), (0.95, 1.72, -0.40), 'ALU', bevel=0.03)
    for x in (-0.48, 0.48):
        k.box((x - 0.43, 1.13, -0.404), (x + 0.43, 1.66, -0.388), 'ALU', bevel=0.010), k.box((x - 0.05, 1.38, -0.390), (x + 0.05, 1.43, -0.372), 'GLOSS', bevel=0.008)
    for o in (1, 2, 3):  # the end of the frame
        k = part('rear_%d' % o)
        k.box((-1.20, 0.62, 2.74), (1.20, 0.80, 2.82), {1: 'CHROME', 2: 'PAINT', 3: 'GLOSS'}[o], bevel=0.02)
        for s in (-1, 1):
            if o < 3:
                for i, m in enumerate(('LAMP_REAR', 'LAMP_REAR', 'LAMP_TURN', 'LAMP_REVERSE')[:4 if o == 2 else 3]):
                    c = (s * (1.10 - 0.165 * i), 0.71, 2.822)
                    k.turn([(0.066, -0.01), (0.072, 0.008), (0.064, 0.014), (0.060, 0.006)], c, (0, 0, 1), 'CHROME'), k.turn([(0.0001, 0.018), (0.040, 0.014), (0.060, 0.004)], c, (0, 0, 1), m, angle=50)
            else:
                a, b = sorted((s * 0.30, s * 1.16))
                k.box((a, 0.725, 2.815), (b, 0.765, 2.832), 'LAMP_REAR', bevel=0.006), k.box((a, 0.665, 2.815), (b, 0.690, 2.830), 'LAMP_TURN', bevel=0.006)
    k = part('rear_0')
    k.box((-1.12, 0.66, 2.76), (1.12, 0.74, 2.80), 'SHELL', bevel=0.01)
    for s in (-1, 1):
        a, b = sorted((s * 0.72, s * 1.18))
        k.box((a, 0.64, 2.78), (b, 0.78, 2.84), 'GLOSS', bevel=0.015)
        for i, m in enumerate(('LAMP_REAR', 'LAMP_REAR', 'LAMP_TURN', 'LAMP_REVERSE')):
            c = s * (1.125 - 0.112 * i)
            k.box((c - 0.050, 0.66, 2.835), (c + 0.050, 0.76, 2.850), m, bevel=0.008)
    for o in range(4):  # flaps behind the twins
        k = part('flaps_%d' % o)
        for s in (-1, 1):
            x0, x1 = sorted((s * 0.60, s * 1.24))
            k.box((x0, 0.22, 2.515), (x1, 0.80, 2.527), {0: 'RUBBER', 1: 'RUBBER', 2: 'SYMBOL', 3: 'RUBBER'}[o], bevel=0.003)
            f = frame((s * 0.92, 0.50, 2.527), (1, 0, 0), (0, 1, 0))
            if o in (1, 2):
                k.plate(letters('SCANIA', 0.085, 1.1, 0.12), f, 0.003, 'SYMBOL' if o == 1 else 'REFLECTOR')
            if o == 3:
                k.box((x0, 0.22, 2.526), (x1, 0.33, 2.534), 'CHROME', bevel=0.004), k.plate(letters('V8', 0.20, 1.1), f, 0.003, 'CHROME')
    for o in (1, 2, 3):  # covers of the mudguards
        k = part('guards_%d' % o)
        e = np.radians(np.linspace(4, 176, 60))
        for s in (-1, 1):
            rows = [[(s * x, RADIUS + (0.625 - d) * np.sin(q), AXLE + (0.655 - d) * np.cos(q)) for x, d in ((0.585, 0.045), (0.600, 0.008), (0.625, 0), (0.92, -0.014), (1.222, 0), (1.250, 0.010), (1.262, 0.050))] for q in e]
            k.add(sheet(rows, (s * 0.92, 9, AXLE)), {1: 'PAINT', 2: 'CHROME', 3: 'CARBON'}[o], angle=50)


def flanks():
    shape = poly((-0.985, 0.385), (1.10, 0.385), (1.10, 0.50), (1.245, 0.985), (-0.985, 0.985), r=0.05)
    for o in range(5):  # 0 panels of the factory, 1 bright tanks, 2 tanks in the body colour, 3 carbon panels, 4 panels with lights and steps
        k = part('tanks_%d' % o)
        k.twin = True
        if o in (1, 2):
            m = 'CHROME' if o == 1 else 'PAINT'
            a = np.linspace(0, 2 * np.pi, 72, endpoint=False)
            f = lambda q, e: np.sign(q) * np.abs(q) ** e
            for z0, z1 in ((-0.93, 0.28), (0.36, 1.12)):
                ring = lambda g, z: [(0.875 + 0.345 * g * f(np.cos(t), 0.55), 0.685 + 0.300 * g * f(np.sin(t), 0.55), z) for t in a]
                k.add(sb.out(bc.extrude([ring(0.02, z0 - 0.022), ring(0.80, z0 - 0.020), ring(0.96, z0 - 0.008), ring(1, z0 + 0.012), ring(1, z1 - 0.012), ring(0.96, z1 + 0.008), ring(0.80, z1 + 0.020), ring(0.02, z1 + 0.022)])), m, angle=50)
                for z in (z0 + 0.18, z1 - 0.18):
                    k.add(sb.out(bc.extrude([ring(1.012, z - 0.03), ring(1.016, z - 0.026), ring(1.016, z + 0.026), ring(1.012, z + 0.03)])), 'GLOSS', angle=50)
            k.turn([(0.0001, 0.035), (0.050, 0.033), (0.056, 0.0)], (1.02, 0.965, -0.60), (0.3, 1, 0), 'GLOSS')
            k.box((0.60, 0.985, -0.95), (1.20, 1.010, 1.10), 'ALU', bevel=0.006)
        else:
            f = frame((1.225, 0, 0), (0, 0, -1), (0, 1, 0))
            q = mirror(shape)
            k.plate(q.difference(round_(-0.02, 0.50, 0.005, 0.99, 0)), f, 0.022, {0: 'PAINT', 3: 'CARBON', 4: 'PAINT'}[o], h=0.05)
            k.plate(round_(-1.09, 0.345, 0.975, 0.385, 0.01), f, 0.018, 'PLASTIC')
            k.box((0.60, 0.965, -0.98), (1.235, 1.000, 1.12), 'ALU' if o != 3 else 'GLOSS', bevel=0.008)
            k.box((0.62, 0.42, -0.93), (1.20, 0.95, 0.20), 'ALU', bevel=0.05)  # the tank behind it
            if o == 4:
                k.box((1.235, 0.480, -0.92), (1.252, 0.492, 1.05), 'NEON', bevel=0.003), k.box((1.10, 0.352, -0.90), (1.345, 0.380, 0.95), 'CHROME', bevel=0.010)
    for o, m in ((1, 'CHROME'), (2, 'GLOSS'), (3, 'CHROME')):  # rails along the sides
        k = part('siderail_%d' % o)
        k.twin = True
        for y in (0.60, 0.44) if o != 3 else (0.50,):
            k.pipe([(1.20, y, -1.04), (1.285, y, -0.98), (1.300, y, -0.90), (1.300, y, 1.00), (1.285, y, 1.08), (1.20, y, 1.13)], 0.030 if o != 3 else 0.045, m, n=60, sides=26)
        for z in (-0.70, 0.05, 0.80):
            k.pipe([(1.18, 0.52, z), (1.30, 0.52, z)], 0.016, 'GLOSS')
        if o == 3:
            for z in np.linspace(-0.85, 0.95, 10):
                k.turn([(0.0001, 0.012), (0.014, 0.010), (0.020, 0.0)], (1.344, 0.50, z), (1, 0, 0), 'LAMP_TURN', sides=18)


def details():
    for o, m in ((1, 'CHROME'), (2, 'PAINT'), (3, 'CARBON')):
        for s, n in ((-1, 'l'), (1, 'r')):
            k = part('mirrors_%d_m%s' % (o, n), 'mirror_' + n)
            for y0, y1 in ((2.28, 2.705), (2.045, 2.245)):
                h = (y0 + y1) / 2
                k.pad((s * 1.435, h, -2.926), (0.123, (y1 - y0) / 2 + 0.005, 0.082), m, e=(0.55, 0.30), sides=48)
    Zs = lambda a, b: (Z(a), Z(b))
    sides = lambda q: shapely.union_all([q, mirror(q)])
    gone = sides(round_(car.DOORGLASS.bounds[0] - 0.03, car.DOORGLASS.bounds[1] - 0.03, car.DOORGLASS.bounds[2] + 0.03, car.DOORGLASS.bounds[3] + 0.03, 0.05))
    dark = sides(round_(Z(-1.79), 2.03, Z(-1.20), 2.62, 0.03))
    keep = lambda q: q.difference(gone).difference(dark).difference(sides(car.ARCH.buffer(0.07)))
    seam = sides(round_(car.DOOR[0] - 0.005, car.DOOR[1] - 0.005, car.DOOR[2] + 0.005, car.DOOR[3] + 0.005, 0.045).exterior.buffer(0.006))
    door = sides(shapely.box(*car.DOOR))

    def paint(o, shapes):
        k, l, r = part('stripes_%d' % o), part('stripes_%d_dl' % o, 'door_l'), part('stripes_%d_dr' % o, 'door_r')
        for q, m in shapes:
            q = keep(q).difference(seam)
            k.panel(q.difference(door), m, lift=0.0022, thick=0)
            d = q.intersection(door)
            l.panel(d.intersection(shapely.box(-9, 0, 0, 9)), m, lift=0.0022, thick=0), r.panel(d.intersection(shapely.box(0, 0, 9, 9)), m, lift=0.0022, thick=0)
    e = END - 0.01
    band = lambda f, w0, w1, m: (sides(shapely.LineString([(s, f(s)) for s in np.linspace(1.42, e, 60)]).buffer(1e-4).union(shapely.Polygon([(s, f(s) - w0) for s in np.linspace(1.42, e, 60)] + [(s, f(s) + w1) for s in np.linspace(e, 1.42, 60)]))), m)
    low = lambda s: 1.50 + 0.10 * (s - 1.42) ** 2
    paint(1, [band(low, 0.05, 0.05, 'SYMBOL'), band(lambda s: low(s) + 0.16, 0.022, 0.022, 'SYMBOL')])
    paint(2, [band(lambda s: low(s) + 0.05, 0.10, 0.10, 'GLOSS'), band(lambda s: low(s) + 0.20, 0.018, 0.018, 'REFLECTOR'), band(lambda s: low(s) - 0.10, 0.018, 0.018, 'REFLECTOR')])
    tongue = [(1.42, 1.36)]
    for i in range(6):
        tongue += [(1.72 + i * 0.24, 1.92 + 0.10 * (i % 2) + 0.03 * i), (1.66 + i * 0.245, 1.55 + 0.03 * i)]
    fire = shapely.Polygon(tongue + [(e, 1.80), (e, 1.50), (2.4, 1.36)]).buffer(0).buffer(0.03).buffer(-0.05).buffer(0.02)
    paint(3, [(sides(fire), 'GLOSS'), (sides(fire.buffer(-0.035)), 'REFLECTOR')])
    paint(4, [band(lambda s: 1.375 + i * 0.062, 0.0155, 0.0155, 'SYMBOL') for i in range(9)])
    gold = [band(lambda s: low(s) + 0.10 * np.sin((s - 1.42) * 3.4) + d, 0.009, 0.009, 'CHROME') for d in (0, 0.05, 0.10)]
    paint(5, gold + [(shapely.box(-1.30, 2.885, 1.30, 2.91), 'CHROME')])
    sky = shapely.box(-e, 3.10, e, 3.30)
    paint(6, [(sky, 'GLOSS'), (shapely.box(-e, 3.06, e, 3.075), 'CHROME'), (shapely.box(-e, 3.325, e, 3.34), 'CHROME'), band(low, 0.13, 0.13, 'GLOSS')])
    for o, word in ((1, 'HELLAS'), (2, 'V8 POWER'), (3, 'ATHENS')):  # board behind the windscreen
        k = part('sign_%d' % o)
        f = frame((0.0, 2.135, -3.045), (-1, 0, 0), (0, 0.97, 0.23))
        k.add(put(box((-0.36, -0.065, -0.02), (0.36, 0.065, 0.0), 0.010), f), 'GLOSS')
        k.plate(letters(word, 0.080, 1.0, 0.14), f, 0.004, 'LED_DAY' if o != 2 else 'NEON')
    for o in (1, 2, 3):  # covers of the nuts
        for w, m in (('fl', -1), ('fr', 1), ('rl', -1), ('rr', 1)):
            k = part('nuts_%d_%s' % (o, w), 'wheel_' + w)
            fr = w[0] == 'f'
            x0 = float(sb.rim_face(fr, np.array(0.1675))) + (0 if fr else sb.SPLIT)
            for i in range(10):
                q = i * np.pi / 5 + 0.314
                prof = {1: [(0.0215, 0.002), (0.0205, 0.030), (0.012, 0.060), (0.001, 0.100)], 2: [(0.0215, 0.002), (0.0210, 0.036), (0.016, 0.043), (0.001, 0.045)], 3: [(0.0215, 0.002), (0.0215, 0.042), (0.014, 0.050), (0.001, 0.052)]}[o]
                t = e46.place(e46.turned([(0.001, 0.002)] + prof, 20), (x0, 0.1675 * np.cos(q), 0.1675 * np.sin(q)), (1, 0, 0))
                k.add(t if m > 0 else (t * [-1, 1, 1])[:, ::-1], {1: 'CHROME', 2: 'REFLECTOR', 3: 'GLOSS'}[o], angle=40)
    for o in (1, 2, 3):
        for w, m in (('fl', -1), ('fr', 1), ('rl', -1), ('rr', 1)):
            k = part('rim%d_%s' % (o, w), 'wheel_' + w)
            for t, mat in sb.rim(w[0] == 'f', o):
                t = t if w[0] == 'f' else sb.twin(t)
                k.add(t if m > 0 else (t * [-1, 1, 1])[:, ::-1], mat, angle=35)
    k = part('neon')  # tubes below the truck
    for s in (-1, 1):
        k.pipe([(s * 0.98, 0.335, -0.95), (s * 0.98, 0.335, 1.10)], 0.016, 'NEON', sides=12)
    k.pipe([(-0.85, 0.285, -3.12), (0.85, 0.285, -3.12)], 0.016, 'NEON', sides=12), k.pipe([(-0.5, 0.70, 2.72), (0.5, 0.70, 2.72)], 0.014, 'NEON', sides=12)


WHOLE, WHITE = None, [0, 0]


def bake(a):
    name, (items, on), zero, rays = a
    p, n = (np.concatenate([i[j] for i in items]) for j in (0, 1))
    m = np.concatenate([np.full(len(i[0]), MAT[i[2]]) for i in items])
    key = np.concatenate([np.round(p.reshape(-1, 3) / 2e-5), np.round(n.reshape(-1, 3) * 512), np.repeat(m, 3)[:, None]], 1).astype(np.int64)
    _, first, inv = np.unique(key, axis=0, return_index=True, return_inverse=True)
    t = inv.reshape(-1, 3)
    vp, vn, vm = p.reshape(-1, 3)[first], n.reshape(-1, 3)[first], np.repeat(m, 3)[first]
    wheel = bool(on and on.startswith('wheel'))
    lo, hi = vp.min(0) + zero - 1.2, vp.max(0) + zero + 1.2
    around = [q[((q.max(1) > lo) & (q.min(1) < hi)).all(1)] for k, q in WHOLE.items() if k != on or wheel]
    if on and on.startswith('mirror'):
        around = []
    T = np.concatenate(around + [(p + zero).astype(np.float32)])
    b, l, o = raytrace.build_bvh(T)
    v = raytrace.sky_visibility(b, l, T[o], np.zeros(len(T), np.float32), (vp + zero + vn * 0.003).astype(np.float32), vn.astype(np.float32), raytrace.cosine_directions(rays), 0.0, np.array([-1.25, 1.25, -3.35, 2.85], np.float32))
    low = v[:, 0]
    if wheel:
        r = np.round(np.linalg.norm(vp[:, 1:], axis=1) / 0.012).astype(int) * 64 + np.clip(np.round((vp[:, 0] + 0.4) / 0.03), 0, 31).astype(int)
        u, i = np.unique(r, return_inverse=True)
        low = (np.bincount(i, low) / np.bincount(i))[i]
    w = np.zeros(len(vp), bt.VERTEX)
    w['p'], w['n'] = vp, np.round(np.clip(bt.octahedral(vn), -1, 1) * 32767)
    lit = np.round(np.sqrt(np.clip(low, 0, 1)) * 255)
    w['c'] = np.stack([lit, vm, np.zeros(len(vp)), lit], 1)
    w['a'][vm == MAT['SYMBOL']] = WHITE  # one colour, no print
    w['b'] = bt.octahedral(vn if wheel else v[:, 1:4])
    return name, t, w, zero


def main():
    global WHOLE
    rays = int(sys.argv[1]) if len(sys.argv) > 1 else 48
    for f in (grilles, names, bars, lights, visors, roof, behind, flanks, details):
        f()
    import json
    q = json.load(open(os.path.join(e46.ROOT, 'assets', 'textures', 'scania_symbols.json')))['WHITE']
    WHITE[:] = (q[0] + q[2]) / 2, (q[1] + q[3]) / 2
    bt.CAR = car.OUT
    parts = bt.read_car()
    WHOLE = {n: (q[0]['p'][q[1]] + q[2]).astype(np.float32) for n, q in parts.items() if len(q[1]) and not n.endswith('_glass') and not n.startswith('needle') and n != 'steering'}
    todo = [(n, (k.items, k.on), parts[k.on][2] if k.on and k.on.startswith('wheel') else np.zeros(3), rays) for n, k in P.items() if k.items]
    records, vb, ib, nv, ni = [], [], [], 0, 0
    with Pool(4) as pool:
        for name, t, w, zero in pool.imap(bake, todo, 1):
            records.append(struct.pack('<48s48s4I3f3f4f', name.encode(), b'', ni, t.size, nv, len(w), *w['p'].min(0), *w['p'].max(0), *zero, 0))
            vb.append(w.tobytes()), ib.append(t.astype('<u4').tobytes())
            nv, ni = nv + len(w), ni + t.size
    with open(os.path.join(car.OUT, 'tuning.gcm'), 'wb') as f:
        f.write(struct.pack('<5I', 0x4D534347, 1, len(records), nv, ni) + b''.join(records) + b''.join(vb) + b''.join(ib))
    factory = sum(len(i[0]) for n, k in P.items() for i in k.items if '_0' in n)
    print(len(records), 'pieces,', ni // 3, 'triangles,', factory, 'of them of the factory, %.1f MB' % (os.path.getsize(os.path.join(car.OUT, 'tuning.gcm')) / 1e6))


if __name__ == '__main__':
    main()
