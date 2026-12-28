"""Buildings that can be entered: the car dealer and the workshop, with everything that stands inside, and the light of the sky and of the lamps
on every corner. Middle of the building at 0, floor at 0.03, +z looks to the road. Writes game/data/places/<name>.gcm and the pictures of the signs.
usage: build_places.py [rays | things]"""
import os
import struct
import sys

import numba as nb
import numpy as np

import build_car as bc
import meshkit as mk
import raytrace

ROOT = os.path.normpath(os.path.join(os.path.dirname(os.path.abspath(__file__)), '..'))
OUT = os.path.join(ROOT, 'game', 'data', 'places')
# must match kPlace in shaders/place.hlsl; the number is the reflected share of light for the light calculation
NAMES = ['PLASTER', 'TILES', 'CONCRETE', 'PANEL', 'DARK', 'STEEL', 'WOOD', 'GLASS', 'LAMP', 'BLUE', 'RED', 'RUBBER', 'LEATHER', 'SIGN', 'YELLOW', 'CLOTH', 'CEILING', 'PLANT', 'LINE', 'SCREEN', 'CHROME', 'BRICK', 'OIL', 'CARD', 'WHITE', 'GOLD', 'BLUELAMP', 'REDLAMP', 'CHECK', 'ORANGE']
SHARE = [0.72, 0.55, 0.38, 0.70, 0.06, 0.45, 0.32, 0.0, 0.8, 0.12, 0.15, 0.03, 0.04, 0.4, 0.5, 0.18, 0.80, 0.12, 0.7, 0.05, 0.6, 0.30, 0.05, 0.35, 0.78, 0.6, 0.1, 0.1, 0.4, 0.3]
M = {n: i for i, n in enumerate(NAMES)}
CELLS = {'cars': (0, 0, 1024, 192), 'service': (0, 192, 1024, 384), 'oil': (0, 384, 341, 896), 'brakes': (341, 384, 682, 896), 'offer': (682, 384, 1024, 896), 'prices': (1024, 0, 1536, 512), 'exit': (1536, 0, 2048, 192), 'calendar': (1536, 192, 1792, 512), 'permit': (1792, 192, 2048, 512),
         'tools': (1024, 512, 2048, 1024), 'open': (0, 896, 512, 1024), 'screen': (512, 896, 1024, 1024)}


def cell(name):
    x0, y0, x1, y1 = CELLS[name]
    return x0 / 2048, y0 / 1024, x1 / 2048, y1 / 1024


class Place:
    def __init__(self):
        self.p, self.n, self.m, self.u, self.solid = [], [], [], [], []
        self.moving = {}

    def tri(self, p, n, m, u=None, part=0):
        p = np.asarray(p, float).reshape(-1, 3, 3)
        self.p.append(p)
        self.n.append(np.broadcast_to(np.asarray(n, float), p.shape).copy())
        self.m.append(np.full(len(p), M[m] + 64 * part))
        self.u.append(np.zeros((len(p), 3, 2)) if u is None else np.asarray(u, float).reshape(-1, 3, 2))

    def mesh(self, k, m, at=(0, 0, 0), rot=None, part=0):
        """Something made with meshkit; m: one material for all of it."""
        p, n, _, u, _, t = k.arrays()
        r = np.eye(3) if rot is None else rot
        p, n = p @ r.T + np.asarray(at, float), n @ r.T
        self.tri(p[t], n[t], m, u[t] * 0, part)

    def box(self, lo, hi, m, bevel=0.0, solid=False, part=0, rot=None, at=(0, 0, 0)):
        lo, hi = np.minimum(lo, hi).astype(float), np.maximum(lo, hi).astype(float)
        k = mk.Mesh()
        k.box((lo + hi) / 2, hi - lo, (1, 1, 1), 0, bevel=min(bevel, (hi - lo).min() * 0.45))
        self.mesh(k, m, at, rot, part)
        if solid:
            self.block(lo, hi)

    def block(self, lo, hi):  # only for the collision
        self.solid.append((np.minimum(lo, hi).astype(float), np.maximum(lo, hi).astype(float)))

    def tube(self, points, r, m, sides=12, part=0):
        k = mk.Mesh()
        k.tube(points, r, (1, 1, 1), 0, sides=sides)
        self.mesh(k, m, part=part)

    def lathe(self, profile, m, at=(0, 0, 0), sides=32, rot=None, part=0):
        k = mk.Mesh()
        q = np.asarray(profile, float)  # from below outwards and up, whatever way it was written
        ring = np.vstack([q, [(0, q[-1, 1]), (0, q[0, 1])]]) if q[0, 0] < 0.005 else q
        if np.sum(ring[:, 0] * np.roll(ring[:, 1], -1) - np.roll(ring[:, 0], -1) * ring[:, 1]) < 0:
            q = q[::-1]
        k.lathe([tuple(v) for v in q], (1, 1, 1), 0, sides=sides)
        self.mesh(k, m, at, rot, part)

    def picture(self, name, at, right, up, w, h, m='SIGN', back=False):
        r, u = mk.unit(right), mk.unit(up)
        n = np.cross(r, u)
        c = np.asarray(at, float)
        q = [c - r * w / 2 + u * h / 2, c - r * w / 2 - u * h / 2, c + r * w / 2 - u * h / 2, c + r * w / 2 + u * h / 2]
        x0, y0, x1, y1 = cell(name)
        t = [(x0, y0), (x0, y1), (x1, y1), (x1, y0)]
        self.tri([[q[0], q[1], q[2]], [q[0], q[2], q[3]]], n, m, [[t[0], t[1], t[2]], [t[0], t[2], t[3]]])

    def wall(self, a, b, y0, y1, thick, inner, outer, holes=(), solid=True):
        """Upright wall from a to b (x, z); its left side seen from a is the inner one. holes: (from, to, low, high) along it."""
        a, b = np.asarray(a, float), np.asarray(b, float)
        l = np.linalg.norm(b - a)
        d = (b - a) / l
        n = np.array([d[1], -d[0]])
        cuts = sorted({0.0, l, *[v for h in holes for v in h[:2]]})
        for s, e in zip(cuts[:-1], cuts[1:]):
            open_ = [h for h in holes if h[0] <= s + 1e-6 and h[1] >= e - 1e-6]
            spans = [(y0, y1)]
            for h in open_:
                spans = [q for lo, hi in spans for q in ((lo, min(hi, h[2])), (max(lo, h[3]), hi)) if q[1] - q[0] > 1e-3]
            for lo, hi in spans:
                p0, p1 = a + d * s, a + d * e
                for side, m in ((1, inner), (-1, outer)):
                    o = n * thick / 2 * side
                    q = [(p0[0] + o[0], hi, p0[1] + o[1]), (p0[0] + o[0], lo, p0[1] + o[1]), (p1[0] + o[0], lo, p1[1] + o[1]), (p1[0] + o[0], hi, p1[1] + o[1])]
                    f = np.array([o[0], 0, o[1]]) / (thick / 2)
                    t = np.array([[q[0], q[1], q[2]], [q[0], q[2], q[3]]])
                    if np.cross(t[0, 1] - t[0, 0], t[0, 2] - t[0, 0]) @ f < 0:
                        t = t[:, ::-1]
                    self.tri(t, f, m)
                if solid:
                    c = [p0 - n * thick / 2, p0 + n * thick / 2, p1 - n * thick / 2, p1 + n * thick / 2]
                    self.block((min(q[0] for q in c), lo, min(q[1] for q in c)), (max(q[0] for q in c), hi, max(q[1] for q in c)))
        for h in holes:  # frames of the openings
            p0, p1 = a + d * h[0], a + d * h[1]
            t = thick / 2 + 0.012
            for p in (p0, p1):
                o = [p - d * 0.03 - n * t, p + d * 0.03 + n * t, p - d * 0.03 + n * t, p + d * 0.03 - n * t]
                self.box((min(q[0] for q in o), h[2], min(q[1] for q in o)), (max(q[0] for q in o), h[3], max(q[1] for q in o)), 'DARK')
            o = [p0 - n * t, p1 + n * t, p0 + n * t, p1 - n * t]
            self.box((min(q[0] for q in o), h[3] - 0.03, min(q[1] for q in o)), (max(q[0] for q in o), h[3] + 0.03, max(q[1] for q in o)), 'DARK')

    def pane(self, a, b, y0, y1):  # glass, seen from both sides
        q = [(a[0], y1, a[1]), (a[0], y0, a[1]), (b[0], y0, b[1]), (b[0], y1, b[1])]
        n = np.cross(np.subtract(q[1], q[0]), np.subtract(q[2], q[0]))
        self.tri([[q[0], q[1], q[2]], [q[0], q[2], q[3]]], n / np.linalg.norm(n), 'GLASS')
        self.block((min(a[0], b[0]) - 0.02, y0, min(a[1], b[1]) - 0.02), (max(a[0], b[0]) + 0.02, y1, max(a[1], b[1]) + 0.02))


