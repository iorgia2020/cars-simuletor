"""Models everything that stands along Greek streets: lamps, traffic lights, signs, bus stops, water heaters on the roofs ...
All of it is made here from real sizes, in three steps of detail.
usage: build_props.py            writes game/data/props/props.gcm"""
import os
import struct
import sys

import numpy as np

ROOT = os.path.normpath(os.path.join(os.path.dirname(os.path.abspath(__file__)), '..'))
sys.path.insert(0, os.path.join(ROOT, 'tools'))
from meshkit import Mesh, disc, polygon, rounded, turn  # noqa: E402

# must match shaders/prop.hlsl
STEEL, PAINT, CONCRETE, WOOD, PANE, LAMP, SIGNAL, SIGN, SPEED, CURVE, FAN, ABSORBER, DARKGLASS, BOARD, LITBOARD, LED, OWN, BLADE, BAR, LANE = range(20)
# must match enum in src/world/map/CellBuilder.h
KIND = dict(lamp=1, lamp_big=2, signal=3, stop=4, yield_=5, bus=6, pylon=7, solar=8, tank=9, antenna=10, limit=11, curve=12, bench=13, bin=14, shrine=15, kiosk=17, km=19, lantern=20, trolley=21, fishboat=22, yacht=23, ac=24, sailboat=25, fuel=26, totem=27, wind=28, lighthouse=29, toll_booth=32, toll_arm=33, toll_cushion=34, toll_light=35, rio1=36, rio2=37, rio3=38, rio4=39, bollard=90, cabinet=91, planter=92, cafe=93, litter=94, hanglamp=95, statue=96, woodpole=97, bougainvillea=98, umbrella=99, taverna=100, pots=101)
GALV, BLACK, WHITE, DARK, GREY = (0.52, 0.54, 0.55), (0.018, 0.019, 0.02), (0.74, 0.74, 0.72), (0.055, 0.06, 0.065), (0.30, 0.31, 0.32)
CELL = dict(stop=0, right=1, left=2, yield_=3, bus=4, crossing=5, parking=6, no_parking=7, no_entry=8, one_way=9, roundabout=10, kiosk=11, poster=12)


def pick(d, *values):
    return values[min(d, len(values) - 1)]


def arc(p0, p1, p2, steps):  # curve from p0 to p2 that bends towards p1
    t = np.linspace(0, 1, steps + 1)[:, None]
    return (1 - t) ** 2 * np.array(p0) + 2 * t * (1 - t) * np.array(p1) + t ** 2 * np.array(p2)


def pole_foot(m, d, r, hatch=True):
    if d > 1:
        return
    m.box((0, 0.012, 0), (r * 4.4, 0.024, r * 4.4), GALV, STEEL, 0.004)
    if d == 0:
        for x in (-1, 1):
            for z in (-1, 1):
                m.tube([(x * r * 1.75, 0.02, z * r * 1.75), (x * r * 1.75, 0.055, z * r * 1.75)], 0.011, GALV, STEEL, 6, flat=True)
                m.tube([(x * r * 1.75, 0.05, z * r * 1.75), (x * r * 1.75, 0.075, z * r * 1.75)], 0.006, GALV, STEEL, 6)
        if hatch:  # small door with the fuses
            m.box((0, 0.75, r * 0.94), (r * 1.15, 0.34, 0.012), GALV, STEEL, 0.004)
            m.tube([(0, 0.62, r * 0.94), (0, 0.62, r * 0.94 + 0.012)], 0.006, BLACK, PAINT, 6, extra=0.4)


def luminaire(m, d, at, length, width, colour):  # a modern flat street light, pointing to -z
    steps = pick(d, 8, 5, 3)
    rings = []
    for k in range(steps + 1):
        t = k / steps
        w = width * (0.42 + 0.58 * np.sin(np.pi * min(0.10 + 0.72 * t, 1.0)) ** 0.7) * (1 if t < 0.9 else 1 - (t - 0.9) * 2.6)
        h = 0.085 * (1.0 - 0.62 * t) + 0.014
        z = -length * t
        o = rounded(w, h, h * 0.42, pick(d, 3, 1, 1))
        rings.append(np.c_[-o[:, 0], o[:, 1] + 0.02 * (1 - t), np.full(len(o), z)] + at)
    m.loft(rings, colour, PAINT, extra=0.42)
    m.box(np.array(at) + (0, -0.030, -length * 0.60), (width * 0.68, 0.010, length * 0.52), (0.80, 0.80, 0.78), LAMP, 0.003 if d == 0 else 0, skip=('y+',))
    if d == 0:
        for k in range(5):  # cooling ribs
            m.box(np.array(at) + ((k - 2) * width * 0.12, 0.030, -length * 0.38), (0.006, 0.030, length * 0.34), colour, PAINT, extra=0.42)


def lamp(d, H=6.2, arm=1.1, r0=0.072, r1=0.036, length=0.52, width=0.22):
    m = Mesh()
    s = pick(d, 16, 8, 5)
    top = H - 0.42
    m.tube([(0, 0, 0), (0, top * 0.5, 0), (0, top, 0)], [r0, (r0 + r1) / 2, r1], GALV, STEEL, s)
    if d < 2:
        m.tube([(0, top - 0.16, 0), (0, top + 0.02, 0)], r1 * 1.22, GALV, STEEL, s)
    back = arm - length * 0.60  # the light sits above the place that src/world/map/RoadSurface.cpp gives to the lighting
    bend = arc((0, top, 0), (0, H + 0.02, -0.02), (0, H + 0.045, -back - 0.05), pick(d, 10, 5, 3))
    m.tube(bend, [r1 * (1 - 0.3 * k / (len(bend) - 1)) for k in range(len(bend))], GALV, STEEL, s)
    luminaire(m, d, (0, H + 0.035, -back), length, width, (0.33, 0.34, 0.35))
    pole_foot(m, d, r0)
    return m


def lens(m, d, at, r, number, facing=None, hood=True):  # one light of a traffic light, looks to -z
    f = np.eye(3) if facing is None else facing
    s = pick(d, 28, 14, 8)
    look = f @ turn((1, 0, 0), -90)
    m.lathe([(r, 0.0), (r * 0.75, r * 0.13), (r * 0.40, r * 0.21), (0, r * 0.24)], (0.5, 0.5, 0.5), SIGNAL, s, at, look, number)
    if d < 2:
        m.lathe([(r * 1.14, -0.004), (r * 1.14, 0.016), (r * 1.0, 0.016), (r * 1.0, -0.004)], BLACK, PAINT, s, at, look, 0.38)
    if hood and d < 2:  # keeps the sun away
        n = pick(d, 18, 9)
        outer, inner = [], []
        for a in np.radians(np.linspace(-25, 205, n + 1)):
            reach = r * (1.95 if d == 0 else 1.8) * (0.42 + 0.58 * max(np.sin(a), 0) ** 0.6)
            outer.append([[np.cos(a) * r * 1.10, np.sin(a) * r * 1.10, 0], [np.cos(a) * r * 1.10, np.sin(a) * r * 1.10 - 0.012, -reach]])
        o = np.array(outer)
        q, t = o.reshape(-1, 3) @ f.T + at, []
        for k in range(n):
            t += [[2 * k, 2 * k + 1, 2 * k + 3], [2 * k, 2 * k + 3, 2 * k + 2]]
        nn = np.array([[np.cos(a), np.sin(a), 0] for a in np.radians(np.linspace(-25, 205, n + 1)) for _ in range(2)]) @ f.T
        t = np.array(t)
        m.put(q, nn, t, BLACK, PAINT, extra=0.42)
        m.put(q - nn * 0.003, -nn, t[:, ::-1], BLACK, PAINT, extra=0.6)


def signal(d):
    m = Mesh()
    s = pick(d, 16, 8, 5)
    m.tube([(0, 0, 0), (0, 3.62, 0)], 0.057, GALV, STEEL, s)
    if d == 0:
        m.lathe([(0.060, 0), (0.060, 0.02), (0.03, 0.045), (0, 0.05)], BLACK, PAINT, 16, (0, 3.61, 0), extra=0.5)
    pole_foot(m, d, 0.057, True)
    # board behind the lights with a white edge
    for w, h, z, c in ((0.62, 1.22, -0.135, WHITE), (0.57, 1.17, -0.139, BLACK)) if d < 2 else ((0.60, 1.20, -0.137, BLACK),):
        m.plate(rounded(w, h, 0.07, pick(d, 6, 3, 1)), 0.004, c, (PAINT, 0.4, c), (PAINT, 0.5, GREY), (PAINT, 0.4, c), (turn((0, 1, 0), 180), np.array([0, 2.98, z])))
    m.box((0, 2.98, -0.165), (0.29, 0.92, 0.13), BLACK, PAINT, pick(d, 0.03, 0.03, 0), extra=0.42)
    for i in range(3):
        lens(m, d, (0, 3.28 - 0.30 * i, -0.231), 0.100, i)
    if d < 2:
        for y in (2.68, 3.28):  # clamps
            m.box((0, y, -0.075), (0.07, 0.05, 0.12), DARK, PAINT, 0.006, extra=0.5)
        # small lights at the height of the driver's window
        m.box((0.0, 1.78, -0.105), (0.12, 0.37, 0.09), BLACK, PAINT, 0.012, extra=0.42)
        for i in range(3):
            lens(m, d, (0, 1.90 - 0.115 * i, -0.151), 0.042, i, hood=d == 0)
        m.box((0.075, 1.12, 0), (0.05, 0.16, 0.10), (0.55, 0.40, 0.03), PAINT, 0.01, extra=0.5)  # push button for people on foot
        m.tube([(0.10, 1.10, 0), (0.108, 1.10, 0)], 0.02, (0.4, 0.02, 0.02), PAINT, pick(d, 14, 8), extra=0.35)
    return m


def cell_uv(half_w, half_h):
    # the front of a sign looks to -z after half a turn: what is right on the picture is at -x
    return lambda q: np.c_[q[:, 0] / (2 * half_w) + 0.5, 0.5 - q[:, 1] / (2 * half_h)]


def sign_face(m, d, outline, half, y, number, material=SIGN, z=-0.045):
    m.plate(outline, 0.004, WHITE, (material, number, WHITE), (PAINT, 0.45, GREY), (PAINT, 0.45, GREY), (turn((0, 1, 0), 180), np.array([0, y, z])), cell_uv(*half))
    if d == 0:
        for o in (0.45, -0.45):  # rails on the back and the clamps around the post
            m.box((0, y + o * half[1], z + 0.012), (half[0] * 1.25, 0.032, 0.016), GREY, STEEL, 0.003)
            m.tube([(0, y + o * half[1] - 0.016, 0), (0, y + o * half[1] + 0.016, 0)], 0.034, GREY, STEEL, 14)


def post(m, d, height, r=0.030):
    m.tube([(0, 0, 0), (0, height, 0)], r, GALV, STEEL, pick(d, 14, 7, 4), caps=d < 2)
    if d == 0:
        m.lathe([(0.075, 0), (0.07, 0.012), (r, 0.03)], (0.33, 0.32, 0.30), CONCRETE, 14)
        m.lathe([(r * 1.12, -0.012), (r * 1.12, 0.010), (0, 0.016)], BLACK, PAINT, 14, (0, height, 0), extra=0.6)


def stop(d):
    m, r = Mesh(), 0.375
    a = np.radians(22.5 + 45 * np.arange(8))
    post(m, d, 2.70)
    sign_face(m, d, polygon(np.c_[np.cos(a), np.sin(a)] * r / np.cos(np.pi / 8), 0.02, pick(d, 3, 1, 1)), (r, r), 2.34, CELL['stop'])
    return m


def yield_(d):
    m, w = Mesh(), 0.45
    h = w * np.sqrt(3)
    post(m, d, 2.62)
    sign_face(m, d, polygon([(-w, h / 2), (0, -h / 2), (w, h / 2)], 0.045, pick(d, 5, 2, 1)), (w, w), 2.30, CELL['yield_'])
    return m


def limit(d):
    m = Mesh()
    post(m, d, 2.64)
    sign_face(m, d, disc(0.33, pick(d, 40, 20, 10)), (0.33, 0.33), 2.30, 0, SPEED)
    return m


def curve(d):
    m = Mesh()
    post(m, d, 1.52)
    sign_face(m, d, rounded(0.60, 0.60, 0.035, pick(d, 4, 2, 1)), (0.30, 0.30), 1.20, 0, CURVE)
    return m


