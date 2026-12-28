"""Five small cars came with a steering wheel of 22 cm that hung far in front of the driver and did not turn. This gives it its real size, brings it to
the driver, lets its column reach the dashboard below the instruments and marks it as the part that turns. Works on data/props/traffic.gcm and .bin; a second run changes nothing.
Since 0.19 build_traffic.py gives these cars new steering wheels (traffic_cabin.py), then there is nothing left to do here"""
import os
import struct

import numpy as np
from scipy.sparse import coo_matrix
from scipy.sparse.csgraph import connected_components

ROOT = os.path.join(os.path.dirname(os.path.abspath(__file__)), '..')
VERTEX = np.dtype([('p', '<f4', 3), ('n', '<i2', 2), ('c', 'u1', 4), ('a', '<f4', 2), ('b', '<f4', 2)])
PIECES = {'Citroen C3': (-0.361, 0.976, -0.538), 'Nissan Micra': (-0.361, 0.993, -0.629), 'Seat Leon': (-0.331, 0.944, -0.793), 'Mini Cooper S': (-0.455, 1.023, -0.491), 'Audi TT': (-0.411, 0.886, -0.568)}
RADIUS = 0.182  # outer


def main():
    path = [os.path.join(ROOT, 'game/data/props/traffic.' + e) for e in ('bin', 'gcm')]
    b, g = bytearray(open(path[0], 'rb').read()), bytearray(open(path[1], 'rb').read())
    cars = struct.unpack('<I', b[:4])[0]
    _, _, parts, nv, ni = struct.unpack('<5I', g[:20])
    V = np.frombuffer(g, VERTEX, nv, 20 + parts * 152)  # writes into the file
    I = np.frombuffer(g, '<u4', ni, 20 + parts * 152 + nv * 36)
    for i in range(cars):
        name = bytes(b[8 + i * 140:56 + i * 140]).split(b'\0')[0].decode()
        if name not in PIECES:
            continue
        v = np.frombuffer(b, '<f4', 23, 56 + i * 140)
        if np.abs(v[20:23]).sum() > 0.1:
            print(name, 'is done')
            continue
        eye, found = v[14:17].astype(float), None
        for k in range(parts):
            r = 20 + k * 152
            fi, ic, fv, vc = struct.unpack('<4I', g[r + 96:r + 112])
            car, level, glass = struct.unpack('<3f', g[r + 136:r + 148])
            if car != i or level > 1 or glass:
                continue
            part = V[fv:fv + vc]
            t = I[fi:fi + ic].reshape(-1, 3)
            x = part['p'].astype(float)
            weld = np.unique(np.round(x / 1e-4).astype(int), axis=0, return_inverse=True)[1].reshape(-1)
            w = weld[t]
            label = connected_components(coo_matrix((np.ones(len(w) * 2), (np.r_[w[:, 0], w[:, 1]], np.r_[w[:, 1], w[:, 2]])), shape=(weld.max() + 1,) * 2))[1][weld]
            for c in np.unique(label):
                q = x[label == c]
                if np.abs((q.min(0) + q.max(0)) / 2 - PIECES[name]).max() < 0.004:
                    break
            else:
                raise SystemExit('no wheel in ' + name)
            own = np.nonzero(label == c)[0]
            q = x[own]
            if found is None:  # plane of the rim: the corners far from the middle
                mid, axis = q.mean(0), np.array([0, 0.3, 0.95])
                for _ in range(30):
                    d = q - mid
                    flat = d - np.outer(d @ axis, axis)
                    far = np.linalg.norm(flat, axis=1)
                    rim = q[far > 0.86 * far.max()]
                    mid = (rim.min(0) + rim.max(0)) / 2
                    axis = np.linalg.svd(rim - rim.mean(0))[2][2]
                    axis *= np.sign(axis[2])
                    axis[0] = 0
                    axis /= np.linalg.norm(axis)
                d = q - mid
                far = np.linalg.norm(d - np.outer(d @ axis, axis), axis=1).max()
                found = mid, axis, RADIUS / far, eye + [0, -0.245, -0.455], (d @ axis).min()
            mid, axis, grow, to, deep = found
            d = q - mid
            h = d @ axis
            s = np.clip((h - 0.45 * deep) / (0.55 * deep), 0, 1)[:, None]  # 1 at the end of the column, which stays in the dashboard
            end = to + axis * ((mid - to) @ axis - 0.02) + [0, -0.045, 0] + (d - np.outer(d @ axis, axis))  # straight behind the hub into the dashboard, below the instruments
            part['p'][own] = ((to + d * grow) * (1 - s) + end * s).astype(np.float32)
            part['c'][own, 3] = np.where(s[:, 0] > 0.5, 0, 5)
            lo, hi = part['p'].min(0), part['p'].max(0)
            g[r + 112:r + 136] = struct.pack('<6f', *lo, *hi)
        v[17:20], v[20:23] = found[3], found[1]
        print(name, 'was', found[0].round(3), 'is', found[3].round(3), 'axis', found[1].round(3), 'larger by %.2f' % found[2], 'column %.3f' % found[4])
    open(path[0], 'wb').write(b)
    open(path[1], 'wb').write(g)


if __name__ == '__main__':
    main()