# ---------------------------------------------------------------- furniture
def chair(P, x, z, turn, m='LEATHER'):
    r = mk.turn((0, 1, 0), turn)
    at = (x, 0.03, z)
    b = lambda lo, hi, mat, bevel: P.box(lo, hi, mat, bevel, rot=r, at=at)
    b((-0.23, 0.44, -0.22), (0.23, 0.52, 0.24), m, 0.03)
    b((-0.22, 0.52, 0.20), (0.22, 0.98, 0.26), m, 0.03)
    k = mk.Mesh()
    k.tube([(0, 0.08, 0), (0, 0.45, 0)], 0.028, (1, 1, 1), 0)
    for i in range(5):
        a = i * 2 * np.pi / 5
        k.tube([(0, 0.09, 0), (0.27 * np.cos(a), 0.05, 0.27 * np.sin(a))], 0.018, (1, 1, 1), 0, sides=8)
        k.lathe([(0.001, -0.028), (0.028, -0.02), (0.028, 0.02), (0.001, 0.028)], (1, 1, 1), 0, sides=12, at=(0.27 * np.cos(a), 0.029, 0.27 * np.sin(a)), rot=mk.turn((1, 0, 0), 90))
    P.mesh(k, 'CHROME', at, r)
    P.block((x - 0.25, 0, z - 0.25), (x + 0.25, 0.9, z + 0.25))


def desk(P, x, z, turn, w=1.7):
    r = mk.turn((0, 1, 0), turn)
    at = (x, 0.03, z)
    b = lambda lo, hi, m, bevel=0.004: P.box(lo, hi, m, bevel, rot=r, at=at)
    b((-w / 2, 0.71, -0.38), (w / 2, 0.75, 0.38), 'WOOD', 0.006)
    for s in (-1, 1):
        b((s * (w / 2 - 0.08) - 0.03, 0, -0.34), (s * (w / 2 - 0.08) + 0.03, 0.71, 0.34), 'DARK')
    b((-w / 2 + 0.1, 0.25, -0.33), (w / 2 - 0.1, 0.68, -0.31), 'DARK')
    b((-0.29, 0.86, -0.05), (0.29, 1.22, -0.02), 'DARK', 0.006)  # screen
    b((-0.03, 0.75, -0.06), (0.03, 0.9, -0.03), 'STEEL')
    b((-0.13, 0.75, -0.14), (0.13, 0.762, 0.05), 'STEEL')
    q = np.array([(-0.275, 1.205, -0.0185), (-0.275, 0.875, -0.0185), (0.275, 0.875, -0.0185), (0.275, 1.205, -0.0185)]) @ r.T + at
    x0, y0, x1, y1 = cell('screen')
    t = [(x0, y0), (x0, y1), (x1, y1), (x1, y0)]
    P.tri([[q[0], q[1], q[2]], [q[0], q[2], q[3]]], np.array([0, 0, 1.0]) @ r.T, 'SCREEN', [[t[0], t[1], t[2]], [t[0], t[2], t[3]]])
    b((-0.22, 0.751, 0.10), (0.22, 0.768, 0.24), 'DARK', 0.005)
    b((0.28, 0.751, 0.13), (0.34, 0.775, 0.22), 'DARK', 0.012)
    b((-0.62, 0.751, 0.02), (-0.40, 0.775, 0.32), 'CARD', 0.002)
    k = mk.Mesh()
    k.lathe([(0.03, 0), (0.042, 0.001), (0.045, 0.09), (0.041, 0.09), (0.038, 0.006), (0.001, 0.005)], (1, 1, 1), 0, sides=20, at=(0.52, 0.75, 0.05))
    P.mesh(k, 'WHITE', at, r)
    c = np.abs(r) @ np.array([w / 2, 0, 0.38])
    P.block((x - c[0], 0, z - c[2]), (x + c[0], 1.1, z + c[2]))


def sofa(P, x, z, turn, w=2.1):
    r = mk.turn((0, 1, 0), turn)
    at = (x, 0.03, z)
    b = lambda lo, hi, m, bevel: P.box(lo, hi, m, bevel, rot=r, at=at)
    n = int(round(w / 0.7))
    for i in range(n):
        x0 = -w / 2 + 0.14 + i * (w - 0.28) / n
        b((x0 + 0.008, 0.24, -0.30), (x0 + (w - 0.28) / n - 0.008, 0.44, 0.40), 'CLOTH', 0.05)
        b((x0 + 0.008, 0.42, -0.42), (x0 + (w - 0.28) / n - 0.008, 0.80, -0.22), 'CLOTH', 0.06)
    b((-w / 2, 0.10, -0.45), (w / 2, 0.26, 0.40), 'CLOTH', 0.03)
    for s in (-1, 1):
        b((s * w / 2 - 0.07 * (1 + s), 0.10, -0.45), (s * w / 2 + 0.07 * (1 - s), 0.60, 0.40), 'CLOTH', 0.05)
        for zz in (-0.38, 0.33):
            b((s * (w / 2 - 0.1) - 0.02, 0, zz - 0.02), (s * (w / 2 - 0.1) + 0.02, 0.1, zz + 0.02), 'CHROME', 0.004)
    c = np.abs(r) @ np.array([w / 2, 0, 0.45])
    P.block((x - c[0], 0, z - c[2]), (x + c[0], 0.8, z + c[2]))


def plant(P, x, z, h=1.7, seed=1):
    P.lathe([(0.001, 0), (0.17, 0), (0.22, 0.40), (0.205, 0.40), (0.19, 0.36), (0.001, 0.355)], 'WHITE', (x, 0.03, z), 28)
    rng = np.random.default_rng(seed)
    P.tube([(x, 0.38, z), (x + 0.02, 0.8, z), (x, h * 0.75, z + 0.02)], [0.018, 0.014, 0.008], 'WOOD', 8)
    for i in range(46):  # long leaves in a bow
        a, up = rng.random() * 6.283, 0.45 + 0.6 * rng.random() * h * 0.6
        l, w = 0.35 + 0.28 * rng.random(), 0.045 + 0.02 * rng.random()
        d = np.array([np.cos(a), 0, np.sin(a)])
        s = np.array([-np.sin(a), 0, np.cos(a)])
        o = np.array([x, 0.40 + up * 0.75, z])
        pts = [o + d * l * t + np.array([0, l * (0.85 * t - 1.05 * t * t), 0]) for t in np.linspace(0, 1, 6)]
        wide = [w * np.sin(np.pi * min(t * 0.86 + 0.10, 1)) for t in np.linspace(0, 1, 6)]
        for k in range(5):
            q = [pts[k] - s * wide[k], pts[k] + s * wide[k], pts[k + 1] + s * wide[k + 1], pts[k + 1] - s * wide[k + 1]]
            n = np.cross(q[1] - q[0], q[2] - q[0])
            n = n / (np.linalg.norm(n) + 1e-9)
            n = n if n[1] > 0 else -n
            P.tri([[q[0], q[1], q[2]], [q[0], q[2], q[3]]], n, 'PLANT')
    P.block((x - 0.2, 0, z - 0.2), (x + 0.2, 1.2, z + 0.2))


def lamp_line(P, x0, z0, x1, z1, y, w=0.10):  # LED line in a housing
    lo, hi = (min(x0, x1) - w / 2, y, min(z0, z1) - w / 2), (max(x0, x1) + w / 2, y + 0.07, max(z0, z1) + w / 2)
    P.box(lo, hi, 'WHITE', 0.004)
    q = [(lo[0] + 0.012, y - 0.002, lo[2] + 0.012), (hi[0] - 0.012, y - 0.002, lo[2] + 0.012), (hi[0] - 0.012, y - 0.002, hi[2] - 0.012), (lo[0] + 0.012, y - 0.002, hi[2] - 0.012)]
    P.tri([[q[0], q[1], q[2]], [q[0], q[2], q[3]]], (0, -1, 0), 'LAMP')
    for x, z in ((x0, z0), (x1, z1)):
        P.tube([(x, y + 0.07, z), (x, y + 0.50, z)], 0.004, 'STEEL', 6)


def ground(P, x0, z0, x1, z1, y, m, step=0.6):
    P.box((x0, -0.7, z0), (x1, y, z1), m)


