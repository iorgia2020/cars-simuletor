"""Shapes of the lorry: the skin of its cab as one smooth surface, panels that are cut out of it, wheels, pipes, lamps, letters.
The surface has two coordinates: s along the outline seen from above (0 in the middle of the front, positive to the right side, x > 0), v upwards, in metres.
Own work, made only from measures (width 2.6 m, wheelbase 3.75 m, height 3.8 m)."""
import os
import sys

import numpy as np
import shapely
from scipy.interpolate import PchipInterpolator

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import build_car as bc  # noqa: E402
import build_e46 as e46  # noqa: E402
import e46_cabin as cab  # noqa: E402
import smart_cabin  # noqa: E402

box, turned, hoop = e46.box, e46.turned, smart_cabin.hoop
sheet, spline, tube, frame, put, out = cab.sheet, cab.spline, cab.tube, cab.frame, cab.put, cab.out
AXLE, BACK, RADIUS, RIM = 1.875, -1.05, 0.506, 0.2860
TOP = 4.05  # largest v of the walls; the roof closes above
V = np.array([0.30, 0.45, 0.70, 1.20, 1.90, 2.45, 2.85, 3.10, 3.35, 3.60, 3.85, TOP])
Y = PchipInterpolator(V, [0.30, 0.45, 0.70, 1.20, 1.90, 2.447, 2.842, 3.085, 3.315, 3.515, 3.655, 3.715])
ZF = PchipInterpolator(V, [-3.235, -3.300, -3.335, -3.340, -3.305, -3.215, -3.125, -3.045, -2.915, -2.720, -2.450, -2.190])
W = PchipInterpolator(V, [0.982, 0.994, 1.0, 1.0, 1.0, 0.996, 0.985, 0.972, 0.950, 0.915, 0.862, 0.800])


def _outline():
    a = np.linspace(0, np.pi / 2, 4000)
    x, z = 1.225 * np.sin(a) ** (2 / 3.3), -2.62 - 0.72 * np.cos(a) ** (2 / 3.3)
    x, z = np.r_[x, 1.225], np.r_[z, BACK]
    s = np.r_[0, np.cumsum(np.hypot(np.diff(x), np.diff(z)))]
    u = np.linspace(0, s[-1], 3000)
    return u, np.interp(u, s, x), np.interp(u, s, z)


_s, _x, _z = _outline()
END = _s[-1]  # s of the edge at the back


def s_of_z(z):
    """s of a place on the straight side"""
    return END - (z - BACK) * -1.0 if z > BACK else END - (BACK - z)


def s_of_x(x):
    return float(np.interp(x, _x[:np.argmax(_x)], _s[:np.argmax(_x)]))


def skin(s, v, lift=0.0):
    """Points and directions of the surface."""
    s, v = np.asarray(s, float), np.clip(np.asarray(v, float), 0.30, TOP)

    def at(s_, v_):
        v_ = np.clip(v_, 0.30, TOP)
        x = np.sign(s_) * np.interp(np.abs(s_), _s, _x) * W(v_)
        z0 = np.interp(np.abs(s_), _s, _z)
        return np.stack([x, Y(v_), BACK + (z0 - BACK) * (BACK - ZF(v_)) / (BACK + 3.340)], -1)
    d = 0.006
    n = np.cross(at(s, v + d) - at(s, v - d), at(s + d, v) - at(s - d, v))
    n /= np.linalg.norm(n, axis=-1, keepdims=True) + 1e-12
    p = at(s, v)
    wrong = (n * (p - [0, 2.0, -1.9])).sum(-1) < 0
    n[wrong] *= -1
    return p + n * lift, n


def round_(x0, v0, x1, v1, r=0.03):
    b = shapely.box(min(x0, x1), min(v0, v1), max(x0, x1), max(v0, v1))
    return b.buffer(-r).buffer(r, 8) if r else b


def poly(*points, r=0.0):
    p = shapely.Polygon(points)
    return p.buffer(-r).buffer(r, 8) if r else p


