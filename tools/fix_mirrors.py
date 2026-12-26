"""Makes the whole glass of the three mirrors of the BMW M4 a mirror, triangle by triangle. Run it after cut_doors.py; running it again changes nothing.
usage: fix_mirrors.py [look]"""
import os
import re
import struct
import sys

import numpy as np

ROOT = os.path.normpath(os.path.join(os.path.dirname(os.path.abspath(__file__)), '..'))
FILE = os.path.join(ROOT, 'game', 'data', 'cars', 'bmw_m4_competition_2022', 'car.gcm')
NAMES = re.findall(r'^CAR_MATERIAL\((\w+)\)', open(os.path.join(ROOT, 'shaders', 'carmaterials.inc')).read(), re.M)
VERTEX = np.dtype([('p', '<f4', 3), ('n', '<i2', 2), ('c', 'u1', 4), ('a', '<f4', 2), ('b', '<f4', 2)])
MIRROR = NAMES.index('MIRROR')

b = open(FILE, 'rb').read()
magic, version, count, nv, ni = struct.unpack('<5I', b[:20])
records = [bytearray(b[20 + i * 152:172 + i * 152]) for i in range(count)]
at = 20 + count * 152
V = np.frombuffer(b, VERTEX, nv, at)
I = np.frombuffer(b, '<u4', ni, at + nv * 36)
vb, ib, a, c = [], [], 0, 0
for r in records:
    name = bytes(r[:48]).split(b'\0')[0].decode()
    fi, ic, fv, vc = struct.unpack('<4I', r[96:112])
    v, t = V[fv:fv + vc].copy(), I[fi:fi + ic].reshape(-1, 3).copy()
    if ic and not name.startswith('wheel') and 'glass' not in name:
        p = v['p'][t]
        n = np.cross(p[:, 1] - p[:, 0], p[:, 2] - p[:, 0])
        area = np.linalg.norm(n, axis=1)
        n /= np.maximum(area, 1e-12)[:, None]
        lo, hi, m = p.min(1), p.max(1), v['c'][t[:, 0], 1]
        ax = np.abs(p[:, :, 0])
        outer = (np.abs(n[:, 2]) > 0.93) & (ax.min(1) > 0.862) & (lo[:, 1] > 0.92) & (hi[:, 1] < 1.115) & (lo[:, 2] > -0.46) & (hi[:, 2] < -0.25)
        inner = (n[:, 2] > 0.90) & (lo[:, 0] > -0.2) & (hi[:, 0] < 0.2) & (lo[:, 1] > 1.10) & (hi[:, 1] < 1.32) & (lo[:, 2] > -0.275) & (hi[:, 2] < -0.24)
        for what, s in (('outer', outer), ('inner', inner)):
            if s.any() and len(sys.argv) > 1:
                print(name, what, int(s.sum()))
                for k in np.unique(m[s]):
                    q = s & (m == k)
                    print('   %-10s %4d triangles %.1f cm2 ' % (NAMES[k], q.sum(), area[q].sum() / 2 * 1e4), 'from', np.round(lo[q].min(0), 3), 'to', np.round(hi[q].max(0), 3))
        s = np.nonzero(outer | inner)[0]
        if len(s) and len(sys.argv) < 2:
            old, where = np.unique(t[s], return_inverse=True)
            new = v[old].copy()
            new['c'][:, 1] = MIRROR
            t[s] = where.reshape(-1, 3) + len(v)
            v = np.concatenate([v, new])
            used, t2 = np.unique(t, return_inverse=True)
            v, t = v[used], t2.reshape(-1, 3).astype('<u4')
            print(name, len(s), 'triangles are mirror')
    struct.pack_into('<4I', r, 96, c, t.size, a, len(v))
    vb.append(v.tobytes()), ib.append(t.astype('<u4').tobytes())
    a, c = a + len(v), c + t.size
if len(sys.argv) < 2:
    with open(FILE, 'wb') as f:
        f.write(struct.pack('<5I', magic, version, count, a, c) + b''.join(records) + b''.join(vb) + b''.join(ib))
