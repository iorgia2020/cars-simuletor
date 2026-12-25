"""Writes data/textures/bluenoise.dds: random numbers without clumps (void and cluster, R. Ulichney 1993), 128 x 128, four channels."""
import os
import struct
import sys

import numba as nb
import numpy as np

N = 128


@nb.njit(cache=False)
def generate(seed, sigma):
    np.random.seed(seed)
    r = 9
    k = np.empty((2 * r + 1, 2 * r + 1))
    for y in range(-r, r + 1):
        for x in range(-r, r + 1):
            k[y + r, x + r] = np.exp(-(x * x + y * y) / (2 * sigma * sigma))
    energy = np.zeros((N, N))
    on = np.zeros((N, N), np.uint8)

    def add(y, x, s):
        for j in range(-r, r + 1):
            for i in range(-r, r + 1):
                energy[(y + j) % N, (x + i) % N] += s * k[j + r, i + r]

    def extreme(value, largest):
        best, by, bx = -1e18 if largest else 1e18, 0, 0
        for y in range(N):
            for x in range(N):
                if on[y, x] == value and (energy[y, x] > best if largest else energy[y, x] < best):
                    best, by, bx = energy[y, x], y, x
        return by, bx

    ones = N * N // 10
    c = 0
    while c < ones:
        y, x = np.random.randint(N), np.random.randint(N)
        if not on[y, x]:
            on[y, x] = 1
            add(y, x, 1.0)
            c += 1
    while True:
        y, x = extreme(1, True)
        on[y, x] = 0
        add(y, x, -1.0)
        v, u = extreme(0, False)
        on[v, u] = 1
        add(v, u, 1.0)
        if v == y and u == x:
            break
    first, energy0 = on.copy(), energy.copy()
    rank = np.zeros((N, N), np.int64)
    for i in range(ones - 1, -1, -1):
        y, x = extreme(1, True)
        on[y, x] = 0
        add(y, x, -1.0)
        rank[y, x] = i
    on[:], energy[:] = first, energy0
    for i in range(ones, N * N):
        y, x = extreme(0, False)
        on[y, x] = 1
        add(y, x, 1.0)
        rank[y, x] = i
    return rank


def main():
    p = np.stack([generate(s, 1.9) for s in (1, 2, 3, 4)], -1)
    p = ((p + 0.5) / (N * N) * 65535 + 0.5).astype('<u2')
    header = struct.pack('<4s7I44x', b'DDS ', 124, 0x100F, N, N, N * 8, 0, 1)
    header += struct.pack('<2I4s5I', 32, 4, b'DX10', 0, 0, 0, 0, 0) + struct.pack('<5I', 0x1000, 0, 0, 0, 0) + struct.pack('<5I', 11, 3, 0, 1, 0)
    assert len(header) == 148
    out = os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', 'game', 'data', 'textures', 'bluenoise.dds')
    open(sys.argv[1] if len(sys.argv) > 1 else out, 'wb').write(header + p.tobytes())


main()
