"""All the other sights of Greece in 3D, at their real place, from OpenStreetMap: castles and city walls, lighthouses, towers, ancient temples,
theatres and ruins, aqueducts, monuments. They are added to game/data/map/landmarks.bin, which tools/build_landmarks.py makes first.
Their names begin with a dot there, so that a second run replaces them.
usage: build_monuments.py <folder with osm/*.pkl and the baked map> [picture folder]"""
import collections
import os
import pickle
import re
import struct
import sys

import numpy as np
import shapely
import zstandard

import build_landmarks as bl
import landmark_models as lm
import landmark_parts as lp
from landmark_models import HONEY, LIME, MARBLE, WHITE, WOOD, IRON, Model, beam, box, opening, rect

STONE, GREY, RUST = (196, 180, 148), (168, 162, 150), (118, 66, 42)


class Ground:
    """The heights, the coast and the roads; without the houses that build_landmarks.Source reads"""
    def __init__(self, folder):
        sys.path.insert(0, os.path.join(folder, 'src'))
        import common
        self.c, self.folder = common, folder
        self.coast = np.load(os.path.join(folder, 'bake_sdf.npy'), mmap_mode='r')
        self.ground = np.load(os.path.join(folder, 'bake_ground.npy'), mmap_mode='r')
        self.style = np.load(os.path.join(folder, 'style.npy'))
        self.tree = None
    sea, region, xz, height = bl.Source.sea, bl.Source.region, bl.Source.xz, bl.Source.height

    def roads(self, xy):
        """The roads near these places, as wide as the game draws them"""
        z = np.load(os.path.join(self.folder, 'net_a.npz'))
        P = np.c_[z['X'], z['Z']]
        a = z['ea'].astype(np.int64)
        o = np.argsort(a, kind='stable')
        own = o[np.clip(np.searchsorted(a[o], np.arange(len(P)), 'right') - 1, 0, len(o) - 1)]
        cell = lambda p: ((np.floor(p[:, 0] / 200).astype(np.int64) + 50000) * 200000 + np.floor(p[:, 1] / 200).astype(np.int64) + 50000)
        k = np.unique(np.concatenate([cell(xy + [i * 200, j * 200]) for i in range(-2, 3) for j in range(-2, 3)]))
        i = np.nonzero((own[:-1] == own[1:]) & np.isin(cell((P[:-1] + P[1:]) / 2), k))[0]
        q = np.load(os.path.join(self.folder, 'net_l.npz'))
        wid = np.maximum(np.maximum(q['width'].astype(float), q['total'].astype(float) * 3.5), 6)
        L = shapely.buffer(shapely.linestrings(np.stack([P[i], P[i + 1]], 1)), np.minimum(wid[own[i]], 30) / 2 + 1.6, quad_segs=2)
        self.lines, self.tree = L, shapely.STRtree(L)
        print('roads near the sights', len(L))

    def free(self, g, at):
        """What is left of it beside the roads"""
        w = shapely.transform(g, lambda p: p + np.array(at))
        i = self.tree.query(w, predicate='intersects')
        if len(i):
            w = w.difference(shapely.unary_union(self.lines[i]))
        return shapely.transform(w, lambda p: p - np.array(at))

    def blocked(self, x, z, r):
        return len(self.tree.query(shapely.Point(x, z).buffer(r), predicate='intersects')) > 0


def wall(s, S, at, y, line, H, thick, d, col, mat, merlon=False, ruined=False, seed=0):
    """A wall that follows the ground"""
    for part in shapely.get_parts(line):
        if part.geom_type != 'LineString' or part.length < 1.5:
            continue
        q = np.asarray(shapely.segmentize(shapely.simplify(part, (1.0, 0.3, 0.1)[d]), (24, 9, 9)[d]).coords)
        g = S.height(q[:, 0] + at[0], q[:, 1] + at[1]) - y
        rng = np.random.default_rng(seed)
        top = g + H * (rng.uniform(0.35, 1.0, len(q)) if ruined else 1.0)
        for i in range(len(q) - 1):
            a, b = q[i], q[i + 1]
            l = np.hypot(*(b - a))
            if l < 0.05:
                continue
            t = (b - a) / l
            n = np.array([t[1], -t[0]]) * thick / 2
            lo0, lo1 = g[i] - 2.5, g[i + 1] - 2.5
            P = lambda p, h, k: (p[0] + n[0] * k, h, p[1] + n[1] * k)
            for k in (1, -1):
                F = [P(a, lo0, k), P(b, lo1, k), P(b, top[i + 1], k), P(a, top[i], k)]
                f = np.cross(np.subtract(F[1], F[0]), np.subtract(F[2], F[0]))
                s.quad(*(F if (f[0] * n[0] + f[2] * n[1]) * k > 0 else F[::-1]), col, mat)
            F = [P(a, top[i], 1), P(b, top[i + 1], 1), P(b, top[i + 1], -1), P(a, top[i], -1)]
            s.quad(*(F if np.cross(np.subtract(F[1], F[0]), np.subtract(F[2], F[0]))[1] > 0 else F[::-1]), col, mat)
            for p, h, lo, here in ((a, top[i], lo0, i == 0), (b, top[i + 1], lo1, i == len(q) - 2)):
                if here:
                    s.quad(P(p, lo, 1), P(p, lo, -1), P(p, h, -1), P(p, h, 1), col, mat)
            if merlon and d and l > 2:
                m = max(1, int(l / 2.3))
                for j in range(m):
                    w = (j + 0.5) / m
                    p = a + (b - a) * w + n * 0.62
                    box(s, (p[0], top[i] + (top[i + 1] - top[i]) * w - 0.15, p[1]), (1.15, 1.1, thick * 0.36), col, mat, np.arctan2(t[1], t[0]), True)


def battlements(s, c, r, y, n, col, mat):
    for a in np.linspace(0, 2 * np.pi, n, False):
        box(s, (c[0] + np.cos(a) * r, y, c[1] + np.sin(a) * r), (0.5, 0.95, 1.1), col, mat, a, True)


def castle(S, name, g, at, H=7.0, thick=1.8, ruined=False, closed=False, towers=True, seed=0, alone=None):
    line = shapely.simplify(g, 0.3)
    y = float(S.height(*at))
    m = Model(name, at, None, y=y, rings=[(1, y, 1.0, np.asarray(alone.exterior.coords)[:-1])] if alone is not None else [], solid_high=1000.0)
    corner = []
    if towers:
        for part in shapely.get_parts(line):
            q = np.asarray(part.coords)
            for i in range(1, len(q) - 1):
                a, b = q[i] - q[i - 1], q[i + 1] - q[i]
                turn = abs(np.degrees(np.arctan2(a[0] * b[1] - a[1] * b[0], a @ b)))
                if turn > 38 and np.hypot(*a) > 5 and np.hypot(*b) > 5 and all(np.hypot(*(q[i] - c)) > 32 for c in corner) and not S.blocked(q[i][0] + at[0], q[i][1] + at[1], 3.0):
                    corner.append(q[i])

    def f(s, d):
        wall(s, S, at, y, line, H, thick, d, STONE, 'ashlar' if not ruined else 'rubble', not ruined, ruined, seed)
        for k, c in enumerate(corner):
            h = float(S.height(c[0] + at[0], c[1] + at[1])) - y
            hi = H + (2.6 if not ruined else -H * 0.25 * (k % 3))
            lp.lathe(s, tuple(c), [(3.7, h - 4), (3.3, h + hi * 0.45), (3.2, h + hi), (0.0, h + hi)], STONE, 'ashlar' if not ruined else 'rubble', (8, 14, 24)[d])
            if d and not ruined:
                battlements(s, c, 2.95, h + hi - 0.1, 9, STONE, 'ashlar')
    m.each(f)
    r = m.done()
    s = lp.Soup()
    wall(s, S, at, y, line, H, thick, 0, STONE, 'ashlar', seed=seed)
    for c in corner:
        h = float(S.height(c[0] + at[0], c[1] + at[1])) - y
        lp.lathe(s, tuple(c), [(3.4, h - 2), (3.4, h + H)], STONE, 'ashlar', 8)
    r['solid'] = s.arrays()[0]
    return r


def tower(name, at, a, b, H, turn=0.0, kind=0, ring=None):
    """A stone tower: of a castle, or a house of Mani"""
    kind %= 3
    m = Model(name, at, ring if ring is not None else shapely.Point(0, 0).buffer(max(a, b) * 0.62, 2), percentile=70, lift=0.2)
    u = np.array([np.cos(turn), np.sin(turn)])
    v = np.array([-u[1], u[0]])

    def f(s, d):
        o = np.zeros(2)
        lp.part(s, rect(o, u, v, -a / 2 - 0.2, a / 2 + 0.2, -b / 2 - 0.2, b / 2 + 0.2), -3, 1.2, (STONE, 'rubble'), (STONE, 'rubble'), bottom=False)
        lp.part(s, rect(o, u, v, -a / 2, a / 2, -b / 2, b / 2), -3, H, (STONE, 'rubble'), (GREY, 'rubble'), bottom=False)
        if not d:
            return
        lp.part(s, rect(o, u, v, -a / 2 - 0.18, a / 2 + 0.18, -b / 2 - 0.18, b / 2 + 0.18), H - 1.3, H - 1.05, (LIME, 'ashlar'), (LIME, 'ashlar'))
        for half, along, other, w in ((a / 2, u, v, b / 2), (b / 2, v, u, a / 2)):
            n = max(2, int(half * 2 / 1.7))
            for side in (-1, 1):
                for i in range(n + 1):
                    p = along * (-half + 0.35 + (2 * half - 0.7) * i / n) + other * side * (w - 0.25)
                    box(s, (p[0], H - 0.05, p[1]), (0.75, 0.95, 0.5), STONE, 'rubble', np.arctan2(along[1], along[0]), True)
                for k, y in enumerate(np.arange(4.2, H - 2, 3.3)):
                    p = other * side * (w + 0.01) + along * (0.5 if (k + kind) % 2 else -0.5)
                    opening(s, (p[0], y, p[1]), (other[0] * side, 0, other[1] * side), 0.55, 0.9, (40, 36, 32), frame=LIME)
        p = v * (b / 2 + 0.21)
        opening(s, (p[0], 0.1, p[1]), (v[0], 0, v[1]), 1.1, 2.1, WOOD, arch=True, door=True, frame=LIME)
    return m.each(f).done()


