"""Graffiti for the walls of the workshop, painted by this program: letters with outlines, depth and light, a car (our own model), Athens at sunset,
Mykonos with its mills. Alpha: how much paint covers the bricks. Writes assets/textures/murals_a.png
usage: build_murals.py"""
import os
import sys

import numpy as np
from PIL import Image, ImageDraw, ImageFont
from scipy import ndimage as nd

ROOT = os.path.normpath(os.path.join(os.path.dirname(os.path.abspath(__file__)), '..'))
sys.path.insert(0, os.path.join(ROOT, 'tools'))
FONT = '/usr/share/fonts/opentype/inter/InterDisplay-Black.otf'
W, H = 4096, 2048
WALLS = {'back': (0, 0, 4096, 1216), 'left': (0, 1216, 2048, 2048), 'right': (2048, 1216, 4096, 2048)}  # must match kBrick in shaders/place.hlsl
rng = np.random.default_rng(7)


def step(a, b, x):
    t = np.clip((x - a) / (b - a), 0, 1)
    return t * t * (3 - 2 * t)


def cloud(h, w, size, octaves=4, seed=1):  # soft noise, 0..1
    r = np.random.default_rng(seed)
    out, amp, total = np.zeros((h, w), np.float32), 1.0, 0.0
    for _ in range(octaves):
        g = r.random((int(h / size) + 4, int(w / size) + 4)).astype(np.float32)
        z = nd.zoom(g, (h / (g.shape[0] - 3), w / (g.shape[1] - 3)), order=3)[:h, :w]
        out, total = out + amp * z, total + amp
        amp, size = amp * 0.5, max(size / 2, 2)
    out /= total
    return np.clip((out - 0.5) * 1.5 + 0.5, 0, 1)


class Wall:
    def __init__(self, name):
        x0, y0, x1, y1 = WALLS[name]
        self.box = (x0, y0)
        self.h, self.w = y1 - y0, x1 - x0
        self.c, self.a = np.zeros((self.h, self.w, 3), np.float32), np.zeros((self.h, self.w), np.float32)
        self.grain = rng.random((self.h, self.w)).astype(np.float32)

    def paint(self, mask, colour, y0=0, x0=0):  # mask 0..1, colour: one or a picture
        h, w = mask.shape
        ya, yb, xa, xb = max(y0, 0), min(y0 + h, self.h), max(x0, 0), min(x0 + w, self.w)
        if ya >= yb or xa >= xb:
            return
        m = mask[ya - y0:yb - y0, xa - x0:xb - x0]
        k = np.asarray(colour, np.float32)
        k = k[ya - y0:yb - y0, xa - x0:xb - x0] if k.ndim == 3 else k
        s = np.s_[ya:yb, xa:xb]
        a = m + self.a[s] * (1 - m)
        self.c[s] = np.where(a[..., None] > 1e-4, (k * m[..., None] + self.c[s] * (self.a[s] * (1 - m))[..., None]) / np.maximum(a[..., None], 1e-4), self.c[s])
        self.a[s] = a

    def spray(self, mask, colour, y0=0, x0=0, soft=0.35):  # from a can: the edge is made of dots
        h, w = mask.shape
        g = np.random.default_rng(3).random((h, w))
        self.paint(np.clip((mask - g * soft) / (1 - soft), 0, 1) * (mask > 0.02), colour, y0, x0)

    def drops(self, x, y, colour, count, reach, big=9):  # splashes
        d = Image.new('L', (self.w, self.h))
        q = ImageDraw.Draw(d)
        for _ in range(count):
            a, r, s = rng.random() * 6.283, reach * rng.random() ** 1.6, big * rng.random() ** 3 + 1.2
            u, v = x + np.cos(a) * r, y + np.sin(a) * r * 0.8
            q.ellipse((u - s, v - s, u + s, v + s), fill=255)
        self.paint(np.asarray(d, np.float32) / 255, colour)

    def drips(self, x0, x1, y, colour, count, longest):
        d = Image.new('L', (self.w, self.h))
        q = ImageDraw.Draw(d)
        for _ in range(count):
            x, l, s = x0 + (x1 - x0) * rng.random(), longest * (0.15 + 0.85 * rng.random() ** 2), 2.5 + 3 * rng.random()
            y_ = y(x) if callable(y) else y
            q.rectangle((x - s, y_, x + s, y_ + l), fill=255)
            q.ellipse((x - s * 1.5, y_ + l - s, x + s * 1.5, y_ + l + s * 2), fill=255)
        self.paint(np.asarray(d, np.float32) / 255 * 0.92, colour)


