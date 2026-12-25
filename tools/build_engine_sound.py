"""Cuts the recording of a real BMW M3 (3.0 litre six cylinder with two turbochargers) into engine cycles.

The game plays these cycles in time with its own crankshaft: every cycle is stored with its place in the recording and the
engine speed at that moment. python3 tools/build_engine_sound.py [picture.png]"""
import struct
import subprocess
import sys
from pathlib import Path

import numpy as np
from scipy.ndimage import gaussian_filter1d
from scipy.signal import butter, sosfiltfilt

ROOT = Path(__file__).resolve().parent.parent
FS = 48000
IDLE, PULL, COAST = 0, 1, 2
# kind, begin, end (seconds), engine speed at the begin, slowest and fastest in the part, largest change per second
PARTS = [
    (PULL, 70.10, 84.02, 2110, 1900, 7450, 1500),
    (PULL, 66.42, 69.62, 1920, 1700, 3300, 900),
    (PULL, 4.08, 6.08, 3900, 3600, 7150, 2600),
    (PULL, 6.62, 9.58, 5050, 4700, 7150, 1500),
    (PULL, 1.28, 1.95, 1684, 1500, 2300, 2200),
    (COAST, 57.04, 59.18, 7440, 2200, 7650, 3400),
    (COAST, 61.20, 63.35, 7300, 1700, 7650, 3400),
    (COAST, 63.42, 64.15, [(63.42, 1960), (63.5, 1840), (63.7, 1540), (63.9, 1200), (64.1, 960), (64.25, 920)], 0, 0, 0),  # read from the spectrum
    (COAST, 54.12, 55.42, 7400, 3800, 7650, 3400),
    (COAST, 51.72, 52.92, 7400, 3800, 7650, 3400),
    (COAST, 89.10, 94.40, 6700, 3300, 7000, 1200),
    (COAST, 16.10, 19.90, 5400, 3500, 5600, 900),
    (IDLE, 0.03, 1.06, 742, 700, 790, 60),
    (IDLE, 36.45, 38.20, 830, 780, 880, 120),
    (IDLE, 65.30, 66.22, 700, 660, 760, 120),
]


def load(path):
    raw = subprocess.run(['ffmpeg', '-v', 'error', '-i', str(path), '-ac', '1', '-ar', str(FS), '-f', 'f32le', '-'], capture_output=True, check=True).stdout
    return np.frombuffer(raw, np.float32).astype(np.float64)


