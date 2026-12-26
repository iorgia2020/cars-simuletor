"""Real buildings from the 3D parts that people have mapped in OpenStreetMap (building:part): every window, column and cornice at its measured place.
Turns the parts of one building into triangles with a material and a colour on every corner. Metres; x east, y up, z south, as in the game."""
import numpy as np
import shapely

# must match kMaterial in shaders/landmark.hlsl
MATERIALS = ['plaster', 'marble', 'ashlar', 'glass', 'tiles', 'lead', 'wood', 'concrete', 'metal', 'brick', 'rubble', 'dark', 'gold', 'earth', 'bronze', 'thatch', 'paving', 'white', 'rock', 'cloth', 'lamp', 'water', 'pattern', 'fluted']
M = {n: i for i, n in enumerate(MATERIALS)}
NAMED = dict(white=(244, 243, 240), black=(24, 24, 24), grey=(128, 128, 128), gray=(128, 128, 128), red=(178, 52, 40), brown=(118, 74, 46), beige=(232, 220, 194), yellow=(228, 200, 110),
             green=(48, 104, 60), blue=(52, 88, 160), lightgrey=(208, 208, 208), lightgray=(208, 208, 208), darkgrey=(92, 92, 92), darkgray=(92, 92, 92), orange=(222, 150, 74), silver=(188, 190, 194),
             maroon=(112, 34, 32), cream=(242, 232, 204), pink=(228, 184, 178), darkgreen=(20, 72, 36), lightblue=(170, 200, 226), gold=(212, 168, 60), ivory=(246, 242, 226), sandybrown=(222, 164, 104),
             tan=(206, 178, 138), darkred=(130, 24, 22), lightyellow=(246, 240, 206), khaki=(214, 200, 150), wheat=(236, 218, 180), olive=(116, 116, 48), purple=(110, 60, 120))


def number(v, otherwise=0.0):
    try:
        return float(str(v).replace('m', '').replace(',', '.').strip())
    except ValueError:
        return otherwise


def colour(v, otherwise=None):
    if not v:
        return otherwise
    v = v.strip().lower().split(';')[0].strip()
    if v in NAMED:
        return NAMED[v]
    v = v.lstrip('#')
    try:
        if len(v) == 6:
            return tuple(int(v[i:i + 2], 16) for i in (0, 2, 4))
        if len(v) == 3:
            return tuple(int(c * 2, 16) for c in v)
    except ValueError:
        pass
    return otherwise


class Soup:
    """Triangles: corners, directions, colours 0..255, material, metres along the surface, 0..1 over a pane"""

    def __init__(self):
        self.p, self.n, self.c, self.m, self.u, self.w = [], [], [], [], [], []

    def add(self, p, c, m, n=None, u=None, w=None):
        p = np.asarray(p, float).reshape(-1, 3, 3)
        if not len(p):
            return
        k = len(p)
        if n is None:
            f = np.cross(p[:, 1] - p[:, 0], p[:, 2] - p[:, 0])
            f /= np.maximum(np.linalg.norm(f, axis=1, keepdims=True), 1e-12)
            n = np.repeat(f[:, None], 3, 1)
        n = np.asarray(n, float).reshape(-1, 3, 3)
        if u is None:  # along the surface and up, or seen from above
            f = n.mean(1)
            flat = np.abs(f[:, 1]) > 0.75
            l = np.maximum(np.hypot(f[:, 0], f[:, 2]), 1e-6)
            along = p[..., 0] * (f[:, 2] / l)[:, None] - p[..., 2] * (f[:, 0] / l)[:, None]
            slope = np.where(l > 0.05, l, 1)[:, None]
            u = np.where((flat & (l <= 0.05))[:, None, None], p[..., [0, 2]], np.stack([along, p[..., 1] / np.where(flat, slope[:, 0], 1)[:, None]], -1))
        self.p.append(p)
        self.n.append(n)
        self.c.append(np.broadcast_to(np.asarray(c, float), (k, 3)).copy())
        self.m.append(np.full(k, M[m] if isinstance(m, str) else m))
        self.u.append(np.asarray(u, float).reshape(-1, 3, 2))
        self.w.append(np.zeros((k, 3, 2)) if w is None else np.asarray(w, float).reshape(-1, 3, 2))

    def quad(self, a, b, c, d, col, m, n=None, u=None, w=None):  # counter-clockwise seen from outside
        q = lambda v: None if v is None else [[v[0], v[1], v[2]], [v[0], v[2], v[3]]]
        self.add([[a, b, c], [a, c, d]], col, m, q(n), q(u), q(w))

    def extend(self, other, at=(0, 0, 0), turn=0.0, scale=(1, 1, 1)):
        c, s = np.cos(turn), np.sin(turn)
        r = np.array([[c, 0, s], [0, 1, 0], [-s, 0, c]])
        k = np.asarray(scale, float) * np.ones(3)
        for p, n, col, m, u, w in zip(other.p, other.n, other.c, other.m, other.u, other.w):
            q = n / k
            q /= np.maximum(np.linalg.norm(q, axis=-1, keepdims=True), 1e-9)
            self.p.append((p * k) @ r.T + np.asarray(at, float))
            self.n.append(q @ r.T)
            self.c.append(col)
            self.m.append(m)
            self.u.append(u)
            self.w.append(w)

    def arrays(self):
        return [np.concatenate(v) if v else np.zeros((0, *s)) for v, s in ((self.p, (3, 3)), (self.n, (3, 3)), (self.c, (3,)), (self.m, ()), (self.u, (3, 2)), (self.w, (3, 2)))]


