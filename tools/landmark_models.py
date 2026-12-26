"""Sights that nobody has mapped in 3D, built from their real outline and from what photographs and surveys show: windmills, fountains, piers, temples, theatres, stadiums ...
Every function gives a model for tools/build_landmarks.py: name, x, z, three grades of triangles, the outline of its ground."""
import numpy as np
import shapely

import landmark_parts as lp
from landmark_parts import Soup

MARBLE, HONEY, LIME, WHITE = (236, 230, 216), (226, 204, 168), (206, 188, 154), (250, 249, 246)
WOOD, BLUE, RED, IRON = (112, 80, 52), (30, 78, 150), (168, 52, 40), (60, 62, 64)


class Model:
    def __init__(self, name, at, outline=None, **more):
        self.s = [Soup(), Soup(), Soup()]
        self.name, self.at, self.outline, self.more = name, (round(at[0]), round(at[1])), outline, more

    def each(self, f):
        for k, s in enumerate(self.s):
            f(s, 2 - k)
        return self

    def done(self):
        o = self.outline
        d = dict(name=self.name, x=self.at[0], z=self.at[1], lods=[s.arrays() for s in self.s], outline=o, parts=99, P=[])
        d.update(self.more)
        return d


def box(s, c, size, col, m, turn=0.0, skip_bottom=False):
    """middle of the foot, whole size; turn: radians around the upright axis"""
    x, y, z = size[0] / 2, size[1], size[2] / 2
    a, b = np.cos(turn), np.sin(turn)
    p = lambda i, h, j: (c[0] + i * x * a - j * z * b, c[1] + h, c[2] + i * x * b + j * z * a)
    for q in ((-1, 1), (1, 1), (1, -1), (-1, -1)):
        pass
    r = [(-1, 1), (1, 1), (1, -1), (-1, -1)]
    for k in range(4):
        (i, j), (u, v) = r[k], r[(k + 1) % 4]
        s.quad(p(i, 0, j), p(u, 0, v), p(u, y, v), p(i, y, j), col, m)
    s.quad(p(-1, y, 1), p(1, y, 1), p(1, y, -1), p(-1, y, -1), col, m)
    if not skip_bottom:
        s.quad(p(-1, 0, -1), p(1, 0, -1), p(1, 0, 1), p(-1, 0, 1), col, m)


def beam(s, a, b, r, col, m, sides=6):
    """A straight pole from a to b"""
    a, b = np.asarray(a, float), np.asarray(b, float)
    d = b - a
    l = np.linalg.norm(d)
    d = d / max(l, 1e-9)
    x = np.cross(d, [0, 1, 0] if abs(d[1]) < 0.9 else [1, 0, 0])
    x /= np.linalg.norm(x)
    y = np.cross(d, x)
    w = np.linspace(0, 2 * np.pi, sides + 1)
    o = np.outer(np.cos(w), x) + np.outer(np.sin(w), y)
    j = np.arange(sides)
    A, B = a + o * r, b + o * r
    p = np.concatenate([np.stack([A[j], A[j + 1], B[j + 1]], 1), np.stack([A[j], B[j + 1], B[j]], 1)])
    n = np.concatenate([np.stack([o[j], o[j + 1], o[j + 1]], 1), np.stack([o[j], o[j + 1], o[j]], 1)])
    f = np.cross(p[:, 1] - p[:, 0], p[:, 2] - p[:, 0])
    if np.einsum('ij,ij->i', f, n.mean(1)).sum() < 0:
        p, n = p[:, ::-1], n[:, ::-1]
    s.add(p, col, m, n)


def opening(s, centre, out, w, h, col=BLUE, arch=False, door=False, frame=WHITE, pane=True, deep=0.02):
    """A window or a door on a wall: centre of its lower edge, direction it looks to"""
    c, o = np.asarray(centre, float), np.asarray(out, float) / np.linalg.norm(out)
    r = np.cross([0, 1, 0], o)
    at = lambda x, y, d: c + r * x + np.array([0, y, 0]) + o * d
    q = lambda x0, y0, x1, y1, d, cc, m, w_=None: s.quad(at(x0, y0, d), at(x1, y0, d), at(x1, y1, d), at(x0, y1, d), cc, m, w=w_)
    q(-w / 2, 0, w / 2, h, deep, col, 'wood' if door or not pane else 'glass', [(0, 0), (1, 0), (1, 1), (0, 1)])
    t = 0.07
    for x0, y0, x1, y1 in ((-w / 2 - t, 0, -w / 2, h + t), (w / 2, 0, w / 2 + t, h + t), (-w / 2, h, w / 2, h + t)):
        q(x0, y0, x1, y1, deep + 0.03, frame, 'wood')
    if pane and not door:
        q(-w / 2 - 0.02, -0.06, w / 2 + 0.02, 0, deep + 0.05, frame, 'marble')


