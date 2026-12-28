"""Doors and hoods of the simple cars: cuts them out of the body where the model has them in one piece, gives them a thickness and a frame, and puts an engine
below the hood. build_traffic.py calls split() before the cabin is made and finish() after it."""
import numpy as np
import shapely
from scipy.spatial import cKDTree

import raytrace
from meshkit import rounded, unit
from traffic_cabin import ALU, CHROME, GLOSS, PLASTIC, RUBBER, Cabin, Face, finish as listed, smooth_line
from traffic_repair import compact, pieces

LIDS = {'door_l': 6, 'door_r': 7, 'hood': 8, 'rdoor_l': 9, 'rdoor_r': 10, 'trunk': 11, 'trunk_l': 13, 'lamp_r_t': 11, 'lamp_r_u': 13}  # numbers in the alpha of the corners, must match turnLid in shaders/prop.hlsl
KEEP = 12  # parts of the body that show only when something stands open

SIGN = {'c3': 'eng_c3', 'micra': 'eng_micra', 'leon': 'eng_leon', 'a2': 'eng_a2', 'gran': 'eng_gran', 'minis': 'eng_mini', 'mini21': 'eng_mini', 'niro': 'eng_niro', 'tt': 'eng_tt', 'beetle': 'eng_beetle', 'ccc': 'eng_ccc',
        'etron': 'eng_etron', 'tesla': 'eng_tesla', 'patrol': 'eng_patrol', 'wrangler': 'eng_jeep'}
both = lambda q: q + [(-x, z) for x, z in q[::-1]]
# hoods that are one piece with the body: outline from above, right half from the front to the rear
HOOD = {'c3': both([(.40, -1.632), (.505, -1.625), (.535, -1.57), (.603, -.985)]), 'micra': both([(.36, -1.69), (.43, -1.67), (.505, -1.45), (.600, -.932)]),
        'leon': both([(.40, -1.872), (.547, -1.80), (.640, -.93), (.640, -.915)]), 'gran': both([(.30, -1.905), (.362, -1.872), (.70, -1.665), (.755, -1.585), (.79, -1.37), (.785, -1.10), (.74, -.99)]),
        'beetle': both([(.37, -1.80), (.45, -1.68), (.575, -1.25), (.585, -1.10)])}
# doors that are one piece with the body: outline from the side (length, height)
DOOR = {'wrangler': [(-.24, .715), (.57, .715), (.60, .745), (.665, 1.10), (.695, 1.225), (.775, 1.692), (-.045, 1.692), (-.245, 1.235)],
        'gran': [(-.885, .283), (.165, .283), (.165, .80), (.200, .93), (.262, 1.035), (.340, 1.447), (.15, 1.436), (.0, 1.416), (-.42, 1.275), (-.90, .955)],
        'a2': [(-.66, 1.018), (.265, 1.032), (.345, 1.445), (.05, 1.447), (-.36, 1.347), (-.53, 1.06)],
        'etron': [(-.88, 1.115), (.235, 1.172), (.325, 1.55), (.0, 1.535), (-.35, 1.435), (-.62, 1.285)]}
REAR = {'a2': [(.268, 1.035), (1.06, 1.047), (.985, 1.372), (.60, 1.435), (.347, 1.446)], 'gran': [(.168, .288), (.735, .292), (.93, .60), (1.05, .72), (1.25, .83), (1.322, .92), (1.315, 1.07), (1.245, 1.416), (.36, 1.448), (.265, 1.035), (.203, .93), (.168, .80)],
        'c3': [(.197, .335), (.835, .335), (.845, .43), (.90, .60), (.99, .73), (1.115, .80), (1.115, .985), (1.04, 1.15), (.93, 1.385), (.60, 1.425), (.335, 1.42), (.25, 1.0), (.205, .72)],
        'etron': [(.197, .40), (.57, .402), (.99, .60), (1.12, .76), (1.29, .90), (1.345, 1.08), (1.31, 1.195), (1.09, 1.515), (.72, 1.535), (.335, 1.535), (.262, 1.185), (.205, 1.0)]}


def carve(p, n, uv, t, poly, axes, take):
    """Cuts triangles along the outline of a polygon seen along one axis. take: which triangles are asked at all. Returns the corners and what is inside and outside"""
    shape = shapely.Polygon(poly)
    ring = np.array(shape.exterior.coords)
    ask, rest = t[take], t[~take]
    p, n, uv = [np.asarray(x, float) for x in (p, n, uv)]
    for a, b in zip(ring[:-1], ring[1:]):
        q = p[ask][:, :, axes]
        d = np.array([-(b - a)[1], (b - a)[0]]) / np.linalg.norm(b - a)
        h = (q - a) @ d
        lo, hi = np.minimum(a, b) - 1e-6, np.maximum(a, b) + 1e-6
        near = (q.min(1) <= hi).all(1) & (q.max(1) >= lo).all(1)
        cut = near & (h.min(1) < -5e-4) & (h.max(1) > 5e-4)
        if not cut.any():
            continue
        keep, c, hc = ask[~cut], ask[cut], h[cut]
        alone = np.where((np.sign(hc) == np.sign(hc.sum(1, keepdims=True))).sum(1) == 1, 0, 0)
        s = hc > 0
        one = np.where(s.sum(1) == 1, np.argmax(s, 1), np.argmin(s, 1))  # the corner alone on its side
        i = np.arange(len(c))
        A, B, C = c[i, one], c[i, (one + 1) % 3], c[i, (one + 2) % 3]
        ha, hb, hc_ = hc[i, one], hc[i, (one + 1) % 3], hc[i, (one + 2) % 3]
        u, v = (ha / (ha - hb))[:, None], (ha / (ha - hc_))[:, None]
        m = len(p)
        mix = lambda x: np.r_[x, x[A] * (1 - u) + x[B] * u, x[A] * (1 - v) + x[C] * v]
        p, n, uv = mix(p), mix(n), mix(uv)
        U, V = m + i, m + len(c) + i
        ask = np.r_[keep, np.c_[A, U, V], np.c_[U, B, C], np.c_[U, C, V]]
    c = p[ask].mean(1)[:, axes]
    inside = shapely.contains_xy(shape, c[:, 0], c[:, 1])
    n /= np.maximum(np.linalg.norm(n, axis=1, keepdims=True), 1e-9)
    return p, n, uv, ask[inside], np.r_[rest, ask[~inside]]


def boxes(p, t):
    k = pieces(p, t)
    for i in np.unique(k):
        q = p[t[k == i]].reshape(-1, 3)
        yield k == i, q.min(0), q.max(0)


