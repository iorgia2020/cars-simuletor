"""Which plant of the map is made from which model, and the plants that are grown here by calculation"""
import os
import re

import numpy as np
from scipy.ndimage import distance_transform_edt

import leafpictures as pics
from gltf import Gltf, join

SOURCES = os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', 'assets', 'plants')


class Recipe:
    def __init__(self, kind, height, source='', **more):
        self.kind, self.height, self.source = kind, height, source
        self.leaf = ''  # which pieces of the model are leaves: a pattern for "path | material"
        self.wood = ''
        self.box = None  # part of the picture that holds the leaves, when leaves and bark share one mesh
        self.width = 1.0  # wider or narrower than the model
        self.sink = 0.0  # part of the height that is in the ground (roots)
        self.leaves = 12000  # most elements
        self.larger = 2.5  # leaves may grow so much in the distance
        self.cards = False  # single leaves become flat cards
        self.levels = (12000, 3000, 800, 150)  # triangles of the wood
        self.light = 1.15
        self.cover = 0.0
        self.soft = 0.55  # share of the crown's shape in the light on a leaf
        self.bare = 0  # 1: no leaves in winter
        self.shine = 0.45  # roughness of the leaves
        self.frame = 256  # pixels of one picture for far away
        self.seed = kind
        self.make = None
        self.share_leaf = self.share_bark = None  # name of the plant that has the same texture
        self.leaf_colour = self.bark_colour = None  # mean of the colour, linear
        self.contrast = 1.0
        self.leaf_picture = None  # function that draws another picture for the leaves
        self.outline = False  # the picture has no transparency: the triangles are the outline of the leaf
        self.copies = 0  # so many more twigs
        self.edit = None
        self.stretch = None  # (share of the height, factor): the crown above it becomes taller
        self.slim = 1.0  # thickness of the foot of the trunk
        self.mirror = False
        for k, v in more.items():
            assert hasattr(self, k), k
            setattr(self, k, v)

    def leaf_name(self, own):
        return self.share_leaf or own

    def bark_name(self, own):
        return self.share_bark or own


def sampled(picture, uv):
    """Colours of the picture at the given places"""
    h, w = picture.shape[:2]
    q = np.floor((uv - np.floor(uv)) * [w, h]).astype(int)
    return picture[np.minimum(q[:, 1], h - 1), np.minimum(q[:, 0], w - 1)]


def toned(picture, mean, uv, contrast=1.0):
    """Gives the part of the picture that is used (seen at uv) the wanted mean colour. Photographs are brighter than real leaves."""
    if mean is None:
        return picture
    rgb = picture[..., :3]
    if contrast != 1:
        light = np.maximum(rgb @ np.array([0.3, 0.6, 0.1], np.float32), 1e-4)
        rgb = rgb * ((light / np.median(light[picture[..., 3] > 0.5])) ** (contrast - 1))[..., None]
    for _ in range(3):
        seen = sampled(np.dstack([rgb, picture[..., 3]]), uv)
        seen = seen[seen[:, 3] > 0.5, :3]
        rgb = np.clip(rgb * (np.array(mean, np.float32) / seen.mean(0)), 0, 0.8)
    return np.dstack([rgb, picture[..., 3]]).astype(np.float32)


def inside(uv, tri, rng, n=20000):
    """Random places on the used parts of a picture"""
    t = uv[tri[rng.integers(0, len(tri), n)]]
    a = np.sort(rng.random((n, 2)), 1)
    w = np.stack([a[:, 0], a[:, 1] - a[:, 0], 1 - a[:, 1]], 1)
    return (t * w[..., None]).sum(1)


def linear_picture(picture):
    v = np.asarray(picture.convert('RGBA'), np.float32) / 255
    rgb = np.where(v[..., :3] <= 0.04045, v[..., :3] / 12.92, ((v[..., :3] + 0.055) / 1.055) ** 2.4)
    return np.dstack([rgb, v[..., 3]]).astype(np.float32)