def tiles(shape, h):
    """Triangles in the plane that fill a shape, none longer than about h."""
    x0, y0, x1, y1 = shape.bounds
    nx, ny = max(1, int(np.ceil((x1 - x0) / h))), max(1, int(np.ceil((y1 - y0) / h)))
    gx, gy = np.linspace(x0, x1, nx + 1), np.linspace(y0, y1, ny + 1)
    X, Y_ = np.meshgrid(np.arange(nx), np.arange(ny))
    X, Y_ = X.ravel(), Y_.ravel()
    cells = shapely.box(gx[X], gy[Y_], gx[X + 1], gy[Y_ + 1])
    shapely.prepare(shape)
    whole = shapely.contains_properly(shape, cells)
    a, b, c, d = gx[X[whole]], gy[Y_[whole]], gx[X[whole] + 1], gy[Y_[whole] + 1]
    t = [np.stack([np.stack([a, b], 1), np.stack([c, b], 1), np.stack([c, d], 1)], 1), np.stack([np.stack([a, b], 1), np.stack([c, d], 1), np.stack([a, d], 1)], 1)]
    part = ~whole & shapely.intersects(shape, cells)
    for g in shapely.get_parts(shapely.intersection(cells[part], shape)):
        if g.geom_type != 'Polygon' or g.area < 1e-9:
            continue
        for q in shapely.constrained_delaunay_triangles(g).geoms:
            t.append(np.array(q.exterior.coords)[None, :3])
    return np.concatenate(t)


def edges(shape, h):
    for g in shapely.get_parts(shape):
        if g.geom_type == 'Polygon':
            for ring in (g.exterior, *g.interiors):
                yield np.array(ring.segmentize(h).coords)


