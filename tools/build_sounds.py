"""Makes the sounds of the game from the recordings in assets/sounds: python3 tools/build_sounds.py [name ...]

Loops end where they begin, so they can run for ever. Rolling tyres and wind are noise: they get the measured spectrum of a
recording (without the tones of its engine) and a length that repeats without a seam. The loop points stand in the wave files.
The engine has its own tool: build_engine_sound.py"""
import struct
import subprocess
import sys
from pathlib import Path

import numpy as np
from scipy.ndimage import gaussian_filter1d, median_filter
from scipy.signal import butter, sosfilt, sosfiltfilt

ROOT = Path(__file__).resolve().parent.parent
OUT = ROOT / 'game/data/sounds'
FS = 48000


def load(number, begin=0.0, end=None):
    path = ROOT / f'assets/sounds/{number}.flac'
    raw = subprocess.run(['ffmpeg', '-v', 'error', '-i', str(path), '-ac', '1', '-ar', str(FS), '-f', 'f32le', '-'], capture_output=True, check=True).stdout
    x = np.frombuffer(raw, np.float32).astype(np.float64)
    return x[int(begin * FS):int(end * FS) if end else None]


def high(x, f, order=2):
    return sosfiltfilt(butter(order, f, 'highpass', fs=FS, output='sos'), x)


def low(x, f, order=2):
    return sosfiltfilt(butter(order, f, fs=FS, output='sos'), x)


def loop(x, fade=0.5):
    """The end is mixed into the begin"""
    n = int(fade * FS)
    a = np.linspace(0, np.pi / 2, n)
    y = x[:-n].copy()
    y[:n] = y[:n] * np.sin(a) + x[-n:] * np.cos(a)
    return y