def gradient(h, w, stops):
    y = np.linspace(0, 1, h)
    c = np.stack([np.interp(y, [s[0] for s in stops], [s[1][k] for s in stops]) for k in range(3)], 1)
    return np.repeat(c[:, None], w, 1).astype(np.float32)


def burner(wall, text, x0, y0, width, height, fill, deep, halo, seed, overlap=0.10, push=(26, 34), bubble=0.35):
    """A word in fat letters that lean on each other: glow, depth, black outline, gradient, bubbles, light on the edges"""
    r = np.random.default_rng(seed)
    P, S = 150, height * 1.35
    font = ImageFont.truetype(FONT, int(S))
    letters, x = [], 0.0
    for i, ch in enumerate(text):
        w = font.getbbox(ch)[2]
        letters.append((ch, x, w))
        x += w * (1 - overlap)
    scale = width / (x + letters[-1][2] * overlap)
    cw, chh = int(width + 2 * P), int(height + 2 * P)
    yy, xx = np.mgrid[0:chh, 0:cw].astype(np.float32)
    bend = (cloud(chh, cw, 420, 2, seed + 1) - 0.5) * 60, (cloud(chh, cw, 380, 2, seed + 2) - 0.5) * 70
    masks = []
    for i, (ch, lx, lw) in enumerate(letters):
        im = Image.new('L', (int(lw * 1.6), int(S * 1.6)))
        ImageDraw.Draw(im).text((lw * 0.3, S * 0.15), ch, font=font, fill=255)
        im = im.rotate(r.uniform(-9, 9), resample=Image.BICUBIC, center=(lw * 0.8, S * 0.75))
        b = im.getbbox()
        im = im.crop(b)
        grow = r.uniform(0.94, 1.12)
        im = im.resize((max(int(im.width * scale * r.uniform(1.0, 1.10)), 8), int(height * grow)), Image.LANCZOS)
        m = np.zeros((chh, cw), np.float32)
        px, py = int(P + lx * scale), int(P + height * (1 - grow) / 2 + r.uniform(-0.05, 0.05) * height)
        a = np.asarray(im, np.float32) / 255
        ya, xa = max(py, 0), max(px, 0)
        q = a[: chh - ya, : cw - xa]
        m[ya:ya + q.shape[0], xa:xa + q.shape[1]] = q
        soft = height * 0.030
        m = nd.gaussian_filter(m, soft)
        m = nd.map_coordinates(m, [yy + bend[0], xx + bend[1]], order=1)
        masks.append(step(0.40, 0.46, m))  # fatter and round
    union = np.max(masks, 0)
    out = nd.distance_transform_edt(union < 0.5).astype(np.float32)
    ox, oy = int(x0 - P), int(y0 - P)
    unit = height / 420
    wall.spray(1 - step(38 * unit, 74 * unit, out + (cloud(chh, cw, 60, 3, seed + 5) - 0.5) * 26), halo[1], oy, ox)
    wall.paint(1 - step(27 * unit, 30 * unit, out), halo[0], oy, ox)
    # depth: the word pushed back to the lower right
    body = np.zeros_like(union)
    n = int(max(push) * unit)
    for k in range(n, 0, -2):
        body = np.maximum(body, nd.shift(union, (push[1] * unit * k / n, push[0] * unit * k / n), order=0))
    fat = step(-1, 1, 9 * unit - nd.distance_transform_edt(body < 0.5))
    wall.paint(fat.astype(np.float32), (0.02, 0.02, 0.03), oy, ox)
    shade = gradient(chh, cw, [(0, deep[0]), (1, deep[1])]) * (0.80 + 0.35 * step(0.4, 0.6, np.sin((xx + yy) / (15 * unit)) * 0.5 + 0.5))[..., None]
    wall.paint(body, shade, oy, ox)
    for i, m in enumerate(masks):
        d_out, d_in = nd.distance_transform_edt(m < 0.5).astype(np.float32), nd.distance_transform_edt(m >= 0.5).astype(np.float32)
        wall.paint(1 - step(9 * unit, 12 * unit, d_out), (0.015, 0.015, 0.02), oy, ox)
        rows = np.nonzero(m.max(1) > 0.5)[0]
        lo, hi = rows[0], rows[-1]
        t = np.clip((yy - lo) / max(hi - lo, 1) + 0.10 * np.sin(xx / (60 * unit) + i), 0, 1)
        k = np.stack([np.interp(t, [s[0] for s in fill], [s[1][c] for s in fill]) for c in range(3)], -1).astype(np.float32)
        band = step(0.47, 0.50, t) * (1 - step(0.50, 0.53, t))
        k = k * (1 - 0.25 * band[..., None])
        dots = Image.new('L', (cw, chh))
        q = ImageDraw.Draw(dots)
        for _ in range(int(46 * bubble)):  # bubbles in the lower half
            u, v = r.uniform(0, cw), r.uniform(lo + (hi - lo) * 0.45, hi)
            s = r.uniform(5, 30) * unit
            q.ellipse((u - s, v - s, u + s, v + s), fill=255)
            q.ellipse((u - s * .7, v - s * .7, u + s * .7, v + s * .7), fill=120)
        k = np.clip(k + np.asarray(dots, np.float32)[..., None] / 255 * 0.16, 0, 1)
        gy, gx = np.gradient(nd.gaussian_filter(d_in, 2))
        side = (gx * 0.6 + gy * 0.8)
        k = k * (1 - 0.45 * (step(0.2, 0.9, -side) * (1 - step(16 * unit, 34 * unit, d_in)))[..., None])
        k = k + (1 - k) * (0.95 * step(0.35, 0.75, side) * step(9 * unit, 12 * unit, d_in) * (1 - step(17 * unit, 20 * unit, d_in)))[..., None]
        wall.paint(m, k, oy, ox)
    ys = [np.nonzero(body[:, min(c, cw - 1)] > 0.5)[0] for c in range(0, cw)]
    foot = lambda x: (ys[int(np.clip(x - ox, 0, cw - 1))][-1] + oy - 6) if len(ys[int(np.clip(x - ox, 0, cw - 1))]) else 1e4
    wall.drips(x0, x0 + width, foot, (0.02, 0.02, 0.03), int(width / 210), height * 0.45)
    wall.drips(x0, x0 + width, foot, deep[1], int(width / 160), height * 0.55)
    for _ in range(5):  # glints
        u, v = x0 + r.uniform(0.05, 0.95) * width, y0 + r.uniform(0.02, 0.35) * height
        s = r.uniform(26, 48) * unit
        d = Image.new('L', (int(4 * s), int(4 * s)))
        ImageDraw.Draw(d).polygon([(2 * s + np.cos(k * np.pi / 4) * (s * 1.9 if k % 2 == 0 else s * 0.22), 2 * s + np.sin(k * np.pi / 4) * (s * 1.9 if k % 2 == 0 else s * 0.22)) for k in range(8)], fill=255)
        wall.paint(nd.gaussian_filter(np.asarray(d, np.float32) / 255, 1), (1, 1, 1), int(v - 2 * s), int(u - 2 * s))


