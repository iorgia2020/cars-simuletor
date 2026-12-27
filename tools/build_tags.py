"""Tags for the walls of Athens: names written with a spray can, invented here stroke by stroke. Alpha: how much paint there is. Writes assets/textures/tags_a.png
usage: build_tags.py"""
import os

import numpy as np
from PIL import Image, ImageDraw
from scipy import ndimage as nd

ROOT = os.path.normpath(os.path.join(os.path.dirname(os.path.abspath(__file__)), '..'))
COLUMNS, ROWS, W, H = 4, 8, 512, 256  # must match kTag in shaders/structure.hlsl
# strokes of the letters in a square, y upwards
GLYPH = {'A': [[(0, 0), (.45, 1), (.9, 0)], [(.1, .35), (.85, .42)]], 'Σ': [[(.85, .95), (.05, 1), (.5, .5), (.0, .02), (.9, .05)]], 'K': [[(.05, 1), (.1, 0)], [(.85, 1), (.1, .45), (.9, .0)]], 'O': [[(.5, 1), (.05, .7), (.1, .1), (.6, 0), (.95, .5), (.5, 1)]],
         'R': [[(.05, 0), (.1, 1), (.8, .85), (.1, .45), (.9, 0)]], 'E': [[(.85, 1), (.1, .9), (.05, .1), (.9, 0)], [(.1, .5), (.7, .55)]], 'N': [[(.05, 0), (.1, 1), (.8, 0), (.9, 1)]], 'M': [[(0, 0), (.15, 1), (.5, .35), (.85, 1), (1, 0)]], 'Z': [[(.0, 1), (.9, .95), (.05, .05), (.95, 0)]],
         'T': [[(0, .95), (.95, 1)], [(.5, 1), (.42, 0)]], 'I': [[(.4, 1), (.45, 0)]], 'S': [[(.85, .9), (.3, 1), (.1, .7), (.8, .35), (.6, 0), (.05, .1)]], 'Λ': [[(0, 0), (.45, 1), (.9, 0)]], 'U': [[(.05, 1), (.1, .15), (.5, 0), (.85, .2), (.9, 1)]], 'V': [[(0, 1), (.45, 0), (.95, 1.05)]],
         '*': [[(.2, .3), (.8, .8)], [(.2, .8), (.8, .3)], [(.5, .9), (.5, .2)]], 'P': [[(.1, 0), (.1, 1), (.85, .85), (.75, .5), (.1, .45)]]}
WORDS = ['ΣΤΕΛΛΑ', 'KAOS', 'NIKOS*', 'ZEUS', 'ROKO', 'AERAΣ', 'MEKOS', 'TAΣOΣ', 'ZOI*', 'VENTO', 'PIREAS', 'OMAΣ', 'ERIK', 'SKRAP', 'LUNA', 'KIMA', 'NOTIA', 'AVRA', 'MIKRO', 'ΣKIA', 'TROLEI', 'ZEA*', 'ORAMA', 'PETRA', 'KOΣMOΣ', 'IRIS', 'NERO', 'SOTOS', 'ΛOTOΣ', 'KIPOS', 'ANEMOS', 'SIROS']
WORDS = [w.replace('L', 'Λ').replace('Τ', 'T').replace('Ε', 'E').replace('Α', 'A').replace('Ο', 'O') for w in WORDS]
INK = [(18, 18, 22), (18, 18, 22), (30, 60, 130), (150, 24, 30), (235, 235, 232), (20, 105, 95), (95, 40, 120), (18, 18, 22)]


def curve(points, n=90):  # Catmull-Rom through the points
    p = np.array([points[0]] + points + [points[-1]], float)
    out = []
    for i in range(1, len(p) - 2):
        t = np.linspace(0, 1, n)[:, None]
        a, b, c, d = p[i - 1], p[i], p[i + 1], p[i + 2]
        out.append(0.5 * (2 * b + (c - a) * t + (2 * a - 5 * b + 4 * c - d) * t ** 2 + (3 * b - a - 3 * c + d) * t ** 3))
    return np.vstack(out)


def tag(word, seed):
    r = np.random.default_rng(seed)
    k = 2
    pic = Image.new('L', (W * k, H * k), 0)
    draw = ImageDraw.Draw(pic)
    word = [c for c in word if c in GLYPH]
    step = min(0.86 / len(word), 0.19)
    x, size, slant, pen = 0.5 - step * len(word) / 2, r.uniform(0.42, 0.58), r.uniform(0.05, 0.28), r.uniform(7, 13)
    for i, c in enumerate(word):
        up, big = 0.24 + r.uniform(-0.05, 0.05), size * r.uniform(0.85, 1.2)
        for stroke in GLYPH[c]:
            q = [(x + (px * 0.92 + r.normal(0, 0.03)) * step + slant * py * big * 0.45, up + (py + r.normal(0, 0.035)) * big) for px, py in stroke]
            line = curve(q)
            for j, (px, py) in enumerate(line):
                w = pen * k * (0.85 + 0.3 * np.sin(j / len(line) * np.pi)) * 0.5
                cx, cy = px * W * k, (1 - py) * H * k
                draw.ellipse((cx - w, cy - w, cx + w, cy + w), fill=255)
            if r.random() < 0.22:  # a drop runs down
                px, py = line[-1]
                draw.line((px * W * k, (1 - py) * H * k, px * W * k, (1 - py) * H * k + r.uniform(15, 60) * k), fill=230, width=int(2.4 * k))
        x += step
    if r.random() < 0.5:  # underlined
        line = curve([(0.12, 0.16), (0.5, 0.11 + r.uniform(-0.03, 0.03)), (0.9, 0.17)])
        for px, py in line:
            draw.ellipse((px * W * k - pen * 0.8, (1 - py) * H * k - pen * 0.8, px * W * k + pen * 0.8, (1 - py) * H * k + pen * 0.8), fill=240)
    a = nd.gaussian_filter(np.asarray(pic, np.float32) / 255, 1.5 * k)
    mist = nd.gaussian_filter(a, 7 * k) * (r.random(a.shape) < 0.16)
    a = np.clip(a * 1.25, 0, 1) + mist * 0.7
    return np.clip(a.reshape(H, k, W, k).mean((1, 3)), 0, 1)


def main():
    out = np.zeros((ROWS * H, COLUMNS * W, 4), np.uint8)
    for n, word in enumerate(WORDS[:ROWS * COLUMNS]):
        y, x = n // COLUMNS * H, n % COLUMNS * W
        out[y:y + H, x:x + W, :3] = INK[(n * 5 + n // 8) % len(INK)]
        out[y:y + H, x:x + W, 3] = np.round(tag(word, n + 5) * 255)
    Image.fromarray(out).save(os.path.join(ROOT, 'assets', 'textures', 'tags_a.png'))


if __name__ == '__main__':
    main()