def bus(d):  # the open side looks to the street, -z
    m = Mesh()
    steel, W, D = (0.075, 0.085, 0.095), 3.9, 1.35
    x0, x1, z0, z1, H = -W / 2, W / 2, -0.62, -0.62 + D, 2.42
    s = 0.07
    for x in (x0 + 0.06, 0.0, x1 - 0.06):
        m.box((x, H / 2, z1 - 0.05), (s, H, s), steel, PAINT, 0.008 if d == 0 else 0, extra=0.35)
    for x in (x0 + 0.06, x1 - 0.06):
        m.box((x, H / 2, z0 + 0.32), (s, H, s), steel, PAINT, 0.008 if d == 0 else 0, extra=0.35)
    # roof: slightly curved, light grey below
    n = pick(d, 12, 6, 2)
    t = np.linspace(-1, 1, n + 1)
    up = np.c_[(z0 - 0.10 + z1 + 0.08) / 2 + t * (D + 0.18) / 2, H + 0.05 + 0.10 * (1 - t * t)]
    ring = lambda x: np.array([[x, y, z] for z, y in up] + [[x, y - 0.055, z] for z, y in up[::-1]])
    m.loft([ring(x0 - 0.10), ring(x1 + 0.10)], (0.36, 0.38, 0.40), PAINT, 'strip', extra=0.4)
    if d < 2:
        for x in np.linspace(x0 + 0.06, x1 - 0.06, 3):
            m.box((x, H + 0.01, (z0 + z1) / 2 + 0.05), (0.05, 0.07, D - 0.15), steel, PAINT, extra=0.35)
        m.box((0, H - 0.10, z0 + 0.32), (W - 0.1, 0.16, 0.05), steel, PAINT, 0.006, extra=0.35, faces={'z-': (PAINT, 0.35, (0.02, 0.06, 0.20))})
    for a, b in ((x0 + 0.10, -0.04), (0.04, x1 - 0.10)):  # panes at the back
        m.box(((a + b) / 2, 1.28, z1 - 0.05), (b - a, 1.85, 0.010), (0.5, 0.6, 0.58), PANE)
        if d == 0:
            for y in (0.33, 2.23):
                m.box(((a + b) / 2, y, z1 - 0.05), (b - a, 0.05, 0.035), steel, PAINT, 0.004, extra=0.35)
    m.box((x0 + 0.06, 1.28, (z0 + 0.32 + z1) / 2), (0.010, 1.85, D - 0.45), (0.5, 0.6, 0.58), PANE)
    # box with two posters and light inside
    zc = (z0 + 0.32 + z1) / 2 - 0.03
    m.box((x1 - 0.06, 1.18, zc), (0.17, 1.98, 1.30), steel, PAINT, 0.02 if d == 0 else 0, extra=0.35)
    for side, rot in ((-1, turn((0, 1, 0), -90)), (1, turn((0, 1, 0), 90))):
        m.plate(rounded(1.13, 1.70, 0.02, 1), 0.004, WHITE, (SIGN, CELL['poster'] + (0 if side < 0 else 1), WHITE), (PAINT, 0.4, BLACK), (PAINT, 0.4, BLACK),
                (rot, np.array([x1 - 0.06 + side * 0.088, 1.22, zc])), lambda q: np.c_[q[:, 0] / 1.70 + 0.5, 0.5 - q[:, 1] / 1.70])
    # bench
    for k in range(pick(d, 6, 1, 1)):
        n = pick(d, 6, 1, 1)
        w = 0.38 / n
        m.box((-0.75, 0.46, z1 - 0.50 + (k + 0.5) * w), (1.9, 0.028, w - (0.014 if d == 0 else 0)), (0.42, 0.24, 0.11), WOOD, 0.006 if d == 0 else 0)
    for x in (-1.5, -0.05):
        m.box((x, 0.23, z1 - 0.31), (0.05, 0.44, 0.34), steel, PAINT, 0.006 if d == 0 else 0, extra=0.4)
    # pole with the sign of the stop
    m.add(_bus_pole(d), (x0 - 0.45, 0, z0 + 0.15))
    return m


def _bus_pole(d):
    m = Mesh()
    m.tube([(0, 0, 0), (0, 2.85, 0)], 0.035, (0.05, 0.12, 0.30), PAINT, pick(d, 14, 7, 4), extra=0.4)
    for s, rot in ((1, turn((0, 1, 0), 180)), (-1, np.eye(3))):
        m.plate(rounded(0.46, 0.46, 0.03, pick(d, 3, 1, 1)), 0.004, WHITE, (SIGN, CELL['bus'], WHITE), (PAINT, 0.4, GREY), (PAINT, 0.4, GREY), (rot @ turn((0, 1, 0), 90), np.array([0.004 * s, 2.55, -0.27])),
                lambda q: np.c_[q[:, 0] / 0.46 + 0.5, 0.5 - q[:, 1] / 0.46])
    if d < 2:
        m.box((0, 1.45, -0.045), (0.32, 0.46, 0.02), WHITE, PAINT, 0.004, extra=0.4)  # timetable
    return m


def bar(m, a, b, w, colour=GALV, material=STEEL):
    a, b = np.array(a, float), np.array(b, float)
    z = (b - a) / np.linalg.norm(b - a)
    x = np.cross([0, 1, 0] if abs(z[1]) < 0.95 else [1, 0, 0], z)
    x /= np.linalg.norm(x)
    m.box((a + b) / 2, (w, w, np.linalg.norm(b - a)), colour, material, rot=np.c_[x, np.cross(z, x), z], skip=('z+', 'z-'))


def pylon(d):
    m = Mesh()
    ys = pick(d, [0, 3.2, 6.2, 9.0, 11.6, 14.0, 16.2, 18.2, 20, 22, 24.5, 27, 29], [0, 5.0, 9.5, 13.5, 17.0, 20.0, 24.5, 29.0], [0, 10, 20, 29])
    width = lambda y: 3.0 + (0.9 - 3.0) * min(y / 20, 1)
    C = np.array([(-1, 0, -1), (1, 0, -1), (1, 0, 1), (-1, 0, 1)], float)
    for y0, y1 in zip(ys[:-1], ys[1:]):
        a, b = width(y0), width(y1)
        for q in range(4):
            s0, s1 = C[q], C[(q + 1) % 4]
            P, Y = np.array([0, y0, 0]), np.array([0, y1, 0])
            bar(m, s0 * a + P, s0 * b + Y, 0.11)
            bar(m, s0 * a + P, s1 * b + Y, 0.055)
            bar(m, s1 * a + P, s0 * b + Y, 0.055)
            if d == 0 and y0 > 0:
                bar(m, s0 * a + P, s1 * a + P, 0.05)
    for y in (20.0, 24.5, 29.0):
        for s in (-1, 1):
            for z in (-0.9, 0.9):
                bar(m, (0.9 * s, y, z), (5.5 * s, y + 0.3, 0), 0.07)
                bar(m, (0.9 * s, min(y + 1.4, 29.6), z), (5.5 * s, y + 0.3, 0), 0.05)
            if d < 2:  # string of glass insulators
                k = pick(d, 9, 3)
                for j in range(k):
                    m.lathe([(0.03, 0), (0.13, 0.03), (0.12, 0.05), (0.03, 0.10)], (0.10, 0.17, 0.14), PAINT, pick(d, 12, 6), (5.4 * s, y + 0.1 - (j + 1) * 1.35 / k, 0), extra=0.15)
    return m


def solar(d):  # water heater: collectors look to the south (+z), the tank lies behind them
    m = Mesh()
    s, tilt = pick(d, 24, 12, 7), turn((1, 0, 0), 38)
    c = np.array([0, 0.66, 0.30])
    for x in (-0.50, 0.50):
        m.box(c + (x, 0, 0), (0.97, 0.085, 1.42), (0.45, 0.46, 0.47), STEEL, 0.006 if d == 0 else 0, tilt, faces={'y+': (ABSORBER, 0, (0.012, 0.018, 0.035))})
        if d < 2:  # frame that stands a little above the glass
            for a, b, w, l in ((0, -0.70, 0.97, 0.03), (0, 0.70, 0.97, 0.03), (-0.475, 0, 0.025, 1.42), (0.475, 0, 0.025, 1.42)):
                m.box(c + (x, 0, 0) + tilt @ np.array([a, 0.047, b]), (w, 0.012, l), (0.50, 0.51, 0.52), STEEL, rot=tilt)
    y, z, r, l = 1.16, -0.42, 0.27, 1.62
    side = turn((0, 0, 1), 90)
    m.lathe([(0.0, -l / 2 - 0.035), (r * 0.80, -l / 2 - 0.03), (r, -l / 2 + 0.02), (r, l / 2 - 0.02), (r * 0.80, l / 2 + 0.03), (0, l / 2 + 0.035)], (0.66, 0.67, 0.67), PAINT, s, (0, y, z), side, 0.32)
    if d == 0:
        for x in (-1, 1):
            m.lathe([(r * 1.012, -0.03), (r * 1.012, 0.03)], (0.05, 0.05, 0.055), PAINT, s, (x * (l / 2 - 0.05), y, z), side, 0.45)
    for x in (-0.70, 0.70):  # stand of angle steel
        w = 0.032
        bar(m, (x, 0, 0.92), (x, 1.05, -0.42), w)
        bar(m, (x, 0, -0.70), (x, 1.05, -0.62), w)
        bar(m, (x, 0, -0.14), (x, 0.92, -0.26), w)
        if d < 2:
            bar(m, (x, 0.02, 0.92), (x, 0.02, -0.70), w)
            bar(m, (x, 0.88, -0.66), (x, 0.88, -0.18), w)
    if d < 2:
        bar(m, (-0.70, 0.45, -0.665), (0.70, 0.95, -0.625), 0.028)
        n = pick(d, 10, 5)
        for p in ([(0.95, 1.12, -0.30), (0.95, 1.18, -0.42), (0.83, 1.18, -0.42)], [(-0.96, 0.24, 0.82), (-1.02, 0.45, 0.4), (-0.98, 0.90, -0.42), (-0.80, 0.95, -0.42)]):
            m.tube([(0.96, 1.08, -0.22)] + p if p[0][0] > 0 else p, 0.017, BLACK, PAINT, n, extra=0.7)
        m.tube([(-0.5, 0.95, -0.48), (-0.5, 0.03, -0.62), (-0.5, 0.02, -1.0)], 0.012, (0.40, 0.17, 0.08), PAINT, 8, extra=0.4)
    return m


def tank(d):
    m, s = Mesh(), pick(d, 28, 14, 8)
    c = (0.60, 0.60, 0.57)
    m.lathe([(0.0, 0.10), (0.44, 0.10), (0.48, 0.14)] + ([(0.48, 0.40), (0.495, 0.43), (0.48, 0.46), (0.48, 0.72), (0.495, 0.75), (0.48, 0.78)] if d == 0 else []) + [(0.48, 1.12), (0.44, 1.22), (0.22, 1.30), (0.20, 1.34), (0.0, 1.35)], c, PAINT, s, extra=0.5)
    if d < 2:
        for x in (-0.32, 0.32):
            m.box((x, 0.05, 0), (0.12, 0.10, 0.9), (0.30, 0.29, 0.27), CONCRETE)
        m.tube([(0.46, 0.20, 0), (0.60, 0.20, 0), (0.62, 0.02, 0)], 0.014, (0.4, 0.17, 0.08), PAINT, 8, extra=0.4)
    return m


def antenna(d):
    m, s = Mesh(), pick(d, 8, 5, 3)
    al = (0.55, 0.56, 0.57)
    m.tube([(0, 0, 0), (0, 2.9, 0)], 0.021, GALV, STEEL, s)
    m.tube([(0, 2.62, -0.75), (0, 2.62, 0.60)], 0.010, al, STEEL, 4)
    for i in range(pick(d, 9, 9, 5)):
        k = i * (1 if d < 2 else 2)
        m.tube([(-0.34 + k * 0.018, 2.635, -0.70 + k * 0.155), (0.34 - k * 0.018, 2.635, -0.70 + k * 0.155)], 0.005 if d < 2 else 0.008, al, STEEL, 4, caps=False)
    if d == 0:
        for y in (0.4, 1.0):
            m.box((0, y, 0.03), (0.09, 0.04, 0.03), GALV, STEEL, 0.004)
        m.box((0, 2.60, 0.03), (0.07, 0.09, 0.05), BLACK, PAINT, 0.006, extra=0.5)
        m.tube([(0.02, 2.58, 0.03), (0.05, 2.3, 0.02), (0.03, 0.05, 0.02)], 0.004, BLACK, PAINT, 5, extra=0.6)
    return m