# ---------------------------------------------------------------- windmills
def windmill(at, d, region, ruined, facing=300.0, seed=0):
    """Island windmill: a round tower, a roof of reeds, a wheel of twelve wooden arms held by wires"""
    seed = seed % 4  # few different ones: their triangles are stored once
    rng = np.random.default_rng(seed)
    d = float([5.6, 6.4, 7.2][int(np.argmin(np.abs(np.array([5.6, 6.4, 7.2]) - d)))])
    region = 2 if region in (2, 3) and not ruined else 0
    r0, h = d / 2, d * (1.02 if not ruined else rng.uniform(0.62, 0.92))
    r1 = r0 * 0.88
    white = region in (2, 3) and not ruined
    m = Model('Ανεμόμυλος', at, shapely.Point(0, 0).buffer(r0 + 1.3, 6), percentile=70, lift=0.35)
    wall = (WHITE, 'white') if white else ((206, 192, 164), 'rubble')

    def f(s, g):
        seg = (12, 20, 36)[g]
        if ruined:  # an open ring of stones with a broken edge
            w = np.linspace(0, 2 * np.pi, seg + 1)
            top = h * (0.86 + 0.14 * np.sin(w * 2 + seed) * np.cos(w * 3 + seed * 2))
            top[-1] = top[0]
            ring = lambda r, y: np.stack([np.cos(w) * r, np.broadcast_to(y, w.shape), np.sin(w) * r], -1)
            for ro, sign in ((r0, 1), (r0 - 0.7, -1)):
                A, B = ring(ro, -1.5), ring(ro * 0.95, top)
                j = np.arange(seg)
                n = np.stack([np.cos(w), 0 * w, np.sin(w)], -1) * sign
                p = np.concatenate([np.stack([A[j], B[j], B[j + 1]], 1), np.stack([A[j], B[j + 1], A[j + 1]], 1)])
                k = np.concatenate([np.stack([n[j], n[j], n[j + 1]], 1), np.stack([n[j], n[j + 1], n[j + 1]], 1)])
                s.add(p if sign > 0 else p[:, ::-1], *wall, k if sign > 0 else k[:, ::-1])
            A, B = ring(r0 * 0.95, top), ring((r0 - 0.7) * 0.95, top)
            j = np.arange(seg)
            s.add(np.concatenate([np.stack([A[j], B[j], B[j + 1]], 1), np.stack([A[j], B[j + 1], A[j + 1]], 1)]), *wall)
            opening(s, (0, 0.1, r0 * 0.995), (0, 0, 1), 1.0, 2.0, (34, 30, 26), door=True, frame=LIME)
            return
        base = (WHITE, 'white') if white else (LIME, 'ashlar')
        lp.lathe(s, (0, 0), [(r0 + 1.25, -1.6), (r0 + 1.2, 0.02), (r0 + 0.02, 0.05)], *base, seg)  # round terrace
        lp.lathe(s, (0, 0), [(r0, 0), (r0 * 0.985, h * 0.3), (r0 * 0.93, h * 0.7), (r1, h), (r1 + 0.10, h + 0.02), (r1 + 0.10, h + 0.16), (r1 - 0.1, h + 0.2)], *wall, seg)
        reed = (150, 128, 96)
        lp.lathe(s, (0, 0), [(r1 + 0.42, h + 0.02), (r1 + 0.36, h + 0.20), (r1 * 0.55, h + r1 * 0.62), (0.32, h + r1 * 1.02), (0.0, h + r1 * 1.10)], reed, 'thatch', seg)
        a = np.radians(facing)
        o = np.array([np.sin(a), 0, -np.cos(a)])
        x = np.cross([0, 1, 0], o)
        hub = np.array([0, h + 0.62, 0]) + o * (r1 + 0.95)
        beam(s, hub - o * (r1 + 0.9), hub + o * 1.7, 0.15, WOOD, 'wood', (5, 8, 12)[g])  # the axle
        tip = hub + o * 1.65
        if g:
            lp.drum(s, tuple(hub), 0.30, 0.55, RED, 'wood', 12, axis=o)
        R, n = r0 * 1.32, 12
        ends = [hub + (x * np.cos(t) + np.array([0, 1.0, 0]) * np.sin(t)) * R for t in np.linspace(0, 2 * np.pi, n, False) + 0.13]
        for i, e in enumerate(ends):
            beam(s, hub, e, 0.055 if g else 0.09, WOOD, 'wood', (3, 5, 7)[g])
            if g:
                beam(s, tip, e, 0.011, IRON, 'dark', 3)  # wires from the tip of the axle, and from arm to arm
                beam(s, e, ends[(i + 1) % n], 0.012, IRON, 'dark', 3)
                if g == 2:
                    q = hub + (e - hub) * 0.55
                    beam(s, q, hub + (ends[(i + 1) % n] - hub) * 0.55, 0.008, IRON, 'dark', 3)
        door = -o if abs(o[2]) < 0.9 else x
        paint = [BLUE, (128, 62, 36), (40, 98, 88), (150, 40, 34)][seed % 4]
        opening(s, tuple(door * (r0 * 0.992) + np.array([0, 0.05, 0])), door, 0.95, 1.95, paint, door=True)
        for k, (turn, y) in enumerate(((0.9, 0.42), (-1.1, 0.42), (0.25, 0.74), (2.6, 0.72))):
            c, q = np.cos(turn), np.sin(turn)
            v = np.array([door[0] * c - door[2] * q, 0, door[0] * q + door[2] * c])
            opening(s, tuple(v * (r0 * (1.0 - 0.10 * y) - 0.02) + np.array([0, h * y, 0])), v, 0.55, 0.65, paint, frame=paint)
    return m.each(f).done()


# ---------------------------------------------------------------- fountains and piers
def fountain(poly, tags, at):
    """The basin with its real outline, water, and jets"""
    m = Model(tags.get('name', 'Συντριβάνι'), at, poly, kind=2, percentile=60, lift=0.10)
    c, u, hu, hv = lp.box_of(poly)
    round_ = lp.is_round(poly.exterior)
    high = 0.55 if poly.area > 12 else 0.7

    def f(s, g):
        q = poly if g == 2 else shapely.simplify(poly, 0.15 * (2 - g))
        inner = q.buffer(-0.38, join_style='mitre')
        ring = q.difference(inner) if not inner.is_empty else q
        col, mat = MARBLE, 'marble'
        for r in shapely.get_parts(ring):
            if r.geom_type == 'Polygon':
                lp.part(s, r, -0.8, high, (col, mat), (col, mat), bottom=False)
        for r in shapely.get_parts(inner):
            if r.geom_type == 'Polygon':
                lp.cap(s, r, high - 0.18, (60, 120, 130), 'water')
        if min(hu, hv) > 1.6 and g:
            seg = (0, 8, 16)[g]
            R = min(hv * 0.38, 1.9)
            lp.lathe(s, c, [(R * 0.34, -0.2), (R * 0.26, high), (R * 0.20, high + 0.55), (R * 0.30, high + 0.72), (R, high + 1.02), (R * 1.02, high + 1.10), (R * 0.9, high + 1.10), (R * 0.8, high + 1.04)], col, mat, seg)
            lp.lathe(s, c, [(R * 0.88, high + 1.06), (0.0, high + 1.07)], (60, 120, 130), 'water', seg)
            if R > 1.2:
                lp.lathe(s, c, [(0.22, high + 1.0), (0.14, high + 1.6), (0.18, high + 1.7), (R * 0.45, high + 1.92), (R * 0.46, high + 1.97), (0.0, high + 1.95)], col, mat, seg)
            for t in np.linspace(0, 2 * np.pi, 8, False) if g == 2 else []:  # thin arcs of water
                p0 = np.array([c[0] + np.cos(t) * R, high + 1.05, c[1] + np.sin(t) * R])
                for k in range(4):
                    v = lambda x: p0 + np.array([np.cos(t) * x * 0.7, 0.10 * x - 1.2 * x * x, np.sin(t) * x * 0.7])
                    beam(s, v(k * 0.225), v((k + 1) * 0.225), 0.018, (214, 226, 232), 'water', 3)
    return m.each(f).done()


def pier(poly, at, tags):
    """A quay or a mole: a slab of concrete on the sea with a kerb of stone and bollards"""
    breakwater = tags.get('man_made') == 'breakwater'
    m = Model(tags.get('name', ''), at, None, y=0.0, rings=[], solid_high=4.0)
    top = 1.9 if breakwater else (0.62 if tags.get('surface') == 'wood' or poly.area < 90 else 1.15)
    col, mat = ((172, 160, 140), 'rock') if breakwater else (((142, 112, 80), 'wood') if tags.get('surface') == 'wood' else ((196, 190, 178), 'concrete'))

    def f(s, g):
        q = shapely.simplify(poly, (0.8, 0.4, 0.15)[g])
        if q.is_empty or q.geom_type != 'Polygon':
            return
        if breakwater:
            low = q.buffer(1.6).simplify(0.6)
            for (a, y0), (b, y1) in (((low, -4.0), (q, top - 0.5)),):
                ra = np.asarray(shapely.segmentize(a.exterior, (24, 12, 7)[g]).coords)
                near = np.array([np.asarray(shapely.ops.nearest_points(b.exterior, shapely.Point(v))[0].coords)[0] for v in ra])
                for i in range(len(ra) - 1):
                    A, B, C, D = (*ra[i], ), (*ra[i + 1], ), (*near[i + 1], ), (*near[i], )
                    s.quad((A[0], y0, A[1]), (D[0], y1, D[1]), (C[0], y1, C[1]), (B[0], y0, B[1]), col, 'rock')
            lp.part(s, q, top - 0.6, top, (col, 'rock'), ((190, 184, 172), 'concrete'), bottom=False)
            return
        lp.part(s, q, -5.0, top, (col, mat), (col, mat), bottom=False)
        if g == 2 and mat == 'concrete' and poly.area > 120:
            l = shapely.LineString(q.exterior.coords)
            for t in np.arange(5, l.length, 22):
                p = np.asarray(l.interpolate(t).coords)[0]
                c = np.asarray(shapely.Point(p).buffer(0.01).centroid.coords)[0]
                e = np.asarray(q.representative_point().coords)[0] - c
                c = c + e / max(np.linalg.norm(e), 1e-6) * 0.4
                lp.lathe(s, c, [(0.14, top), (0.12, top + 0.30), (0.20, top + 0.42), (0.0, top + 0.5)], IRON, 'dark', 8)
    return m.each(f).done()


