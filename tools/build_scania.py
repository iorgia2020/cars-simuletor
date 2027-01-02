"""Makes the Scania R 730 V8 of the game: a two-axle tractor with a high sleeper cab. Own shapes (tools/scania_body.py), no model of anybody else.
Writes game/data/cars/scania_r730_2014/car.gcm; what can be mounted on it: tools/build_scania_parts.py.  build_scania.py [rays per point]"""
import os
import sys

import numpy as np
import shapely

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import scania_body as sb  # noqa: E402
from scania_body import AXLE, BACK, END, RADIUS, Kit, bc, box, cab, e46, frame, hoop, on_skin, out, poly, put, round_, s_of_x, s_of_z, sheet, skin, smart_cabin, spline, tube, turned  # noqa: E402
import symbols  # noqa: E402

NAME = 'scania_r730_2014'
OUT = os.path.join(e46.ROOT, 'game', 'data', 'cars', NAME)
EYE = np.array([-0.600, 2.420, -1.960])
HUB, AXIS, BIG = np.array([-0.600, 2.030, -2.470]), np.array([0, 0.5000, 0.8660]), 1.26
FACE = frame((-0.600, 2.155, -2.800), (1, 0, 0), (0, 1, -0.42))
PIXEL = 0.400 / 1280
DIALS = {'needle_rpm': (430, 262, 180, 130, 12, 4), 'needle_speed': (850, 262, 180, 130, 20, 2), 'needle_fuel': (150, 300, 78, 60, 4, 2), 'needle_oil': (1130, 300, 78, 60, 4, 2)}
PIVOTS = {n: np.array([(d[0] - 640) * PIXEL, (268 - d[1]) * PIXEL, 0]) @ FACE[0] + FACE[1] for n, d in DIALS.items()}
LAMP = (0.865, 0.90, 1.345, 1.235)  # headlamp on the skin
Z = s_of_z
DOOR = (Z(-2.900), 1.290, Z(-1.870), 2.850)
DOORGLASS = poly((Z(-2.80), 2.00), (Z(-1.965), 2.00), (Z(-1.965), 2.745), (Z(-2.66), 2.745), (Z(-2.80), 2.42), r=0.05)
ARCH = shapely.affinity.scale(shapely.Point(Z(-AXLE), RADIUS).buffer(1, 48), 0.655, 0.655)
GRILLE = (-0.700, 0.965, 0.700, 1.600)
FLAP = (-0.838, 0.880, 0.838, 1.885)
SCREEN = poly((-1.215, 1.960), (1.215, 1.960), (1.165, 2.800), (-1.165, 2.800), r=0.07)