def clouds(wall, colours, size, seed, low=0.50):  # sprayed clouds behind everything
    for i, c in enumerate(colours):
        n = cloud(wall.h, wall.w, size, 4, seed + i * 7)
        y = np.linspace(0, 1, wall.h)[:, None]
        wall.spray(step(low, low + 0.07, n - 0.25 * np.abs(y - 0.5) ** 2) * 0.95, c)


def poster_car(size, turn, paint):  # our own model, in few colours with black lines
    import build_cards as bc
    s = bc.car(paint, extra=('splitter', 'wing', 'canards', 'skirts'))
    im = np.asarray(bc.picture(s, turn, 7, 30, 0.97, 48, False, size), np.float32) / 255
    bc.standard_paint()
    a = nd.gaussian_filter((im[..., 3] > 0.5).astype(np.float32), 1.0)
    c = np.stack([nd.median_filter(im[..., k], 5) for k in range(3)], -1)
    v = c.max(-1)
    lev = np.floor(np.clip(v * 1.25, 0, 0.999) * 5) / 4
    hue = c / np.maximum(v, 0.03)[..., None]
    p = np.clip(hue * (0.06 + 0.94 * lev[..., None]), 0, 1)
    soft = nd.gaussian_filter(v, 1.6)
    edge = step(0.05, 0.12, np.hypot(nd.sobel(soft, 0), nd.sobel(soft, 1)) / 4)
    p = p * (1 - 0.92 * edge[..., None])
    rim = 1 - step(7, 10, nd.distance_transform_edt(a < 0.5))
    return p, a, rim