def from_model(r, g):
    rng, prims = np.random.default_rng(r.seed), g.primitives()

    def chosen(pattern):
        return [q for q in prims if pattern and re.search(pattern, q['path'] + '|' + q['name'])]

    leaf, wood, pictures = chosen(r.leaf), chosen(r.wood), {}
    made = dict(wood=join(wood) if wood else None, leaf=join(leaf) if leaf else None, pictures=pictures)
    if wood:
        m = next(q['material'] for q in wood if g.colour_texture(q['material']) is not None)
        pictures['bark'] = linear_picture(g.picture(g.colour_texture(m)))
        t = g.normal_texture(m)
        pictures['bark_normal'] = g.picture(t).convert('RGB') if t is not None else None
    if leaf:
        picture = g.picture(g.colour_texture(leaf[0]['material']))
        if r.box:
            u0, v0, u1, v1 = r.box
            p, n, uv, tri = made['leaf']
            middle = uv[tri].mean(1)
            here = (middle[:, 0] > u0) & (middle[:, 0] < u1) & (middle[:, 1] > v0) & (middle[:, 1] < v1)
            made['leaf'] = (p, n, (uv - [u0, v0]) / [u1 - u0, v1 - v0], tri[here])
            made['wood'] = (p, n, uv, tri[~here])
            w, h = picture.size
            t = g.normal_texture(leaf[0]['material'])
            pictures['bark'], pictures['bark_normal'] = linear_picture(picture), g.picture(t).convert('RGB') if t is not None else None
            picture = picture.crop((int(u0 * w), int(v0 * h), int(u1 * w), int(v1 * h)))
        if r.outline:
            p, n, uv, tri = made['leaf']
            uv = uv - np.floor(uv.min(0) + 0.2)
            pictures['leaf'] = pics.outline_from_uv(picture, uv, tri[:40])
            made['leaf'] = (p, n, uv, tri)
        else:
            pictures['leaf'] = r.leaf_picture(picture) if r.leaf_picture else linear_picture(picture)
        for k in range(r.copies):  # the same twigs once more, turned around the trunk: a denser crown
            p, n, uv, tri = made['leaf']
            a = 2.4 * (k + 1)
            turn = np.array([[np.cos(a), 0, np.sin(a)], [0, 1, 0], [-np.sin(a), 0, np.cos(a)]])
            own = leaf_pivots(p, tri)
            q = (p - own) @ turn.T + own
            made['leaf'] = (np.r_[p, q], np.r_[n, n @ turn.T], np.r_[uv, uv], np.r_[tri, tri + len(p)])
        if r.edit:
            r.edit(r, made, rng)
    return tone(r, shaped(r, made), rng)


def shaped(r, made):
    """Mirrors, slims and stretches a plant. Pieces of the crown move as a whole, their pictures keep their shape."""
    wood, leaf = made['wood'], made['leaf']
    if r.mirror:
        for part in ('wood', 'leaf'):
            if made[part] is not None:
                p, n, uv, tri = made[part]
                made[part] = (p * [-1, 1, 1], n * [-1, 1, 1], uv, tri[:, ::-1])
        wood, leaf = made['wood'], made['leaf']
    if wood is None or (r.stretch is None and r.slim == 1):
        return made
    low, high = wood[0][:, 1].min(), max(wood[0][:, 1].max(), leaf[0][:, 1].max() if leaf is not None else -1e9)
    ground = low + r.sink * (high - low)
    foot = wood[0][wood[0][:, 1] < ground + 0.06 * (high - ground)]
    foot = (foot.min(0) + foot.max(0)) / 2

    def moved(p):
        h = np.clip((p[:, 1] - ground) / (high - ground), 0, 1)
        t = np.clip(h / 0.42, 0, 1)
        k = r.slim + (1 - r.slim) * t * t * (3 - 2 * t)
        q = p.copy()
        q[:, 0], q[:, 2] = foot[0] + (p[:, 0] - foot[0]) * k, foot[2] + (p[:, 2] - foot[2]) * k
        if r.stretch:
            y0 = ground + r.stretch[0] * (high - ground)
            q[:, 1] = np.where(p[:, 1] > y0, y0 + (p[:, 1] - y0) * r.stretch[1], p[:, 1])
        return q

    made['wood'] = (moved(wood[0]), *wood[1:])
    if leaf is not None:
        own = leaf_pivots(leaf[0], leaf[3])
        made['leaf'] = (leaf[0] + moved(own) - own, *leaf[1:])
    return made


def leaf_pivots(p, tri):
    from build_plants import pieces
    piece = np.zeros(len(p), int)
    piece[tri.reshape(-1)] = np.repeat(pieces(p, tri), 3)
    count = np.maximum(np.bincount(piece), 1)
    return np.stack([np.bincount(piece, p[:, k]) / count for k in range(3)], 1)[piece]