def skin_(k):
    """Panels of the cab."""
    g = 0.0035
    door = round_(DOOR[0] + g, DOOR[1] + g, DOOR[2] - g, DOOR[3] - g, 0.045)
    hole = round_(DOOR[0] - g, DOOR[1] - g, DOOR[2] + g, DOOR[3] + g, 0.045)
    lamp = round_(*LAMP, 0.05)
    flap, flap_ = round_(FLAP[0] + g, FLAP[1] + g, FLAP[2] - g, FLAP[3] - g, 0.03), round_(FLAP[0] - g, FLAP[1] - g, FLAP[2] + g, FLAP[3] + g, 0.03)
    locker, locker_ = round_(Z(-1.78) + g, 1.34, Z(-1.10), 1.80, 0.03), round_(Z(-1.78) - g, 1.34 - 2 * g, Z(-1.10) + 2 * g, 1.80 + 2 * g, 0.03)
    # front bumper: around the corner up to the wheel
    low = shapely.box(-Z(-2.56), 0.33, Z(-2.56), 0.872).difference(ARCH).difference(shapely.affinity.scale(ARCH, -1, 1, origin=(0, 0)))
    mouth = poly((-0.72, 0.475), (0.72, 0.475), (0.78, 0.700), (-0.78, 0.700), r=0.03)
    fog = poly((0.865, 0.520), (1.290, 0.520), (1.260, 0.715), (0.890, 0.715), r=0.035)
    fogs = shapely.union_all([fog, shapely.affinity.scale(fog, -1, 1, origin=(0, 0))])
    k.panel(low.buffer(-0.02).buffer(0.02).difference(mouth).difference(fogs), 'PAINT', 'bumper_f', h=0.035)
    k.panel(round_(-0.80, 0.30, 0.80, 0.345, 0.01), 'PLASTIC', 'bumper_f', 0.004)
    k.panel(mouth.buffer(0.01), 'GLOSS', 'bumper_f', -0.060, 0)
    for v in (0.535, 0.588, 0.641):
        k.panel(round_(-0.742, v - 0.010, 0.742, v + 0.010, 0.008), 'GLOSS', 'bumper_f', -0.010, 0.03)
    for s in (-1, 1):
        f = shapely.affinity.scale(fog, s, 1, origin=(0, 0))
        k.panel(f.buffer(0.01), 'GLOSS', 'bumper_f', -0.050, 0)
        k.panel(f.buffer(-0.002), 'HEADGLASS', 'bumper_f', 0.002, 0)
        for d, light in ((0.985, 'LED_LOW'), (1.165, 'LAMP_TURN')):
            p, n = skin(np.array([s * d]), np.array([0.618]), -0.012)
            k.lamp(p[0], 0.058, n[0] * [1, 0, 1], 'bumper_f', 'GLOSS', light, deep=0.05)
    # the whole cab without its openings
    side = shapely.union_all([hole, locker_, ARCH, lamp, shapely.box(Z(-3.2) if False else 1.40, 0.30, END + 1, 0.47)])
    both = shapely.union_all([side, shapely.affinity.scale(side, -1, 1, origin=(0, 0))])
    shell = shapely.box(-END + 0.002, 0.876, END - 0.002, sb.TOP).difference(both).difference(flap_).difference(SCREEN.buffer(0.012))
    roofbox = shapely.box(-END, 2.895, END, 2.902)
    k.panel(shell.difference(roofbox), 'PAINT', h=0.034)
    k.panel(roofbox.buffer(0.02), 'GLOSS', lift=-0.012, thick=0)
    k.panel(SCREEN.buffer(0.016).difference(SCREEN.buffer(-0.030)), 'GLOSS', lift=-0.004, thick=0.03)
    k.panel(SCREEN.buffer(-0.028), 'WINDSCREEN', lift=-0.006, thick=0)
    k.panel(round_(Z(-1.78) + g, 2.05, Z(-1.22), 2.60, 0.05), 'GLOSS', lift=0.003, both=True)  # dark field behind the door, as on the real one
    for s, p in ((1, 'body'), (-1, 'trunk')):  # the locker on the left opens
        k.panel(shapely.affinity.scale(locker, s, 1, origin=(0, 0)), 'PAINT', p)
        a, n = skin(np.array([s * Z(-1.44)]), np.array([1.40]), 0.006)
        k.box(a[0] - [0.006, 0.014, 0.075], a[0] + [0.006, 0.014, 0.075], 'GLOSS', p, 0.005)
    # roof: from the last ring of the walls to the middle line
    s = np.linspace(-END, END, 260)
    edge = skin(s, np.full(260, sb.TOP))[0]
    edge = np.r_[edge, [edge[-1] * [0.6, 1, 1], edge[-1] * [0.2, 1, 1], edge[0] * [0.2, 1, 1], edge[0] * [0.6, 1, 1], edge[0]]]
    mid = np.array([0, 3.715, -1.55])
    rows = [mid + (edge - mid) * [q, 1, q] + [0, 0.045 * (1 - q * q), 0] for q in np.linspace(1, 0.001, 14)]
    k.add(sheet(rows, (0, 9, -1.5)), 'PAINT', angle=60)
    back = skin(np.full(60, END), np.linspace(0.90, sb.TOP, 60))[0]  # wall at the back
    k.add(sheet([[(p[0] * q, p[1], BACK + 0.030 * (1 - q ** 8)) for q in np.linspace(-1, 1, 31)] for p in back], (0, 2, 9)), 'PAINT', angle=40)
    for y in np.arange(1.25, 3.3, 0.34):
        k.box((-0.95, y, BACK + 0.02), (0.95, y + 0.05, BACK + 0.045), 'PAINT', bevel=0.012)
    # doors
    k.twin = True
    k.panel(door.difference(DOORGLASS.buffer(0.012)), 'PAINT', 'door_r', thick=0.035)
    k.panel(DOORGLASS.buffer(0.014).difference(DOORGLASS.buffer(-0.012)), 'RUBBER', 'door_r', -0.003, 0.025)
    k.panel(DOORGLASS.buffer(-0.010), 'WINDOW', 'door_r', -0.008, 0)
    a = skin(np.array([Z(-2.02)]), np.array([1.80]), 0.0)[0][0]
    k.box(a + [-0.004, -0.030, -0.105], a + [0.004, 0.030, 0.105], 'GLOSS', 'door_r', 0.006)
    k.pipe([a + [0.004, 0.006, -0.095], a + [0.034, 0.008, -0.070], a + [0.036, 0.008, 0.050], a + [0.006, 0.006, 0.080]], 0.0105, 'PAINT', 'door_r', n=24)
    k.panel(round_(Z(-2.88), 1.33, Z(-1.89), 1.395, 0.02), 'PLASTIC', 'door_r', 0.008)
    # steps before the wheel, grip bars, mudguard
    for y in (0.52, 0.86):
        k.panel(round_(Z(-3.0), y, Z(-2.56), y + 0.19, 0.03), 'PLASTIC', lift=0.003 if y < 0.8 else 0.004, thick=0.02)
        k.box((1.02, y + 0.005, -2.97), (1.236, y + 0.030, -2.58), 'ALU', bevel=0.006)
    k.pipe([(1.232, 1.42, -1.845), (1.262, 1.48, -1.840), (1.262, 2.20, -1.840), (1.232, 2.26, -1.845)], 0.0135, 'PLASTIC', n=30)
    lip = ARCH.buffer(0.012).difference(ARCH.buffer(-0.045)).intersection(shapely.box(0, 0.47, END, 2))
    k.panel(lip, 'PLASTIC', lift=0.020, thick=0.05)
    e = np.radians(np.linspace(-12, 192, 50))
    k.add(sheet([[(x, RADIUS + 0.625 * np.sin(q), -AXLE + 0.625 * np.cos(q)) for x in np.linspace(0.84, 1.222, 5)] for q in e], (1.03, RADIUS, -AXLE)), 'PLASTIC', angle=60)
    k.add(sheet([[(x, RADIUS + 0.640 * np.sin(q), -AXLE + 0.640 * np.cos(q)) for x in np.linspace(0.84, 1.20, 5)] for q in e], (1.0, 9, -AXLE)), 'PLASTIC', angle=60)
    k.twin = False
    # a dark skin behind the joints
    line = shapely.union_all([flap_.exterior.buffer(0.022), hole.exterior.buffer(0.022), locker_.exterior.buffer(0.022), shapely.box(-END + .01, 0.862, END - .01, 0.890)])
    line = shapely.union_all([line, shapely.affinity.scale(line, -1, 1, origin=(0, 0))]).difference(both.buffer(-0.02) if False else shapely.union_all([ARCH, shapely.affinity.scale(ARCH, -1, 1, origin=(0, 0))]))
    k.panel(line.difference(lamp).difference(shapely.affinity.scale(lamp, -1, 1, origin=(0, 0))), 'RUBBER', lift=-0.016, thick=0)
    flapped(k, flap)
    lamps(k, lamp)


