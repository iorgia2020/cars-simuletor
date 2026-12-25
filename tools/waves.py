"""Seamless waves of the sea -> game/data/textures/waves.dds (RGBA16F-like data in RGBA16_SNORM: slope x, slope z, height, slope squared).
Built from a wave spectrum with a main wind direction. The fourth channel keeps the roughness that gets lost in small mip levels."""
import os
import struct
import numpy as np

N, SIZE = 512, 64.0  # pixels, metres
rng = np.random.default_rng(77)
k1 = np.fft.fftfreq(N, SIZE / N) * 2 * np.pi
kx, kz = np.meshgrid(k1, k1)
k = np.hypot(kx, kz)
k[0, 0] = 1
wind = np.array([0.86, 0.51])
c = (kx * wind[0] + kz * wind[1]) / k
peak = 2 * np.pi / 22.0
power = np.exp(-1.25 * (peak / k) ** 2) / k ** 4 * (0.25 + 0.75 * np.maximum(c, 0) ** 2 + 0.12 * np.maximum(-c, 0)) * np.exp(-(k * 0.03) ** 2)
power[0, 0] = 0
spectrum = np.sqrt(power) * np.exp(2j * np.pi * rng.random((N, N)))
height = np.fft.ifft2(spectrum)
sx, sz = np.real(np.fft.ifft2(1j * kx * spectrum)), np.real(np.fft.ifft2(1j * kz * spectrum))
height = np.real(height)
rms = np.sqrt((sx ** 2 + sz ** 2).mean())
sx, sz, height = sx / rms * 0.16, sz / rms * 0.16, height / rms * 0.16  # root mean square slope 0.16: moderate wind
print('height %.3f m rms, slope %.2f largest' % (height.std(), np.abs(sx).max()))
level = np.dstack([sx, sz, height / 2, sx ** 2 + sz ** 2])
mips = 10
h = np.zeros(37, np.uint32)
h[0], h[1], h[2], h[3], h[4], h[5], h[7] = 0x20534444, 124, 0x1 | 0x2 | 0x4 | 0x8 | 0x1000 | 0x20000, N, N, N * 8, mips
h[19], h[20], h[21], h[27], h[32], h[33], h[35] = 32, 4, 0x30315844, 0x1000 | 0x400000 | 0x8, 13, 3, 1
out = os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', 'game', 'data', 'textures', 'waves.dds')
with open(out, 'wb') as f:
    f.write(h.tobytes())
    p = level
    for m in range(mips):
        f.write(np.round(np.clip(p, -1, 1) * 32767).astype('<i2').tobytes())
        if p.shape[0] > 1:
            p = (p[0::2, 0::2] + p[1::2, 0::2] + p[0::2, 1::2] + p[1::2, 1::2]) / 4
