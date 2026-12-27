"""The rocks of Meteora with their real outlines (OpenStreetMap: bare rock, cliffs, monasteries). The measured heights of the map come every 32 m and make soft hills of them; here
they become pillars with walls: the heights of a square of the map every 2 m, and where it is rock. Writes game/data/map/rocks.bin, read by Core::set_rocks
usage: build_rocks.py <folder with osm/areas.pkl and the baked map> [picture.png]"""
import os
import pickle
import struct
import sys

import numpy as np
import shapely
import zstandard
from PIL import Image, ImageDraw
from scipy import ndimage as nd

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import build_landmarks as B  # noqa: E402

ROOT, STEP, BOX = B.ROOT, 2.0, (21.595, 39.69, 21.665, 39.75)


def noise(shape, size, seed):  # soft, -1..1, size in metres
    r = np.random.default_rng(seed)
    g = r.uniform(-1, 1, (int(shape[0] * STEP / size) + 5, int(shape[1] * STEP / size) + 5))
    v = np.mgrid[0:shape[0], 0:shape[1]] * STEP / size + 1
    return nd.map_coordinates(g, v, order=3, mode='nearest') * 1.3


def main():
    folder = sys.argv[1]
    sys.path.insert(0, os.path.join(folder, 'src'))
    import common
    S = B.Source.__new__(B.Source)
    S.c, S.folder, S.ground = common, folder, np.load(os.path.join(folder, 'bake_ground.npy'), mmap_mode='r')
    rock, cliff, holy = [], [], []
    for a in pickle.load(open(os.path.join(folder, 'osm', 'areas.pkl'), 'rb')):
        t = a[2]
        kind = 'holy' if t.get('amenity') == 'monastery' else t.get('natural')
        if kind not in ('bare_rock', 'cliff', 'holy') or not isinstance(a[3], bytes):
            continue
        q = shapely.from_wkb(a[3])
        b = q.bounds
        if b[2] < BOX[0] or b[0] > BOX[2] or b[3] < BOX[1] or b[1] > BOX[3]:
            continue
        for g in shapely.get_parts(S.xz(q)):
            if kind == 'cliff':
                cliff.append(g if g.geom_type == 'LineString' else shapely.LineString(g.exterior))
            elif g.geom_type == 'Polygon':
                (rock if kind == 'bare_rock' else holy).append(g.buffer(0))
    built = []
    for a in pickle.load(open(os.path.join(folder, 'osm', 'bld.pkl'), 'rb')):
        if isinstance(a[3], bytes):
            q = shapely.from_wkb(a[3])
            if q.bounds[2] > BOX[0] and q.bounds[0] < BOX[2] and q.bounds[3] > BOX[1] and q.bounds[1] < BOX[3]:
                built += [g.buffer(0) for g in shapely.get_parts(S.xz(q)) if g.geom_type == 'Polygon' and g.area > 60]
    for i, g in enumerate(holy):  # some are drawn with all their land: only the rock under the houses, see meteora() in landmark_models.py
        mine = shapely.unary_union([b for b in built if g.buffer(6).contains(b.centroid)])
        if 0 < mine.area < 0.45 * g.area and g.area > 4500:
            holy[i] = g.intersection(mine.buffer(11, join_style='round').convex_hull)
    drawn = {'motorway', 'trunk', 'primary', 'secondary', 'tertiary', 'unclassified', 'residential', 'living_street', 'service', 'track', 'pedestrian'}
    roads = []
    for a in pickle.load(open(os.path.join(folder, 'osm', 'ways.pkl'), 'rb')):
        if isinstance(a[3], bytes) and a[2].get('highway', '').replace('_link', '') in drawn:
            q = shapely.from_wkb(a[3])
            b = q.bounds
            if b[2] > BOX[0] and b[0] < BOX[2] and b[3] > BOX[1] and b[1] < BOX[3]:
                roads.append(S.xz(q))
    print(len(roads), 'roads')
    streets = shapely.unary_union(roads).buffer(10)
    holy = [max(shapely.get_parts(g.difference(streets)), key=lambda q: q.area) for g in holy]
    # a cliff that goes round a place is the edge of a pillar, also where nobody has painted its rock
    rings = []
    for c in cliff:
        gap = np.hypot(*(np.subtract(c.coords[0], c.coords[-1])))
        if len(c.coords) > 3 and gap < 0.18 * c.length:
            rings += [g for g in shapely.get_parts(shapely.Polygon(c.coords).buffer(0)) if g.geom_type == 'Polygon']
    known = shapely.unary_union(rock)
    rings = [g for g in rings if g.area > 60 and g.intersection(known).area < 0.55 * g.area]
    pillars = [(g, 'rock') for g in rock if g.area > 12] + [(g, 'rock') for g in rings] + [(g.buffer(5, join_style='round'), 'holy') for g in holy]
    print(len(rock), 'rocks', len(rings), 'more pillars from cliffs', len(holy), 'monasteries')
    x0, z0, x1, z1 = shapely.unary_union([p[0] for p in pillars]).bounds
    x0, z0 = (int(np.floor((v - 260) / 32)) * 32 for v in (x0, z0))
    nx, nz = int((x1 + 260 - x0) / STEP) // 16 * 16 + 1, int((z1 + 260 - z0) / STEP) // 16 * 16 + 1
    X, Z = np.meshgrid(x0 + np.arange(nx) * STEP, z0 + np.arange(nz) * STEP)
    # the same smooth ground as Terrain::dem
    gx, gz = (x0 - B32[0]) / 32, (z0 - B32[1]) / 32
    a, b = int(gx) - 4, int(gz) - 4
    piece = np.asarray(S.ground[b:b + int(nz * STEP / 32) + 10, a:a + int(nx * STEP / 32) + 10], float)
    soft = nd.map_coordinates(piece, [(Z - B32[1]) / 32 - b, (X - B32[0]) / 32 - a], order=3, prefilter=False, mode='nearest')
    def mask(g, grow=0):
        im = Image.new('1', (nx, nz), 0)
        d = ImageDraw.Draw(im)
        for q in shapely.get_parts(g.buffer(grow) if grow else g):
            d.polygon([((u - x0) / STEP, (v - z0) / STEP) for u, v in q.exterior.coords], fill=1)
            for h in q.interiors:
                d.polygon([((u - x0) / STEP, (v - z0) / STEP) for u, v in h.coords], fill=0)
        return np.asarray(im)
    everything = mask(shapely.unary_union([p[0] for p in pillars]))
    away = nd.distance_transform_edt(~mask(shapely.unary_union([p[0] for p in pillars if p[0].area > 1500]))) * STEP  # small ones stand on the ground as it is
    way = Image.new('1', (nx, nz), 1)
    d = ImageDraw.Draw(way)
    for q in roads:
        for g in shapely.get_parts(q):
            d.line([((u - x0) / STEP, (v - z0) / STEP) for u, v in (g.coords if g.geom_type == 'LineString' else g.exterior.coords)], fill=0, width=2)
    road = nd.distance_transform_edt(np.asarray(way)) * STEP
    # The ground between the pillars: without the shoulders that the coarse heights leave beside them
    disc = lambda r: np.hypot(*np.mgrid[-r:r + 1, -r:r + 1]) <= r
    foot_ = nd.minimum_filter(soft[::4, ::4], footprint=disc(9), mode='nearest')
    low = nd.gaussian_filter(nd.map_coordinates(foot_, np.mgrid[0:nz, 0:nx] / 4, order=1, mode='nearest'), 9)
    t = np.clip(away / 85, 0, 1)
    near = 1 - t * t * (3 - 2 * t)
    free = np.clip((road - 9) / 60, 0, 1) ** 1.25 * 95 + 1  # the roads lie on the measured heights: beside them the ground stays
    ground = soft - np.minimum(np.maximum(soft - low - 2.5 * noise(soft.shape, 38, 1), 0) * near, free)
    ground = nd.gaussian_filter(ground, 1.5)
    wob = 2.6 * noise(soft.shape, 19, 2) + 1.3 * noise(soft.shape, 7.5, 3) + 0.6 * noise(soft.shape, 4.2, 4)  # columns and furrows in the walls
    rough = 1.5 * noise(soft.shape, 24, 5) + 0.5 * noise(soft.shape, 8, 6)
    height, isrock, rises = ground.copy(), np.zeros(soft.shape, bool), []
    high = nd.gaussian_filter(nd.maximum_filter(soft[::2, ::2], footprint=disc(4), mode='nearest'), 2.5)
    high = nd.zoom(high, (nz / high.shape[0], nx / high.shape[1]), order=1)[:nz, :nx]
    for g, kind in pillars:
        r = 34
        ax, az, bx, bz = g.bounds
        i0, i1, j0, j1 = (int(np.clip(v, 0, m)) for v, m in (((ax - x0) / STEP - r, nx), ((bx - x0) / STEP + r, nx), ((az - z0) / STEP - r, nz), ((bz - z0) / STEP + r, nz)))
        w = (slice(j0, j1), slice(i0, i1))
        im = Image.new('1', (i1 - i0, j1 - j0), 0)
        d = ImageDraw.Draw(im)
        for q in shapely.get_parts(g):
            d.polygon([((u - x0) / STEP - i0, (v - z0) / STEP - j0) for u, v in q.exterior.coords], fill=1)
        m = np.asarray(im)
        if m.sum() < 3:
            continue
        inside = nd.distance_transform_edt(m) * STEP - nd.distance_transform_edt(~m) * STEP + (wob[w] if g.area > 300 else 0.4 * wob[w])
        ring = (inside < -6) & (inside > -40) & ~everything[w]
        foot = np.percentile(ground[w][ring if ring.any() else ~m], 25)
        size = np.sqrt(g.area)
        least = foot + (np.clip(1.15 * size, 4, 70) if g.area < 5000 else np.clip(0.55 * size, 40, 75))
        if kind == 'holy':
            top = np.full(m.shape, max(np.percentile(high[w][nd.binary_dilation(m, iterations=8)], 85), foot + 30.0))
        else:
            top = high[w] + rough[w] * min(size / 25, 1)
            peak = np.percentile(top[m], 85)
            if peak < least:  # too small for the coarse heights
                top = top + (least - peak)
        rise = np.maximum(top - ground[w], 0)
        wide = np.clip(0.085 * rise, 1.6, 9.0)
        bend = np.clip(0.26 * size, 2, 17) * (0.45 if kind == 'holy' else 1)
        up = np.clip((inside + 1) / wide, 0, 1)
        wall = 0.86 * (1 - (1 - up) ** 1.6) + 0.14 * up  # steep below, leaning back above
        e = np.clip((inside - wide * 0.55) / bend, 0, 1)
        dome = 1 - (1 - np.sqrt(np.maximum(1 - (1 - e) ** 2, 0))) * np.minimum(bend * 0.85 / np.maximum(rise, 1), 0.5)
        h = ground[w] + rise * wall * dome
        take = h > height[w]
        height[w] = np.where(take, h, height[w])
        isrock[w] |= (inside > -1.5) & (rise > 2)
        rises.append((float(np.max(rise * m)), g.area))
    past = np.clip((road - 5) / 5, 0, 1)  # no rock lies on a road, it rises beside it
    past = past * past * (3 - 2 * past)
    height = ground + (height - ground) * past
    isrock &= past > 0.15
    edge = np.minimum.reduce([X - x0, Z - z0, x0 + (nx - 1) * STEP - X, z0 + (nz - 1) * STEP - Z])
    k = np.clip((edge - 8) / 120, 0, 1)
    height = soft + (height - soft) * k * k * (3 - 2 * k)
    print('heights', height.min().round(), height.max().round(), 'highest walls', [round(v[0]) for v in sorted(rises, reverse=True)[:12]], 'rock %.1f %%' % (isrock.mean() * 100))
    v = (np.round(height * 32).astype(np.int64) & ~1 | isrock).astype(np.uint16)
    dv = np.diff(v, axis=1, prepend=np.uint16(0)).astype(np.uint16)
    raw = (dv & 255).astype(np.uint8).tobytes() + (dv >> 8).astype(np.uint8).tobytes()
    out = os.path.join(ROOT, 'game', 'data', 'map', 'rocks.bin')
    with open(out, 'wb') as f:
        f.write(b'GCRK' + struct.pack('<iiiifI', x0, z0, nx, nz, STEP, len(raw)) + zstandard.ZstdCompressor(level=19).compress(raw))
    print(out, nx, nz, '%.1f MB' % (os.path.getsize(out) / 1e6), 'corner', x0, z0)
    if len(sys.argv) > 2:
        dz, dx = np.gradient(height, STEP)
        n = 1 / np.sqrt(1 + dx * dx + dz * dz)
        shade = np.clip((-(-dx) * 0.0 + (dx * 0.55 + dz * 0.45) * -1 + 0.7) * n, 0, 1)
        Image.fromarray(np.dstack([shade * 235 + 10] * 3).astype(np.uint8)).save(sys.argv[2])


B32 = (0, 0)
if __name__ == '__main__':
    import re
    text = open(os.path.join(ROOT, 'src', 'world', 'map', 'MapCore.h')).read()
    T, I0, J0 = (int(re.search(r'\b%s = (-?\d+)' % k, text).group(1)) for k in ('T', 'I0', 'J0'))
    B32 = (I0 * T, J0 * T)
    main()
