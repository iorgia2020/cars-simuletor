"""Real instruments for the cars whose models came without them: deep dials, pointers that turn, a housing with a visor behind the steering wheel.
Every car has its own arrangement (tools/dial_table.py). Writes game/data/cars/dials.gcm and dials.ini"""
import os
import re
import struct
import sys

import numpy as np
import shapely

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import build_car as bc  # noqa: E402
import dial_table  # noqa: E402
import e46_cabin as cab  # noqa: E402

ROOT = bc.ROOT
VERTEX = np.dtype([('p', '<f4', 3), ('n', '<i2', 2), ('c', 'u1', 4), ('a', '<f4', 2), ('b', '<f4', 2)])
MODELS = ['citroen_c3_2005', 'nissan_micra_2014', 'seat_leon_fr_2015', 'audi_a2_2002', 'bmw_218i_gran_tourer_2016', 'mini_cooper_s_2015', 'mini_cooper_s_2021', 'kia_niro_hybrid_2020', None, 'audi_tt_2008', 'vw_new_beetle_2001', 'mercedes_c200_coupe_2017', None,
          'audi_etron_55_2020', 'tesla_model_3_2021', 'nissan_patrol_1995', 'jeep_wrangler_rubicon_2003']  # order of data/props/traffic.bin
# how far behind the rim, up, size: where the usual place does not fit
PLACE = {'citroen_c3_2005': (0.135, 0, 0.92), 'seat_leon_fr_2015': (0.135, 0, 0.92), 'nissan_micra_2014': (0.135, 0, 0.94), 'mini_cooper_s_2015': (0.135, 0, 0.94), 'bmw_218i_gran_tourer_2016': (0.080, 0, 0.98), 'vw_new_beetle_2001': (0.135, 0, 1.06)}


def traffic():
    """Eye, rim and triangles of every model of the streets."""
    b, g = (open(os.path.join(ROOT, 'game/data/props/traffic.' + e), 'rb').read() for e in ('bin', 'gcm'))
    _, _, parts, nv, ni = struct.unpack('<5I', g[:20])
    V, I = np.frombuffer(g, VERTEX, nv, 20 + parts * 152), np.frombuffer(g, '<u4', ni, 20 + parts * 152 + nv * 36)
    rims = [[float(x) for x in re.findall(r'-?\d*\.?\d+', line.split('//')[0].replace('f', ''))] for line in open(os.path.join(ROOT, 'src/world/SteeringRims.inc')) if line.startswith('{{')]
    out = {}
    for i, name in enumerate(MODELS):
        if not name:
            continue
        eye = np.frombuffer(b[8 + i * 140 + 48:148 + i * 140], '<f4')[14:17].astype(float)
        for k in range(parts):
            r = g[20 + k * 152:172 + k * 152]
            fi, ic, fv, vc = struct.unpack('<4I', r[96:112])
            car, level, glass = struct.unpack('<3f', r[136:148])
            if car == i and level == 0 and not glass:
                t = I[fi:fi + ic].reshape(-1, 3)
                out[name] = eye, rims[i], V['p'][fv:fv + vc][t].astype(float), V['c'][fv:fv + vc][t[:, 0], 3]
    return out