# ---------------------------------------------------------------- the dealer
def dealer():
    P = Place()
    W, D, H, F = 12.5, 7.5, 4.9, 0.03
    ground(P, -W, -D, W, D, F, 'TILES')
    P.block((-W, -0.7, -D), (W, F, D))
    P.box((-W - 0.25, -0.7, -D - 0.25), (W + 0.25, 0.0, D + 0.25), 'CONCRETE')
    # Back and side walls; glass on the street side and on half of the sides
    P.wall((W, -D), (-W, -D), F, H, 0.25, 'PLASTER', 'PANEL')
    P.wall((-W, -D), (-W, 0.5), F, H, 0.25, 'PLASTER', 'PANEL')
    P.wall((W, 0.5), (W, -D), F, H, 0.25, 'PLASTER', 'PANEL', holes=((2.2, 6.0, F, 3.3),))
    def curtain(a, b, gap=None):  # glass between aluminium profiles
        a, b = np.array(a, float), np.array(b, float)
        l = np.linalg.norm(b - a)
        d = (b - a) / l
        n = max(int(round(l / 2.5)), 1)
        for i in range(n + 1):
            q = a + d * l * i / n
            P.box((q[0] - 0.035, F, q[1] - 0.06), (q[0] + 0.035, H - 0.35, q[1] + 0.06), 'DARK', 0.004, solid=True)
        for y in (F + 0.04, 2.75, H - 0.38):
            for i in range(n):
                if gap == i and y < 2.7:
                    continue
                p, q = a + d * l * i / n, a + d * l * (i + 1) / n
                P.box((min(p[0], q[0]) - (0.05 if abs(d[1]) > 0.5 else 0), y - 0.035, min(p[1], q[1]) - (0.05 if abs(d[0]) > 0.5 else 0)), (max(p[0], q[0]) + (0.05 if abs(d[1]) > 0.5 else 0), y + 0.035, max(p[1], q[1]) + (0.05 if abs(d[0]) > 0.5 else 0)), 'DARK', 0.004)
        for i in range(n):
            p, q = a + d * l * i / n, a + d * l * (i + 1) / n
            P.pane(p, q, 2.78, H - 0.40)
            if gap != i:
                P.pane(p, q, F + 0.08, 2.72)
    curtain((-W, D), (W, D), 7)
    curtain((-W, D), (-W, 0.5))
    curtain((W, D), (W, 0.5))
    # sliding leaves of the entrance, open
    for x in (5.0, 7.5):
        s = -1 if x == 5.0 else 1
        P.pane((x + s * 1.15, D - 0.10), (x + s * 0.02, D - 0.10), F + 0.05, 2.70)
        for xx in (x + s * 1.15, x + s * 0.02):
            P.box((xx - 0.025, F, D - 0.125), (xx + 0.025, 2.72, D - 0.075), 'DARK', 0.003)
    P.box((4.9, 2.70, D - 0.16), (7.6, 2.86, D + 0.10), 'DARK', 0.01)
    # roof with a broad band that carries the name; canopy over the entrance
    P.box((-W - 0.5, H, -D - 0.4), (W + 0.5, H + 0.18, D + 1.3), 'CEILING')
    for lo, hi in (((-W - 0.5, H - 0.45, D + 1.18), (W + 0.5, H + 0.85, D + 1.30)), ((-W - 0.5, H - 0.25, -D - 0.4), (-W - 0.38, H + 0.65, D + 1.3)), ((W + 0.38, H - 0.25, -D - 0.4), (W + 0.5, H + 0.65, D + 1.3)), ((-W - 0.5, H - 0.05, -D - 0.4), (W + 0.5, H + 0.45, -D - 0.28))):
        P.box(lo, hi, 'PANEL', 0.02)
    P.box((-W - 0.52, H - 0.52, D + 1.16), (W + 0.52, H - 0.44, D + 1.33), 'BLUE', 0.01)
    P.picture('cars', (0, H + 0.22, D + 1.312), (1, 0, 0), (0, 1, 0), 5.4, 0.95)
    for x in (-W + 0.05, W - 0.05):
        P.box((x - 0.14, -0.7, D + 0.90), (x + 0.14, H - 0.02, D + 1.14), 'WHITE', 0.02, solid=True)
    # air conditioning on the roof
    for x in (-6, 3):
        P.box((x, H + 0.18, -4.2), (x + 1.9, H + 1.15, -2.9), 'WHITE', 0.03)
        for k in range(9):
            P.box((x + 0.08, H + 0.30 + k * 0.09, -2.9), (x + 1.82, H + 0.33 + k * 0.09, -2.87), 'DARK')
    # platforms: 0, 1, 2 beside each other, 3 at the back
    for x, z, r in ((-8.4, 2.6, 2.75), (-1.6, 2.6, 2.75), (-8.4, -3.9, 2.75)):
        P.lathe([(0.001, 0.135), (r - 0.06, 0.135), (r, 0.115), (r, 0.03), (r - 0.05, 0.02)], 'WHITE', (x, F - 0.03, z), 96)
        P.lathe([(r + 0.002, 0.045), (r + 0.006, 0.05), (r + 0.006, 0.075), (r + 0.002, 0.08)], 'LAMP', (x, F - 0.03, z), 96)
        n = 14
        a = np.linspace(0, 2 * np.pi, n + 1)
        for i in range(n):  # round step, low enough to walk up
            c, s = np.cos(a[i] + np.pi / n), np.sin(a[i] + np.pi / n)
        P.block((x - r * 0.92, 0, z - r * 0.38), (x + r * 0.92, 0.132, z + r * 0.38))
        P.block((x - r * 0.70, 0, z - r * 0.70), (x + r * 0.70, 0.132, z + r * 0.70))
        P.block((x - r * 0.38, 0, z - r * 0.92), (x + r * 0.38, 0.132, z + r * 0.92))
        # stand with the price
        sx = x + r + 0.35
        P.tube([(sx, F, z + 1.5), (sx, 1.05, z + 1.5)], 0.022, 'CHROME', 14)
        P.lathe([(0.001, 0.012), (0.16, 0.010), (0.17, 0.0), (0.001, 0.0)], 'CHROME', (sx, F, z + 1.5), 28)
        P.picture('prices', (sx, 1.18, z + 1.515), (1, 0, 0), (0, 0.8, -0.35), 0.42, 0.42)
        P.box((-0.22, -0.22, -0.012), (0.22, 0.22, 0), 'DARK', 0.004, rot=mk.turn((1, 0, 0), -23.6), at=(sx, 1.18, z + 1.512))
    # wall behind: wood, blue field, screen, pictures
    for i in range(38):
        P.box((-1.0 + i * 0.10, F, -D + 0.125), (-0.945 + i * 0.10, 3.4, -D + 0.165), 'WOOD', 0.004)
    P.box((-11.6, 0.6, -D + 0.125), (-5.2, 3.6, -D + 0.15), 'BLUE')
    P.picture('cars', (-8.4, 2.9, -D + 0.156), (1, 0, 0), (0, 1, 0), 3.8, 0.70)
    for x, n in ((5.0, 'offer'), (6.5, 'brakes'), (8.0, 'oil')):
        P.box((x - 0.55, 1.0, -D + 0.125), (x + 0.55, 2.55, -D + 0.15), 'DARK', 0.004)
        P.picture(n, (x, 1.775, -D + 0.153), (1, 0, 0), (0, 1, 0), 1.03, 1.48)
    # reception
    P.box((-0.4, F, -5.2), (3.0, 1.06, -4.75), 'WHITE', 0.02, solid=True)
    P.box((-0.5, 1.06, -5.3), (3.1, 1.10, -4.65), 'WOOD', 0.008)
    P.box((-0.38, 0.16, -4.748), (2.98, 0.20, -4.74), 'LAMP')
    P.picture('screen', (0.5, 1.33, -5.02), (-1, 0, 0), (0, 1, 0.1), 0.55, 0.32, 'SCREEN')
    P.box((0.21, 1.15, -5.0), (0.79, 1.51, -4.97), 'DARK', 0.006)
    chair(P, 1.3, -5.9, 180)
    for x, z in ((8.8, -1.2), (8.8, 2.6)):
        desk(P, x, z, 0)
        chair(P, x, z + 0.95, 0)
        chair(P, x - 0.45, z - 1.0, 180, 'CLOTH')
        chair(P, x + 0.45, z - 1.0, 180, 'CLOTH')
    sofa(P, 3.4, 5.0, 180)
    sofa(P, 1.6, 3.6, 90, 1.5) if False else None
    P.box((2.9, 0.36, 3.5), (3.9, 0.40, 4.1), 'GLASS')
    for x in (3.0, 3.8):
        for z in (3.6, 4.0):
            P.tube([(x, F, z), (x, 0.36, z)], 0.015, 'CHROME', 10)
    for x, z, s in ((11.8, 6.8, 1), (-11.8, 0.0, 2), (4.4, -6.8, 3), (11.8, -0.2, 4)):
        plant(P, x, z, 1.8, s)
    # ceiling: lines of light, sprinklers, exit sign
    for x in (-10.4, -6.4, -3.6, 0.4, 4.4, 8.8):
        lamp_line(P, x, -6.2, x, -0.6, 4.25)
        lamp_line(P, x, 0.8, x, 6.6, 4.25)
    for x in np.arange(-11, 12, 3.6):
        for z in (-4.5, 0.1, 4.5):
            P.tube([(x, H, z), (x, H - 0.12, z)], 0.012, 'CHROME', 8)
            P.lathe([(0.001, 0), (0.035, 0.004), (0.001, 0.008)], 'CHROME', (x, H - 0.128, z), 12)
    P.picture('exit', (6.25, 3.02, D - 0.09), (-1, 0, 0), (0, 1, 0), 0.62, 0.233, 'SCREEN')
    P.box((-W + 0.12, F, -D + 0.12), (W - 0.12, F + 0.09, -D + 0.14), 'DARK')
    # yard: bays with lines, a flag pole
    for i in range(6):
        x = -11.5 + i * 2.6
        P.box((x - 0.05, -0.026, D + 3.0), (x + 0.05, -0.022, D + 8.0), 'LINE')
    for x, m in ((-12.3, 'BLUE'), (12.3, 'WHITE')):
        P.tube([(x, 0, D + 3.4), (x, 7.0, D + 3.4)], [0.05, 0.03], 'WHITE', 16)
        P.block((x - 0.08, 0, D + 3.32), (x + 0.08, 3, D + 3.48))
        for k in range(12):  # a flag in the wind
            z0, z1 = k * 0.10, (k + 1) * 0.10
            y0, y1 = 0.10 * np.sin(z0 * 5), 0.10 * np.sin(z1 * 5)
            q = [(x + z0, 6.9, D + 3.4 + y0), (x + z0, 4.4, D + 3.4 + y0 * 0.7), (x + z1, 4.4, D + 3.4 + y1 * 0.7), (x + z1, 6.9, D + 3.4 + y1)]
            for s in (1, -1):
                t = [[q[0], q[1], q[2]], [q[0], q[2], q[3]]] if s > 0 else [[q[2], q[1], q[0]], [q[3], q[2], q[0]]]
                P.tri(t, (0, 0, s), m)
    marks = {'car0': (-8.4, 0.135, 2.6, 35), 'car1': (-1.6, 0.135, 2.6, -30), 'car2': (-8.4, 0.135, -3.9, 60), 'talk': (1.3, F, -4.2, 180), 'clerk': (1.3, F, -5.55, 0), 'seller': (6.9, F, 1.0, 40), 'delivery': (-7.6, 0, D + 6.0, 0), 'door': (6.25, F, D, 0)}
    return P, marks