def bled(picture):
    """The colour of a leaf continues outside of its outline: no fringe of the background"""
    if picture[..., 3].min() > 0.5:
        return picture
    _, near = distance_transform_edt(picture[..., 3] < 0.6, return_indices=True)
    return np.dstack([picture[..., :3][near[0], near[1]], picture[..., 3]])


def tone(r, made, rng):
    if made['leaf'] is not None:
        made['pictures']['leaf'] = bled(made['pictures']['leaf'])
    for part, picture, colour, contrast in (('leaf', 'leaf', r.leaf_colour, r.contrast), ('wood', 'bark', r.bark_colour, 1.0)):
        if made[part] is not None and colour is not None:
            made['pictures'][picture] = toned(made['pictures'][picture], colour, inside(made[part][2], made[part][3], rng), contrast)
    return made


# ---------------------------------------------------------------- grown here
def tube(points, radii, sides, uv_scale=1.0):
    points, radii = np.asarray(points, float), np.asarray(radii, float)
    way = np.gradient(points, axis=0)
    way /= np.linalg.norm(way, axis=1, keepdims=True) + 1e-9
    side = np.cross(way, [0.31, 0.2, 0.93])
    side /= np.linalg.norm(side, axis=1, keepdims=True) + 1e-9
    other = np.cross(way, side)
    a = np.linspace(0, 2 * np.pi, sides + 1)
    ring = side[:, None] * np.cos(a)[None, :, None] + other[:, None] * np.sin(a)[None, :, None]
    p = points[:, None] + ring * radii[:, None, None]
    along = np.r_[0, np.cumsum(np.linalg.norm(np.diff(points, axis=0), axis=1))]
    uv = np.stack(np.broadcast_arrays(np.linspace(0, 1, sides + 1)[None], along[:, None] * uv_scale), -1)
    k = np.arange(sides)
    tri = [np.r_[np.stack([i * (sides + 1) + k, i * (sides + 1) + k + 1, (i + 1) * (sides + 1) + k], 1),
                 np.stack([i * (sides + 1) + k + 1, (i + 1) * (sides + 1) + k + 1, (i + 1) * (sides + 1) + k], 1)] for i in range(len(points) - 1)]
    return dict(p=p.reshape(-1, 3), n=ring.reshape(-1, 3), uv=uv.reshape(-1, 2), tri=np.concatenate(tri))


def card(foot, up, across, uv):
    """A flat picture that stands on foot; uv: u0, v0 (top), u1, v1 (bottom)"""
    foot, up, across = (np.asarray(q, float) for q in (foot, up, across))
    p = np.array([foot - across / 2, foot + across / 2, foot + across / 2 + up, foot - across / 2 + up])
    n = np.cross(across, up)
    n = np.tile(n / (np.linalg.norm(n) + 1e-9), (4, 1))
    u0, v0, u1, v1 = uv
    return dict(p=p, n=n, uv=np.array([[u0, v1], [u1, v1], [u1, v0], [u0, v0]], float), tri=np.array([[0, 1, 2], [0, 2, 3]]))


def ball(centre, radius, box, rng):
    """A fruit with 80 triangles, coloured by a patch of the leaf picture"""
    g = (1 + 5 ** 0.5) / 2
    v = np.array([[-1, g, 0], [1, g, 0], [-1, -g, 0], [1, -g, 0], [0, -1, g], [0, 1, g], [0, -1, -g], [0, 1, -g], [g, 0, -1], [g, 0, 1], [-g, 0, -1], [-g, 0, 1]], float)
    t = np.array([[0, 11, 5], [0, 5, 1], [0, 1, 7], [0, 7, 10], [0, 10, 11], [1, 5, 9], [5, 11, 4], [11, 10, 2], [10, 7, 6], [7, 1, 8], [3, 9, 4], [3, 4, 2], [3, 2, 6], [3, 6, 8], [3, 8, 9],
                  [4, 9, 5], [2, 4, 11], [6, 2, 10], [8, 6, 7], [9, 8, 1]])
    q = np.concatenate([np.stack([v[t[:, 0]], (v[t[:, 0]] + v[t[:, 1]]) / 2, (v[t[:, 0]] + v[t[:, 2]]) / 2], 1), np.stack([v[t[:, 1]], (v[t[:, 1]] + v[t[:, 2]]) / 2, (v[t[:, 0]] + v[t[:, 1]]) / 2], 1),
                        np.stack([v[t[:, 2]], (v[t[:, 2]] + v[t[:, 0]]) / 2, (v[t[:, 1]] + v[t[:, 2]]) / 2], 1),
                        np.stack([(v[t[:, 0]] + v[t[:, 1]]) / 2, (v[t[:, 1]] + v[t[:, 2]]) / 2, (v[t[:, 2]] + v[t[:, 0]]) / 2], 1)]).reshape(-1, 3)
    n = q / np.linalg.norm(q, axis=1, keepdims=True)
    u0, v0, u1, v1 = box
    uv = np.stack([u0 + (u1 - u0) * (0.2 + 0.6 * (n[:, 0] * 0.5 + 0.5)), v0 + (v1 - v0) * (0.2 + 0.6 * (n[:, 1] * 0.5 + 0.5))], 1)
    return dict(p=np.asarray(centre) + n * radius, n=n, uv=uv, tri=np.arange(len(q)).reshape(-1, 3))


