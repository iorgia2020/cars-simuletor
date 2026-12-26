"""Takes the dealers and workshops out of venues.bin whose lot is not good in the finished map (rails, walls, ground above the floor).
usage: road_inspector <map> <folder> -p venues | check_venues.py"""
import os
import re
import struct
import sys

F = os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', '..', 'game', 'data', 'map', 'venues.bin')
b = open(F, 'rb').read()
n = struct.unpack('<I', b[4:8])[0]
bad = {(int(m[1]), int(m[2])) for m in re.finditer(r'(?:dealer|workshop) at (-?\d+) (-?\d+):', sys.stdin.read())}
keep = []
for i in range(n):
    r = b[8 + i * 68:76 + i * 68]
    k, x, z = struct.unpack('<Idd', r[:20])
    if (int('%.0f' % x), int('%.0f' % z)) not in bad:
        keep.append(r)
open(F, 'wb').write(b'GCVN' + struct.pack('<I', len(keep)) + b''.join(keep))
print(n, '->', len(keep), 'buildings;', sum(struct.unpack('<I', r[:4])[0] == 1 for r in keep), 'dealers')