def split(car, parts):
    """Every triangle gets to its lid: groups door_l, door_r, rdoor_l, rdoor_r, hood"""
    out = []
    for g, m, *x in parts:
        if car == 'gran':
            g = {'door_r': 'rdoor_r'}.get(g, g)
        out.append((g.replace('mirror', 'door') if g.startswith('mirror') else g, m, *x))
    parts, out = out, []

    def cutting(poly, axes, name, take):
        nonlocal parts
        new = []
        for g, m, p, n, uv, t in parts:
            if g not in ('body', 'glass_f', 'glass_r') or m == 'plate' or m.startswith('c:'):  # not the seats
                new.append((g, m, p, n, uv, t))
                continue
            k = take(m, p[t], n[t].mean(1))
            if not k.any():
                new.append((g, m, p, n, uv, t))
                continue
            p, n, uv, a, b = carve(p, n, uv, t, poly, axes, k)
            for q, group in ((a, name), (b, g)):
                if len(q):
                    new.append((group, m) + compact(p, n, uv, q))
        parts = new
    if car in HOOD:
        z1 = max(z for x, z in HOOD[car])
        cutting(HOOD[car], [0, 2], 'hood', lambda m, q, n: (n[:, 1] > 0.12) & (q[:, :, 1].min(1) > 0.62) & (m == 'paint') & (q[:, :, 2].min(1) < z1))
    if car == 'wrangler':
        cutting([(-1.492, 1.012), (-.452, 1.070), (-.352, 1.30), (-.352, 1.6), (-1.492, 1.6)], [2, 1], 'hood', lambda m, q, n: (np.abs(q[:, :, 0]).max(1) < 0.80) & ((m == 'paint') | (np.ptp(q, axis=1).max(1) < 0.12)) & (q[:, :, 1].max(1) < 1.32))
        top, new = [(-.606, -1.6), (.606, -1.6), (.606, -1.49), (.757, -.35), (.757, -.3), (-.757, -.3), (-.757, -.35), (-.606, -1.49)], []
        for g, m, p, n, uv, t in parts:  # not the tops of the wings
            if g == 'hood':
                p, n, uv, a, b = carve(p, n, uv, t, top, [0, 2], np.ones(len(t), bool))
                new += [(x, m) + compact(p, n, uv, q) for x, q in (('hood', a), ('body', b)) if len(q)]
            else:
                new.append((g, m, p, n, uv, t))
        parts = new
    for table, name in ((DOOR, 'door'), (REAR, 'rdoor')):
        if car in table:
            for s, side in ((-1, '_l'), (1, '_r')):
                cutting(table[car], [2, 1], name + side, lambda m, q, n: ((q[:, :, 0] * s).min(1) > (0.42 if car != 'wrangler' else 0.55)) & (np.abs(n[:, 0]) > 0.25) & (q[:, :, 2].max(1) > table[car][0][0] - 0.5))
    # frames of windows, panes and signs that the model counts to the body
    lids = {}
    for g, m, p, n, uv, t in parts:
        if m == 'paint' and g in LIDS:
            q = p[t].reshape(-1, 3)
            a, b = lids.get(g, (q.min(0), q.max(0)))
            lids[g] = np.minimum(a, q.min(0)), np.maximum(b, q.max(0))
    cover = outline(parts, 'hood', [0, 2]).buffer(-0.012) if 'hood' in lids and car != 'minis' else None
    skins = {k: Skin(parts, k, [0, 2] if k == 'hood' else [2, 1], 1 if k == 'hood' else 0) for k in lids}
    for g, m, p, n, uv, t in parts:
        if g == 'hood' and cover is not None and m != 'paint':  # rings of lamps and grilles that were counted to the hood
            for k, lo, hi in boxes(p, t):
                c = (lo + hi) / 2
                on = shapely.box(lo[0], lo[2], hi[0], hi[2]).intersection(cover.buffer(0.03)).area > 0.93 * max((hi[0] - lo[0]) * (hi[2] - lo[2]), 1e-9)
                out.append(('hood' if on else 'body', m) + compact(p, n, uv, t[k]))
            continue
        if g != 'body' or m == 'plate' or m.startswith('c:'):
            out.append((g, m, p, n, uv, t))
            continue
        left = np.ones(len(t), bool)
        for k, lo, hi in boxes(p, t):
            if m == 'paint' and not ((hi - lo).max() < 0.36 and lo[1] > 0.84 and np.abs(p[t[k]][:, :, 0]).min() > 0.5 and hi[2] < 1.2 and lo[2] > -1.0):
                continue
            for name, (a, b) in lids.items():
                if name == 'hood':
                    if car == 'minis' or (hi - lo).max() > 0.6 or not cover.contains(shapely.box(lo[0], lo[2], hi[0], hi[2])):
                        continue
                    ok = lo[0] > a[0] and hi[0] < b[0] and lo[2] > a[2] + 0.01 and hi[2] < b[2] - 0.03 and lo[1] > a[1] - 0.02 and hi[1] < b[1] + 0.06
                else:
                    s = 1 if name.endswith('r') else -1
                    ok = (np.array([lo[0], hi[0]]) * s).min() > 0.44 and lo[2] > a[2] - 0.05 and hi[2] < b[2] + 0.12 and lo[1] > a[1] - 0.02 and hi[1] < 1.80 and (hi - lo)[2] < (b - a)[2] + 0.12
                    ok = ok and not (car in ('tt', 'beetle', 'leon', 'minis', 'mini21', 'ccc') and hi[2] > b[2] + 0.03) and (lo[2] + hi[2]) / 2 < b[2]
                if ok:  # it lies on the lid, not somewhere behind it
                    c = (lo + hi) / 2
                    ok = hi[1] > skins[name].at(c[0], c[2]) - 0.02 if name == 'hood' else c[1] > b[1] - 0.1 or abs(c[0] - skins[name].at(c[2], c[1], s)) < 0.14
                    ok = ok and not (car == 'tesla' and name != 'hood' and (hi - lo)[1] > 0.45 and (hi - lo)[2] < 0.35)
                if ok:
                    out.append((name, m) + compact(p, n, uv, t[k]))
                    left &= ~k
                    break
        if left.any():
            out.append((g, m) + compact(p, n, uv, t[left]))
    if car == 'minis':  # the hood of the Mini with its wings, stripes and scoop
        parts, out = out, []
        for g, m, p, n, uv, t in parts:
            if g == 'body' and m not in ('plate', 'lens', 'glass'):
                hood = np.zeros(len(t), bool)
                for k, lo, hi in boxes(p, t):
                    if (abs(lo[0]) < 0.14 and abs(hi[0]) < 0.14 and lo[1] > 0.70 and lo[2] > -1.92 and hi[2] < -1.70) or hi[2] < -0.72 and lo[2] > -1.905 and lo[1] > (0.58 if m == 'paint' else 0.72) and hi[2] - lo[2] < 1.2 and not (m == 'chrome' and abs(lo[0] + hi[0]) > 0.5 and hi[2] - lo[2] < 0.5) and not (m == 'black' and (hi[2] > -0.86 or abs(lo[0] + hi[0]) > 1.0)):
                        hood |= k
                for k, name in ((hood, 'hood'), (~hood, 'body')):
                    if k.any():
                        out.append((name, m) + compact(p, n, uv, t[k]))
            else:
                out.append((g, m, p, n, uv, t))
    parts, out = out, []
    top = Skin(parts, 'hood', [0, 2], 1)
    under = outline(parts, 'hood', [0, 2]).buffer(-0.02)
    front = under.bounds[1] + 0.05
    for i, (g, m, p, n, uv, t) in enumerate(parts):  # covers of the model below the hood make room for the engine
        if g == 'body' and m not in ('paint', 'plate', 'lens', 'glass'):
            q = p[t]
            k = shapely.contains_xy(under, q[:, :, 0], q[:, :, 2]).all(1) & (q[:, :, 2].min(1) > front) & (q[:, :, 1].min(1) > 0.45)
            for j in np.nonzero(k)[0]:
                k[j] = all(v[1] < top.at(v[0], v[2]) - 0.025 for v in q[j])
            if car == 'tesla' and m == 'black':
                k |= (np.abs(q[:, :, 0]) < 0.6).all(1) & (q[:, :, 1] > 0.55).all(1) & (q[:, :, 2] < -1.15).all(1) & (np.abs(q[:, 0] - q[:, 1]).max(1) > 0.10)
            parts[i] = (g, m) + (compact(p, n, uv, t[~k]) if (~k).any() else (p[:1], n[:1], uv[:1], t[:0]))
    for g, m, p, n, uv, t in parts:
        if g == 'hood' and m == 'paint':
            c = p[t].mean(1)
            deep = np.array([top.at(a, b) for a, b in c[:, [0, 2]]]) - c[:, 1]
            f = np.cross(p[t[:, 1]] - p[t[:, 0]], p[t[:, 2]] - p[t[:, 0]])
            up = f[:, 1] / np.maximum(np.linalg.norm(f, axis=1), 1e-12)
            low = deep > (0.012 if car not in HOOD else 0.05)
            body = low if car in HOOD else np.zeros(len(t), bool)
            t, back = t[~(low & (up < 0.3)) & ~body] if car not in ('minis', 'mini21', 'wrangler') else t, t[body]
            if len(back):
                out.append(('body', m) + compact(p, n, uv, back))
        if g.startswith(('door', 'rdoor')) and m == 'paint':  # inner sheets of the model would stand in front of the new trim
            c, s = p[t].mean(1), -1 if g.endswith('l') else 1
            out_ = np.array([skins[g].at(a, b, s) for a, b in c[:, [2, 1]]]) if g in skins else c[:, 0]
            t = t[(out_ - c[:, 0]) * s < 0.05]
        if car == 'gran' and g == 'body' and m in ('paint', 'black', 'chrome') and len(t):  # threads of the model across the open doors
            hole = shapely.union_all([shapely.Polygon(DOOR['gran']).buffer(-.02), shapely.Polygon(REAR['gran']).buffer(-.02)])
            c = p[t].mean(1)
            t = t[~(shapely.contains_xy(hole, c[:, 2], c[:, 1]) & (np.abs(c[:, 0]) > .58))]
        if g.startswith('door') and car == 'wrangler' and m == 'paint':  # the frame of the windscreen stays
            k = p[t].mean(1)[:, 1] > 1.25
            if k.any():
                out.append(('body', m) + compact(p, n, uv, t[k]))
            t = t[~k]
        if len(t):
            out.append((g, m) + compact(p, n, uv, t))
    return out


def lamps_below(parts):
    """The paint below the glass of the rear lamps becomes the lamp (Audi TT)"""
    cover = [(g, m, p, n, uv, t[(p[t].mean(1)[:, 2] > 1.2) & (p[t].mean(1)[:, 1] > 0.55) & (p[t].mean(1)[:, 1] < 0.95) & (np.abs(p[t].mean(1)[:, 0]) > 0.35)]) for g, m, p, n, uv, t in parts if m in ('lens', 'lens_r', 'glass') and not g.startswith(('door', 'glass'))]
    out = []
    for s in (-1, 1):
        q = [(('x', 'paint') + (p, n, uv, t[p[t].mean(1)[:, 0] * s > 0])) for g, m, p, n, uv, t in cover]
        q = [x for x in q if len(x[5])]
        if not q:
            return parts
        shape = np.array(outline(q, 'x', [0, 1]).exterior.coords)[:-1]
        new = []
        for g, m, p, n, uv, t in parts:
            k = (p[t][:, :, 2].min(1) > 1.2) & (p[t].mean(1)[:, 0] * s > 0) if m == 'paint' else np.zeros(len(t), bool)
            if k.any():
                p, n, uv, a, b = carve(p, n, uv, t, shape, [0, 1], k)
                new += [(x, y) + compact(p, n, uv, z) for x, y, z in (('lamp_r_' + 'lxr'[s + 1], 'led_r', a), (g, m, b)) if len(z)]
            else:
                new.append((g, m, p, n, uv, t))
        parts = new
    return parts


def outline(parts, name, axes, skin=('paint',)):
    """Edge of a lid seen along one axis"""
    q = [p[t][:, :, axes] for g, m, p, n, uv, t in parts if g == name and m in skin]
    q = np.concatenate(q)
    a = q[:, 1] - q[:, 0]
    b = q[:, 2] - q[:, 0]
    q = q[np.abs(a[:, 0] * b[:, 1] - a[:, 1] * b[:, 0]) > 1e-7]
    s = shapely.union_all(shapely.buffer(shapely.polygons(q), 0.004, quad_segs=2)).buffer(-0.004, 2)
    s = max(getattr(s, 'geoms', [s]), key=lambda x: x.area)
    return shapely.Polygon(s.exterior).simplify(0.002)


class Skin:
    """Asks how far out a lid is at a place"""

    def __init__(self, parts, name, axes, away):
        q = np.concatenate([p[t] for g, m, p, n, uv, t in parts if g == name and m == 'paint']).astype(np.float32)
        self.box, self.link, order = raytrace.build_bvh(q)
        self.tri, self.axes, self.away = q[order], axes, away  # away: axis that points out, 0 (with a sign) or 1
        v = q.reshape(-1, 3)
        self.tree, self.v = cKDTree(v[:, axes]), v

    def at(self, a, b, sign=1.0):
        """Place on the skin; beside it that of the next corner"""
        o, d = np.zeros(3, np.float32), np.zeros(3, np.float32)
        o[self.axes] = a, b
        o[self.away] = 5 * sign
        d[self.away] = -sign
        h = raytrace.nearest(self.box, self.link, self.tri, o, d)[0]
        if h < 9:
            return 5 * sign - h * sign
        return float(self.v[self.tree.query([a, b])[1], self.away])


def largest(g):
    return max(getattr(g, 'geoms', [g]), key=lambda k: k.area)


def moved(poly, points, d):
    """The points of an outline, a little further in or out"""
    e = largest(poly.buffer(d, 4)).exterior
    return np.array([e.interpolate(e.project(shapely.Point(v))).coords[0] for v in points])


def ring(poly, step=0.022):
    line = poly.exterior.segmentize(step)
    q = np.array(line.coords)[:-1]
    if shapely.Polygon(q).exterior.is_ccw is False:
        q = q[::-1]
    return q


