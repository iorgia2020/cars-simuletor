"""Seamless random patterns for the ground and the roads -> game/data/textures/patterns.dds
red, green: soft clouds; blue: patches with sharp, natural outlines; alpha: fine grain. Every channel covers 0..1 evenly,
so that "smaller than 0.3" is true on 30 % of the surface."""
import os
import struct
import numpy as np

N = 1024
rng = np.random.default_rng(20251)


def spectrum(slope, low, high):  # random picture with given sizes of its features (waves per picture)
    f = np.hypot(*np.meshgrid(np.fft.fftfreq(N) * N, np.fft.fftfreq(N) * N))
    a = np.where((f >= low) & (f <= high), np.maximum(f, 1.0) ** -slope, 0)
    return np.real(np.fft.ifft2(a * np.exp(2j * np.pi * rng.random((N, N)))))


def even(p):  # equal area for every value
    r = np.empty(p.size)
    r[np.argsort(p, axis=None, kind='stable')] = np.linspace(0, 1, p.size)
    return r.reshape(p.shape)


def warped(p, dx, dy):
    y, x = np.mgrid[0:N, 0:N].astype(float)
    x, y = x + dx, y + dy
    xi, yi = np.floor(x).astype(int), np.floor(y).astype(int)
    fx, fy = x - xi, y - yi
    g = lambda a, b: p[(yi + b) % N, (xi + a) % N]
    return (g(0, 0) * (1 - fx) + g(1, 0) * fx) * (1 - fy) + (g(0, 1) * (1 - fx) + g(1, 1) * fx) * fy


unit = lambda p: p / p.std()
r, g = even(spectrum(1.75, 2, 300)), even(spectrum(1.75, 2, 300))
b = spectrum(1.5, 5, 60)
b = even(warped(b, 9 * unit(spectrum(1.6, 8, 200)), 9 * unit(spectrum(1.6, 8, 200))))
a = even(spectrum(0.6, 40, 420))
level = (np.dstack([r, g, b, a]) * 255 + 0.5).astype(np.uint8)
mips = 11
h = np.zeros(37, np.uint32)
h[0], h[1], h[2], h[3], h[4], h[5], h[7] = 0x20534444, 124, 0x1 | 0x2 | 0x4 | 0x8 | 0x1000 | 0x20000, N, N, N * 4, mips
h[19], h[20], h[21], h[27], h[32], h[33], h[35] = 32, 4, 0x30315844, 0x1000 | 0x400000 | 0x8, 28, 3, 1
out = os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', 'game', 'data', 'textures', 'patterns.dds')
with open(out, 'wb') as f:
    f.write(h.tobytes())
    p = level.astype(float)
    for m in range(mips):
        f.write((p + 0.5).astype(np.uint8).tobytes())
        if p.shape[0] > 1:
            p = (p[0::2, 0::2] + p[1::2, 0::2] + p[0::2, 1::2] + p[1::2, 1::2]) / 4