def triangles(poly):
    """Triangles (n, 3, 2) of a polygon with holes, clockwise in x, z: seen from above their upper side is outside"""
    if poly.is_empty or poly.area < 1e-5:
        return np.zeros((0, 3, 2))
    try:
        t = shapely.get_parts(shapely.constrained_delaunay_triangles(poly))
    except shapely.errors.GEOSException:
        q = shapely.set_precision(poly.buffer(0), 0.004)
        try:
            t = shapely.get_parts(shapely.constrained_delaunay_triangles(q))
        except shapely.errors.GEOSException:
            t = [v for v in shapely.get_parts(shapely.delaunay_triangles(q)) if q.contains(v.centroid)]
    if not len(t):
        return np.zeros((0, 3, 2))
    c = np.array([np.asarray(v.exterior.coords)[:3] for v in t])
    a = (c[:, 1, 0] - c[:, 0, 0]) * (c[:, 2, 1] - c[:, 0, 1]) - (c[:, 1, 1] - c[:, 0, 1]) * (c[:, 2, 0] - c[:, 0, 0])
    c[a > 0] = c[a > 0][:, ::-1]
    return c[np.abs(a) > 1e-7]


def box_of(poly):
    """Middle, direction of the long side, half length, half width"""
    r = poly.minimum_rotated_rectangle
    if r.geom_type != 'Polygon':
        c = np.asarray(poly.centroid.coords)[0]
        return c, np.array([1.0, 0]), 0.1, 0.1
    c = np.asarray(r.exterior.coords)[:4]
    a, b = c[1] - c[0], c[2] - c[1]
    la, lb = np.linalg.norm(a), np.linalg.norm(b)
    m = c.mean(0)
    return (m, a / max(la, 1e-9), la / 2, lb / 2) if la >= lb else (m, b / max(lb, 1e-9), lb / 2, la / 2)


def is_round(ring):
    q = np.asarray(ring.coords)[:-1]
    if len(q) < 8:
        return None
    c = q.mean(0)
    r = np.hypot(*(q - c).T)
    return (c, r.mean()) if r.min() > 0.1 and r.max() / r.min() < 1.10 else None


