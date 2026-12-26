"""Rounds the numbers in the large models to what can be seen (15 thousandths of a millimetre), so that the zip gets smaller. Run it last; a second run changes nothing.
round_models.py"""
import os
import struct

import numpy as np

ROOT = os.path.normpath(os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', 'game', 'data'))
VERTEX = np.dtype([('p', '<f4', 3), ('n', '<i2', 2), ('c', 'u1', 4), ('a', '<f4', 2), ('b', '<f4', 2)])
FILES = ['props/traffic.gcm', 'cars/dials.gcm'] + ['cars/%s/%s.gcm' % (c, f) for c in ('bmw_m3_e46_2003', 'bmw_m4_competition_2022') for f in ('car', 'tuning')]

for name in FILES:
    path = os.path.join(ROOT, name)
    b = bytearray(open(path, 'rb').read())
    _, _, parts, nv, _ = struct.unpack('<5I', b[:20])
    v = np.frombuffer(b, VERTEX, nv, 20 + parts * 152)  # writes into the file
    v['p'] = np.round(v['p'] * 65536) / 65536
    v['a'] = np.round(v['a'] * 65536) / 65536
    if 'props' not in name:  # there it is the number of the material
        v['b'] = np.round(v['b'] * 512) / 512
    open(path, 'wb').write(b)
    print(name, '%.1f MB' % (len(b) / 1e6))