class Kit:
    """Collects triangles: material, part, whether they belong to the cabin."""
    def __init__(self):
        self.items, self.twin = [], False

    def add(self, t, mat, part='body', angle=35, n=None, cabin=False, both=False):
        t = np.asarray(t, float).reshape(-1, 3, 3)
        keep = np.linalg.norm(np.cross(t[:, 1] - t[:, 0], t[:, 2] - t[:, 0]), axis=1) > 1e-11
        t = t[keep]
        n = bc.smooth_normals(t, angle) if n is None else np.asarray(n, float)[keep]
        self.items.append((t, n, mat, part, cabin))
        if both or self.twin:
            other = part.replace('_r', '_l') if part.endswith('_r') else part
            self.items.append(((t * [-1, 1, 1])[:, ::-1], (n * [-1, 1, 1])[:, ::-1], mat, other, cabin))

    def panel(self, shape, mat, part='body', lift=0.0, thick=0.014, h=0.045, cabin=False, inside=False, both=False, rim=None):
        """A piece of the skin. inside: seen from the cabin. rim: material of its edge."""
        if shape.is_empty:
            return
        q = tiles(shape, h)
        p, n = skin(q[..., 0], q[..., 1], lift)
        g = np.cross(p[:, 1] - p[:, 0], p[:, 2] - p[:, 0])
        turn = (g * n.mean(1)).sum(1) < 0
        p[turn], n[turn] = p[turn][:, ::-1], n[turn][:, ::-1]
        if inside:
            p, n = p[:, ::-1], -n[:, ::-1]
        self.add(p, mat, part, n=n, cabin=cabin, both=both)
        if thick:
            for r in edges(shape, 0.03):
                a, na = skin(r[:, 0], r[:, 1], lift)
                b = a - na * thick
                t = np.concatenate([np.stack([a[:-1], b[:-1], b[1:]], 1), np.stack([a[:-1], b[1:], a[1:]], 1)])
                mid = shape.representative_point() if False else None
                # outwards: away from the inside of the shape
                d = r[1:] - r[:-1]
                m = (r[1:] + r[:-1]) / 2 + np.stack([d[:, 1], -d[:, 0]], 1) * 1e-3
                side = np.where(shapely.contains_xy(shape, m[:, 0], m[:, 1]), -1.0, 1.0)
                o = (r[1:] + r[:-1]) / 2 + np.stack([d[:, 1], -d[:, 0]], 1) * side[:, None]
                w = skin(o[:, 0], o[:, 1], lift)[0] - (a[1:] + a[:-1]) / 2
                w = np.concatenate([w, w])
                g = np.cross(t[:, 1] - t[:, 0], t[:, 2] - t[:, 0])
                turn = (g * w).sum(1) < 0
                t[turn] = t[turn][:, ::-1]
                self.add(t, rim or mat, part, 30, cabin=cabin, both=both)

    def pipe(self, points, r, mat, part='body', sides=18, n=0, both=False, cabin=False):
        line = spline(points, n) if n else np.array(points, float)
        self.add(out(tube(line, r, sides)), mat, part, 60, both=both, cabin=cabin)

    def box(self, lo, hi, mat, part='body', bevel=0.01, both=False, cabin=False):
        self.add(box(lo, hi, bevel), mat, part, 40, both=both, cabin=cabin)

    def turn(self, profile, at, way, mat, part='body', sides=40, both=False, cabin=False, angle=35):
        """Turned body, its axis towards `way`."""
        self.add(e46.place(turned(profile, sides), at, way, (0, 1, 0) if abs(way[1]) < 0.9 else (0, 0, 1)), mat, part, angle, both=both, cabin=cabin)

    def pad(self, at, half, mat, part='body', lean=0.0, e=(0.35, 0.55), cabin=True, both=False, sides=40):
        """Cushion: a rounded body without edges, leaning back by `lean`."""
        a, b = np.linspace(0, 2 * np.pi, sides, endpoint=False), np.linspace(-np.pi / 2, np.pi / 2, 18)
        f = lambda q, k: np.sign(q) * np.abs(q) ** k
        rings = [[(half[0] * f(np.cos(w), e[1]) * f(np.cos(t), e[0]), half[1] * f(np.sin(w), e[1]), half[2] * f(np.cos(w), e[1]) * f(np.sin(t), e[0])) for t in a] for w in b]
        rings = np.array(rings)
        rings[0], rings[-1] = rings[0] * [1e-3, 1, 1e-3], rings[-1] * [1e-3, 1, 1e-3]
        m = np.array([[1, 0, 0], [0, np.cos(lean), np.sin(lean)], [0, -np.sin(lean), np.cos(lean)]])
        self.add(out(bc.extrude(list(rings))) @ m + np.array(at, float), mat, part, 70, cabin=cabin, both=both)

    def plate(self, shape, f, depth, mat, part='body', h=0.2, both=False, cabin=False):
        """A flat shape in the plane of a frame (right, up, to the viewer), `depth` thick in front of it."""
        q = tiles(shape, h)
        t = np.concatenate([q, np.full((*q.shape[:2], 1), depth)], 2)
        g = np.cross(t[:, 1] - t[:, 0], t[:, 2] - t[:, 0])[:, 2] < 0
        t[g] = t[g][:, ::-1]
        ts = [t]
        for r in edges(shape, 0.05):
            a, b = np.c_[r, np.full(len(r), depth)], np.c_[r, np.zeros(len(r))]
            e = np.concatenate([np.stack([a[:-1], b[:-1], b[1:]], 1), np.stack([a[:-1], b[1:], a[1:]], 1)])
            d = r[1:] - r[:-1]
            o = np.stack([d[:, 1], -d[:, 0]], 1)
            m = (r[1:] + r[:-1]) / 2 + o * 1e-3
            o *= np.where(shapely.contains_xy(shape, m[:, 0], m[:, 1]), -1.0, 1.0)[:, None]
            g = np.cross(e[:, 1] - e[:, 0], e[:, 2] - e[:, 0])
            turn = (g[:, :2] * np.concatenate([o, o])).sum(1) < 0
            e[turn] = e[turn][:, ::-1]
            ts.append(e)
        self.add(put(np.concatenate(ts), f), mat, part, 30, both=both, cabin=cabin)

    def lamp(self, at, r, way=(0, 0, -1), part='body', shell='CHROME', light='LED_HIGH', both=False, deep=0.09):
        """Round lamp: bowl, rim, reflector, lens."""
        way = np.array(way, float) / np.linalg.norm(way)
        at = np.array(at, float)
        f = (np.stack([np.cross((0, 1, 0), way), np.cross(way, np.cross((0, 1, 0), way)), way]), at)
        self.add(hoop([(0.004, -deep), (r * 0.45, -deep * 0.93), (r * 0.82, -deep * 0.62), (r * 1.0, -deep * 0.18), (r * 1.03, 0.0), (r * 1.01, 0.010), (r * 0.93, 0.012), (r * 0.91, 0.0)], f, 40), shell, part, 50, both=both)
        self.add(hoop([(r * 0.92, 0.002), (r * 0.66, -deep * 0.34), (r * 0.30, -deep * 0.5), (0.003, -deep * 0.52)], f, 40, True), 'CHROME', part, 60, both=both)
        self.add(put(turned([(0.001, 0.002), (r * 0.30, 0.0), (r * 0.52, -deep * 0.16), (r * 0.54, -deep * 0.30)], 28), f), light, part, both=both)
        if getattr(self, 'lens', True):  # parts that are mounted have no pane: they are not drawn with the glass
            self.add(put(turned([(0.001, 0.0135), (r * 0.55, 0.0110), (r * 0.90, 0.0040), (r * 0.90, 0.0020), (0.001, 0.0100)], 36), f), 'HEADGLASS', part, 60, both=both)


