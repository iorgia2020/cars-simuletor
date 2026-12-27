"""Places that can be entered: car dealers and workshops stand where the map data knows one (points of poi.py), on a lot beside the road that has room.
Writes game/data/map/venues.bin: number, then for each: kind (1 dealer, 2 workshop), x, z of the middle of the building, yaw (front +z looks to the road), height, name of the town
usage: venues.py (after pack.py; reads ../net_a.npz ../net_b.npz ../net_c.npz ../bld_a.npz ../bld_b.npz ../points.npy ../names.pkl)"""
import os
import pickle
import struct
import sys
import time

import numpy as np
import shapely
from scipy.spatial import cKDTree

G = sys.argv[1] if len(sys.argv) > 1 else '/home/user/greece'
OUT = os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', '..', 'game', 'data', 'map', 'venues.bin')
t0 = time.time()
log = lambda *a: print(*a, '%.0fs' % (time.time() - t0), flush=True)
A = np.load(G + '/net_a.npz')
X, Z, ea, eb, cls, flag = [A[k] for k in ('X', 'Z', 'ea', 'eb', 'cls', 'flag')]
hw = np.load(G + '/net_c.npz')['hw']
B = np.load(G + '/net_b.npz')
y, off, h = B['y'], B['off'], B['h']
D = np.load(G + '/bake_ground.npy', mmap_mode='r')
OX, OZ = -200 * 2048, -192 * 2048
P = np.load(G + '/points.npy')
P = P[(P['k'] == 16) | (P['k'] == 17)]
# lots: half width of the building, depth of the building, depth of the yard before it
SIZE = {16: (13.0, 15.0, 13.0), 17: (9.0, 13.0, 12.0)}
APART = {16: 1500.0, 17: 1100.0}
# segments of roads on the ground that a lot can stand at or must keep free of
n = len(ea)
cnt = eb - ea
road = np.repeat(np.arange(n), cnt)
i0 = np.concatenate([np.arange(a, b) for a, b in zip(ea, eb)]) if n < 1000 else np.repeat(ea - np.concatenate([[0], np.cumsum(cnt)[:-1]]), cnt) + np.arange(cnt.sum())
near = np.zeros(len(i0), bool)
T = cKDTree(np.stack([P['x'], P['z']], 1))
mx, mz = (X[i0] + X[i0 + 1]) / 2, (Z[i0] + Z[i0 + 1]) / 2
d, _ = T.query(np.stack([mx, mz], 1), distance_upper_bound=420, workers=4)
near = np.isfinite(d)
road, i0 = road[near], i0[near]
log('road pieces near dealers and workshops', len(i0))
seg = shapely.linestrings(np.stack([np.stack([X[i0], Z[i0]], 1), np.stack([X[i0 + 1], Z[i0 + 1]], 1)], 1))
ST = shapely.STRtree(seg)
CS = np.concatenate([[0], np.cumsum(np.hypot(np.diff(X), np.diff(Z)))])
b = np.load(G + '/bld_b.npz')
xy, nv, gone = b['xy'], b['nv'], b['gone']
bo = np.concatenate([[0], np.cumsum(nv)])
cen = (np.minimum.reduceat(xy, bo[:-1], axis=0) + np.maximum.reduceat(xy, bo[:-1], axis=0)) / 2  # as in src/world/map/Houses.cpp
d, _ = T.query(cen, distance_upper_bound=460, workers=4)
src = np.concatenate([np.arange(len(nv) - len(b['src'])), b['src']])  # the pieces of divided houses come after all others
house = np.nonzero(np.isfinite(d) & ~gone & ~np.load(G + '/bld_x.npy')[src])[0]
ring = np.repeat(np.arange(len(house)), nv[house])
idx = np.arange(len(ring)) + np.repeat(bo[house] - np.concatenate([[0], np.cumsum(nv[house])[:-1]]), nv[house])
polys = shapely.polygons(shapely.linearrings(xy[idx], indices=ring))
polys = np.where(shapely.is_valid(polys), polys, shapely.buffer(polys, 0))
HT = shapely.STRtree(polys)
area = shapely.area(polys)
log('houses', len(house))
# squares, lawns, parks, sports grounds and the sights: nobody builds there
def rings(q, take, grow):
    o = np.concatenate([[0], np.cumsum(q['nv'].astype(int))])
    r = [shapely.Polygon(q['xy'][o[j]:o[j + 1]]) for j in take]
    return shapely.buffer(shapely.make_valid(np.array(r, object)), grow)
q = np.load(G + '/park.npz')
s_ = np.load(G + '/sites.npz')
free = np.concatenate([rings(q, np.nonzero((q['use'] >= 14) & (T.query(q['cen'], distance_upper_bound=900)[0] < 1e9))[0], 1.0), rings(s_, range(len(s_['nv'])), 25.0)])
FT = shapely.STRtree(free)
log('places that stay free', len(free))


def height(x, z):
    c, r = (x - OX) / 32, (z - OZ) / 32
    ci, ri = int(c), int(r)
    fc, fr = c - ci, r - ri
    q = D[ri:ri + 2, ci:ci + 2]
    return (q[0, 0] * (1 - fc) + q[0, 1] * fc) * (1 - fr) + (q[1, 0] * (1 - fc) + q[1, 1] * fc) * fr


