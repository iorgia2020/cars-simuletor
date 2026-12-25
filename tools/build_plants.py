"""Makes the plants of the game from the models listed in assets/plants/sources.txt.

Every plant becomes: bark in four levels of detail, leaves sorted so that any first part of them is spread evenly over the
crown (the game draws fewer and larger leaves the farther away the plant is, without a visible change), the light that
reaches every leaf through the others, and pictures from 24 sides for plants far away.

  build_plants.py [name ...]     writes game/data/plants/<name>.gcm, plants.ini and the textures plant_*.dds
  build_plants.py --look out.png [name ...]   only a picture of the result
"""
import ctypes
import os
import struct
import subprocess
import sys

import meshoptimizer as mo
import numpy as np
from PIL import Image
from scipy.sparse import coo_matrix
from scipy.sparse.csgraph import connected_components

TOOLS = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.join(TOOLS, '..')
sys.path.insert(0, TOOLS)
import build_textures  # noqa: E402
import leafmath  # noqa: E402
import plantlist  # noqa: E402
from gltf import Gltf, join  # noqa: E402

SOURCES = os.path.join(ROOT, 'assets', 'plants')
OUT = os.path.join(ROOT, 'game', 'data', 'plants')
TEXTURES = os.path.join(ROOT, 'game', 'data', 'textures')
# The Python package does not say what this function takes
_simplify = mo.simplifier.lib.meshopt_simplifyWithAttributes
_simplify.argtypes = [ctypes.POINTER(ctypes.c_uint)] * 2 + [ctypes.c_size_t, ctypes.POINTER(ctypes.c_float), ctypes.c_size_t, ctypes.c_size_t, ctypes.POINTER(ctypes.c_float),
                                                            ctypes.c_size_t, ctypes.POINTER(ctypes.c_float), ctypes.c_size_t, ctypes.POINTER(ctypes.c_ubyte), ctypes.c_size_t,
                                                            ctypes.c_float, ctypes.c_uint, ctypes.POINTER(ctypes.c_float)]
_simplify.restype = ctypes.c_size_t

AZIMUTHS, ELEVATIONS = 12, (8.0, 45.0)
BARK_LEVELS = 4


def linear(c):
    return np.where(c <= 0.04045, c / 12.92, ((c + 0.055) / 1.055) ** 2.4)


def srgb(c):
    c = np.clip(c, 0, 1)
    return np.where(c <= 0.0031308, c * 12.92, 1.055 * c ** (1 / 2.4) - 0.055)


def unit(v):
    return v / (np.linalg.norm(v, axis=-1, keepdims=True) + 1e-20)


def pieces(p, tri):
    """Number of the connected piece every triangle belongs to"""
    size = np.ptp(p, axis=0).max()
    _, same = np.unique(np.round(p / size, 6), axis=0, return_inverse=True)
    v = same.ravel()[tri]
    n = int(v.max()) + 1
    _, label = connected_components(coo_matrix((np.ones(2 * len(v)), (np.r_[v[:, 0], v[:, 1]], np.r_[v[:, 1], v[:, 2]])), (n, n)), directed=False)
    _, number = np.unique(label[v[:, 0]], return_inverse=True)
    return number.ravel()


def sums(index, values, n):
    values = values.reshape(len(values), -1)
    return np.stack([np.bincount(index, values[:, k], n) for k in range(values.shape[1])], 1)