# ---------------------------------------------------------------- the workshop
def tyre(P, x, y, z, rot=None, r=0.32, w=0.21):
    k = mk.Mesh()
    k.lathe([(0.205, -w / 2 + 0.01), (0.27, -w / 2), (r - 0.02, -w / 2 + 0.012), (r, -w / 2 + 0.035), (r, w / 2 - 0.035), (r - 0.02, w / 2 - 0.012), (0.27, w / 2), (0.205, w / 2 - 0.01), (0.205, -w / 2 + 0.01)], (1, 1, 1), 0, sides=36)
    P.mesh(k, 'RUBBER', (x, y, z), rot)


def cabinet(P, x, z, turn, w=0.70, m='RED', h=0.95):
    r = mk.turn((0, 1, 0), turn)
    at = (x, 0.03, z)
    b = lambda lo, hi, mat, bevel=0.004: P.box(lo, hi, mat, bevel, rot=r, at=at)
    b((-w / 2, 0.12, -0.23), (w / 2, h, 0.23), m, 0.012)
    n = 7
    for i in range(n):
        y0 = 0.15 + i * (h - 0.18) / n
        b((-w / 2 + 0.02, y0, 0.231), (w / 2 - 0.02, y0 + (h - 0.18) / n - 0.012, 0.240), m, 0.003)
        b((-w / 2 + 0.03, y0 + (h - 0.18) / n - 0.034, 0.240), (w / 2 - 0.03, y0 + (h - 0.18) / n - 0.018, 0.252), 'CHROME', 0.003)
    b((-w / 2 - 0.01, h, -0.24), (w / 2 + 0.01, h + 0.025, 0.24), 'RUBBER', 0.006)
    for sx in (-1, 1):
        for sz in (-0.17, 0.17):
            k = mk.Mesh()
            k.lathe([(0.001, -0.02), (0.055, -0.018), (0.055, 0.018), (0.001, 0.02)], (1, 1, 1), 0, sides=18, at=(sx * (w / 2 - 0.08), 0.056, sz), rot=mk.turn((0, 1, 0), 90))
            P.mesh(k, 'RUBBER', at, r)
    c = np.abs(r) @ np.array([w / 2, 0, 0.24])
    P.block((x - c[0], 0, z - c[2]), (x + c[0], h, z + c[2]))