def band(B, part, mat, rows, look, skip=None):
    """Closed strip through rings of points; look: a point it is turned away from (or to, with a minus in front)"""
    P = np.array([np.r_[r, r[:1]] for r in rows])
    du, dv = np.gradient(P, axis=0), np.gradient(P, axis=1)
    n = np.cross(du, dv)
    a, b = P.shape[:2]
    i = (np.arange(a - 1)[:, None] * b + np.arange(b - 1)).reshape(-1)
    t = np.r_[np.c_[i, i + b, i + b + 1], np.c_[i, i + b + 1, i + 1]]
    if skip is not None:
        z = np.r_[skip, skip[:1]]
        j = i % b
        t = t[~np.r_[z[j] & z[j + 1], z[j] & z[j + 1]]]
    out = np.asarray(look[:3], float)
    want = (P - out) * (1 if len(look) == 3 else -1)
    if (n * want).sum() < 0:
        n, t = -n, t[:, ::-1]
    B.of(mat, part).put(P.reshape(-1, 3), n.reshape(-1, 3), t, (0, 0, 0), 0)


def finish(car, parts, eye, wheels, wr, solid):
    """Thickness of the lids, frames in the body, the inner side of the hood and what is below it. Returns new parts and the hinges"""
    B = Cabin()
    hinge = {}
    names = {g for g, m, *_ in parts}
    for name in ('door_l', 'door_r', 'rdoor_l', 'rdoor_r'):
        if name not in names:
            continue
        s = -1 if name.endswith('l') else 1
        poly = outline(parts, name, [2, 1])
        skin = Skin(parts, name, [2, 1], 0)
        q = ring(poly)
        c = np.array(poly.centroid.coords[0])
        belt = eye[1] - 0.17
        x = np.array([skin.at(z, y, s) for z, y in moved(shapely.Polygon(q), q, -0.007)])
        for _ in range(2):  # no steps along the edge
            x = np.where(np.abs(x - (np.roll(x, 1) + np.roll(x, -1)) / 2) > 0.02, (np.roll(x, 1) + np.roll(x, -1)) / 2, x)
        tall = poly.bounds[3] > belt + 0.12  # the frame of the window belongs to the painted door
        up = q[:, 1] > belt
        small, large = moved(shapely.Polygon(q), q, -0.003), moved(shapely.Polygon(q), q, 0.004)
        deep = np.where(up, 0.022, 0.052)
        place = lambda v, d: np.c_[x - s * d, v[:, 1], v[:, 0]]
        middle = np.array([x.mean() - s * 0.03, c[1], c[0]])
        band(B, name, 'paint', [place(q, 0.0005), place(small, 0.004), place(small, deep)], middle)
        # the frame in the body: painted edge, then the black seal; none along the lower edge of a window
        pane = [p[t][:, :, [2, 1]] for g, m, p, n, uv, t in parts if m == 'glass' and g in (name, 'body') for t in [t[(p[t].mean(1)[:, 0] * s) > 0.4]] if len(t)]
        pane = shapely.union_all(shapely.buffer(shapely.polygons(np.concatenate(pane)), 0.006, quad_segs=1)) if pane else shapely.Polygon()
        free = np.array([pane.intersects(shapely.LineString([(z, h_ + 0.012), (z, h_ + 0.05)])) for z, h_ in q])
        edge = np.where(up, 0.020, 0.030)
        band(B, 'keep', 'paint', [place(q, 0.0015), place(large, 0.004), place(large, edge)], tuple(middle) + (0,), free)
        band(B, 'keep', 'c:101011:85:0', [place(large, edge), place(large, edge + 0.004), place(large, np.where(up, 0.030, 0.076))], tuple(middle) + (0,), free)
        z0 = poly.bounds[0]
        low = q[(q[:, 0] < z0 + 0.06) & (q[:, 1] < belt)]
        hx = np.median(np.abs([skin.at(z0 + 0.012, y, s) for y in np.linspace(low[:, 1].min() + 0.04, low[:, 1].max() - 0.04, 7)]))
        hinge.setdefault(name[:-2], []).append((hx - 0.012, z0 + 0.012))
        # lock and catch
        zr = poly.bounds[2]
        rear = q[(q[:, 0] > zr - 0.10) & (np.abs(q[:, 1] - (belt - 0.22)) < 0.05)]
        if len(rear):
            z, y = rear[:, 0].mean(), belt - 0.22
            xs = skin.at(z - 0.02, y, s) - s * 0.036
            f = Face((xs, y, z - 0.003), (1, 0, 0), (0, 1, 0))
            B.pad(f, 0, 0, -0.001, .030, .085, .004, .006, 'c:9a9ca0:35:1', name, soft=.001)
            f = Face((xs, y, z + 0.005), (-1, 0, 0), (0, 1, 0))
            B.pad(f, 0, 0, -0.001, .034, .060, .003, .006, 'c:9a9ca0:35:1', 'keep', soft=.001)
            B.tube(smooth_line([f.p(-.008, -.016, .001), f.p(-.008, -.016, .016), f.p(-.008, .016, .016), f.p(-.008, .016, .001)], 10), .004, CHROME, 8, 'keep')
        for y in (low[:, 1].min() + 0.13, belt - 0.16):  # hinges
            f = Face((skin.at(z0 + .03, y, s) - s * .040, y, z0 + .001), (1, 0, 0), (0, 1, 0))
            B.box(f, 0, 0, -.012, .030, .050, .024, 'c:55575b:50:1', .003, 'keep')
    out = {'door': (0, 0), 'rdoor': (0, 0), 'hood': (0, 0)}
    for k, v in hinge.items():
        out[k] = tuple(np.mean(v, 0))
    out['hood'] = bay(B, car, parts, eye, wheels, wr)
    out['trunk'] = boot(B, car, parts, solid, eye, wheels, wr)
    return listed(B), out


TRANSVERSE = {'c3', 'micra', 'leon', 'a2', 'gran', 'minis', 'mini21', 'niro', 'tt', 'beetle'}
ELECTRIC = {'etron', 'tesla'}