def flapped(k, flap):
    """The flap at the front: it turns up around its upper edge. The bars of the grille are parts that can be exchanged."""
    grille = round_(*GRILLE, 0.05)
    k.panel(flap.difference(grille), 'PAINT', 'hood', thick=0.03)
    k.panel(grille.buffer(0.01), 'GLOSS', 'hood', -0.075, 0)
    k.panel(grille.difference(grille.buffer(-0.016)), 'GLOSS', 'hood', 0.003, 0.08)


def lamps(k, lamp):
    for s in (-1, 1):
        q = shapely.affinity.scale(lamp, s, 1, origin=(0, 0))
        k.panel(q.buffer(0.012), 'LAMP_INSIDE', lift=-0.105, thick=0, h=0.03)
        k.panel(q.buffer(0.004).difference(q.buffer(-0.010)), 'GLOSS', lift=-0.001, thick=0.10)
        k.panel(q.buffer(-0.006), 'HEADGLASS', lift=0.001, thick=0, h=0.03)
        for d, v, r, light in ((0.965, 1.072, 0.066, 'LED_LOW'), (1.125, 1.072, 0.058, 'LED_HIGH')):
            p = skin(np.array([s * d]), np.array([v]), -0.040)[0][0]
            k.lamp(p, r, (s * (0.10 if d < 1 else 0.28), 0, -1), 'body', 'CHROME', light, deep=0.05)
        k.panel(shapely.affinity.scale(poly((0.885, 0.925), (1.270, 0.925), (1.325, 1.215), (1.303, 1.215), (1.253, 0.947), (0.885, 0.947), r=0.003), s, 1, origin=(0, 0)), 'LED_DAY', lift=-0.018, thick=0.02, h=0.03)
        k.panel(shapely.affinity.scale(round_(0.895, 1.186, 1.275, 1.212, 0.006), s, 1, origin=(0, 0)), 'LAMP_TURN', lift=-0.018, thick=0.02, h=0.03)
        k.panel(round_(s * Z(-2.45), 1.215, s * Z(-2.30), 1.250, 0.012), 'LAMP_TURN', lift=0.010)


def outside(k):
    skin_(k)
    # wipers
    for x in (-0.95, -0.25, 0.45):
        a = [skin(np.array([x + 0.60 * q]), np.array([1.985 + 0.05 * q]), 0.020)[0][0] for q in np.linspace(0, 1, 12)]
        k.pipe(a, 0.0070, 'RUBBER')
        k.pipe([skin(np.array([x + 0.02]), np.array([1.93]), 0.018)[0][0], skin(np.array([x + 0.10]), np.array([1.965]), 0.034)[0][0], a[6] + [0, 0.004, -0.012]], 0.0085, 'PLASTIC', n=12)
    # mirrors on their arms: a tall one, a wide one, one above the door, one at the front
    k.twin = True
    for y0, y1 in ((2.28, 2.705), (2.045, 2.245)):
        m, h = (y0 + y1) / 2, (y1 - y0) / 2
        k.pad((1.435, m, -2.915), (0.118, h, 0.085), 'GLOSS', 'mirror_r', e=(0.55, 0.30), cabin=False)
        f = frame((1.435, m, -2.842), (1, 0, 0.10), (0, 1, 0))
        k.plate(round_(-0.098, -h + 0.018, 0.098, h - 0.018, 0.03), f, 0.006, 'MIRROR' if y0 > 2.2 else 'CHROME', 'mirror_r')
    for y in (2.10, 2.62):
        k.pipe([(1.200, y, -2.900), (1.28, y + 0.01, -2.935), (1.36, y + 0.01, -2.930)], 0.020, 'GLOSS', 'mirror_r', n=14)
    k.twin = False
    k.pad((0.90, 2.865, -3.300), (0.14, 0.085, 0.07), 'GLOSS', e=(0.55, 0.4), cabin=False)
    k.pipe([(0.93, 2.93, -3.03), (0.92, 2.95, -3.17), (0.90, 2.91, -3.27)], 0.018, 'GLOSS', n=14)
    # step light, marker lights in the roof
    for x in (-0.86, -0.43, 0.0, 0.43, 0.86):
        k.panel(round_(s_of_x(abs(x)) * np.sign(x) - 0.055, 3.02, s_of_x(abs(x)) * np.sign(x) + 0.055, 3.055, 0.014), 'LAMP_REVERSE' if False else 'LED_DAY', lift=0.010)
    chassis(k)