_glyphs = None


def letters(text, height, wide=1.0, gap=0.08):
    """The outline of a word as one shape, its middle at 0."""
    global _glyphs
    from fontTools.pens.recordingPen import DecomposingRecordingPen
    from fontTools.ttLib import TTFont
    if _glyphs is None:
        f = TTFont(os.path.join(e46.ROOT, 'game', 'data', 'fonts', 'strong.ttf'))
        _glyphs = f.getGlyphSet(), f.getBestCmap()
    gs, cmap = _glyphs
    x, all_ = 0, []
    for c in text:
        if c == ' ':
            x += 300
            continue
        pen = DecomposingRecordingPen(gs)
        gs[cmap[ord(c)]].draw(pen)
        shape, ring = shapely.Polygon(), []
        for op, a in pen.value:
            if op == 'moveTo':
                ring = [a[0]]
            elif op == 'lineTo':
                ring.append(a[0])
            elif op in ('qCurveTo', 'curveTo'):
                p = [np.array(ring[-1], float)] + [np.array(q, float) for q in a]
                if op == 'curveTo':
                    for t in np.linspace(0, 1, 9)[1:]:
                        ring.append(tuple((1 - t) ** 3 * p[0] + 3 * t * (1 - t) ** 2 * p[1] + 3 * t * t * (1 - t) * p[2] + t ** 3 * p[3]))
                else:
                    start = p[0]
                    for i in range(1, len(p) - 1):
                        end = p[i + 1] if i == len(p) - 2 else (p[i] + p[i + 1]) / 2
                        for t in np.linspace(0, 1, 7)[1:]:
                            ring.append(tuple((1 - t) ** 2 * start + 2 * t * (1 - t) * p[i] + t * t * end))
                        start = end
            elif op == 'closePath' and len(ring) > 2:
                shape = shape.symmetric_difference(shapely.Polygon(ring).buffer(0))
        b = shape.bounds
        all_.append(shapely.affinity.translate(shape, x - b[0], 0))
        x += b[2] - b[0] + gap * 1000
    s = shapely.union_all(all_)
    x0, y0, x1, y1 = s.bounds
    s = shapely.affinity.translate(s, -(x0 + x1) / 2, -(y0 + y1) / 2)
    k = height / (y1 - y0)
    return shapely.affinity.scale(s, k * wide, k, origin=(0, 0))