def workshop():
    P = Place()
    W, D, H, F = 8.5, 6.5, 5.2, 0.03
    ground(P, -W, -D, W, D, F, 'CONCRETE')
    P.block((-W, -0.7, -D), (W, F, D))
    P.box((-W - 0.2, -0.7, -D - 0.2), (W + 0.2, 0.0, D + 0.2), 'CONCRETE')
    P.wall((W, -D), (-W, -D), F, H, 0.25, 'BRICK', 'PLASTER')  # the large graffiti
    P.wall((-W, -D), (-W, D), F, H, 0.25, 'BRICK', 'PLASTER', holes=((2.5, 4.5, 3.2, 4.2), (8.5, 10.5, 3.2, 4.2)))
    P.wall((W, D), (W, -D), F, H, 0.25, 'BRICK', 'PLASTER')
    P.wall((-W, D), (W, D), F, H, 0.25, 'BRICK', 'PLASTER', holes=((1.1, 5.1, F, 4.0), (6.4, 10.4, F, 4.0), (12.2, 13.2, F, 2.2), (14.0, 16.2, 1.0, 2.4)))
    # windows
    for a, b, y0, y1 in (((-W, -4.0), (-W, -2.0), 3.2, 4.2), ((-W, 2.0), (-W, 4.0), 3.2, 4.2), ((5.5, D), (7.7, D), 1.0, 2.4)):
        P.pane(a, b, y0, y1)
        m = ((a[0] + b[0]) / 2, (a[1] + b[1]) / 2)
        P.box((m[0] - 0.025, y0, m[1] - 0.025), (m[0] + 0.025, y1, m[1] + 0.025), 'DARK')
    # rolled up doors: drum housing, guides, the lowest slats
    for x0, x1 in ((-7.4, -3.4), (-2.1, 1.9)):
        P.box((x0 - 0.12, 4.0, D - 0.72), (x1 + 0.12, 4.55, D - 0.13), 'STEEL', 0.03)
        for x in (x0, x1):
            P.box((x - 0.05, F, D - 0.22), (x + 0.05, 4.0, D - 0.12), 'STEEL', 0.004)
        for k in range(4):
            P.box((x0 + 0.05, 3.72 + k * 0.08, D - 0.19), (x1 - 0.05, 3.79 + k * 0.08, D - 0.165), 'STEEL', 0.01)
        for x in (x0 - 0.16, x1 + 0.16):  # yellow and black posts
            for k in range(5):
                P.tube([(x, 0.03 + k * 0.2, D + 0.25), (x, 0.23 + k * 0.2, D + 0.25)], 0.055, 'YELLOW' if k % 2 == 0 else 'RUBBER', 16)
            P.block((x - 0.06, 0, D + 0.19), (x + 0.06, 1.0, D + 0.31))
    # door to the office side, standing open
    P.box((3.72, F, D - 1.05), (3.77, 2.15, D - 0.13), 'BLUE', 0.006)
    # roof on steel beams
    P.box((-W - 0.35, H, -D - 0.35), (W + 0.35, H + 0.16, D + 0.6), 'STEEL')
    P.box((-W - 0.36, H - 0.22, D + 0.55), (W + 0.36, H + 0.45, D + 0.63), 'PANEL', 0.01)
    for x in np.linspace(-W + 0.6, W - 0.6, 6):
        P.box((x - 0.07, H - 0.30, -D + 0.13), (x + 0.07, H - 0.285, D - 0.13), 'RED')
        P.box((x - 0.008, H - 0.285, -D + 0.13), (x + 0.008, H - 0.015, D - 0.13), 'RED')
        P.box((x - 0.07, H - 0.015, -D + 0.13), (x + 0.07, H, D - 0.13), 'RED')
    for z in np.linspace(-D + 1, D - 1, 7):
        P.box((-W + 0.13, H - 0.10, z - 0.03), (W - 0.13, H, z + 0.03), 'STEEL')
    P.picture('service', (-2.6, H + 0.11, D + 0.635), (1, 0, 0), (0, 1, 0), 3.5, 0.62)
    # two-post lift in the left bay
    for s in (-1, 1):
        x = -5.4 + s * 1.62
        P.box((x - 0.22, F, -0.65), (x + 0.22, F + 0.03, -0.05), 'BLUE', 0.004)
        P.box((x - 0.14, F, -0.50), (x + 0.14, 3.85, -0.20), 'BLUE', 0.012, solid=True)
        P.box((x - 0.05 - s * 0.13, 0.2, -0.42), (x + 0.05 - s * 0.13, 3.7, -0.28), 'STEEL')
        P.tube([(x + s * 0.17, 0.25, -0.35), (x + s * 0.17, 3.6, -0.35)], 0.022, 'RUBBER', 10)
    P.box((-7.1, 3.85, -0.45), (-3.7, 3.97, -0.25), 'BLUE', 0.01)
    P.box((-3.98 + 0.18, 1.2, -0.62), (-3.98 + 0.36, 1.75, -0.40), 'DARK', 0.01)
    P.lathe([(0.001, 0), (0.03, 0), (0.03, 0.02), (0.001, 0.025)], 'RED', (-3.71, 1.62, -0.40), 16, mk.turn((1, 0, 0), 90))
    # its arms move with the car: part 1
    for s in (-1, 1):
        x = -5.4 + s * 1.62
        P.box((x - s * 0.16 - 0.11, 0.06, -0.60), (x - s * 0.16 + 0.11, 0.75, -0.10), 'YELLOW', 0.012, part=1)
        for z in (-1.25, 1.35):
            a = np.array([x - s * 0.22, 0.13, -0.35])
            b = np.array([-5.4 + s * 0.62, 0.13, z - 0.1])
            d = mk.unit(b - a)
            r = np.stack([np.cross([0, 1, 0], d), [0, 1, 0], d], 1)
            P.box((-0.055, -0.045, 0), (0.055, 0.045, np.linalg.norm(b - a)), 'YELLOW', 0.008, rot=r, at=a, part=1)
            P.lathe([(0.001, 0.10), (0.06, 0.10), (0.065, 0.075), (0.035, 0.07), (0.035, 0), (0.001, 0)], 'RUBBER', b, 20, part=1)
    # floor marks
    for x0, x1 in ((-7.4, -3.4), (-2.1, 1.9)):
        for x in (x0, x1):
            P.box((x - 0.05, F, -5.0), (x + 0.05, F + 0.003, 6.0), 'YELLOW')
    for x, z, r in ((-5.3, 1.2, 0.55), (-0.3, 0.4, 0.42), (-0.9, 2.6, 0.30), (-5.8, -2.6, 0.35), (4.0, -1.0, 0.25)):  # oil
        a = np.linspace(0, 2 * np.pi, 49)
        q = [(x + 0.6 * r * (1 + 0.16 * np.sin(3 * t + x) + 0.05 * np.sin(5 * t)) * np.cos(t), F + 0.002, z + 0.6 * r * (1 + 0.16 * np.sin(3 * t + x) + 0.05 * np.sin(5 * t)) * np.sin(t) * 0.8) for t in a]
        P.tri([[(x, F + 0.002, z), q[i + 1], q[i]] for i in range(48)], (0, 1, 0), 'OIL')
    # work bench along the back wall with vice, tools on the wall
    P.box((-7.9, 0.85, -6.35), (-2.2, 0.90, -5.65), 'WOOD', 0.006)
    for x in (-7.8, -5.9, -4.1, -2.35):
        for z in (-6.28, -5.75):
            P.box((x - 0.03, F, z - 0.03), (x + 0.03, 0.85, z + 0.03), 'BLUE', 0.004)
    P.box((-7.85, 0.30, -6.33), (-2.25, 0.33, -5.70), 'STEEL', 0.004)
    P.block((-7.9, 0, -6.4), (-2.2, 0.9, -5.65))
    P.box((-7.9, 1.25, -6.375), (-2.2, 2.75, -6.35), 'DARK')
    P.picture('tools', (-5.05, 2.0, -6.345), (1, 0, 0), (0, 1, 0), 2.9, 1.45)
    P.box((-2.95, 0.90, -5.98), (-2.65, 0.95, -5.68), 'BLUE', 0.01)
    P.box((-2.90, 0.95, -5.90), (-2.70, 1.10, -5.80), 'BLUE', 0.015)
    P.box((-2.90, 0.95, -5.72), (-2.70, 1.10, -5.63), 'BLUE', 0.015)
    P.tube([(-2.80, 1.02, -5.63), (-2.80, 1.02, -5.45)], 0.016, 'CHROME', 12)
    P.tube([(-2.93, 1.02, -5.46), (-2.67, 1.02, -5.46)], 0.008, 'CHROME', 10)
    rng = np.random.default_rng(5)
    for i in range(16):  # boxes, cans, tools on bench and shelf
        x = -7.7 + i * 0.29 + rng.random() * 0.08
        if rng.random() < 0.55:
            s = 0.09 + 0.10 * rng.random()
            P.box((x, 0.33, -6.25), (x + s, 0.33 + 0.10 + 0.15 * rng.random(), -6.25 + 0.2 + 0.2 * rng.random()), ('CARD', 'RED', 'BLUE', 'CARD')[i % 4], 0.004)
        elif i % 2:
            P.lathe([(0.001, 0), (0.05, 0), (0.052, 0.20), (0.03, 0.22), (0.018, 0.225), (0.018, 0.25), (0.001, 0.25)], ('YELLOW', 'WHITE', 'RED')[i % 3], (x + 0.05, 0.90, -6.15), 18)
    # tool cabinets, compressor, tyre machine and rack
    cabinet(P, -2.75, -3.4, -90)
    cabinet(P, 7.95, 0.1, -90, 0.9, 'RED', 1.05)  # nothing stands before the car in the middle
    cabinet(P, -8.0, 0.8, 90, 0.7, 'BLUE')
    P.lathe([(0.001, -0.62), (0.16, -0.60), (0.24, -0.52), (0.25, 0.52), (0.16, 0.60), (0.001, 0.62)], 'RED', (7.6, 0.55, -5.7), 28, mk.turn((0, 1, 0), 90))
    P.box((7.2, 0.80, -5.95), (7.9, 1.12, -5.45), 'DARK', 0.03)
    P.lathe([(0.001, -0.05), (0.20, -0.05), (0.21, 0.05), (0.001, 0.05)], 'DARK', (7.0, 0.98, -5.7), 24, mk.turn((0, 1, 0), 90))
    for x in (7.15, 8.05):
        P.box((x - 0.03, F, -5.92), (x + 0.03, 0.42, -5.48), 'RED')
    P.block((6.9, 0, -6.0), (8.3, 1.2, -5.4))
    for lvl in range(3):
        y = 0.45 + lvl * 0.80
        for z in (-0.17, 0.17):
            P.tube([(3.2, y - 0.02, -6.15 + z + 0.17), (6.4, y - 0.02, -6.15 + z + 0.17)], 0.018, 'BLUE', 10)
        for i in range(12):
            tyre(P, 3.36 + i * 0.262, y + 0.275, -5.98, mk.turn((0, 1, 0), 90), 0.31 + 0.01 * (i % 3), 0.20 + 0.02 * (i % 2))
    for x in (3.15, 4.8, 6.45):
        for z in (-6.2, -5.75):
            P.box((x - 0.025, F, z - 0.025), (x + 0.025, 2.6, z + 0.025), 'BLUE')
    P.block((3.1, 0, -6.3), (6.5, 2.7, -5.6))
    for i in range(4):  # a pile of tyres
        tyre(P, 7.8 + 0.02 * (i % 2), 0.14 + i * 0.215, -3.6, mk.turn((1, 0, 0), 90))
    P.block((7.45, 0, -3.95), (8.15, 0.9, -3.25))
    P.box((3.7, F, -3.6), (4.5, 0.65, -2.7), 'RED', 0.03, solid=True)  # tyre machine
    P.lathe([(0.001, 0.10), (0.27, 0.10), (0.27, 0.06), (0.10, 0.04), (0.10, 0), (0.001, 0)], 'STEEL', (4.1, 0.65, -3.1), 28)
    P.box((4.35, 0.6, -3.75), (4.50, 1.95, -3.55), 'RED', 0.01)
    P.box((4.0, 1.80, -3.72), (4.5, 1.92, -3.58), 'RED', 0.01)
    P.tube([(4.08, 1.80, -3.65), (4.08, 1.05, -3.20)], 0.022, 'CHROME', 12)
    # engine crane
    for z in (-0.35, 0.35):
        P.box((5.0, 0.10, -1.2 + z - 0.04), (6.6, 0.18, -1.2 + z + 0.04), 'YELLOW', 0.006)
    P.box((6.45, 0.10, -1.55), (6.55, 0.18, -0.85), 'YELLOW')
    P.box((6.42, 0.18, -1.25), (6.52, 1.55, -1.15), 'YELLOW', 0.006)
    P.tube([(6.47, 1.52, -1.2), (5.2, 1.95, -1.2)], 0.042, 'YELLOW', 14)
    P.tube([(6.35, 0.45, -1.2), (5.85, 1.70, -1.2)], [0.045, 0.028], 'CHROME', 14)
    P.tube([(5.22, 1.93, -1.2), (5.22, 1.55, -1.2)], 0.008, 'CHROME', 8)
    P.block((4.95, 0, -1.6), (6.6, 1.0, -0.8))
    for x, z, m in ((8.0, -1.9, 'BLUE'), (8.0, -1.25, 'RED'), (-8.05, -5.2, 'BLUE')):  # drums
        P.lathe([(0.001, 0), (0.285, 0), (0.29, 0.02), (0.283, 0.03), (0.283, 0.28), (0.295, 0.30), (0.283, 0.32), (0.283, 0.56), (0.295, 0.58), (0.283, 0.60), (0.283, 0.85), (0.29, 0.87), (0.27, 0.875), (0.265, 0.855), (0.001, 0.855)], m, (x, F, z), 32)
        P.block((x - 0.28, 0, z - 0.28), (x + 0.28, 0.9, z + 0.28))
    # counter with screen: here the orders are given
    P.box((5.2, F, 3.3), (7.9, 1.04, 3.85), 'BLUE', 0.015, solid=True)
    P.box((5.1, 1.04, 3.2), (8.0, 1.09, 3.95), 'WOOD', 0.008)
    P.box((6.31, 1.13, 3.60), (6.89, 1.49, 3.63), 'DARK', 0.006)
    P.picture('screen', (6.6, 1.31, 3.598), (-1, 0, 0), (0, 1, 0), 0.55, 0.32, 'SCREEN')
    P.box((5.4, 1.09, 3.4), (5.62, 1.12, 3.70), 'CARD', 0.002)
    chair(P, 6.6, 2.55, 180)
    for x in (4.6, 5.25):  # chairs of those who wait
        chair(P, x + 3.0, 5.7, 0, 'CLOTH') if False else None
    for y, z, w, h, n in ((1.75, 1.2, 0.62, 0.93, 'oil'), (1.75, 2.1, 0.62, 0.93, 'brakes'), (1.75, 4.6, 0.62, 0.93, 'offer'), (1.75, 3.1, 0.42, 0.53, 'calendar'), (1.75, 3.65, 0.40, 0.50, 'permit')):
        P.picture(n, (W - 0.13, y, z), (0, 0, -1), (0, 1, 0), w, h) if False else P.picture(n, (W - 0.13, y, z), (0, 0, 1), (0, 1, 0), w, h)
    P.picture('prices', (4.6, 1.8, D - 0.13), (-1, 0, 0), (0, 1, 0), 0.8, 0.8) if False else None
    P.lathe([(0.001, 0), (0.07, 0.01), (0.072, 0.42), (0.03, 0.47), (0.02, 0.52), (0.001, 0.52)], 'RED', (2.35, 0.55, D - 0.24), 20)  # fire extinguisher
    # hose reels and an air line below the beams
    P.tube([(-7.9, 3.4, -6.3), (2.6, 3.4, -6.3), (2.6, 3.4, 5.9)], 0.018, 'YELLOW', 10)
    for x, z in ((-2.75, -0.35), (-2.75, 2.4)):
        P.lathe([(0.02, -0.06), (0.20, -0.06), (0.20, -0.045), (0.12, -0.04), (0.12, 0.04), (0.20, 0.045), (0.20, 0.06), (0.02, 0.06)], 'DARK', (x, 3.2, z), 28)
        a = np.linspace(0, 1, 14)
        P.tube([(x + 0.12 * np.sin(t * 3), 3.15 - 1.9 * t, z + 0.13) for t in a], 0.008, 'RUBBER', 8)
    for x in (-7.2, -3.6, -0.1, 3.4, 6.6):
        for z in (-4.6, -1.0, 2.8):
            lamp_line(P, x, z - 0.75, x, z + 0.75, 4.35, 0.14)
    # yard
    for i in range(5):
        x = 2.6 + i * 1.0
    P.box((8.35, -0.026, D + 2.0), (8.45, -0.022, D + 7.0), 'LINE')
    P.box((5.45, -0.026, D + 2.0), (5.55, -0.022, D + 7.0), 'LINE')
    P.box((2.55, -0.026, D + 2.0), (2.65, -0.022, D + 7.0), 'LINE')
    for i in range(3):
        tyre(P, 8.0, 0.14 + i * 0.215, D + 0.75, mk.turn((1, 0, 0), 90))
    P.block((7.65, 0, D + 0.4), (8.35, 0.65, D + 1.1))
    marks = {'lift': (-5.4, F, -0.25, 180), 'bay': (-0.1, F, 0.3, 180), 'talk': (6.4, F, 4.55, 180), 'clerk': (6.6, F, 2.95, 0), 'mechanic': (-4.6, F, -5.15, 180), 'mechanic2': (-1.75, F, -3.2, 60), 'delivery': (0.0, 0, D + 6.0, 0), 'door': (4.2, F, D, 0)}
    return P, marks