def shaft(s, at, r, y0, y1, col, m, order='doric', detail=2, echinus=True):
    """A Greek column: narrower at the top, with a capital; the shader hollows the flutes between two edges. detail 0 .. 2"""
    h, C = y1 - y0, np.asarray(at, float)
    flutes = 20 if order == 'doric' else 24
    plain = order == 'plain'
    seg = [8, 12, 20 if plain else flutes][detail]
    top = 0.94 if plain else (0.80 if order == 'doric' else 0.86)
    cap_ = 0 if not echinus or plain else (0.55 * r if order == 'doric' else 1.0 * r)
    base = 0 if order in ('doric', 'plain') or detail == 0 else 0.5 * r
    f = np.linspace(0, 1, [2, 2, 5][detail])
    ys, rs = y0 + base + (h - base - cap_) * f, r * (1 - (1 - top) * f) * (1 + 0.012 * np.sin(np.pi * f) * (order == 'doric'))
    w = np.linspace(0, 2 * np.pi, seg + 1)
    o = np.stack([np.cos(w), np.zeros(seg + 1), np.sin(w)], -1)
    P = np.stack([np.stack([C[0] + np.cos(w) * q, np.full(seg + 1, y), C[1] + np.sin(w) * q], -1) for y, q in zip(ys, rs)])
    N, U = np.stack([o] * len(ys)), np.stack([np.stack([w * r, np.full(seg + 1, y)], -1) for y in ys])
    W = np.stack([np.stack([np.arange(seg + 1) * (flutes / seg), np.full(seg + 1, 0.0 if plain else 1.0)], -1)] * len(ys))
    i, j = (v.ravel() for v in np.meshgrid(np.arange(len(ys) - 1), np.arange(seg), indexing='ij'))
    t = lambda X: np.concatenate([np.stack([X[i, j], X[i + 1, j], X[i + 1, j + 1]], 1), np.stack([X[i, j], X[i + 1, j + 1], X[i, j + 1]], 1)])
    s.add(t(P), col, m if plain or M.get('fluted') is None else 'fluted', t(N), t(U), t(W))
    turn = [6, 10, 20][detail]
    if cap_ and order == 'doric':
        q = [(r * top, y1 - cap_), (r * top * 1.08, y1 - cap_ * 0.75), (r * 1.13, y1 - cap_ * 0.18), (r * 1.15, y1)]
        lathe(s, C, q if detail else [q[0], q[-1]], col, m, turn)
    elif cap_:  # leaves or volutes: a bell with a wider upper part
        q = [(r * top, y1 - cap_), (r * top * 1.12, y1 - cap_ * 0.92), (r * top * 0.98, y1 - cap_ * 0.82), (r * 1.06, y1 - cap_ * 0.35), (r * 1.22, y1 - cap_ * 0.12), (r * 1.2, y1)]
        lathe(s, C, q if detail == 2 else [q[0], q[3], q[-1]], col, m, turn)
        if order == 'ionic' and detail == 2:
            for a in (-1, 1):
                for b in (-1, 1):
                    drum(s, (C[0] + a * r, y1 - cap_ * 0.52, C[1] + b * r * 0.72), r * 0.34, r * 0.5, col, m, 10)
    if base:
        q = [(r * 1.30, y0), (r * 1.34, y0 + base * 0.20), (r * 1.10, y0 + base * 0.5), (r * 1.18, y0 + base * 0.75), (r * 1.02, y0 + base)]
        lathe(s, C, q if detail == 2 else [q[0], q[-1]], col, m, turn)


def lathe(s, at, profile, col, m, seg=24, smooth=True, squeeze=None):
    """profile: radius, height from below; turned around an upright axis at (x, z)"""
    q = np.asarray(profile, float)
    w = np.linspace(0, 2 * np.pi, seg + 1)
    d = np.diff(q, axis=0)
    nn = np.c_[d[:, 1], -d[:, 0]] / np.maximum(np.hypot(*d.T), 1e-9)[:, None]
    for i in range(len(d)):
        if q[i, 0] < 1e-6 and q[i + 1, 0] < 1e-6:
            continue
        n0 = n1 = nn[i]
        if i and nn[i] @ nn[i - 1] > 0.8:
            n0 = nn[i] + nn[i - 1]
        if i + 1 < len(d) and nn[i] @ nn[i + 1] > 0.8:
            n1 = nn[i] + nn[i + 1]
        n0, n1 = n0 / np.linalg.norm(n0), n1 / np.linalg.norm(n1)
        ring = lambda r, y: np.stack([at[0] + np.cos(w) * r, np.full(seg + 1, y), at[1] + np.sin(w) * r], -1)
        look = lambda n: np.stack([np.cos(w) * n[0], np.full(seg + 1, n[1]), np.sin(w) * n[0]], -1)
        A, B, NA, NB = ring(*q[i]), ring(*q[i + 1]), look(n0), look(n1)
        j = np.arange(seg)
        s.add(np.concatenate([np.stack([A[j], B[j], B[j + 1]], 1), np.stack([A[j], B[j + 1], A[j + 1]], 1)]), col, m,
              np.concatenate([np.stack([NA[j], NB[j], NB[j + 1]], 1), np.stack([NA[j], NB[j + 1], NA[j + 1]], 1)]))