def bench(d):  # looks to +z
    m, brown, iron = Mesh(), (0.30, 0.155, 0.07), (0.018, 0.028, 0.022)
    if d < 2:
        for k in range(4):
            m.box((0, 0.445, -0.20 + k * 0.112), (1.78, 0.034, 0.096), brown, WOOD, 0.007 if d == 0 else 0)
        for k in range(3):
            y = 0.58 + k * 0.125
            m.box((0, y, -0.268 - k * 0.030), (1.78, 0.098, 0.032), brown, WOOD, 0.007 if d == 0 else 0, turn((1, 0, 0), -14))
    else:
        m.box((0, 0.445, -0.03), (1.78, 0.034, 0.43), brown, WOOD)
        m.box((0, 0.70, -0.30), (1.78, 0.36, 0.03), brown, WOOD, rot=turn((1, 0, 0), -14))
    for x in (-0.68, 0.68):
        n = pick(d, 8, 4, 4)
        w = pick(d, 0.022, 0.024, 0.026)
        m.tube([(x, 0, 0.20), (x, 0.22, 0.13), (x, 0.42, 0.17), (x, 0.42, -0.22), (x, 0.92, -0.36)], w, iron, PAINT, n, extra=0.45)
        m.tube([(x, 0, -0.34), (x, 0.24, -0.20), (x, 0.42, -0.22)], w, iron, PAINT, n, extra=0.45)
        if d == 0:
            m.tube(np.vstack([arc((x, 0.60, -0.27), (x, 0.70, 0.02), (x, 0.64, 0.20), 8), arc((x, 0.64, 0.20), (x, 0.55, 0.26), (x, 0.42, 0.18), 5)[1:]]), 0.017, iron, PAINT, 8, extra=0.45)
    return m


def container(d):  # the green rubbish container of Greek towns, 1100 litres; its front looks to +z
    m, green = Mesh(), (0.022, 0.105, 0.045)
    W, D, H, y0 = 1.24, 0.92, 1.02, 0.20
    ring = lambda y, w, dd: np.array([[x, y, -z] for x, z in rounded(w, dd, 0.07, pick(d, 4, 2, 1))])
    m.loft([ring(y0, W * 0.84, D * 0.76), ring(y0 + 0.05, W * 0.86, D * 0.78), ring(y0 + H - 0.10, W, D), ring(y0 + H - 0.10, W + 0.07, D + 0.07), ring(y0 + H, W + 0.07, D + 0.07)], green, OWN, extra=0.52)
    n = pick(d, 10, 5, 3)
    t = np.linspace(0, np.pi, n + 1)
    lid = lambda x, k: np.array([[x, y0 + H + 0.26 * k * np.sin(a) + 0.004, np.cos(a) * (D / 2 + 0.05)] for a in t] )
    m.loft([lid(-W / 2 - 0.05, 0.90), lid(-W / 2 + 0.03, 1.0), lid(W / 2 - 0.03, 1.0), lid(W / 2 + 0.05, 0.90)], green, OWN, extra=0.48)
    if d < 2:
        for x in (-0.36, 0.0, 0.36):
            m.box((x, y0 + 0.50, D * 0.445), (0.05, 0.62, 0.03), green, OWN, 0.01, turn((1, 0, 0), 5.5), extra=0.52)
        m.tube([(-W / 2 - 0.02, y0 + H - 0.02, D / 2 + 0.10), (W / 2 + 0.02, y0 + H - 0.02, D / 2 + 0.10)], 0.016, GALV, STEEL, 8)
        for s in (-1, 1):
            m.tube([(s * (W / 2 + 0.02), y0 + 0.78, 0), (s * (W / 2 + 0.10), y0 + 0.78, 0)], 0.022, GALV, STEEL, 10)
    for x in (-0.44, 0.44):
        for z in (-0.28, 0.28):
            m.tube([(x - 0.024, 0.10, z), (x + 0.024, 0.10, z)], 0.10, BLACK, PAINT, pick(d, 18, 9, 6), extra=0.7)
            if d < 2:
                m.box((x, 0.17, z), (0.065, 0.10, 0.09), GALV, STEEL)
    return m


def shrine(d):  # the small chapels beside Greek roads; the door looks to the road, +z
    m = Mesh()
    white, red = (0.70, 0.69, 0.66), (0.36, 0.105, 0.055)
    m.box((0, 0.06, 0), (0.62, 0.12, 0.56), (0.40, 0.39, 0.36), CONCRETE, 0.01 if d == 0 else 0)
    m.box((0, 0.56, 0), (0.34, 0.92, 0.30), white, PAINT, 0.01 if d == 0 else 0, extra=0.85)
    m.box((0, 1.05, 0), (0.62, 0.06, 0.52), white, PAINT, 0.008 if d == 0 else 0, extra=0.85)
    # little house: walls with an opening, a lamp and an icon inside
    m.box((0, 1.345, -0.215), (0.52, 0.53, 0.02), white, PAINT, extra=0.85)
    for x in (-0.25, 0.25):
        m.box((x, 1.345, 0), (0.02, 0.53, 0.43), white, PAINT, extra=0.85)
    m.box((0, 1.10, 0.205), (0.52, 0.04, 0.02), white, PAINT, extra=0.85)
    m.box((0, 1.585, 0.205), (0.52, 0.05, 0.02), white, PAINT, extra=0.85)
    m.box((0, 1.34, -0.20), (0.24, 0.30, 0.01), (0.42, 0.26, 0.06), PAINT, extra=0.35)
    m.box((0, 1.34, 0.21), (0.46, 0.44, 0.006), (0.5, 0.6, 0.58), PANE)
    if d < 2:
        for x in (-0.225, 0.0, 0.225):
            m.box((x, 1.34, 0.214), (0.022, 0.46, 0.014), (0.10, 0.055, 0.03), PAINT, extra=0.5)
        m.tube([(0.09, 1.12, -0.05), (0.09, 1.17, -0.05)], 0.022, (0.55, 0.10, 0.05), LAMP, 10, extra=1)
    for s in (-1, 1):  # roof
        m.box((s * 0.165, 1.70, 0), (0.385, 0.035, 0.56), red, PAINT, 0.006 if d == 0 else 0, turn((0, 0, 1), -s * 28), extra=0.75)
    for z in (-0.215, 0.215):  # gables
        m.put([(-0.26, 1.60, z), (0.26, 1.60, z), (0, 1.755, z)], (0, 0, np.sign(z)), [[0, 1, 2]] if z > 0 else [[0, 2, 1]], white, PAINT, extra=0.85)
    m.box((0, 1.92, 0), (0.030, 0.26, 0.022), WHITE, PAINT, extra=0.5)
    m.box((0, 1.96, 0), (0.15, 0.030, 0.022), WHITE, PAINT, extra=0.5)
    return m


def kiosk(d):  # periptero: open side looks to +z
    m = Mesh()
    yellow, dark, W, D = (0.52, 0.40, 0.16), (0.10, 0.115, 0.12), 2.1, 1.9
    m.box((0, 0.08, 0), (W + 0.3, 0.16, D + 0.3), (0.36, 0.35, 0.33), CONCRETE, 0.015 if d == 0 else 0)
    m.box((0, 1.30, 0), (W, 2.28, D), yellow, PAINT, 0.03 if d == 0 else 0, extra=0.5)
    m.box((0, 2.52, 0.10), (W + 1.7, 0.16, D + 1.9), dark, PAINT, 0.03 if d == 0 else 0, extra=0.45, faces={'y-': (PAINT, 0.6, (0.6, 0.6, 0.58))})
    m.box((0, 2.74, 0.10), (W + 1.3, 0.30, D + 1.5), (0.70, 0.69, 0.66), PAINT, 0.02 if d == 0 else 0, extra=0.5)
    for s, rot in ((1, np.eye(3)), (-1, turn((0, 1, 0), 180))):
        m.plate(rounded(2.2, 0.27, 0.02, 1), 0.01, WHITE, (SIGN, CELL['kiosk'], WHITE), (PAINT, 0.4, GREY), (PAINT, 0.4, GREY), (rot, np.array([0, 2.74, 0.10 + s * ((D + 1.5) / 2 + 0.008)])),
                lambda q: np.c_[q[:, 0] / 2.2 + 0.5, 0.5 - q[:, 1] / 2.2])
    m.box((0, 1.72, D / 2 + 0.004), (1.15, 0.75, 0.02), (0.02, 0.022, 0.025), PAINT, extra=0.3)  # the opening
    colours = [(0.5, 0.05, 0.04), (0.04, 0.12, 0.40), (0.55, 0.42, 0.05), (0.06, 0.28, 0.10), (0.55, 0.54, 0.50), (0.35, 0.13, 0.03), (0.60, 0.25, 0.05), (0.10, 0.10, 0.11)]
    rng = np.random.default_rng(5)
    if d < 2:  # shelves full of newspapers, sweets and tobacco
        rows, n = 4, pick(d, 14, 6)
        for face in range(3):
            rot, at = (np.eye(3), (0, 0, D / 2)) if face == 0 else (turn((0, 1, 0), 90 if face == 1 else -90), ((W / 2) * (1 if face == 1 else -1), 0, 0))
            for r in range(rows if face else 2):
                y = 0.42 + r * 0.36
                m.box(np.array(at) + rot @ np.array([0, y - 0.15, 0.17]), (1.8, 0.02, 0.34), GREY, STEEL, rot=rot)
                for k in range(n):
                    w = 1.76 / n
                    h = rng.uniform(0.12, 0.27)
                    m.box(np.array(at) + rot @ np.array([-0.88 + (k + 0.5) * w, y - 0.14 + h / 2, 0.17]), (w * 0.88, h, rng.uniform(0.16, 0.30)), colours[rng.integers(8)], PAINT, rot=rot, extra=0.45, skip=('y-', 'z-'))
        for x in (-1.45, 1.45):  # refrigerators
            m.box((x, 0.98, 0.95), (0.62, 1.86, 0.62), (0.60, 0.60, 0.60), PAINT, 0.02 if d == 0 else 0, extra=0.35)
            m.box((x, 1.05, 1.262), (0.52, 1.42, 0.01), (0.03, 0.04, 0.05), DARKGLASS)
            for r in range(5):
                for k in range(pick(d, 6, 0)):
                    m.tube([(x - 0.21 + k * 0.084, 0.42 + r * 0.27, 1.272), (x - 0.21 + k * 0.084, 0.60 + r * 0.27, 1.272)], 0.030, colours[rng.integers(8)], PAINT, 6, extra=0.3)
    return m


def km(d):  # stone with the kilometres
    m = Mesh()
    m.box((0, 0.44, 0), (0.30, 0.88, 0.14), (0.68, 0.67, 0.63), PAINT, 0.03 if d == 0 else 0, extra=0.85, faces={'z-': (PAINT, 0.8, (0.70, 0.69, 0.65))})
    if d < 2:
        m.box((0, 0.80, -0.002), (0.305, 0.12, 0.142), (0.48, 0.36, 0.03), PAINT, 0.03 if d == 0 else 0, extra=0.8)
    return m


def ac(d):  # outdoor unit on the wall behind it (-z); its fan looks to +z
    m, c = Mesh(), (0.60, 0.59, 0.55)
    m.box((0, 0.29, 0.20), (0.79, 0.55, 0.27), c, PAINT, 0.014 if d == 0 else 0, extra=0.5, faces={'z+': (FAN, 0, c)})
    if d < 2:
        for x in (-0.27, 0.27):  # brackets
            m.box((x, 0.0, 0.17), (0.035, 0.03, 0.36), GALV, STEEL)
            m.box((x, 0.14, 0.012), (0.035, 0.30, 0.022), GALV, STEEL)
        m.tube([(0.41, 0.16, 0.14), (0.47, 0.14, 0.12), (0.47, 0.40, 0.03), (0.47, 0.62, 0.02)], 0.022, (0.62, 0.61, 0.58), PAINT, pick(d, 8, 5), extra=0.7)
    return m


