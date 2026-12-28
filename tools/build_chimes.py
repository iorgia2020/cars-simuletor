"""Two short sounds of the menu, made of struck metal: a coin that is found, and a level or prize that is reached. usage: build_chimes.py"""
import os
import wave

import numpy as np

ROOT = os.path.normpath(os.path.join(os.path.dirname(os.path.abspath(__file__)), '..'))
RATE = 48000


def bell(f, seconds, bright=1.0):
    t = np.arange(int(RATE * seconds)) / RATE
    s = np.zeros_like(t)
    for k, a, d in ((1, 1, 1), (2.004, .45, .7), (2.99, .26 * bright, .45), (4.21, .16 * bright, .30), (5.43, .10 * bright, .20)):
        s += a * np.sin(2 * np.pi * f * k * t) * np.exp(-t / (seconds * .28 * d))
    return s * np.minimum(t / .0015, 1)


def write(name, notes, seconds):
    out = np.zeros(int(RATE * seconds))
    for at, f, loud, long, bright in notes:
        b = bell(f, long, bright) * loud
        i = int(at * RATE)
        out[i:i + len(b)] += b[:len(out) - i]
    echo = np.zeros_like(out)
    for d, g in ((.031, .22), (.047, .17), (.073, .12), (.109, .08)):
        n = int(d * RATE)
        echo[n:] += out[:-n] * g
    out = out + echo
    out *= np.minimum((len(out) - np.arange(len(out))) / (RATE * .05), 1)
    out *= .5 / np.abs(out).max()
    with wave.open(os.path.join(ROOT, *'game/data/sounds'.split('/'), name + '.wav'), 'wb') as w:
        w.setnchannels(1), w.setsampwidth(2), w.setframerate(RATE)
        w.writeframes(np.round(out * 32767).astype('<i2').tobytes())


if __name__ == '__main__':
    write('menu_coin', [(0, 1568, .8, .5, 1.6), (.075, 2349, 1, .7, 1.4)], .8)
    write('menu_level', [(0, 523.25, .7, 1.2, .7), (.11, 659.26, .75, 1.2, .7), (.22, 783.99, .8, 1.3, .7), (.34, 1046.5, 1, 1.6, .9), (.34, 1318.5, .45, 1.6, .7)], 2.0)
