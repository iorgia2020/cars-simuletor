"""Real buildings and sights of Greece with their measured shape. Two sources:
 - the 3D parts of buildings in OpenStreetMap (tools/landmark_parts.py): the Parliament, the University, the Parthenon ...
 - own models of what nobody has mapped in 3D (tools/landmark_models.py): windmills, walls of the Acropolis ...
Writes game/data/map/landmarks.bin: places, outlines that no other house may stand on, models in three grades of detail.
usage: build_landmarks.py <folder with osm/bld.pkl and the baked map> [name or number ...]   with names: only pictures of these"""
import os
import pickle
import struct
import sys

import numpy as np
import shapely
import zstandard

import landmark_parts as lp
from landmark_parts import M, Soup, colour, number

ROOT = os.path.normpath(os.path.join(os.path.dirname(os.path.abspath(__file__)), '..'))
OUT = os.path.join(ROOT, 'game', 'data', 'map', 'landmarks.bin')
GLASS = {'#94a9a2', '#9ab5bd', '#acbaac', '#b9dcff', '#868eab', '#88aff2', '#a8b1bb'}  # colours that the mappers use for panes
WINDOW = (92, 104, 108)

# What the photographs show and the map does not say: walls, columns, colours of single buildings. Key: number of the building's outline or part of its name
CARE = {
    'Βουλή των Ελλήνων': dict(name='Βουλή', order='doric', wall=(230, 202, 152), trim='marble', white=(236, 230, 214)),
    'Πανεπιστήμιον': dict(order='ionic', trim='marble', colours={'#e8d2ba': ((236, 216, 186), 'plaster'), '#2d6644': ((38, 84, 60), 'wood'), '#c04c27': ((168, 74, 44), 'plaster'), '#8a4837': ((172, 92, 62), 'tiles')}),
    'Βαλλιάνειος Βιβλιοθήκη': dict(order='doric', wall_m='marble', colours={'#f0f0f0': ((238, 232, 218), 'marble'), '#747371': ((96, 92, 84), 'dark'), '#948472': ((176, 164, 146), 'marble'), '#4c2400': ((84, 52, 30), 'wood'), '#afa8af': ((170, 166, 158), 'lead')}),
    'Ακαδημία Αθηνών': dict(order='ionic', colours={'#e6e7e5': ((238, 232, 220), 'marble'), '#112d00': ((40, 62, 44), 'wood'), '#e0a945': ((206, 160, 72), 'gold'), '#0d799c': ((44, 104, 140), 'pattern'), '#ae9e94': ((204, 190, 172), 'marble'), '#bf7a67': ((176, 98, 66), 'tiles')}),
    'Παρθενών': dict(order='doric', white=(226, 206, 172), trim='marble'),
    'Στοά του Αττάλου': dict(order='doric', white=(232, 218, 190), trim='marble'),
    'Ζάππειον': dict(order='corinthian'),
}