def grow_oleander(r):
    """Many stems from the ground that lean outwards; long leaves along them, heads of flowers at the ends"""
    rng = np.random.default_rng(r.seed)
    wood, leaf = [], []
    for _ in range(26):
        a, lean, height = rng.uniform(0, 6.283), rng.uniform(0.05, 0.62), rng.uniform(1.5, 2.5)
        out = np.array([np.cos(a), 0, np.sin(a)])
        foot = out * rng.uniform(0.02, 0.22)
        t = np.linspace(0, 1, 9)
        line = foot + np.outer(t * height, [0, 1, 0]) + np.outer(t ** 1.6 * height * lean, out) + np.cumsum(rng.normal(0, 0.012, (9, 3)), 0)
        wood.append(tube(line, np.interp(t, [0, 1], [0.017, 0.005]), 5, 2))
        for s in np.r_[rng.uniform(0.18, 1, 13), 1.0]:
            k = min(int(s * 8), 7)
            at = line[k] + (line[k + 1] - line[k]) * (s * 8 - k)
            way = out * rng.uniform(0.1, 0.9) + [0, rng.uniform(0.7, 1.3), 0] + rng.normal(0, 0.35, 3)
            way /= np.linalg.norm(way)
            across = np.cross(way, rng.normal(0, 1, 3))
            across /= np.linalg.norm(across)
            size, row = rng.uniform(0.42, 0.60), rng.integers(0, 2)
            leaf.append(card(at - way * size * 0.12, way * size, across * size, (0.02, 0.5 * row, 0.48, 0.5 * row + 0.495)))
        if rng.random() < 0.85:  # flowers
            at, size = line[-1] + [0, 0.02, 0], rng.uniform(0.26, 0.36)
            for turn in (0, 1.6):
                across = np.array([np.cos(a + turn), 0, np.sin(a + turn)])
                row = rng.integers(0, 2)
                leaf.append(card(at, np.array([0, 1, 0]) * size + out * 0.06, across * size, (0.52, 0.5 * row, 0.98, 0.5 * row + 0.495)))
    picture = Gltf(os.path.join(SOURCES, r.source + '.glb')).picture(5).convert('RGBA')
    bark = Gltf(os.path.join(SOURCES, r.source + '.glb')).picture(2)
    return tone(r, dict(wood=join(wood), leaf=join(leaf), pictures=dict(leaf=pics.oleander_sheet(picture), bark=linear_picture(bark), bark_normal=None)), rng)


VINE_LOBES = [(-100, 0.62, 0.20), (-50, 0.82, 0.27), (0, 0.95, 0.30), (50, 0.82, 0.27), (100, 0.62, 0.20)]
PLANE_LOBES = [(-78, 0.62, 0.13), (-40, 0.86, 0.17), (0, 1.0, 0.20), (40, 0.86, 0.17), (78, 0.62, 0.13)]
LEAF_BOXES = [(0.04, 0.10, 0.54, 0.91), (0.57, 0.12, 0.96, 0.83)]