def chassis(k):
    for s in (-1, 1):
        a, b = sorted((s * 0.385, s * 0.465))
        k.box((a, 0.760, -2.95), (b, 0.800, 2.78), 'SHELL', bevel=0.006), k.box((a, 1.000, -2.95), (b, 1.030, 2.78), 'SHELL', bevel=0.006)
        c, d = sorted((s * 0.440, s * 0.460))
        k.box((c, 0.780, -2.95), (d, 1.020, 2.78), 'SHELL', bevel=0.004)
        for z in np.arange(-0.9, 2.7, 0.15):  # bolts
            for y in (0.84, 0.95):
                k.turn([(0.0001, 0.010), (0.011, 0.009), (0.013, 0.0)], (s * 0.4605, y, z), (s, 0, 0), 'ALU', sides=6)
    for z in (-0.95, 0.25, 1.25, 2.45, 2.74):
        k.box((-0.44, 0.800, z), (0.44, 0.990, z + 0.07), 'SHELL', bevel=0.01)
    # drive: gearbox, shaft, axles with their springs
    k.turn([(0.02, 0), (0.24, 0.02), (0.25, 0.30), (0.19, 0.42), (0.17, 0.95), (0.09, 1.02), (0.02, 1.02)], (0, 0.80, -1.35), (0, 0, 1), 'ALU')
    k.pipe([(0, 0.79, -0.35), (0, 0.60, 1.62)], 0.062, 'SHELL')
    k.pad((0, RADIUS + 0.02, AXLE), (0.27, 0.25, 0.26), 'SHELL', e=(0.8, 0.8), cabin=False)
    for z in (-AXLE, AXLE):
        y = RADIUS - (0.10 if z < 0 else 0)
        k.pipe([(-0.80, RADIUS, z), (-0.60, y, z), (0.60, y, z), (0.80, RADIUS, z)], 0.075, 'SHELL', n=30)
        for s in (-1, 1):
            k.pipe([(s * 0.52, 0.62, z - 0.36), (s * 0.52, 0.99, z - 0.30)], 0.045, 'GLOSS')
            k.turn([(0.02, 0), (0.13, 0.0), (0.145, 0.05), (0.125, 0.11), (0.145, 0.17), (0.145, 0.24), (0.02, 0.25)], (s * 0.52, 0.60, z + 0.34), (0, 1, 0), 'RUBBER')
            k.pipe([(s * 0.52, 0.56, z - 0.55), (s * 0.52, 0.55, z + 0.48)], 0.040, 'SHELL')
    # tanks of compressed air, cables to the trailer
    for s, z in ((-1, 0.55), (1, 0.75)):
        k.turn([(0.001, -0.02), (0.08, 0.0), (0.115, 0.04), (0.115, 0.56), (0.08, 0.60), (0.001, 0.62)], (s * 0.20, 0.88, z - 0.55), (0, 0, 1), 'ALU')
    k.box((-0.62, 1.03, -0.93), (0.62, 1.062, 0.72), 'ALU', bevel=0.006)  # plate to stand on
    for x in np.arange(-0.56, 0.60, 0.075):
        k.box((x - 0.012, 1.058, -0.90), (x + 0.012, 1.070, 0.69), 'ALU', bevel=0.004)
    for x, m in ((-0.30, 'REFLECTOR'), (-0.20, 'LED_DAY' if False else 'GLOSS'), (-0.10, 'GLOSS')):
        t = np.linspace(0, 9 * 2 * np.pi, 220)
        k.pipe(np.stack([x + 0.034 * np.cos(t), 2.05 - 0.55 * t / t[-1], -0.94 + 0.034 * np.sin(t)], 1), 0.0068, m, sides=8)
        k.pipe([(x, 2.05, -0.97), (x, 2.12, -1.00)], 0.016, 'ALU')
    # the coupling
    k.box((-0.52, 1.03, AXLE - 0.55), (0.52, 1.075, AXLE + 0.50), 'SHELL', bevel=0.01)
    o = shapely.Point(0, 0).buffer(0.475, 32).difference(shapely.Point(0, 0).buffer(0.052, 16)).difference(poly((-0.040, 0), (0.040, 0), (0.16, -0.9), (-0.16, -0.9)))
    k.plate(o, frame((0, 1.165, AXLE - 0.16), (1, 0, 0), (0, 0.10, -1)), 0.045, 'GLOSS')
    for s in (-1, 1):
        k.box((min(s * .24, s * .36), 1.07, AXLE - 0.28), (max(s * .24, s * .36), 1.18, AXLE - 0.04), 'SHELL', bevel=0.02)
    # mudguards of the twins
    e = np.radians(np.linspace(8, 172, 46))
    for s in (-1, 1):
        rows = [[(s * x, RADIUS + (0.60 - d) * np.sin(q), AXLE + (0.63 - d) * np.cos(q)) for x, d in ((0.600, 0.03), (0.612, 0), (0.90, -0.012), (1.235, 0), (1.248, 0.035))] for q in e]
        k.add(sheet(rows, (s * 0.92, 9, AXLE)), 'PLASTIC', angle=50)
        k.add(sheet([[p + np.array([0, -0.008, 0]) for p in r] for r in np.array(rows)], (s * 0.92, 0, AXLE)), 'PLASTIC', angle=50)
        for z in (AXLE - 0.52, AXLE + 0.52):
            k.pipe([(s * 0.46, 0.93, z), (s * 1.20, 0.90, z)], 0.018, 'SHELL')
    # exhaust under the frame on the right
    k.pipe([(0.62, 0.70, -0.98), (0.72, 0.52, -0.94), (0.96, 0.42, -0.98), (1.20, 0.40, -1.03)], 0.062, 'EXHAUST', n=26, sides=28)
    motor(k)