def back():
    w = Wall('back')
    clouds(w, [(0.05, 0.20, 0.55), (0.02, 0.55, 0.70), (0.95, 0.42, 0.10)], 700, 11, 0.47)
    # rays of a sun behind the word
    yy, xx = np.mgrid[0:w.h, 0:w.w].astype(np.float32)
    a = np.arctan2(yy - 660, xx - 2050)
    far = np.hypot(yy - 660, xx - 2050)
    w.spray(step(0.15, 0.3, np.sin(a * 22)) * (1 - step(900, 1500, far)) * 0.9, (1.0, 0.78, 0.16))
    burner(w, 'GREECE', 960, 66, 2240, 600, [(0, (0.98, 0.99, 1.0)), (0.40, (0.42, 0.80, 1.0)), (0.55, (0.02, 0.36, 0.86)), (1, (0.03, 0.10, 0.45))], [(0.95, 0.35, 0.05), (0.62, 0.05, 0.06)], [(1, 1, 1), (1.0, 0.72, 0.10)], 21)
    p, m, rim = poster_car(900, 34, (0.75, 0.05, 0.01))
    x, y = 3150, -110
    w.spray((1 - step(120, 520, np.hypot(xx - x - 450, (yy - y - 470) * 1.9))) * 0.95, (0.90, 0.90, 0.94))  # smoke below it
    w.paint(rim, (0.01, 0.01, 0.015), y, x)
    w.paint(m, p, y, x)
    q = Image.new('L', (w.w, w.h))  # a chequered band
    d = ImageDraw.Draw(q)
    for i in range(26):
        for j in range(3):
            if (i + j) % 2 == 0:
                x, y = 90 + i * 34, 40 + j * 34 + 26 * np.sin(i * 0.35)
                d.polygon([(x, y), (x + 34, y + 8), (x + 34, y + 42), (x, y + 34)], fill=255)
    w.paint(np.asarray(q, np.float32) / 255 * 0.95, (0.02, 0.02, 0.02))
    burner(w, 'TURBO', 110, 210, 760, 330, [(0, (1.0, 0.95, 0.30)), (0.5, (1.0, 0.50, 0.05)), (1, (0.85, 0.06, 0.05))], [(0.10, 0.10, 0.14), (0.02, 0.02, 0.05)], [(1, 1, 1), (0.75, 0.10, 0.45)], 33)
    for x, y, c in ((900, 240, (0.95, 0.35, 0.05)), (3000, 220, (0.02, 0.55, 0.85)), (2100, 900, (1, 1, 1)), (500, 820, (0.75, 0.10, 0.45)), (3650, 260, (1.0, 0.8, 0.1))):
        w.drops(x, y, c, 130, 330)
    return w