# ---------------------------------------------------------------- light
@nb.njit(cache=True)
def first_front(box, link, tri, o, d):
    """Nearest triangle that is seen from its front: a point of a wall behind a frame or a picture starts inside of it."""
    way = 0.0
    for _ in range(6):
        far, which = raytrace.nearest(box, link, tri, o, d)
        if which < 0 or far > 1e8:
            return 1e9, -1
        t = tri[which]
        e, f = t[1] - t[0], t[2] - t[0]
        side = (e[1] * f[2] - e[2] * f[1]) * d[0] + (e[2] * f[0] - e[0] * f[2]) * d[1] + (e[0] * f[1] - e[1] * f[0]) * d[2]
        way += far
        if side <= 0 or way > 0.5:
            return way, which
        o = o + d * np.float32(far + 0.002)
        way += 0.002
    return way, which


@nb.njit(parallel=True, cache=True)
def shoot(box, link, tri, pos, nor, dirs):
    n, k = len(pos), len(dirs)
    out = np.empty((n, k), np.int32)
    for i in nb.prange(n):
        a = nor[i]
        s = 1.0 if a[2] >= 0 else -1.0
        q = -1.0 / (s + a[2])
        b = a[0] * a[1] * q
        t = np.array([1.0 + s * a[0] * a[0] * q, s * b, -s * a[0]], np.float32)
        u = np.array([b, s + a[1] * a[1] * q, -a[1]], np.float32)
        o = pos[i] + a * np.float32(0.004)
        turn = (i * 0.61803398875) % 1.0 * 6.2831853
        cs, sn = np.cos(turn), np.sin(turn)
        for j in range(k):
            x, y, z = dirs[j]
            x, y = x * cs - y * sn, x * sn + y * cs
            d = (t * np.float32(x) + u * np.float32(y) + a * np.float32(z))
            far, which = first_front(box, link, tri, o, d)
            if d[1] < -1e-4 and (far > 1e8 or o[1] + d[1] * far < 0.001 and False):
                out[i, j] = -2  # the ground outside
            elif which < 0 or far > 1e8:
                out[i, j] = -1
            else:
                out[i, j] = which
    return out


@nb.njit(parallel=True, cache=True)
def lamps_at(box, link, tri, pos, nor, lp, ln, la):
    """Light that comes straight from the lamps: points on them with their direction and size."""
    out = np.zeros(len(pos), np.float64)
    for i in nb.prange(len(pos)):
        o = pos[i] + nor[i] * np.float32(0.006)
        for j in range(len(lp)):
            d = lp[j] - o
            r2 = d[0] * d[0] + d[1] * d[1] + d[2] * d[2]
            r = np.sqrt(r2)
            d = d / r
            a = d[0] * nor[i, 0] + d[1] * nor[i, 1] + d[2] * nor[i, 2]
            b = -(d[0] * ln[j, 0] + d[1] * ln[j, 1] + d[2] * ln[j, 2])
            if a <= 0 or b <= 0:
                continue
            f = la[j] * a * b / (3.14159265 * max(r2, 0.02))
            if f < 2e-6:
                continue
            far, which = first_front(box, link, tri, o, d)
            if far > r - 0.02:
                out[i] += f
    return out