def motor(k):
    """V8: block, red covers on both banks, pipes, turbocharger, belts; seen from the front with the flap up and from behind the cab."""
    k.box((-0.33, 0.62, -2.60), (0.33, 1.02, -1.40), 'ALU', bevel=0.05)
    k.box((-0.26, 0.42, -2.52), (0.26, 0.64, -1.50), 'GLOSS', bevel=0.06)
    for s in (-1, 1):
        for i in range(4):
            z = -2.42 + i * 0.27
            k.pad((s * 0.27, 1.12, z), (0.15, 0.085, 0.120), 'REFLECTOR', lean=0, e=(0.35, 0.45), cabin=False)
            k.pipe([(s * 0.36, 1.02, z), (s * 0.47, 0.98, z + 0.02), (s * 0.49, 0.90, z + 0.08)], 0.034, 'EXHAUST', n=12)
        k.pipe([(s * 0.49, 0.90, -2.45), (s * 0.49, 0.90, -1.45)], 0.046, 'EXHAUST')
    k.turn([(0.02, 0), (0.13, 0.0), (0.15, 0.05), (0.12, 0.13), (0.07, 0.16), (0.02, 0.16)], (0.0, 1.16, -1.45), (0, 0, 1), 'ALU')
    k.pipe([(0, 1.20, -1.5), (0, 1.27, -1.9), (0, 1.25, -2.55)], 0.060, 'ALU', n=20)
    # behind the flap: cooler with its fins, fan shroud, bottles, lid of the filter
    k.box((-0.62, 0.66, -3.06), (0.62, 1.52, -2.98), 'ALU', bevel=0.02)
    for y in np.arange(0.70, 1.50, 0.016):
        k.box((-0.59, y, -3.070), (0.59, y + 0.005, -3.055), 'GLOSS', bevel=0)
    k.box((-0.66, 1.50, -3.10), (0.66, 1.60, -2.95), 'PLASTIC', bevel=0.03)
    for x, m in ((-0.52, 'HEADGLASS'), (-0.36, 'GLOSS'), (0.44, 'PLASTIC')):
        k.pad((x, 1.70, -3.03), (0.070, 0.085, 0.080), 'PLASTIC' if m == 'HEADGLASS' else m, e=(0.4, 0.4), cabin=False)
        k.turn([(0.0001, 0.03), (0.030, 0.028), (0.034, 0.0)], (x, 1.775, -3.03), (0, 1, 0), {'HEADGLASS': 'REFLECTOR'}.get(m, 'CALIPER'), sides=20)
    k.box((-0.20, 1.62, -3.12), (0.24, 1.78, -2.97), 'GLOSS', bevel=0.02)