# ---------------------------------------------------------------- ancient Athens
def frame_of(poly, along=None):
    c, u, hu, hv = lp.box_of(poly)
    if along is not None:  # degrees from north of the long side
        a = np.radians(along)
        u = np.array([np.sin(a), -np.cos(a)])
    return c, u, np.array([-u[1], u[0]]), hu, hv


def rect(c, u, v, a0, a1, b0, b1):
    return shapely.Polygon([tuple(c + u * a + v * b) for a, b in ((a0, b0), (a1, b0), (a1, b1), (a0, b1))])


def steps(s, c, u, v, a, b, n, y0, y1, col, m, wide=0.35):
    for k in range(n):
        g = (n - 1 - k) * wide
        lp.part(s, rect(c, u, v, -a - g, a + g, -b - g, b + g), y0 if k == 0 else y0 + (y1 - y0) * k / n, y0 + (y1 - y0) * (k + 1) / n, (col, m), (col, m), bottom=False)


def entablature(s, c, u, v, a, b, y, r, h, col, m, order, detail, frieze=None):
    """Beams on the columns around a rectangle: architrave, frieze, cornice. r: half thickness"""
    out, inn = rect(c, u, v, -a - r, a + r, -b - r, b + r), rect(c, u, v, -a + r, a - r, -b + r, b - r)
    ring = out.difference(inn)
    lp.part(s, ring, y, y + h * 0.42, (col, m), (col, m))
    ring2 = rect(c, u, v, -a - r * 0.96, a + r * 0.96, -b - r * 0.96, b + r * 0.96).difference(inn)
    lp.part(s, ring2, y + h * 0.42, y + h * 0.80, (frieze or col, m), (col, m), bottom=False)
    lp.part(s, rect(c, u, v, -a - r - 0.45, a + r + 0.45, -b - r - 0.45, b + r + 0.45).difference(inn), y + h * 0.80, y + h, (col, m), (col, m))
    if order == 'doric' and detail:
        for half, along, other, w in ((a, u, v, b), (b, v, u, a)):
            n = max(2, int(round(2 * half / 1.35)))
            for i in range(n + 1):
                for side in (-1, 1):
                    p = c + along * (-half + 2 * half * i / n) + other * side * (w + r + 0.03)
                    box(s, (p[0], y + h * 0.42, p[1]), (0.55, h * 0.38, 0.10), col, m, np.arctan2(along[1], along[0]), True)


def temple(s, c, u, v, a, b, na, nb, r, y0, hc, order, col, m, detail, he=None, gable=True, cella=True, roof=None, porch=False):
    """Columns around a rectangle (a, b: half lengths of the axes of the columns), na along, nb across; porch: only at the two ends"""
    he = he or hc * 0.32
    for i in range(na):
        for j in range(nb):
            if 0 < i < na - 1 and (porch or 0 < j < nb - 1):
                continue
            p = c + u * (-a + 2 * a * i / max(na - 1, 1)) + v * (-b + 2 * b * j / max(nb - 1, 1))
            lp.shaft(s, p, r, y0, y0 + hc, col, m, order, detail)
            if order == 'doric' and detail:
                box(s, (p[0], y0 + hc - 0.02, p[1]), (r * 2.45, r * 0.34, r * 2.45), col, m, np.arctan2(u[1], u[0]))
    y = y0 + hc + (r * 0.32 if order == 'doric' else 0)
    entablature(s, c, u, v, a, b, y, r * 0.95, he, col, m, order, detail)
    if cella:
        k = r * 2.4
        q = rect(c, u, v, -a + k * (1.4 if na > 4 else 0.9), a - k * (1.4 if na > 4 else 0.9), -b + (k if not porch else r * 0.2), b - (k if not porch else r * 0.2))
        lp.part(s, q, y0, y0 + hc + he * 0.5, (col, m), (col, m), bottom=False)
        for side in (-1, 1):
            p = c + u * side * (a - k * (1.4 if na > 4 else 0.9))
            opening(s, (p[0], y0, p[1]), (u[0] * side, 0, u[1] * side), min(b * 0.7, 3), hc * 0.7, (30, 28, 26), door=True, frame=col)
    if gable:
        top = rect(c, u, v, -a - r - 0.5, a + r + 0.5, -b - r - 0.5, b + r + 0.5)
        lp.part(s, top, y + he, y + he + (b + r) * 0.27, (col, m), roof or (col, m), 'gabled', (b + r) * 0.27, None, False, bottom=False)


def erechtheion(S, base):
    g, at = S.shape(910010334)
    m = Model('Ερέχθειο', at, shapely.unary_union(g).convex_hull, y=base)
    c, u, v = np.zeros(2), np.array([np.sin(np.radians(86)), -np.cos(np.radians(86))]), None  # its long axis runs a little north of east
    v = np.array([-u[1], u[0]])  # to the south
    mc = np.asarray(shapely.unary_union(g).centroid.coords)[0]
    c = mc + v * 1.0

    def f(s, d):
        a, b = 10.2, 5.6
        steps(s, c, u, v, a + 0.8, b + 0.8, 3, -2.2, 0.75, HONEY, 'marble')
        walls = rect(c, u, v, -a, a, -b, b).difference(rect(c, u, v, -a + 0.7, a - 0.7, -b + 0.7, b - 0.7))
        lp.part(s, walls, 0.75, 7.3, (HONEY, 'marble'), (HONEY, 'marble'), bottom=False)
        for j in range(6):  # east porch
            lp.shaft(s, c + u * (a + 2.0) + v * (-b + 0.35 + j * (2 * b - 0.7) / 5), 0.36, 0.75, 7.3, HONEY, 'marble', 'ionic', d)
        for x0, x1 in ((-a - 0.3, a + 2.5),):
            lp.part(s, rect(c, u, v, x0, x1, -b - 0.35, b + 0.35).difference(rect(c, u, v, x0 + 0.8, x1 - 0.8, -b + 0.4, b - 0.4)), 7.3, 9.0, (HONEY, 'marble'), (HONEY, 'marble'))
        for j in range(4):  # half columns of the west side
            lp.shaft(s, c - u * (a + 0.05) + v * (-b + 1.4 + j * (2 * b - 2.8) / 3), 0.32, 3.0, 7.3, HONEY, 'marble', 'ionic', d)
        n = c - u * (a - 3.2) - v * (b + 4.1)  # north porch, lower and larger
        steps(s, n, u, v, 5.4, 3.9, 2, -4.0, -2.4, HONEY, 'marble')
        for i, j in ((0, 0), (1, 0), (2, 0), (3, 0), (0, 1), (3, 1)):
            lp.shaft(s, n + u * (-4.4 + i * 2.93) + v * (-3.0 + j * 3.0), 0.41, -2.4, 5.2, HONEY, 'marble', 'ionic', d)
        lp.part(s, rect(n, u, v, -5.1, 5.1, -3.7, 3.9), 5.2, 6.7, (HONEY, 'marble'), (HONEY, 'marble'))
        lp.part(s, rect(n, u, v, -5.3, 5.3, -3.9, 3.9), 6.7, 7.9, (HONEY, 'marble'), (HONEY, 'marble'), 'gabled', 1.2, None, False)
        k = c - u * (a - 3.4) + v * (b + 2.3)  # the porch of the maidens
        lp.part(s, rect(k, u, v, -3.0, 3.0, -2.3, 1.9), -1.0, 2.35, (HONEY, 'marble'), (HONEY, 'marble'), bottom=False)
        for i, j in ((0, 1), (1, 1), (2, 1), (3, 1), (0, 0), (3, 0)):
            maiden(s, k + u * (-2.2 + i * 1.47) + v * (-0.35 + j * 1.6), 2.35, 2.31, v, d)
        lp.part(s, rect(k, u, v, -2.8, 2.8, -2.3, 1.75), 4.66, 5.35, (HONEY, 'marble'), (HONEY, 'marble'))
        lp.part(s, rect(k, u, v, -3.1, 3.1, -2.3, 2.05), 5.35, 5.6, (HONEY, 'marble'), (HONEY, 'marble'))
    return m.each(f).done()


