"""Finds the rim of the steering wheel in the models of the cars, so that the hands of the driver can close around it.
Writes src/world/SteeringRims.inc: middle, direction of the shaft, radius and half thickness of the rim, in the order of data/props/traffic.bin"""
import os
import struct
import sys

import numpy as np
from scipy.optimize import minimize

ROOT = os.path.join(os.path.dirname(os.path.abspath(__file__)), '..')
VERTEX = np.dtype([('p', '<f4', 3), ('n', '<i2', 2), ('c', 'u1', 4), ('a', '<f4', 2), ('b', '<f4', 2)])


def outline(w):
    """Middle, axis, radius and half thickness from the outer edge of a wheel."""
    m, a = (w.min(0) + w.max(0)) / 2, np.array([0, 0.2, 0.98])
    for _ in range(40):
        d = w - m
        f = d - (d @ a)[:, None] * a
        far = np.linalg.norm(f, axis=1)
        q = w[far > 0.80 * far.max()]
        s = np.linalg.lstsq(np.c_[q[:, :2] - m[:2], np.ones(len(q))], q[:, 2] - m[2], rcond=None)[0]
        a = a + np.array([0, -s[1], 1]) / np.hypot(s[1], 1)
        a /= np.linalg.norm(a)
        u = np.cross(a, [1, 0, 0])
        x, y = (q - m)[:, 0], (q - m) @ u
        m = m + np.array([1.0, 0, 0]) * (x.min() + x.max()) / 2 + u * (y.min() + y.max()) / 2 + a * np.median((q - m) @ a) * 0.5
    h = (w - m) @ a
    far = np.linalg.norm(w - m - h[:, None] * a, axis=1)
    tube = min(np.ptp(h[far > 0.9 * far.max()]) / 2, 0.0215)
    return m, a, far.max() - tube, tube


def main():
    b = open(os.path.join(ROOT, 'game/data/props/traffic.bin'), 'rb').read()
    g = open(os.path.join(ROOT, 'game/data/props/traffic.gcm'), 'rb').read()
    cars = struct.unpack('<I', b[:4])[0]
    _, _, parts, nv, ni = struct.unpack('<5I', g[:20])
    V = np.frombuffer(g, VERTEX, nv, 20 + parts * 152)
    I = np.frombuffer(g, '<u4', ni, 20 + parts * 152 + nv * 36)
    lines = []
    for i in [int(k) for k in sys.argv[1:]] or range(cars):
        q = b[8 + i * 140:148 + i * 140]
        name, v = q[:48].split(b'\0')[0].decode(), np.frombuffer(q[48:], '<f4')
        c, axis = v[17:20].astype(float), v[20:23].astype(float)
        tri, own = [], []
        for k in range(parts):
            r = g[20 + k * 152:172 + k * 152]
            fi, ic, fv, vc = struct.unpack('<4I', r[96:112])
            car, level, glass = struct.unpack('<3f', r[136:148])
            if car == i and level == 0 and not glass:
                t = I[fi:fi + ic].reshape(-1, 3)
                tri.append(V['p'][fv:fv + vc][t].astype(float))
                own.append(V['c'][fv:fv + vc][t[:, 0], 3])
        t, own = np.concatenate(tri), np.concatenate(own)
        turns = (own == 5).any()
        t = t[own == 5] if turns else t[(np.abs(t.mean(1) - c) < [0.24, 0.30, 0.42]).all(1)]  # a wheel that does not turn is a piece of the cabin
        f = np.cross(t[:, 1] - t[:, 0], t[:, 2] - t[:, 0])
        area = np.linalg.norm(f, axis=1)
        rng = np.random.default_rng(3)
        k = rng.choice(len(t), 12000 if turns else 40000, p=area / area.sum())
        x, y = np.sqrt(rng.random(len(k))), rng.random(len(k))
        p = (np.stack([1 - x, x * (1 - y), x * y], 1)[:, :, None] * t[k]).sum(1)
        n = f[k] / area[k][:, None]

        def ring(z):  # distance of the points to the middle line, its direction
            a = np.array([z[4], np.sin(z[3]), np.cos(z[3])])
            a /= np.linalg.norm(a)
            d = p - z[:3]
            up = d @ a
            flat = d - up[:, None] * a
            r = np.linalg.norm(flat, axis=1)
            to = np.stack([up, r - z[5]], 1)
            return np.linalg.norm(to, axis=1), (up[:, None] * a + (r - z[5])[:, None] * flat / np.maximum(r, 1e-6)[:, None]), flat

        def cost(z):  # skin of a tube: distance the same everywhere, normals along it
            far, way, flat = ring(z)
            good = np.exp(-((far - z[6]) / 0.003) ** 2) * np.abs((way * n).sum(1) / np.maximum(far, 1e-6)) ** 2
            e = np.arctan2(flat[:, 1], flat[:, 0])
            sector = np.minimum(np.bincount(((e + np.pi) / (2 * np.pi) * 24).astype(int) % 24, good, 24), 90)
            return -sector.sum() + 4e4 * max(0.0125 - z[6], z[6] - 0.021, 0) + 1e4 * max(z[5] - 0.205, 0.155 - z[5], 0)

        starts = [[*(c + [0, 0, dz]), tilt, 0, r, 0.016] for tilt in np.radians([6, 12, 18, 24, 30]) for r in (0.172, 0.188) for dz in (-0.02, 0.02)]
        if not turns:
            starts = [[*(c + [0, dy, dz]), tilt, 0, r, 0.016] for dy in np.arange(-0.10, 0.20, 0.02) for dz in np.arange(-0.30, 0.18, 0.02) for tilt in np.radians([8, 18, 28]) for r in (0.160, 0.180)]
            starts = sorted(starts, key=cost)[:14]
        best = min((minimize(cost, z, method='Nelder-Mead', options=dict(maxiter=140)) for z in starts), key=lambda s: s.fun)
        z = minimize(cost, best.x, method='Nelder-Mead', options=dict(maxiter=600)).x
        a = np.array([z[4], np.sin(z[3]), np.cos(z[3])])
        a /= np.linalg.norm(a)
        print('%-28s from the noted middle %s  axis %s  radius %.3f  tube %.4f  score %.0f of 2160' % (name + ('' if turns else ' (fixed)'), (z[:3] - c).round(3), a.round(3), z[5], z[6], -best.fun), flush=True)
        if -best.fun < 1000 and turns:  # an unusual section: the outline of the wheel tells it better
            z[:3], a, z[5], z[6] = outline(t.reshape(-1, 3))
        lines.append('{{%.4ff, %.4ff, %.4ff}, {%.4ff, %.4ff, %.4ff}, %.4ff, %.4ff}, // %s\n' % (*z[:3], *a, z[5], z[6], name))
    if len(sys.argv) > 1:
        return print(''.join(lines))
    open(os.path.join(ROOT, 'src/world/SteeringRims.inc'), 'w').write('// Written by tools/measure_rims.py\n' + ''.join(lines))


if __name__ == '__main__':
    main()