def bay(B, car, parts, eye, wheels, wr):
    """Hood from below and the engine. Returns height and place of the hinge"""
    poly = outline(parts, 'hood', [0, 2], ('paint', 'black') if car == 'minis' else ('paint',))
    skin = Skin(parts, 'hood', [0, 2], 1)
    q = ring(poly, 0.03)
    top = lambda x, z: skin.at(x, z)
    y = np.array([top(a, b) for a, b in moved(shapely.Polygon(q), q, -0.008)])
    for _ in range(10 if car == 'gran' else 0):  # this model has dents along its edges
        y = (np.roll(y, 1) + 2 * y + np.roll(y, -1)) / 4
    for _ in range(3):
        y = np.minimum(y, (np.roll(y, 1) + np.roll(y, -1)) / 2 + 0.004)
    c = np.array(poly.centroid.coords[0])
    shape = shapely.Polygon(q)

    grown = lambda d: moved(shape, q, d)
    small, large = grown(-0.003), grown(0.004)
    place = lambda v, d: np.c_[v[:, 0], y - d, v[:, 1]]
    middle = np.array([c[0], y.mean() - .02, c[1]])
    band(B, 'hood', 'paint', [place(q, .0005), place(small, .004), place(small, .022)], middle)
    # the inner side: the skin again, lower, and a mat in the middle
    for g, m, p, n, uv, t in parts:
        if g != 'hood' or m not in (('paint', 'black') if car == 'minis' else ('paint',)):
            continue
        f = np.cross(p[t[:, 1]] - p[t[:, 0]], p[t[:, 2]] - p[t[:, 0]])
        t = t[f[:, 1] > 0.25 * np.linalg.norm(f, axis=1)]
        if not len(t):
            continue
        high = np.array([top(a, b) for a, b in p[:, [0, 2]]])
        t = t[(np.abs(p[t][:, :, 1] - high[t]) < 0.01).all(1)]
        if not len(t):
            continue
        used, back = np.unique(t, return_inverse=True)
        v, w = p[used] - [0, .016, 0], n[used]
        t = back.reshape(-1, 3)
        B.of('paint', 'hood').put(v, -w, t[:, ::-1], (0, 0, 0), 0)
        felt = shape.buffer(-0.10, 4)
        if felt.is_empty:
            continue
        felt = max(getattr(felt, 'geoms', [felt]), key=lambda k: k.area)
        a, b, u, i, _ = carve(v, w, np.zeros((len(v), 2)), t, np.array(felt.simplify(0.01).exterior.coords)[:-1], [0, 2], np.ones(len(t), bool))
        if len(i):
            used, back = np.unique(i, return_inverse=True)
            B.of('c:1f1f20:95:0', 'hood').put(a[used] - [0, .005, 0], -b[used], back.reshape(-1, 3)[:, ::-1], (0, 0, 0), 0)
    # the channel around the opening and the walls below it
    x0, z0, x1, z1 = shape.bounds
    wheel_z, arch = wheels[0][2], wheels[0][1] + wr + (.075 if car not in ('wrangler', 'patrol') else .10)
    if car == 'patrol':
        arch = 1.09
    width = min(wheels[0][0] - .16, .485)
    band(B, 'keep', 'paint', [place(q, .0015), place(large, .004), place(large, .030)], tuple(middle) + (0,))
    r1, r2 = grown(-.030), grown(-.045)
    band(B, 'keep', 'paint', [place(large, .030), place(r1, .034), place(r2, .060)], (c[0], 9, c[1], 0))
    keep = np.sign(r2[:, 0]) * np.minimum(np.abs(r2[:, 0]), width)
    base = np.c_[keep, np.full(len(q), .30 if car not in ('wrangler', 'patrol') else .46), np.clip(r2[:, 1], z0 + .05, z1 - .02)]
    mid = np.c_[(keep + r2[:, 0]) / 2, np.minimum(y - .09, np.maximum(arch + .02, .60)), base[:, 2]]
    band(B, 'keep', 'paint', [place(r2, .060), mid, mid * [1, 1, 1] - [0, .02, 0] - np.c_[mid[:, 0] - keep, np.zeros(len(q)), np.zeros(len(q))], base], tuple(middle) + (0,))
    low = base[0, 1]
    B.grid(np.array([[(x, low + .005, z) for x in (-width, width)] for z in (z0 + .04, z1)]), 'c:141415:90:0', (0, 1, 0, 0), 'keep')
    f0 = lambda x, z, d=.045: top(np.clip(x, -.50, .50), np.clip(z, z0 + .02, z1 - .02)) - d  # highest place for things

    def pad(x, z, w, l, y1, h, r, mat, soft=.008, dome=0.0, lift=0.0):
        """Block from above: middle, width, length, upper side, height"""
        y1 = min(y1, min(f0(x + a * w / 2, z + b * l / 2) for a in (-1, 0, 1) for b in (-1, 0, 1)) - dome)
        f = Face((x, y1 - h, z), (1, 0, 0), (0, 0, -1))
        B.pad(f, 0, 0, 0, w, l, h, r, mat, 'keep', soft, dome)
        return Face((x, y1 + dome, z), (1, 0, 0), (0, 0, -1))

    def hose(points, r, mat=RUBBER, clamps=True):
        l = smooth_line(points, 22)
        B.tube(l, r, mat, 12, 'keep')
        if clamps:
            for a, b in ((1, 2), (-3, -2)):
                B.tube([l[a], l[a] + unit(l[b] - l[a]) * .010], r * 1.12, CHROME, 12, 'keep')
    cap = lambda f, x, y_, z, r, mat, h=.018: B.turn(f, x, y_, z, [(r, 0), (r, h * .7), (r * .88, h), (.0001, h * 1.05)], mat, 20, 'keep')
    black, dark, grey = 'c:151617:55:0', 'c:222325:62:0', 'c:8b8e93:42:1'
    front = z0 + .075
    # fire wall with its mat, brake servo, box of the wipers
    wall = z1 - .055
    B.grid(np.array([[(x, a, wall + .02 * (a < .5)) for x in np.linspace(-width - .02, width + .02, 7)] for a in np.linspace(low, f0(0, wall, .055), 5)]), 'c:1d1d1e:92:0', (0, 0, -1, 0), 'keep')
    ys = f0(-.33, wall - .12, .06) - .085
    servo = Face((-min(.34, width - .10), ys, wall), (-1, 0, 0), (0, 1, 0))
    if car not in ELECTRIC:
        B.turn(servo, 0, 0, 0, [(.100, 0), (.104, .025), (.098, .050), (.060, .075), (.022, .085), (.022, .15), (.0001, .152)], black, 28, 'keep')
        pad(servo.at[0], wall - .125, .055, .10, ys + .062, .045, .010, 'c:d9d6c8:35:0')
        cap(Face((servo.at[0], min(ys + .062, f0(servo.at[0], wall - .125)), wall - .125), (1, 0, 0), (0, 0, -1)), 0, 0, 0, .020, 'c:e0c23a:45:0')
    # carrier of the lock, cooler and its fan
    yf = min(f0(x, front, .035) for x in (-.40, -.2, 0, .2, .40))
    wide = min(2 * abs(np.interp(front + .02, *(lambda o: (np.sort(o[:, 1]), np.abs(o[np.argsort(o[:, 1]), 0])))(q[q[:, 1] < (z0 + z1) / 2]))) - .06, 1.05)
    wide = max(wide, .62)
    B.box(Face((0, yf - .028, front), (1, 0, 0), (0, 0, -1)), 0, 0, 0, wide, .075, .028, black if car not in ('patrol', 'wrangler') else 'paint', .008, 'keep')
    f = Face((0, yf, front), (1, 0, 0), (0, 0, -1))
    B.pad(f, 0, .004, 0, .080, .046, .012, .008, grey, 'keep', .002)
    B.tube([f.p(-.02, 0, .012), f.p(-.02, 0, .022), f.p(.02, 0, .022), f.p(.02, 0, .012)], .004, CHROME, 8, 'keep')
    for x in (-.38, -.24, .24, .38):
        if abs(x) < wide / 2 - .03:
            B.turn(f, x, 0, -.001, [(.009, 0), (.009, .003), (.0055, .003), (.0055, .007), (.0001, .007)], CHROME, 12, 'keep')
    if car not in ELECTRIC:
        g = Face((0, (yf - .03 + low + .06) / 2, front + .055), (1, 0, 0), (0, 1, 0))
        hh = yf - .03 - low - .06
        B.box(g, 0, 0, -.022, min(wide - .06, .74), hh, .030, 'c:3a3c40:55:1', .004, 'keep')
        for k in range(26):
            B.box(g, (k - 12.5) * min(wide - .10, .70) / 26, 0, .008, .0016, hh - .02, .003, 'c:63666b:45:1', 0, 'keep')
        B.box(g, .02, 0, .008, .40, min(hh, .40), .028, black, .010, 'keep')
        B.turn(g, .02, 0, .030, [(.168, 0), (.168, .010), (.160, .012), (.158, .002)], black, 36, 'keep')
        for k in range(7):
            h = g.on(.02, 0, .028).turned(k * 2 * np.pi / 7)
            B.box(h, .095, 0, 0, .125, .040, .004, dark, .001, 'keep')
        B.turn(g, .02, 0, .028, [(.036, 0), (.036, .014), (.0001, .016)], dark, 20, 'keep')
    # towers of the springs
    for s in (-1, 1):
        x = s * (width - .015)
        yt = min(arch + .10, f0(x, wheel_z, .035))
        t = Face((x, yt - .10, wheel_z), (1, 0, 0), (0, 0, -1))
        if z0 + .12 < wheel_z < z1 - .06:
            B.turn(t, 0, 0, 0, [(.105, 0), (.098, .06), (.088, .092), (.078, .098), (.030, .098)], 'paint', 30, 'keep')
            B.turn(t, 0, 0, .096, [(.034, 0), (.034, .010), (.022, .014), (.0001, .015)], RUBBER, 20, 'keep')
            for k in range(3):
                a = k * 2 * np.pi / 3 + .5
                B.turn(t, .055 * np.cos(a), .055 * np.sin(a), .097, [(.008, 0), (.008, .008), (.0001, .008)], CHROME, 6, 'keep')
    L = wall - front
    B.grid(np.array([[(x, a, z1 + .012) for x in np.linspace(-width - .14, width + .14, 5)] for a in np.linspace(low - .02, min(top(0, z1 - .03), eye[1] - .2) - .10, 4)]), 'c:1b1b1c:92:0', (0, 0, 1, 0))  # the same wall from the cabin
    if car in ELECTRIC:
        zc, l = (front + wall) / 2 + .02, L - .14
        if car == 'tesla':  # a boot in the front
            w = min(2 * width - .08, .84)
            f = pad(0, zc, w, l, f0(0, front + .12, .05), .05, .05, dark, .012)
            o, d = f.at[1], .30
            B.box(Face((0, o + .001, zc + .03), (1, 0, 0), (0, 0, -1)), 0, 0, 0, w - .22, l - .30, .002, 'c:0a0a0a:95:0', 0, 'keep')
            B.sign(Face((0, o + .003, zc - l / 2 + .07), (-1, 0, 0), (0, 0, 1)), 0, 0, .001, .15, .035, SIGN[car], 'keep')
            for s in (-1, 1):
                B.pad(f, s * (w / 2 - .055), 0, 0, .06, l - .16, .010, .02, black, 'keep', .003)
            cap(f, w / 2 - .06, l / 2 - .06, 0, .024, 'c:2a62b8:45:0')
        else:
            w = min(2 * width - .02, 1.02)
            f = pad(0, zc, w, l, f0(0, front + .10, .045), .06, .06, dark, .014)
            B.pad(f, 0, .06, 0, w * .55, l * .42, .014, .03, black, 'keep', .004)
            B.sign(f, 0, .06, .0145, .20, .050, SIGN[car], 'keep')
            for k in range(5):
                B.box(f, (k - 2) * .13, -l * .32, 0, .090, .012, .006, black, .003, 'keep')
            cap(f, -w / 2 + .10, -l * .32, 0, .026, 'c:2a62b8:45:0'), cap(f, w / 2 - .10, -l * .32, 0, .024, black)
            hose([(-.30, f.at[1] - .02, wall - .10), (-.36, f.at[1] + .01, zc), (-.32, f.at[1] - .04, front + .10)], .011, 'c:e06a12:45:0', False)
        return float(np.mean(y[q[:, 1] > z1 - .06])), float(z1 - .01)
    # ---- engine
    across = car in TRANSVERSE
    room = L - .15
    ex, ez = (.06, front + .13 + room * .50) if across else (.02, front + .14 + room * .52)
    ew, el = (.48, min(.32, room * .62)) if across else (.30, min(.66, room * .84))
    yt = min(f0(ex + a * ew / 2, ez + b * el / 2, .055) for a in (-1, 0, 1) for b in (-1, 0, 1))
    pad(ex, ez, ew * .94, el * .96, yt - .06, yt - .06 - low - .05, .03, 'c:77797d:50:1', .010)  # block and head
    old = car in ('c3', 'beetle', 'patrol', 'wrangler', 'a2')
    cover = {'tt': 'c:1a1b1d:35:0', 'leon': 'c:1a1b1d:40:0', 'ccc': 'c:1b1c1f:38:0', 'beetle': 'c:26282b:48:0', 'patrol': 'c:6e7176:40:1', 'wrangler': 'c:2a2b2d:50:1'}.get(car, black)
    f = pad(ex, ez, ew, el, yt, .045, .035, cover, .012, .004)
    n = 6 if car in ('patrol', 'wrangler') else 3 if car in ('micra', 'gran', 'minis', 'mini21') else 4
    long_ = ew if across else el
    along = (lambda a, b: (a, b)) if across else (lambda a, b: (b, -a))
    for k in range(n):
        a = (k - (n - 1) / 2) * long_ * .80 / n
        u, v = along(a, -.055 if across else -.05)
        if old:  # leads to the plugs
            B.turn(f, u, v, -.002, [(.013, 0), (.013, .014), (.009, .020), (.0001, .021)], RUBBER, 14, 'keep')
            g0, g1 = f.p(u, v, .016), f.p(*along(-long_ * .43, .06), .010)
            hose([g0, g0 + [0, .012, 0], (g0 + g1) / 2 + [0, .016, 0], g1], .0038, 'c:1c2f6e:50:0' if car == 'c3' else RUBBER, False)
        else:
            w2, h2 = (.050, el * .50) if across else (el * .50, .050)
            B.pad(f, u, v + (.03 if across else 0), -.001, w2 if across else ew * .55, h2 if across else .050, .008, .010, dark, 'keep', .003)
    u, v = along(0, .080 if across else .075)
    sw = (.17, .043) if across else (.17, .043)
    B.sign(f if across else f.turned(np.pi / 2), *((0, el * .30) if across else (0, -.085)), .0048, *sw, SIGN[car], 'keep')
    u, v = along(long_ * .36, -el * .30 if across else .07)
    cap(f, u, v, .001, .024, 'c:d8b21c:45:0' if car in ('leon', 'tt', 'ccc', 'beetle', 'a2') else black, .020)
    p0 = f.p(*along(-long_ * .30, -el * .34 if across else -.09), 0)
    B.tube(smooth_line([p0 - [0, .06, 0], p0 + [0, .01, 0], p0 + [.012, .026, 0], p0 + [0, .036, 0], p0 + [-.012, .026, 0], p0 + [0, .012, 0]], 18), .0035, 'c:e8c21e:45:0', 8, 'keep')  # dipstick
    # belts at the side of the engine
    side = Face((ex + ew / 2 + .004, yt - .16, ez), (0, 0, -1), (0, 1, 0)) if across else Face((ex, yt - .16, ez - el / 2 - .004), (-1, 0, 0), (0, 1, 0))
    for a, b, r in ((0, .02, .055), (-.09, .06, .036), (.09, .05, .040), (.05, -.08, .062)):
        B.turn(side, a, b, 0, [(r, 0), (r * .92, .010), (r, .020), (r * .5, .020), (r * .5, .014), (.0001, .014)], grey, 24, 'keep')
    B.tube(np.array([side.p(a, b, .010) for a, b in ((-.125, .06), (-.09, .098), (0, .078), (.09, .092), (.13, .05), (.112, -.08), (.05, -.142), (-.02, -.06), (-.125, .06))]), .006, RUBBER, 8, 'keep')
    # intake: box of the filter, its duct, the pipe to the engine
    bx, bz = -width + .165, front + .06 + .13
    if not across:
        bx = width - .15
    short = across and L < .74
    w, l = .21, min(.22, room * .42)
    e1 = np.array([ex - ew / 2 - .01, yt - .035, ez + .05]) if across else np.array([ex + ew / 2 + .01, yt - .05, ez + .04])
    if short:  # the filter sits on the engine, only its snorkel shows
        hose([e1, e1 + [-.05, -.01, -.05], (bx, min(yf - .02, yt - .03), front + .09), (bx, yf - .07, front + .03)], .028, black, False)
        l = -.10
    else:
        f = pad(bx, bz, w, l, f0(bx, bz, .055), .15, .025, black, .010)
        for a in (-1, 1):
            for b in (-1, 1):
                B.box(f, a * (w / 2 - .012), b * (l / 2 - .035), -.045, .010, .020, .040, CHROME, .001, 'keep')
        for k in range(4):
            B.box(f, 0, (k - 1.5) * l / 5, -.001, w * .7, .006, .004, dark, .001, 'keep')
        e0 = f.p(w / 2 * (1 if across else -1), -.01, -.055)
        hose([e0, (e0 + e1) / 2 + [0, .005, -.03 if across else 0], e1], .031, black)
        hose([f.p(0, l / 2 - .01, -.09), f.p(0, l / 2 + .05, -.085), f.p(.05 if across else -.05, l / 2 + .07, -.06)], .034, dark, False)
    # battery with its cables
    kx, kz = -width + .15, min(wall - .24, wheel_z + .28)
    if across:
        kz = min(bz + l / 2 + .15, wall - .22)
    else:
        kx, kz = -width + .15, front + .24
    if kz + .10 > wall - .06:
        kz = wall - .20
    f = pad(kx, kz, .18, .24 if not across else .20, f0(kx, kz, .055), .16, .010, 'c:101113:50:0', .004)
    for a, m in ((-.055, 'c:b01a14:45:0'), (.055, 'c:19191a:50:0')):
        B.pad(f, a, .062, 0, .034, .040, .020, .008, m, 'keep', .003)
        hose([f.p(a, .062, .016), f.p(a * 1.2, .03, .030), f.p(a + .07, -.05, .012), f.p(.13, -.09, -.05)], .0065, m, False)
    B.box(f, 0, -.03, .0005, .10, .06, .001, 'c:d6d8da:60:0', 0, 'keep')
    # water: expansion tank, washer, hoses to the cooler
    tx, tz = width - .11, min(wall - .13, wheel_z + .30) if across else wall - .15
    f = pad(tx, tz, .15, .16, f0(tx, tz, .070), .12, .035, 'c:d8d3c6:30:0', .020, .006)
    cap(f, 0, 0, -.004, .028, 'c:2c5fb0:45:0' if car in ('leon', 'tt', 'a2', 'beetle') else black, .022)
    wx, wz_ = width - .09, front + .075
    f2 = pad(wx, wz_, .055, .055, f0(wx, wz_, .055), .10, .026, 'c:cfcdc4:35:0', .006)
    cap(f2, 0, 0, 0, .030, 'c:2a62c0:45:0', .016)
    hose([(ex + ew * .30, yt - .09, ez - (el / 2 if across else -el * .1)), (ex + ew * .42, yt - .055, front + .16), (.22, yf - .085, front + .085)], .019)
    hose([(tx - .05, f.at[1] - .07, tz - .06), (tx - .11, f.at[1] - .045, tz - .10), (ex + ew / 2, yt - .06, ez + .03)], .0105)
    hose([(ex + .10, yt - .05, ez + el / 2 - .01), (.13, yt - .03, (ez + el / 2 + wall) / 2), (.15, yt - .08, wall)], .0125), hose([(ex + .16, yt - .05, ez + el / 2 - .01), (.19, yt - .035, (ez + el / 2 + wall) / 2), (.21, yt - .08, wall)], .0125)
    # fuses, loom
    fx, fz = width - .13, (tz - .13 + wz_ + .06) / 2 if across else wz_ + .22
    if across and tz - wz_ > .30:
        f = pad(fx, fz, .13, .17, f0(fx, fz, .060), .08, .012, black, .006)
        B.box(f, 0, 0, .0004, .09, .10, .001, 'c:c9cacb:65:0', 0, 'keep')
    loom = lambda pts, r=.007: hose(pts, r, 'c:111112:80:0', False)
    loom([(-width + .05, f0(-.4, wall - .06, .08), wall - .05), (-.15, f0(-.15, wall - .05, .07), wall - .035), (.15, f0(.15, wall - .05, .07), wall - .035), (width - .05, f0(.4, wall - .06, .09), wall - .06)], .010)
    loom([(-.15, f0(-.15, wall - .05, .07), wall - .04), (ex - ew * .3, yt - .01, ez + el / 2 + .02), (ex - ew * .35, yt - .03, ez + el * .2)])
    loom([(width - .05, yf - .05, front + .05), (width - .035, f0(width - .04, wheel_z, .09), wheel_z - .10), (width - .05, f0(.4, wall - .06, .09), wall - .06)])
    if across:  # shield over the exhaust, before the engine
        s = Face((ex, yt - .10, ez - el / 2 - .028), (-1, 0, 0), (0, 1, .15))
        B.pad(s, 0, 0, -.012, ew * .78, .13, .020, .025, 'c:a3a5a8:38:1', 'keep', .008)
    else:
        for k in range(n):
            a = ez + (k - (n - 1) / 2) * el * .82 / n
            hose([(ex - ew / 2, yt - .10, a), (ex - ew / 2 - .06, yt - .115, a), (ex - ew / 2 - .075, yt - .22, a + .01)], .016, 'c:6b5a4c:55:1', False)
    if car in ('leon', 'tt', 'gran', 'minis', 'mini21', 'ccc'):  # turbocharger pipe
        hose([(ex + ew * .1, yt - .20, ez - el / 2 - .03), (ex - ew * .30, yt - .13, ez - el / 2 - .06), (ex - ew / 2 - .03, yt - .10, ez - .02), (ex - ew / 2 + .02, yt - .06, ez + .07)], .024, 'c:2c2d30:60:0')
    if car == 'niro':
        hose([(-.30, yt - .02, wall - .08), (-.22, yt + .005, ez + .12), (-.20, yt - .03, ez - .05), (-.10, yt - .08, front + .12)], .012, 'c:e06a12:45:0', False)
    return float(np.mean(y[q[:, 1] > z1 - .06])), float(z1 - .01)