# ---------------------------------------------------------------- leaves
def as_cards(p, uv, tri):
    """Every connected piece becomes one flat card with the same part of the picture (single leaves with many triangles)"""
    piece = pieces(p, tri)
    n = piece.max() + 1
    corner = tri.reshape(-1)
    who = np.repeat(piece, 3)
    a = np.c_[np.ones(len(corner)), uv[corner]]
    m = sums(who, a[:, :, None] * a[:, None, :], n).reshape(n, 3, 3) + np.eye(3) * 1e-7
    r = sums(who, a[:, :, None] * p[corner][:, None, :], n).reshape(n, 3, 3)
    fit = np.linalg.solve(m, r)
    low, high = np.full((n, 2), 1e9), np.full((n, 2), -1e9)
    np.minimum.at(low, who, uv[corner])
    np.maximum.at(high, who, uv[corner])
    t = np.stack([np.stack([low[:, 0], low[:, 1]], 1), np.stack([high[:, 0], low[:, 1]], 1), np.stack([high[:, 0], high[:, 1]], 1), np.stack([low[:, 0], high[:, 1]], 1)], 1)
    q = np.einsum('nck,nkd->ncd', np.concatenate([np.ones((n, 4, 1)), t], 2), fit)
    size = np.linalg.norm(q[:, 2] - q[:, 0], axis=1)
    good = np.isfinite(size) & (size < 6 * np.median(size))
    q, t = q[good], t[good]
    n = len(q)
    first = np.arange(n)[:, None] * 4
    return q.reshape(-1, 3), t.reshape(-1, 2), np.concatenate([first + [[0, 1, 2]], first + [[0, 2, 3]]], 1).reshape(-1, 3), np.repeat(np.arange(n), 2)


def spread(centre, seed):
    """An order in which every first part covers the whole crown evenly"""
    low, size = centre.min(0), np.ptp(centre, axis=0).max() + 1e-9
    g = np.minimum(((centre - low) / size * 1023).astype(np.int64), 1023)
    code = np.zeros(len(g), np.int64)
    for b in range(10):
        for k in range(3):
            code |= ((g[:, k] >> b) & 1) << (3 * b + k)
    along = np.argsort(code, kind='stable')  # neighbours in space are neighbours here
    bits = max(int(np.ceil(np.log2(max(len(g), 2)))), 1)
    turned = np.zeros(1 << bits, np.int64)
    for b in range(bits):
        turned |= ((np.arange(1 << bits) >> b) & 1) << (bits - 1 - b)
    # Inside of small groups the order is random, otherwise a pattern could be seen
    turned ^= np.random.default_rng(seed).integers(0, 4, len(turned)) % len(turned)
    _, keep = np.unique(turned, return_index=True)
    full = np.concatenate([turned[np.sort(keep)], np.setdiff1d(np.arange(1 << bits), turned)])
    return along[full[full < len(g)]]


class Leaves:
    """Triangles in drawing order: elements (a leaf or a twig on a card) with the point they hang from"""

    def __init__(self, p, uv, tri, element, tree, seed):
        n = element.max() + 1
        area = np.linalg.norm(np.cross(p[tri[:, 1]] - p[tri[:, 0]], p[tri[:, 2]] - p[tri[:, 0]]), axis=1) / 2
        centre = sums(element, p[tri].mean(1) * (area[:, None] + 1e-12), n) / (np.bincount(element, area + 1e-12, n)[:, None])
        order = spread(centre, seed)
        place = np.empty(n, np.int64)
        place[order] = np.arange(n)
        sequence = np.argsort(place[element], kind='stable')
        tri, element = tri[sequence], place[element][sequence]
        used, tri = np.unique(tri + element[:, None] * len(p), return_inverse=True)  # no vertex is shared by two elements
        self.owner, used = used // len(p), used % len(p)
        self.tri, self.element = tri.reshape(-1, 3), element
        self.p, self.uv = p[used], uv[used]
        self.centre = centre[order]
        self.area = np.bincount(element, area[sequence], n)
        # The point an element hangs from: its vertex nearest to the wood
        if tree is not None:
            d, _ = tree.query(self.p)
            best = np.lexsort((d, self.owner))
            first = np.r_[True, self.owner[best][1:] != self.owner[best][:-1]]
            self.pivot = self.p[best[first]]
        else:
            self.pivot = self.centre.copy()
        self.count = n

    def limit(self, count, larger):
        """Keeps the first elements and makes them larger, so that the crown stays equally dense"""
        if self.count <= count:
            return 1.0
        grow = min(np.sqrt(self.area.sum() / self.area[:count].sum()), larger)
        k = self.owner < count
        renumber = np.cumsum(k) - 1
        t = self.element < count
        self.tri, self.element = renumber[self.tri[t]], self.element[t]
        self.p, self.uv, self.owner = self.p[k], self.uv[k], self.owner[k]
        self.centre, self.pivot, self.area = self.centre[:count], self.pivot[:count], self.area[:count] * grow ** 2
        self.p = self.pivot[self.owner] + (self.p - self.pivot[self.owner]) * grow
        self.count = count
        return grow