def left():
    w = Wall('left')
    yy, xx = np.mgrid[0:w.h, 0:w.w].astype(np.float32)
    n = cloud(w.h, w.w, 260, 4, 71)
    sky = gradient(w.h, w.w, [(0, (0.20, 0.06, 0.36)), (0.35, (0.80, 0.16, 0.38)), (0.62, (1.0, 0.52, 0.16)), (0.85, (1.0, 0.82, 0.36)), (1, (0.95, 0.6, 0.2))])
    frame = np.minimum(np.minimum(xx, w.w - xx), np.minimum(yy, (w.h - yy) * 1.3)) + (n - 0.5) * 220
    w.spray(step(30, 110, frame), sky)
    r = np.hypot(xx - 1390, yy - 330)
    w.paint((1 - step(196, 200, r)) * (1 - step(0.55, 0.6, np.sin(yy / 13)) * step(300, 420, yy)), gradient(w.h, w.w, [(0, (1, 0.95, 0.6)), (0.5, (1, 0.8, 0.2)), (1, (1, 0.3, 0.1))]))
    q = Image.new('L', (w.w, w.h))
    d = ImageDraw.Draw(q)
    d.polygon([(120, 700), (330, 520), (560, 470), (900, 440), (1250, 440), (1560, 480), (1700, 560), (1960, 700)], fill=255)
    x0, x1, y = 820, 1330, 440  # the Parthenon
    d.rectangle((x0 - 24, y - 16, x1 + 24, y + 4), fill=255)
    for i in range(8):
        x = x0 + (x1 - x0 - 34) * i / 7
        d.polygon([(x, y - 14), (x + 4, y - 160), (x + 30, y - 160), (x + 34, y - 14)], fill=255)
    d.rectangle((x0 - 14, y - 196, x1 + 14, y - 158), fill=255)
    d.polygon([(x0 - 26, y - 196), ((x0 + x1) / 2, y - 262), (x1 + 26, y - 196)], fill=255)
    rock = np.asarray(q, np.float32) / 255 * step(20, 90, frame)
    w.paint(rock, gradient(w.h, w.w, [(0, (0.10, 0.03, 0.22)), (0.5, (0.16, 0.04, 0.26)), (1, (0.04, 0.02, 0.10))]))
    burner(w, 'ΑΘΗΝΑ', 230, 350, 1560, 330, [(0, (1, 1, 1)), (0.45, (1.0, 0.88, 0.35)), (0.55, (1.0, 0.45, 0.10)), (1, (0.80, 0.05, 0.20))], [(0.02, 0.40, 0.62), (0.02, 0.10, 0.36)], [(1, 1, 1), (0.10, 0.85, 0.90)], 41)
    for x, y, c in ((300, 200, (1, 0.8, 0.2)), (1700, 230, (0.1, 0.85, 0.9)), (1000, 160, (1, 1, 1))):
        w.drops(x, y, c, 110, 260, 7)
    return w