def on_skin(shape, s, v):
    """A shape as the viewer sees it -> coordinates of the skin around s, v"""
    return shapely.affinity.translate(shapely.affinity.scale(shape, -1, 1, origin=(0, 0)), s, v)


# ---------------------------------------------------------------- wheels
SPLIT = 0.168  # half of the distance between the twin tyres
OUTER = {'f': 1.235, 'r': 1.245}  # outer side of the tyres
WIDE = 0.305


def centre(w):
    s = -1 if w[1] == 'l' else 1
    return np.array([s * (OUTER[w[0]] - WIDE / 2 if w[0] == 'f' else OUTER['r'] - WIDE / 2 - SPLIT), RADIUS, -AXLE if w[0] == 'f' else AXLE])


def rim_face(front, r):
    """x of the disc of a rim against the middle of the (outer) tyre"""
    k = np.clip((r - 0.10) / 0.155, 0, 1)
    k = k * k * (3 - 2 * k)
    return (0.150 * (1 - k) + 0.062 * k) if front else (-0.085 * (1 - k) + 0.062 * k)


def rim(front, style):
    """Triangles of a rim whose face looks to +x, around 0: list of (triangles, material). style 0: of the factory, 1..3: forged ones"""
    w = WIDE / 2
    a = []
    side = np.array([[0, 0, 1.0], [0, 1.0, 0], [-1.0, 0, 0]])  # z -> x
    bed = [(RIM + 0.012, w * 0.93), (RIM + 0.006, w * 0.97), (RIM - 0.006, w * 0.95), (RIM - 0.014, w * 0.84), (RIM - 0.026, w * 0.72), (RIM - 0.030, w * 0.2), (RIM - 0.030, -w * 0.85), (RIM + 0.008, -w * 0.95), (RIM + 0.012, -w * 0.90),
           (RIM - 0.020, -w * 0.80), (RIM - 0.020, w * 0.70), (RIM - 0.002, w * 0.86), (RIM + 0.012, w * 0.93)]
    a.append((hoop(bed, (np.eye(3), np.zeros(3)), 96) @ np.array([[0, 0, -1.0], [0, 1.0, 0], [1.0, 0, 0]]).T * [1, 1, 1], 'RIM'))
    a[0] = (_face_x(bed), 'RIM')
    e = np.linspace(0, 2 * np.pi, 97)[:-1]
    ring = lambda r, c=(0, 0), n=40: shapely.Point(c).buffer(r, n // 4)
    disc = ring(RIM - 0.024, n=128)
    if style == 0:
        holes = [ring(0.026, (0.205 * np.cos(q), 0.205 * np.sin(q)), 32) for q in np.arange(10) * np.pi / 5]
    elif style == 1:  # five pairs of bars
        bars = [shapely.LineString([(0.05 * np.cos(q), 0.05 * np.sin(q)), (0.28 * np.cos(q + d), 0.28 * np.sin(q + d))]).buffer(0.0125) for q in np.arange(5) * 2 * np.pi / 5 for d in (-0.20, 0.20)]
    elif style == 2:  # Y
        bars = [shapely.LineString([(0.05 * np.cos(q), 0.05 * np.sin(q)), (0.165 * np.cos(q), 0.165 * np.sin(q)), (0.28 * np.cos(q + d), 0.28 * np.sin(q + d))]).buffer(0.0105) for q in np.arange(10) * np.pi / 5 for d in (-0.17, 0.17)]
    else:
        bars = [shapely.Polygon([(0.05 * np.cos(q + 1.2), 0.05 * np.sin(q + 1.2)), (0.05 * np.cos(q - 1.2), 0.05 * np.sin(q - 1.2)), (0.28 * np.cos(q - 0.24), 0.28 * np.sin(q - 0.24)), (0.28 * np.cos(q + 0.24), 0.28 * np.sin(q + 0.24))]) for q in np.arange(5) * 2 * np.pi / 5]
    if style:
        disc = shapely.union_all([*bars, ring(0.152, n=96), disc.difference(ring(RIM - 0.042, n=128))]).intersection(disc).buffer(-0.006).buffer(0.012, 6).buffer(-0.006, 6)
        holes = []
    shape = disc.difference(shapely.union_all(holes)) if holes else disc
    q = tiles(shape, 0.016)
    x = rim_face(front, np.linalg.norm(q, axis=2))
    t = np.concatenate([x[..., None], q], 2)
    g = np.cross(t[:, 1] - t[:, 0], t[:, 2] - t[:, 0])[:, 0] < 0
    t[g] = t[g][:, ::-1]
    a.append((t, 'RIM'))
    deep = 0.030 if style else 0.014
    for r in edges(shape, 0.012):
        f = np.c_[rim_face(front, np.linalg.norm(r, axis=1)), r]
        b = f - [deep, 0, 0]
        t = np.concatenate([np.stack([f[:-1], b[:-1], b[1:]], 1), np.stack([f[:-1], b[1:], f[1:]], 1)])
        d = r[1:] - r[:-1]
        o = np.stack([d[:, 1], -d[:, 0]], 1)
        m = (r[1:] + r[:-1]) / 2 + o * 1e-3
        o *= np.where(shapely.contains_xy(shape, m[:, 0], m[:, 1]), -1.0, 1.0)[:, None]
        turn = (np.cross(t[:, 1] - t[:, 0], t[:, 2] - t[:, 0])[:, 1:] * np.concatenate([o, o])).sum(1) < 0
        t[turn] = t[turn][:, ::-1]
        a.append((t, 'RIM'))
    hub = rim_face(front, np.array(0.05))
    if front:
        a.append((_face_x([(0.088, hub - 0.01), (0.086, hub + 0.030), (0.078, hub + 0.040), (0.040, hub + 0.046), (0.001, hub + 0.047)]), 'CHROME' if style else 'GLOSS'))
    else:
        a.append((_face_x([(0.128, hub - 0.01), (0.124, hub + 0.110), (0.112, hub + 0.140), (0.085, hub + 0.150), (0.060, hub + 0.152), (0.056, hub + 0.166), (0.001, hub + 0.168)]), 'CHROME' if style else 'GLOSS'))
    for k in range(10):
        q = k * np.pi / 5 + 0.314 * (style == 0)
        r = 0.1675 if front or True else 0
        c = np.array([rim_face(front, np.array(r)), r * np.cos(q), r * np.sin(q)])
        a.append((e46.place(turned([(0.0001, -0.004), (0.0205, -0.004), (0.0205, 0.003), (0.0165, 0.006), (0.0160, 0.026), (0.0120, 0.031), (0.0001, 0.032)], 6), c, (1, 0, 0)), 'CHROME'))
    return a


def _face_x(profile, sides=96):
    """Turned skin around the x axis; profile of (radius, x). Seen from outside and from +x."""
    e = np.linspace(0, 2 * np.pi, sides + 1)
    g = np.array([[(x, r * np.cos(q), r * np.sin(q)) for q in e] for r, x in profile])
    a, b, c, d = g[:-1, :-1], g[1:, :-1], g[1:, 1:], g[:-1, 1:]
    t = np.concatenate([np.stack([a, b, c], 2).reshape(-1, 3, 3), np.stack([a, c, d], 2).reshape(-1, 3, 3)])
    p = np.array(profile, float)
    f = np.cross(t[:, 1] - t[:, 0], t[:, 2] - t[:, 0])
    if np.allclose(p[0], p[-1]):  # closed section: signed area tells the side
        area = (p[:-1, 0] * p[1:, 1] - p[1:, 0] * p[:-1, 1]).sum()
        m = t.mean(1)
        i = np.argmax(np.hypot(m[:, 1], m[:, 2]))
        return t[:, ::-1] if f[i, 1:] @ m[i, 1:] < 0 else t
    return t[:, ::-1] if f[:, 0].sum() < 0 else t


def twin(t):
    """The same on both rows of the rear wheel: the outer one."""
    return t + [SPLIT, 0, 0]