OPEN = {6: -1.10, 7: 1.10, 9: -1.02, 10: 1.02, 8: 0.95}  # how far they turn, as in shaders/prop.hlsl


def opened(mesh, hinges):
    """Corners of the whole car with everything open"""
    P, N, U, M, W, T = mesh
    P = P.copy()
    for k, a in OPEN.items():
        own = W == k
        if not own.any():
            continue
        c, s = np.cos(a), np.sin(a)
        if k == 8:
            y, z = hinges['hood']
            q = P[own] - [0, y, z]
            P[own] = np.c_[q[:, 0], q[:, 1] * c - q[:, 2] * s, q[:, 1] * s + q[:, 2] * c] + [0, y, z]
        else:
            x, z = hinges['door' if k < 8 else 'rdoor']
            x *= -1 if k in (6, 9) else 1
            q = P[own] - [x, 0, z]
            P[own] = np.c_[q[:, 0] * c + q[:, 2] * s, q[:, 1], -q[:, 0] * s + q[:, 2] * c] + [x, 0, z]
    a, b, angle, side = hinges['trunk']
    for k, sign in ((11, 1), (13, -1)):
        own = W == k
        if not own.any():
            continue
        if side:
            v, at = angle * sign, np.array([a * sign, 0, b])
            q = P[own] - at
            P[own] = np.c_[q[:, 0] * np.cos(v) + q[:, 2] * np.sin(v), q[:, 1], -q[:, 0] * np.sin(v) + q[:, 2] * np.cos(v)] + at
        else:
            q, at = P[own] - [0, a, b], np.array([0, a, b])
            P[own] = np.c_[q[:, 0], q[:, 1] * np.cos(angle) - q[:, 2] * np.sin(angle), q[:, 1] * np.sin(angle) + q[:, 2] * np.cos(angle)] + at
    return P