def lighthouse(name, at, H, big, sea, colour, y=None):
    """A white tower with a gallery and a lamp of glass; the large ones have the house of the keeper beside them"""
    out = shapely.Point(0, 0).buffer(3.4, 4) if not big else shapely.union_all([shapely.Point(0, 0).buffer(4, 4), shapely.box(-13, -4, 0, 4)])
    more = dict(y=y, rings=[]) if sea else dict(percentile=75, lift=0.3)
    m = Model(name, at, None if sea else out, **more)
    r0 = 0.62 + H * 0.115
    white = (WHITE, 'white')

    def f(s, d):
        seg = (8, 14, 28)[d]
        base = (GREY, 'concrete') if not big else (STONE, 'ashlar')
        lp.lathe(s, (0, 0), [(r0 + 1.5, -6.0 if sea else -2.5), (r0 + 1.4, 0.5), (0, 0.5)], *base, seg)
        r1, h = r0 * 0.68, H * 0.78
        lp.lathe(s, (0, 0), [(r0, 0.4), (r0 * 0.9, h * 0.35), (r1, h)], *(white if big else (colour, 'plaster')), seg)
        lp.lathe(s, (0, 0), [(r1, h), (r1 + 0.55, h + 0.18), (r1 + 0.55, h + 0.36), (0, h + 0.36)], *white, seg)
        lp.lathe(s, (0, 0), [(r1 * 0.62, h + 0.36), (r1 * 0.62, h + 0.9)], *white, seg)
        lp.lathe(s, (0, 0), [(r1 * 0.58, h + 0.9), (r1 * 0.58, H - r1 * 0.5)], (150, 176, 180), 'glass', seg)
        lp.lathe(s, (0, 0), [(r1 * 0.72, H - r1 * 0.5), (r1 * 0.5, H - r1 * 0.15), (0.08, H + 0.05), (0.05, H + 0.7), (0, H + 0.7)], (64, 104, 84) if big else colour, 'metal', seg)
        if d:
            n = 10 if big else 6
            e = [(np.cos(w) * (r1 + 0.48), np.sin(w) * (r1 + 0.48)) for w in np.linspace(0, 2 * np.pi, n, False)]
            for i, p in enumerate(e):
                q = e[(i + 1) % n]
                beam(s, (p[0], h + 0.36, p[1]), (p[0], h + 1.3, p[1]), 0.025, IRON, 'metal', 4)
                beam(s, (p[0], h + 1.3, p[1]), (q[0], h + 1.3, q[1]), 0.025, IRON, 'metal', 4)
            opening(s, (0, 0.5, r0 * 0.985), (0, 0, 1), 0.8, 1.9, lm.BLUE, door=True)
        if big and not sea:
            o, u, v = np.zeros(2), np.array([1.0, 0]), np.array([0, 1.0])
            lp.part(s, rect(o, u, v, -12.5, -r0 * 0.6, -3.2, 3.2), -2.5, 3.6, white, white, bottom=False)
            lp.part(s, rect(o, u, v, -12.8, -r0 * 0.6, -3.5, 3.5), 3.6, 5.3, white, ((176, 92, 62), 'tiles'), 'hipped', 1.7)
            if d:
                for x in (-10.8, -8.4, -6.0):
                    for t in (-1, 1):
                        opening(s, (x, 1.3, 3.21 * t), (0, 0, t), 0.9, 1.3, lm.BLUE)
    return m.each(f).done()


def drums(s, rng, c, hu, hv, r, n, d, col):
    """Pieces of columns that lie on the ground"""
    for _ in range(n if d else 0):
        p = c + np.array([rng.uniform(-hu, hu) * 1.05, rng.uniform(-hv, hv) * 1.05])
        w = rng.uniform(0, np.pi)
        lp.drum(s, (p[0], r * 0.8, p[1]), r * rng.uniform(0.8, 0.95), rng.uniform(0.7, 1.5), col, 'marble', (6, 10, 18)[d], axis=(np.cos(w), 0, np.sin(w)))


def ruin(name, poly, at, na, nb, hc, order='doric', stand=6, beams=False, r=None, col=HONEY, seed=0, stumps=0.35, cella=False, **more):
    """What is left of a temple: its steps, the columns that still stand, stumps, pieces on the ground. stand: how many, from one corner on"""
    m = Model(name, at, poly.convex_hull, **{'percentile': 65, 'lift': 0.15, **more})
    c, u, hu, hv = lp.box_of(poly)
    if hv > hu:
        u, hu, hv = np.array([-u[1], u[0]]), hv, hu
    v = np.array([-u[1], u[0]])
    r = r or hc * (0.093 if order == 'doric' else 0.055)
    a, b = max(hu - r * 2.2, 1), max(hv - r * 2.2, 1)
    P = [(-a + 2 * a * i / (na - 1), -b) for i in range(na)] + [(a, -b + 2 * b * j / (nb - 1)) for j in range(1, nb)] + \
        [(a - 2 * a * i / (na - 1), b) for i in range(1, na)] + [(-a, b - 2 * b * j / (nb - 1)) for j in range(1, nb - 1)]
    k0 = seed % max(len(P), 1) if stand < len(P) else 0
    up = {(k0 + k) % len(P) for k in range(min(stand, len(P)))}

    def f(s, d):
        rng = np.random.default_rng(seed)
        lm.steps(s, c, u, v, hu - 0.7, hv - 0.7, (1, 2, 3)[d], -1.5, 0.95, col, 'marble')
        y = 0.95
        for k, (x, z) in enumerate(P):
            p = c + u * x + v * z
            h = rng.uniform(0.1, 0.42)
            if k in up:
                lp.shaft(s, p, r, y, y + hc, col, 'marble', order, d)
                if d and order == 'doric':
                    box(s, (p[0], y + hc - 0.02, p[1]), (r * 2.45, r * 0.34, r * 2.45), col, 'marble', np.arctan2(u[1], u[0]))
            elif d and rng.uniform() < stumps:
                lp.lathe(s, tuple(p), [(r, y), (r * 0.97, y + hc * h * 0.6), (0, y + hc * h * 0.6)], col, 'marble', (6, 10, 20)[d])
        if beams:
            for k in range(len(P)):
                j = (k + 1) % len(P)
                if k in up and j in up:
                    p, q = c + u * P[k][0] + v * P[k][1], c + u * P[j][0] + v * P[j][1]
                    e = (p + q) / 2
                    l = np.hypot(*(q - p)) + r * 1.5
                    w = np.arctan2(q[1] - p[1], q[0] - p[0])
                    y1 = y + hc + (r * 0.3 if order == 'doric' else 0)
                    box(s, (e[0], y1, e[1]), (l, hc * 0.14, r * 1.7), col, 'marble', w)
                    if beams > 1:
                        box(s, (e[0], y1 + hc * 0.14, e[1]), (l, hc * 0.13, r * 1.65), col, 'marble', w, True)
        if cella:
            lp.part(s, rect(c, u, v, -a * 0.66, a * 0.66, -b * 0.55, b * 0.55).difference(rect(c, u, v, -a * 0.66 + 0.9, a * 0.66 - 0.9, -b * 0.55 + 0.9, b * 0.55 - 0.9)), y, y + hc * 0.45, (col, 'ashlar'), (col, 'ashlar'), bottom=False)
        drums(s, rng, c, hu, hv, r, 6, d, col)
    return m.each(f).done()


def low_walls(S, name, g, at, seed, alone=None):
    return castle(S, name, g, at, 0.95, 0.65, True, towers=False, seed=seed, alone=alone)


def old_stones(name, at, seed):
    """A place of excavations: foundations, three columns, pieces"""
    seed %= 6
    m = Model(name, at, shapely.Point(0, 0).buffer(8, 4), percentile=60, lift=0.1)

    def f(s, d):
        rng = np.random.default_rng(seed)
        o, u, v = np.zeros(2), np.array([1.0, 0]), np.array([0, 1.0])
        for k in range(3):
            x, z = (-3.6, 0.4, 3.9)[k], (-1.5, 1.8, -0.9)[(k + seed) % 3]
            w, h = rng.uniform(1.5, 2.1), rng.uniform(1.6, 2.6)
            q = rect(np.array([x, z]), u, v, -w, w, -h, h)
            lp.part(s, q.difference(rect(np.array([x, z]), u, v, -w + 0.5, w - 0.5, -h + 0.5, h - 0.5)), -1.5, rng.uniform(0.35, 1.0), (STONE, 'rubble'), (STONE, 'rubble'), bottom=False)
        for k in range(2 + seed % 2):
            p = (-5.2 + k * 2.3, 5.4)
            lp.shaft(s, p, 0.27, 0, (2.9, 1.3, 3.4)[(k + seed) % 3], MARBLE, 'marble', 'ionic' if seed % 2 else 'doric', d)
        drums(s, rng, o, 5, 5, 0.3, 5, d, MARBLE)
    return m.each(f).done()