def steady(x, seconds=1.0):
    """Evens out slow changes of the loudness"""
    n = FS // 100
    blocks = np.mean(x[:len(x) // n * n].reshape(-1, n) ** 2, axis=1)
    power = gaussian_filter1d(blocks, seconds * 50, mode='nearest')
    return x * np.sqrt(np.mean(x * x) / (np.interp(np.arange(len(x)) / n - 0.5, np.arange(len(power)), power) + 1e-12))


def noise(x, seconds, seed, tones=True):
    """Noise with the spectrum of a recording. Narrow lines in it belong to the engine and are left out."""
    n = 16384
    w = np.hanning(n)
    power = np.mean([np.abs(np.fft.rfft(x[a:a + n] * w)) ** 2 for a in range(0, len(x) - n, n // 4)], axis=0)
    level = np.log(power + 1e-20)
    if tones:
        level = median_filter(level, 25, mode='nearest')
    level = gaussian_filter1d(level, 3, mode='nearest')
    m = int(seconds * FS)
    f = np.fft.rfftfreq(m, 1 / FS)
    size = np.exp(np.interp(f, np.fft.rfftfreq(n, 1 / FS), level) / 2) * (f > 22)
    r = np.random.default_rng(seed)
    return np.fft.irfft(size * (r.normal(size=len(f)) + 1j * r.normal(size=len(f))), m)


def louder(x, rms=-20.0, peak=-1.0):
    """To a common loudness; short sounds are measured by their peak"""
    y = x * 10 ** (rms / 20) / np.sqrt(np.mean(x * x)) if rms is not None else x * 10 ** (peak / 20) / np.abs(x).max()
    most = np.abs(y).max()
    limit = 10 ** (peak / 20)
    if most > limit:  # round off the few highest peaks instead of making everything quiet
        knee = limit * 0.7
        a = np.abs(y)
        y = np.where(a > knee, np.sign(y) * (knee + (limit - knee) * np.tanh((a - knee) / (limit - knee))), y)
    return y


def ends(x, begin=0.002, end=0.05):
    a, b = int(begin * FS), int(end * FS)
    x = x.copy()
    x[:a] *= np.linspace(0, 1, a)
    x[-b:] *= np.linspace(1, 0, b) ** 2
    return x


def save(name, x, repeat=None):
    """repeat: first and last sample of the part that is repeated"""
    data = (np.clip(x, -1, 1) * 32767).astype('<i2').tobytes()
    chunks = b'fmt ' + struct.pack('<IHHIIHH', 16, 1, 1, FS, FS * 2, 2, 16)
    if repeat:
        chunks += b'smpl' + struct.pack('<I9I6I', 60, 0, 0, 1000000000 // FS, 60, 0, 0, 0, 1, 0, 0, 0, repeat[0], repeat[1] - 1, 0, 0)
    chunks += b'data' + struct.pack('<I', len(data)) + data
    (OUT / f'{name}.wav').write_bytes(b'RIFF' + struct.pack('<I', 4 + len(chunks)) + b'WAVE' + chunks)
    print(f'{name:16s} {len(x) / FS:6.2f} s  rms {20 * np.log10(np.sqrt(np.mean(x * x)) + 1e-9):6.1f} dB  peak {20 * np.log10(np.abs(x).max() + 1e-9):5.1f} dB' + ('  loop' if repeat else ''))


def save_loop(name, x, rms=-20.0):
    x = louder(x, rms)
    save(name, x, (0, len(x)))


# ---------------------------------------------------------------- the sounds

def road():
    save_loop('road_inside', noise(load(566284, 14, 38), 9.7, 1))    # 50 km/h on smooth asphalt, inside
    save_loop('wind_inside', noise(load(521766, 2, 48), 11.3, 2))    # motorway, inside
    x = load(522222, 6.0, 7.5)                                       # a car passes by
    save_loop('road_outside', noise(high(x, 90), 7.9, 3))
    save_loop('road_wet', noise(high(load(334903, 2.5, 16), 700), 8.3, 4))    # cars on a wet street


def scrape():
    """Metal along concrete: the spectrum of the recording and its roughness, long enough to be repeated"""
    x = high(load(188050, 0.30, 1.03), 90)
    y = noise(x, 6.1, 5, False)
    n = FS // 400
    blocks = np.sqrt(np.mean(x[:len(x) // n * n].reshape(-1, n) ** 2, axis=1))
    blocks /= gaussian_filter1d(blocks, 25, mode='nearest')
    r = np.random.default_rng(6)
    rough = np.concatenate([np.roll(blocks, r.integers(len(blocks))) for _ in range(len(y) // (n * len(blocks)) + 1)])[:len(y) // n]
    save_loop('scrape', y * np.interp(np.arange(len(y)) / n, np.arange(len(rough) + 1), np.append(rough, rough[0])) ** 1.4)


def squeal():
    x = high(load(71739, 3.6, 13.4), 280, 4)
    save_loop('squeal', loop(steady(x, 0.5), 0.6))


def gravel():
    save_loop('gravel', loop(steady(high(load(251662, 1.4, 19.0), 60), 1.5), 0.8))


def horn():
    x = high(load(425496, 0.10, 1.60), 150)
    # The tones must go on without a step: the best length of the repeated part is searched
    a, best = int(0.35 * FS), (-2, 0)
    w = int(0.06 * FS)
    first = x[a - w:a]
    for b in range(int(0.75 * FS), int(1.02 * FS)):
        second = x[b - w:b]
        fit = np.dot(first, second) / np.sqrt(np.dot(first, first) * np.dot(second, second))
        if fit > best[0]:
            best = (fit, b)
    b = best[1]
    n = int(0.05 * FS)
    t = np.linspace(0, 1, n)
    x[b - n:b] = x[b - n:b] * (1 - t) + x[a - n:a] * t
    # After the button is released: from the end of the repeated part to the end of the recording
    tail = x[int(1.13 * FS):]
    fits = [np.dot(x[b - w:b], x[c - w:c]) for c in range(int(1.0 * FS), int(1.06 * FS))]
    c = int(1.0 * FS) + int(np.argmax(fits))
    x = np.concatenate([x[:b], x[c:]])
    print(f'horn: repeated part {a / FS:.3f} .. {b / FS:.3f} s, fit {best[0]:.3f}, {len(tail) / FS:.2f} s after it')
    x = ends(louder(x, None, -2), 0.002, 0.08)
    save('horn', x, (a, b))


def indicator():
    x = high(load(545322, 0, 6), 350)
    e = np.abs(x)
    places = []
    k = 0
    while k < len(x) - 2000:
        if e[k] > 0.25 * e.max():
            places.append(k)
            k += int(0.2 * FS)
        k += 1
    clicks = [x[max(p - 150, 0):p + int(0.06 * FS)] for p in places]
    size = [np.abs(c).max() for c in clicks]
    print('indicator: clicks at', ' '.join(f'{p / FS:.2f}' for p in places[:12]), 'peaks', ' '.join(f'{s:.2f}' for s in size[:12]))
    odd, even = clicks[0::2], clicks[1::2]
    pick = lambda group: group[int(np.argsort([np.abs(c).max() for c in group])[len(group) // 2])]
    save('indicator_on', ends(louder(pick(even), None, -3), 0.001, 0.02))
    save('indicator_off', ends(louder(pick(odd), None, -3), 0.001, 0.02))


def crash():
    save('crash_1', ends(louder(high(load(332059), 25), None), 0.001, 0.3))
    save('crash_2', ends(louder(high(load(121622), 25), None), 0.001, 0.2))
    save('crash_3', ends(louder(high(load(446126), 25), None), 0.001, 0.1))


def thunder():
    save('thunder_1', ends(louder(high(load(534023), 20), None), 0.005, 1.0))
    save('thunder_2', ends(louder(high(load(347854), 20), None), 0.005, 1.0))
    save('thunder_far', ends(louder(high(load(242018), 20), None), 0.05, 1.0))


def rain():
    save_loop('rain_outside', loop(steady(high(load(489766, 1, 25), 200), 2), 1.0))
    save_loop('rain_hood', loop(steady(high(load(82366, 0.5, 12), 120), 2), 0.8))
    save_loop('rain_inside', loop(steady(high(load(563294, 0.6, 10.2), 260), 2), 0.8))


def nature():
    save_loop('cicadas', loop(steady(high(load(438977, 17, 50), 1500, 4), 4), 1.5))
    x = load(162215, 27.0, 38.8)
    x = sosfiltfilt(butter(4, [2400, 9000], 'bandpass', fs=FS, output='sos'), x)
    save_loop('crickets', loop(x, 0.8), -22)
    save_loop('waves', loop(low(high(load(162222, 0.5, 60.5), 60), 5200), 2.5))
    save_loop('birds', loop(high(load(573682, 17.0, 50.8), 1300, 4), 1.5), -24)


def starter():
    x = high(load(425493, 0.055, 0.50), 60)
    save('starter', ends(louder(x, None, -2), 0.001, 0.10))


def pops():
    """Single pops and bangs, cut out of recordings of cars that crackle when the driver lifts: pop_1 the softest .. the last one
    the loudest. Every one is another explosion, so a volley never repeats itself"""
    for old in OUT.glob('pop_*.wav'):
        old.unlink()
    found = []
    n = 48
    for number, most in ((457733, 0.30), (873008, 0.42)):
        x = high(load(number), 35)
        sharp = np.abs(high(x, 700))
        e = sharp[:len(x) // n * n].reshape(-1, n).max(axis=1)
        calm = median_filter(e, 201) + 1e-4
        top = [i for i in range(20, len(e) - 20) if e[i] == e[i - 14:i + 15].max() and e[i] > 6 * calm[i] and e[i] > 0.05]
        if number == 873008:
            top = [i for i in top if 4.0 < i * n / FS < 5.6]
        for k, i in enumerate(top):
            first = i
            while first > i - 8 and e[first - 1] > 0.12 * e[i]:
                first -= 1
            begin = first * n - 40
            after = (top[k + 1] * n if k + 1 < len(top) else len(x)) - 260  # ends before the next one
            length = min(after - begin, int(most * FS))
            if length < 0.045 * FS:
                continue
            y = x[begin:begin + length]
            clean = np.abs(x[max(begin - 480, 0):begin]).max() / np.abs(y).max()  # what was still ringing before it
            if clean > 0.5:
                continue
            found.append((float(np.sqrt(np.sum(y[:2400] ** 2))), number, y))
    found.sort(key=lambda q: q[0])
    found = [found[round(k)] for k in np.linspace(0, len(found) - 1, min(len(found), 26))]
    for k, (energy, number, y) in enumerate(found, 1):
        save(f'pop_{k}', ends(louder(y, None), 0.0004, min(0.10, len(y) / FS * 0.5)))
    print(len(found), 'pops', [round(len(q[2]) / FS, 2) for q in found])


def menu():
    """Short, soft and wooden, made here: three damped tones each"""
    def tock(parts, seconds):
        t = np.arange(int(seconds * FS)) / FS
        x = sum(a * np.sin(2 * np.pi * f * t) * np.exp(-t / d) for f, d, a in parts)
        return x * np.minimum(t / 0.0012, 1)
    save('menu_move', ends(louder(tock([(560, 0.011, 1), (1370, 0.006, 0.5), (2450, 0.003, 0.25)], 0.09), None, -8), 0.0005, 0.03))
    n = int(0.055 * FS)
    a = tock([(620, 0.030, 1), (1240, 0.016, 0.45), (2790, 0.006, 0.2)], 0.25)
    b = tock([(930, 0.045, 1), (1860, 0.020, 0.35), (3720, 0.007, 0.12)], 0.25)
    save('menu_accept', ends(louder(np.pad(a, (0, n)) + np.pad(b, (n, 0)), None, -6), 0.0005, 0.06))
    a = tock([(700, 0.026, 1), (1400, 0.012, 0.4)], 0.25)
    b = tock([(467, 0.040, 1), (934, 0.018, 0.4)], 0.25)
    save('menu_back', ends(louder(np.pad(a, (0, n)) + np.pad(b, (n, 0)), None, -7), 0.0005, 0.06))


ALL = [road, scrape, squeal, gravel, horn, indicator, crash, thunder, rain, nature, starter, pops, menu]

if __name__ == '__main__':
    OUT.mkdir(parents=True, exist_ok=True)
    for f in ALL:
        if len(sys.argv) < 2 or f.__name__ in sys.argv[1:]:
            f()