def maiden(s, at, y, h, front, d):
    """A figure in a long folded robe"""
    k = h / 2.31
    seg = (6, 10, 18)[d]
    lp.lathe(s, at, [(0.30 * k, y), (0.31 * k, y + 0.12 * k), (0.27 * k, y + 0.9 * k), (0.26 * k, y + 1.18 * k), (0.31 * k, y + 1.30 * k), (0.30 * k, y + 1.50 * k), (0.24 * k, y + 1.72 * k), (0.10 * k, y + 1.80 * k), (0.09 * k, y + 1.88 * k)], HONEY, 'fluted' if d == 2 else 'marble', seg)
    lp.lathe(s, at, [(0.05 * k, y + 1.84 * k), (0.125 * k, y + 1.94 * k), (0.135 * k, y + 2.04 * k), (0.10 * k, y + 2.13 * k), (0.24 * k, y + 2.18 * k), (0.27 * k, y + 2.31 * k)], HONEY, 'marble', max(seg - 4, 6))


def statue(s, at, y, h, col=MARBLE, m='marble', d=2):
    k = h / 1.85
    seg = (5, 8, 14)[d]
    lp.lathe(s, at, [(0.30 * k, y), (0.26 * k, y + 0.5 * k), (0.22 * k, y + 0.95 * k), (0.27 * k, y + 1.25 * k), (0.25 * k, y + 1.45 * k), (0.09 * k, y + 1.55 * k), (0.12 * k, y + 1.65 * k), (0.11 * k, y + 1.78 * k), (0.0, y + 1.85 * k)], col, m, seg)


def propylaia(S, base):
    g, at = S.shape(12352555)
    hull = shapely.unary_union(g).convex_hull
    m = Model('Προπύλαια', at, hull, y=base - 3.2)
    c = np.asarray(hull.centroid.coords)[0]
    a = np.radians(84)
    u = np.array([np.sin(a), -np.cos(a)])  # to the east, up the hill
    v = np.array([-u[1], u[0]])

    def f(s, d):
        for k in range(5):  # broad steps up from the west
            lp.part(s, rect(c, u, v, -15 + k * 0.42, 14, -9.4, 9.4), -3.0 if k == 0 else 0.30 * k, 0.30 * (k + 1), (HONEY, 'marble'), (HONEY, 'marble'), bottom=False)
        y = 1.5
        for x, n in ((-12.0, 6), (11.4, 6)):
            for j in range(n):
                lp.shaft(s, c + u * x + v * (-8.0 + j * 3.2), 0.78, y, y + 8.6, HONEY, 'marble', 'doric', d)
                p = c + u * x + v * (-8.0 + j * 3.2)
                box(s, (p[0], y + 8.6, p[1]), (1.8, 0.35, 1.8), HONEY, 'marble', a)
            lp.part(s, rect(c, u, v, x - 0.85, x + 0.85, -9.0, 9.0), y + 8.95, y + 11.6, (HONEY, 'marble'), (HONEY, 'marble'))
        for j in (-1, 1):  # ionic columns of the passage
            for i in range(3):
                lp.shaft(s, c + u * (-8.2 + i * 3.6) + v * j * 2.7, 0.52, y, y + 10.2, HONEY, 'marble', 'ionic', d)
            lp.part(s, rect(c, u, v, -13, 12, j * 9.0 - 0.45, j * 9.0 + 0.45), y, y + 9.0, (HONEY, 'marble'), (HONEY, 'marble'), bottom=False)
        gate = rect(c, u, v, 5.0, 6.2, -9.0, 9.0)
        for w, o in ((4.2, 0), (2.9, 3.9), (2.9, -3.9), (1.5, 6.9), (1.5, -6.9)):
            gate = gate.difference(rect(c, u, v, 4, 7, o - w / 2, o + w / 2))
        for p in shapely.get_parts(gate):
            lp.part(s, p, y, y + 9.2, (HONEY, 'marble'), (HONEY, 'marble'), bottom=False)
        lp.part(s, rect(c, u, v, 5.0, 6.2, -9.0, 9.0), y + 6.2, y + 9.2, (HONEY, 'marble'), (HONEY, 'marble'))
        w = c - u * 14.5 - v * 14.0  # north wing, the picture gallery
        lp.part(s, rect(w, u, v, -6.0, 6.5, -4.8, 4.8), -4.0, 7.4, (HONEY, 'marble'), (HONEY, 'marble'), bottom=False)
        for j in range(3):
            lp.shaft(s, w + v * 5.6 + u * (-3.4 + j * 3.2), 0.5, 1.0, 6.8, HONEY, 'marble', 'doric', d)
        lp.part(s, rect(w, u, v, -6.0, 6.5, 4.8, 6.4), 6.8, 8.6, (HONEY, 'marble'), (HONEY, 'marble'))
        lp.part(s, rect(w, u, v, -6.0, 6.5, 4.8, 6.4), -4.0, 1.0, (HONEY, 'marble'), (HONEY, 'marble'), bottom=False)
    return m.each(f).done()


def nike(S, base):
    g, at = S.shape(12352554)
    hull = shapely.unary_union(g).convex_hull
    c, u, hu, hv = lp.box_of(hull)
    v = np.array([-u[1], u[0]])
    m = Model('Ναός Αθηνάς Νίκης', at, hull.buffer(2.4, join_style='mitre'), y=base - 3.0)

    def f(s, d):
        lp.part(s, rect(c, u, v, -7.2, 6.4, -4.6, 5.2), -9.0, 0.0, (LIME, 'ashlar'), (LIME, 'ashlar'), bottom=False)  # its bastion
        steps(s, c, u, v, 3.7, 2.5, 3, 0, 0.75, HONEY, 'marble', 0.28)
        temple(s, c, u, v, 3.5, 2.3, 2, 4, 0.26, 0.75, 4.06, 'ionic', HONEY, 'marble', d, he=1.1, cella=False, gable=False)
        lp.part(s, rect(c, u, v, -2.4, 2.4, -2.3, 2.3), 0.75, 4.9, (HONEY, 'marble'), (HONEY, 'marble'), bottom=False)
        lp.part(s, rect(c, u, v, -4.2, 4.2, -3.0, 3.0), 5.9, 6.9, (HONEY, 'marble'), (HONEY, 'marble'), 'gabled', 1.0, None, False)
    return m.each(f).done()


