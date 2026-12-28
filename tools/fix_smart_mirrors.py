"""The glass of the outer mirrors of the Smart lay partly behind its frame, and the shade of the frame was baked into every second corner, which made its edge
look like a saw. Brings it forward until nothing covers it and gives the whole glass the same light.
Run it after build_smart.py; running it again changes nothing."""
import os
import re
import struct

import numpy as np

import raytrace as rt

ROOT = os.path.normpath(os.path.join(os.path.dirname(os.path.abspath(__file__)), '..'))
FILE = os.path.join(ROOT, 'game', 'data', 'cars', 'smart_fortwo_brabus_2004', 'car.gcm')
VERTEX = np.dtype([('p', '<f4', 3), ('n', '<i2', 2), ('c', 'u1', 4), ('a', '<f4', 2), ('b', '<f4', 2)])
MIRROR = re.findall(r'^CAR_MATERIAL\((\w+)\)', open(os.path.join(ROOT, 'shaders', 'carmaterials.inc')).read(), re.M).index('MIRROR')
EYE = np.array([-0.33, 1.25, 0.10])

b = bytearray(open(FILE, 'rb').read())
_, _, count, nv, ni = struct.unpack('<5I', b[:20])
V = np.frombuffer(b, VERTEX, nv, 20 + count * 152)
I = np.frombuffer(b, '<u4', ni, 20 + count * 152 + nv * 36)
for i in range(count):
    r = b[20 + i * 152:172 + i * 152]
    name = bytes(r[:48]).split(b'\0')[0].decode()
    if name not in ('mirror_l', 'mirror_r'):
        continue
    fi, ic, fv, vc = struct.unpack('<4I', r[96:112])
    v, t = V[fv:fv + vc], I[fi:fi + ic].reshape(-1, 3)
    glass = v['c'][t[:, 0], 1] == MIRROR
    q = v['p'][t]
    box, link, order = rt.build_bvh(q[~glass].copy())
    rest, m = q[~glass][order], q[glass].astype(float)
    n = np.cross(m[:, 1] - m[:, 0], m[:, 2] - m[:, 0]).sum(0)
    n /= np.linalg.norm(n)
    rng = np.random.default_rng(1)
    points = np.einsum('ij,ijk->ik', rng.dirichlet((1, 1, 1), 1500), m[rng.integers(0, len(m), 1500)])
    for step in range(13):
        d = points + n * step * 0.001 - EYE
        far = np.linalg.norm(d, axis=1)
        hidden = sum(rt.nearest(box, link, rest, EYE.astype(np.float32), (a / l).astype(np.float32))[0] < l - 1e-4 for a, l in zip(d, far))
        if not hidden:
            break
    own = np.unique(t[glass])
    for k in (0, 3):  # light from outside, closed and open
        v['c'][own, k] = np.percentile(v['c'][own, k], 90)
    if step:
        v['p'][own] += (n * (step + 1) * 0.001).astype(np.float32)
    print(name, 'moved by %d mm' % (step + 1 if step else 0))
open(FILE, 'wb').write(b)