def directions(n):
    i = np.arange(n) + 0.5
    y, a = 1 - 2 * i / n, i * 2.39996323
    r = np.sqrt(1 - y * y)
    return np.stack([np.cos(a) * r, y, np.sin(a) * r], 1)


class CrownLight:
    """Share of the sky that is seen between the leaves and the mean direction of it"""

    def __init__(self, leaves, cells=36):
        t = leaves.p[leaves.tri]
        area = np.linalg.norm(np.cross(t[:, 1] - t[:, 0], t[:, 2] - t[:, 0]), axis=1) / 2
        middle = t.mean(1)
        self.low, high = middle.min(0) - 0.05, middle.max(0) + 0.05
        self.cell = max((high - self.low).max() / cells, 1e-4)
        self.grid = leafmath.leaf_density(middle, area * leaves.cover, self.low, self.cell, np.maximum(np.ceil((high - self.low) / self.cell).astype(np.int64), 1))

    def at(self, points):
        return leafmath.open_sky(points, self.grid, self.low, self.cell, directions(96), 0.5, 0.25)


# ---------------------------------------------------------------- wood
def simplified(p, n, uv, tri, target, error):
    p32, n32, uv32 = (np.ascontiguousarray(a.astype(np.float32)) for a in (p, n, uv))
    index = np.ascontiguousarray(tri.reshape(-1).astype(np.uint32))
    out, reached = np.zeros(len(index), np.uint32), np.zeros(1, np.float32)
    count = mo.simplify_with_attributes(out, index, p32, np.ascontiguousarray(np.c_[n32 * 0.3, uv32 * 0.5]), np.ones(5, np.float32), target_index_count=target * 3,
                                        target_error=error, result_error=reached)
    if count > target * 3 * 1.3:
        other = np.zeros(len(index), np.uint32)
        c = mo.simplify(other, index, p32, target_index_count=target * 3, target_error=error * 2, options=mo.SIMPLIFY_PRUNE, result_error=reached)
        if c < count:
            out, count = other, c
    return out[:count].reshape(-1, 3).astype(np.int64)


def wood_levels(p, n, uv, tri, budgets):
    """The thin twigs disappear first, the trunk last"""
    _, first, same = np.unique(np.round(p / np.ptp(p, axis=0).max(), 4), axis=0, return_index=True, return_inverse=True)
    p = p[first][same.ravel()]  # no cracks between pieces that only almost touch
    key = np.round(np.c_[p / np.ptp(p, axis=0).max(), n * 0.02, uv], 5)
    _, first, same = np.unique(key, axis=0, return_index=True, return_inverse=True)
    p, n, uv, tri = p[first], n[first], uv[first], same.ravel()[tri]
    tri = tri[(tri[:, 0] != tri[:, 1]) & (tri[:, 1] != tri[:, 2]) & (tri[:, 0] != tri[:, 2])]
    piece = pieces(p, tri)
    area = np.linalg.norm(np.cross(p[tri[:, 1]] - p[tri[:, 0]], p[tri[:, 2]] - p[tri[:, 0]]), axis=1) / 2
    size = np.bincount(piece, area)
    order = np.argsort(-size)
    place = np.empty_like(order)
    place[order] = np.arange(len(order))
    sorted_tri = tri[np.argsort(place[piece], kind='stable')]
    ends = np.cumsum(np.bincount(place[piece]))
    levels = []
    for budget in budgets:
        shrink = 6
        while True:
            last = ends[min(np.searchsorted(ends, budget * shrink), len(ends) - 1)]
            t = simplified(p, n, uv, sorted_tri[:last], budget, 0.05) if last > budget else sorted_tri[:last]
            if len(t) <= budget * 1.25 or shrink < 0.4 or last == ends[0]:
                break
            shrink *= 0.7
        used, renumbered = np.unique(t, return_inverse=True)
        levels.append((p[used], n[used], uv[used], renumbered.reshape(-1, 3)))
    return levels