def hadrians_arch(S):
    g, at = S.shape(175107932)
    p = shapely.unary_union(g)
    c, u, hu, hv = lp.box_of(p)
    v = np.array([-u[1], u[0]])
    m = Model('Πύλη του Αδριανού', at, p, percentile=50)
    col, mat = HONEY, 'marble'

    def f(s, d):
        a, b = 6.75, 1.15
        R, spring = 3.15, 5.9
        n = (6, 12, 24)[d]
        w = np.linspace(0, np.pi, n + 1)
        for side in (-1, 1):  # both faces, with the hole of the arch
            z = v * side * b
            P = lambda x, y: (c[0] + u[0] * x + z[0], y, c[1] + u[1] * x + z[1])
            q = lambda A, B, C, D: s.quad(*((A, B, C, D) if side > 0 else (D, C, B, A)), col, mat)
            for x0, x1 in ((-a, -R), (R, a)):
                q(P(x0, -1), P(x1, -1), P(x1, spring), P(x0, spring))
            for i in range(n):
                x0, x1 = R * np.cos(w[i]), R * np.cos(w[i + 1])
                q(P(x1, spring + R * np.sin(w[i + 1])), P(x0, spring + R * np.sin(w[i])), P(x0, 10.0), P(x1, 10.0))
            for x0, x1 in ((-a, -R), (R, a)):
                q(P(x0, spring), P(x1, spring), P(x1, 10.0), P(x0, 10.0))
        for i in range(n):  # inside of the arch
            A, B = (R * np.cos(w[i]), spring + R * np.sin(w[i])), (R * np.cos(w[i + 1]), spring + R * np.sin(w[i + 1]))
            k = lambda q, t: (c[0] + u[0] * q[0] + v[0] * t, q[1], c[1] + u[1] * q[0] + v[1] * t)
            s.quad(k(A, -b), k(A, b), k(B, b), k(B, -b), col, mat)
        for x in (-R, R):
            k = lambda y, t: (c[0] + u[0] * x + v[0] * t, y, c[1] + u[1] * x + v[1] * t)
            s.quad(k(-1, -b), k(-1, b), k(spring, b), k(spring, -b), col, mat)
        for side in (-1, 1):
            e = c + u * side * a
            k = lambda y, t: (e[0] + v[0] * t, y, e[1] + v[1] * t)
            s.quad(k(-1, -b), k(-1, b), k(10, b), k(10, -b), col, mat)
            for x in (-5.0, 5.0):  # the pilasters at the corners
                lp.part(s, rect(c, u, v, x - 0.55, x + 0.55, side * b - 0.12, side * b + 0.12), -1, 9.3, (col, mat), (col, mat), bottom=False)
        lp.part(s, rect(c, u, v, -a - 0.35, a + 0.35, -b - 0.35, b + 0.35), 10.0, 11.2, (col, mat), (col, mat))
        for x in (-a + 0.5, -2.1, 2.1, a - 0.5):  # the upper storey: three openings between pillars
            lp.part(s, rect(c, u, v, x - 0.5, x + 0.5, -b * 0.75, b * 0.75), 11.2, 15.6, (col, mat), (col, mat))
        lp.part(s, rect(c, u, v, -a - 0.2, a + 0.2, -b * 0.9, b * 0.9), 15.6, 16.7, (col, mat), (col, mat))
        lp.part(s, rect(c, u, v, -2.9, 2.9, -b, b), 16.7, 18.1, (col, mat), (col, mat), 'gabled', 1.4, None, True)
    return m.each(f).done()