class Source:
    def __init__(self, folder):
        sys.path.insert(0, os.path.join(folder, 'src'))
        import common
        self.c, self.folder, self.more = common, folder, {}
        self.coast = np.load(os.path.join(folder, 'bake_sdf.npy'), mmap_mode='r')
        self.style = np.load(os.path.join(folder, 'style.npy'))
        self.ground = np.load(os.path.join(folder, 'bake_ground.npy'), mmap_mode='r')
        self.A = pickle.load(open(os.path.join(folder, 'osm', 'bld.pkl'), 'rb'))
        self.q = shapely.from_wkb(np.array([a[3] for a in self.A], object))
        part = np.array([a[2].get('building:part', 'no') not in ('no', '') for a in self.A])
        self.P, self.O = np.nonzero(part)[0], np.nonzero(~part)[0]
        # parts belong to the outline that covers their middle, else to their neighbours
        c = shapely.centroid(self.q[self.P])
        T = shapely.STRtree(self.q[self.O])
        i, j = T.query(c, predicate='within')
        big = shapely.area(self.q[self.O])[j]
        o = np.lexsort((-big, i))
        i, j = i[o], j[o]
        first = np.concatenate([[True], i[1:] != i[:-1]]) if len(i) else np.zeros(0, bool)
        owner = np.full(len(self.P), -1)
        owner[i[first]] = self.O[j[first]]
        t = shapely.STRtree(self.q[self.P])
        a, b = t.query(shapely.buffer(self.q[self.P], 3e-6), predicate='intersects')
        from scipy.sparse import coo_matrix
        from scipy.sparse.csgraph import connected_components
        n, l = connected_components(coo_matrix((np.ones(len(a)), (a, b)), shape=(len(self.P),) * 2))
        # touching parts with different outlines stay apart; without one they join a neighbour
        self.groups = {}
        for k in range(len(self.P)):
            self.groups.setdefault((l[k], owner[k]), []).append(self.P[k])
        loose = [k for k in self.groups if k[1] < 0]
        for k in loose:
            others = [q for q in self.groups if q[0] == k[0] and q[1] >= 0]
            if others:
                self.groups[max(others, key=lambda q: len(self.groups[q]))] += self.groups.pop(k)

    def load(self, *groups):
        for g in groups:
            if g not in self.more:
                self.more[g] = pickle.load(open(os.path.join(self.folder, 'osm', g + '.pkl'), 'rb'))
        return [a for g in groups for a in (self.A if g == 'bld' else self.more[g])]

    def shape(self, number_):
        """Something of the map by its number: pieces in metres from a place that is returned too"""
        for a in self.load('bld', 'areas', 'barrier'):
            if a[1] == number_:
                g = self.xz(shapely.from_wkb(a[3]))
                c = np.asarray(g.centroid.coords)[0]
                at = (round(float(c[0])), round(float(c[1])))
                g = shapely.transform(g, lambda p: p - np.array(at))
                return (list(shapely.get_parts(g)) if g.geom_type.startswith('Multi') else [g]), at
        raise KeyError(number_)

    def sea(self, x, z):  # metres to the coast, below 0 in the water
        u, v = (x - self.c.OX) / 2048, (z - self.c.OZ) / 2048
        i, j = int(u), int(v)
        a, b = (u - i) * 128, (v - j) * 128
        k, l = min(int(a), 127), min(int(b), 127)
        t = self.coast[j, i][l:l + 2, k:k + 2].astype(float)
        f, g = a - k, b - l
        return (t[0, 0] * (1 - f) + t[0, 1] * f) * (1 - g) + (t[1, 0] * (1 - f) + t[1, 1] * f) * g

    def region(self, x, z):
        return int(self.style[int((z - self.c.OZ) // 2048), int((x - self.c.OX) // 2048)])

    def xz(self, geom, at=(0, 0)):
        def f(p):
            x, z = self.c.fwd(p[:, 0], p[:, 1])
            return np.c_[x - at[0], z - at[1]]
        return shapely.transform(geom, f)

    def height(self, x, z):  # of the ground, as the game reads it: a grid of 32 m
        u, v = (np.asarray(x) - self.c.OX) / 32, (np.asarray(z) - self.c.OZ) / 32
        i, j = np.floor(u).astype(int), np.floor(v).astype(int)
        f, g = u - i, v - j
        G = self.ground
        return (G[j, i] * (1 - f) + G[j, i + 1] * f) * (1 - g) + (G[j + 1, i] * (1 - f) + G[j + 1, i + 1] * f) * g


def look(tags, care, thin=True):
    """Colour and material of the walls and of the roof"""
    b, r = tags.get('building:colour') or tags.get('colour'), tags.get('roof:colour')
    mat, rmat = (tags.get('building:material') or tags.get('material') or '').lower(), (tags.get('roof:material') or '').lower()
    own = {k.lower(): v for k, v in care.get('colours', {}).items()}
    kinds = dict(marble='marble', limestone='ashlar', sandstone='ashlar', stone='ashlar', masonry='ashlar', brick='brick', bricks='brick', plaster='plaster', glass='glass', mirror='glass', concrete='concrete', wood='wood',
                 metal='metal', steel='metal', metal_plates='metal', copper='bronze', roof_tiles='tiles', tile='tiles', tiles='tiles', eternit='tiles', slate='lead', lead='lead', tar_paper='concrete', granite='ashlar', plastic='metal')

    def one(v, m, base, roof):
        k = (v or '').lower().strip()
        if k in own:
            return own[k]
        if k in GLASS and thin:
            return WINDOW, 'glass'
        c = colour(v)
        if k in GLASS:
            c = (214, 208, 196)
        t = kinds.get(m)
        if c is None:
            c = dict(tiles=(186, 104, 68), lead=(120, 126, 130), bronze=(104, 140, 122), ashlar=(212, 196, 164), marble=(236, 230, 216), brick=(168, 92, 66), glass=WINDOW, wood=(116, 78, 48), concrete=(186, 182, 174), metal=(190, 194, 198)).get(t) or base
        hi, lo = max(c), min(c)
        if t is None:
            if roof and c[0] > 130 and c[0] - c[2] > 55:
                t = 'tiles'
            elif lo > 225 and care.get('trim'):
                t, c = care['trim'], care.get('white', c)
            elif hi < 60:
                t = 'dark'
            elif roof and hi - lo < 22 and hi < 200:
                t = 'concrete'
            elif not roof and hi - lo > 90 and hi == c[2]:
                t = 'wood'
            else:
                t = 'plaster'
        if t == 'plaster' and care.get('wall') and hi - lo > 40 and c[0] > c[2] + 40:
            c = care['wall']
        return c, t

    wall = one(b, mat, care.get('wall', (232, 222, 202)), False)
    roof = one(r, rmat, wall[0], True) if (r or rmat) else (wall if wall[1] != 'glass' else ((150, 148, 142), 'concrete'))
    return wall, roof


PLAIN = {'yes', 'residential', 'commercial', 'house', 'apartments', 'hotel', 'retail', 'public', 'office', 'school', 'civic', 'hospital', 'government'}


def ordinary(S, key):
    """Boxes without colours and roofs: the map builder draws such a house better, with its windows and balconies"""
    if key[1] < 0:
        return False
    t, parts = S.A[key[1]][2], [S.A[i][2] for i in S.groups[key]]
    if t.get('building') not in PLAIN or care_of(t.get('name', '')):
        return False
    if all((number(p.get('min_height')) or number(p.get('building:min_level')) * 3.2) > 3 for p in parts):
        return True  # only the upper floors are mapped: they would hang in the air
    if any(k in t for k in ('historic', 'heritage', 'man_made', 'wikidata', 'wikipedia')) or t.get('tourism', 'hotel') != 'hotel' or t.get('amenity', 'school') != 'school':
        return False
    return not any(p.get('roof:shape', 'flat') != 'flat' or p.get('building:part') == 'column' or any('colour' in k or 'material' in k for k in p) for p in parts)


def care_of(name):
    for k, v in CARE.items():
        if name and k in name:
            return v
    return {}


def from_parts(S, key):
    """Models of one building in three grades, its outline and its place"""
    ids, own = S.groups[key], S.A[key[1]] if key[1] >= 0 else None
    tags = own[2] if own else {}
    name = tags.get('name', '')
    care = care_of(name)
    c = np.asarray(shapely.unary_union(shapely.centroid(S.q[ids])).centroid.coords)[0]
    ox, oz = (float(v) for v in S.c.fwd(c[0], c[1]))
    ox, oz = round(ox), round(oz)
    outline = S.xz(own[3] and shapely.from_wkb(own[3]), (ox, oz)) if own else None
    P = []
    for i in ids:
        t = S.A[i][2]
        lv = number(t.get('building:levels'))
        rise = number(t.get('roof:height')) or (number(t.get('roof:levels')) * 2.5 if t.get('roof:shape', 'flat') != 'flat' else 0)
        h = number(t.get('height')) or (lv * 3.2 + rise) or number(tags.get('height')) or number(tags.get('building:levels')) * 3.2 or 4.0
        y0 = number(t.get('min_height')) or number(t.get('building:min_level')) * 3.2
        if h <= y0 + 0.02:
            continue
        if t.get('roof:shape') not in (None, 'flat') and not rise:
            rise = min((h - y0) * 0.35, 2.5)
        g = S.xz(S.q[i], (ox, oz))
        if not g.is_valid:
            g = g.buffer(0)
        for p in shapely.get_parts(g):
            if p.geom_type == 'Polygon' and p.area > 0.004:
                P.append((shapely.simplify(p, 0.012), y0, h, rise, t))
    if not P:
        return None
    if outline is None or outline.is_empty:
        outline = shapely.unary_union([p[0].buffer(0.4) for p in P]).buffer(-0.4)
    lods = [Soup(), Soup(), Soup()]
    for p, y0, h, rise, t in P:
        b = p.minimum_rotated_rectangle
        thin = b.area / max(b.length / 2, 1e-6) < 1.3 or p.area < 6  # a pane, not a platform of the same colour
        wall, roof = look(t, care, thin)
        d = number(t.get('roof:direction'), None)
        pane = wall[1] == 'glass'
        order = care.get('order', 'plain')
        if t.get('building:part') == 'column':
            order = care.get('order', 'doric')
        size = max(p.bounds[2] - p.bounds[0], p.bounds[3] - p.bounds[1], h - y0)
        for k, s in enumerate(lods):
            if k == 1 and (size < 0.7 or p.area * (h - y0) < 0.03) or k == 2 and (size < 2.2 or p.area * (h - y0) < 1.2):
                continue
            q = p if k == 0 else shapely.simplify(p, 0.05 if k == 1 else 0.25)
            if q.is_empty or q.geom_type != 'Polygon':
                continue
            shape = t.get('roof:shape', 'flat')
            low = y0 if y0 > 0.3 else -3.0  # down into the ground
            lp.part(s, q, low, h, wall, roof, shape, rise, d, t.get('roof:orientation') == 'across', order, 2 - k, bottom=k < 2, pane=pane)
    return dict(name=care.get('name') or name, x=ox, z=oz, lods=[s.arrays() for s in lods], outline=outline, parts=len(P), P=P)


def welded(lod, scale):
    """Corners that are the same become one; everything in small whole numbers"""
    p, n, c, m, u, w = lod
    k = len(p) * 3
    if not k:
        return np.zeros((0, 13), np.int32), np.zeros(0, np.uint32)
    q = np.rint(p.reshape(-1, 3) / scale)
    a = n.reshape(-1, 3) / np.maximum(np.abs(n.reshape(-1, 3)).sum(1, keepdims=True), 1e-9)  # octahedral direction, y up as in Math.h
    o = np.where(a[:, 2:] >= 0, a[:, :2], (1 - np.abs(a[:, [1, 0]])) * np.where(a[:, :2] >= 0, 1, -1))
    w2 = w.reshape(-1, 2)
    v = np.c_[q, np.rint(np.clip(o, -1, 1) * 127), np.rint(np.repeat(c, 3, 0)), np.repeat(m, 3), np.rint(u.reshape(-1, 2) / 0.02), np.rint(np.clip(w2, 0, 31) * 8)].astype(np.int32)
    v[:, 9:11] = ((v[:, 9:11] + 32768) & 65535) - 32768
    x, first, inv = np.unique(v, axis=0, return_index=True, return_inverse=True)
    order = np.argsort(first)  # in the order of the triangles: compresses better
    rank = np.empty(len(order), np.int64)
    rank[order] = np.arange(len(order))
    t = rank[inv.ravel()].reshape(-1, 3)
    t = t[(t[:, 0] != t[:, 1]) & (t[:, 1] != t[:, 2]) & (t[:, 0] != t[:, 2])]
    return x[order], t.ravel().astype(np.uint32)


def block(v, t):
    """Structure of arrays: every column on its own, first differences"""
    out = [struct.pack('<II', len(v), len(t))]
    for i in range(v.shape[1]):
        wide = i < 3 or 9 <= i < 11
        x = np.diff(v[:, i], prepend=0)
        out += [(x & 255).astype('u1').tobytes(), ((x >> 8) & 255).astype('u1').tobytes()] if wide else [(x & 255).astype('u1').tobytes()]
    d = np.diff(t.astype(np.int64), prepend=0)
    out += [((d >> (8 * i)) & 255).astype('u1').tobytes() for i in range(3)]
    return b''.join(out)


def solid(model):
    """Triangles that stop a car or a person: everything below this height"""
    high = model.get('solid_high', 5.0)
    p = model.get('solid')
    if p is None:
        p = model['lods'][1][0]
    if not len(p):
        return np.zeros((0, 3, 3), np.float32)
    n = np.cross(p[:, 1] - p[:, 0], p[:, 2] - p[:, 0])
    size = np.linalg.norm(n, axis=1)
    return p[(p[..., 1].min(1) < high) & (p[..., 1].max(1) > 0.05) & (size > 0.04)].astype(np.float32)


def write(models, path):
    z = zstandard.ZstdCompressor(level=19)
    head, body, at, known = [], [], 0, {}
    for m in models:
        pts = np.concatenate([l[0].reshape(-1, 3) for l in m['lods'] if len(l[0])])
        lo, hi = pts.min(0), pts.max(0)
        scale = max(np.abs(pts).max() / 32000, 0.002)
        name = m['name'].encode()[:60]
        h = struct.pack('<B', len(name)) + name + struct.pack('<ddf6ff', m['x'], m['z'], m['y'], *lo, *hi, scale)
        rings = m['rings']
        h += struct.pack('<B', len(rings))
        for kind, level, blend, q in rings:  # kind: bit 0 no other house, bit 1 level ground
            q = np.asarray(q, np.float32)
            h += struct.pack('<BffH', kind, level, blend, len(q)) + q.tobytes()
        s = solid(m)
        raws = [block(*welded(l, scale)) for l in m['lods']] + [struct.pack('<I', len(s)) + s.tobytes()]
        for r in raws:
            if r in known:
                h += known[r]
                continue
            c = z.compress(r)
            known[r] = struct.pack('<III', at, len(c), len(r))
            h += known[r]
            body.append(c)
            at += len(c)
        head.append(h)
    h = z.compress(b''.join(head))
    with open(path, 'wb') as f:
        f.write(b'GCLM' + struct.pack('<IIII', 1, len(models), len(h), sum(map(len, head))) + h + b''.join(body))
    return 20 + len(h) + at


def finished(S, m):
    """Height of the place, the ground that is made level, the outline that no other house may stand on"""
    o = m['outline'] if m['outline'] is not None else m.get('outline_for_height')
    if 'y' not in m:
        if o is None:
            m['y'] = float(S.height(m['x'], m['z']))
        else:
            q = np.concatenate([np.asarray(shapely.segmentize(g.exterior, 6).coords) for g in shapely.get_parts(o) if g.geom_type == 'Polygon'])
            m['y'] = float(np.percentile(S.height(q[:, 0] + m['x'], q[:, 1] + m['z']), m.get('percentile', 55))) + m.get('lift', 0.12)
    m['rings'] = list(m.get('rings', []))
    if m['outline'] is not None:
        for g in shapely.get_parts(m['outline']):
            if g.geom_type == 'Polygon' and g.area > 0.5:
                m['rings'].append((m.get('kind', 3), m['y'], 5.0, np.asarray(shapely.simplify(shapely.buffer(g, 0.6, join_style='mitre'), 0.2).exterior.coords)[:-1]))
    return m


ACROPOLIS = 150.6  # height of the ground on the rock


def large_ones(S, lm, add):
    """Stadiums, the Niarchos centre, the Lycabettus, the temple of Zeus ... from their outlines on OpenStreetMap"""
    one = lambda i: shapely.unary_union(S.shape(i)[0])
    both = lambda i, at: shapely.transform(one(i), lambda p: p + np.array(S.shape(i)[1]) - np.array(at))
    at = S.shape(1404718)[1]
    add(lm.arena, one(1404718), at, 'Στάδιο Γεώργιος Καραϊσκάκης', 27.0, [(178, 30, 28), (178, 30, 28), (178, 30, 28), (226, 224, 220)], (((190, 186, 178), 'concrete'), ((64, 78, 88), 'glass'), ((176, 34, 30), 'metal')), masts=14)
    at = S.shape(13103279)[1]
    add(lm.arena, one(13103279), at, 'Αγιά Σοφιά - OPAP Arena', 29.0, [(222, 178, 30), (222, 178, 30), (34, 34, 36), (222, 178, 30)], (((196, 170, 126), 'ashlar'), ((168, 104, 70), 'brick'), ((52, 60, 66), 'glass')), roof=(226, 226, 220), masts=0)
    at = S.shape(2991844)[1]
    add(lm.olympic_stadium, S, one(2991844), [both(2990743, at), both(2990744, at)], at)
    at = S.shape(268204000)[1]
    add(lm.peace_stadium, S, one(268204000), both(3596004, at), at)
    add(lm.niarchos, S, one(376880079), S.shape(376880079)[1])
    add(lm.lycabettus, S, one(391814751), S.shape(391814751)[1])
    add(lm.olympieion, S, one(63765671), S.shape(63765671)[1])
    q = [a for a in S.load('bld') if a[2].get('name') == 'Ακαδημία Αθηνών' and 'building' in a[2]]
    if q:
        add(lm.academy_columns, S, one(q[0][1]), S.shape(q[0][1])[1])


def rock_heights():
    """The heights of game/data/map/rocks.bin as a function"""
    b = open(os.path.join(ROOT, 'game', 'data', 'map', 'rocks.bin'), 'rb').read()
    x0, z0, nx, nz, step, size = struct.unpack('<iiiifI', b[4:28])
    raw = np.frombuffer(zstandard.ZstdDecompressor().decompress(b[28:], max_output_size=size), np.uint8).astype(np.uint16)
    v = np.cumsum((raw[:nx * nz] | raw[nx * nz:] << 8).reshape(nz, nx), axis=1, dtype=np.uint64) & 65535
    return lambda x, z: float(v[int(np.clip(round((z - z0) / step), 0, nz - 1)), int(np.clip(round((x - x0) / step), 0, nx - 1))] >> 1) / 16


def own_models(S):
    """Everything from tools/landmark_models.py at its place"""
    import landmark_models as lm
    out = []

    def add(f, *a, **k):
        try:
            m = f(*a, **k)
            if m and len(m['lods'][0][0]):
                out.append(m)
        except Exception as e:  # one broken outline must not stop the others
            print('  not built:', f.__name__, repr(e)[:160])

    out += lm.meteora(S, rock_heights())
    mills = [a for a in S.load('bld', 'areas', 'points') if a[2].get('man_made') == 'windmill' or a[2].get('building') == 'windmill']
    seen = []
    for a in mills:
        g = S.xz(shapely.from_wkb(a[3]))
        c = np.asarray(g.centroid.coords)[0]
        if any(np.hypot(*(c - q)) < 5 for q in seen):
            continue
        seen.append(c)
        t, d = a[2], 2 * np.sqrt(g.area / np.pi) if g.area > 12 else 6.2
        broken = t.get('ruins') in ('yes', 'windmill') or t.get('historic') == 'ruins' or t.get('building') == 'ruins' or t.get('disused') == 'yes' and 'tourism' not in t or (g.area < 1 and a[1] % 5 < 2 and 'name' not in t and 'tourism' not in t)
        if a[1] and 25.325 < shapely.from_wkb(a[3]).centroid.x < 25.327 and 37.444 < shapely.from_wkb(a[3]).centroid.y < 37.4448:
            broken = False  # the row above the harbour of Mykonos
        m = lm.windmill(c, d, S.region(*c), broken, 300.0 if 25 < shapely.from_wkb(a[3]).centroid.x < 25.6 else 330.0, a[1] % 9973)
        if g.area > 12:
            m['outline'] = shapely.unary_union([m['outline'], shapely.transform(shapely.simplify(g, 0.3), lambda p: p - np.array([m['x'], m['z']]))]).convex_hull
        out.append(m)
    print('windmills', len(out))
    k = len(out)
    for a in S.load('areas', 'barrier'):
        t = a[2]
        if t.get('amenity') == 'fountain' and a[3][1] in (3, 6):
            for g in shapely.get_parts(S.xz(shapely.from_wkb(a[3]))):
                if g.geom_type == 'Polygon' and 2.5 < g.area < 4000 and g.is_valid:
                    c = np.asarray(g.centroid.coords)[0]
                    at = (round(float(c[0])), round(float(c[1])))
                    add(lm.fountain, shapely.transform(shapely.Polygon(g.exterior), lambda p: p - np.array(at)), t, at)
    print('fountains', len(out) - k)
    k = len(out)
    for a in S.load('areas'):
        t = a[2]
        if t.get('man_made') not in ('pier', 'breakwater', 'groyne') or t.get('floating') == 'yes':
            continue
        g = S.xz(shapely.from_wkb(a[3]))
        if g.geom_type == 'LineString':
            w = number(t.get('width')) or (5.0 if t['man_made'] != 'pier' else 2.4)
            g = g.buffer(min(w, 12) / 2, cap_style='flat', join_style='mitre')
        for g in shapely.get_parts(g):
            if g.geom_type != 'Polygon' or not 8 < g.area < 60000:
                continue
            c = np.asarray(g.centroid.coords)[0]
            at = (round(float(c[0])), round(float(c[1])))
            if S.sea(*np.asarray(g.representative_point().coords)[0]) > 12:
                continue  # part of the land already
            q = shapely.transform(g, lambda p: p - np.array(at))
            add(lm.pier, shapely.simplify(q if q.is_valid else q.buffer(0), 0.08), at, dict(t, man_made='breakwater' if t['man_made'] == 'groyne' else t['man_made']))
    print('piers', len(out) - k)
    # columns that stand alone, joined to one model when they are neighbours
    c = [S.xz(shapely.from_wkb(a[3])) for a in S.A if a[2].get('building') == 'column']
    if c:
        xy = np.array([np.asarray(g.centroid.coords)[0] for g in c])
        left = set(range(len(c)))
        while left:
            q, group = [left.pop()], []
            while q:
                i = q.pop()
                group.append(i)
                near = [j for j in left if np.hypot(*(xy[j] - xy[i])) < 40]
                left -= set(near)
                q += near
            at = tuple(round(float(v)) for v in xy[group].mean(0))
            lon, lat = S.c.inv(*at)
            if abs(lon - 23.7331) < 0.001 and abs(lat - 37.9693) < 0.001:
                continue  # see olympieion()
            zeus = abs(lon - 23.7331) < 0.001 and abs(lat - 37.9693) < 0.001
            add(lm.columns, [shapely.transform(c[i], lambda p: p - np.array(at)) for i in group], at, 'Ναός του Ολυμπίου Διός' if zeus else 'Κίονες', 17.2 if zeus else 6.5, 'corinthian' if zeus else 'ionic')
            print('  columns', len(group), '%.5f %.5f' % (lon, lat))
    # the Acropolis: one level ground inside of its wall
    g, at = S.shape(12352553)
    ring = shapely.unary_union(g).buffer(16).buffer(0)  # closed at the gate, then filled
    ring = max((shapely.Polygon(q.exterior) for q in shapely.get_parts(ring)), key=lambda q: q.area).buffer(-16.6).buffer(0)
    ring = max(shapely.get_parts(ring), key=lambda q: q.area)
    print('  wall of the Acropolis %.0f m, %.0f m2' % (ring.length, ring.area))
    add(lm.ring_wall, shapely.LineString(ring.exterior.coords), at, 'Ακρόπολη', ACROPOLIS, S, closed=ring)
    out[-1]['rings'] = [(2, ACROPOLIS, 0.6, np.asarray(shapely.simplify(max(shapely.get_parts(ring.buffer(-0.6)), key=lambda q: q.area), 0.5).exterior.coords)[:-1])]
    out[-1]['solid'] = np.zeros((0, 3, 3))
    add(lm.erechtheion, S, ACROPOLIS)
    add(lm.propylaia, S, ACROPOLIS)
    add(lm.nike, S, ACROPOLIS)
    add(lm.hadrians_arch, S)
    g, at = S.shape(13249184)
    add(lm.theatre, shapely.unary_union(g), at, 'Ωδείο Ηρώδου του Αττικού', rows=32, wall=4.0, turn=192, front=26.0)
    g, at = S.shape(694700578)
    add(lm.theatre, shapely.unary_union(g), at, 'Θέατρο του Διονύσου', rows=24, turn=183, col=HONEY)
    u = [a for a in S.A if a[2].get('building') and abs(shapely.from_wkb(a[3]).centroid.x - 23.7411) < 0.0006 and abs(shapely.from_wkb(a[3]).centroid.y - 37.9683) < 0.0006]
    if u:
        g, at = S.shape(max(u, key=lambda a: shapely.from_wkb(a[3]).area)[1])
        add(lm.panathenaic, S, max(g, key=lambda q: q.area), at)
    add(lm.unknown_soldier, S)
    large_ones(S, lm, add)
    add(lm.paraportiani, S)
    b = np.load(os.path.join(S.folder, 'bld_a.npz'))
    x, z = S.c.fwd(25.3259, 37.4459)
    o = np.concatenate([[0], np.cumsum(b['nv'].astype(int))])
    near = np.nonzero(np.hypot(b['cen'][:, 0] - x, b['cen'][:, 1] - z) < 130)[0]
    at = (round(float(x)), round(float(z)))
    xy = b['xy']
    houses = [shapely.Polygon(xy[o[k]:o[k + 1]] - np.array(at)) for k in near]
    houses = [h if h.is_valid else h.buffer(0) for h in houses]
    houses = [h for h in houses if h.geom_type == 'Polygon' and h.area > 25 and h.area < 900]
    add(lm.little_venice, S, houses, lambda p: S.sea(p[0] + at[0], p[1] + at[1]) < 3.0, at)
    add(lm.cruise_ship, (116946, 102745), float(np.arctan2(250, 513)))
    return out


HONEY = (226, 204, 168)


def picture(model, file, azimuth, distance, eye=6.0, lod=0, size=(1100, 560), fov=46, target=None):
    sys.path.insert(0, os.environ.get('LOOK', ''))
    import view
    p, _, c, m, _, _ = model['lods'][lod]
    r = np.abs(p[..., [0, 2]]).max()
    a = np.radians(azimuth)
    e = (np.sin(a) * r * distance, eye, -np.cos(a) * r * distance)
    view.shade(p, (c / 255.0) ** 1.0, e, target or (0, p[..., 1].max() * 0.42, 0), fov, size, out=file)


if __name__ == '__main__':
    S = Source(sys.argv[1])
    print(len(S.P), 'parts', len(S.groups), 'buildings')
    if len(sys.argv) > 2:
        made = [finished(S, m) for m in own_models(S)] if any(v.startswith('+') for v in sys.argv[3:]) else []
        for spec in sys.argv[3:]:
            q = spec.split(',')
            for m in made:
                if q[0][0] == '+' and q[0][1:] in m['name']:
                    print(m['name'], 'triangles', [len(v[0]) for v in m['lods']], 'at', m['x'], m['z'], 'y %.1f' % m['y'])
                    picture(m, '%s_%s.png' % (sys.argv[2], q[0][1:].replace(' ', '')[:9]), float(q[1]) if len(q) > 1 else 225, float(q[2]) if len(q) > 2 else 1.8, float(q[3]) if len(q) > 3 else 8, int(q[4]) if len(q) > 4 else 0)
                    break
            if q[0][0] == '+':
                continue
            for key in S.groups:
                n = S.A[key[1]][2].get('name', '') if key[1] >= 0 else ''
                if (q[0] in n and n) or q[0] == str(key[1]):
                    m = from_parts(S, key)
                    if m is None:
                        continue
                    print(n, key, m['parts'], 'triangles', [len(v[0]) for v in m['lods']], 'at', m['x'], m['z'], 'ground %.1f' % S.height(m['x'], m['z']))
                    picture(m, '%s_%s.png' % (sys.argv[2], q[0].replace(' ', '')[:9]), float(q[1]) if len(q) > 1 else 225, float(q[2]) if len(q) > 2 else 1.8, float(q[3]) if len(q) > 3 else 8, int(q[4]) if len(q) > 4 else 0)
                    break
        sys.exit()
    models = [finished(S, m) for m in own_models(S)]
    for key in S.groups:
        if ordinary(S, key):
            continue
        m = from_parts(S, key)
        if m and len(m['lods'][0][0]) and (m['parts'] > 1 or m['name']):
            if m['name'] == 'Παρθενών':
                m['y'] = ACROPOLIS
            models.append(finished(S, m))
    size = write(models, OUT)
    q = [np.asarray(r[3], float) + [m['x'], m['z']] for m in models for r in m['rings'] if r[0] & 1]
    np.savez(os.path.join(sys.argv[1], 'sites.npz'), xy=np.concatenate(q), nv=np.array([len(v) for v in q]))  # for the stages that place other things
    print(len(models), 'places, triangles', [sum(len(m['lods'][k][0]) for m in models) for k in range(3)], '%.1f MB' % (size / 1e6))