def drum(s, at, r, length, col, m, seg=16, axis=(0, 0, 1)):
    """A lying cylinder"""
    a = np.asarray(axis, float)
    x = np.cross([0, 1, 0], a)
    x /= np.linalg.norm(x)
    y = np.array([0, 1.0, 0])
    w = np.linspace(0, 2 * np.pi, seg + 1)
    o = np.outer(np.cos(w), x) + np.outer(np.sin(w), y)
    A, B = np.asarray(at) + o * r - a * length / 2, np.asarray(at) + o * r + a * length / 2
    j = np.arange(seg)
    s.add(np.concatenate([np.stack([A[j], A[j + 1], B[j + 1]], 1), np.stack([A[j], B[j + 1], B[j]], 1)]), col, m, np.concatenate([np.stack([o[j], o[j + 1], o[j + 1]], 1), np.stack([o[j], o[j + 1], o[j]], 1)]))
    for e, n, f in ((A, -a, 1), (B, a, -1)):
        c = np.broadcast_to(e.mean(0), (seg, 3))
        t = np.stack([c, e[j + 1], e[j]] if f > 0 else [c, e[j], e[j + 1]], 1)
        s.add(t, col, m, np.broadcast_to(n, t.shape))


def walls(s, ring, y0, y1, col, m, outer=True, top=None, pane=False):
    """Upright walls over a closed ring (n, 2); top: height of the wall at every corner"""
    q = np.asarray(ring, float)
    if np.hypot(*(q[0] - q[-1])) < 1e-6:
        q = q[:-1]
    area = np.sum(q[:, 0] * np.roll(q[:, 1], -1) - np.roll(q[:, 0], -1) * q[:, 1])
    if (area > 0) != outer:  # with z to the south an area above 0 runs clockwise seen from above
        q = q[::-1]
        top = None if top is None else np.asarray(top)[::-1]
    k = len(q)
    t = np.full(k, y1) if top is None else np.asarray(top, float)
    d = np.roll(q, -1, 0) - q
    l = np.maximum(np.hypot(*d.T), 1e-9)
    n = np.c_[d[:, 1], -d[:, 0]] / l[:, None]
    # short edges that hardly turn belong to a curve
    soft = np.einsum('ij,ij->i', n, np.roll(n, -1, 0)) > 0.80
    small = (l < 2.6) & (np.roll(l, -1) < 2.6) & soft & (k >= 8)
    at = 0.0
    P, N, U, W = [], [], [], []
    for i in range(k):
        j = (i + 1) % k
        if l[i] < 1e-4:
            continue
        na = n[i] + n[i - 1] if small[i - 1] else n[i]
        nb = n[i] + n[j] if small[i] else n[i]
        na, nb = na / np.linalg.norm(na), nb / np.linalg.norm(nb)
        a, b, c, e = (q[i][0], y0, q[i][1]), (q[j][0], y0, q[j][1]), (q[j][0], t[j], q[j][1]), (q[i][0], t[i], q[i][1])
        f, g = (na[0], 0, na[1]), (nb[0], 0, nb[1])
        P += [[a, e, c], [a, c, b]]
        N += [[f, f, g], [f, g, g]]
        U += [[(at, y0), (at, t[i]), (at + l[i], t[j])], [(at, y0), (at + l[i], t[j]), (at + l[i], y0)]]
        W += [[(0, 0), (0, 1), (1, 1)], [(0, 0), (1, 1), (1, 0)]]
        at += l[i]
    if P:
        P = np.array(P)
        ok = np.linalg.norm(np.cross(P[:, 1] - P[:, 0], P[:, 2] - P[:, 0]), axis=1) > 1e-6
        s.add(P[ok], col, m, np.array(N)[ok], np.array(U)[ok], np.array(W)[ok] if pane else None)