def stele(name, at, kind):
    """A monument: a pillar, or a figure on its foot"""
    m = Model(name, at, shapely.Point(0, 0).buffer(1.6, 2), percentile=60, lift=0.1)

    def f(s, d):
        o, u, v = np.zeros(2), np.array([1.0, 0]), np.array([0, 1.0])
        lm.steps(s, o, u, v, 0.9, 0.9, 2, -1.0, 0.35, MARBLE, 'marble')
        if kind == 0:
            for a, y0, y1 in ((0.62, 0.35, 1.5), (0.7, 1.5, 1.65), (0.42, 1.65, 4.3)):
                lp.part(s, rect(o, u, v, -a, a, -a, a), y0, y1, (MARBLE, 'marble'), (MARBLE, 'marble'), bottom=False)
            lp.part(s, rect(o, u, v, -0.42, 0.42, -0.42, 0.42), 4.3, 4.8, (MARBLE, 'marble'), (MARBLE, 'marble'), 'pyramidal', 0.5, bottom=False)
            return
        t = 0.55 if kind == 1 else 0.3
        h = 1.9 if kind == 1 else 1.45
        for a, y0, y1 in ((t, 0.35, h), (t + 0.08, h, h + 0.12)):
            lp.part(s, rect(o, u, v, -a, a, -a, a), y0, y1, (MARBLE, 'marble'), (MARBLE, 'marble'), bottom=False)
        if kind == 1:
            figure(s, u, v, h + 0.12, 2.2, (70, 78, 66), 'bronze', d, False)
        else:  # head and shoulders
            k = [(0.0, 0), (0.10, 0), (0.12, 0.08), (0.26, 0.16), (0.27, 0.27), (0.10, 0.36), (0.07, 0.43), (0.115, 0.50), (0.13, 0.60), (0.11, 0.71), (0.0, 0.76)]
            lp.lathe(s, (0, 0), [(a, h + 0.12 + b) for a, b in k], (78, 84, 70), 'bronze', (8, 14, 24)[d], squeeze=None)
    return m.each(f).done()


def arcade(S, name, line, at, width, top=None, bay=6.0, house=False):
    """An aqueduct: pillars with round arches, in two rows where it is high"""
    q = shapely.simplify(line, 0.4)
    L = q.length
    n = max(1, int(round(L / bay)))
    pts = np.array([np.asarray(q.interpolate(L * k / n).coords)[0] for k in range(n + 1)])
    g = S.height(pts[:, 0] + at[0], pts[:, 1] + at[1])
    y = float(g.min())
    top = top or float(np.percentile(g, 92)) + 6.5
    m = Model(name, at, None, y=y, rings=[], solid_high=1000.0)

    def f(s, d):
        for k in range(n):
            a, b = pts[k], pts[k + 1]
            l = np.hypot(*(b - a))
            t = (b - a) / l
            v = np.array([-t[1], t[0]])
            lo = min(g[k], g[k + 1]) - y - 2.0
            T = top - y
            if T - lo < 3:
                continue
            R = l * 0.34
            rows = [(lo, T)] if T - lo < 15 else [(lo, lo + (T - lo) * 0.56), (lo + (T - lo) * 0.56, T)]
            for y0, y1 in rows:
                sp = y1 - R - 1.1
                if sp < y0 + 0.5:
                    R2 = max((y1 - y0 - 1.6), 0.4)
                    R_, sp = min(R, R2), y1 - min(R, R2) - 1.1
                else:
                    R_ = R
                c = l / 2
                arc = [(c + R_ * np.cos(w), sp + R_ * np.sin(w)) for w in np.linspace(0, np.pi, (4, 7, 11)[d])]
                for side in (-1, 1):
                    P = lambda x, h: (a[0] + t[0] * x + v[0] * side * width / 2, h, a[1] + t[1] * x + v[1] * side * width / 2)

                    def F(A, B, C, D):
                        s.quad(*((A, B, C, D) if side > 0 else (D, C, B, A)), STONE, 'rubble')
                    F(P(0, y0), P(c - R_, y0), P(c - R_, y1), P(0, y1))
                    F(P(c + R_, y0), P(l, y0), P(l, y1), P(c + R_, y1))
                    for (x0, h0), (x1, h1) in zip(arc[:-1], arc[1:]):
                        F(P(x1, h1), P(x0, h0), P(x0, y1), P(x1, y1))
                K = lambda x, h, z: (a[0] + t[0] * x + v[0] * z * width / 2, h, a[1] + t[1] * x + v[1] * z * width / 2)
                edge = [(c + R_, y0), *arc, (c - R_, y0)]
                for (x0, h0), (x1, h1) in zip(edge[:-1], edge[1:]):
                    s.quad(K(x0, h0, -1), K(x0, h0, 1), K(x1, h1, 1), K(x1, h1, -1), STONE, 'rubble')
                F4 = [K(0, y1, 1), K(l, y1, 1), K(l, y1, -1), K(0, y1, -1)]
                s.quad(*F4, STONE, 'rubble')
    r = m.each(f).done()
    s = lp.Soup()
    if house:  # the map has a building with this outline: not that one
        r['rings'] = [(1, y, 1.0, np.asarray(shapely.simplify(k, 0.2).exterior.coords)[:-1]) for k in shapely.get_parts(line.buffer(width * 0.6 + 0.5, cap_style='flat'))]
    for k in range(n + 1):  # only the pillars stop a car
        box(s, (pts[k][0], g[k] - y - 1, pts[k][1]), (bay * 0.3, 4, width), STONE, 'rubble')
    r['solid'] = s.arrays()[0]
    return r


def tholos(name, at, R, n, hc, order, stand, col=HONEY):
    """A round temple"""
    m = Model(name, at, shapely.Point(0, 0).buffer(R + 1.6, 8), percentile=60, lift=0.15)

    def f(s, d):
        rng = np.random.default_rng(3)
        k = (16, 28, 48)[d]
        lp.lathe(s, (0, 0), [(R + 1.4, -2), (R + 1.4, 0.3), (R + 1.0, 0.3), (R + 1.0, 0.6), (R + 0.6, 0.6), (R + 0.6, 0.9), (0, 0.9)], col, 'marble', k, smooth=False)
        r = hc * (0.075 if order == 'doric' else 0.055)
        w = np.linspace(0, 2 * np.pi, n, False)
        P = np.c_[np.cos(w), np.sin(w)] * R
        for i, p in enumerate(P):
            if i < stand:
                lp.shaft(s, p, r, 0.9, 0.9 + hc, col, 'marble', order, d)
            elif d and i % 3 == 0:
                lp.lathe(s, tuple(p), [(r, 0.9), (r, 1.7), (0, 1.7)], col, 'marble', 12)
        for i in range(stand - 1):
            p, q = P[i], P[i + 1]
            e = (p + q) / 2
            box(s, (e[0], 0.9 + hc, e[1]), (np.hypot(*(q - p)) + r, hc * 0.24, r * 1.8), col, 'marble', np.arctan2(q[1] - p[1], q[0] - p[0]))
        lp.lathe(s, (0, 0), [(R * 0.62, 0.9), (R * 0.62, 2.1), (R * 0.62 - 0.6, 2.1), (R * 0.62 - 0.6, 0.9)], col, 'marble', k)
        drums(s, rng, np.zeros(2), R, R, r, 5, d, col)
    return m.each(f).done()


def small_temple(name, poly, at, hc, order='doric', nb=2, na=2):
    """A treasury or a small temple that stands whole"""
    c, u, hu, hv = lp.box_of(poly)
    if hv > hu:
        u, hu, hv = np.array([-u[1], u[0]]), hv, hu
    v = np.array([-u[1], u[0]])
    m = Model(name, at, poly.convex_hull, percentile=65, lift=0.2)

    def f(s, d):
        lm.steps(s, c, u, v, hu - 0.5, hv - 0.5, 2, -2, 0.7, MARBLE, 'marble')
        lm.temple(s, c, u, v, hu - 1.1, hv - 1.1, na, nb, hc * 0.09, 0.7, hc, order, HONEY, 'marble', d, porch=True)
    return m.each(f).done()


def portara(at, turn):
    m = Model('Πορτάρα', at, shapely.box(-5, -3, 5, 3), percentile=70, lift=0.2)
    u = np.array([np.cos(turn), np.sin(turn)])
    v = np.array([-u[1], u[0]])

    def f(s, d):
        o = np.zeros(2)
        lp.part(s, rect(o, u, v, -4.2, 4.2, -2.2, 2.2), -2.5, 0.35, (MARBLE, 'marble'), (MARBLE, 'marble'))
        for a, b, y0, y1 in ((-3.0, -1.85, 0.35, 6.25), (1.85, 3.0, 0.35, 6.25), (-3.0, 3.0, 6.25, 7.45), (-1.85, 1.85, 0.35, 0.75)):
            lp.part(s, rect(o, u, v, a, b, -0.55, 0.55), y0, y1, (HONEY, 'marble'), (HONEY, 'marble'))
            if d:
                lp.part(s, rect(o, u, v, a + 0.14, b - 0.14, -0.63, 0.63), y0 + 0.12, y1 - 0.14, (HONEY, 'marble'), (HONEY, 'marble'))
    return m.each(f).done()