def picture(name, w, h):
    name = name.strip()
    p = symbols.Pen(w, h)
    if name == 'B':
        p.text('V8', w=0.84 * w, h=0.62 * h, c=(214, 30, 30))
    elif name == 'WHITE':
        p.box(0, 0, w, h, 0, (225, 227, 230))
    elif name == 'R730':
        p.text('R 730', w=0.94 * w, h=0.84 * h)
    elif name == 'SCANIA':
        p.text('SCANIA', w=0.96 * w, h=0.84 * h)
    else:
        return smart_cabin.picture(name, w, h)
    return p.im.resize((p.im.width // symbols.OVER, p.im.height // symbols.OVER), symbols.Image.LANCZOS)


def cabin(B, k):
    """Everything inside: floor, lining, dashboard that bends to the driver, instruments, wheel, seats, bunk, doors."""
    cab.box_, cab.turned_ = box, turned
    t = lambda *a, **q: k.add(*a, cabin=True, **q)
    fl = 1.405
    t(sheet([[(x, fl + 0.13 * np.clip((0.34 - abs(x)) / 0.10, 0, 1) ** 0.8 * (z < -1.7), z) for x in np.linspace(-1.17, 1.17, 41)] for z in np.linspace(-3.10, BACK - 0.01, 30)], (0, 3, -2)), 'CARPET', angle=60)
    t(sheet([[(x, y, -3.06 - 0.10 * (1 - (x / 1.2) ** 2)) for x in np.linspace(-1.16, 1.16, 25)] for y in np.linspace(1.38, 2.0, 6)], (0, 1.6, 0)), 'CARPET')
    # lining of the walls and the roof
    hole = shapely.box(DOOR[0], 1.2, DOOR[2], DOOR[3])
    wall = shapely.box(-END + 0.01, 1.40, END - 0.01, sb.TOP).difference(SCREEN.buffer(-0.02)).difference(shapely.union_all([hole, shapely.affinity.scale(hole, -1, 1, origin=(0, 0))])).difference(shapely.box(-1.35, 1.0, 1.35, 1.99))
    k.panel(wall, 'CLOTH', lift=-0.050, thick=0, h=0.07, cabin=True, inside=True)
    e = skin(np.linspace(-END, END, 120), np.full(120, sb.TOP), -0.05)[0]
    t(sheet([np.array([0, 3.70, -1.55]) + (e - [0, 3.70, -1.55]) * [q, 1, q] for q in (1, 0.6, 0.3, 0.001)], (0, 2, -1.6)), 'CLOTH', angle=60)
    t(sheet([[(x * float(sb.W(np.interp(y, sb.Y(sb.V), sb.V))), y, BACK - 0.045) for x in np.linspace(-1.17, 1.17, 24)] for y in np.linspace(1.40, 3.64, 24)], (0, 2, -3)), 'CLOTH')
    for s in (-1, 1):  # cupboards above the windscreen
        a, b = sorted((s * 0.08, s * 0.90))
        k.box((a, 2.96, -2.72), (b, 3.20, -2.36), 'TRIM', bevel=0.045, cabin=True)
        k.box(((a + b) / 2 - 0.09, 2.985, -2.362), ((a + b) / 2 + 0.09, 3.005, -2.346), 'GLOSS', bevel=0.005, cabin=True)
        k.box((a + 0.02, 2.955, -2.70), (b - 0.02, 2.962, -2.68), 'AMBIENT', bevel=0, cabin=True)
        g = frame((s * 0.58, 2.79, -2.93), (1, 0, 0), (0, 0.97, 0.24))
        t(put(box((-0.43, -0.13, -0.006), (0.43, 0.10, 0.008), 0.006), g), 'CLOTH')
    # dashboard: along the windscreen and back to the driver's right hand
    xs = np.linspace(-1.165, 1.165, 110)

    def edge(x):
        bend = 1 / (1 + np.exp(-(x + 0.16) / 0.035)) * (1 - 1 / (1 + np.exp(-(x - 0.20) / 0.07)))
        return -2.700 + 0.235 * bend - 0.06 * smart_cabin.smooth(0.3, 1.1, x)

    def line(x):
        z, f = edge(x), -3.14 + 0.26 * (abs(x) / 1.165) ** 3.5
        return spline([(f, 2.010), (f + 0.10, 2.045), (z - 0.16, 2.062), (z - 0.05, 2.055), (z, 2.030), (z + 0.006, 1.995), (z - 0.020, 1.940), (z - 0.045, 1.830), (z - 0.085, 1.720), (z - 0.190, 1.630), (z - 0.300, 1.560)], 60)

    grid = np.array([[(x, q[1], q[0]) for q in line(x)] for x in xs])
    n = len(grid[0])
    t(sheet(grid[:, :int(n * 0.52)], (0, 2.7, -2.0)), 'LEATHER', angle=60)
    t(sheet(grid[:, int(n * 0.52) - 1:], (0, 1.9, -1.0)), 'TRIM', angle=60)
    k.pipe([(x, 1.985, edge(x) + 0.008) for x in np.linspace(-1.16, 1.16, 120)], 0.0060, 'ALU', sides=8, cabin=True)
    for s in (-1, 1):
        for x in (s * 0.98,):
            f = frame((x, 1.915, edge(x) - 0.005), (1, 0, 0), (0, 1, -0.10))
            cab.vent(B, box, f, 0.150, 0.070)
    # the middle part turned to the driver
    f = frame((0.030, 1.930, -2.425), (1, 0, 0.42), (0, 1, -0.18))
    t(put(box((-0.215, -0.190, -0.12), (0.215, 0.150, 0.0), 0.02), f), 'TRIM')
    t(put(box((-0.160, 0.000, -0.01), (0.160, 0.140, 0.004), 0.006), f), 'GLOSS')
    q, uv = cab.quad(cab.move(f, 0, 0.070, 0.0046), 0.2900, 0.1180)
    B.make(q, 'SCREEN_MID', uv=uv)
    for i in range(6):
        cab.key(B, f, -0.145 + 0.058 * i, -0.030, 0.050, 0.030, ('hazard', 'foglamp', 'reardefrost', 'lock', 'A/C', 'recirculate')[i], lift=0.001, up=0.004, fill=0.58, wide=0.5)
    for i in range(3):
        cab.knob(B, turned, cab.move(f, -0.10 + 0.10 * i, -0.095, 0.0), 0.021, 0.018)
    for i in range(7):
        g = frame((-1.02 + 0.045 * i, 1.905, edge(-1.02 + 0.045 * i) + 0.0005 - 0.020), (1, 0, 0), (0, 1, -0.25))
        if abs(-1.02 + 0.045 * i + 0.98) > 0.10:
            cab.key(B, g, 0, -0.02, 0.040, 0.030, str(i + 1), lift=0.014, up=0.006, fill=0.5, wide=0.5)
    # instruments with their hood
    plate = shapely.box(50, 50, 1230, 486).buffer(40, 12)
    cab.dial_set(lambda q, mat, part, uv, angle: B.make(q, mat, part, uv=uv, angle=angle), FACE, PIXEL, DIALS, plate, 0.9, 'CHROME', 0.8)
    t(put(box((-0.205, -0.085, -0.045), (0.205, 0.095, -0.022), 0.01), FACE), 'PLASTIC')
    a = np.linspace(-0.08, 1.08, 60) * np.pi
    arch = lambda w, h: np.stack([-w * np.sign(np.cos(a)) * np.abs(np.cos(a)) ** 0.55, -0.070 + h * np.sign(np.sin(a)) * np.abs(np.sin(a)) ** 0.55], 1)
    rows = [[(*p, z + 0.25 * max(p[1], 0)) for p in arch(w, h)] for z, w, h in ((-0.16, 0.200, 0.13), (-0.08, 0.225, 0.165), (0.0, 0.232, 0.178), (0.060, 0.230, 0.176), (0.068, 0.224, 0.170), (0.055, 0.216, 0.162), (-0.022, 0.206, 0.155))]
    t(put(sheet(rows[:5], (0, 9, 0)), FACE), 'LEATHER', angle=60), t(put(sheet(rows[4:], (0, 0, 0.05)), FACE), 'PLASTIC', angle=60)
    t(put(sheet([[(x, y, 0.014 + 0.010 * (1 - (x / 0.2) ** 2)) for x in np.linspace(-0.205, 0.205, 20)] for y in np.linspace(-0.075, 0.088, 6)], (0, 0, 9)), FACE), 'HEADGLASS', angle=60)
    # pedals, seats on their bellows, bunk, curtains
    for x, w, h in ((-0.70, 0.045, 0.060), (-0.50, 0.040, 0.095)):
        g = frame((x, 1.52, -2.78), (1, 0, 0), (0, 1, -0.7))
        t(put(box((-w, -h, -0.008), (w, h, 0.008), 0.006), g), 'PEDAL')
        k.pipe([(x, 1.50, -2.80), (x, 1.62, -2.90)], 0.011, 'PLASTIC', cabin=True)
    for s in (-1, 1):
        x = s * 0.600
        for i in range(4):
            k.box((x - 0.20 + 0.01 * (i % 2), 1.41 + i * 0.055, -2.10), (x + 0.20 - 0.01 * (i % 2), 1.47 + i * 0.055, -1.68), 'RUBBER', bevel=0.02, cabin=True)
        k.pad((x, 1.765, -1.950), (0.262, 0.085, 0.285), 'LEATHER', lean=0.06), k.pad((x, 1.800, -1.955), (0.175, 0.072, 0.265), 'SEAT', lean=0.06)
        k.pad((x, 2.120, -1.625), (0.255, 0.395, 0.085), 'LEATHER', lean=-0.20, e=(0.45, 0.35)), k.pad((x, 2.110, -1.655), (0.168, 0.350, 0.080), 'SEAT', lean=-0.20, e=(0.45, 0.35))
        k.pad((x, 2.585, -1.560), (0.150, 0.105, 0.060), 'LEATHER', lean=-0.12), k.pipe([(x - 0.06, 2.44, -1.59), (x - 0.06, 2.54, -1.565)], 0.007, 'CHROME', cabin=True), k.pipe([(x + 0.06, 2.44, -1.59), (x + 0.06, 2.54, -1.565)], 0.007, 'CHROME', cabin=True)
        for d in (-0.285, 0.285):
            k.pad((x + d, 1.985, -1.840), (0.034, 0.030, 0.180), 'LEATHER', lean=0.05)
        line_ = spline([(s * 0.86, 2.62, -1.48), (s * 0.84, 2.35, -1.53), (s * 0.86, 1.95, -1.60), (s * 0.86, 1.62, -1.68)], 20)
        t(sheet([[p + np.array([0, 0, -0.024]), p + np.array([0, 0, 0.024])] for p in line_], (0, 2, -2.2)), 'BELT', angle=50)
        q = np.linspace(0, 1, 60)
        t(sheet([[(s * (1.12 - 0.012 * np.sin(u * 50)), y, -1.50 + 0.30 * u) for u in q] for y in np.linspace(1.95, 2.92, 8)], (0, 2.4, -1.4)), 'CLOTH', angle=60)
    k.box((-1.14, 1.42, -1.45), (1.14, 1.76, -1.12), 'TRIM', bevel=0.02, cabin=True)
    k.pad((0, 1.84, -1.285), (1.13, 0.105, 0.20), 'SEAT', e=(0.16, 0.5)), k.pad((-0.86, 1.975, -1.28), (0.22, 0.060, 0.15), 'CLOTH', e=(0.5, 0.7))
    k.box((-0.13, 1.53, -2.38), (0.15, 1.72, -1.80), 'TRIM', bevel=0.03, cabin=True)
    k.pad((0.01, 1.755, -2.02), (0.035, 0.050, 0.035), 'LEATHER', e=(0.9, 0.9)), k.pipe([(0.01, 1.70, -2.02), (0.01, 1.74, -2.02)], 0.012, 'CHROME', cabin=True)
    # doors inside
    k.twin = True
    card = round_(DOOR[0] + 0.03, 1.31, DOOR[2] - 0.03, 1.985, 0.05)
    k.panel(card, 'TRIM', 'door_r', -0.058, 0, cabin=True, inside=True)
    k.panel(round_(Z(-2.72), 1.62, Z(-1.98), 1.90, 0.06), 'SEAT', 'door_r', -0.064, 0, cabin=True, inside=True)
    upper = round_(DOOR[0] + 0.02, 1.95, DOOR[2] - 0.02, 2.83, 0.04).difference(DOORGLASS.buffer(-0.004))
    k.panel(upper, 'TRIM', 'door_r', -0.050, 0, cabin=True, inside=True)
    k.pad((1.115, 1.690, -2.30), (0.060, 0.045, 0.300), 'LEATHER', 'door_r'), k.box((1.150, 1.80, -2.66), (1.168, 1.83, -2.52), 'CHROME', 'door_r', 0.006, cabin=True)
    k.turn([(0.001, 0.010), (0.085, 0.008), (0.095, 0.0)], (1.168, 1.47, -2.60), (-1, 0, 0), 'PLASTIC', 'door_r', cabin=True)
    k.twin = False
    # steering wheel of the smaller car, larger and lower
    a, b = len(B.p), len(cab.SIGNS)
    old = (smart_cabin.HUB.copy(), smart_cabin.AXIS.copy())
    smart_cabin.HUB, smart_cabin.AXIS = np.zeros(3), AXIS
    keep = cab.box_, cab.turned_
    cab.box_, cab.turned_ = box, turned
    smart_cabin.helm(B)
    for i in range(a, len(B.p)):
        B.p[i] = B.p[i] * BIG + HUB
    cab.SIGNS[b:] = [(n_, w, h, q * BIG + HUB, *more) for n_, w, h, q, *more in cab.SIGNS[b:]]
    for i in reversed(range(a, len(B.p))):  # its key would hang in the air
        if B.p[i].reshape(-1, 3)[:, 0].mean() > HUB[0] + 0.5 or np.abs(B.p[i].reshape(-1, 3) - HUB).max() > 0.55:
            for l in (B.p, B.n, B.mat, B.part, B.cabin, B.uv):
                del l[i]
    smart_cabin.HUB, smart_cabin.AXIS = old


def wheels(B):
    tyre = e46.tyre(RADIUS, sb.RIM + 0.004, sb.WIDE)
    centres = {}
    for w in ('fl', 'fr', 'rl', 'rr'):
        c = centres['wheel_' + w] = sb.centre(w)
        m = -1 if w[1] == 'l' else 1
        front = w[0] == 'f'
        todo = [(tyre + [d, 0, 0], 'TYRE') for d in ((0,) if front else (-sb.SPLIT, sb.SPLIT))]
        todo += [(t if front else sb.twin(t), x) for t, x in sb.rim(front, 0)]
        todo.append((sb._face_x([(0.001, -0.12), (0.20, -0.12), (0.21, -0.02), (0.20, 0.0), (0.001, 0.0)]), 'DISC'))
        if not front:
            todo.append((sb._face_x([(sb.RIM + 0.01, -0.30), (sb.RIM - 0.03, -0.29), (sb.RIM - 0.03, -0.05), (sb.RIM + 0.01, -0.04)]), 'PLASTIC'))
        for t, x in todo:
            if m < 0:
                t = (t * [-1, 1, 1])[:, ::-1]
            B.add(t + c, bc.smooth_normals(t, 40), sb.e46.MAT[x], B.number('wheel_' + w))
    return centres


def main():
    rays = int(sys.argv[1]) if len(sys.argv) > 1 else 64
    B = e46.Builder()
    k = Kit()
    outside(k)
    cabin(B, k)
    for t, n, mat, part, inside in k.items:
        B.add(t, n, e46.MAT[mat], B.number(part), inside)
    centres = wheels(B)
    paint = np.concatenate([p for p, m in zip(B.p, B.mat) if m[0] == e46.MAT['PAINT']])
    e46.plates(B, paint, (('bumper_f', (0, 0.405, -3.60), (0, 0, 1), (-1, 0, 0)),), 1.0)
    cab.prints(B, 'scania', picture, {'B': (60, 60), 'SCANIA': (120, 22), 'R730': (90, 22), 'WHITE': (16, 16)})
    marks = [('steering_axis', HUB, AXIS), ('eye', EYE), ('dials', FACE[1], FACE[0][2])]
    for s, n in ((-1, 'l'), (1, 'r')):
        marks += [('low_' + n, (s * 0.93, 1.072, -3.33)), ('high_' + n, (s * 1.07, 1.072, -3.27))]
    marks += [('exhaust_1', (1.24, 0.40, -1.04)), ('hinge_hood', (0, 1.885, -3.290), (1, 0, 0)), ('hinge_trunk', (-1.215, 1.80, -1.44), (0, 0, 1)),
              ('hinge_door_l', (-1.205, 2.0, -2.890), (0, 1, 0)), ('hinge_door_r', (1.205, 2.0, -2.890), (0, 1, 0))]
    if rays:
        e46.finish(B, centres, OUT, marks, {B.number(n): c for n, c in PIVOTS.items()}, (-1.25, 1.25, -3.35, 2.85), (('hood', (-0.83, 0.60, -3.33), (0.83, 1.90, -2.90), 0.45),), rays)
    return B


if __name__ == '__main__':
    main()