def cap(s, poly, y, col, m, up=True):
    t = triangles(poly)
    if len(t):
        p = np.stack([t[..., 0], np.full(t.shape[:2], y), t[..., 1]], -1)
        s.add(p if up else p[:, ::-1], col, m)


def heights(shape, poly, rise, direction, across):
    """Height of a roof above its lower edge at x, z, and the places where it folds: list of (point, direction of the fold)"""
    c, u, hu, hv = box_of(poly)
    if across:
        u, hu, hv = np.array([-u[1], u[0]]), hv, hu
    v = np.array([-u[1], u[0]])
    if shape in ('skillion', 'round_skillion') and direction is not None:  # the direction it looks to, degrees from north
        a = np.radians(direction)
        down = np.array([np.sin(a), -np.cos(a)])
        xy = np.asarray(poly.exterior.coords) @ down
        lo, hi = xy.min(), xy.max()
        if shape == 'skillion':
            return (lambda p: rise * (hi - p @ down) / max(hi - lo, 1e-6)), []
        f = lambda p: rise * np.sqrt(np.clip(1 - ((p @ down - lo) / max(hi - lo, 1e-6)) ** 2, 0, 1))
        return f, [(down * (lo + (hi - lo) * k), v if False else np.array([-down[1], down[0]])) for k in (0.35, 0.6, 0.78, 0.9, 0.97)]
    if shape == 'skillion':
        return (lambda p: rise * np.clip(((p - c) @ v / max(hv, 1e-6) + 1) / 2, 0, 1)), []
    if shape in ('gabled', 'gambrel', 'saltbox'):
        return (lambda p: rise * np.clip(1 - np.abs((p - c) @ v) / max(hv, 1e-6), 0, 1)), [(c, u)]
    if shape == 'round':
        f = lambda p: rise * np.sqrt(np.clip(1 - ((p - c) @ v / max(hv, 1e-6)) ** 2, 0, 1))
        cuts = [0] if hv < 0.6 else [-0.92, -0.75, -0.5, -0.25, 0, 0.25, 0.5, 0.75, 0.92]
        return f, [(c + v * hv * k, u) for k in (cuts if hv >= 0.6 else [-0.8, -0.4, 0, 0.4, 0.8])]
    if shape in ('hipped', 'half-hipped', 'mansard', 'side_hipped'):
        e = max(hu - hv, 0)
        f = lambda p: rise * np.clip(np.minimum(1 - np.abs((p - c) @ v) / max(hv, 1e-6), (hu - np.abs((p - c) @ u)) / max(hv, 1e-6)), 0, 1)
        d1, d2 = (u + v) / np.sqrt(2), (u - v) / np.sqrt(2)
        return f, [(c, u), (c + u * e, d1), (c + u * e, d2), (c - u * e, d1), (c - u * e, d2)]
    return None, []


def split(poly, folds):
    out = [poly]
    x0, y0, x1, y1 = poly.bounds
    far = np.hypot(x1 - x0, y1 - y0) + 1
    for p, d in folds:
        line = shapely.LineString([p - d * far, p + d * far])
        out = [g for q in out for g in shapely.get_parts(shapely.ops.split(q, line)) if g.geom_type == 'Polygon' and g.area > 1e-6] if out else out
    return out


import shapely.ops  # noqa: E402


