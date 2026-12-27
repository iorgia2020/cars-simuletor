"""Packs sounds to a quarter of their size for the download: IMA ADPCM in a wave file, read by src/audio/Clip.cpp. Loops stay where they are.
usage: adpcm.py <in.wav> <out.wav>   prints how far the noise lies below the sound"""
import struct
import sys

import numba as nb
import numpy as np

STEPS = np.array([7, 8, 9, 10, 11, 12, 13, 14, 16, 17, 19, 21, 23, 25, 28, 31, 34, 37, 41, 45, 50, 55, 60, 66, 73, 80, 88, 97, 107, 118, 130, 143, 157, 173, 190, 209, 230, 253, 279, 307, 337, 371, 408, 449, 494, 544, 598, 658, 724, 796, 876, 963,
                  1060, 1166, 1282, 1411, 1552, 1707, 1878, 2066, 2272, 2499, 2749, 3024, 3327, 3660, 4026, 4428, 4871, 5358, 5894, 6484, 7132, 7845, 8630, 9493, 10442, 11487, 12635, 13899, 15289, 16818, 18500, 20350, 22385, 24623, 27086, 29794, 32767], np.int64)
MOVES = np.array([-1, -1, -1, -1, 2, 4, 6, 8], np.int64)
BLOCK = 2048  # bytes: 4 for the first sample and its step, then two samples in every byte
SAMPLES = (BLOCK - 4) * 2 + 1


@nb.njit
def encode(x, steps, moves, block, samples):
    blocks = (len(x) + samples - 1) // samples
    out, back = np.zeros(blocks * block, np.uint8), np.zeros(blocks * samples, np.int64)
    place = 0
    for b in range(blocks):
        value = x[min(b * samples, len(x) - 1)]
        at = b * block
        out[at], out[at + 1], out[at + 2] = value & 255, (value >> 8) & 255, place
        back[b * samples] = value
        for i in range(1, samples):
            want = x[min(b * samples + i, len(x) - 1)]
            step, d, code = steps[place], want - value, 0
            if d < 0:
                code, d = 8, -d
            way = step >> 3
            if d >= step:
                code, d, way = code | 4, d - step, way + step
            if d >= step >> 1:
                code, d, way = code | 2, d - (step >> 1), way + (step >> 1)
            if d >= step >> 2:
                code, way = code | 1, way + (step >> 2)
            value = min(max(value - way if code & 8 else value + way, -32768), 32767)
            place = min(max(place + moves[code & 7], 0), 88)
            q = i + 7
            out[at + q // 2] |= code << (4 * (q % 2))
            back[b * samples + i] = value
    return out, back


def pack(data):
    """The bytes of a wave file -> the packed one, noise in dB; None: it stays as it is (not one channel of 16 bits)."""
    if data[:4] != b'RIFF' or data[8:12] != b'WAVE':
        return None
    p, x, loop = 12, None, b''
    while p + 8 <= len(data):
        name, size = data[p:p + 4], struct.unpack('<I', data[p + 4:p + 8])[0]
        body = data[p + 8:p + 8 + size]
        if name == b'fmt ' and struct.unpack('<HHI', body[:8])[:2] != (1, 1):
            return None
        if name == b'smpl':
            loop = data[p:p + 8 + size + (size & 1)]
        if name == b'data':
            x = np.frombuffer(body[:size // 2 * 2], '<i2').astype(np.int64)
        p += 8 + size + (size & 1)
    out, back = encode(x, STEPS, MOVES, BLOCK, SAMPLES)
    noise = 10 * np.log10(((back[:len(x)] - x) ** 2).mean() / max((x ** 2).mean(), 1e-9) + 1e-12)
    form = struct.pack('<4sIHHIIHHHH', b'fmt ', 20, 0x11, 1, 48000, 48000 * BLOCK // SAMPLES, BLOCK, 4, 2, SAMPLES)
    body = b'WAVE' + form + struct.pack('<4sII', b'fact', 4, len(x)) + loop + struct.pack('<4sI', b'data', len(out)) + out.tobytes()
    return b'RIFF' + struct.pack('<I', len(body)) + body, noise


if __name__ == '__main__':
    packed, noise = pack(open(sys.argv[1], 'rb').read())
    open(sys.argv[2], 'wb').write(packed)
    print('%s: %d bytes, noise %.1f dB below the sound' % (sys.argv[1], len(packed), -noise))