# ---------------------------------------------------------------- the boot
# outline seen from behind, right half from the top to the bottom (across, height); where the seam in the roof lies; a spoiler that belongs to the lid: height below which the frame begins
BOOT = {
    'c3': ([(0, 1.362), (.42, 1.355), (.50, 1.32), (.565, 1.20), (.597, 1.08), (.592, .90), (.570, .69), (.545, .655), (.50, .645), (0, .645)], 1.15, None),
    'micra': ([(0, 1.402), (.42, 1.40), (.49, 1.36), (.60, 1.10), (.585, 1.04), (.545, .80), (.530, .725), (.47, .697), (0, .688)], 1.10, None),
    'leon': ([(0, 1.297), (.46, 1.295), (.50, 1.27), (.597, .985), (.60, .93), (.575, .78), (.55, .735), (.50, .715), (0, .712)], 1.05, None),
    'a2': ([(0, 1.412), (.47, 1.405), (.505, 1.385), (.545, 1.25), (.568, 1.01), (.530, .98), (.527, .70), (.51, .686), (0, .683)], .95, None),
    'gran': ([(0, 1.75), (.585, 1.75), (.60, 1.43), (.70, 1.11), (.645, 1.02), (.625, .95), (.62, .60), (.585, .505), (.50, .483), (0, .470)], 1.80, 1.40),
    'minis': ([(0, 1.388), (.50, 1.385), (.535, 1.36), (.605, 1.09), (.65, 1.055), (.576, 1.0), (.573, .76), (.60, .735), (.70, .73), (.70, .676), (0, .673)], 1.10, None),
    'mini21': ([(0, 1.60), (.50, 1.60), (.505, 1.29), (.66, .985), (.56, .95), (.553, .70), (.585, .66), (.632, .655), (.632, .580), (0, .574)], 1.17, 1.285),
    'niro': ([(0, 1.80), (.56, 1.80), (.575, 1.46), (.61, 1.40), (.69, 1.15), (.622, 1.10), (.615, .80), (.595, .70), (.55, .686), (0, .683)], 1.62, 1.375),
    'tt': ([(0, 1.198), (.44, 1.195), (.475, 1.175), (.545, .935), (.548, .865), (.488, .71), (.47, .70), (.438, .558), (.42, .545), (0, .541)], .60, None),
    'beetle': ([(0, 1.325), (.44, 1.32), (.50, 1.30), (.565, .96), (.52, .90), (.475, .80), (.465, .665), (.43, .625), (0, .606)], .70, None),
    'ccc': ([(0, 1.128), (.60, 1.128), (.645, 1.02), (.61, .935), (.505, .785), (.47, .745), (.40, .728), (0, .724)], 1.74, None),
    'etron': ([(0, 1.80), (.64, 1.80), (.64, 1.50), (.60, 1.44), (.665, 1.17), (.655, 1.10), (.60, .94), (.565, .862), (.53, .847), (0, .837)], 1.62, 1.44),
    'tesla': ([(0, 1.122), (.52, 1.120), (.66, 1.03), (.605, .955), (.582, .80), (.575, .68), (.54, .622), (.45, .612), (0, .606)], 2.00, None),
    'patrol': ([(-.163, 1.745), (.545, 1.745), (.715, 1.29), (.800, 1.17), (.803, .75), (.745, .70), (.70, .662), (-.163, .655)], 1.80, None),
    'wrangler': ([(-.468, 1.078), (.472, 1.078), (.472, .640), (-.468, .640)], 1.60, None)}
SIDEWAYS = {'patrol': (.79, 1.45), 'wrangler': (.470, 1.35)}  # doors with their hinges at the side: how far out, how far they turn
WITH = {'minis': {'trunk'}, 'tt': {'trunk'}, 'ccc': {'trunk'}, 'tesla': set()}  # what the model itself counts to the lid


def boot_outlines(car):
    half = BOOT[car][0]
    if car == 'patrol':
        return {'trunk': half, 'trunk_l': [(-x if x > 0 else -.168, y) for x, y in half][::-1]}
    if car == 'wrangler':
        return {'trunk': half}
    return {'trunk': half + [(-x, y) for x, y in half[-2:0:-1]]}


def below_skin(skin, tri, normal):
    """Which triangles have another sheet of the lid close above them"""
    skin = skin.astype(np.float32)
    box, link, order = raytrace.build_bvh(skin)
    f = np.cross(skin[order][:, 1] - skin[order][:, 0], skin[order][:, 2] - skin[order][:, 0])
    f /= np.maximum(np.linalg.norm(f, axis=1, keepdims=True), 1e-12)
    way = unit(np.where((normal[:, 1] + normal[:, 2] < 0)[:, None], -normal, normal))
    out = np.zeros(len(tri), bool)
    for i, (c, d) in enumerate(zip(tri.mean(1), way)):
        far, hit = raytrace.nearest(box, link, skin[order], (c + d * .003).astype(np.float32), d.astype(np.float32))
        out[i] = hit >= 0 and far < .09 and abs(f[hit] @ d) > .35
    return out


def split_boot(car, parts):
    """The lid of the boot: groups trunk, trunk_l (left door of the Patrol), lamp_r_t (lamps that move with it)"""
    zh, own = BOOT[car][1], WITH.get(car, set())
    out = []
    parts = [('body' if g == 'trunk' and g not in own else g, *x) for g, *x in parts]
    for name, poly in boot_outlines(car).items():
        shape = shapely.Polygon(poly).buffer(0)
        new, lid = [], []
        for g, m, p, n, uv, t in parts:
            if g.startswith(('door', 'rdoor', 'hood', 'wheel', 'steer', 'cal', 'glass_f')) or g in LIDS and g != 'trunk' or m.startswith('c:') or not len(t):
                new.append((g, m, p, n, uv, t))
                continue
            if g == 'trunk':
                far = np.zeros(len(t), bool)
                for k, lo, hi in boxes(p, t):
                    far |= k & (abs(lo[0] + hi[0]) / 2 > .66)
                for k, to, group in ((~far, lid, g), (far, new, 'body')):
                    if k.any():
                        to.append((group, m) + compact(p, n, uv, t[k]))
                continue
            if car == 'tesla' and m not in ('paint', 'plate', 'glass', 'lens', 'lens_r', 'led_r', 'chrome') and np.ptp(p[t].reshape(-1, 3), axis=0).max() > .2:  # its own trim stays, signs go
                sign = np.zeros(len(t), bool)
                for k, lo, hi in boxes(p, t):
                    sign |= k & ((hi - lo).max() < .25) & (abs(lo[0] + hi[0]) < .3) & (lo[2] > 2.25) & (lo[1] > .6)
                    c = (lo + hi) / 2  # and what holds the lamps of the lid
                    sign |= k & (.35 < abs(c[0]) < .56) & (lo[1] > .76) & (hi[1] < .98) & (lo[2] > 2.10) & (hi[2] < 2.34)
                for k, to, group in ((sign, lid, g), (~sign, new, g)):
                    if k.any():
                        to.append((group, m) + compact(p, n, uv, t[k]))
                continue
            lamp = g.startswith('lamp_r')
            if car == 'minis' and (lamp or m in ('lens', 'lens_r')) or car == 'mini21' and (lamp or m in ('lens', 'lens_r')):
                new.append((g, m, p, n, uv, t))
                continue
            whole, rest = np.zeros(len(t), bool), np.ones(len(t), bool)
            for k, lo, hi in boxes(p, t):  # signs, wipers, plates, the spare wheel: never cut
                c, size = (lo + hi) / 2, (hi - lo).max()
                if hi[2] < zh or lo[2] < zh - .05:
                    rest &= ~(k & (hi[2] < zh))
                    continue
                if car == 'wrangler' and m == 'chrome' and lo[2] > 1.72 and abs(c[0]) < .5:
                    whole |= k
                    rest &= ~k
                    continue
                spare = car in SIDEWAYS and .55 < size < .95 and lo[2] > 1.75 and hi[2] - lo[2] < .36 and m != 'paint' and abs(c[0]) < .4 and hi[1] - lo[1] > .5
                sheet = car == 'niro' and m == 'paint' and size > 1.1 and lo[2] > 1.6 and hi[1] > 1.0 or car == 'patrol' and m == 'paint' and size > .9 and hi[2] - lo[2] < .5  # its doors are pieces of their own
                rim = shape.exterior.intersection(shapely.box(lo[0] + .01, lo[1] + .01, max(hi[0] - .01, lo[0] + .011), max(hi[1] - .01, lo[1] + .011))).length  # does the seam run through it
                if m == 'plate' or spare or sheet or (size < .20 or rim < .02) and size < (.62 if m != 'paint' else .30) and hi[2] > zh + .1:
                    if car == 'niro' and m == 'paint' and size > .30 and not sheet:
                        continue
                    inside = shape.contains(shapely.Point(c[0], min(c[1], 1.70)))
                    if car == 'wrangler' and spare:
                        inside = True
                    if car == 'minis' and abs(c[0]) > .5:  # rings of the lamps
                        inside = False
                    if m in ('lens', 'lens_r') or lamp:
                        continue
                    whole |= k & inside
                    rest &= ~k
            q = p[t]
            take = rest & (q[:, :, 2].max(1) > zh)
            if car == 'niro' and m == 'paint':  # its lid is one piece
                take &= False
            if car == 'wrangler':
                take &= m == 'paint'
            stay = [t[~take & ~whole]]
            if whole.any():
                lid.append((g, m) + compact(p, n, uv, t[whole]))
            if take.any():
                p, n, uv, a, b = carve(p, n, uv, t, poly, [0, 1], take)
                stay = [b[~np.isin(np.arange(len(b)), [])]] if len(b) else []
                if whole.any():  # carve() gave back everything it was not asked about
                    key = {tuple(x) for x in t[whole]}
                    stay = [np.array([x for x in b if tuple(x) not in key], np.int64).reshape(-1, 3)]
                if len(a):
                    p, n, uv, a, front = carve(p, n, uv, a, [(-3, zh), (3, zh), (3, 9), (-3, 9)], [0, 2], np.ones(len(a), bool))
                    stay.append(front)
                    if len(a):
                        lid.append((g, m) + compact(p, n, uv, a))
            stay = np.vstack([x for x in stay if len(x)]) if any(len(x) for x in stay) else np.zeros((0, 3), np.int64)
            if len(stay):
                new.append((g, m) + compact(p, n, uv, stay))
        skin = Skin([('x', 'paint', *x[2:]) for x in lid if x[1] != 'plate' and (car not in SIDEWAYS or x[1] == 'paint')], 'x', [0, 1], 2)
        for g, m, p, n, uv, t in lid:
            c = p[t].mean(1)
            deep = np.array([skin.at(a, b) for a, b in c[:, :2]]) - c[:, 2]
            slope = np.abs(np.cross(p[t[:, 1]] - p[t[:, 0]], p[t[:, 2]] - p[t[:, 0]]))
            flat = slope[:, 1] > 2.0 * np.maximum(slope[:, 2], 1e-12)
            inner = deep > np.where(flat, .22, .10) if g != 'trunk' and m != 'plate' else np.zeros(len(t), bool)
            if car in SIDEWAYS and m != 'paint':
                inner[:] = False
            elif m != 'paint':  # whole pieces, no torn edges
                for k in (lambda w: [w == i for i in np.unique(w)])(pieces(p, t)):
                    inner[k] = np.median(deep[k]) > .10 and np.median(deep[k] - np.where(flat[k], .12, 0)) > .10
            if car == 'niro' and 'Details02' in m:  # the lining of the window goes with the lid, the shelf stays: an even cut
                p, n, uv, t, low = carve(p, n, uv, t, [(-3, 1.16), (3, 1.16), (3, 3), (-3, 3)], [0, 1], np.ones(len(t), bool))
                if len(low):
                    new.append(('body', m) + compact(p, n, uv, low))
                inner = np.zeros(len(t), bool)
            if car == 'mini21' and 'Details' in m:  # its shelf
                inner = (c[:, 1] < 1.0) & (c[:, 2] < 1.49)
                for k, lo, hi in boxes(p, t):  # and the trim of the pillars
                    if abs(lo[0] + hi[0]) > .9:
                        inner |= k
            if car == 'mini21' and m == 'glass':  # corners of the side windows
                inner = np.abs(c[:, 0]) > .555
            if (g == 'trunk' or car == 'niro') and m == 'paint':  # its painted inner side gets a trim
                inner = below_skin(np.concatenate([x[2][x[5]] for x in lid if x[1] == 'paint']), p[t], n[t].mean(1))
            group = ('lamp_r_t' if name == 'trunk' else 'lamp_r_u') if g.startswith('lamp_r') else name
            if (~inner).any():
                out.append((group, m) + compact(p, n, uv, t[~inner]))
            if inner.any() and m != 'paint':  # painted sheets behind the skin would stand in the boot
                new.append((g, m) + compact(p, n, uv, t[inner]))
        parts = new
    return parts + out