def grow_vine(r):
    """Four metres of a row of vines on wires: a post, four old trunks, shoots with leaves"""
    rng = np.random.default_rng(r.seed)
    wood, leaf = [], []
    wood.append(tube([[-1.98, -0.1, 0], [-1.98, 1.85, 0]], [0.04, 0.035], 6, 1.5))
    for h in (0.75, 1.2, 1.65):
        wood.append(tube([[-2, h, 0], [0, h - 0.015, 0], [2, h, 0]], [0.0025] * 3, 3))
    for x in (-1.5, -0.5, 0.5, 1.5):
        x = x + rng.uniform(-0.06, 0.06)
        t = np.linspace(0, 1, 8)
        line = np.stack([x + np.cumsum(rng.normal(0, 0.018, 8)), t * 0.78 - 0.03, np.cumsum(rng.normal(0, 0.014, 8))], 1)
        wood.append(tube(line, np.interp(t, [0, 0.2, 1], [0.05, 0.036, 0.03]) * rng.uniform(0.85, 1.15, 8), 7, 2))
        for side in (-1, 1):  # arms along the wire
            arm = np.stack([line[-1, 0] + side * np.linspace(0, 0.5, 5), 0.75 + rng.normal(0, 0.012, 5), line[-1, 2] * np.linspace(1, 0, 5)], 1)
            wood.append(tube(arm, np.linspace(0.02, 0.009, 5), 5, 2))
            for s in np.linspace(0.05, 0.5, 5):
                top = np.array([line[-1, 0] + side * s + rng.uniform(-0.12, 0.12), rng.uniform(1.45, 1.95), rng.uniform(-0.16, 0.16)])
                foot = np.array([line[-1, 0] + side * s, 0.76, 0])
                q = np.linspace(0, 1, 6)[:, None]
                shoot = foot + (top - foot) * q + np.sin(q * np.pi) * [0, 0, rng.uniform(-0.13, 0.13)]
                wood.append(tube(shoot, np.linspace(0.006, 0.002, 6), 3, 2))
                for u in rng.uniform(0.02, 1, 17):
                    k = min(int(u * 5), 4)
                    at = shoot[k] + (shoot[k + 1] - shoot[k]) * (u * 5 - k)
                    facing = np.array([rng.normal(0, 0.45), rng.uniform(0.1, 0.9), rng.choice([-1, 1]) * rng.uniform(0.4, 1)])
                    facing /= np.linalg.norm(facing)
                    down = np.array([rng.normal(0, 0.35), -1, 0]) - facing * np.dot([0, -1, 0], facing)
                    down /= np.linalg.norm(down)
                    size = rng.uniform(0.11, 0.17)
                    stalk = at + facing * rng.uniform(0.03, 0.11)
                    across = np.cross(facing, down)
                    leaf.append(card(stalk + down * size, -down * size, across * size, LEAF_BOXES[rng.integers(0, 2)]))
    bark = Gltf(os.path.join(SOURCES, r.source + '.glb')).picture(2)
    leaves = pics.palmate_leaves(LEAF_BOXES, VINE_LOBES, (98, 130, 50), 7, notch=0.55, teeth=0.16)
    return tone(r, dict(wood=join(wood), leaf=join(leaf), pictures=dict(leaf=leaves, bark=linear_picture(bark), bark_normal=None)), rng)


ORANGE = (0.56, 0.86, 0.96, 0.99)


def add_oranges(r, made, rng):
    """Fruit between the leaves, on the outside of the crown"""
    p, n, uv, tri = made['leaf']
    height = np.ptp(p[:, 1])
    low = p.min(0)
    middle = (p.min(0) + p.max(0)) / 2
    where = p[rng.integers(0, len(p), 1500)]
    outer = np.linalg.norm((where - middle) / np.ptp(p, axis=0), axis=1)
    where = where[(outer > 0.27) & (where[:, 1] < low[1] + 0.86 * height)][:85]
    size = 0.036 * height / (r.height * 0.8)
    made['pictures']['leaf'] = pics.with_orange(made['pictures']['leaf'].copy(), ORANGE)
    made['fruit'] = join([ball(q - [0, size * 1.6, 0], size * rng.uniform(0.85, 1.1), ORANGE, rng) for q in where])


