"""Five small pieces of the door frames of the BMW M3 (E46) stood out through the outer skin of the doors. Presses them back under it.
Run it once, after build_e46.py."""
import os
import struct

import numpy as np
from scipy.ndimage import map_coordinates, median_filter

import raytrace as rt

FILE = os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', 'game', 'data', 'cars', 'bmw_m3_e46_2003', 'car.gcm')
VERTEX = np.dtype([('p', '<f4', 3), ('n', '<i2', 2), ('c', 'u1', 4), ('a', '<f4', 2), ('b', '<f4', 2)])
PLACES = [(0.312, 0.356, -0.664, -0.608), (0.312, 0.380, 0.554, 0.598), (0.828, 0.908, -0.670, -0.602), (0.852, 0.908, 0.554, 0.598), (0.888, 0.926, 0.584, 0.634)]  # height, length

b = bytearray(open(FILE, 'rb').read())
_, _, count, nv, ni = struct.unpack('<5I', b[:20])
V = np.frombuffer(b, VERTEX, nv, 20 + count * 152)
I = np.frombuffer(b, '<u4', ni, 20 + count * 152 + nv * 36)
tri, own = [], []
for i in range(count):
    r = b[20 + i * 152:172 + i * 152]
    name = bytes(r[:48]).split(b'\0')[0].decode()
    fi, ic, fv, vc = struct.unpack('<4I', r[96:112])
    if ic and name.startswith(('body', 'door')) and 'glass' not in name:
        tri.append(V['p'][fv:fv + vc][I[fi:fi + ic].reshape(-1, 3)])
        own.append((name, fv, vc))
tri = np.vstack(tri).copy()
box, link, order = rt.build_bvh(tri)
tri = tri[order]
ys, zs = np.arange(0.25, 1.0, 0.006), np.arange(-0.80, 0.80, 0.006)
moved = 0
for s in (1, -1):
    skin = median_filter(np.array([[2 - rt.nearest(box, link, tri, np.array([s * 2, y, z], np.float32), np.array([-s, 0, 0], np.float32))[0] for z in zs] for y in ys]), 25)
    for name, fv, vc in own:
        p = V['p'][fv:fv + vc]
        x = p[:, 0] * s
        k = np.zeros(vc, bool)
        for y0, y1, z0, z1 in PLACES:
            k |= (p[:, 1] > y0) & (p[:, 1] < y1) & (p[:, 2] > z0) & (p[:, 2] < z1)
        out = map_coordinates(skin, [(p[:, 1] - ys[0]) / 0.006, (p[:, 2] - zs[0]) / 0.006], order=1, mode='nearest')
        k &= x > out + 0.0025
        p[k, 0] = (out[k] - 0.007) * s
        moved += k.sum()
# the shade of the pieces was baked into the skin
for name, fv, vc in own:
    p, c = V['p'][fv:fv + vc], V['c'][fv:fv + vc]
    skin = np.abs(p[:, 0]) > 0.74
    for y0, y1, z0, z1 in PLACES[:3]:
        for s in (1, -1):
            d = np.maximum(np.maximum(y0 - p[:, 1], p[:, 1] - y1), np.maximum(z0 - p[:, 2], p[:, 2] - z1))
            near, around = skin & (p[:, 0] * s > 0) & (d < 0.025), skin & (p[:, 0] * s > 0) & (d > 0.03) & (d < 0.10)
            if near.any() and around.any():
                for k in (0, 3):
                    c[near, k] = np.maximum(c[near, k], np.percentile(c[around, k], 60))
print(moved, 'corners moved')
open(FILE, 'wb').write(b)