def fuel(d):  # canopy and pumps of a petrol station; cars pass along x on both sides of the pumps, the road is at +z
    m = Mesh()
    W, D, H, F = 12.0, 8.0, 4.75, 0.85
    white = (0.66, 0.67, 0.67)
    m.box((0, H + 0.03, 0), (W - 0.10, 0.06, D - 0.10), (0.62, 0.63, 0.63), PAINT, extra=0.6)
    m.box((0, H + F - 0.10, 0), (W - 0.10, 0.06, D - 0.10), (0.35, 0.35, 0.34), PAINT, extra=0.8)
    for x, z, sx, sz in ((0, D / 2, W, 0.07), (0, -D / 2, W, 0.07), (W / 2, 0, 0.07, D), (-W / 2, 0, 0.07, D)):
        m.box((x, H + F / 2, z), (sx, F, sz), white, OWN, 0.012 if d == 0 else 0, extra=0.35)
        m.box((x * 1.004, H + 0.10, z * 1.006), (sx * 1.004, 0.10, sz * 1.004), white, LITBOARD, extra=0.6)
    if d < 2:
        for k in range(4):  # lamps in the ceiling
            for z in (-2.3, 2.3):
                m.box((-4.2 + k * 2.8, H - 0.005, z), (0.55, 0.03, 0.55), (0.8, 0.8, 0.8), LAMP, skip=('y+',))
        for k in range(pick(d, 12, 0)):
            m.box((-W / 2 + (k + 0.5) * W / 12, H - 0.004, 0), (0.02, 0.012, D - 0.2), GREY, PAINT, extra=0.6, skip=('y+',))
    for x in (-3.3, 3.3):
        m.box((x, -0.22, 0), (3.6, 0.76, 1.05), (0.42, 0.41, 0.39), CONCRETE, 0.03 if d == 0 else 0)
        m.box((x, 0.08, 0), (3.64, 0.10, 1.09), (0.55, 0.42, 0.03), PAINT, 0.03 if d == 0 else 0, extra=0.7)
        m.box((x, H / 2, 0), (0.34, H, 0.34), white, PAINT, 0.02 if d == 0 else 0, extra=0.4)
        if d < 2:
            m.box((x, 0.60, 0), (0.37, 0.90, 0.37), (0.55, 0.42, 0.03), PAINT, 0.02 if d == 0 else 0, extra=0.6)
        for s in (-1, 1):
            c = np.array([x + s * 1.02, 0.16, 0.0])
            m.box(c + (0, 0.88, 0), (1.02, 1.76, 0.52), (0.62, 0.63, 0.63), PAINT, 0.03 if d == 0 else 0, extra=0.35)
            m.box(c + (0, 1.83, 0), (1.06, 0.20, 0.56), white, OWN, 0.02 if d == 0 else 0, extra=0.35)
            for q in (-1, 1):
                rot = np.eye(3) if q > 0 else turn((0, 1, 0), 180)
                m.box(c + (0, 1.36, q * 0.262), (0.56, 0.34, 0.012), (0.02, 0.03, 0.03), DARKGLASS)
                if d == 0:
                    for k in range(3):  # nozzles in their holders and the hoses
                        a = c + rot @ np.array([-0.30 + k * 0.30, 0.86, 0.262])
                        colour = ((0.02, 0.22, 0.05), (0.02, 0.02, 0.02), (0.45, 0.03, 0.02))[k]
                        m.box(a + rot @ np.array([0, 0, 0.02]), (0.15, 0.26, 0.05), BLACK, PAINT, 0.01, extra=0.5)
                        m.box(a + rot @ np.array([0, 0.03, 0.06]), (0.045, 0.15, 0.06), colour, PAINT, 0.012, extra=0.4)
                        m.tube(np.vstack([arc(a + rot @ np.array([0, -0.04, 0.06]), a + rot @ np.array([0.03, -0.75, 0.16]), a + rot @ np.array([0.10, -0.55, 0.08]), 7),
                                          arc(a + rot @ np.array([0.10, -0.55, 0.08]), a + rot @ np.array([0.15, 0.3, 0.02]), a + rot @ np.array([0.12, 0.62, 0.0]), 5)[1:]]), 0.014, BLACK, PAINT, 7, extra=0.6)
                elif d == 1:
                    m.box(c + (0, 0.86, q * 0.275), (0.78, 0.26, 0.05), BLACK, PAINT, extra=0.5)
        if d == 0:  # paper towels, water, bin
            m.box((x, 0.55, 0.36), (0.30, 0.62, 0.24), (0.05, 0.10, 0.28), PAINT, 0.02, extra=0.5)
            m.tube([(x + 0.0, 0.16, -0.36), (x + 0.0, 0.62, -0.36)], 0.13, (0.05, 0.10, 0.28), PAINT, 18, extra=0.5)
    return m


def totem(d):  # prices beside the road; both faces are written on by src/world/SignBoards.cpp
    m = Mesh()
    m.box((0, 0.10, 0), (2.0, 0.20, 0.55), (0.42, 0.41, 0.39), CONCRETE, 0.02 if d == 0 else 0)
    m.box((0, 2.95, 0), (1.80, 5.50, 0.30), (0.66, 0.67, 0.67), OWN, 0.03 if d == 0 else 0, extra=0.35)
    for q in (-1, 1):
        m.box((0, 2.15, q * 0.152), (1.62, 3.10, 0.012), (0.012, 0.013, 0.015), DARKGLASS)
    return m


def wind(d):  # wind turbine of 2 megawatts; the blades turn around z at the height of the hub, see shaders/prop.hlsl
    m, white, H = Mesh(), (0.68, 0.69, 0.70), 78.0
    m.lathe([(2.05, -1.0), (2.05, 0.0), (1.95, 8.0), (1.75, 30.0), (1.45, 60.0), (1.25, H - 1.6)], white, PAINT, pick(d, 40, 18, 8), extra=0.45)
    m.lathe([(3.2, -1.0), (3.2, 0.12), (2.0, 0.16)], (0.40, 0.39, 0.37), CONCRETE, pick(d, 32, 16, 8), extra=0.9)
    if d == 0:
        m.box((0, 1.35, 2.03), (0.95, 2.1, 0.10), (0.42, 0.43, 0.44), PAINT, 0.03, extra=0.5)
        for k in range(5):
            m.box((0, 0.10 + k * 0.05, 2.55 - k * 0.09), (1.1, 0.06, 0.9 - k * 0.18), GREY, STEEL)
    ring = lambda z, w, h, y: np.array([[p[0] * w / 2, y + p[1] * h / 2, z] for p in rounded(2, 2, 0.45, pick(d, 5, 2, 1))])
    m.loft([ring(-6.0, 2.5, 2.4, H), ring(-5.6, 3.2, 3.2, H), ring(0.0, 3.4, 3.5, H), ring(2.4, 3.0, 3.1, H), ring(2.9, 2.4, 2.5, H)], white, PAINT, extra=0.4)
    n = pick(d, 24, 12, 6)
    disc_ = lambda z, r: np.array([[np.cos(t) * r, H + np.sin(t) * r, z] for t in np.linspace(0, 2 * np.pi, n, endpoint=False)])
    m.loft([disc_(2.95, 1.30), disc_(3.6, 1.45), disc_(4.4, 1.30), disc_(5.0, 0.80), disc_(5.25, 0.25)], white, BLADE, extra=0.35)
    k = pick(d, 14, 8, 6)
    t = np.linspace(0, 2 * np.pi, k, endpoint=False)
    for b in range(3):
        q = turn((0, 0, 1), 120 * b)
        rings = []
        for s in pick(d, (0.0, 0.03, 0.10, 0.20, 0.35, 0.5, 0.65, 0.8, 0.92, 0.985, 1.0), (0.0, 0.08, 0.22, 0.6, 1.0), (0.0, 0.2, 1.0)):
            r = 1.1 + s * 39.0
            chord = np.interp(s, [0, 0.04, 0.2, 0.6, 0.95, 1.0], [1.7, 1.75, 3.0, 1.75, 0.75, 0.25])
            thick = np.interp(s, [0, 0.04, 0.2, 0.6, 1.0], [1.7, 1.7, 0.75, 0.30, 0.05])
            twist = np.radians(np.interp(s, [0, 0.2, 0.6, 1.0], [16, 14, 4, 0]))
            x, z = (np.cos(t) + np.interp(s, [0, 0.2, 1], [0, 0.30, 0.25])) * chord / 2, np.sin(t) * thick / 2 * (0.75 + 0.25 * np.cos(t))
            c, e = np.cos(twist), np.sin(twist)
            ring_ = np.c_[x * c - z * e, np.full(k, r), x * e + z * c + 3.9 + s * s * 0.8]
            rings.append(ring_ @ q.T + (0, H, 0))
        m.loft(rings, white, BLADE, extra=0.35)
    return m


def lighthouse(d):
    m, white = Mesh(), (0.72, 0.71, 0.68)
    n = pick(d, 40, 18, 8)
    m.lathe([(2.7, -1.0), (2.7, 0.5), (2.35, 0.55)], (0.45, 0.43, 0.39), CONCRETE, n, extra=0.9)
    m.lathe([(2.2, 0.5), (1.55, 8.6), (1.75, 9.0), (2.25, 9.15), (2.25, 9.40), (1.3, 9.42)], white, PAINT, n, extra=0.8)
    m.lathe([(1.15, 9.4), (1.15, 10.2), (1.05, 10.22)], white, PAINT, n, extra=0.7)
    m.lathe([(1.02, 10.2), (1.02, 12.1)], (0.8, 0.9, 0.9), PANE, n)
    m.lathe([(0.30, 10.3), (0.42, 10.8), (0.42, 11.4), (0.30, 11.8)], (0.9, 0.9, 0.85), LAMP, pick(d, 20, 10, 6), extra=2)
    m.lathe([(1.25, 12.08), (1.22, 12.2), (0.75, 12.85), (0.18, 13.2), (0.14, 13.5), (0.02, 13.6)], (0.30, 0.035, 0.025), PAINT, n, extra=0.45)
    if d < 2:
        for k in range(8):
            a = 2 * np.pi * k / 8
            m.tube([(1.03 * np.cos(a), 10.2, 1.03 * np.sin(a)), (1.03 * np.cos(a), 12.1, 1.03 * np.sin(a))], 0.03, (0.30, 0.035, 0.025), PAINT, 6, extra=0.45)
        for y in (9.85, 10.25):
            m.tube([(2.15 * np.cos(a), y, 2.15 * np.sin(a)) for a in np.linspace(0, 2 * np.pi, pick(d, 36, 16) + 1)], 0.022, BLACK, PAINT, 5, caps=False, extra=0.5)
        for k in range(pick(d, 24, 12)):
            a = 2 * np.pi * k / pick(d, 24, 12)
            m.tube([(2.15 * np.cos(a), 9.38, 2.15 * np.sin(a)), (2.15 * np.cos(a), 10.25, 2.15 * np.sin(a))], 0.014, BLACK, PAINT, 5, extra=0.5)
        m.box((0, 1.55, 2.12), (0.95, 2.05, 0.22), (0.10, 0.06, 0.035), WOOD, 0.02 if d == 0 else 0)
        for y in (4.0, 6.6):
            m.box((0, y, 2.2 - 0.08 * (y - 0.5)), (0.55, 0.85, 0.22), (0.02, 0.03, 0.035), DARKGLASS)
    return m