# ---------------------------------------------------------------- far away: pictures from many sides
def picture_set(plant, frame, columns=range(AZIMUTHS), rows=range(len(ELEVATIONS))):
    """Colour with coverage, normal and depth: one row per height of the eye, one column per side"""
    over = 4
    n = frame * over
    colour = np.zeros((len(ELEVATIONS) * frame, AZIMUTHS * frame, 4), np.float32)
    shape = np.zeros_like(colour)
    middle, half = plant['middle'], plant['half']
    for row in rows:
        elevation = np.radians(ELEVATIONS[row])
        for column in columns:
            a = 2 * np.pi * column / AZIMUTHS
            to_eye = np.array([np.sin(a) * np.cos(elevation), np.sin(elevation), np.cos(a) * np.cos(elevation)])
            right = np.array([np.cos(a), 0, -np.sin(a)])
            up = np.cross(to_eye, right)
            depth, normal = np.full((n, n), 1e9, np.float32), np.zeros((n, n, 3), np.float32)
            light, paint = np.zeros((n, n), np.float32), np.zeros((n, n, 3), np.float32)
            for m in plant['meshes']:
                q = (m['p'] - middle) / half
                screen = np.stack([(q @ right * 0.5 + 0.5) * n, (0.5 - q @ up * 0.5) * n, -(q @ to_eye)], 1)
                leafmath.draw(screen, m['tri'], m['uv'], m['n'], m['light'], m['tint'], m['picture'], depth, normal, light, paint)
            hit = depth < 1e8
            normal[hit] = unit(normal[hit])
            back = (normal @ to_eye < 0) & hit
            normal[back] -= 1.4 * (normal[back] @ to_eye)[:, None] * to_eye  # leaves turn a lit side to the eye
            cover = hit.reshape(frame, over, frame, over).mean((1, 3))

            def mean(v):
                s = np.where(hit[..., None], v, 0).reshape(frame, over, frame, over, -1).sum((1, 3))
                return s / np.maximum(hit.reshape(frame, over, frame, over).sum((1, 3)), 1)[..., None]

            c, m, d, l = mean(paint), mean(normal), mean(depth[..., None])[..., 0], mean(light[..., None])[..., 0]
            for _ in range(10):  # colours grow into the empty surroundings, so that small mip levels have no dark edges
                known = cover_grown if _ else cover > 0
                near = sum(np.roll(known, s, k).astype(np.float32) for s in (1, -1) for k in (0, 1))
                fill = ~known & (near > 0)

                def grow(v):
                    s = sum(np.roll(np.where(known[..., None], v, 0), t, k) for t in (1, -1) for k in (0, 1))
                    return np.where(fill[..., None], s / np.maximum(near, 1)[..., None], v)

                c, m = grow(c), grow(m)
                d, l = grow(d[..., None])[..., 0], grow(l[..., None])[..., 0]
                cover_grown = known | fill
            empty = ~cover_grown
            c[empty] = (c[cover > 0.5].mean(0) if (cover > 0.5).any() else 0.1)
            m[empty], d[empty], l[empty] = to_eye, 0, 0.7
            box = (slice(row * frame, (row + 1) * frame), slice(column * frame, (column + 1) * frame))
            colour[box] = np.dstack([c, cover])
            m = unit(m)
            view = np.stack([m @ right, m @ up], -1)  # as the eye sees it: x to the right, y up
            shape[box] = np.dstack([view * 0.5 + 0.5, np.clip(-d * 0.5 + 0.5, 0, 1), np.clip(l, 0, 1)])
    return colour, shape


# ---------------------------------------------------------------- writing
def octahedral(n):
    n = n / np.abs(n).sum(1, keepdims=True)
    s = np.where(n[:, :2] >= 0, 1, -1)
    e = np.where(n[:, 2:3] >= 0, n[:, :2], (1 - np.abs(n[:, 1::-1])) * s)
    return np.round(np.clip(e, -1, 1) * 32767).astype('<i2')