def theatre(poly, at, name, y=None, rows=32, wall=0.0, turn=None, col=MARBLE, front=None):
    """Seats in half circles, rising from the round floor. turn: degrees from north to which the seats look down"""
    c, u, hu, hv = lp.box_of(poly)
    m = Model(name, at, poly.convex_hull, **({'y': y} if y is not None else dict(percentile=12)))
    a = np.radians(turn)
    o = np.array([np.sin(a), -np.cos(a)])  # to the stage
    side = np.array([-o[1], o[0]])
    pts = np.asarray(poly.exterior.coords) if poly.geom_type == 'Polygon' else np.concatenate([np.asarray(g.exterior.coords) for g in poly.geoms])
    R1 = np.abs(pts @ side - c @ side).max()
    e = (pts @ o).max() - 1.0
    mid = c + o * (e - c @ o - R1 * 0.18)
    R0 = R1 * 0.26

    def f(s, d):
        n = (rows // 4, rows // 2, rows)[d]
        seg = (12, 24, 48)[d]
        w = np.linspace(-np.pi / 2, np.pi / 2, seg + 1)
        ring = lambda r, y: np.stack([mid[0] - o[0] * np.cos(w) * r + side[0] * np.sin(w) * r, np.full(seg + 1, y), mid[1] - o[1] * np.cos(w) * r + side[1] * np.sin(w) * r], -1)
        h = (R1 - R0) * 0.50
        dr, dh = (R1 - R0) / n, h / n
        j = np.arange(seg)
        for k in range(n):
            r, y = R0 + dr * k, 0.3 + dh * k
            A, B, C = ring(r, y), ring(r, y + dh), ring(r + dr, y + dh)
            for P, Q in ((A, B), (B, C)):
                s.add(np.concatenate([np.stack([P[j], Q[j], Q[j + 1]], 1), np.stack([P[j], Q[j + 1], P[j + 1]], 1)]), col, 'marble')
        T, G = ring(R1 + 0.6, 0.3 + h + wall + 0.9), ring(R1 + 0.6, -4.0)
        T0 = ring(R1, 0.3 + h + wall + 0.9)
        low = ring(R1, 0.3 + h)
        for P, Q in ((T, G), (T0, T), (low, T0)):
            s.add(np.concatenate([np.stack([P[j], Q[j], Q[j + 1]], 1), np.stack([P[j], Q[j + 1], P[j + 1]], 1)]), LIME, 'ashlar')
        floor_ = shapely.Polygon([tuple(v) for v in ring(R0, 0)[:, [0, 2]]] + [tuple(mid + o * R1 * 0.18 + side * R0), tuple(mid + o * R1 * 0.18 - side * R0)]).buffer(0)
        for q in shapely.get_parts(floor_):
            lp.part(s, q, -0.6, 0.3, (MARBLE, 'marble'), (MARBLE, 'marble'), bottom=False)
        for t in (-1, 1):  # the walls at both ends of the rows
            for k in range(n):
                r = R0 + dr * k
                p, q = mid + side * t * r, mid + side * t * (r + dr)
                A = [(p[0], -3, p[1]), (q[0], -3, q[1]), (q[0], 0.3 + dh * (k + 1), q[1]), (p[0], 0.3 + dh * (k + 1), p[1])]
                s.quad(*(A if t < 0 else A[::-1]), LIME, 'ashlar')
        if front:  # the high wall of the stage with its rows of arches
            y0 = mid + o * (R1 * 0.18 + 5.0)
            W, H = R1 * 1.02, front
            for t in (-1, 1):
                z = 1.2 * t
                P = lambda x, y: (y0[0] + side[0] * x + o[0] * z, y, y0[1] + side[1] * x + o[1] * z)
                n2, bay = (6, 12, 12)[d], 2 * W / 12
                for row, (b0, b1) in enumerate(((0.0, 0.36), (0.36, 0.68), (0.68, 1.0))):
                    if d == 0:
                        q = [P(-W, H * b0 - (4 if row == 0 else 0)), P(W, H * b0 - (4 if row == 0 else 0)), P(W, H * b1), P(-W, H * b1)]
                        s.quad(*(q if t > 0 else q[::-1]), LIME, 'ashlar')
                        continue
                    for i in range(12):
                        x0, x1 = -W + bay * i, -W + bay * (i + 1)
                        broken = row == 2 and (i < 3 or i > 9)
                        if broken:
                            continue
                        xm, rr = (x0 + x1) / 2, bay * 0.30
                        ys, yt = H * b0 + (0.6 if row else 0), H * b1
                        sp = yt - rr - 1.3
                        cs = [(rr * np.cos(q), sp + rr * np.sin(q)) for q in np.linspace(0, np.pi, 7)]
                        F = lambda A, B, C, D: s.quad(*((A, B, C, D) if t > 0 else (D, C, B, A)), LIME, 'ashlar')
                        lowest = ys - (4.6 if row == 0 else 0.6)
                        F(P(x0, lowest), P(xm - rr, lowest), P(xm - rr, yt), P(x0, yt))
                        F(P(xm + rr, lowest), P(x1, lowest), P(x1, yt), P(xm + rr, yt))
                        if row:
                            F(P(xm - rr, lowest), P(xm + rr, lowest), P(xm + rr, ys), P(xm - rr, ys))
                        for (ax, ay), (bx, by) in zip(cs[:-1], cs[1:]):
                            F(P(xm + bx, by), P(xm + ax, ay), P(xm + ax, yt), P(xm + bx, yt))
                lp.part(s, rect(y0, side, o, -W, W, -1.2, 1.2), H * 0.68 - 0.3, H * 0.68, (LIME, 'ashlar'), (LIME, 'ashlar'))
                lp.part(s, rect(y0, side, o, -W * 0.5, W * 0.67, -1.2, 1.2), H - 0.3, H, (LIME, 'ashlar'), (LIME, 'ashlar'))
    return m.each(f).done()


def panathenaic(S, poly, at):
    """The marble stadium: a horseshoe of 47 rows around the track, open to the north-west"""
    c, u, hu, hv = lp.box_of(poly)
    v = np.array([-u[1], u[0]])
    # at the closed end the axis runs through the rows of seats
    if poly.contains(shapely.Point(c + u * (hu - 6))):
        u, v = -u, -v  # u now looks to the open end
    m = Model('Παναθηναϊκό Στάδιο', at, poly.convex_hull, percentile=8, lift=0.0)
    W1, W0 = hv, hv * 0.36
    L1 = hu  # half length
    q = c - u * (L1 - W1)  # middle of the curve

    def f(s, d):
        n = (6, 16, 47)[d]
        seg = (10, 20, 44)[d]
        w = np.linspace(np.pi / 2, 3 * np.pi / 2, seg + 1)
        line = lambda r, y: np.concatenate([[[*(q + u * (2 * L1 - W1) + v * r), y]], [[*(q + u * np.cos(t) * r + v * np.sin(t) * r), y] for t in w], [[*(q + u * (2 * L1 - W1) - v * r), y]]])[:, [0, 2, 1]]
        h, dr = 19.0, (W1 - W0 - 2.5) / n
        j = np.arange(seg + 2)

        def strip(P, Q, col, mat):
            s.add(np.concatenate([np.stack([P[j], Q[j + 1], Q[j]], 1), np.stack([P[j], P[j + 1], Q[j + 1]], 1)]), col, mat)
        strip(line(W0, 0.0), line(W0, 1.6), MARBLE, 'marble')
        strip(line(W0, 1.6), line(W0 + 1.4, 1.6), MARBLE, 'marble')
        for k in range(n):
            r, y = W0 + 1.4 + dr * k, 1.6 + (h - 1.6) * k / n
            strip(line(r, y), line(r, y + (h - 1.6) / n), MARBLE, 'marble')
            strip(line(r, y + (h - 1.6) / n), line(r + dr, y + (h - 1.6) / n), MARBLE, 'marble')
        strip(line(W0 + 1.4 + dr * n, h), line(W1, h), MARBLE, 'marble')
        strip(line(W1, h), line(W1, h + 1.0), MARBLE, 'marble')
        strip(line(W1 + 0.01, h + 1.0), line(W1 + 3.0, -3), (120, 122, 84), 'earth')
        n = len(line(1.0, 0))
        for t in (-1, 1):  # ends of the two arms
            e = q + u * (2 * L1 - W1)
            pts = [(W0, 1.6), (W0 + 1.4, 1.6)] + [(W0 + 1.4 + dr * n * k / 8, 1.6 + (h - 1.6) * k / 8) for k in range(1, 9)] + [(W1, h + 1.0)]
            for (r0, y0), (r1, y1) in zip(pts[:-1], pts[1:]):
                A, B = e + v * t * r0, e + v * t * r1
                P = [(A[0], -3, A[1]), (B[0], -3, B[1]), (B[0], y1, B[1]), (A[0], y0, A[1])]
                s.quad(*(P if t < 0 else P[::-1]), MARBLE, 'marble')
        track = shapely.Polygon([tuple(p[[0, 2]]) for p in line(W0 - 0.05, 0)])
        lp.cap(s, track, 0.10, (74, 70, 68), 'concrete')
        infield = track.buffer(-7.5)
        for g in shapely.get_parts(infield):
            if g.geom_type == 'Polygon':
                lp.cap(s, g, 0.13, (150, 128, 88), 'earth')
        for g_ in (6.4, 5.2, 4.0, 2.8, 1.6) if d == 2 else ():
            r = track.buffer(-g_).difference(track.buffer(-g_ - 0.06))
            for g in shapely.get_parts(r):
                if g.geom_type == 'Polygon':
                    lp.cap(s, g, 0.125, (236, 236, 232), 'plaster')
    return m.each(f).done()


# ---------------------------------------------------------------- Mykonos
def paraportiani(S):
    """Five chapels grown together under thick whitewash, no two lines straight"""
    g, at = S.shape(623949364)
    p = shapely.unary_union(g)
    c = np.asarray(p.centroid.coords)[0]
    m = Model('Παναγία Παραπορτιανή', at, p, percentile=60)

    def lump(s, d, x, z, rx, rz, h, turn=0.0, top=0.35, power=3.2):
        """A mass with round edges: a superellipse that leans in towards the top"""
        n = (14, 24, 44)[d]
        w = np.linspace(0, 2 * np.pi, n + 1)
        ca, sa = np.cos(w), np.sin(w)
        k = (np.abs(ca) ** power + np.abs(sa) ** power) ** (-1 / power)
        prof = [(1.03, -1.5), (1.02, 0.0), (1.0, h * 0.25), (0.97, h * 0.55), (0.93, h * 0.80), (0.86, h * 0.92), (0.70, h * 0.985), (0.35, h * 1.01), (0.0, h * 1.015)]
        a, b = np.cos(turn), np.sin(turn)
        R = []
        for q, y in prof:
            ex, ez = ca * k * rx * q, sa * k * rz * q
            wob = 1 + 0.018 * np.sin(w * 3 + y) + 0.012 * np.cos(w * 5 - y * 1.7)
            R.append(np.stack([c[0] + x + (ex * a - ez * b) * wob, np.full(n + 1, y), c[1] + z + (ex * b + ez * a) * wob], -1))
        R = np.array(R)
        du = np.roll(R[:, :-1], -1, 1) - np.roll(R[:, :-1], 1, 1)
        dv = np.gradient(R[:, :-1], axis=0)
        N = np.cross(dv, du)
        N = np.concatenate([N, N[:, :1]], 1)
        N /= np.maximum(np.linalg.norm(N, axis=-1, keepdims=True), 1e-9)
        out = R - np.array([c[0] + x, h * 0.4, c[1] + z])
        if (N * out).sum() < 0:
            N = -N
        N[-1] = [0, 1, 0]
        i, j = (t.ravel() for t in np.meshgrid(np.arange(len(prof) - 1), np.arange(n), indexing='ij'))
        t = lambda X: np.concatenate([np.stack([X[i, j], X[i + 1, j], X[i + 1, j + 1]], 1), np.stack([X[i, j], X[i + 1, j + 1], X[i, j + 1]], 1)])
        s.add(t(R), WHITE, 'white', t(N))

    def f(s, d):
        lump(s, d, 0.0, 0.0, 8.6, 6.4, 4.4, 0.35)
        lump(s, d, -3.6, 1.6, 4.0, 3.4, 6.2, 0.2)
        lump(s, d, 3.2, -1.8, 4.4, 3.2, 5.6, 0.5)
        lump(s, d, 0.6, 2.2, 3.4, 2.8, 7.3, -0.2)
        lump(s, d, 4.6, 2.6, 2.6, 2.4, 4.0, 0.1)
        lump(s, d, -6.2, -2.4, 2.2, 2.0, 3.4, 0.4)
        lump(s, d, -0.4, -0.6, 2.7, 2.6, 8.4, 0.3, power=2.4)
        # the dome of the upper chapel, white too, and the open belfry
        seg = (10, 18, 32)[d]
        lp.lathe(s, c + [-0.4, -0.6], [(1.75, 8.0), (1.72, 9.0), (1.60, 9.6), (1.28, 10.2), (0.72, 10.6), (0.0, 10.72)], WHITE, 'white', seg)
        b = c + [-3.7, 1.5]
        for k in (-1, 0, 1):
            box(s, (b[0] + k * 0.95, 6.0, b[1]), (0.42, 2.0, 0.6), WHITE, 'white')
        box(s, (b[0], 7.9, b[1]), (2.5, 0.42, 0.72), WHITE, 'white')
        lp.lathe(s, b, [(0.62, 8.3), (0.45, 8.75), (0.18, 9.05), (0.0, 9.1)], WHITE, 'white', max(seg // 2, 8))
        for k in (-0.475, 0.475):
            lp.lathe(s, b + [k, 0], [(0.20, 7.05), (0.15, 7.3), (0.09, 7.42), (0.0, 7.46)], (150, 116, 62), 'bronze', 8)
        for q, y in ((c + [-0.4, -0.6], 10.7), (b, 9.05)):
            box(s, (q[0], y, q[1]), (0.07, 0.95, 0.07), WHITE, 'white')
            box(s, (q[0], y + 0.55, q[1]), (0.5, 0.08, 0.07), WHITE, 'white')
        opening(s, (c[0] + 1.4, 0.0, c[1] + 6.55), (0.22, 0, 1), 1.05, 2.1, (92, 56, 34), door=True)
        opening(s, (c[0] - 7.7, 0.0, c[1] + 1.2), (-1, 0, 0.15), 1.0, 2.0, BLUE, door=True)
        for x, y, z, o in ((3.4, 2.8, 5.55, (0.25, 0, 1)), (-3.9, 3.9, 5.0, (-0.1, 0, 1)), (0.5, 5.4, 4.95, (0, 0, 1))):
            opening(s, (c[0] + x, y, c[1] + z), o, 0.45, 0.6, BLUE, frame=WHITE)
    return m.each(f).done()


def little_venice(S, houses, coast, at):
    """Balconies of painted wood on the houses that stand in the sea. houses: outlines, coast: line of the sea (all from `at`)"""
    m = Model('Μικρή Βενετία', at, None, y=0.0, rings=[])
    paints = [(170, 48, 38), (32, 84, 150), (44, 104, 72), (120, 72, 40), (196, 120, 44), (58, 130, 140), (150, 44, 60)]
    rng = np.random.default_rng(8)
    jobs = []
    for h in houses:
        q = np.asarray(h.exterior.coords)[:-1]
        a = np.sum(q[:, 0] * np.roll(q[:, 1], -1) - np.roll(q[:, 0], -1) * q[:, 1])
        q = q if a > 0 else q[::-1]
        for i in range(len(q)):
            p, r = q[i], q[(i + 1) % len(q)]
            d = r - p
            l = np.hypot(*d)
            if l < 3.0:
                continue
            o = np.array([d[1], -d[0]]) / l
            mid = (p + r) / 2
            if shapely.Point(mid + o * 5).distance(h) < 4.5 or not coast(mid + o * 4.0):
                continue
            jobs.append((p, d / l, l, o, paints[int(rng.integers(len(paints)))], rng.uniform(0.9, 1.5), rng.random()))

    def f(s, g):
        for p, d, l, o, col, deep, luck in jobs:
            t = np.arctan2(d[1], d[0])
            w = min(l - 0.6, 5.5 + 3 * luck)
            c = p + d * l / 2 + o * deep / 2
            for y in ((3.55,) if luck < 0.75 else (3.55, 6.5)):
                box(s, (c[0], y - 0.12, c[1]), (w, 0.12, deep), (126, 92, 62), 'wood', t)  # floor, beams, railing, roof
                for k in np.arange(-w / 2 + 0.1, w / 2, 0.75) if g else []:
                    b = p + d * (l / 2 + k)
                    beam(s, (b[0], y - 0.2, b[1]), (b[0] + o[0] * deep, y - 0.2, b[1] + o[1] * deep), 0.055, (110, 78, 52), 'wood', 4)
                    if g == 2 and int(round(k / 0.75)) % 2 == 0:
                        beam(s, (b[0], y - 1.1, b[1]), (b[0] + o[0] * deep * 0.85, y - 0.24, b[1] + o[1] * deep * 0.85), 0.045, (110, 78, 52), 'wood', 4)
                e = c + o * (deep / 2 - 0.05)
                for h in (0.08, 0.95):
                    box(s, (e[0], y + h, e[1]), (w, 0.07, 0.07), col, 'wood', t)
                n = {0: 0, 1: 0.4, 2: 0.14}[g]
                for k in np.arange(-w / 2 + 0.05, w / 2, n) if n else []:
                    b = e + d * k
                    box(s, (b[0], y + 0.1, b[1]), (0.035, 0.86, 0.035), col, 'wood', t)
                for k in (-w / 2 + 0.05, 0, w / 2 - 0.05):
                    b = e + d * k
                    box(s, (b[0], y, b[1]), (0.10, 2.35, 0.10), col, 'wood', t)
                box(s, (c[0] + o[0] * 0.1, y + 2.35, c[1] + o[1] * 0.1), (w + 0.3, 0.08, deep + 0.35), (150, 116, 84), 'wood', t)
                for k in (-w * 0.25, w * 0.25):
                    b = p + d * (l / 2 + k)
                    opening(s, (b[0] + o[0] * 0.02, y, b[1] + o[1] * 0.02), (o[0], 0, o[1]), 1.0, 2.1, col, door=True, frame=col)
            for k in np.arange(-l / 2 + 0.9, l / 2 - 0.4, 1.9):
                b = p + d * (l / 2 + k)
                opening(s, (b[0] + o[0] * 0.02, 1.35, b[1] + o[1] * 0.02), (o[0], 0, o[1]), 0.9, 1.25, col, frame=col)
    return m.each(f).done()


# ---------------------------------------------------------------- walls and monuments
def ring_wall(line, at, name, level, S, thick=1.6, parapet=1.1, col=(212, 190, 152), closed=None):
    """The wall of a citadel: from the rock outside up to a little above the ground inside"""
    m = Model(name, at, None, y=0.0, rings=[], solid_high=1000.0)
    q0 = np.asarray(line.coords)
    poly = shapely.Polygon(q0) if closed is None else closed

    def f(s, d):
        l = shapely.segmentize(shapely.simplify(line, (1.2, 0.5, 0.15)[d]), (14, 7, 4)[d])
        q = np.asarray(l.coords)
        out = []
        for i in range(len(q)):
            a, b = q[max(i - 1, 0)], q[min(i + 1, len(q) - 1)]
            t = (b - a) / max(np.hypot(*(b - a)), 1e-6)
            n = np.array([t[1], -t[0]])
            if poly.contains(shapely.Point(q[i] + n * 1.0)):
                n = -n
            out.append(n)
        out = np.array(out)
        A, B = q + out * thick * 0.5, q - out * thick * 0.5
        far = [min(S.height(*(q[i] + out[i] * k + np.array(m.at))) for k in (2.0, 8.0, 15.0)) - 4.0 for i in range(len(q))]
        top = level + parapet
        for i in range(len(q) - 1):
            lo0, lo1 = min(far[i], level - 3), min(far[i + 1], level - 3)
            a0, a1, b0, b1 = A[i], A[i + 1], B[i], B[i + 1]
            batter0, batter1 = out[i] * (top - lo0) * 0.03, out[i + 1] * (top - lo1) * 0.03
            F = [(a0[0] + batter0[0], lo0, a0[1] + batter0[1]), (a1[0] + batter1[0], lo1, a1[1] + batter1[1]), (a1[0], top, a1[1]), (a0[0], top, a0[1])]
            f_ = np.cross(np.subtract(F[1], F[0]), np.subtract(F[2], F[0]))
            s.quad(*(F if f_[0] * out[i][0] + f_[2] * out[i][1] > 0 else F[::-1]), col, 'ashlar')
            G = [(b0[0], level - 1, b0[1]), (b1[0], level - 1, b1[1]), (b1[0], top, b1[1]), (b0[0], top, b0[1])]
            f_ = np.cross(np.subtract(G[1], G[0]), np.subtract(G[2], G[0]))
            s.quad(*(G if f_[0] * out[i][0] + f_[2] * out[i][1] < 0 else G[::-1]), col, 'ashlar')
            T = [(a0[0], top, a0[1]), (a1[0], top, a1[1]), (b1[0], top, b1[1]), (b0[0], top, b0[1])]
            s.quad(*(T if np.cross(np.subtract(T[1], T[0]), np.subtract(T[2], T[0]))[1] > 0 else T[::-1]), col, 'ashlar')
    return m.each(f).done()


def unknown_soldier(S):
    """The wall with the relief of the fallen soldier, the bronze shields, the marble floor and the two boxes of the Evzones"""
    g, at = S.shape(844542149)
    l = shapely.get_parts(g)[0] if not isinstance(g, list) else g[0]
    q = np.asarray(l.coords)
    x0, x1 = q[:, 0].min(), q[:, 0].max()
    mid = np.array([q[:, 0].mean(), q[:, 1].mean()])
    # it looks to the west-north-west, away from the Parliament
    ends = q[np.argmin(q[:, 1])], q[np.argmax(q[:, 1])]
    d = ends[1] - ends[0]
    L = np.hypot(*d)
    d = d / L
    o = np.array([-d[1], d[0]])
    if o[0] > 0:
        o = -o
    c = (ends[0] + ends[1]) / 2
    m = Model('Μνημείο Αγνώστου Στρατιώτη', at, None, rings=[], percentile=40)
    m.more['outline_for_height'] = shapely.Polygon([tuple(c + d * a + o * b) for a, b in ((-24, 3), (24, 3), (24, 26), (-24, 26))])

    def f(s, g_):
        col = (222, 206, 176)
        lp.part(s, rect(c, d, o, -30, 30, -1.6, 0.0), -1.5, 4.6, (col, 'ashlar'), (col, 'ashlar'), bottom=False)
        lp.part(s, rect(c, d, o, -9.5, 9.5, 0.0, 0.7), -1.0, 5.5, (col, 'ashlar'), (col, 'ashlar'), bottom=False)
        lp.part(s, rect(c, d, o, -3.6, 3.6, 0.7, 0.86), 1.3, 4.6, ((238, 230, 212), 'marble'), ((238, 230, 212), 'marble'))
        p = c + o * 1.05  # the lying figure
        for k in range(9):
            t = k / 8
            b = p + d * (-1.9 + 3.8 * t)
            r = 0.30 * (0.62 + 0.5 * np.sin(np.pi * min(t * 1.2, 1)))
            lp.lathe(s, b, [(0.0, 2.2 - r * 0.6), (r, 2.2), (r * 0.9, 2.2 + r * 0.55), (0.0, 2.2 + r * 0.85)], (238, 230, 212), 'marble', 8 if g_ < 2 else 14)
        for t in (-1, 1):  # stairs up on both sides, shields on the walls
            for k in range(16):
                lp.part(s, rect(c, d, o, *sorted((t * (10.5 + k * 0.62), t * (10.5 + (k + 1) * 0.62))), 0.0, 2.6), -1.0, 0.29 * (k + 1), (MARBLE, 'marble'), (MARBLE, 'marble'), bottom=False)
            for k in range(6):
                b = c + d * t * (4.6 + k * 0.82) + o * 0.76
                lp.drum(s, (b[0], 3.2, b[1]), 0.34, 0.10, (150, 112, 62), 'bronze', 16 if g_ == 2 else 8, axis=(o[0], 0, o[1]))
        lp.part(s, rect(c, d, o, -26, 26, 0.0, 24), -0.6, 0.06, ((206, 200, 188), 'paving'), ((206, 200, 188), 'paving'), bottom=False)
        for k in range(-4, 5):
            lp.part(s, rect(c, d, o, k * 5.6 - 0.35, k * 5.6 + 0.35, 0.9, 24), 0.06, 0.075, (MARBLE, 'marble'), (MARBLE, 'marble'), bottom=False)
        lp.part(s, rect(c, d, o, -2.4, 2.4, 3.4, 5.0), 0.06, 0.42, ((244, 240, 230), 'marble'), ((244, 240, 230), 'marble'), bottom=False)
        for t in (-1, 1):  # guard boxes, white and blue
            b = c + d * t * 7.4 + o * 2.6
            a = np.arctan2(d[1], d[0])
            box(s, (b[0], 0.06, b[1]), (1.25, 2.35, 1.15), (238, 238, 236), 'wood', a)
            lp.part(s, rect(b, d, o, -0.78, 0.78, -0.72, 0.72), 2.41, 3.05, ((44, 88, 160), 'wood'), ((44, 88, 160), 'wood'), 'pyramidal', 0.62)
            e = b + o * 0.585
            opening(s, (e[0], 0.1, e[1]), (o[0], 0, o[1]), 0.8, 2.0, (40, 42, 46), door=True, frame=(44, 88, 160))
    return m.each(f).done()


def columns(shapes, at, name, height, order, col=HONEY, base=None):
    """Single columns that still stand, each at its place"""
    m = Model(name, at, None, rings=[], **(base or {}))

    def f(s, d):
        for p in shapes:
            c = np.asarray(p.centroid.coords)[0]
            r = np.sqrt(p.area / np.pi)
            lp.shaft(s, c, min(r, 1.1) * 0.95, -0.5, height, col, 'marble', order, d)
            box(s, (c[0], height, c[1]), (r * 2.5, r * 0.4, r * 2.5), col, 'marble')
    return m.each(f).done()