def toll_booth(d):  # cars drive to -z; the clerk's window looks to +x
    m = Mesh()
    W, D, H = 1.16, 2.40, 2.36
    white, blue, frame = (0.66, 0.67, 0.67), (0.02, 0.09, 0.30), (0.10, 0.105, 0.11)
    b = 0.012 if d == 0 else 0
    m.box((0, 0.04, 0), (W + 0.10, 0.08, D + 0.10), (0.42, 0.41, 0.39), CONCRETE, b)
    m.box((0, 0.56, 0), (W, 0.96, D), white, PAINT, 0.03 if d == 0 else 0, extra=0.38)
    m.box((0, 0.90, 0), (W + 0.012, 0.16, D + 0.012), blue, PAINT, b, extra=0.35)
    for x in (-1, 1):
        for z in (-1, -0.33, 0.33, 1) if d < 2 else (-1, 1):
            m.box((x * (W / 2 - 0.035), 1.55, z * (D / 2 - 0.035)), (0.07, 1.06, 0.07), frame, PAINT, b, extra=0.35)
    for x in (-1, 1):
        m.box((x * (W / 2 - 0.02), 1.53, 0), (0.010, 0.98, D - 0.12), (0.8, 0.9, 0.9), PANE)
    for z in (-1, 1):
        m.box((0, 1.53, z * (D / 2 - 0.02)), (W - 0.12, 0.98, 0.010), (0.8, 0.9, 0.9), PANE)
    m.box((0, H - 0.16, 0), (W + 0.02, 0.20, D + 0.02), white, PAINT, b, extra=0.4)
    m.box((0, H - 0.02, 0), (W + 0.42, 0.09, D + 0.34), (0.40, 0.41, 0.42), PAINT, 0.02 if d == 0 else 0, extra=0.45)
    m.box((0, H - 0.265, 0), (0.30, 0.02, 1.5), (0.8, 0.8, 0.78), LAMP, extra=1)
    m.box((W / 2 + 0.10, 1.04, 0.05), (0.26, 0.035, 0.72), (0.45, 0.46, 0.47), STEEL, b)  # counter for the money
    if d < 2:
        m.box((0.05, 1.06, -0.10), (0.55, 0.04, 1.3), (0.16, 0.12, 0.08), WOOD, b)  # desk
        m.box((0.12, 1.28, -0.42), (0.06, 0.34, 0.46), BLACK, PAINT, 0.012 if d == 0 else 0, extra=0.35)
        m.box((0.152, 1.28, -0.42), (0.004, 0.28, 0.40), (0.05, 0.20, 0.45), LITBOARD)
        m.box((0.20, 1.10, 0.30), (0.26, 0.10, 0.30), DARK, PAINT, 0.012 if d == 0 else 0, extra=0.5)
        m.box((-0.25, 0.72, 0.15), (0.48, 0.10, 0.48), (0.02, 0.025, 0.03), PAINT, 0.03 if d == 0 else 0, extra=0.8)  # chair
        m.box((-0.47, 1.12, 0.15), (0.08, 0.62, 0.44), (0.02, 0.025, 0.03), PAINT, 0.03 if d == 0 else 0, extra=0.8)
        m.box((0.10, H + 0.16, 0.55), (0.72, 0.28, 0.80), (0.60, 0.60, 0.58), PAINT, 0.02 if d == 0 else 0, extra=0.5)  # air conditioner
        m.box((W / 2 - 0.06, 1.75, 1.42), (0.16, 0.42, 0.34), DARK, PAINT, 0.012 if d == 0 else 0, extra=0.4)  # machine for cards
        m.box((W / 2 - 0.06, 0.80, 1.42), (0.13, 1.50, 0.13), GALV, STEEL, b)
        m.box((W / 2 + 0.022, 1.80, 1.42), (0.004, 0.16, 0.24), (0.10, 0.42, 0.75), LITBOARD)
    return m


def toll_arm(d):  # the bar is one metre long here; the shader stretches it over the lane and turns it up
    m = Mesh()
    m.box((-0.02, 0.50, 0), (0.30, 1.00, 0.34), (0.60, 0.33, 0.015), PAINT, 0.03 if d == 0 else 0, extra=0.4)
    m.box((-0.02, 1.02, 0), (0.33, 0.05, 0.37), DARK, PAINT, 0.012 if d == 0 else 0, extra=0.5)
    if d == 0:
        m.box((-0.02, 0.52, 0.172), (0.22, 0.70, 0.008), (0.52, 0.28, 0.012), PAINT, 0.002, extra=0.4)
        m.box((0.06, 0.62, 0.180), (0.02, 0.06, 0.012), BLACK, PAINT, extra=0.4)
        m.tube([(0, 0.92, -0.17), (0, 0.92, -0.26)], 0.055, GALV, STEEL, 16)
    for k in range(8 if d < 2 else 4):
        n = 8 if d < 2 else 4
        m.box(((k + 0.5) / n, 0.92, -0.22), (1.0 / n, 0.10, 0.035), (0.62, 0.025, 0.02) if k % 2 else (0.74, 0.74, 0.72), BAR, extra=0.92)
    return m


def toll_cushion(d):  # soft nose of the island
    m = Mesh()
    b = 0.05 if d == 0 else 0
    for k in range(3):
        m.box((0, 0.50, 0.32 - 0.32 * k), (0.86 + 0.05 * k, 0.98, 0.29), (0.60, 0.40, 0.015), PAINT, b, extra=0.55)
    for k in range(pick(d, 5, 3, 2)):
        n = pick(d, 5, 3, 2)
        m.box((0, 0.10 + (k + 0.5) * 0.80 / n, 0.468), (0.80, 0.42 / n, 0.012), BLACK, PAINT, extra=0.6)
    return m


def toll_light(d):  # arrow or cross above the lane; it looks to the cars, +z
    m = Mesh()
    m.box((0, 0, 0), (0.72, 0.72, 0.12), BLACK, PAINT, 0.02 if d == 0 else 0, extra=0.45, faces=None)
    h = 0.31
    m.put([(-h, -h, 0.063), (h, -h, 0.063), (h, h, 0.063), (-h, h, 0.063)], (0, 0, 1), [[0, 1, 2], [0, 2, 3]], (0.02, 0.02, 0.02), LANE, [(0, 1), (1, 1), (1, 0), (0, 0)])
    return m


# Height of the deck of the Rio - Antirrio bridge above the sea, every 40 m from its north end (stage cross of the map)
RIO = [34.4, 36.4, 38.3, 40.1, 41.9, 43.6, 45.3, 46.9, 48.4, 49.9, 51.3, 52.7, 54.0, 55.2, 56.0, 56.0, 56.0, 56.0, 56.0, 56.0, 56.0, 56.0, 56.0, 56.0, 56.0, 56.0, 56.0, 56.0, 56.0, 56.0, 56.0, 56.0, 56.0, 56.0, 56.0, 56.0, 56.0, 56.0, 56.0, 56.0, 56.0, 56.0, 56.0, 56.0, 56.0, 56.0, 56.0, 56.0, 56.0, 56.0, 56.0, 54.8, 53.6, 52.3, 50.9, 49.5, 48.0, 46.5, 44.9, 43.2, 41.4, 39.6, 37.8, 35.8, 33.8, 31.8, 29.7, 27.5, 25.2, 22.9, 20.6]
RIO_PYLONS = (450, 1010, 1570, 2130)


def rio(number):  # one of the four pylons with its 92 cables. x: across the bridge, z: along it, y: above the sea
    def make(d):
        m, white, grey = Mesh(), (0.70, 0.70, 0.68), (0.46, 0.45, 0.43)
        at = RIO_PYLONS[number]
        deck = lambda z: float(np.interp(at + z, np.arange(len(RIO)) * 40.0, RIO))
        top, foot = deck(0) + 104, deck(0) - 27
        n = pick(d, 32, 16, 8)
        m.lathe([(17, -14), (14.0, 1), (13.4, foot)], grey, CONCRETE, n, extra=0.9)
        ring = lambda y, w, r: np.array([[q[0], y, q[1]] for q in rounded(w, w, r, pick(d, 4, 2, 1))])
        m.loft([ring(foot - 0.5, 24, 9), ring(foot + 12, 36, 4), ring(foot + 15.5, 38, 2)], grey, CONCRETE, extra=0.9)
        # four legs lean against each other and carry the head
        joint = deck(0) + 70
        for x in (-1, 1):
            for z in (-1, 1):
                leg = lambda y, c, w: np.array([[x * c + q[0], y, z * c + q[1]] for q in rounded(w, w, 0.5, pick(d, 3, 1, 1))])
                m.loft([leg(foot + 15, 17.0, 4.4), leg(deck(0) + 22, 10.6, 4.1), leg(joint, 2.7, 4.0)], white, CONCRETE, extra=0.8)
        head = lambda y, w, l: np.array([[q[0], y, q[1]] for q in rounded(w, l, 0.8, pick(d, 4, 2, 1))])
        m.loft([head(joint - 3, 7.6, 7.6), head(joint + 6, 5.6, 6.4), head(top - 2, 4.6, 5.6), head(top, 3.2, 4.2)], white, CONCRETE, extra=0.8)
        for k in range(23):
            for z in (-1, 1):
                far = 20 + k * 11.4
                for x in (-1, 1):
                    a, b = np.array([x * 1.9, joint + 3 + k * 1.22, z * 2.4]), np.array([x * 10.9, deck(z * far) - 0.5, z * far])
                    m.tube([a, b], pick(d, 0.11, 0.13, 0.17), (0.74, 0.74, 0.73), PAINT, pick(d, 8, 5, 3), caps=False, extra=0.45)
                    if d == 0:
                        t = unit_(a - b)
                        m.tube([b, b + t * 2.6], 0.17, GREY, STEEL, 10)
        if d < 2:
            m.tube([(0, top, 0), (0, top + 4, 0)], 0.06, GREY, STEEL, 6)
            m.box((0, top + 4.1, 0), (0.35, 0.35, 0.35), (0.8, 0.05, 0.03), LAMP, extra=1)
        return m
    return make


GREEN = (0.030, 0.075, 0.048)  # the paint of railings, lamps and poles in Athens


def lantern(d):  # the old cast iron lamps of Athens and of the promenade of Zea
    m = Mesh()
    s = pick(d, 20, 10, 6)
    iron = lambda profile, y=0: m.lathe(profile, GREEN, PAINT, s, (0, y, 0), extra=0.5)
    iron([(0.25, 0), (0.25, 0.10), (0.21, 0.14), (0.21, 0.42), (0.24, 0.45), (0.24, 0.50), (0.15, 0.58), (0.13, 0.80), (0.155, 0.86), (0.155, 0.90), (0.095, 0.98), (0.080, 1.35), (0.11, 1.40), (0.11, 1.45), (0.062, 1.52),
          (0.050, 2.55), (0.075, 2.59), (0.075, 2.64), (0.045, 2.70), (0.038, 3.55), (0.085, 3.60), (0.085, 3.64), (0.05, 3.68)])
    if d == 0:  # flutes of the foot
        for k in range(8):
            a = k * np.pi / 4
            m.tube([(np.cos(a) * 0.205, 0.16, np.sin(a) * 0.205), (np.cos(a) * 0.205, 0.41, np.sin(a) * 0.205)], 0.018, GREEN, PAINT, 6, extra=0.5)
    # the lantern: narrow below, six panes, a roof with a tip
    n = pick(d, 6, 6, 4)
    ring = lambda r, y: np.array([(r * np.cos(a), y, r * np.sin(a)) for a in np.arange(n) * 2 * np.pi / n])
    m.loft([ring(0.095, 3.68), ring(0.185, 4.13)], (0.86, 0.80, 0.66), LAMP, smooth=False)
    if d < 2:
        for a, b in zip(ring(0.099, 3.67), ring(0.190, 4.14)):
            m.tube([a, b], 0.010, GREEN, PAINT, 5, extra=0.5)
    m.loft([ring(0.215, 4.13), ring(0.215, 4.16), ring(0.12, 4.27), ring(0.05, 4.32)], GREEN, PAINT, extra=0.5)
    m.tube([(0, 4.30, 0), (0, 4.46, 0)], pick(d, 0.018, 0.02, 0.03), GREEN, PAINT, 6, extra=0.5)
    return m


def trolley(d):  # pole that holds the wires of the trolley buses: eight sides, slightly thinner above
    m = Mesh()
    s = pick(d, 8, 8, 5)
    m.tube([(0, 0, 0), (0, 4, 0), (0, 7.9, 0)], [0.150, 0.128, 0.105], GREEN, PAINT, s, extra=0.55, flat=True)
    if d < 2:
        m.tube([(0, 7.88, 0), (0, 7.96, 0)], 0.115, GREEN, PAINT, s, extra=0.55)
        m.tube([(0, 0, 0), (0, 0.05, 0)], 0.24, (0.33, 0.32, 0.30), CONCRETE, 10)
        for y in (6.55, 7.25):  # clamps of the cables
            m.tube([(0, y, 0), (0, y + 0.07, 0)], 0.135, GALV, STEEL, s)
    if d == 0:  # posters and stickers at the height of a hand
        rng = np.random.default_rng(3)
        for k in range(7):
            a = rng.integers(8) * np.pi / 4 + np.pi / 8
            m.box((np.cos(a) * 0.134, rng.uniform(1.0, 1.9), np.sin(a) * 0.134), (0.004, rng.uniform(0.06, 0.22), rng.uniform(0.05, 0.09)), [(0.6, 0.6, 0.58), (0.5, 0.42, 0.1), (0.35, 0.05, 0.05), (0.1, 0.2, 0.4)][rng.integers(4)], PAINT, rot=turn((0, 1, 0), -np.degrees(a)), extra=0.7)
    return m