VERTEX = np.dtype([('p', '<f4', 3), ('n', '<i2', 2), ('c', 'u1', 4), ('uv', '<f4', 2), ('uv2', '<f4', 2)])
OFFSET_UNITS = 2047.0


def vertices(p, n, colour, uv, uv2):
    v = np.zeros(len(p), VERTEX)
    v['p'], v['n'], v['c'], v['uv'], v['uv2'] = p, octahedral(n), np.round(np.clip(colour, 0, 1) * 255), uv, uv2
    return v


def write_model(path, parts):
    """parts: name, texture, vertices, triangles, four numbers"""
    records, vb, ib, nv, ni = [], [], [], 0, 0
    for name, texture, v, tri, extra in parts:
        lo, hi = v['p'].min(0), v['p'].max(0)
        records.append(struct.pack('<48s48s4I3f3f4f', name.encode(), texture.encode(), ni, tri.size, nv, len(v), *lo, *hi, *extra))
        vb.append(v.tobytes())
        ib.append(tri.reshape(-1).astype('<u4').tobytes())  # counted from the first vertex of the part
        nv, ni = nv + len(v), ni + tri.size
    with open(path, 'wb') as f:
        f.write(struct.pack('<5I', 0x4D534347, 1, len(records), nv, ni) + b''.join(records) + b''.join(vb) + b''.join(ib))


def save_texture(name, picture, kind, largest=1024):
    os.makedirs(TEXTURES, exist_ok=True)
    folder = os.path.join(ROOT, 'out', 'plants')
    os.makedirs(folder, exist_ok=True)
    source = os.path.join(folder, name + '.png')
    picture.save(source, compress_level=1)
    subprocess.run([build_textures.TOOL, source, os.path.join(TEXTURES, name + '.dds'), kind, str(largest)], check=True)
    os.remove(source)


def to_picture(v, is_colour):
    v = np.dstack([srgb(v[..., :3]), v[..., 3]]) if is_colour else v
    return Image.fromarray(np.round(np.clip(v, 0, 1) * 255).astype(np.uint8), 'RGBA')