def place(name, eye, rim, P, own):
    """Frame of the face, size of a pixel, depth of the housing: seen through the upper half of the steering wheel."""
    C, a, R, tube = np.array(rim[:3]), np.array(rim[3:6]), rim[6], rim[7]
    a = a / np.linalg.norm(a)
    r = np.array([1.0, 0, 0])
    u = np.cross(a, r)
    limit, up, size = PLACE.get(name, (0.135, 0.0, 1.0))
    wheel = P[own == 5].reshape(-1, 3) - C
    x, y, h = wheel @ r, wheel @ u, wheel @ a
    hub = y[(np.abs(x) < 0.05) & (np.hypot(x, y) < 0.72 * R) & (h > -0.035)]
    low, high = (hub.max() if len(hub) else 0.045), R - tube
    low = low if 0.02 < low < 0.065 else 0.045
    middle = C + u * ((low + high) / 2 + up)
    way = (middle - eye) / np.linalg.norm(middle - eye)
    pixel = 0.000243 * size
    rest = P[own != 5]
    area = np.linalg.norm(np.cross(rest[:, 1] - rest[:, 0], rest[:, 2] - rest[:, 0]), axis=1)
    rng = np.random.default_rng(1)
    k = rng.choice(len(rest), 300000, p=area / area.sum())
    s, t = np.sqrt(rng.random(len(k))), rng.random(len(k))
    dust = (np.stack([1 - s, s * (1 - t), s * t], 1)[:, :, None] * rest[k]).sum(1)  # points on everything but the wheel
    dust = dust[np.linalg.norm(dust - C, axis=1) < 0.6]
    for back in np.arange(limit, 0.05, -0.005):  # as far as it goes without something of the dashboard in front of it
        at = eye + way * ((C - a * back - eye) @ a / (way @ a))
        front = a * 0.55 - way * 0.45  # looks to the eye, half of the way
        front /= np.linalg.norm(front)
        right = np.cross(np.array([0, 1.0, 0]), front)
        right /= np.linalg.norm(right)
        f = (np.stack([right, np.cross(front, right), front]), at)
        q = (dust - at) @ f[0].T
        inside = (np.abs(q[:, 0]) < 0.145 * size) & (np.abs(q[:, 1]) < 0.055 * size) & (q[:, 2] > -0.012) & (q[:, 2] < back - 0.02)
        if inside.sum() < 12:
            break
    print('%-28s %.3f m behind the rim, hub to %.3f, %d points in the way' % (name, back, low, inside.sum()))
    # the dashboard behind it: the housing reaches into it
    q = (P[own != 5].mean(1) - at) @ f[0].T
    near = q[(np.abs(q[:, 0]) < 0.13) & (np.abs(q[:, 1]) < 0.05) & (q[:, 2] < 0.02)]
    deep = float(np.clip(-np.percentile(near[:, 2], 70) + 0.05, 0.07, 0.30)) if len(near) else 0.12
    return f, pixel, deep


class Parts:
    def __init__(self):
        self.list = {}

    def make(self, t, mat, part='body', uv=None, angle=35):
        t = np.asarray(t, float)
        n = bc.smooth_normals(t, angle)
        uv = np.zeros((len(t), 3, 2)) if uv is None else uv
        glass = '_glass' if bc.MAT[mat] >= bc.GLASS else ''
        self.list.setdefault(part + glass, []).append((t, n, np.full(len(t), bc.MAT[mat]), uv))


def housing(B, f, pixel, plate, deep):
    """Rounded body around the plate with a visor above it."""
    edge = np.array(plate.exterior.segmentize(8).coords)[:-1]
    s = np.r_[0, np.cumsum(np.linalg.norm(np.diff(np.r_[edge, edge[:1]], axis=0), axis=1))]
    q = np.linspace(0, s[-1], 144, endpoint=False)
    loop = np.r_[edge, edge[:1]]
    p = np.stack([(np.interp(q, s, loop[:, 0]) - 640) * pixel, (268 - np.interp(q, s, loop[:, 1])) * pixel], 1)
    way = np.roll(p, -2, 0) - np.roll(p, 2, 0)
    n = np.stack([way[:, 1], -way[:, 0]], 1) / np.linalg.norm(way, axis=1)[:, None]
    n *= np.sign((n * (p - p.mean(0))).sum(1).mean())
    for _ in range(3):
        n = (np.roll(n, 1, 0) + n * 2 + np.roll(n, -1, 0)) / 4
    top = np.clip(n[:, 1] * 0.5 + 0.5, 0, 1) ** 1.6
    visor = 0.008 + 0.034 * top
    row = lambda out, z: np.c_[p + n * out, z if np.ndim(z) else np.full(len(p), z)]
    inner = [row(-0.0005, -0.001), row(0.0010, visor * 0.5), row(0.0018, visor)]
    outer = [row(0.0018, visor), row(0.0032, visor + 0.0022), row(0.0056, visor + 0.0020), row(0.0078, visor - 0.0010), row(0.0100, visor * 0.4), row(0.0115, -0.015), row(0.0110, -deep * 0.6), row(0.0040, -deep)]

    def strip(rows, outward):
        g = np.array(rows)
        a, b, c, d = g[:-1], g[1:], np.roll(g, -1, 1)[1:], np.roll(g, -1, 1)[:-1]
        t = np.concatenate([np.stack([a, b, c], 2).reshape(-1, 3, 3), np.stack([a, c, d], 2).reshape(-1, 3, 3)])
        k = np.cross(t[:, 1] - t[:, 0], t[:, 2] - t[:, 0])
        m = t.mean(1) * [1, 1, 0] - np.r_[p.mean(0), 0]
        if (k * m).sum() * outward < 0:
            t = t[:, ::-1]
        return t

    B.make(cab.put(strip(inner, -1), f), 'PLASTIC', angle=60)
    B.make(cab.put(strip(outer, 1), f), 'TRIM', angle=60)
    # the pane, bowed
    lo, hi = p.min(0), p.max(0)
    t = np.array([np.array(k.exterior.coords)[:3] for k in shapely.constrained_delaunay_triangles(shapely.Polygon(p * 0.985)).geoms])
    t = np.concatenate([t, 0.0075 + 0.0035 * (1 - (t[..., :1] / hi[0]) ** 2) - 0.008 * (t[..., 1:] / hi[1])], 2)
    k = np.cross(t[:, 1] - t[:, 0], t[:, 2] - t[:, 0])[:, 2] < 0
    t[k] = t[k][:, ::-1]
    B.make(cab.put(t, f), 'HEADGLASS', angle=60)