def short_roof(car, parts):
    """The lining of the roof ends where the lid begins"""
    zh, out = BOOT[car][1], []
    for g, m, p, n, uv, t in parts:
        if g == 'body' and m.startswith('c:77777a') and len(t) and p[t][:, :, 2].max() > zh - .01 and car not in SIDEWAYS:
            p, n, uv, _, t = carve(p, n, uv, t, [(-3, zh - .01), (3, zh - .01), (3, 9), (-3, 9)], [0, 2], np.ones(len(t), bool))
        if len(t):
            out.append((g, m) + compact(p, n, uv, t))
    return out


def clear_boot(car, parts, eye):
    """Two models have a solid block where the boot is"""
    if car not in ('mini21', 'niro'):
        return parts
    out = []
    for g, m, p, n, uv, t in parts:
        if g == 'body' and m not in ('paint', 'plate', 'glass', 'lens', 'chrome') and len(t):
            q = p[t]
            z1 = {'mini21': 1.56, 'niro': 1.90}[car]
            c = q.mean(1)
            k = (np.abs(c[:, 0]) < .60) & (c[:, 2] > eye[2] + 1.05) & (c[:, 2] < z1) & (c[:, 1] > .42) & (c[:, 1] < (.97 if car == 'mini21' else 1.02)) & (q[:, :, 1].min(1) > .38)
            if car == 'mini21':  # the shelf stays
                f = unit(np.cross(q[:, 1] - q[:, 0], q[:, 2] - q[:, 0]) + 1e-12)
                k &= ~((c[:, 1] > .945) & (np.abs(f[:, 1]) > .7))
            t = t[~k]
        if len(t):
            out.append((g, m) + compact(p, n, uv, t))
    return out