def grow_reeds(r):
    """A clump of giant reeds"""
    rng, g = np.random.default_rng(r.seed), Gltf(os.path.join(SOURCES, r.source + '.glb'))
    prims, wood, leaf = g.primitives(), [], []
    for k in range(19):
        i = int(rng.integers(1, 6))
        own = [q for q in prims if '/Reed_%d_' % i in q['path']]
        foot = np.concatenate([q['p'] for q in own if 'Bark' in q['name']])
        foot = foot[foot[:, 1] < 0.05].mean(0) * [1, 0, 1]
        a, size = rng.uniform(0, 6.283), rng.uniform(0.72, 1.05) * 3.1
        turn = np.array([[np.cos(a), 0, np.sin(a)], [0, 1, 0], [-np.sin(a), 0, np.cos(a)]])
        lean = rng.normal(0, 0.06, 2)
        place = np.array([rng.normal(0, 0.42), 0, rng.normal(0, 0.42)])
        for q in own:
            p = ((q['p'] - foot) * [size * 0.75, size, size * 0.75]) @ turn.T
            p[:, [0, 2]] += p[:, 1:2] * lean
            (wood if 'Bark' in q['name'] else leaf).append(dict(p=p + place, n=q['n'] @ turn.T, uv=q['uv'], tri=q['tri']))
    m = {('bark' if 'Bark' in q['name'] else 'leaf'): q['material'] for q in prims}
    pictures = dict(leaf=linear_picture(g.picture(g.colour_texture(m['leaf']))), bark=linear_picture(g.picture(g.colour_texture(m['bark']))), bark_normal=None)
    return tone(r, dict(wood=join(wood), leaf=join(leaf), pictures=pictures), rng)


def plane_leaves(_):
    return pics.palmate_leaves(LEAF_BOXES, PLANE_LOBES, (96, 128, 52), 2)