def light(P, N, mat, rays):
    solid = (mat % 64) != M['GLASS']
    bx, lk, od = raytrace.build_bvh(P[solid].astype(np.float32))
    T = P[solid][od].astype(np.float32)
    back = np.nonzero(solid)[0][od]
    fp, fn = P.reshape(-1, 3), N.reshape(-1, 3)
    key = np.concatenate([np.round(fp / 2e-4), np.round(fn * 64), (mat.repeat(3) // 64)[:, None]], 1).astype(np.int64)
    _, first, inv = np.unique(key, axis=0, return_index=True, return_inverse=True)
    inv = inv.reshape(-1)
    dirs = raytrace.cosine_directions(rays).astype(np.float32)
    hit = shoot(bx, lk, T, fp[first].astype(np.float32), fn[first].astype(np.float32), dirs)
    print('  %d corners, %d rays' % (len(first), hit.size), flush=True)
    which = np.where(hit >= 0, back[np.maximum(hit, 0)], 0)
    share = np.array(SHARE)[mat % 64]
    share = np.where(mat % 64 == M['LAMP'], 0.6, share)
    lamp = (mat % 64 == M['LAMP'])
    sky, art = np.zeros(len(P)), np.zeros(len(P))
    up, floor_ = hit == -1, hit == -2
    # the lamps as points: triangles of them, not larger than half a metre
    lt = P[lamp]
    la = np.linalg.norm(np.cross(lt[:, 1] - lt[:, 0], lt[:, 2] - lt[:, 0]), axis=1) / 2
    some = la > 1e-4
    direct = lamps_at(bx, lk, T, fp[first].astype(np.float32), fn[first].astype(np.float32), lt.mean(1)[some].astype(np.float32), N[lamp][some][:, 0].astype(np.float32), la[some].astype(np.float32))
    for _ in range(5):
        es = (np.where(up, 1.0, 0) + np.where(floor_, 0.20, 0) + np.where(hit >= 0, (sky * share)[which], 0)).mean(1)
        ea = direct * 1.0 + np.where(hit >= 0, (art * share)[which], 0).mean(1)
        sky, art = es[inv].reshape(-1, 3).mean(1), ea[inv].reshape(-1, 3).mean(1)
    return es[inv].reshape(-1, 3), ea[inv].reshape(-1, 3)


def save(name, P, marks, rays, baked=True, names=('body', 'lift')):
    p, n, m, u = np.concatenate(P.p), np.concatenate(P.n), np.concatenate(P.m), np.concatenate(P.u)
    n = n / np.maximum(np.linalg.norm(n, axis=2, keepdims=True), 1e-9)
    flat = ~u.reshape(len(u), -1).any(1) & (m % 64 != M['GLASS'])
    extra = np.concatenate([m[:, None].astype(float), u.reshape(-1, 6)], 1)
    if baked:
        a = bc.subdivide(p[flat], n[flat], extra[flat], 0.55, 7)
        p, n, extra = np.concatenate([p[~flat], a[0]]), np.concatenate([n[~flat], a[1]]), np.concatenate([extra[~flat], a[2]])
    m, u = extra[:, 0].astype(int), extra[:, 1:].reshape(-1, 3, 2)
    print(name, len(p), 'triangles', flush=True)
    sky, art = light(p, n, m, rays) if baked else (np.ones((len(p), 3)), np.zeros((len(p), 3)))
    print('  sky %.2f lamps %.3f' % (sky.mean(), art.mean()))
    records, vb, ib = [], [], []
    nv = ni = 0
    for part in sorted(set(m // 64)):
        for glass in (False, True):
            q = (m // 64 == part) & ((m % 64 == M['GLASS']) == glass)
            if not q.any():
                continue
            c = np.zeros((q.sum() * 3), np.dtype([('p', '<f4', 3), ('n', '<i2', 2), ('c', 'u1', 4), ('a', '<f4', 2), ('b', '<f4', 2)]))
            c['p'], c['n'] = p[q].reshape(-1, 3), np.round(np.clip(bc.octahedral(n[q].reshape(-1, 3)), -1, 1) * 32767)
            c['c'] = np.stack([np.round(np.sqrt(np.clip(sky[q].reshape(-1), 0, 1)) * 255), (m[q] % 64).repeat(3), np.round(np.sqrt(np.clip(art[q].reshape(-1) * 30, 0, 1)) * 255), np.zeros(len(c))], 1)
            c['a'] = u[q].reshape(-1, 2)
            v, i = np.unique(c, return_inverse=True)
            i = i.reshape(-1, 3)
            i = i[(i[:, 0] != i[:, 1]) & (i[:, 1] != i[:, 2]) & (i[:, 0] != i[:, 2])]
            records.append(struct.pack('<48s48s4I3f3f4f', (names[part] + ('_glass' if glass else '')).encode(), b'', ni, i.size, nv, len(v), *v['p'].min(0), *v['p'].max(0), 0, 0, 0, 0))
            vb.append(v.tobytes())
            ib.append(i.astype('<u4').tobytes())
            nv, ni = nv + len(v), ni + i.size
    for k, (x, y, z, turn) in marks.items():
        records.append(struct.pack('<48s48s4I3f3f4f', ('@' + k).encode(), b'', 0, 0, 0, 0, x, y, z, x, y, z, np.radians(turn), 0, 0, 0))
    for k, (lo, hi) in enumerate(P.solid):
        records.append(struct.pack('<48s48s4I3f3f4f', b'#', b'', 0, 0, 0, 0, *lo, *hi, 0, 0, 0, 0))
    os.makedirs(OUT, exist_ok=True)
    with open(os.path.join(OUT, name + '.gcm'), 'wb') as f:
        f.write(struct.pack('<5I', 0x4D534347, 1, len(records), nv, ni) + b''.join(records) + b''.join(vb) + b''.join(ib))
    print('  %s.gcm %.1f MB' % (name, os.path.getsize(os.path.join(OUT, name + '.gcm')) / 1e6))


def nozzle():
    """What is in the hand at the petrol pump: the hand is at 0, the spout points to -z; and a hose that the shader bends."""
    P = Place()
    P.box((-0.017, -0.055, -0.05), (0.017, 0.055, 0.05), 'RUBBER', 0.012)
    P.box((-0.021, 0.02, -0.17), (0.021, 0.075, 0.02), 'RED', 0.015)
    P.tube([(0, 0.045, -0.16), (0, 0.045, -0.24), (0, 0.022, -0.33), (0, -0.018, -0.41)], [0.013, 0.012, 0.011, 0.011], 'CHROME', 14)
    P.lathe([(0.001, -0.012), (0.030, -0.012), (0.033, 0.0), (0.030, 0.012), (0.001, 0.012)], 'RUBBER', (0, 0.045, -0.185), 24)
    P.tube([(0, -0.055, -0.045), (0, -0.075, -0.10), (0, -0.035, -0.155), (0, 0.02, -0.15)], 0.005, 'CHROME', 8)
    P.tube([(0, 0.01, -0.12), (0, -0.045, -0.085), (0, -0.05, -0.05)], 0.006, 'DARK', 8)
    P.tube([(0, 0.045, 0.01), (0, 0.040, 0.06), (0, 0.02, 0.10)], [0.018, 0.016, 0.015], 'RUBBER', 12)
    n, k = 48, 10
    for i in range(n):
        for j in range(k):
            q = [(i / n, j), ((i + 1) / n, j), ((i + 1) / n, j + 1), (i / n, j + 1)]
            v = [(t, np.cos(a * 2 * np.pi / k), np.sin(a * 2 * np.pi / k)) for t, a in q]
            P.tri([[v[0], v[2], v[1]], [v[0], v[3], v[2]]], [[(0, a[1], a[2]) for a in (v[0], v[2], v[1])], [(0, a[1], a[2]) for a in (v[0], v[3], v[2])]], 'RUBBER', part=1)
    return P, {}


THINGS = ('coin', 'camera', 'gate_speed', 'gate_drift', 'bar', 'bar_left', 'bar_right')  # must match enum class Thing in src/world/Places.h


def things():
    """Small things of the activities. Ground at 0, a gate stands beside the road and looks to +z."""
    P = Place()
    # a golden drachma: stands upright, its middle at 0
    flat = mk.turn((1, 0, 0), 90)
    P.lathe([(0.001, -0.026), (0.36, -0.026), (0.37, -0.045), (0.415, -0.045), (0.43, -0.03), (0.43, 0.03), (0.415, 0.045), (0.37, 0.045), (0.36, 0.026), (0.001, 0.026)], 'GOLD', sides=56, rot=flat, part=0)
    for z in (-1, 1):  # an owl in a few round forms, as on the old coins
        for x, y, r, h in ((0, -0.06, 0.15, 0.020), (0, 0.13, 0.115, 0.026), (-0.045, 0.14, 0.036, 0.036), (0.045, 0.14, 0.036, 0.036)):
            P.lathe([(0.001, 0), (r, 0), (r * 0.94, h * 0.55), (r * 0.6, h), (0.001, h * 1.1)], 'GOLD', (x * z, y, 0.026 * z), 28, mk.turn((1, 0, 0), 90 * z), 0)
        for k in range(26):
            a = k * 2 * np.pi / 26
            P.lathe([(0.001, 0), (0.011, 0), (0.007, 0.010), (0.001, 0.012)], 'GOLD', (0.335 * np.cos(a), 0.335 * np.sin(a), 0.026 * z), 8, mk.turn((1, 0, 0), 90 * z), 0)
        for s in (-1, 1):
            P.box((-0.05, -0.012, 0), (0.05, 0.012, 0.018 * z), 'GOLD', 0.004, part=0, rot=mk.turn((0, 0, 1), 70 * s), at=(0.10 * s, -0.06, 0.026 * z))
    # a speed camera on its post
    P.tube([(0, 0, 0), (0, 2.75, 0)], 0.062, 'STEEL', 18, part=1)
    P.box((-0.15, 0, -0.15), (0.15, 0.03, 0.15), 'STEEL', 0.008, part=1)
    P.box((-0.24, 2.55, -0.19), (0.24, 3.30, 0.19), 'WHITE', 0.03, part=1)
    P.box((-0.27, 3.29, -0.24), (0.27, 3.33, 0.26), 'DARK', 0.012, part=1)
    for z in (-1, 1):
        for y, r in ((3.10, 0.085), (2.80, 0.060)):
            P.lathe([(0.001, 0), (r + 0.02, 0), (r + 0.02, 0.03), (r, 0.04), (r, 0.012), (0.001, 0.012)], 'DARK', (0, y, 0.19 * z), 28, mk.turn((1, 0, 0), 90 * z), 1)
            P.lathe([(0.001, 0.012), (r * 0.9, 0.012), (r * 0.6, 0.026), (0.001, 0.032)], 'CHROME', (0, y, 0.19 * z), 28, mk.turn((1, 0, 0), 90 * z), 1)
        P.box((-0.20, 2.585, 0.19 * z), (0.20, 2.66, 0.195 * z), 'YELLOW', 0.0, part=1)
    # gates of a stretch: a post with a flag that stands in the wind
    for part, cloth in ((2, 'CHECK'), (3, 'ORANGE')):
        P.lathe([(0.001, 0), (0.24, 0), (0.24, 0.05), (0.08, 0.10), (0.05, 0.16), (0.001, 0.16)], 'DARK', sides=28, part=part)
        P.tube([(0, 0.1, 0), (0, 4.3, 0)], 0.030, 'WHITE', 14, part=part)
        P.lathe([(0.001, -0.05), (0.04, -0.03), (0.05, 0), (0.04, 0.03), (0.001, 0.05)], 'GOLD', (0, 4.33, 0), 16, part=part)
        n, k = 24, 10
        f = lambda i, j: (0.03 + 1.45 * i / n, 4.2 - 1.05 * j / k - 0.10 * (i / n) ** 2, 0.13 * np.sin(i / n * 8.5 + j / k * 0.9) * (i / n) ** 0.7)
        for i in range(n):
            for j in range(k):
                q = [np.array(f(a, b)) for a, b in ((i, j), (i, j + 1), (i + 1, j + 1), (i + 1, j))]
                m = np.cross(q[1] - q[0], q[3] - q[0])
                m /= np.linalg.norm(m)
                t = [(a / n, b / k) for a, b in ((i, j), (i, j + 1), (i + 1, j + 1), (i + 1, j))]
                P.tri([[q[0], q[1], q[2]], [q[0], q[2], q[3]]], m, cloth, [[t[0], t[1], t[2]], [t[0], t[2], t[3]]], part)
    # lights on the roof of a police car, its middle on the roof at 0, x to the right
    P.box((-0.56, 0.035, -0.12), (0.56, 0.065, 0.12), 'DARK', 0.012, part=4)
    for x in (-0.42, 0.42):
        P.box((x - 0.03, 0, -0.06), (x + 0.03, 0.045, 0.06), 'DARK', 0.008, part=4)
    P.box((-0.09, 0.06, -0.11), (0.09, 0.145, 0.11), 'WHITE', 0.02, part=4)
    P.box((-0.55, 0.062, -0.115), (-0.095, 0.150, 0.115), 'BLUELAMP', 0.03, part=5)
    P.box((0.095, 0.062, -0.115), (0.55, 0.150, 0.115), 'BLUELAMP', 0.03, part=6)
    return P, {}


# ---------------------------------------------------------------- pictures
def pictures():
    from PIL import Image, ImageDraw, ImageFont
    S = 2
    im = Image.new('RGB', (2048 * S, 1024 * S), (230, 232, 235))
    d = ImageDraw.Draw(im)
    font = lambda size, bold=True: ImageFont.truetype('/usr/share/fonts/truetype/dejavu/DejaVuSans%s.ttf' % ('-Bold' if bold else ''), int(size * S))
    def cellbox(n):
        return [v * S for v in CELLS[n]]
    def field(n, colour):
        x0, y0, x1, y1 = cellbox(n)
        d.rectangle((x0, y0, x1 - 1, y1 - 1), fill=colour)
        return x0, y0, x1, y1
    def middle(n, dy, text, size, colour, bold=True):
        x0, y0, x1, y1 = cellbox(n)
        d.text(((x0 + x1) / 2, y0 + dy * S), text, font=font(size, bold), fill=colour, anchor='mm')
    field('cars', (240, 242, 245)); middle('cars', 98, 'ΑΥΤΟΚΙΝΗΤΑ', 118, (18, 60, 130))
    field('service', (240, 242, 245)); middle('service', 98, 'ΣΥΝΕΡΓΕΙΟ', 128, (180, 28, 24))
    for n, c, head, lines in (('oil', (24, 28, 34), 'ΛΑΔΙΑ', ('Αλλαγή λαδιών', 'και φίλτρου', '', 'κάθε', '10.000 χλμ')), ('brakes', (150, 22, 20), 'ΦΡΕΝΑ', ('Έλεγχος', 'δίσκων και', 'τακάκιων', '', 'δωρεάν')), ('offer', (16, 62, 128), 'ΕΛΑΣΤΙΚΑ', ('Τοποθέτηση', 'Ζυγοστάθμιση', 'Ευθυγράμμιση', '', 'με ραντεβού'))):
        x0, y0, x1, y1 = field(n, c)
        middle(n, 70, head, 46, (250, 250, 250))
        d.rectangle((x0 + 60 * S, y0 + 108 * S, x1 - 60 * S, y0 + 113 * S), fill=(245, 180, 40))
        for i, l in enumerate(lines): middle(n, 170 + i * 48, l, 32 if i < 4 else 38, (245, 245, 245) if i < 4 else (250, 190, 50), i == 4)
        # a round sign below
        cx, cy, r = (x0 + x1) / 2, y0 + 448 * S, 38 * S
        for a in range(12): d.pieslice((cx - r, cy - r, cx + r, cy + r), a * 30, a * 30 + 15, fill=(230, 232, 236))
        d.ellipse((cx - r * .55, cy - r * .55, cx + r * .55, cy + r * .55), fill=c)
    x0, y0, x1, y1 = field('prices', (250, 250, 250)); d.rectangle((x0, y0, x1, y0 + 90 * S), fill=(18, 60, 130)); middle('prices', 46, 'ΠΛΗΡΟΦΟΡΙΕΣ', 44, (255, 255, 255))
    for i, l in enumerate(('Πλησίασε το αυτοκίνητο', 'και πάτα F', '', 'Τιμή, ισχύς, κατανάλωση', 'Αγορά και παράδοση εδώ')): middle('prices', 160 + i * 62, l, 32, (40, 44, 50), i < 2)
    field('exit', (12, 120, 62)); middle('exit', 96, 'ΕΞΟΔΟΣ', 92, (255, 255, 255))
    x0, y0, x1, y1 = field('calendar', (252, 252, 250)); d.rectangle((x0, y0, x1, y0 + 70 * S), fill=(180, 28, 24)); middle('calendar', 36, 'ΙΟΥΝΙΟΣ', 34, (255, 255, 255))
    for k in range(30): d.text((x0 + (28 + (k % 7) * 33) * S, y0 + (105 + (k // 7) * 40) * S), str(k + 1), font=font(17), fill=(180, 28, 24) if k % 7 == 6 else (50, 52, 56), anchor='mm')
    x0, y0, x1, y1 = field('permit', (246, 240, 222)); d.rectangle((x0 + 10 * S, y0 + 10 * S, x1 - 11 * S, y1 - 11 * S), outline=(120, 90, 30), width=4 * S); middle('permit', 60, 'ΑΔΕΙΑ', 34, (70, 50, 20))
    for i in range(7): d.rectangle((x0 + 40 * S, y0 + (105 + i * 24) * S, x1 - (40 + 30 * (i % 3)) * S, y0 + (109 + i * 24) * S), fill=(150, 140, 120))
    # wall with tools: outlines behind silver tools
    x0, y0, x1, y1 = field('tools', (52, 56, 62))
    for i in range(0, 1024, 24):
        for j in range(0, 512, 24): d.ellipse((x0 + (i + 10) * S, y0 + (j + 10) * S, x0 + (i + 14) * S, y0 + (j + 14) * S), fill=(30, 32, 36))
    silver, dark, red = (190, 194, 200), (24, 25, 28), (176, 30, 26)
    for i in range(12):  # spanners from large to small
        x, l, w = x0 + (50 + i * 40) * S, (230 - i * 11) * S, (15 - i * .7) * S
        y = y0 + 40 * S
        d.rounded_rectangle((x - w / 2, y, x + w / 2, y + l), w / 2, fill=silver)
        d.ellipse((x - w * 1.3, y - w, x + w * 1.3, y + w * 1.6), fill=silver); d.ellipse((x - w * .6, y - w * .3, x + w * .6, y + w * .9), fill=(52, 56, 62))
        d.ellipse((x - w * 1.3, y + l - w * 1.4, x + w * 1.3, y + l + w * 1.2), fill=silver); d.rectangle((x - w * .5, y + l, x + w * .5, y + l + w * 1.4), fill=(52, 56, 62))
    for i in range(9):  # screwdrivers
        x, y = x0 + (560 + i * 48) * S, y0 + 40 * S
        d.rounded_rectangle((x - 11 * S, y, x + 11 * S, y + 80 * S), 9 * S, fill=(red, (30, 70, 150), (225, 170, 30))[i % 3]); d.rectangle((x - 3 * S, y + 80 * S, x + 3 * S, y + (150 + i * 8) * S), fill=silver)
    for i in range(3):  # hammers, pliers
        x, y = x0 + (90 + i * 150) * S, y0 + 320 * S
        d.rounded_rectangle((x - 8 * S, y, x + 8 * S, y + 160 * S), 7 * S, fill=(150, 104, 54)); d.rounded_rectangle((x - 46 * S, y - 14 * S, x + 40 * S, y + 22 * S), 8 * S, fill=silver)
    for i in range(4):
        x, y = x0 + (540 + i * 110) * S, y0 + 300 * S
        d.line((x - 30 * S, y + 170 * S, x + 8 * S, y + 50 * S), fill=red, width=18 * S); d.line((x + 30 * S, y + 170 * S, x - 8 * S, y + 50 * S), fill=red, width=18 * S); d.polygon((x - 16 * S, y + 56 * S, x, y, x + 16 * S, y + 56 * S), fill=silver)
    field('open', (12, 120, 62)); middle('open', 64, 'ΑΝΟΙΧΤΑ', 66, (255, 255, 255))
    x0, y0, x1, y1 = field('screen', (14, 24, 42)); d.rectangle((x0, y0, x1, y0 + 24 * S), fill=(34, 110, 210))
    for i in range(4): d.rectangle((x0 + 20 * S, y0 + (40 + i * 20) * S, x0 + (260 + 40 * (i % 2)) * S, y0 + (50 + i * 20) * S), fill=(120, 150, 190))
    d.rounded_rectangle((x0 + 350 * S, y0 + 40 * S, x1 - 20 * S, y1 - 16 * S), 8 * S, fill=(40, 60, 90))
    im.resize((2048, 1024), Image.LANCZOS).save(os.path.join(ROOT, 'assets', 'textures', 'places_a.png'))


if __name__ == '__main__':
    if sys.argv[1:] == ['things']:
        P, marks = things()
        save('things', P, marks, 0, False, THINGS)
        sys.exit()
    rays = int(sys.argv[1]) if len(sys.argv) > 1 else 192
    pictures()
    P, marks = nozzle()
    save('nozzle', P, marks, rays, False)
    P, marks = things()
    save('things', P, marks, 0, False, THINGS)
    for name, make in (('dealer', dealer), ('workshop', workshop)):
        P, marks = make()
        save(name, P, marks, rays)