def follow(x, begin, lo, hi, per_second):
    """Engine speed every 10 ms: the path through the spectra along which the harmonics of the crankshaft are strongest"""
    n = 8192 if hi > 1000 else 16384
    pad = np.pad(x, n // 2)
    hop = 480
    at = np.arange(0, len(x), hop)
    spectrum = np.log(np.abs(np.fft.rfft(np.stack([pad[a:a + n] * np.hanning(n) for a in at]), n * 2, axis=1)) + 1e-5)
    spectrum -= gaussian_filter1d(spectrum, 40, axis=1)
    step = 10.0 if hi > 1000 else 2.0
    speeds, df = np.arange(lo, hi, step), FS / (2 * n)

    def read(f):
        i = (f / df).astype(int)
        a = f / df - i
        return spectrum[:, i] * (1 - a) + spectrum[:, i + 1] * a

    score = 0
    for k in range(1, 25):  # half orders; the firing order is 3
        weight = 1.0 if k % 6 == 0 else (0.7 if k % 3 == 0 else 0.35)
        score = score + weight * (read(speeds / 60 * k / 2) - 0.6 * read(speeds / 60 * (k / 2 + 0.25)))
    score = np.asarray(score) - np.zeros((len(at), len(speeds)))
    score[0] -= 0.02 * np.abs(speeds - begin)
    m = max(1, int(np.ceil(per_second * hop / FS / step)))
    best, back = score[0].copy(), np.zeros(score.shape, int)
    for t in range(1, len(at)):
        z = np.full((2 * m + 1, len(speeds)), -1e18)
        for s in range(-m, m + 1):
            part = best[max(s, 0):len(speeds) + min(s, 0)] - 0.05 * abs(s)
            z[s + m, max(-s, 0):len(speeds) - max(s, 0)] = part
        c = z.argmax(0)
        back[t] = np.arange(len(speeds)) + c - m
        best = z[c, np.arange(len(speeds))] + score[t]
    path = np.zeros(len(at), int)
    path[-1] = best.argmax()
    for t in range(len(at) - 1, 0, -1):
        path[t - 1] = back[t, path[t]]
    rpm = gaussian_filter1d(speeds[path], 4, mode='nearest')
    return np.interp(np.arange(len(x)), at, rpm)


def low(z, f):
    sos = butter(2, f, fs=FS, output='sos')
    return sosfiltfilt(sos, z.real) + 1j * sosfiltfilt(sos, z.imag)


def alike(x, reference):
    """The colour of the reference: quiet parts of the recording contain more hiss of the microphone than others"""
    def colour(y):
        n = 2048
        w = np.hanning(n)
        power = np.mean([np.abs(np.fft.rfft(y[a:a + n] * w)) ** 2 for a in range(0, len(y) - n, n // 4)], axis=0)
        return gaussian_filter1d(np.log(power + 1e-20), 12, mode='nearest') / 2, np.fft.rfftfreq(n, 1 / FS)
    a, f = colour(x)
    b, _ = colour(reference)
    difference = b - a
    difference -= difference[(f > 40) & (f < 160)].mean()
    difference[f < 160] = 0
    change = np.exp(np.interp(np.fft.rfftfreq(len(x), 1 / FS), f, np.clip(difference, -3, 1)))
    return np.fft.irfft(np.fft.rfft(x) * change, len(x))


def lock(x, rpm, kind):
    """Position of the crankshaft in engine cycles (two turns), corrected with the phase of the strongest harmonic: the
    firing order when the engine pulls, half of it when the throttle is closed"""
    cycles = np.cumsum(rpm / 120 / FS)
    k = {PULL: 6, COAST: 3, IDLE: 12}[kind]
    for f in (12.0, 9.0, 6.0) if kind != IDLE else (3.0, 2.0):
        phase = np.unwrap(np.angle(low(x * np.exp(-2j * np.pi * k * cycles), f)))
        cycles = cycles + gaussian_filter1d(phase, 1200, mode='nearest') / (2 * np.pi * k)
    return cycles


def cycle(p, c, n=384):
    """One engine cycle beginning at the crankshaft position c, below 900 Hz, always with n values"""
    t = np.interp(c + np.arange(n) / n, p['cycles'], np.arange(len(p['x'])))
    i = np.minimum(t.astype(int), len(p['x']) - 2)
    v = p['deep'][i] * (1 - t + i) + p['deep'][i + 1] * (t - i)
    v = v - v.mean()
    return v / (np.sqrt((v * v).sum()) + 1e-12)


def likeness(p, q, turns):
    """How well p fits to q at the same engine speeds when its crankshaft is turned"""
    a, b = max(p['rpm'].min(), q['rpm'].min()), min(p['rpm'].max(), q['rpm'].max())
    if b < a:  # no common speed: the nearest ends
        a = b = (a + b) / 2
    total = 0
    for speed in np.linspace(a, b, 24):
        i = np.clip(np.abs(p['rpm'] - speed).argmin(), 0, len(p['x']) - 1)
        j = np.clip(np.abs(q['rpm'] - speed).argmin(), 0, len(q['x']) - 1)
        c = min(max(p['cycles'][i], p['cycles'][0]), p['cycles'][-1] - 1)
        d = min(max(q['cycles'][j], q['cycles'][0]), q['cycles'][-1] - 1)
        u, v = np.fft.rfft(cycle(p, c)), np.fft.rfft(cycle(q, d))
        k = np.arange(len(u))
        u, v = u * np.exp(-2j * np.pi * k * c), v * np.exp(-2j * np.pi * k * d)  # as if both began at the whole cycle
        total = total + np.array([np.real(np.sum(u * np.exp(-2j * np.pi * k * s) * np.conj(v))) for s in turns]) / 192
    return total / 24


def main():
    source = load(ROOT / 'assets/sounds/415276.flac')
    sos = butter(2, 28, 'highpass', fs=FS, output='sos')
    source = sosfiltfilt(sos, source)
    deep = butter(2, 900, fs=FS, output='sos')
    clean = sosfiltfilt(butter(4, 70, 'highpass', fs=FS, output='sos'), source)  # without the wind of the moving car
    quiet = source[int(36.45 * FS):int(38.20 * FS)]
    parts = []
    for kind, t0, t1, begin, lo, hi, change in PARTS:
        margin = 0.10
        moving = kind == COAST and lo >= 3300 and t0 not in (54.12, 51.72)
        x = (clean if moving else source)[int(max(t0 - margin, 0) * FS):int((t1 + margin) * FS)]
        if kind == IDLE and t0 != 36.45:
            x = alike(x, quiet)
        if isinstance(begin, list):
            rpm = np.interp(max(t0 - margin, 0) + np.arange(len(x)) / FS, *zip(*begin))
        else:
            rpm = follow(x, begin, lo, hi, change)
        cycles = lock(x, rpm, PULL if isinstance(begin, list) else kind)
        speed = gaussian_filter1d(np.gradient(cycles) * 120 * FS, 1200, mode='nearest')
        parts.append(dict(kind=kind, x=x, deep=sosfiltfilt(deep, x), cycles=cycles, rpm=speed, t0=t0))
    # The parts must begin their cycles with the same cylinder: turned by sixths until they agree. Coasting and idling are turned
    # to the pulling engine by any angle, so that the sounds add up when the throttle is half open
    first, turned = {}, {}
    for p in sorted(parts, key=lambda p: (PULL, COAST, IDLE).index(p['kind'])):
        kind = p['kind']
        if kind in first:
            q, turns = first[kind], turned[kind] + np.arange(6) / 6
        else:
            q, turns = first.get(PULL), np.arange(96) / 96
        if q is None:
            fit = np.ones(1)
        else:
            fit = likeness(p, q, turns)
        turn = turns[fit.argmax()]
        p['cycles'] = p['cycles'] + turn
        p['fit'] = fit.max()
        if kind not in first:
            first[kind], turned[kind] = p, turn

    samples, rows, heads = [], [], []
    offset = 0
    for p in sorted(parts, key=lambda p: p['kind']):
        x, c = p['x'], p['cycles']
        first, last = int(np.ceil(c[0])), int(np.floor(c[-1]))
        places = np.interp(np.arange(first, last + 1), c, np.arange(len(x)))
        keep = int(places[0]) - 4 if places[0] > 4 else 0
        x = x[keep:int(places[-1]) + 8]
        places = places - keep
        level = np.array([np.sqrt(np.mean(x[int(a):int(b)] ** 2)) for a, b in zip(places[:-1], places[1:])])
        level = np.exp(gaussian_filter1d(np.log(level), 2, mode='nearest'))
        heads.append((p['kind'], len(rows), len(places) - 1))
        for k in range(len(places) - 1):
            rows.append((offset + places[k], offset + places[k + 1], 120 * FS / (places[k + 1] - places[k]), level[k]))
        samples.append(x)
        offset += len(x)
        print(f"{['idle', 'pull', 'coast'][p['kind']]:5s} from {p['t0']:5.1f} s  {len(places) - 1:4d} cycles  {rows[heads[-1][1]][2]:6.0f} -> {rows[-1][2]:6.0f} rpm  same cylinder {p.get('fit', 1):.2f}")
    x = np.concatenate(samples)
    rms = np.array([r[3] for r in rows])
    scale = 0.9 / np.abs(x).max()
    out = ROOT / 'game/data/sounds/engine.cycles'
    out.parent.mkdir(parents=True, exist_ok=True)
    with open(out, 'wb') as f:
        f.write(struct.pack('<4sIIII', b'GCSC', FS, len(heads), len(rows), len(x)))
        for h in heads:
            f.write(struct.pack('<III', *h))
        for a, b, rpm, level in rows:
            f.write(struct.pack('<ddff', a, b, rpm, level * scale))
        f.write((np.clip(x * scale, -1, 1) * 32767).astype('<i2').tobytes())
    print(f'{len(rows)} cycles, {len(x) / FS:.1f} s, {out.stat().st_size / 1e6:.1f} MB, level {20 * np.log10(rms.min()):.0f} .. {20 * np.log10(rms.max()):.0f} dB')


if __name__ == '__main__':
    main()