PLANTS = {
    'olive': Recipe(40, 4.7, '6328df8a', leaf='olive-leaves', wood='bark', sink=0.015, slim=0.62, leaf_colour=(0.118, 0.140, 0.080), contrast=0.75, bark_colour=(0.150, 0.125, 0.098)),
    'olive_b': Recipe(40, 5.1, '6328df8a', leaf='olive-leaves', wood='bark', sink=0.03, mirror=True, slim=0.45, stretch=(0.35, 1.15), share_leaf='olive', share_bark='olive',
                      leaf_colour=(0.118, 0.140, 0.080), contrast=0.75, bark_colour=(0.150, 0.125, 0.098)),
    'pine_a': Recipe(41, 9.5, 'b263487b', leaf='/pine/', box=(0.385, 0.0, 0.58, 0.275), sink=0.25, width=0.88, stretch=(0.60, 2.1), copies=1, leaf_picture=lambda _: pics.pine_twig(3), shine=0.68, leaf_colour=(0.098, 0.128, 0.050)),
    'pine_b': Recipe(41, 11.0, 'b263487b', leaf='/pine.001/', box=(0.385, 0.0, 0.58, 0.275), sink=0.10, copies=1, shine=0.68, share_leaf='pine_a', share_bark='pine_a',
                     leaf_picture=lambda _: pics.pine_twig(3), leaf_colour=(0.098, 0.128, 0.050)),
    'cypress': Recipe(42, 11.0, '249d8cb5', leaf='2_sided', wood='Cypress_bark_0', levels=(8000, 2000, 500, 80), shine=0.68, leaf_colour=(0.046, 0.068, 0.030), contrast=0.9, bark_colour=(0.12, 0.095, 0.075)),
    'fir': Recipe(43, 13.0, '0f739e8a', leaf='Highpoly.*needles', wood='Highpoly.*007', shine=0.68, leaf_colour=(0.042, 0.064, 0.032)),
    'plane_a': Recipe(44, 13.0, 'b5b506fc', leaf='Tree.001_1.*leaf', wood='Tree.001_1.*Bark', cards=True, leaves=30000, bare=1, leaf_picture=plane_leaves, leaf_colour=(0.085, 0.122, 0.036),
                      bark_colour=(0.25, 0.235, 0.19)),
    'plane_b': Recipe(44, 12.0, 'b5b506fc', leaf='Tree_0/.*leaf', wood='Tree_0/.*Bark', cards=True, leaves=30000, bare=1, share_leaf='plane_a', share_bark='plane_a', leaf_picture=plane_leaves,
                      leaf_colour=(0.085, 0.122, 0.036), bark_colour=(0.25, 0.235, 0.19)),
    'oak_a': Recipe(45, 12.0, 'caf08182', leaf='Leaf', wood='Bark', leaves=9000, bare=1, leaf_colour=(0.070, 0.096, 0.030), bark_colour=(0.13, 0.115, 0.09)),
    'oak_b': Recipe(45, 6.5, '3dc59560', leaf='branches', wood='bark', leaf_colour=(0.052, 0.070, 0.030), bark_colour=(0.12, 0.105, 0.085)),
    'palm': Recipe(46, 9.0, '11acf710', leaf='Tree_1Mat', wood='Tree_[023]Mat', leaf_colour=(0.105, 0.130, 0.055), bark_colour=(0.20, 0.155, 0.105)),
    'oleander': Recipe(47, 2.6, '9ac2e799', make=grow_oleander, levels=(3000, 900, 200, 60), leaf_colour=(0.075, 0.100, 0.045), bark_colour=(0.16, 0.145, 0.11), frame=128),
    'tamarisk': Recipe(59, 4.2, 'bb14c2bb', leaf='Tree_1Mat', wood='Tree_0Mat', copies=3, shine=0.68, leaf_colour=(0.105, 0.125, 0.075), bark_colour=(0.14, 0.12, 0.09)),
    'shrub': Recipe(48, 1.2, '8db54bf2', leaf='Leaf', wood='Bark', cards=True, leaves=12000, levels=(6000, 1500, 300, 60), leaf_colour=(0.060, 0.086, 0.028), bark_colour=(0.14, 0.12, 0.09), frame=128),
    'maquis': Recipe(49, 1.3, 'd43e3ef7', leaf='leaves', wood='stem2', cards=True, leaves=14000, larger=3.5, levels=(6000, 1500, 300, 60), leaf_colour=(0.078, 0.094, 0.046),
                     bark_colour=(0.16, 0.11, 0.075), frame=128),
    'citrus': Recipe(50, 3.5, '08b4a9ea', leaf='Leaves.001', wood='Bark.001', sink=0.15, cards=True, leaves=9000, levels=(8000, 2000, 500, 100), edit=add_oranges, leaf_colour=(0.050, 0.082, 0.022),
                     bark_colour=(0.17, 0.155, 0.125), shine=0.32),
    'vine': Recipe(51, 1.95, '9ac2e799', make=grow_vine, levels=(5000, 1500, 400, 80), bare=1, leaf_colour=(0.088, 0.122, 0.034), bark_colour=(0.13, 0.105, 0.08), frame=128),
    'rock_a': Recipe(52, 0.9, 'f612d3d4', wood='.', levels=(7900, 2000, 500, 100), bark_colour=(0.30, 0.275, 0.235), frame=128),
    'rock_b': Recipe(52, 0.6, '112533f6', wood='.', levels=(9000, 2000, 500, 100), bark_colour=(0.31, 0.285, 0.245), frame=128),
    'reed': Recipe(53, 3.3, 'bc77ea52', make=grow_reeds, levels=(4000, 1000, 300, 60), leaf_colour=(0.110, 0.130, 0.050), bark_colour=(0.20, 0.19, 0.09), frame=128),
    'poplar': Recipe(58, 18.0, '011a0958', leaf='foli', wood='sticks|trunk', outline=True, cards=True, leaves=16000, bare=1, leaf_colour=(0.078, 0.108, 0.036), bark_colour=(0.17, 0.155, 0.13)),
}

# Groups of trees that are only seen from far away: name of the plant, x, z, turn, size
CLUSTERS = {
    'grove_oak': (54, 128, [('oak_a', -3.6, -2.4, 0.4, 0.72), ('oak_b', 3.4, -3.0, 2.2, 1.1), ('oak_a', 2.2, 3.6, 4.0, 0.62), ('oak_b', -3.2, 3.7, 5.1, 1.0), ('oak_b', 0.0, 0.4, 1.0, 1.25)]),
    'grove_pine': (55, 128, [('pine_a', -3.4, -2.8, 0.3, 0.95), ('pine_b', 3.3, -3.2, 2.0, 0.82), ('pine_a', 2.4, 3.3, 3.8, 1.05), ('pine_b', -3.5, 3.2, 5.0, 0.75), ('pine_a', 0.2, 0.2, 1.3, 1.1)]),
    'grove_olive': (56, 128, [('olive', -3.4, -3.4, 0.3, 0.95), ('olive_b', 3.4, -3.4, 2.1, 1.0), ('olive', 3.4, 3.4, 3.9, 0.9), ('olive_b', -3.4, 3.4, 5.2, 1.05)]),
}