def right():
    w = Wall('right')
    yy, xx = np.mgrid[0:w.h, 0:w.w].astype(np.float32)
    n = cloud(w.h, w.w, 240, 4, 91)
    frame = np.minimum(np.minimum(xx, w.w - xx), np.minimum(yy, (w.h - yy) * 1.3)) + (n - 0.5) * 220
    w.spray(step(30, 110, frame), gradient(w.h, w.w, [(0, (0.02, 0.28, 0.72)), (0.45, (0.25, 0.70, 0.95)), (0.6, (0.85, 0.96, 1.0)), (0.62, (0.02, 0.45, 0.70)), (1, (0.0, 0.18, 0.45))]))
    q, black = Image.new('L', (w.w, w.h)), Image.new('L', (w.w, w.h))
    d, b = ImageDraw.Draw(q), ImageDraw.Draw(black)
    k = np.random.default_rng(5)
    for i in range(26):  # white cubes on the hill
        x, y = 60 + i * 74 + k.uniform(-10, 10), 500 - 90 * np.sin(i / 25 * np.pi) + k.uniform(-20, 20)
        a, h = k.uniform(60, 110), k.uniform(60, 120)
        b.rectangle((x - 4, y - h - 4, x + a + 4, y + 90), fill=255)
        d.rectangle((x, y - h, x + a, y + 90), fill=255)
        b.rectangle((x + a * 0.2, y - h * 0.7, x + a * 0.38, y - h * 0.35), fill=140), b.rectangle((x + a * 0.6, y - h * 0.7, x + a * 0.78, y - h * 0.35), fill=140)
    m0, m1 = np.asarray(q, np.float32) / 255, np.asarray(black, np.float32) / 255
    w.paint((m1 > 0.7).astype(np.float32), (0.02, 0.05, 0.12))
    w.paint(m0 * step(0, 40, frame), gradient(w.h, w.w, [(0, (1, 1, 1)), (1, (0.75, 0.86, 0.96))]))
    w.paint(((m1 > 0.4) & (m1 < 0.7)).astype(np.float32), (0.02, 0.30, 0.80))
    for x, y, s in ((330, 470, 1.0), (640, 440, 0.86), (1640, 460, 1.05)):  # mills
        q = Image.new('L', (w.w, w.h))
        d = ImageDraw.Draw(q)
        d.polygon([(x - 92 * s, y), (x - 74 * s, y - 210 * s), (x + 74 * s, y - 210 * s), (x + 92 * s, y)], fill=255)
        body = np.asarray(q, np.float32) / 255
        w.paint(1 - step(7, 9, nd.distance_transform_edt(body < 0.5)), (0.02, 0.05, 0.12))
        w.paint(body, np.clip(1.0 - 0.35 * step(-10, 90, xx - x)[..., None] * np.array([1, 0.6, 0.3], np.float32), 0, 1))
        q = Image.new('L', (w.w, w.h))
        d = ImageDraw.Draw(q)
        d.polygon([(x - 100 * s, y - 202 * s), (x, y - 330 * s), (x + 100 * s, y - 202 * s)], fill=255)
        hat = np.asarray(q, np.float32) / 255
        w.paint(1 - step(7, 9, nd.distance_transform_edt(hat < 0.5)), (0.02, 0.05, 0.12))
        w.paint(hat, np.stack([0.62 + 0.2 * np.sin(xx / 5), 0.44 + 0.15 * np.sin(xx / 5), 0.22 + 0.08 * np.sin(xx / 5)], -1))
        q = Image.new('L', (w.w, w.h))
        d = ImageDraw.Draw(q)
        cx, cy, R = x + 20 * s, y - 240 * s, 190 * s
        for i in range(12):
            t = i * np.pi / 6 + 0.2
            u = t + 0.30
            d.line((cx, cy, cx + np.cos(t) * R, cy + np.sin(t) * R), fill=255, width=6)
            d.line((cx + np.cos(t) * R, cy + np.sin(t) * R, cx + np.cos(t + np.pi / 6) * R, cy + np.sin(t + np.pi / 6) * R), fill=255, width=3)
        w.paint(np.asarray(q, np.float32) / 255, (0.10, 0.04, 0.03))
        q = Image.new('L', (w.w, w.h))
        d = ImageDraw.Draw(q)
        for i in range(0, 12, 1):
            t = i * np.pi / 6 + 0.2
            d.polygon([(cx + np.cos(t) * R * 0.35, cy + np.sin(t) * R * 0.35), (cx + np.cos(t) * R * 0.96, cy + np.sin(t) * R * 0.96), (cx + np.cos(t + 0.30) * R * 0.80, cy + np.sin(t + 0.30) * R * 0.80)], fill=255)
        w.paint(np.asarray(q, np.float32) / 255 * 0.95, (1, 1, 1))
    burner(w, 'ΜΥΚΟΝΟΣ', 160, 440, 1730, 270, [(0, (1, 1, 1)), (0.42, (0.80, 0.95, 1.0)), (0.55, (0.10, 0.62, 0.95)), (1, (0.02, 0.18, 0.62))], [(0.98, 0.45, 0.55), (0.80, 0.10, 0.40)], [(1, 1, 1), (1.0, 0.85, 0.2)], 53)
    for x, y, c in ((200, 170, (1, 1, 1)), (1850, 200, (1, 0.45, 0.55)), (1100, 140, (1, 0.85, 0.2))):
        w.drops(x, y, c, 110, 260, 7)
    return w


def main():
    out = np.zeros((H, W, 4), np.float32)
    for name, make in (('back', back), ('left', left), ('right', right)):
        w = make()
        worn = cloud(w.h, w.w, 46, 4, 5)  # the paint has come off here and there
        a = np.clip(w.a, 0, 1) * (1 - 0.75 * step(0.88, 0.96, worn)) * (0.93 + 0.07 * w.grain)
        x, y = w.box
        out[y:y + w.h, x:x + w.w, :3], out[y:y + w.h, x:x + w.w, 3] = np.clip(w.c, 0, 1), a
        print(name, flush=True)
    im = Image.fromarray((out * 255 + 0.5).astype('u1'), 'RGBA')
    im.save(os.path.join(ROOT, 'assets', 'textures', 'murals_a.png'))
    brick = Image.new('RGBA', im.size, (188, 184, 174, 255))
    brick.alpha_composite(im)
    brick.convert('RGB').resize((2048, 1024), Image.LANCZOS).save(os.path.join(ROOT, 'out', 'murals.jpg'))


if __name__ == '__main__':
    main()