def build(name, where):
    c = dial_table.CARS[name]
    B = Parts()
    f, pixel, deep = place(name, *where)
    dials = {'needle%d' % i: (d[1], d[2], d[3], d[4], int(round(d[5] / d[6])) * int(d[7]), int(d[7]), len(d) > 10) for i, d in enumerate(c['dials'])}
    if name.startswith('tesla'):  # the real one has no instruments behind the wheel: everything is on the display in the middle
        f, pixel = cab.frame((-0.006, 0.8555, -0.5065), (1, 0, 0), (0, 0.975, -0.22)), 0.326 / 840
        f = (f[0], f[1] + f[0][2] * 0.0025 + f[0][0] * (220 * pixel))  # uses the left 840 of the 1280 pixels
        cab.dial_set(B.make, f, pixel, {}, shapely.box(14, 14, 826, 522).buffer(12, 6))
        return B, f, {}
    if c.get('flat'):
        plate = shapely.box(90, 90, 1190, 470).buffer(46, 10)
        cab.dial_set(B.make, f, pixel, {}, plate)
    else:
        plate = shapely.union_all([shapely.Point(d[0], d[1]).buffer(d[2] + 26, 32) for d in dials.values()]).convex_hull.buffer(4, 16)
        cab.dial_set(B.make, f, pixel, dials, plate, c.get('depth', 1), c.get('ring', 'ALU'), c.get('bezel', 1))
    housing(B, f, pixel, plate, deep)
    pivots = {n: np.array([(d[0] - 640) * pixel, (268 - d[1]) * pixel, 0]) @ f[0] + f[1] for n, d in dials.items()}
    return B, f, pivots


def pack(parts):
    """All cars in one file; names: car/part."""
    records, vb, ib, nv, ni = [], [], [], 0, 0
    for car, (B, f, pivots) in parts.items():
        bent = bc.octahedral(np.array([[0, 0.55, 0.83]]))[0]
        for part, pieces in B.list.items():
            t, n, m, uv = (np.concatenate([p[k] for p in pieces]) for k in range(4))
            c = pivots.get(part, np.zeros(3))
            v = np.zeros(len(t) * 3, VERTEX)
            v['p'] = t.reshape(-1, 3) - c
            v['n'] = np.round(np.clip(bc.octahedral(n.reshape(-1, 3)), -1, 1) * 32767)
            v['c'] = [82, 0, 255, 82]
            v['c'][:, 1] = np.repeat(m, 3)
            v['a'], v['b'] = uv.reshape(-1, 2), bent
            u, back = np.unique(v, return_inverse=True)
            vb.append(u.tobytes()), ib.append(back.reshape(-1).astype('<u4').tobytes())
            records.append(struct.pack('<48s48s4I3f3f4f', (car + '/' + part).encode()[:47], b'', ni, back.size, nv, len(u), *u['p'].min(0), *u['p'].max(0), *c, 0))
            nv, ni = nv + len(u), ni + back.size
        records.append(struct.pack('<48s48s4I3f3f4f', (car + '/@').encode(), b'', 0, 0, 0, 0, *f[1], *f[1], *f[0][2], 0))
    path = os.path.join(ROOT, 'game/data/cars/dials.gcm')
    open(path, 'wb').write(struct.pack('<5I', 0x4D534347, 1, len(records), nv, ni) + b''.join(records) + b''.join(vb) + b''.join(ib))
    print('dials.gcm %.1f MB, %d triangles' % (os.path.getsize(path) / 1e6, ni // 3))


if __name__ == '__main__':
    models = traffic()
    pack({n: build(n, models[n]) for n in models})
    dial_table.write(os.path.join(ROOT, 'game/data/cars/dials.ini'))