def boot(B, car, parts, solid, eye, wheels, wr):
    """Frame of the lid and of the body, inner trim, and the space behind the seats. Returns the hinge: height or how far out, place, angle, 1: at the side"""
    zh, below = BOOT[car][1:]
    names = [n for n in ('trunk', 'trunk_l') if any(x[0] == n for x in parts)]
    every = lambda n: [('x', 'paint', *x[2:]) for x in parts if x[0] == n or x[0] == {'trunk': 'lamp_r_t', 'trunk_l': 'lamp_r_u'}[n]]
    side = car in SIDEWAYS
    dark, grey, black, felt = 'c:222325:70:0', 'c:3a3b3e:66:0', 'c:101011:85:0', 'c:29292b:95:0'
    rings = {}
    for name in names:
        lid = [('x', 'paint', *x[2:]) for x in parts if x[0] == name and x[1] == 'paint'] if side else every(name)
        skin = Skin(lid, 'x', [0, 1], 2)
        given = shapely.Polygon(boot_outlines(car)[name]).buffer(0)
        poly = largest(outline(lid, 'x', [0, 1]).intersection(given.buffer(.012)))
        q = ring(poly, .025)
        z = np.array([skin.at(a, b) for a, b in moved(poly, q, -.008)])
        for _ in range(3):
            z = np.where(np.abs(z - (np.roll(z, 1) + np.roll(z, -1)) / 2) > .02, (np.roll(z, 1) + np.roll(z, -1)) / 2, z)
        if car == 'patrol':  # its frame is even
            f = lambda a, b: np.stack([np.ones(len(a)), b, b * b, np.abs(a), a * a, b ** 3], 1)
            z = np.minimum(f(q[:, 0], q[:, 1]) @ np.linalg.lstsq(f(q[:, 0], q[:, 1]), z, rcond=None)[0], z + .01)
            for _ in range(4):
                z = (np.roll(z, 1) + 2 * z + np.roll(z, -1)) / 4
        # direction into the car, across the surface
        e = .02
        inner = moved(poly, q, -.03)
        slope = np.array([(skin.at(a, b - e) - skin.at(a, b + e)) / (2 * e) for a, b in inner])
        slope = np.clip(slope, 0, 2.2)
        for _ in range(6):
            slope = (np.roll(slope, 1) + 2 * slope + np.roll(slope, -1)) / 4
        into = -unit(np.c_[np.zeros(len(q)), slope, np.ones(len(q))])
        free = q[:, 1] > (below if below else 9)
        small, large_ = moved(poly, q, -.003), moved(poly, q, .004)
        place = lambda v, d: np.c_[v, z] + into * (d if np.ndim(d) else np.full(len(q), d))[:, None]
        middle = np.array([*poly.centroid.coords[0], z.mean() - .02])
        mat = 'paint'
        band(B, name, mat, [place(q, .0008), place(small, .004), place(small, .030)], middle, free | (q[:, 1] > 1.32) if car == 'patrol' else free)  # around its windows the model has edges of its own
        free = free | (np.abs(q[:, 0] + .165) < .03) if car == 'patrol' else free  # no post between its two doors
        band(B, 'keep', 'paint', [place(q, .0018), place(large_, .005), place(large_, .034)], tuple(middle) + (0,), free)
        gutter = moved(poly, q, -.022)
        band(B, 'keep', 'paint', [place(large_, .034), place(gutter, .040)], tuple(middle + [0, 0, 2]) + (0,), free)
        band(B, 'keep', black, [place(gutter, .032), place(moved(poly, q, -.027), .028), place(moved(poly, q, -.032), .034), place(moved(poly, q, -.032), .070)], tuple(middle) + (0,), free)
        rings[name] = q, z, into, poly, skin, free
        # trim on the inner side, below the window
        x0, y0, x1, y1 = poly.bounds
        panes = [p[t][:, :, 1].min() for g, m, p, n, uv, t in parts if m == 'glass' and g == name and len(t) and np.ptp(p[t][:, :, 0]) > .3]
        top = min(panes) - .035 if panes else y1 - .05
        if car in ('ccc', 'tesla'):
            top = y1 - .10
        if car in ('ccc', 'tesla'):  # a lid that lies flat: its skin again, lower
            cover = np.array(largest(poly.buffer(-.035)).exterior.coords)[:-1]
            for g, m, p, n, uv, t in parts:
                if g != name or m != 'paint':
                    continue
                c, d = p[t].mean(1), n[t].mean(1)
                t = t[d[:, 1] + d[:, 2] > .05]
                if len(t):
                    v, w_, u, i, _ = carve(p, n, uv, t, cover, [0, 1], np.ones(len(t), bool))
                    if len(i):
                        used, back = np.unique(i, return_inverse=True)
                        B.of(felt, name).put(v[used] - w_[used] * .026, -w_[used], back.reshape(-1, 3)[:, ::-1], (0, 0, 0), 0)
            G = np.array([[(a, y0 + .06, skin.at(a, y0 + .06) - .03)] * 2 for a in np.linspace(x0 + .1, x1 - .1, 15)])
        else:
            xs, ys = np.linspace(x0 + .055, x1 - .055, 15), np.linspace(y0 + .045, top, 7)
            body = poly.buffer(-.05)
            G = np.zeros((15, 7, 3))
            for j, b in enumerate(ys):
                line = body.intersection(shapely.LineString([(-2, b), (2, b)]))
                a0, a1 = (line.bounds[0], line.bounds[2]) if not line.is_empty else (x0 + .06, x1 - .06)
                for i, a in enumerate(np.linspace(a0, a1, 15)):
                    G[i, j] = a, b, skin.at(a, b)
            first = G[:, :, 2].copy()
            for _ in range(4):
                G[1:-1, 1:-1, 2] = (G[:-2, 1:-1, 2] + G[2:, 1:-1, 2] + G[1:-1, :-2, 2] + G[1:-1, 2:, 2]) / 4
            G[:, :, 2] = np.minimum(G[:, :, 2], first)
            rim = np.minimum(np.minimum(np.arange(15), np.arange(15)[::-1])[:, None], np.minimum(np.arange(7), np.arange(7)[::-1])[None])
            G[:, :, 2] -= np.where(rim == 0, .024, .046)
            B.grid(G, dark if car not in ('beetle', 'etron') else 'c:8a8171:75:0', (0, 0, -1, 0), name)
        # grip to pull it down, lock
        a = (x0 + x1) / 2 if not side else (x0 + .10 if name == 'trunk' else x1 - .10)
        f = Face(G[7 if not side else (1 if name == 'trunk' else 13), 1] + [0, .01, -.004], (-1, 0, 0), (0, 1, 0))
        B.pad(f, .16 if not side else 0, .03, 0, .115, .032, .003, .014, black, name, .001)
        f = Face((0 if not side else a, y0 + .020, skin.at(0 if not side else a, y0 + .03) - .040), (-1, 0, 0), (0, 1, 0))
        B.pad(f, 0, 0, -.002, .070, .040, .014, .006, 'c:9a9ca0:35:1', name, .002)
    # ------------------------------------------------ hinge
    q, z, into, poly, skin, free = rings['trunk']
    if side:
        out_, turn_ = SIDEWAYS[car]
        near = np.abs(q[:, 0] - q[:, 0].max()) < .10
        hinge = (float(out_), float(np.median(z[near & (q[:, 1] < 1.25)])) - .012, turn_, 1.0)
        for name in names:
            s = 1 if name == 'trunk' else -1
            for y in (poly.bounds[1] + .12, min(poly.bounds[3], 1.25) - .12):
                B.box(Face((s * (out_ + .004), y, hinge[1] - .03), (0, 0, 1), (0, 1, 0)), 0, 0, -.014, .050, .060, .028, 'c:55575b:50:1', .003, 'keep')
    else:
        high = q[:, 1] > q[:, 1].max() - .02
        if below:
            roof = [p[t] for g, m, p, n, uv, t in parts if g in ('body', 'trunk') and m not in ('glass', 'lens')]
            roof = np.concatenate(roof).reshape(-1, 3)
            k = (np.abs(roof[:, 2] - zh) < .06) & (np.abs(roof[:, 0]) < .3)
            yh = roof[k, 1].max() if k.any() else q[:, 1].max()
            hy, hz = yh - .030, zh + .004
            wide = np.abs(roof[(np.abs(roof[:, 2] - zh) < .05) & (roof[:, 1] > yh - .12)][:, 0]).max()
            wide = min(wide, .62)
            drop = lambda a: .05 * (abs(a) / wide) ** 4
            if car == 'gran':  # as its roof
                above = Skin([('x', 'paint', *x[2:]) for x in parts if x[0] in ('body', 'trunk') and x[1] == 'paint'], 'x', [0, 2], 1)
                wide = .55
                drop = lambda a: yh - (above.at(a, zh - .01) + above.at(a, zh + .01)) / 2
            tops = [np.array([[(a, yh - .010 - drop(a) - d, zh + dz) for a in np.linspace(-wide, wide, 21)] for d, dz in rows]) for rows in (((0, -.002), (.030, -.002), (.032, .035), (.060, .040)), ((.002, .003), (.024, .003), (.026, .10)))]
            B.grid(tops[0], 'paint', (0, .3, 1, 0), 'keep')
            B.grid(tops[1], 'paint', (0, -.3, -1, 0), 'trunk')
        else:
            hy, hz = q[high, 1].mean() - .016, float(z[high].mean()) - .010
        low = q[:, 1] < q[:, 1].min() + .02
        tip = np.arctan2(hy - q[low, 1].mean(), z[low].mean() - hz)
        hinge = (float(hy), float(hz), -float(np.clip(tip + (.20 if car not in ('ccc', 'tesla') else .75), .85, 1.42)), 0.0)
        for s in (-1, 1):  # gas springs and arms
            f = Face((s * .36, hy - .012, hz - .02), (1, 0, 0), (0, 0, -1))
            B.box(f, 0, 0, -.010, .045, .075, .018, 'c:55575b:50:1', .003, 'keep')
    # ------------------------------------------------ the space behind the seats
    if car in ('mini21', 'niro'):  # what the model had in the place of the boot, for finish() to take out
        pass
    P, T, at = [], [], 0
    for g, m, p, n, uv, t in solid:
        if len(t) and m not in ('glass', 'lens') and not g.startswith(('trunk', 'lamp', 'wheel', 'door', 'rdoor', 'hood', 'cal', 'steer')) and g != 'keep':
            P.append(p), T.append(t + at)
            at += len(p)
    tri = np.vstack(P)[np.vstack(T)].astype(np.float32)
    box, link, order = raytrace.build_bvh(tri)
    tri = tri[order]
    sill = min(rings[n][0][:, 1].min() for n in names)
    full = shapely.union_all([rings[n][3] for n in names]).buffer(.01)
    reach = lambda y: (lambda l: min(abs(l.bounds[0]), abs(l.bounds[2])) if not l.is_empty else .4)(full.intersection(shapely.LineString([(-2, y), (2, y)])))
    floor = max(sill - .075, {'ccc': .50, 'tesla': .46, 'wrangler': .60, 'patrol': .645, 'etron': .69}.get(car, .40))
    belt = {'ccc': 1.02, 'tesla': 1.00, 'wrangler': 1.02}.get(car, min(eye[1] - .20, 1.24))
    w = min(reach(sill + .06) - .015, wheels[1][0] - .19, .56)
    rear = lambda a, b: rings['trunk' if a > -.16 or len(names) < 2 else 'trunk_l'][4].at(a, max(b, sill + .012)) - .078
    zr = min(rear(a, sill + .05) for a in (-w, 0, w))
    q, z = rings['trunk'][:2]
    k = q[:, 0] > .25
    o = np.argsort(q[k][:, 1])
    edge_z = lambda y: float(np.interp(y, q[k][o][:, 1], z[k][o])) - .055  # the body beside the opening at this height
    hits = []
    for y in np.linspace(floor + .10, belt - .08, 5):
        for x in (-.32, -.12, .12, .32):
            hits.append(zr - .06 - raytrace.nearest(box, link, tri, np.array([x, y, zr - .06], np.float32), np.array([0, 0, -1], np.float32))[0])
    hits = np.array(hits).reshape(5, 4)
    zf = np.maximum(np.median(hits, 1), {'ccc': 1.45, 'tesla': 1.50}.get(car, eye[2] + .75))  # where the seats begin, by height
    zf = np.minimum(zf, zr - .28)
    z0 = zf.min() - .02
    zs = np.linspace(z0, zr, 9)
    if not side:
        B.grid(np.array([[(a, floor, b) for a in np.linspace(-w, w, 7)] for b in zs]), felt, (0, 1, 0, 0), 'keep')
        # from the floor over the edge to the frame
        xs = np.linspace(-w, w, 13)
        edge = lambda x: rings['trunk'][4].at(x, sill + .012)
        B.grid(np.array([[(x, floor - .002, zr - .005), (x, floor + .02, zr + .01), (x, sill + .006, edge(x) - .085), (x, sill + .020, edge(x) - .078), (x, sill + .020, edge(x) - .046), (x, sill - .01, edge(x) - .040)] for x in xs]), dark, (0, 1, .2, 0), 'keep')
        # striker of the lock
        f = Face((0, sill + .021, edge(0) - .062), (1, 0, 0), (0, 0, -1))
        B.pad(f, 0, 0, 0, .060, .030, .003, .006, 'c:9a9ca0:35:1', 'keep', .001)
        B.tube(smooth_line([f.p(-.014, 0, .002), f.p(-.014, 0, .020), f.p(.014, 0, .020), f.p(.014, 0, .002)], 10), .0035, CHROME, 8, 'keep')
        for s in (-1, 1):
            ys = np.linspace(floor, belt, 8)
            back = lambda y: min(rear(s * min(w, reach(max(y, sill + .02)) - .02), y), edge_z(max(y, sill + .03)))
            wall = np.array([[(s * w, y, z0 + (min(back(y), zr + .25) - z0) * k) for k in np.linspace(0, 1, 9)] for y in ys])
            B.grid(wall, felt, (-s, 0, 0, 0), 'keep')
            # corner between the wall and the frame, the board above the wall
            col = np.array([[wall[i, -1], (s * (w + reach(max(y, sill + .02))) / 2, y, back(y) + .012), (s * max(reach(max(y, sill + .02)) - .018, w * .6), y, back(y) + .020)] for i, y in enumerate(ys)])
            B.grid(col, dark, (-s, 0, .6, 0), 'keep')
            if car not in ('ccc', 'tesla'):
                B.grid(np.array([[(s * (w - .006), belt, b), (s * (w + .07), belt + .004, b)] for b in np.linspace(z0, min(back(belt), zr + .2), 7)]), dark, (0, 1, 0, 0), 'keep')
            f = Face((s * (w - .001), floor + .16, zr - .20), (0, 0, s), (0, 1, 0))
            B.pad(f, 0, 0, -.002, .20, .13, .006, .016, black, 'keep', .002)  # flap of the wheel arch
            B.pad(f, 0, .085, 0, .040, .020, .006, .004, 'c:e8e8e2:20:0', 'keep', .001)  # lamp
        if car in ('ccc', 'tesla', 'niro', 'mini21'):
            B.grid(np.array([[(a, y, z0 + .10 * (y - floor)) for a in np.linspace(-w, w, 5)] for y in np.linspace(floor, belt + (.04 if car in ('ccc', 'tesla') else -.02), 4)]), felt, (0, 0, 1, 0), 'keep')
        if car in ('ccc', 'tesla'):
            B.grid(np.array([[(a, belt + .04, b) for a in np.linspace(-w, w, 5)] for b in np.linspace(z0, z0 + .30, 3)]), felt, (0, -1, 0, 0), 'keep')
        lid_ = Face((0, floor + .001, zr - .035), (1, 0, 0), (0, 0, -1))
        B.pad(lid_, 0, 0, -.002, .10, .030, .004, .010, black, 'keep', .001)  # loop of the floor, the spare wheel is below
        if zr - zf.max() > .30 and car not in ('tesla',):  # red triangle in its box, first aid
            f = Face((-w + .13, floor + .001, zr - .15), (1, 0, 0), (0, 0, -1))
            B.pad(f, 0, 0, 0, .20, .13, .075, .012, 'c:a3231b:55:0', 'keep', .006)
            B.box(f, 0, 0, .0755, .055, .017, .001, 'c:eeeeea:60:0', 0, 'keep'), B.box(f, 0, 0, .0757, .017, .055, .001, 'c:eeeeea:60:0', 0, 'keep')
    else:
        if car == 'patrol':  # trim over the wheels
            for s in (-1, 1):
                z1 = zr + .02
                B.grid(np.array([[(s * .60, y, b) for y in (floor, .8, 1.04)] for b in np.linspace(1.05, z1, 6)]), dark, (-s, 0, 0, 0), 'keep')
                B.grid(np.array([[(x * s, 1.04, b) for x in (.60, .72, .86)] for b in np.linspace(1.05, z1, 6)]), dark, (0, 1, 0, 0), 'keep')
                B.grid(np.array([[(x * s, y, z1) for x in (.60, .72, .84)] for y in (floor, .8, 1.04)]), dark, (0, 0, 1, 0), 'keep')
        B.grid(np.array([[(a, floor, b) for a in np.linspace(-w - .12, w + .12, 7)] for b in np.linspace(max(zf.min(), zr - .9), zr + .055, 7)]), felt, (0, 1, 0, 0), 'keep')
    return hinge