def lion(s, c, y, k, turn, d, col=MARBLE, thin=False):
    """A lion that sits on its hind legs; k: its height"""
    a, b = np.cos(turn), np.sin(turn)
    P = lambda x, h, z: (c[0] + (x * a - z * b) * k, y + h * k, c[1] + (x * b + z * a) * k)
    n = (6, 10, 18)[d]
    w = 0.62 if thin else 1.0

    def ball(x, h, z, r, sx=1.0, sy=1.0, sz=1.0):
        t = lp.Soup()
        lp.lathe(t, (0, 0), [(r * np.sin(q), -r * np.cos(q)) for q in np.linspace(0, np.pi, n // 2 + 2)], col, 'marble', n)
        p = P(x, h, z)
        s.extend(t, p, -turn, (sx * k, sy * k, sz * k))
    ball(-0.20, 0.20, 0, 0.20, 1.25, 1.0, 1.0 * w)  # haunches
    ball(-0.04, 0.38, 0, 0.19, 1.0, 1.45, 0.85 * w)  # the body, upright
    ball(0.10, 0.58, 0, 0.17, 0.9, 1.25, 1.0 * w)  # mane
    ball(0.17, 0.80, 0, 0.15, 1.0, 1.05, 0.95 * w)
    ball(0.30, 0.765, 0, 0.085, 1.15, 0.85, 1.0 * w)
    for z in (-0.10 * w, 0.10 * w):
        beam(s, P(0.13, 0.52, z), P(0.19, 0.0, z), 0.052 * k, col, 'marble', n)
        ball(0.24, 0.03, z, 0.055, 1.5, 0.7, 1.0)
        ball(-0.02, 0.03, z * 1.5, 0.06, 1.9, 0.7, 1.0)
        ball(0.10, 0.95, z * 0.9, 0.04)


def big_lion(name, at, k, foot, turn):
    m = Model(name, at, shapely.Point(0, 0).buffer(foot * 0.9 + 1, 4), percentile=65, lift=0.2)

    def f(s, d):
        u = np.array([np.cos(turn), np.sin(turn)])
        v = np.array([-u[1], u[0]])
        o = np.zeros(2)
        lm.steps(s, o, u, v, foot * 0.62, foot * 0.55, 3, -2, 1.0, HONEY, 'marble')
        lp.part(s, rect(o, u, v, -foot * 0.55, foot * 0.55, -foot * 0.45, foot * 0.45), 1.0, 1.0 + foot * 0.62, (HONEY, 'ashlar'), (HONEY, 'marble'), bottom=False)
        lp.part(s, rect(o, u, v, -foot * 0.6, foot * 0.6, -foot * 0.5, foot * 0.5), 1.0 + foot * 0.62, 1.3 + foot * 0.62, (HONEY, 'marble'), (HONEY, 'marble'))
        lion(s, (0, 0), 1.3 + foot * 0.62, k, turn, d)
    return m.each(f).done()


def delos_lions(at, points):
    m = Model('Λέοντες των Ναξίων', at, None, rings=[], percentile=50, outline_for_height=shapely.MultiPoint(points).buffer(2))

    def f(s, d):
        for p in points:
            box(s, (p[0], -1.5, p[1]), (2.2, 2.6, 1.1), HONEY, 'marble', 0.1)
            lion(s, p, 1.1, 1.75, 0.1, d, thin=True)
    return m.each(f).done()


def leonidas(at, turn):
    m = Model('Λεωνίδας', at, shapely.box(-11, -5, 11, 5), percentile=60, lift=0.15)
    u = np.array([np.cos(turn), np.sin(turn)])
    v = np.array([-u[1], u[0]])

    def f(s, d):
        o = np.zeros(2)
        lm.steps(s, o, u, v, 9.6, 2.6, 3, -2, 0.6, MARBLE, 'marble')
        lp.part(s, rect(o, u, v, -9, 9, -0.6, 0.6), 0.6, 2.6, (MARBLE, 'marble'), (MARBLE, 'marble'), bottom=False)
        lp.part(s, rect(o, u, v, -9.2, 9.2, -0.8, 0.8), 2.6, 2.9, (MARBLE, 'marble'), (MARBLE, 'marble'))
        lp.part(s, rect(o, u, v, -1.4, 1.4, -1.1, 1.1), 0.6, 5.0, (MARBLE, 'marble'), (MARBLE, 'marble'), bottom=False)
        bronze = ((84, 96, 78), 'bronze')
        figure(s, u, v, 5.0, 3.4, *bronze, d)
        for t in (-1, 1):
            p = u * 8 * t
            lp.part(s, rect(p, u, v, -0.9, 0.9, -0.9, 0.9), 0.6, 3.4, (MARBLE, 'marble'), (MARBLE, 'marble'), bottom=False)
            lp.lathe(s, tuple(p), [(0.7, 3.4), (0.75, 3.8), (0.5, 4.2), (0.25, 4.5), (0, 4.6)], MARBLE, 'marble', 12)
    return m.each(f).done()


def figure(s, u, v, y, h, col, mat, d, spear=True):
    """A standing person of bronze or marble; spear: a warrior with helmet, shield and spear, else in a long coat"""
    k = h / 1.9
    n = (6, 9, 16)[d]
    P = lambda x, hh, z: (u[0] * x * k + v[0] * z * k, y + hh * k, u[1] * x * k + v[1] * z * k)

    def tube(path, wide=1.0):
        loft(s, [(*P(x, hh, z), r * k) for x, hh, z, r in path], col, mat, n, (wide, (u[0], 0, u[1])), (1, 2, 4)[d])
    for t in (-1, 1):
        tube([(0.10 * t, 0.95, 0, 0.11), (0.12 * t, 0.72, 0.03, 0.095), (0.13 * t, 0.50, 0.04, 0.066), (0.14 * t, 0.34, 0.01, 0.068), (0.145 * t, 0.10, 0.0, 0.045), (0.15 * t, 0.045, 0.07, 0.045), (0.16 * t, 0.03, 0.17, 0.035), (0.16 * t, 0.025, 0.21, 0.012)])
    tube([(0, 0.84, 0, 0.13), (0, 0.98, 0, 0.145), (0, 1.14, 0.01, 0.12), (0, 1.32, 0.02, 0.145), (0, 1.46, 0, 0.125), (0, 1.53, 0, 0.07), (0, 1.60, 0.01, 0.055), (0, 1.64, 0.015, 0.055)], 1.38)
    tube([(0, 1.60, 0.02, 0.04), (0, 1.645, 0.03, 0.082), (0, 1.74, 0.02, 0.102), (0, 1.82, 0.0, 0.085), (0, 1.865, 0, 0.02)], 0.84)
    if spear:
        tube([(0, 0.62, 0, 0.17), (0, 0.80, 0, 0.165), (0, 0.98, 0, 0.15)], 1.25)  # a short skirt of leather
        tube([(0, 1.66, -0.02, 0.118), (0, 1.76, -0.005, 0.125), (0, 1.86, -0.01, 0.095), (0, 1.90, -0.01, 0.02)], 0.9)
        tube([(0, 1.62, -0.20, 0.03), (0, 1.80, -0.19, 0.055), (0, 1.95, -0.09, 0.06), (0, 1.99, 0.03, 0.055), (0, 1.94, 0.14, 0.02)], 0.35)  # crest
        tube([(0.20, 1.44, 0, 0.065), (0.34, 1.36, -0.02, 0.055), (0.46, 1.42, 0.03, 0.045), (0.47, 1.62, 0.10, 0.035), (0.47, 1.70, 0.12, 0.045)])
        beam(s, P(0.47, 1.70, -0.95), P(0.47, 1.70, 1.15), 0.016 * k, col, mat, 6)
        tube([(-0.20, 1.44, 0, 0.065), (-0.33, 1.24, 0.0, 0.05), (-0.36, 1.14, 0.18, 0.04)])
        q = P(-0.36, 1.14, 0.24)
        lp.drum(s, q, 0.42 * k, 0.05 * k, col, mat, n * 2, axis=(v[0], 0, v[1]))
    else:
        tube([(0, 0.52, 0, 0.185), (0, 0.75, 0, 0.165), (0, 1.0, 0, 0.145), (0, 1.15, 0.0, 0.128), (0, 1.35, 0.01, 0.15)], 1.3)
        for t in (-1, 1):
            tube([(0.19 * t, 1.44, 0, 0.065), (0.27 * t, 1.25, -0.02, 0.056), (0.29 * t, 1.10, 0.0, 0.048), (0.25 * t, 0.94 + 0.10 * (t > 0), 0.10, 0.038), (0.22 * t, 0.90 + 0.14 * (t > 0), 0.16, 0.035), (0.20 * t, 0.88 + 0.16 * (t > 0), 0.19, 0.012)])


def wreck(name, at, L, turn, tilt=0.18, y=None):
    """A rusty ship on the beach"""
    m = Model(name, at, None, y=y, rings=[], solid_high=1000.0)
    B, D = L * 0.16, L * 0.115

    def f(s, d):
        n = (8, 16, 28)[d]
        t = np.linspace(-1, 1, n + 1)
        half = B / 2 * np.where(t > 0.25, np.sqrt(np.clip(1 - ((t - 0.25) / 0.75) ** 2, 0, 1)), np.where(t < -0.7, 1 - 0.45 * ((-0.7 - t) / 0.3) ** 2, 1))
        deck = D * (1 + 0.28 * np.clip(t, 0, 1) ** 2 + 0.10 * np.clip(-t, 0, 1) ** 2)
        a, b, ct, st = np.cos(turn), np.sin(turn), np.cos(tilt), np.sin(tilt)

        def P(x, h, z):
            h2, z2 = h * ct - z * st, h * st + z * ct
            return (x * a - z2 * b, h2 - D * 0.22, x * b + z2 * a)
        rows = [(0.0, 0.0), (0.72, 0.06), (0.95, 0.35), (1.0, 1.0)]
        for i in range(n):
            x0, x1 = t[i] * L / 2, t[i + 1] * L / 2
            for z in (-1, 1):
                for (w0, h0), (w1, h1) in zip(rows[:-1], rows[1:]):
                    q = [P(x0, h0 * deck[i], z * w0 * half[i]), P(x1, h0 * deck[i + 1], z * w0 * half[i + 1]), P(x1, h1 * deck[i + 1], z * w1 * half[i + 1]), P(x0, h1 * deck[i], z * w1 * half[i])]
                    s.quad(*(q if z > 0 else q[::-1]), RUST if (i * 7 + int(h0 * 9)) % 5 else (146, 88, 54), 'metal')
            q = [P(x0, deck[i] * 0.93, half[i]), P(x1, deck[i + 1] * 0.93, half[i + 1]), P(x1, deck[i + 1] * 0.93, -half[i + 1]), P(x0, deck[i] * 0.93, -half[i])]
            s.quad(*q, (96, 60, 40), 'metal')
        q = [P(-L / 2, h * deck[0], z * w * half[0]) for w, h, z in ((0.0, 0, 1), (1.0, 0.35, 1), (1.0, 1, 1), (1.0, 1, -1), (1.0, 0.35, -1))]
        s.add([[q[0], q[i], q[i + 1]] for i in range(1, 4)], RUST, 'metal')

        def block(x, h, z, sx, sy, sz, col):
            c = [(-1, 0, -1), (1, 0, -1), (1, 0, 1), (-1, 0, 1)]
            lo = [P(x + i * sx / 2, h, z + k * sz / 2) for i, _, k in c]
            hi = [P(x + i * sx / 2, h + sy, z + k * sz / 2) for i, _, k in c]
            for i in range(4):
                j = (i + 1) % 4
                s.quad(lo[j], lo[i], hi[i], hi[j], col, 'metal')
            s.quad(hi[3], hi[2], hi[1], hi[0], col, 'metal')
        block(-L * 0.33, D * 0.9, 0, L * 0.20, D * 0.55, B * 0.8, (168, 150, 130))
        block(-L * 0.31, D * 1.45, 0, L * 0.13, D * 0.45, B * 0.62, (160, 138, 116))
        block(-L * 0.38, D * 1.45, 0, L * 0.045, D * 0.75, L * 0.045, RUST)
        for x in (L * 0.02, L * 0.17):
            block(x, D * 0.9, 0, L * 0.10, D * 0.12, B * 0.55, (84, 52, 36))
        beam(s, P(L * 0.10, D, 0), P(L * 0.10, D * 2.5, 0), 0.16, RUST, 'metal', 8)
        beam(s, P(L * 0.10, D * 1.4, 0), P(-L * 0.06, D * 2.2, 0), 0.09, RUST, 'metal', 6)
    return m.each(f).done()


def lion_gate(at, turn):
    m = Model('Πύλη των Λεόντων', at, None, rings=[], outline_for_height=shapely.Point(0, 0).buffer(5), percentile=40)
    u = np.array([np.cos(turn), np.sin(turn)])
    v = np.array([-u[1], u[0]])

    def f(s, d):
        o = np.zeros(2)
        big = ((188, 176, 150), 'ashlar')
        for a, b, y0, y1, t in ((-2.3, -1.5, -2, 3.1, 0.6), (1.5, 2.3, -2, 3.1, 0.6), (-2.5, 2.5, 3.1, 4.0, 1.0), (-8, -2.3, -2, 6.0, 1.6), (2.3, 8, -2, 6.0, 1.6)):
            lp.part(s, rect(o, u, v, a, b, -t, t), y0, y1, big, big)
        T = [(-1.8, 4.0), (1.8, 4.0), (0.25, 6.9), (-0.25, 6.9)]
        P = lambda p, z: (u[0] * p[0] + v[0] * z, p[1], u[1] * p[0] + v[1] * z)
        for z in (-0.35, 0.35):
            q = [P(p, z) for p in T]
            s.quad(*(q if z > 0 else q[::-1]), (200, 190, 168), 'marble')
        for (p, q) in zip(T, T[1:] + T[:1]):
            s.quad(P(p, 0.35), P(p, -0.35), P(q, -0.35), P(q, 0.35), (200, 190, 168), 'marble')
        for z in (0.45, -0.45):
            lp.lathe(s, tuple(v * z), [(0.16, 4.3), (0.2, 5.6), (0.34, 5.8), (0, 5.9)], (200, 190, 168), 'marble', 12)
            for t in (-1, 1):
                lion(s, tuple(u * t * 0.85 + v * z), 4.1, 1.75, np.arctan2(-u[1] * t, -u[0] * t), d, (200, 190, 168), True)
    return m.each(f).done()


def knossos(at, turn):
    """The north entrance: the platform with the red columns that Evans set up again"""
    m = Model('Κνωσός', at, shapely.box(-9, -6, 9, 6), percentile=55, lift=0.15)
    u = np.array([np.cos(turn), np.sin(turn)])
    v = np.array([-u[1], u[0]])

    def f(s, d):
        o = np.zeros(2)
        lp.part(s, rect(o, u, v, -7, 7, -3.5, 3.5), -2, 2.6, (HONEY, 'ashlar'), (HONEY, 'paving'), bottom=False)
        lp.part(s, rect(o, u, v, -7, 7, -3.5, -2.9), 2.6, 5.9, ((178, 78, 56), 'plaster'), (HONEY, 'ashlar'), bottom=False)
        for x in (-6.2, -3.1, 0, 3.1, 6.2):
            p = u * x + v * 2.8
            lp.lathe(s, tuple(p), [(0.42, 2.6), (0.42, 2.75), (0.27, 2.75), (0.36, 5.0)], (168, 44, 30), 'plaster', (8, 16, 28)[d])
            lp.lathe(s, tuple(p), [(0.36, 5.0), (0.58, 5.2), (0.6, 5.42), (0.42, 5.55), (0.42, 5.6)], (32, 30, 30), 'plaster', (8, 16, 28)[d])
            box(s, (p[0], 5.6, p[1]), (1.1, 0.3, 1.1), (32, 30, 30), 'plaster', turn)
        lp.part(s, rect(o, u, v, -7.3, 7.3, -3.7, 3.7), 5.9, 6.5, ((232, 210, 170), 'plaster'), (HONEY, 'concrete'))
        lp.part(s, rect(o, u, v, -7.35, 7.35, -3.75, 3.75), 6.12, 6.28, ((168, 44, 30), 'plaster'), (HONEY, 'concrete'))
        for k in range(6):
            lp.part(s, rect(u * 8 + v * 0, u, v, -1, 1.2 - k * 0.3, -2, 2), -2 if k == 0 else 0.43 * k, 0.43 * (k + 1), (HONEY, 'ashlar'), (HONEY, 'ashlar'), bottom=False)
    return m.each(f).done()


def mound(name, at, R, H):
    """An ancient grave: a hill that people have piled up"""
    m = Model(name, at, shapely.Point(0, 0).buffer(R + 1, 12), percentile=50, lift=0.0)
    return m.each(lambda s, d: lp.lathe(s, (0, 0), [(R + 0.6, -1.5), (R, 0), (R * 0.82, H * 0.28), (R * 0.55, H * 0.68), (R * 0.28, H * 0.93), (R * 0.1, H), (0, H)], (116, 122, 66), 'earth', (20, 40, 64)[d])).done()


def umbrellas(at):
    """Zongolopoulos: umbrellas that fly over the quay of Thessaloniki"""
    m = Model('Ομπρέλες', at, shapely.Point(0, 0).buffer(4.5, 4), percentile=60, lift=0.1)

    def f(s, d):
        rng = np.random.default_rng(5)
        steel = ((198, 204, 210), 'metal')
        lp.lathe(s, (0, 0), [(4.0, -1.5), (4.0, 0.35), (0, 0.35)], (196, 192, 184), 'marble', 32)
        for i in range(18):
            x, z = (i % 6 - 2.5) * 1.05 + rng.uniform(-0.3, 0.3), (i // 6 - 1) * 1.6 + rng.uniform(-0.3, 0.3)
            y, w, lean = rng.uniform(5.5, 12.5), rng.uniform(0, 6.28), rng.uniform(0.05, 0.5)
            top = np.array([x + np.cos(w) * lean * 2, y, z + np.sin(w) * lean * 2])
            foot = np.array([x * 0.8, 0.3, z * 0.8])
            beam(s, foot, top, 0.035, *steel, (3, 5, 8)[d])
            t = lp.Soup()
            n = (8, 12, 16)[d]
            lp.lathe(t, (0, 0), [(0.98, 0), (0.85, 0.20), (0.5, 0.38), (0.0, 0.46)], *steel, n)
            s.extend(t, top - np.array([0, 0.45, 0]))
            if d:
                for a in np.linspace(0, 2 * np.pi, 8, False):
                    beam(s, top - np.array([0, 0.9, 0]), top + np.array([np.cos(a) * 0.95, -0.45, np.sin(a) * 0.95]), 0.012, *steel, 3)
    return m.each(f).done()


def loft(s, path, col, mat, n, wide=None, steps_=3):
    """A smooth limb: a tube along points with a radius at each; wide: sideways stretch and its direction"""
    q = np.asarray(path, float)
    k = len(q)
    w = np.linspace(0, k - 1, (k - 1) * steps_ + 1)
    i = np.clip(w.astype(int), 0, k - 2)
    f = (w - i)[:, None]
    g = lambda j: q[np.clip(j, 0, k - 1)]
    c = 0.5 * (2 * g(i) + (g(i + 1) - g(i - 1)) * f + (2 * g(i - 1) - 5 * g(i) + 4 * g(i + 1) - g(i + 2)) * f ** 2 + (3 * g(i) - g(i - 1) - 3 * g(i + 1) + g(i + 2)) * f ** 3)
    x, r = c[:, :3], np.maximum(c[:, 3], 0.004)
    d = np.gradient(x, axis=0)
    d /= np.maximum(np.linalg.norm(d, axis=1, keepdims=True), 1e-9)
    side = np.array([0, 0, 1.0]) if wide is None else np.asarray(wide[1], float)
    a = side - d * (d @ side)[:, None]
    a /= np.maximum(np.linalg.norm(a, axis=1, keepdims=True), 1e-9)
    b = np.cross(d, a)
    o = np.linspace(0, 2 * np.pi, n + 1)
    e = 1.0 if wide is None else wide[0]
    N = a[:, None] * np.cos(o)[None, :, None] + b[:, None] * np.sin(o)[None, :, None]
    P = x[:, None] + (a[:, None] * e * np.cos(o)[None, :, None] + b[:, None] * np.sin(o)[None, :, None]) * r[:, None, None]
    A, B, C, D = P[:-1, :-1], P[1:, :-1], P[1:, 1:], P[:-1, 1:]
    NA, NB, NC, ND = N[:-1, :-1], N[1:, :-1], N[1:, 1:], N[:-1, 1:]
    T = np.concatenate([np.stack([A, D, C], 2).reshape(-1, 3, 3), np.stack([A, C, B], 2).reshape(-1, 3, 3)])
    M_ = np.concatenate([np.stack([NA, ND, NC], 2).reshape(-1, 3, 3), np.stack([NA, NC, NB], 2).reshape(-1, 3, 3)])
    f = np.cross(T[:, 1] - T[:, 0], T[:, 2] - T[:, 0])
    if np.einsum('ij,ij->i', f, M_.mean(1)).sum() < 0:
        T, M_ = T[:, ::-1], M_[:, ::-1]
    s.add(T, col, mat, M_)
    for h, m in ((0, 1), (-1, -1)):  # closed at both ends
        s.add(np.stack([np.repeat(x[h][None], n, 0), P[h][:-1], P[h][1:]], 1)[:, ::m], col, mat)


def rider(name, at, turn):
    """Alexander on Bucephalus, who stands on his hind legs"""
    m = Model(name, at, shapely.Point(0, 0).buffer(5, 4), percentile=60, lift=0.1)
    u = np.array([np.cos(turn), np.sin(turn)])
    v = np.array([-u[1], u[0]])

    def f(s, d):
        o = np.zeros(2)
        lm.steps(s, o, u, v, 3.6, 2.4, 3, -1.5, 0.5, MARBLE, 'marble')
        lp.part(s, rect(o, u, v, -2.6, 2.6, -1.3, 1.3), 0.5, 5.2, (MARBLE, 'marble'), (MARBLE, 'marble'), bottom=False)
        b = ((74, 84, 68), 'bronze')
        n = (7, 12, 20)[d]
        P = lambda x, h, z: np.array([u[0] * x + v[0] * z, 5.2 + h, u[1] * x + v[1] * z])

        def tube(path, wide=1.0):
            loft(s, [(*P(x, h, z), r) for x, h, z, r in path], *b, n, (wide, (v[0], 0, v[1])), (1, 2, 4)[d])
        tube([(-1.62, 1.75, 0, 0.10), (-1.55, 1.85, 0, 0.42), (-1.15, 2.0, 0, 0.62), (-0.55, 2.35, 0, 0.60), (0.1, 2.85, 0, 0.60), (0.7, 3.35, 0, 0.66), (1.05, 3.7, 0, 0.58), (1.2, 3.95, 0, 0.30)], 0.86)  # the body
        tube([(0.72, 3.45, 0, 0.55), (1.0, 3.95, 0, 0.52), (1.22, 4.5, 0, 0.38), (1.48, 4.98, 0, 0.29), (1.75, 5.22, 0, 0.24), (1.95, 5.2, 0, 0.10)], 0.62)  # the neck
        tube([(1.55, 5.2, 0, 0.12), (1.72, 5.18, 0, 0.27), (1.98, 4.98, 0, 0.26), (2.22, 4.66, 0, 0.165), (2.38, 4.42, 0, 0.145), (2.46, 4.28, 0, 0.12), (2.48, 4.22, 0, 0.03)], 0.70)  # the head
        tube([(0.75, 4.25, 0, 0.16), (0.98, 4.75, 0, 0.17), (1.25, 5.15, 0, 0.15), (1.55, 5.45, 0, 0.10), (1.75, 5.48, 0, 0.03)], 0.45)  # mane
        for z in (-0.12, 0.12):
            tube([(1.62, 5.34, z, 0.06), (1.66, 5.50, z, 0.06), (1.72, 5.66, z, 0.012)])  # ears
        for z, q in ((-0.36, 0.0), (0.36, 0.25)):
            tube([(-1.1, 2.1, z * 0.8, 0.46), (-0.85, 1.55, z, 0.36), (-0.72, 1.15, z, 0.21), (-1.0, 0.85, z, 0.13), (-1.28, 0.62, z, 0.115), (-1.24, 0.34, z, 0.085), (-1.18, 0.14, z, 0.10), (-1.12, 0.0, z, 0.15)])
            tube([(0.95, 3.35, z * 0.75, 0.34), (1.3, 3.05, z, 0.25), (1.75 + q, 3.05 + q, z, 0.15), (1.98 + q, 3.0 + q, z, 0.125), (1.95 + q, 2.65 + q, z, 0.085), (1.86 + q, 2.35 + q, z, 0.09), (1.74 + q, 2.2 + q, z, 0.13), (1.66 + q, 2.14 + q, z, 0.06)])
        tube([(-1.5, 2.15, 0, 0.14), (-1.85, 2.1, 0, 0.17), (-2.1, 1.6, 0, 0.21), (-2.15, 0.95, 0, 0.17), (-2.3, 0.45, 0, 0.03)], 0.7)  # tail
        # the king
        tube([(-0.02, 3.2, 0, 0.27), (-0.05, 3.55, 0, 0.26), (-0.03, 3.95, 0, 0.22), (0.02, 4.3, 0, 0.27), (0.05, 4.52, 0, 0.22), (0.06, 4.64, 0, 0.09), (0.07, 4.74, 0, 0.085)], 1.25)
        tube([(0.06, 4.68, 0, 0.05), (0.09, 4.76, 0, 0.13), (0.09, 4.90, 0, 0.16), (0.06, 5.02, 0, 0.13), (0.04, 5.08, 0, 0.03)], 0.86)
        tube([(-0.1, 4.5, 0, 0.22), (-0.45, 4.1, 0, 0.26), (-0.95, 3.6, 0, 0.26), (-1.35, 3.35, 0, 0.14), (-1.5, 3.3, 0, 0.02)], 1.5)  # cloak
        for z in (-1, 1):
            tube([(0.0, 3.4, 0.22 * z, 0.19), (0.42, 3.2, 0.62 * z, 0.17), (0.62, 2.85, 0.72 * z, 0.12), (0.45, 2.4, 0.72 * z, 0.115), (0.36, 2.05, 0.72 * z, 0.07), (0.48, 1.93, 0.72 * z, 0.06), (0.66, 1.9, 0.72 * z, 0.03)])
        tube([(0.03, 4.45, 0.27, 0.10), (-0.12, 4.15, 0.48, 0.085), (0.18, 3.95, 0.58, 0.07), (0.42, 4.05, 0.60, 0.06)])
        tube([(0.38, 4.02, 0.60, 0.05), (0.8, 4.5, 0.66, 0.035), (1.1, 4.85, 0.70, 0.01)])  # sword
        tube([(0.03, 4.45, -0.27, 0.10), (0.2, 4.1, -0.42, 0.085), (0.62, 4.12, -0.28, 0.06), (0.75, 4.15, -0.2, 0.05)])
    return m.each(f).done()


# temples and halls by their number in OpenStreetMap: columns along, across, height of a column, order, how many stand, beams, more
TEMPLES = {
    145690079: ('Ναός του Απόλλωνα, Δελφοί', 15, 6, 10.6, 'doric', 6, 0, {}), 146770889: ('Ναός του Δία, Ολυμπία', 13, 6, 10.4, 'doric', 1, 0, dict(stumps=0.8)),
    146770886: ('Ναός της Ήρας, Ολυμπία', 16, 6, 5.2, 'doric', 4, 0, dict(stumps=0.9)), 273253076: ('Ναός της Αφαίας', 12, 6, 5.3, 'doric', 25, 2, dict(cella=True)),
    359637650: ('Ναός της Λινδίας Αθηνάς', 4, 4, 5.6, 'doric', 9, 1, dict(cella=True)), 359637656: ('Στοά της Λίνδου', 20, 5, 5.0, 'doric', 20, 1, dict(r=0.38)),
    625281334: ('Ναός του Νεμείου Δία', 12, 6, 10.3, 'doric', 9, 1, dict(r=0.8)), 146857050: ('Ναός του Απόλλωνα, Κόρινθος', 15, 6, 7.2, 'doric', 7, 1, dict(r=0.85)),
    219435834: ('Ναός του Επικούριου Απόλλωνα', 15, 6, 6.0, 'doric', 38, 2, dict(cella=True, col=LIME)), 37451044: ('Ηραίο της Σάμου', 16, 8, 11.0, 'ionic', 1, 0, dict(r=0.9, stumps=0.25)),
    267535564: ('Ασκληπιείο της Κω', 9, 6, 6.2, 'corinthian', 7, 1, {}), 542266922: ('Ναός των Δηλίων', 13, 6, 5.2, 'doric', 2, 0, {}), 560377161: ('Ναός των Αθηναίων', 6, 4, 4.6, 'doric', 3, 0, {}),
    280618740: ('Ασκληπιείο της Μεσσήνης', 23, 21, 4.6, 'corinthian', 26, 1, dict(stumps=0.7)), 146770913: ('Παλαίστρα της Ολυμπίας', 19, 19, 3.9, 'doric', 32, 0, dict(stumps=0.6)),
    566369760: ('Αγορά των Κομπεταλιαστών', 8, 8, 4.0, 'doric', 3, 0, {}), 561061261: ('Δήλος', 6, 6, 4, 'ionic', 4, 0, {}), 17444486: ('Παλαίστρα της Μεσσήνης', 15, 15, 4.0, 'doric', 24, 1, {}),
    566369770: ('Οικία της Κλεοπάτρας', 5, 5, 3.6, 'doric', 6, 0, {}), 565495277: ('Οικία του Διονύσου', 5, 5, 4.2, 'ionic', 10, 1, {}), 560777567: ('Αγορά των Ιταλών', 24, 18, 4.0, 'doric', 8, 0, dict(stumps=0.5)),
}
# where the map has the outline of the whole place: middle of the building, its length and width, degrees
SIZES = {273253076: (37.75430, 23.53330, 28.8, 13.8, 158), 280618740: (37.17530, 21.92030, 72, 67, 20), 565495277: (None, None, 13, 12, 75)}
THEATRES = {145690058: 30, 88492221: 48, 304159534: 44, 3729712: 20, 509623937: 24, 134633427: 20, 43336818: 22, 520361112: 16, 496489131: 20, 158227269: 20, 384671012: 24, 146857046: 20, 249176646: 20, 232879260: 18, 249176655: 14,
            150017976: 14, 280618749: 14}
AQUEDUCTS = {207327061: ('Καμάρες της Καβάλας', 24.0, 3.2, 8.5), 752856400: ('Υδραγωγείο του Χορτιάτη', None, 2.6, 6.5), 372451734: ('Ρωμαϊκό υδραγωγείο της Μόριας', None, 2.6, 8.0), 402106626: ('Υδραγωγείο', None, 1.8, 5.5),
             351248393: ('Καμάρες της Πύλου', None, 1.8, 5.0), 1082690877: ('Υδραγωγείο', None, 1.8, 5.5), 1086527473: ('Υδραγωγείο', None, 1.8, 5.5), 1082690878: ('Υδραγωγείο', None, 1.8, 5.5), 627395904: ('Ρωμαϊκό υδραγωγείο της Πάτρας', None, 2.0, 5.5)}
CALLED = re.compile('Φρεάτιο|[Σσ]πηλ|[Cc]ave|Πηγάδ|[Νν]εκροτ|[Νν]εκρόπ|[Oο]δός|Λεωφόρ')


def downhill(S, c, r=45.0):
    gx = float(S.height(c[0] + r, c[1]) - S.height(c[0] - r, c[1]))
    gz = float(S.height(c[0], c[1] + r) - S.height(c[0], c[1] - r))
    return float(np.degrees(np.arctan2(-gx, gz)))  # degrees from north


def head_of(raw, count):
    """The places of landmarks.bin: name, all bytes before the blocks, the blocks, the outlines in the world"""
    p, out = 0, []
    for _ in range(count):
        a = p
        n = raw[p]
        name = raw[p + 1:p + 1 + n].decode(errors='ignore')
        p += 1 + n
        x, z, y = struct.unpack_from('<ddf', raw, p)
        p += 48
        k = raw[p]
        p += 1
        rings = []
        for _ in range(k):
            c, = struct.unpack_from('<H', raw, p + 9)
            if raw[p] & 1 and c > 2:
                rings.append(np.frombuffer(raw, np.float32, 2 * c, p + 11).reshape(-1, 2).astype(float) + [x, z])
            p += 11 + 8 * c
        out.append((name, raw[a:p], struct.unpack_from('<12I', raw, p), (x, z), rings))
        p += 48
    return out


def append(models, path):
    b = open(path, 'rb').read()
    _, _, count, packed, size = struct.unpack('<5I', b[:20])
    z = zstandard.ZstdDecompressor()
    old = [q for q in head_of(z.decompress(b[20:20 + packed], max_output_size=size), count) if not q[0].startswith('.')]
    end = max(q[2][i] + q[2][i + 1] for q in old for i in (0, 3, 6, 9))
    body = b[20 + packed:20 + packed + end]
    for m in models:
        m['name'] = '.' + m['name']
    new = path + '.new'
    bl.write(models, new)
    c = open(new, 'rb').read()
    _, _, n2, p2, s2 = struct.unpack('<5I', c[:20])
    more = head_of(z.decompress(c[20:20 + p2], max_output_size=s2), n2)
    head = b''.join(q[1] + struct.pack('<12I', *q[2]) for q in old)
    head += b''.join(q[1] + struct.pack('<12I', *[v + (end if i % 3 == 0 else 0) for i, v in enumerate(q[2])]) for q in more)
    h = zstandard.ZstdCompressor(level=19).compress(head)
    with open(new, 'wb') as f:
        f.write(b'GCLM' + struct.pack('<IIII', 1, len(old) + len(more), len(h), len(head)) + h + body + c[20 + p2:])
    os.replace(new, path)
    return len(old), len(more), os.path.getsize(path)


def built(n):
    S, jobs = WORK
    kind, f, a, k = jobs[n]
    try:
        m = f(*a, **k)
        if not m or not len(m['lods'][0][0]) or not len(m['lods'][2][0]):
            return None
        if m.get('y', 0) is None:
            m.pop('y')
        m = dict(bl.finished(S, m), sort=kind)
        if kind == 'theatres':  # cut into the hill below its seats only: the hill reaches their back
            r = m['rings'][0]
            small = shapely.Polygon(r[3]).buffer(-6)
            m['rings'] = [(1, *r[1:])] + [(2, r[1], 5.0, np.asarray(g.exterior.coords)[:-1]) for g in shapely.get_parts(small) if g.geom_type == 'Polygon' and not g.is_empty]
        return dict(m, x=float(m['x']), z=float(m['z']), y=float(m['y']))
    except Exception as e:
        print('  not built:', f.__name__, next((v for v in a if isinstance(v, str)), ''), repr(e)[:140])


def main(folder, pictures=None):
    S = Ground(folder)
    H = []
    for f in ('areas', 'barrier', 'bld', 'points'):
        for a in pickle.load(open(os.path.join(folder, 'osm', f + '.pkl'), 'rb')):
            t = a[2]
            if t.get('historic') or t.get('man_made') == 'lighthouse' or t.get('castle_type') or a[1] in TEMPLES or a[1] in THEATRES or a[1] in AQUEDUCTS:
                H.append((f, a[1], t, S.xz(shapely.from_wkb(a[3]))))
    print(len(H), 'things of history')
    C = np.array([np.asarray(h[3].centroid.coords)[0] for h in H])
    S.roads(C)
    b = open(bl.OUT, 'rb').read()
    w = struct.unpack('<5I', b[:20])
    old = [q for q in head_of(zstandard.ZstdDecompressor().decompress(b[20:20 + w[3]], max_output_size=w[4]), w[2]) if not q[0].startswith('.')]
    there = [shapely.Polygon(r).buffer(0) for q in old for r in q[4]]
    there_tree = shapely.STRtree(there)
    from scipy.spatial import cKDTree
    houses = cKDTree(np.load(os.path.join(folder, 'bld_a.npz'))['cen'])
    jobs, taken, count, seen = [], [], collections.Counter(), set()
    (ax, az) = S.c.fwd(23.7262, 37.9715)

    def known(g, part=0.15):
        i = there_tree.query(g, predicate='intersects')
        return len(i) and sum(there[k].intersection(g).area for k in i) > part * max(g.area, 1)

    def near(c, r):
        return any(np.hypot(c[0] - q[0], c[1] - q[1]) < r + q[2] for q in taken)

    def add(kind, r, f, /, *a, **k):
        at = next(v for v in a if isinstance(v, tuple) and len(v) == 2)
        jobs.append((kind, f, a, k))
        taken.append((at[0], at[1], r))

    def local(g):
        c = np.asarray(g.centroid.coords)[0]
        at = (round(float(c[0])), round(float(c[1])))
        return shapely.transform(g, lambda p: p - np.array(at)), at

    def ll(lat, lon):
        x, z = S.c.fwd(lon, lat)
        return round(float(x)), round(float(z))

    # the famous ones
    for f, i, t, g in H:
        if i in TEMPLES and i not in seen:
            seen.add(i)
            name, na, nb, hc, order, stand, beams, more = TEMPLES[i]
            q, at = local(g)
            if i in SIZES:
                la, lo, x, z, turn = SIZES[i]
                at = ll(la, lo) if la else at
                q = shapely.affinity.rotate(shapely.box(-x / 2, -z / 2, x / 2, z / 2), turn, origin=(0, 0))
            add('temples', 15, ruin, name, q, at, na, nb, hc, order, stand, beams, **more)
        elif i in THEATRES and i not in seen:
            seen.add(i)
            q, at = local(g)
            q = q.buffer(0)
            add('theatres', 25, lm.theatre, q, at, t.get('name') or 'Αρχαίο θέατρο', rows=THEATRES[i], turn=downhill(S, at), col=HONEY)
        elif i in AQUEDUCTS and i not in seen:
            seen.add(i)
            q, at = local(g)
            name, high, wide, bay = AQUEDUCTS[i]
            c, u, hu, hv = lp.box_of(q)
            if hv > hu:
                u, hu, hv = np.array([-u[1], u[0]]), hv, hu
            v = np.array([-u[1], u[0]])
            pts = []
            for x in np.linspace(-hu + 0.5, hu - 0.5, max(3, int(hu / 5))):
                cut = q.intersection(shapely.LineString([c + u * x - v * 500, c + u * x + v * 500]))
                if not cut.is_empty:
                    pts.append(np.asarray(cut.centroid.coords)[0])
            line = shapely.LineString(pts)
            e = S.height(np.array(pts)[:, 0] + at[0], np.array(pts)[:, 1] + at[1])
            top = float(e.min()) + high if high else float(np.percentile(e, 80)) + 9
            add('aqueducts', 20, arcade, S, name, line, at, wide, top, bay, house=True)
    lions = np.array([ll(h[3], 0) if False else np.asarray(h[3].centroid.coords)[0] for h in H if h[2].get('name') == 'Λέοντες των Ναξίων'])
    if len(lions):
        at = tuple(np.rint(lions.mean(0)).astype(int))
        add('famous', 8, delos_lions, at, lions - np.array(at))
    add('famous', 12, tholos, 'Θόλος των Δελφών', ll(38.48035, 22.50800), 6.2, 20, 5.9, 'doric', 4)
    add('famous', 12, tholos, 'Φιλιππείο', ll(37.63879, 21.62914), 6.4, 18, 5.2, 'ionic', 4)
    add('famous', 10, tholos, 'Ναός του Πυθίου Απόλλωνα, Ρόδος', ll(36.44010, 28.21080), 9.0, 18, 7.5, 'doric', 4)
    q = shapely.box(-20, -7, 20, 7)
    add('famous', 15, ruin, 'Ιερό των Μεγάλων Θεών', shapely.affinity.rotate(q, 55), ll(40.50010, 25.53010), 12, 6, 6.2, 'doric', 5, 2, seed=4)
    add('famous', 10, ruin, 'Ναός της Δήμητρας, Νάξος', shapely.box(-6.6, -6.3, 6.6, 6.3), ll(37.02870, 25.43130), 5, 5, 4.6, 'ionic', 5, 2, seed=15, cella=True, r=0.3)
    for f, i, t, g in H:
        if i == 145690064:
            q, at = local(g)
            add('famous', 6, small_temple, 'Θησαυρός των Αθηναίων', q, at, 4.4)
    add('famous', 10, portara, ll(37.11030, 25.37232), 0.75)
    add('famous', 12, leonidas, ll(38.79667, 22.53645), 0.55)
    add('famous', 10, big_lion, 'Λέων της Αμφίπολης', ll(40.80301, 23.84256), 5.3, 5.5, 2.2)
    add('famous', 8, big_lion, 'Λέων της Χαιρώνειας', ll(38.49280, 22.84870), 4.0, 3.2, 1.6)
    add('famous', 9, rider, 'Μέγας Αλέξανδρος', ll(40.62440, 22.94975), 2.4)
    add('famous', 8, umbrellas, ll(40.62189, 22.95144))
    add('famous', 10, lion_gate, ll(37.73084, 22.75630), 2.6)
    add('famous', 12, knossos, ll(35.29834, 25.16322), 0.25)
    add('famous', 30, mound, 'Τύμβος του Μαραθώνα', ll(38.11776, 23.97825), 25, 10)
    add('famous', 40, mound, 'Τάφοι της Βεργίνας', ll(40.48665, 22.31960), 42, 11)
    add('wrecks', 30, wreck, 'Ναυάγιο της Ζακύνθου', ll(37.85955, 20.62465), 48, 1.9, 0.16, y=0.9)
    for f, i, t, g in H:
        if t.get('historic') == 'wreck' and i not in seen:
            c = np.asarray(g.centroid.coords)[0]
            far = S.sea(*c)
            if far < -160 or far > 40 or near(c, 40):
                continue
            L, turn = 26.0, 0.6 + i % 5
            if g.area > 60:
                _, u, hu, hv = lp.box_of(g)
                u = u if hu > hv else np.array([-u[1], u[0]])
                L, turn = float(np.clip(2 * max(hu, hv), 14, 110)), float(np.arctan2(u[1], u[0]))
            add('wrecks', L / 2, wreck, t.get('name') or 'Ναυάγιο', (round(c[0]), round(c[1])), L, turn, 0.10 + 0.05 * (i % 4), y=max(0.0, float(S.height(*c))))

    # castles, walls, ruins that have an outline
    for f, i, t, g in H:
        h, name = t.get('historic', ''), t.get('name', '')
        if i in seen or f == 'points' or g.is_empty or CALLED.search(name) or t.get('man_made') == 'lighthouse':
            continue
        c = np.asarray(g.centroid.coords)[0]
        if np.hypot(c[0] - ax, c[1] - az) < 420:
            continue
        poly = 'olygon' in g.geom_type
        strong = h in ('castle', 'citywalls', 'fort', 'castle_wall', 'fortification', 'bastion') or t.get('castle_type') in ('fortress', 'defensive', 'castrum', 'castle', 'citadel', 'fortification')
        old_ = h in ('ruins', 'archaeological_site') or t.get('ruins') in ('yes', 'castle')
        if t.get('castle_type') in ('palace', 'stately', 'manor') or h == 'castle' and re.search('Παλάτι|Έπαυλη|Βίλα|Villa|Αχίλλει', name):
            continue
        if f == 'bld' and (known(g) or near(c, 4)) or f != 'bld' and re.search('Λευκός Πύργος|Κάστρο Μύρινας|Ακρόπολη$', name) and known(g, 0.5):
            continue
        q, at = local(g)
        house = f == 'bld'
        if strong:
            weak = t.get('ruins') == 'yes' or 'ruins' in t or (i % 3 == 0 and h == 'castle' and not house)
            if poly and g.area < 260:
                for p in shapely.get_parts(q):
                    _, u, hu, hv = lp.box_of(p)
                    if min(hu, hv) > 1.4 and not S.blocked(c[0], c[1], 2):
                        add('towers', max(hu, hv), tower, name or 'Πύργος', at, 2 * hu, 2 * hv, float(np.clip(6 + min(hu, hv), 7, 14)), float(np.arctan2(u[1], u[0])), i, p)
                        break
                continue
            if poly and g.area > 700000:
                continue
            line = shapely.unary_union([r for p in shapely.get_parts(q) for r in [p.exterior]]) if poly else q
            line = S.free(line, at)
            if line.length < 8:
                continue
            alone = max(shapely.get_parts(q), key=lambda p: p.area) if house else None
            big = poly and g.area > 3000
            add('castles and walls', 10, castle, S, name or 'Τείχη', line, at, (8.5 if big else 6.5) * (0.6 if weak else 1), 2.0 if big else 1.5, weak, towers=True, seed=i % 9973, alone=alone)
        elif old_:
            if poly and not 12 < g.area < 4500 or house and h not in ('ruins', 'archaeological_site') or house and not name and h != 'archaeological_site':
                continue
            if not house and poly and known(g, 0.02):
                continue
            line = shapely.unary_union([r for p in shapely.get_parts(q) for r in [p.exterior, *p.interiors]]) if poly else q
            line = S.free(line, at)
            if line.length < 6 or line.length > 1500:
                continue
            add('foundations', 2, low_walls, S, name or 'Ερείπια', line, at, i % 9973, max(shapely.get_parts(q), key=lambda p: p.area) if house else None)
        elif h == 'aqueduct' and not poly and g.length > 20:
            line = S.free(q, at)
            line = max((k for k in shapely.get_parts(line) if k.geom_type == 'LineString'), key=lambda k: k.length, default=None)
            if line is not None and 20 < line.length < 1200:
                add('aqueducts', 5, arcade, S, name or 'Υδραγωγείο', line, at, 1.8)
    # lighthouses
    for f, i, t, g in sorted((h for h in H if h[2].get('man_made') == 'lighthouse'), key=lambda h: h[0] == 'points'):
        c = np.asarray(g.centroid.coords)[0]
        if near(c, 25) or S.blocked(c[0], c[1], 3.5) or known(shapely.Point(c).buffer(3)):
            continue
        v = ' '.join(str(k) for k in t.values())
        hi = lp.number(t.get('height')) or lp.number(t.get('seamark:light:height')) * 0
        big = f != 'points' or hi >= 8 or 'light_major' in v or 'wikidata' in t or bool(re.search('Φάρος', t.get('name', '')))
        sea = S.sea(*c) < 2.5
        col = (186, 40, 34) if 'red' in v else (34, 120, 72) if 'green' in v else WHITE
        if sea and big and f == 'points':
            big = False
        add('lighthouses', 8, lighthouse, t.get('name') or 'Φάρος', (round(c[0]), round(c[1])), float(np.clip(hi or (13 if big else 6.5), 5, 52)), big, sea, col, y=max(1.4, float(S.height(*c))) if sea else None)
    # points
    for f, i, t, g in H:
        if f != 'points' or i in seen:
            continue
        h, name = t.get('historic', ''), t.get('name', '')
        c = np.asarray(g.centroid.coords)[0]
        if CALLED.search(name) or S.sea(*c) < 6 or np.hypot(c[0] - ax, c[1] - az) < 420 or known(shapely.Point(c).buffer(4), 0.01):
            continue
        at = (round(float(c[0])), round(float(c[1])))
        n8, n16 = len(houses.query_ball_point(c, 7)), len(houses.query_ball_point(c, 17))
        if h in ('castle', 'tower', 'fort') or t.get('castle_type'):
            if t.get('castle_type') in ('palace', 'stately', 'manor') or near(c, 45) or n8 > 1 or S.blocked(c[0], c[1], 8):
                continue
            a = (5.2, 6.0, 7.0)[i % 3]
            single = t.get('castle_type') in ('tower', 'towerhouse') or h == 'tower' or 'ύργος' in name or n16 > 1
            add('towers', 8, tower, name or 'Πύργος', at, a, a * (1, 0.85)[i % 2], (9.5, 11.5, 13.5)[i // 3 % 3], (0.0, 0.5, 1.1)[i % 3], i % 2)
            if not single:
                w = np.linspace(0, 2 * np.pi, 9)
                r = 19 + 4 * np.sin(w * 2 + i % 7) + 3 * np.cos(w * 3 + i % 5)
                r[-1] = r[0]
                line = S.free(shapely.LineString(np.c_[np.cos(w) * r, np.sin(w) * r]), at)
                add('castles and walls', 16, castle, S, name or 'Κάστρο', line, at, 4.6, 1.4, True, towers=False, seed=i % 9973)
        elif h in ('archaeological_site', 'ruins'):
            if near(c, 22) or n16 or S.blocked(c[0], c[1], 11):
                continue
            add('old stones', 9, old_stones, name or 'Ερείπια', at, i)
        elif h in ('memorial', 'monument'):
            k = t.get('memorial', '')
            if k in ('plaque', 'stolperstein', 'stone', 'cannon', 'sculpture', 'bench', 'tree') or near(c, 3) or n8 or S.blocked(c[0], c[1], 1.7):
                continue
            kind = 1 if k == 'statue' or re.search('[ΆΑ]γαλμα|Ανδριάντας', name) else 2 if k == 'bust' or 'ροτομή' in name else 0
            add('monuments', 2, stele, name or 'Μνημείο', at, kind)
    global WORK
    WORK = S, jobs
    print(len(jobs), 'to build')
    import multiprocessing
    with multiprocessing.get_context('fork').Pool(4) as pool:
        out = [m for m in pool.imap(built, range(len(jobs)), 8) if m]
    for m in out:
        count[m.pop('sort')] += 1
    print(dict(count))
    for m in out:
        m['rings'] = [r for r in m['rings'] if 2 < len(r[3]) < 4000]
    if pictures:
        for m in out:
            for k in sys.argv[3:]:
                if k in m['name']:
                    print(m['name'], [len(l[0]) for l in m['lods']], m['x'], m['z'], m['y'])
        return
    pickle.dump([(m['name'], m['x'], m['z'], m['y'], len(m['lods'][2][0])) for m in out], open(os.environ.get('LIST', '/dev/null'), 'wb'))
    print(append(out, bl.OUT), 'triangles', [sum(len(m['lods'][k][0]) for m in out) for k in range(3)])


import shapely.affinity  # noqa: E402

if __name__ == '__main__':
    main(*sys.argv[1:3])