def hull(m, d, length, beam, high, draught, colours, sheer=0.5, stern=0.75, bow=-1):
    """A ship from ring to ring, its bow to -z. colours: (below the water, side, band below the deck); returns the outline of the deck"""
    steps = pick(d, 14, 8, 5)
    z = np.linspace(0.5, -0.5, steps + 1) * length
    t = np.linspace(0, 1, steps + 1)  # from the stern to the bow
    wide = beam / 2 * np.clip(stern + (1 - stern) * np.sin(np.minimum(t / 0.45, 1) * np.pi / 2), 0, 1) * (1 - np.clip((t - 0.45) / 0.55, 0, 1) ** 2.2 * 0.97)
    top = high + sheer * np.clip((t - 0.35) / 0.65, 0, 1) ** 1.7
    rake = np.clip((t - 0.7) / 0.3, 0, 1) ** 1.5 * length * 0.07
    rows = []
    for k in range(steps + 1):
        row = [(-draught, 0.08), (-draught * 0.5, 0.58), (0.05, 0.86), (top[k] - 0.20, 0.97), (top[k], 1.0)]
        rows.append([(wide[k] * w, y, z[k] - (rake[k] * (y + draught) / (top[k] + draught))) for y, w in row])
    rows = np.array(rows)
    for band, colour in ((0, colours[0]), (1, colours[0]), (2, colours[1]), (3, colours[2])):
        for side in (1, -1):
            q = rows[:, band:band + 2].copy()
            q[:, :, 0] *= side
            n = len(q)
            p = q.reshape(-1, 3)
            tri, normal = [], np.zeros_like(p)
            for i in range(n - 1):
                a, b, c, e = 2 * i, 2 * i + 1, 2 * i + 3, 2 * i + 2
                f = np.cross(p[c] - p[a], p[e] - p[b])
                flip = f[0] * side < 0 or (abs(f[0]) < 1e-9 and f[1] > 0)
                f = -f if flip else f
                for v in (a, b, c, e):
                    normal[v] += f
                quad = [[a, c, b], [a, e, c]] if np.dot(np.cross(p[c] - p[a], p[b] - p[a]), f) > 0 else [[a, b, c], [a, c, e]]
                tri += quad
            m.put(p, normal, tri, colour, PAINT, p[:, [2, 1]], 0.25)
    edge = rows[0]
    back = np.vstack([edge * (1, 1, 1), edge[::-1] * (-1, 1, 1)])  # the stern
    c = back.mean(0)
    k = len(back)
    tri = [[0, 1 + j, 1 + (j + 1) % k] for j in range(k)]
    if np.cross(back[1] - c, back[2] - c)[2] < 0:
        tri = [x[::-1] for x in tri]
    m.put(np.vstack([c, back]), (0, 0, 1), tri, colours[1], PAINT, None, 0.25)
    return rows[:, 4]


def deck(m, outline, down, colour, material=WOOD, inside=0.94):
    o = outline * (inside, 1, 1) - (0, down, 0)
    n = len(o)
    p = np.vstack([o, o * (-1, 1, 1)])
    tri = []
    for i in range(n - 1):
        tri += [[i, i + 1, n + i + 1], [i, n + i + 1, n + i]]
    f = np.cross(p[tri[0][1]] - p[tri[0][0]], p[tri[0][2]] - p[tri[0][0]])
    m.put(p, (0, 1, 0), tri if f[1] > 0 else [x[::-1] for x in tri], colour, material, p[:, [0, 2]], 0.6)


def fishboat(d):  # a small caique, 7.4 m
    m = Mesh()
    white, blue, red = (0.70, 0.70, 0.67), (0.035, 0.13, 0.34), (0.36, 0.045, 0.035)
    o = hull(m, d, 7.4, 2.6, 0.72, 0.55, (red, white, blue), 0.62, 0.62)
    deck(m, o, 0.10, (0.34, 0.24, 0.14))
    b = 0.02 if d == 0 else 0
    m.box((0, 1.32, 0.35), (1.35, 1.35, 1.30), white, PAINT, b, extra=0.35)  # wheelhouse
    m.box((0, 2.04, 0.35), (1.60, 0.07, 1.65), blue, PAINT, b, extra=0.4)
    m.box((0, 1.62, 0.35), (1.37, 0.42, 1.06), (0.02, 0.03, 0.035), DARKGLASS)
    m.box((0, 1.62, 0.35), (1.10, 0.42, 1.32), (0.02, 0.03, 0.035), DARKGLASS)
    if d < 2:
        m.tube([(0, 0.7, -1.6), (0, 3.7, -1.6)], [0.05, 0.03], (0.42, 0.29, 0.15), PAINT, 8, extra=0.6)
        for x in (-0.95, 0.95):  # awning over the stern
            m.tube([(x, 0.7, 3.2), (x, 2.05, 3.2)], 0.022, GALV, STEEL, 6)
        m.box((0, 2.07, 2.15), (2.05, 0.03, 2.30), (0.09, 0.33, 0.24), PAINT, extra=0.9)
        rng = np.random.default_rng(8)
        for k in range(pick(d, 7, 3)):  # boxes, nets, buoys
            c = [(0.55, 0.40, 0.03), (0.50, 0.12, 0.02), (0.6, 0.6, 0.57), (0.05, 0.25, 0.33)][k % 4]
            m.box((rng.uniform(-0.6, 0.6), 0.80, rng.uniform(1.5, 3.0)), (0.55, 0.32, 0.38), c, PAINT, b, turn((0, 1, 0), rng.uniform(0, 90)), extra=0.7)
        for z in (-1.8, 0, 1.8):  # fenders
            for x in (-1, 1):
                m.tube([(x * 1.36, 0.18, z), (x * 1.36, 0.62, z)], 0.10, (0.02, 0.02, 0.022), PAINT, 8, extra=0.8)
    return m