# ---------------------------------------------------------------- one plant
def build(name, r):
    from scipy.spatial import cKDTree
    made = r.make(r) if r.make else plantlist.from_model(r, Gltf(os.path.join(SOURCES, r.source + '.glb')))
    wood, leaf, pictures = made['wood'], made['leaf'], made['pictures']
    # Size and place: metres, the foot of the trunk at the origin
    every = np.concatenate([q[0] for q in (wood, leaf) if q is not None])
    low, high = every.min(0), every.max(0)
    ground = low[1] + r.sink * (high[1] - low[1])
    scale = r.height / (high[1] - ground)
    if wood is not None:
        foot = wood[0][wood[0][:, 1] < ground + 0.06 * (high[1] - ground)]
        foot = (foot.min(0) + foot.max(0)) / 2 if len(foot) else (low + high) / 2
    else:
        foot = (low + high) / 2
    zero = np.array([foot[0], ground, foot[2]])
    sizes = np.array([r.width, 1, r.width]) * scale
    parts, meshes = [], []
    levels = []
    if wood is not None:
        p, n, uv, tri = wood
        p = (p - zero) * sizes
        levels = wood_levels(p, unit(n / sizes), uv, tri[p[tri][:, :, 1].max(1) > -0.35], r.levels)
    leaves = None
    if leaf is not None:
        p, n, uv, tri = leaf
        p = (p - zero) * sizes
        if r.cards:
            p, uv, tri, element = as_cards(p, uv, tri)
        else:
            element = pieces(p, tri)
        leaves = Leaves(p, uv, tri, element, cKDTree(levels[0][0]) if levels else None, r.seed)
        mask = pictures['leaf'][..., 3]
        leaves.cover = r.cover or max(float((mask > 0.5).mean()), 0.15)
        grown = leaves.limit(r.leaves, r.larger)
        sky = CrownLight(leaves)
        crown = (leaves.centre.min(0) + leaves.centre.max(0)) / 2 * [1, 0.8, 1]
        if leaves.count > 3000:  # small leaves: one value for each
            light, open_side = sky.at(leaves.centre)
            light, soft = light[leaves.owner], unit(open_side + 0.6 * unit(leaves.centre - crown))[leaves.owner]
        else:
            light, open_side = sky.at(leaves.p)
            soft = unit(open_side + 0.6 * unit(leaves.p - crown))
        light = np.clip(light * r.light, 0.05, 1)
        tint = np.random.default_rng(r.seed + 1).random(leaves.count)[leaves.owner]
        rank = (np.arange(leaves.count) + 0.5) / leaves.count
        offset = leaves.p - leaves.pivot[leaves.owner]
        reach = max(float(np.abs(offset).max()), 1e-3)
        o = np.round((offset / reach + 1) * OFFSET_UNITS)
        phase = np.random.default_rng(r.seed + 2).integers(0, 4096, leaves.count)
        packed = np.stack([o[:, 0] + 4096 * o[:, 1], o[:, 2] + 4096 * phase[leaves.owner]], 1)
        colour = np.stack([light, tint, np.ones(len(leaves.p)), rank[leaves.owner] ** (1 / 3)], 1)
        texture = 'plant_%s_leaf' % r.leaf_name(name)
        parts.append(('leaves', texture, vertices(leaves.p, soft, colour, leaves.uv, packed), leaves.tri, (reach, leaves.count, max(r.larger / grown, 1.2), float(np.sqrt(leaves.area.mean())))))
        meshes.append(dict(p=leaves.p, tri=leaves.tri, uv=leaves.uv, n=soft.astype(np.float32), light=light.astype(np.float32), tint=(0.86 + 0.28 * tint).astype(np.float32),
                           picture=pictures['leaf']))
        if made.get('fruit'):
            p, n, uv, tri = made['fruit']
            p, light = (p - zero) * sizes, np.clip(sky.at((p - zero) * sizes)[0] * r.light, 0.1, 1)
            colour = np.stack([light, np.full(len(p), 0.5), np.zeros(len(p)), np.zeros(len(p))], 1)
            parts.append(('fruit', texture, vertices(p, n, colour, uv, np.zeros((len(p), 2))), tri, (0, 0, 0, 0)))
            meshes.append(dict(p=p, tri=tri, uv=uv, n=n.astype(np.float32), light=light.astype(np.float32), tint=np.ones(len(p), np.float32), picture=pictures['leaf']))
    for k, (p, n, uv, tri) in enumerate(levels):
        light = np.clip(sky.at(p + n * 0.02)[0] * r.light, 0.05, 1) if leaves is not None else np.ones(len(p))
        dark = np.clip(0.55 + p[:, 1] / 0.5, 0, 1)  # close to the ground
        colour = np.stack([light * dark, np.full(len(p), 0.5), np.zeros(len(p)), np.zeros(len(p))], 1)
        parts.insert(k, ('wood%d' % k, 'plant_%s_bark' % r.bark_name(name), vertices(p, n, colour, uv, np.zeros((len(p), 2))), tri, (0, 0, 0, 0)))
        if k == 0:
            meshes.append(dict(p=p, tri=tri, uv=uv, n=n.astype(np.float32), light=(light * dark).astype(np.float32), tint=np.ones(len(p), np.float32), picture=pictures['bark']))
    plant = framed(meshes)
    plant.update(parts=parts, pictures=pictures)
    counts = ' '.join('%s %d' % (q[0], len(q[3])) for q in parts)
    print('%-12s %.1f m high, %.1f m wide; triangles: %s' % (name, plant['high'][1], plant['wide'], counts), flush=True)
    return plant


def framed(meshes):
    """The place and size of the pictures for far away"""
    for m in meshes:  # what is in the ground is not seen
        m['tri'] = m['tri'][m['p'][m['tri']][:, :, 1].max(1) > -0.02]
    every = np.concatenate([m['p'][np.unique(m['tri'])] for m in meshes])
    every[:, 1] = np.maximum(every[:, 1], 0)
    low, high = every.min(0), every.max(0)
    middle = (low + high) / 2
    half = max(np.linalg.norm((every - middle)[:, [0, 2]], axis=1).max(), np.linalg.norm(every - middle, axis=1).max() * 0.94) * 1.01
    return dict(meshes=meshes, middle=middle, half=half, low=low, high=high, wide=max(high[0] - low[0], high[2] - low[2]))