def part(s, poly, y0, y1, wall, roof, shape='flat', rise=0.0, direction=None, across=False, order=None, detail=2, bottom=True, pane=False):
    """One part: wall and roof are (colour, material)"""
    shape = (shape or 'flat').strip()
    if rise <= 0.01 or shape in ('flat', 'many', 'no'):
        shape, rise = 'flat', 0.0
    round_ = is_round(poly.exterior) if not poly.interiors else None
    if order and round_ and 0.12 < round_[1] < 1.6 and y1 - y0 > 5 * round_[1] and shape == 'flat':
        shaft(s, round_[0], round_[1], y0, y1, *wall, order, detail)
        cap(s, poly, y1, wall[0], wall[1])
        return
    base = max(y1 - rise, y0)
    if shape in ('dome', 'onion', 'cone', 'pyramidal') and (round_ or shape in ('dome', 'onion', 'cone') or len(poly.exterior.coords) > 4):
        ring = np.asarray(poly.exterior.coords)[:-1]
        c = np.asarray(poly.centroid.coords)[0]
        if base > y0 + 0.02:
            walls(s, poly.exterior.coords, y0, base, *wall)
        if shape in ('cone', 'pyramidal'):
            f = [(1, 0), (0, 1)]
        elif shape == 'onion':
            f = [(1, 0), (1.16, 0.16), (1.14, 0.30), (0.92, 0.48), (0.55, 0.64), (0.26, 0.76), (0.10, 0.88), (0, 1)]
        else:
            f = [(np.cos(a), np.sin(a)) for a in np.linspace(0, np.pi / 2, 9 if detail == 2 else 6)]
        if round_:
            lathe(s, round_[0], [(k * round_[1], base + h * (y1 - base)) for k, h in f], *roof, seg=36 if detail == 2 else 16)
        else:
            a = np.sum(ring[:, 0] * np.roll(ring[:, 1], -1) - np.roll(ring[:, 0], -1) * ring[:, 1])
            ring = ring if a > 0 else ring[::-1]
            for (k0, h0), (k1, h1) in zip(f[:-1], f[1:]):
                A, B = c + (ring - c) * k0, c + (ring - c) * k1
                for i in range(len(ring)):
                    j = (i + 1) % len(ring)
                    a, b, d, e = [(q[0], base + h * (y1 - base), q[1]) for q, h in ((A[i], h0), (B[i], h1), (B[j], h1), (A[j], h0))]
                    s.add([[a, b, d], [a, d, e]] if k1 > 1e-6 else [[a, b, e]], *roof)
        if bottom and y0 > 0.3:
            cap(s, poly, y0, wall[0], wall[1], up=False)
        return
    f, folds = heights(shape, poly, rise, direction, across) if shape != 'flat' else (None, [])
    if f is None:
        for r in [poly.exterior, *poly.interiors]:
            walls(s, r.coords, y0, y1, *wall, outer=r is poly.exterior, pane=pane)
        cap(s, poly, y1, *roof)
    else:
        pieces = split(poly, folds)
        for g in pieces:
            t = triangles(g)
            p = np.stack([t[..., 0], base + f(t), t[..., 1]], -1)
            s.add(p, *roof)
        rings = shapely.unary_union(pieces) if len(pieces) > 1 else poly
        cuts = [shapely.LineString([a - d * 999, a + d * 999]) for a, d in folds]
        for r, outer in [(poly.exterior, True), *[(i, False) for i in poly.interiors]]:
            q = np.asarray(r.coords)[:-1]
            pts = []
            for i in range(len(q)):  # a corner more where the roof folds
                a, b = q[i], q[(i + 1) % len(q)]
                pts.append(a)
                seg = shapely.LineString([a, b])
                at = sorted(seg.project(x) for l in cuts for x in shapely.get_parts(seg.intersection(l)) if x.geom_type == 'Point')
                pts += [np.asarray(seg.interpolate(x).coords)[0] for x in at if 0.004 < x < seg.length - 0.004]
            pts = np.array(pts)
            walls(s, np.vstack([pts, pts[:1]]), y0, y1, *wall, outer=outer, top=base + f(pts))
        del rings
    if bottom and y0 > 0.3:
        cap(s, poly, y0, wall[0], wall[1], up=False)