def yacht(d):  # a motor yacht, 19 m
    m = Mesh()
    white, glass = (0.78, 0.78, 0.77), (0.012, 0.016, 0.02)
    o = hull(m, d, 19, 5.0, 1.75, 1.1, ((0.02, 0.03, 0.05), white, white), 0.9, 0.92)
    deck(m, o, 0.06, (0.50, 0.36, 0.22))
    def cabin(y0, y1, z0, z1, w0, w1, slope, colour, material, extra=0.25):  # both ends lean back
        def ring(y, w, s):
            return np.array([(-w, y, z1), (w, y, z1), (w, y, z0 + s + 1.2), (w * 0.72, y, z0 + s), (-w * 0.72, y, z0 + s), (-w, y, z0 + s + 1.2)])
        m.loft([ring(y0, w0, 0), ring(y1, w1, slope)], colour, material, extra=extra, smooth=False)
    cabin(1.70, 2.25, -5.6, 5.6, 2.02, 1.98, 0.9, white, PAINT)
    cabin(2.25, 2.98, -4.7, 5.0, 1.93, 1.80, 1.5, glass, DARKGLASS, 0)
    cabin(2.98, 3.30, -3.1, 6.9, 2.05, 2.05, 0.3, white, PAINT)
    cabin(3.30, 3.95, -1.6, 2.0, 1.50, 1.36, 1.2, glass, DARKGLASS, 0)
    cabin(3.95, 4.10, -0.3, 3.6, 1.65, 1.60, 0.2, white, PAINT)
    m.box((0, 1.05, -1.0), (5.02, 0.30, 7.0), glass, DARKGLASS)  # windows of the hull
    if d < 2:
        m.tube([(0, 4.1, 2.6), (0, 5.4, 3.1)], 0.06, white, PAINT, 8, extra=0.3)
        m.box((0, 5.0, 2.95), (1.5, 0.10, 0.22), white, PAINT, extra=0.3)
        for x in (-1, 1):  # railing at the bow
            pts = [(x * a, h + 0.75, z) for a, h, z in o[len(o) // 2:]]
            m.tube(pts, 0.022, GALV, STEEL, 6)
            for a, h, z in o[len(o) // 2:]:
                m.tube([(x * a * 0.98, h, z), (x * a, h + 0.75, z)], 0.016, GALV, STEEL, 5)
    return m


def sailboat(d):  # 12 m, the sails are down
    m = Mesh()
    white = (0.76, 0.76, 0.75)
    o = hull(m, d, 12, 3.7, 1.15, 0.7, ((0.03, 0.05, 0.12), white, (0.05, 0.10, 0.26)), 0.30, 0.78)
    deck(m, o, 0.04, (0.62, 0.60, 0.55), PAINT)
    b = 0.05 if d == 0 else 0
    m.box((0, 1.42, -0.8), (1.9, 0.50, 4.4), white, PAINT, b, extra=0.3)
    m.box((0, 1.45, -0.8), (1.93, 0.20, 3.4), (0.015, 0.02, 0.03), DARKGLASS)
    mast = pick(d, 0.085, 0.09, 0.11)
    m.tube([(0, 1.1, -1.3), (0, 16.4, -1.2)], [mast, mast * 0.7], (0.62, 0.63, 0.64), STEEL, pick(d, 10, 6, 4))
    m.tube([(0, 2.35, -1.2), (0, 2.45, 3.4)], pick(d, 0.17, 0.17, 0.2), (0.045, 0.10, 0.25), PAINT, pick(d, 10, 6, 4), extra=0.9)  # the sail in its cover
    if d < 2:
        for y, w in ((6.4, 1.25), (11.2, 0.95)):
            m.tube([(-w, y, -1.05), (w, y, -1.05)], 0.03, (0.62, 0.63, 0.64), STEEL, 6)
        m.tube([(0, 1.35, -5.9), (0, 15.9, -1.35)], 0.055 if d == 0 else 0.06, (0.70, 0.70, 0.68), PAINT, 6, extra=0.8)  # the rolled foresail
        for x in (-1, 1):
            for y, w in ((6.4, 1.25), (11.2, 0.95)):
                m.tube([(x * 1.7, 1.2, -0.9), (x * w, y, -1.05), (0, min(y + 4.6, 16.2), -1.2)], 0.012, GALV, STEEL, 4)
        m.tube([(0, 1.2, 5.8), (0, 16.3, -1.2)], 0.012, GALV, STEEL, 4)
    return m


def bollard(d):
    m = Mesh()
    s = pick(d, 16, 9, 6)
    m.lathe([(0.075, 0), (0.075, 0.03), (0.057, 0.035), (0.057, 0.88), (0.050, 0.905), (0, 0.915)], GREEN, PAINT, s, extra=0.45)
    if d < 2:
        m.tube([(0, 0.76, 0), (0, 0.81, 0)], 0.0585, (0.62, 0.42, 0.02), PAINT, s, extra=0.4)
        for y in (0.835, 0.86):
            m.tube([(0, y, 0), (0, y + 0.008, 0)], 0.0585, (0.6, 0.6, 0.58), PAINT, s, extra=0.4)
    return m


def cabinet(d):  # telephone and electricity; the doors look to +z
    m, grey = Mesh(), (0.40, 0.41, 0.40)
    b = 0.012 if d == 0 else 0
    m.box((0, 0.10, 0), (1.10, 0.20, 0.46), (0.36, 0.35, 0.32), CONCRETE, b)
    m.box((0, 0.70, 0), (1.00, 1.00, 0.38), grey, PAINT, b, extra=0.55)
    m.loft([np.array([(-0.54, 1.20, z), (0.54, 1.20, z), (0.54, 1.24, z), (0.54 - abs(z) * 0, 1.24 + 0.09 * (1 - abs(z) / 0.23), z), (-0.54, 1.24 + 0.09 * (1 - abs(z) / 0.23), z), (-0.54, 1.24, z)]) for z in (-0.23, 0.0, 0.23)], grey, PAINT, extra=0.55, smooth=False)
    if d < 2:
        m.box((0, 0.70, 0.192), (0.012, 0.92, 0.006), DARK, PAINT, extra=0.6)
        for x in (-0.07, 0.07):
            m.box((x, 0.72, 0.198), (0.03, 0.09, 0.018), DARK, STEEL)
        if d == 0:
            rng = np.random.default_rng(4)
            for k in range(6):  # torn posters
                m.box((rng.uniform(-0.4, 0.4), rng.uniform(0.45, 1.0), 0.1935), (rng.uniform(0.08, 0.22), rng.uniform(0.10, 0.28), 0.004), [(0.6, 0.6, 0.57), (0.5, 0.45, 0.25), (0.25, 0.32, 0.45)][k % 3], PAINT, extra=0.8)
    return m


def leaves(m, d, middle, size, number, seed):  # a bush cut short: small plates on a round body
    rng = np.random.default_rng(seed)
    n = pick(d, number, number // 4, 0)
    body = [(max(np.sin(a), 0.0) * 0.86, -np.cos(a) * 0.86) for a in np.linspace(0.05, np.pi - 0.05, pick(d, 9, 6, 4))]
    m.lathe([(r * size[0], y * size[1]) for r, y in body], (0.022, 0.050, 0.016), PAINT, pick(d, 14, 8, 6), middle, extra=0.95)
    for k in range(n):
        v = unit_(rng.normal(size=3))
        p = np.array(middle) + v * size * rng.uniform(0.84, 1.06)
        t = unit_(np.cross(v, rng.normal(size=3)))
        w, c = rng.uniform(0.035, 0.06), rng.uniform(0.7, 1.5)
        q = np.vstack([p - t * w, p + np.cross(v, t) * w * 0.55, p + t * w, p - np.cross(v, t) * w * 0.55])
        tri = [[0, 1, 2], [0, 2, 3]]
        if np.dot(np.cross(q[1] - q[0], q[2] - q[0]), v) < 0:
            tri = [x[::-1] for x in tri]
        m.put(q, unit_(v + rng.normal(size=3) * 0.35), tri, np.array((0.035, 0.085, 0.022)) * c, PAINT, None, 0.75)


def planter(d):
    m, wood = Mesh(), (0.16, 0.19, 0.22)
    for k in range(pick(d, 4, 4, 1)):
        h = 0.115 if d < 2 else 0.46
        m.box((0, 0.10 + (k * 0.118 if d < 2 else 0.18), 0), (1.02, h, 0.42), wood, PAINT, 0.006 if d == 0 else 0, extra=0.7)
    m.box((0, 0.54, 0), (1.08, 0.03, 0.48), wood, PAINT, extra=0.7)
    for x in (-0.24, 0.24):
        leaves(m, d, (x, 0.74, 0), np.array((0.34, 0.27, 0.27)), 260, int(x * 100) + 50)
    return m


def cafe(d):  # a round table with four chairs of wire and a closed parasol
    m, iron, green = Mesh(), (0.02, 0.022, 0.024), (0.30, 0.46, 0.05)
    s = pick(d, 28, 14, 8)
    m.tube([(0, 0.725, 0), (0, 0.75, 0)], 0.36, green, PAINT, s, extra=0.35)
    m.tube([(0, 0.03, 0), (0, 0.725, 0)], 0.030, GALV, STEEL, pick(d, 10, 6, 4))
    m.tube([(0, 0, 0), (0, 0.03, 0)], 0.21, iron, PAINT, s, extra=0.5)
    for k in range(4):
        a = k * np.pi / 2 + 0.55
        r, at = turn((0, 1, 0), np.degrees(-a) + 90), np.array((np.cos(a) * 0.74, 0, np.sin(a) * 0.74))
        chair = Mesh()
        w = pick(d, 0.008, 0.010, 0.014)
        rim = lambda y, rx, rz, z0: [(np.sin(t) * rx, y + 0.02 * np.cos(t * 2), z0 + np.cos(t) * rz) for t in np.linspace(0, 2 * np.pi, pick(d, 22, 12, 7))]
        chair.tube(rim(0.45, 0.23, 0.22, 0), w, iron, PAINT, pick(d, 6, 4, 3), extra=0.5)
        back = [(np.sin(t) * 0.27, 0.62 + 0.20 * np.cos(t / 1.15) ** 2, 0.05 + np.cos(t) * 0.24) for t in np.linspace(-1.9, 1.9, pick(d, 18, 10, 6))]
        chair.tube(back, w, iron, PAINT, pick(d, 6, 4, 3), extra=0.5)
        for t in np.linspace(-1.7, 1.7, pick(d, 13, 7, 0)):  # wires from the back to the seat
            chair.tube([(np.sin(t) * 0.27, 0.62 + 0.20 * np.cos(t / 1.15) ** 2, 0.05 + np.cos(t) * 0.24), (np.sin(t) * 0.22, 0.50, np.cos(t) * 0.21), (np.sin(t) * 0.08, 0.43, np.cos(t) * 0.08)], 0.0035, iron, PAINT, 3, extra=0.5)
        chair.box((0, 0.44, 0), (0.30, 0.012, 0.30), iron, PAINT, extra=0.8)
        for x in (-1, 1):
            for z in (-1, 1):
                chair.tube([(x * 0.12, 0.43, z * 0.12), (x * 0.21, 0, z * 0.21)], 0.011, (0.24, 0.13, 0.06), PAINT, pick(d, 6, 4, 3), extra=0.6)
        m.add(chair, at, r)
    x = 1.15
    m.tube([(x, 0, 0), (x, 0.09, 0)], 0.27, (0.33, 0.32, 0.30), CONCRETE, s)
    m.tube([(x, 0.05, 0), (x, 2.75, 0)], 0.022, GALV, STEEL, 8)
    m.lathe([(0.03, 1.02), (0.10, 1.10), (0.125, 1.45), (0.10, 1.62), (0.13, 1.72), (0.115, 2.25), (0.05, 2.66), (0.015, 2.78)], (0.105, 0.10, 0.095), PAINT, pick(d, 12, 8, 5), (x, 0, 0), extra=0.95)
    return m


def litter(d):  # a round basket of slats on a foot
    m, brown = Mesh(), (0.075, 0.050, 0.032)
    m.tube([(0, 0, 0), (0, 0.10, 0)], 0.05, DARK, PAINT, 8, extra=0.5)
    m.tube([(0, 0.10, 0), (0, 0.86, 0)], 0.165, (0.015, 0.016, 0.017), PAINT, pick(d, 16, 10, 7), extra=0.8)
    for k in range(pick(d, 14, 10, 0)):
        a = k * 2 * np.pi / pick(d, 14, 10)
        m.box((np.cos(a) * 0.195, 0.50, np.sin(a) * 0.195), (0.016, 0.76, 0.060), brown, WOOD, 0.004 if d == 0 else 0, turn((0, 1, 0), -np.degrees(a)))
    for y in (0.22, 0.80):
        m.tube([(0, y, 0), (0, y + 0.025, 0)], 0.208, DARK, PAINT, pick(d, 18, 10, 7), extra=0.5)
    return m


def hanglamp(d):  # it hangs from a cable across the street; its top is at 0
    m = Mesh()
    s = pick(d, 18, 10, 6)
    m.tube([(0, -0.16, 0), (0, 0, 0)], 0.016, DARK, STEEL, 6)
    m.lathe([(0.0, -0.44), (0.185, -0.42), (0.195, -0.40), (0.15, -0.30), (0.10, -0.24), (0.085, -0.17), (0.03, -0.15), (0, -0.145)], (0.22, 0.23, 0.24), PAINT, s, extra=0.5)
    m.lathe([(0, -0.485), (0.08, -0.47), (0.135, -0.425), (0.14, -0.42)], (0.85, 0.80, 0.66), LAMP, s)
    return m


def statue(d):  # a bust of bronze on a pedestal of marble
    m, marble, bronze = Mesh(), (0.62, 0.61, 0.57), (0.050, 0.062, 0.048)
    b = 0.02 if d == 0 else 0
    m.box((0, 0.12, 0), (1.9, 0.24, 1.9), marble, PAINT, b, extra=0.6)
    m.box((0, 0.34, 0), (1.45, 0.22, 1.45), marble, PAINT, b, extra=0.6)
    m.box((0, 1.30, 0), (0.86, 1.72, 0.86), marble, PAINT, b, extra=0.55)
    m.box((0, 2.21, 0), (1.05, 0.12, 1.05), marble, PAINT, b, extra=0.55)
    m.box((0, 1.45, 0.434), (0.52, 0.34, 0.012), bronze, PAINT, extra=0.4)
    s = pick(d, 24, 12, 7)
    ring = lambda y, w, t, z=0.0: np.array([(np.cos(a) * w, y, z + np.sin(a) * t) for a in np.linspace(0, 2 * np.pi, s, endpoint=False)])
    m.loft([ring(2.27, 0.20, 0.16), ring(2.36, 0.30, 0.19), ring(2.55, 0.37, 0.21), ring(2.70, 0.38, 0.19), ring(2.80, 0.27, 0.15), ring(2.86, 0.11, 0.11, 0.01), ring(2.95, 0.095, 0.10, 0.02), ring(2.99, 0.10, 0.12, 0.04),
            ring(3.06, 0.125, 0.145, 0.05), ring(3.16, 0.135, 0.155, 0.045), ring(3.26, 0.13, 0.15, 0.03), ring(3.34, 0.09, 0.11, 0.02), ring(3.37, 0.03, 0.04, 0.02)], bronze, PAINT, extra=0.38)
    if d < 2:
        m.box((0, 3.13, 0.205), (0.035, 0.075, 0.05), bronze, PAINT, 0.01, extra=0.38)
        for x in (-0.05, 0.05):
            m.box((x, 3.19, 0.185), (0.055, 0.014, 0.03), bronze, PAINT, extra=0.38)
    return m


def woodpole(d):  # the poles of the electricity company along the roads of the country; the arm lies along x, the wires go along z
    m, wood = Mesh(), (0.115, 0.082, 0.056)
    s = pick(d, 12, 7, 5)
    m.lathe([(0.150, -1.6), (0.142, 0.0), (0.128, 3.0), (0.108, 6.0), (0.092, 8.45), (0.02, 8.55), (0, 8.55)], wood, WOOD, s)
    m.box((0, 7.98, 0.11), (1.70, 0.10, 0.09), wood, WOOD, 0.008 if d == 0 else 0)
    if d < 2:
        for x in (-1, 1):
            m.tube([(x * 0.55, 7.95, 0.12), (x * 0.06, 7.35, 0.10)], 0.012, GALV, STEEL, 5)
        for x in (-0.74, 0.0, 0.74):
            m.lathe([(0.012, 8.02), (0.045, 8.06), (0.030, 8.10), (0.050, 8.14), (0.032, 8.18), (0.040, 8.22), (0, 8.24)], (0.30, 0.22, 0.17), PAINT, pick(d, 9, 6), (x, 0, 0.11), extra=0.25)
        m.box((0.0, 2.2, 0.140), (0.16, 0.20, 0.006), (0.62, 0.42, 0.02), PAINT, extra=0.4)
    return m


def blossom(m, d, points, colours, size, seed):  # small plates that look out of the wall and up
    rng = np.random.default_rng(seed)
    for p in points:
        v = unit_(rng.normal(size=3) + np.array((0, 0.45, 1.0)))
        t = unit_(np.cross(v, rng.normal(size=3)))
        w = size * rng.uniform(0.7, 1.3)
        b = np.cross(v, t)
        q = np.vstack([p - t * w, p - b * w * 0.7, p + t * w, p + b * w * 0.7])
        tri = [[0, 1, 2], [0, 2, 3]]
        if np.dot(np.cross(q[1] - q[0], q[2] - q[0]), v) < 0:
            tri = [x[::-1] for x in tri]
        c = np.array(colours[rng.integers(len(colours))]) * rng.uniform(0.75, 1.25)
        m.put(q, unit_(v + rng.normal(size=3) * 0.25), tri, np.minimum(c, 0.9), PAINT, None, 0.75)


def bougainvillea(d):  # climbs up the white wall behind it (-z), 3 m high
    m, rng = Mesh(), np.random.default_rng(4)
    for x, bend in ((0.0, 0.25), (0.08, -0.35)):
        m.tube([(x, -0.1, 0.02), (x + bend * 0.3, 0.8, 0.05), (x + bend, 1.7, 0.06), (x + bend * 1.8, 2.4, 0.08)], pick(d, 0.028, 0.028, 0.03), (0.13, 0.10, 0.07), WOOD, pick(d, 7, 5, 3))
    lumps = [(0.0, 2.05, 0.95, 0.60), (0.75, 2.45, 0.70, 0.42), (-0.80, 2.30, 0.72, 0.48), (0.25, 1.35, 0.50, 0.42), (-1.25, 2.62, 0.40, 0.26), (1.28, 2.62, 0.36, 0.24)]
    P = []
    for k, (x, y, w, h) in enumerate(lumps):
        n = int(pick(d, 330, 80, 16) * w * h / 0.35)
        a, r = rng.uniform(0, 2 * np.pi, n), np.sqrt(rng.uniform(0, 1, n))
        z = 0.05 + 0.30 * np.sqrt(np.maximum(1 - r * r, 0)) * rng.uniform(0.55, 1.0, n)
        P.append(np.c_[x + np.cos(a) * r * w, y + np.sin(a) * r * h, z])
    P = np.concatenate(P)
    green = rng.random(len(P)) < 0.27
    s = pick(d, 0.052, 0.105, 0.24)
    blossom(m, d, P[green] - (0, 0, 0.05), [(0.05, 0.115, 0.03), (0.075, 0.15, 0.04)], s, 1)
    blossom(m, d, P[~green], [(0.62, 0.035, 0.26), (0.52, 0.02, 0.30), (0.70, 0.07, 0.30)], s, 2)
    return m


def umbrella(d):  # a parasol of straw and two sunbeds; their feet point to the sea, +z
    m, straw, wood, cloth = Mesh(), (0.40, 0.29, 0.145), (0.30, 0.20, 0.11), (0.74, 0.72, 0.66)
    s = pick(d, 28, 14, 8)
    m.tube([(0, -0.4, 0), (0, 2.35, 0)], 0.035, wood, WOOD, pick(d, 9, 6, 4))
    for k in range(pick(d, 4, 2, 1)):  # layers of straw
        n = pick(d, 4, 2, 1)
        r0, r1, y0, y1 = 1.32 - 1.05 * k / n, max(1.32 - 1.05 * (k + 1.45) / n, 0.02), 2.02 + 0.52 * k / n, 2.05 + 0.52 * min((k + 1.4) / n, 1.05)
        m.lathe([(r0 * 0.96, y0 - 0.02), (r0, y0 - 0.05), (r0, y0), (r1, y1)], np.array(straw) * (0.88 + 0.08 * k), PAINT, s, extra=0.95)
    m.lathe([(0.02, 2.48), (1.25, 2.0)], np.array(straw) * 0.5, PAINT, s, extra=0.95)
    if d == 0:
        rng = np.random.default_rng(3)
        for a in np.linspace(0, 2 * np.pi, 90, endpoint=False):  # the fringe
            c, q = np.array((np.cos(a), 0, np.sin(a))), rng.uniform(0.07, 0.16)
            m.tube([c * 1.31 + (0, 2.0, 0), c * 1.33 + (0, 2.0 - q, 0)], 0.007, np.array(straw) * rng.uniform(0.7, 1.2), PAINT, 3, extra=0.95)
    for x in (-0.78, 0.78):
        m.box((x, 0.26, 0.1), (0.64, 0.05, 1.86), wood, WOOD, 0.008 if d == 0 else 0)
        if d < 2:
            for z in (-0.65, 0.85):
                for w in (-0.27, 0.27):
                    m.box((x + w, 0.12, z), (0.05, 0.26, 0.05), wood, WOOD)
        m.box((x, 0.32, 0.38), (0.58, 0.07, 1.26), cloth, PAINT, 0.02 if d == 0 else 0, extra=0.9)
        m.box((x, 0.50, -0.50), (0.58, 0.07, 0.62), cloth, PAINT, 0.02 if d == 0 else 0, rot=turn((1, 0, 0), 38), extra=0.9)
    m.box((0.0, 0.38, -0.35), (0.42, 0.04, 0.42), wood, WOOD, 0.006 if d == 0 else 0)
    return m


def taverna(d):  # a square table with a white cloth, four chairs of blue wood with seats of rush
    m, blue, rush = Mesh(), (0.045, 0.15, 0.38), (0.44, 0.33, 0.17)
    m.box((0, 0.745, 0), (0.80, 0.03, 0.80), (0.76, 0.76, 0.74), PAINT, 0.008 if d == 0 else 0, extra=0.85)
    for k in range(4):
        r = turn((0, 1, 0), 90 * k)
        m.box(np.array((0, 0.64, 0.402)) @ r.T, (0.80, 0.21, 0.008), (0.72, 0.72, 0.70), PAINT, rot=r, extra=0.85)
        if d < 2:
            m.box(np.array((0.32, 0.36, 0.32)) @ r.T, (0.045, 0.72, 0.045), blue, WOOD)
        chair = Mesh()
        w = 0.036
        for x in (-0.19, 0.19):
            chair.box((x, 0.44, 0.19), (w, 0.90, w), blue, PAINT, 0.005 if d == 0 else 0, extra=0.55)
            chair.box((x, 0.22, -0.18), (w, 0.44, w), blue, PAINT, 0.005 if d == 0 else 0, extra=0.55)
            if d == 0:
                chair.box((x, 0.18, 0.0), (0.022, 0.022, 0.36), blue, PAINT, extra=0.55)
        chair.box((0, 0.44, 0.0), (0.41, 0.035, 0.40), rush, PAINT, 0.01 if d == 0 else 0, extra=0.95)
        for y in pick(d, (0.60, 0.72, 0.84), (0.66, 0.82), (0.75,)):
            chair.box((0, y, 0.19), (0.36, 0.055, 0.018), blue, PAINT, extra=0.55)
        a = turn((0, 1, 0), 90 * k + (6, -9, 4, -5)[k])
        m.add(chair, np.array((0, 0, 0.72)) @ a.T, a)
    if d == 0:
        m.lathe([(0.03, 0.76), (0.034, 0.80), (0.014, 0.90), (0.014, 0.97), (0, 0.97)], (0.03, 0.09, 0.05), PAINT, 10, (0.08, 0, 0.1), extra=0.15)
        for x, z in ((-0.2, 0.1), (0.2, -0.18)):
            m.lathe([(0.115, 0.765), (0.12, 0.775), (0.02, 0.768), (0, 0.768)], (0.75, 0.75, 0.74), PAINT, 14, (x, 0, z), extra=0.2)
    return m


def pots(d):  # flower pots at the wall behind them (-z), whitewashed or of clay
    m = Mesh()
    for k, (x, h, r, c) in enumerate(((-0.42, 0.42, 0.19, (0.78, 0.78, 0.76)), (0.02, 0.32, 0.16, (0.46, 0.19, 0.10)), (0.42, 0.50, 0.21, (0.10, 0.24, 0.48)))):
        m.lathe([(0, 0), (r * 0.66, 0), (r * 0.95, h * 0.86), (r * 1.06, h * 0.87), (r * 1.06, h), (r * 0.9, h), (r * 0.86, h * 0.9), (0, h * 0.9)], c, PAINT, pick(d, 18, 10, 6), (x, 0, 0), extra=0.8)
        leaves(m, d, (x, h + r * 0.9, 0), np.array((r * 1.25, r * 1.15, r * 1.2)), 150, k + 60)
        rng = np.random.default_rng(k)
        v = rng.normal(size=(pick(d, 46, 16, 4), 3))
        v[:, 1] = np.abs(v[:, 1])
        v /= np.linalg.norm(v, axis=1, keepdims=True)
        blossom(m, d, v * r * 1.32 + (x, h + r * 0.9, 0), [[(0.62, 0.03, 0.03), (0.72, 0.06, 0.05)], [(0.70, 0.12, 0.30), (0.75, 0.30, 0.45)], [(0.75, 0.74, 0.72), (0.66, 0.05, 0.05)]][k], pick(d, 0.032, 0.055, 0.12), k)
    return m


def unit_(v):
    return v / np.linalg.norm(v)


PROPS = dict(lamp=lamp, lamp_big=lambda d: lamp(d, 8.6, 1.9, 0.098, 0.048, 0.72, 0.30), signal=signal, stop=stop, yield_=yield_, bus=bus, pylon=pylon, solar=solar, tank=tank, antenna=antenna, limit=limit,
             curve=curve, bench=bench, bin=container, shrine=shrine, kiosk=kiosk, km=km, lantern=lantern, trolley=trolley, fishboat=fishboat, yacht=yacht, sailboat=sailboat, bollard=bollard, cabinet=cabinet, planter=planter, cafe=cafe, litter=litter, hanglamp=hanglamp, statue=statue, woodpole=woodpole, bougainvillea=bougainvillea, umbrella=umbrella, taverna=taverna, pots=pots, ac=ac, fuel=fuel, totem=totem, wind=wind, lighthouse=lighthouse,
             toll_booth=toll_booth, toll_arm=toll_arm, toll_cushion=toll_cushion, toll_light=toll_light,
             rio1=rio(0), rio2=rio(1), rio3=rio(2), rio4=rio(3))
VERTEX = np.dtype([('p', '<f4', 3), ('n', '<i2', 2), ('c', 'u1', 4), ('uv', '<f4', 2), ('uv2', '<f4', 2)])


def octahedral(n):
    n = n / np.maximum(np.abs(n).sum(1, keepdims=True), 1e-9)
    s = np.where(n[:, :2] >= 0, 1.0, -1.0)
    xy = np.where(n[:, 2:3] < 0, (1 - np.abs(n[:, 1::-1])) * s, n[:, :2])
    return np.round(np.clip(xy, -1, 1) * 32767).astype('<i2')


def pack(mesh):
    p, n, c, u, m, t = mesh.arrays()
    v = np.zeros(len(p), VERTEX)
    v['p'], v['n'], v['uv'], v['uv2'] = p, octahedral(n), u, m
    v['c'][:, :3] = np.round(np.sqrt(np.clip(c, 0, 1)) * 255)  # the shader squares it
    v['c'][:, 3] = 255
    u2, back = np.unique(v, return_inverse=True)
    t = back.reshape(-1)[t]
    t = t[(t[:, 0] != t[:, 1]) & (t[:, 1] != t[:, 2]) & (t[:, 0] != t[:, 2])]
    return u2, t


def check(name, mesh):  # every triangle must look the way its corners look
    p, n, c, u, m, t = mesh.arrays()
    f = np.cross(p[t[:, 1]] - p[t[:, 0]], p[t[:, 2]] - p[t[:, 0]])
    a = np.linalg.norm(f, axis=1)
    wrong = (np.einsum('ij,ij->i', f, n[t].sum(1)) < -1e-9) & (a > 1e-9)
    if wrong.any():
        print('%s: %d of %d triangles look the wrong way, first materials %s' % (name, wrong.sum(), len(t), sorted(set(m[t[wrong][:, 0], 0].astype(int)))))


def main():
    records, vb, ib, nv, ni = [], [], [], 0, 0
    for name, make in PROPS.items():
        sizes = []
        for d in range(3):
            mesh = make(d)
            check('%s %d' % (name, d), mesh)
            v, t = pack(mesh)
            hi = v['p'].max(0)
            clear = v['uv2'][t[:, 0], 0] == PANE  # glass is drawn after everything else
            for part, keep in (('', ~clear), ('_glass', clear)):
                if not keep.any():
                    continue
                used, back = np.unique(t[keep], return_inverse=True)
                vv, tt = v[used], back.reshape(-1, 3)
                records.append(struct.pack('<48s48s4I3f3f4f', ('%s_%d%s' % (name.strip('_'), d, part)).encode(), b'', ni, tt.size, nv, len(vv), *vv['p'].min(0), *vv['p'].max(0), KIND[name], d, 1 if part else 0, 0))
                vb.append(vv.tobytes())
                ib.append(tt.reshape(-1).astype('<u4').tobytes())
                nv, ni = nv + len(vv), ni + tt.size
            sizes.append(len(t))
        print('%-10s %s triangles, %.2f m high' % (name.strip('_'), ' '.join('%6d' % s for s in sizes), hi[1]))
    out = os.path.join(ROOT, 'game', 'data', 'props')
    os.makedirs(out, exist_ok=True)
    with open(os.path.join(out, 'props.gcm'), 'wb') as f:
        f.write(struct.pack('<5I', 0x4D534347, 1, len(records), nv, ni) + b''.join(records) + b''.join(vb) + b''.join(ib))
    print('props.gcm %.2f MB' % (os.path.getsize(os.path.join(out, 'props.gcm')) / 1e6))


if __name__ == '__main__':
    main()