def road_height(e, at):
    k = np.clip(at / h[e], 0, off[e + 1] - off[e] - 1.0001)
    a = int(k)
    return y[off[e] + a] * (1 - (k - a)) + y[off[e] + a + 1] * (k - a)


found = {16: [], 17: []}
trees = {16: [], 17: []}
rng = np.random.default_rng(3)
order = rng.permutation(len(P))
tries = 0
for pi in order:
    p = P[pi]
    k = int(p['k'])
    if any((q[0] - p['x']) ** 2 + (q[1] - p['z']) ** 2 < APART[k] ** 2 for q in trees[k][-4000:]):
        continue
    half, deep, yard = SIZE[k]
    best = None
    for reach in (60, 180, 400):
        c = ST.query(shapely.box(p['x'] - reach, p['z'] - reach, p['x'] + reach, p['z'] + reach))
        c = c[(cls[road[c]] >= 1) & (cls[road[c]] <= 7) & ((flag[road[c]] & 3) == 0)]
        if len(c) > 260:
            c = rng.choice(c, 260, False)
        for s in c:
            e = road[s]
            a = np.array([X[i0[s]], Z[i0[s]]])
            q = np.array([X[i0[s] + 1], Z[i0[s] + 1]])
            l = np.linalg.norm(q - a)
            if l < 6:
                continue
            way = (q - a) / l
            for t in ((0.5,) if l < 50 else (0.25, 0.5, 0.75)):
                m = a + (q - a) * t
                for side in (-1, 1):
                    tries += 1
                    out = np.array([-way[1], way[0]]) * side
                    front = m + out * (hw[e] + 1.2)
                    c0, c1 = front + way * half, front - way * half
                    lot = shapely.polygons([c0, c1, c1 + out * (yard + deep), c0 + out * (yard + deep)])
                    r = ST.query(lot)
                    if len(r) and (shapely.distance(seg[r], lot) < hw[road[r]] + 0.4 - (1.6 * (road[r] == e))).any():
                        continue
                    r = ST.query(shapely.buffer(lot, 9))
                    r = r[road[r] != e]
                    if len(r) and (shapely.distance(seg[r], lot) < hw[road[r]] + 0.5).any():
                        continue
                    g = HT.query(lot, predicate='intersects')
                    if len(g):
                        if len(g) > 4 or area[g].sum() > 1000:
                            continue
                        wide = shapely.buffer(lot, 5, join_style='mitre')
                        if not shapely.contains_xy(wide, cen[house[g], 0], cen[house[g], 1]).all():
                            continue
                    if len(FT.query(lot, predicate='intersects')):
                        continue
                    corner = shapely.get_coordinates(lot)[:4]
                    hh = [height(*v) for v in corner]
                    ry = road_height(e, CS[i0[s]] - CS[ea[e]] + l * t)
                    slope = abs(road_height(e, CS[i0[s]] - CS[ea[e]] + max(l * t - half, 0)) - road_height(e, CS[i0[s]] - CS[ea[e]] + min(l * t + half, l)))
                    if max(hh) - min(hh) > 2.4 or slope > 0.9 or abs(np.mean(hh) - ry) > 2.0 or ry < 1.2:
                        continue
                    score = np.linalg.norm(m - [p['x'], p['z']]) / 40 + len(g) * 1.2 + (max(hh) - min(hh)) * 1.5 + {1: 2, 2: 0, 3: 0, 4: 0.5, 5: 2, 6: 3, 7: 5}[int(cls[e])]
                    if best is None or score < best[0]:
                        w = front + out * (yard + deep / 2)
                        best = (score, float(w[0]), float(w[1]), float(np.arctan2(-out[0], -out[1])), float(ry), int(p['n']))
        if best and best[0] < 9:
            break
    if best:
        trees[k].append((best[1], best[2]))
        found[k].append(best)
names = pickle.load(open(G + '/names.pkl', 'rb'))[0]
rows = [(1 if k == 16 else 2,) + v[1:] for k in found for v in found[k]]
rows.sort(key=lambda v: (v[1] // 2048, v[2]))
with open(OUT, 'wb') as f:
    f.write(struct.pack('<4sI', b'GCVN', len(rows)))
    for k, x, z, yaw, ry, nm in rows:
        nm = (names[nm] if nm < len(names) else '').encode()[:39]
        f.write(struct.pack('<Iddff40s', k, x, z, yaw, ry, nm))
log(len(found[16]), 'dealers', len(found[17]), 'workshops', tries, 'tries')
for name, x, z in (('Athens', -23000, 41000), ('Thessaloniki', -88000, -249000), ('Patras', -194000, 12000), ('Larissa', -140000, -146000), ('Volos', -92000, -110000), ('Mykonos', 118000, 97000), ('Sounio', -8000, 75000), ('Poros', -48000, 98000)):
    q = [np.hypot(np.array(trees[k])[:, 0] - x, np.array(trees[k])[:, 1] - z) for k in (16, 17)]
    print('%-13s within 15 km: %d dealers, %d workshops; nearest %.0f, %.0f m' % (name, (q[0] < 15000).sum(), (q[1] < 15000).sum(), q[0].min(), q[1].min()))