def group(name):
    """Several trees close together, only for the pictures"""
    meshes = []
    for tree, x, z, turn, size in plantlist.CLUSTERS[name][2]:
        rotate = np.array([[np.cos(turn), 0, np.sin(turn)], [0, 1, 0], [-np.sin(turn), 0, np.cos(turn)]])
        for m in build(tree, plantlist.PLANTS[tree])['meshes']:
            meshes.append(dict(m, p=m['p'] @ rotate.T * size + [x, 0, z], n=(m['n'] @ rotate.T).astype(np.float32)))
    return framed(meshes)


def look(path, names):
    """A picture with simple light, to judge the shape"""
    rows = []
    for name in names:
        plant = group(name) if name in plantlist.CLUSTERS else build(name, plantlist.PLANTS[name])
        row = []
        for column, k in ((0, 0), (5, 0), (2, 1)):
            colour, shape = picture_set(plant, 384, [column], [k])
            box = (slice(k * 384, k * 384 + 384), slice(column * 384, column * 384 + 384))
            c, s = colour[box], shape[box]
            nx, ny = s[..., 0] * 2 - 1, s[..., 1] * 2 - 1
            nz = np.sqrt(np.clip(1 - nx * nx - ny * ny, 0, 1))
            lit = np.clip(nx * 0.5 + ny * 0.65 + nz * 0.57, 0, 1) * 2.4 * np.clip(s[..., 3] * 1.6, 0, 1) + 0.9 * s[..., 3]
            v = c[..., :3] * lit[..., None] * 1.3
            a = np.clip((c[..., 3:] - 0.3) * 2.5, 0, 1)
            row.append(v * a + np.array([0.55, 0.68, 0.85]) * (1 - a))
        rows.append(np.concatenate(row, 1))
    Image.fromarray(np.round(srgb(np.concatenate(rows, 0)) * 255).astype(np.uint8)).save(path)


def main():
    arguments = sys.argv[1:]
    if arguments[:1] == ['--look']:
        return look(arguments[1], arguments[2:] or list(plantlist.PLANTS))
    os.makedirs(OUT, exist_ok=True)
    build_textures.build_tool()
    for name in arguments or list(plantlist.PLANTS) + list(plantlist.CLUSTERS):
        if name in plantlist.CLUSTERS:
            kind, frame, _ = plantlist.CLUSTERS[name]
            plant, more = group(name), ''
        else:
            r = plantlist.PLANTS[name]
            kind, frame, plant = r.kind, r.frame, build(name, r)
            write_model(os.path.join(OUT, name + '.gcm'), plant['parts'])
            done = plant['pictures']
            if 'leaf' in done and not r.share_leaf:
                save_texture('plant_%s_leaf' % name, to_picture(done['leaf'], True), 'leaves')
            if 'bark' in done and not r.share_bark:
                save_texture('plant_%s_bark' % name, to_picture(done['bark'], True), 'colour')
                if done.get('bark_normal') is not None:
                    save_texture('plant_%s_bark_n' % name, done['bark_normal'], 'normal')
            more = 'model = 1\nsoft = %g\nbare = %d\nroughness = %g\n' % (r.soft, r.bare, r.shine)
        colour, shape = picture_set(plant, frame)
        save_texture('plant_%s_far' % name, to_picture(colour, True), 'leaves', 1 << 20)
        save_texture('plant_%s_far_n' % name, to_picture(shape, False), 'data', 1 << 20)
        with open(os.path.join(OUT, name + '.ini'), 'w') as f:
            f.write('# made by tools/build_plants.py\n[plant]\nkind = %d\nmiddle = %.4f %.4f %.4f\nhalf = %.4f\nheight = %.3f\nwidth = %.3f\n' % (
                kind, *plant['middle'], plant['half'], plant['high'][1], plant['wide']) + more)


if __name__ == '__main__':
    main()
