"""Draws the faces of the Greek road signs and the letters for signs with names.
usage: build_roadsigns.py <folder with fonts>
writes assets/textures/roadsigns.png (8 x 8 pictures), assets/textures/signfont.png (distance to the edge of every letter)
and game/data/props/signfont.bin (places and widths of the letters)"""
import os
import struct
import sys

import numpy as np
from PIL import Image, ImageDraw, ImageFont
from scipy import ndimage

ROOT = os.path.normpath(os.path.join(os.path.dirname(os.path.abspath(__file__)), '..'))
CELL, GRID, FINE = 512, 8, 3
RED, BLUE, YELLOW, WHITE, BLACK = (176, 22, 30), (12, 62, 140), (246, 200, 38), (240, 240, 238), (22, 22, 24)


def face(folder, name, size, weight=None):
    f = ImageFont.truetype(os.path.join(folder, name), size)
    if weight:
        f.set_variation_by_axes([weight if (a['name'] if isinstance(a['name'], str) else a['name'].decode()).lower() == 'weight' else a['default'] for a in f.get_variation_axes()])
    return f


class Sign:
    """One picture; places from 0 to 1, to the right and down"""
    def __init__(self, folder, colour=WHITE):
        self.n, self.folder = CELL * FINE, folder
        self.im = Image.new('RGB', (self.n, self.n), colour)
        self.d = ImageDraw.Draw(self.im)

    def poly(self, pts, colour):
        self.d.polygon([(x * self.n, y * self.n) for x, y in pts], fill=colour)

    def disc(self, x, y, r, colour):
        self.d.ellipse([(x - r) * self.n, (y - r) * self.n, (x + r) * self.n, (y + r) * self.n], fill=colour)

    def rect(self, x0, y0, x1, y1, colour, r=0.0):
        self.d.rounded_rectangle([x0 * self.n, y0 * self.n, x1 * self.n, y1 * self.n], r * self.n, fill=colour)

    def line(self, pts, w, colour):
        self.d.line([(x * self.n, y * self.n) for x, y in pts], fill=colour, width=int(w * self.n), joint='curve')
        for x, y in pts:
            self.disc(x, y, w / 2, colour)

    def text(self, s, x, y, height, colour, width=None, font='FiraSansCondensed-Bold.ttf', weight=None):
        size = int(self.n * height * 1.45)
        f = face(self.folder, font, size, weight)
        box = f.getbbox(s)
        im = Image.new('L', (box[2] - box[0] + 8, box[3] - box[1] + 8), 0)
        ImageDraw.Draw(im).text((4 - box[0], 4 - box[1]), s, font=f, fill=255)
        h = int(height * self.n)
        w = int(im.width * h / im.height) if width is None else int(width * self.n)
        im = im.resize((max(w, 1), h), Image.LANCZOS)
        self.im.paste(Image.new('RGB', im.size, colour), (int(x * self.n - im.width / 2), int(y * self.n - im.height / 2)), im)

    def done(self):
        return self.im.resize((CELL, CELL), Image.LANCZOS)


def ring(n, r, turn=0.0):
    a = np.arange(n) * 2 * np.pi / n + turn
    return np.c_[0.5 + np.cos(a) * r, 0.5 + np.sin(a) * r]


def person(s, x, y, h, colour):  # somebody walking
    s.disc(x + 0.02 * h, y - 0.42 * h, 0.075 * h, colour)
    s.line([(x + 0.01 * h, y - 0.27 * h), (x - 0.01 * h, y + 0.03 * h)], 0.13 * h, colour)
    s.line([(x - 0.01 * h, y + 0.03 * h), (x + 0.10 * h, y + 0.22 * h), (x + 0.15 * h, y + 0.46 * h)], 0.075 * h, colour)
    s.line([(x - 0.01 * h, y + 0.03 * h), (x - 0.06 * h, y + 0.25 * h), (x - 0.19 * h, y + 0.44 * h)], 0.075 * h, colour)
    s.line([(x + 0.01 * h, y - 0.27 * h), (x + 0.14 * h, y - 0.12 * h), (x + 0.21 * h, y - 0.02 * h)], 0.055 * h, colour)
    s.line([(x + 0.01 * h, y - 0.27 * h), (x - 0.12 * h, y - 0.13 * h), (x - 0.13 * h, y + 0.02 * h)], 0.055 * h, colour)


def draw(folder):
    cells = {}
    s = Sign(folder)  # stop: the octagon is cut out of the picture by the model
    s.poly(ring(8, 0.5 / np.cos(np.pi / 8) * 0.945, np.pi / 8), RED)
    s.text('STOP', 0.5, 0.5, 0.335, WHITE, 0.78)
    cells[0] = s
    for k, flip in ((1, 1), (2, -1)):
        s = Sign(folder)
        for o in (-0.255, 0.215):
            q = [(-0.18, -0.42), (0.08, -0.42), (0.28, 0), (0.08, 0.42), (-0.18, 0.42), (0.02, 0)]
            s.poly([(0.5 + flip * (x + o + 0.02), 0.5 + y) for x, y in q], RED)
        cells[k] = s
    s = Sign(folder, RED)  # give way
    h = 0.45 * np.sqrt(3) / 0.90
    tri = lambda k: [(0.5 - 0.5 * k, 0.5 - h / 2 + h / 3 * (1 - k)), (0.5 + 0.5 * k, 0.5 - h / 2 + h / 3 * (1 - k)), (0.5, 0.5 + h / 2 - h * 2 / 3 * (1 - k))]
    s.poly(tri(1.10), RED)
    s.poly(tri(0.66), YELLOW)
    cells[3] = s
    s = Sign(folder, BLUE)  # bus stop
    s.rect(0.10, 0.27, 0.90, 0.80, WHITE, 0.03)
    s.rect(0.16, 0.36, 0.84, 0.66, BLACK, 0.04)
    for x in range(5):
        s.rect(0.185 + x * 0.115, 0.395, 0.28 + x * 0.115, 0.515, WHITE, 0.008)
    s.rect(0.765, 0.395, 0.82, 0.60, WHITE, 0.008)
    for x in (0.30, 0.70):
        s.disc(x, 0.665, 0.062, BLACK)
        s.disc(x, 0.665, 0.028, WHITE)
    s.text('ΣΤΑΣΗ', 0.5, 0.155, 0.135, WHITE)
    s.text('BUS STOP', 0.5, 0.90, 0.075, WHITE)
    cells[4] = s
    s = Sign(folder, BLUE)  # crossing
    s.poly([(0.5, 0.10), (0.90, 0.84), (0.10, 0.84)], WHITE)
    for x in range(5):
        s.poly([(0.20 + x * 0.135, 0.80), (0.265 + x * 0.135, 0.80), (0.285 + x * 0.11, 0.70), (0.235 + x * 0.11, 0.70)], BLACK)
    person(s, 0.49, 0.50, 0.42, BLACK)
    cells[5] = s
    s = Sign(folder, BLUE)
    s.text('P', 0.5, 0.5, 0.62, WHITE)
    cells[6] = s
    s = Sign(folder, RED)  # no parking
    s.disc(0.5, 0.5, 0.385, BLUE)
    s.line([(0.21, 0.21), (0.79, 0.79)], 0.105, RED)
    cells[7] = s
    s = Sign(folder, RED)
    s.rect(0.15, 0.41, 0.85, 0.59, WHITE)
    cells[8] = s
    s = Sign(folder, BLUE)
    s.poly([(0.12, 0.42), (0.58, 0.42), (0.58, 0.27), (0.90, 0.5), (0.58, 0.73), (0.58, 0.58), (0.12, 0.58)], WHITE)
    cells[9] = s
    s = Sign(folder, BLUE)
    for k in range(3):
        a = np.radians(np.linspace(20, 105, 16) + 120 * k)
        s.line([(0.5 + 0.27 * np.cos(t), 0.5 + 0.27 * np.sin(t)) for t in a], 0.085, WHITE)
        t = a[-1] + 0.02
        c, e, v = np.array([0.5 + 0.27 * np.cos(t), 0.5 + 0.27 * np.sin(t)]), np.array([np.cos(t), np.sin(t)]), np.array([-np.sin(t), np.cos(t)])
        s.poly([tuple(c + e * 0.11), tuple(c + v * 0.17), tuple(c - e * 0.11)], WHITE)
    cells[10] = s
    s = Sign(folder, (238, 190, 40))  # kiosk
    s.rect(0, 0.44, 1, 0.56, (238, 190, 40))
    s.text('ΠΕΡΙΠΤΕΡΟ', 0.5, 0.5, 0.075, (30, 28, 90))
    cells[11] = s

    def poster(sky, sea, land, title, line, ink):
        s = Sign(folder, sky)
        for k in range(24):  # evening sky over the sea
            t = k / 23
            c = tuple(int(sky[i] * (1 - t) + land[i] * t) for i in range(3))
            s.rect(0, 0.10 + 0.40 * t, 1, 0.12 + 0.42 * t + 0.02, c)
        s.disc(0.62, 0.45, 0.075, (255, 236, 190))
        s.rect(0, 0.52, 1, 1, sea)
        for k in range(14):
            y = 0.54 + 0.030 * k
            w = 0.05 + 0.014 * k
            s.rect(0.62 - w, y, 0.62 + w, y + 0.006, tuple(min(255, int(v * 1.5 + 30)) for v in sea))
        return s, title, line, ink
    for k, (sky, sea, land, title, line, ink) in enumerate((((28, 60, 120), (20, 60, 90), (236, 150, 90), 'ΕΛΛΗΝΙΚΟ\nΚΑΛΟΚΑΙΡΙ', 'Φεστιβάλ μουσικής', WHITE),
                                                            ((240, 226, 198), (60, 110, 130), (244, 206, 150), 'ΘΕΑΤΡΟ\nΚΑΤΩ ΑΠΟ ΤΑ ΑΣΤΡΑ', 'Ιούλιος - Αύγουστος', (40, 34, 60)))):
        s, *_ = poster(sky, sea, land, title, line, ink)
        if k == 0:  # islands
            s.poly([(0.0, 0.525), (0.0, 0.47), (0.10, 0.44), (0.22, 0.47), (0.36, 0.50), (0.44, 0.525)], (44, 54, 84))
            s.poly([(0.66, 0.525), (0.78, 0.49), (0.9, 0.46), (1.0, 0.49), (1.0, 0.525)], (60, 66, 96))
        else:  # columns
            for x in range(6):
                s.rect(0.20 + x * 0.115, 0.36, 0.245 + x * 0.115, 0.70, (232, 220, 196))
                s.rect(0.19 + x * 0.115, 0.345, 0.255 + x * 0.115, 0.365, (240, 230, 208))
            s.rect(0.17, 0.30, 0.845, 0.345, (236, 226, 202))
            s.rect(0.14, 0.70, 0.87, 0.74, (210, 196, 168))
        for i, t in enumerate(title.split('\n')):
            s.text(t, 0.5, 0.15 + 0.075 * i, 0.055, ink)
        s.text(line, 0.5, 0.88, 0.032, WHITE)
        cells[12 + k] = s
    for k in range(13):  # speed limits 10 ... 130
        s = Sign(folder, RED)
        s.disc(0.5, 0.5, 0.375, WHITE)
        t = str((k + 1) * 10)
        s.text(t, 0.5, 0.5, 0.40 if len(t) == 2 else 0.35, BLACK, 0.47 if len(t) == 2 else 0.56)
        cells[16 + k] = s
    rng = np.random.default_rng(1821)
    letters = 'ABEZHIKMNOPTYX'  # number plates only use letters that look the same in both alphabets
    pairs = ['ΥΖ', 'ΙΒ', 'ΖΚ', 'ΝΙ', 'ΧΑ', 'ΒΕ', 'ΤΡ']
    for c in range(4):
        s = Sign(folder, BLACK)
        for r in range(5):
            y0, y1 = r / 5 + 0.004, (r + 1) / 5 - 0.004
            s.rect(0.004, y0, 0.996, y1, (236, 236, 234), 0.012)
            s.rect(0.004, y0, 0.090, y1, (16, 50, 150), 0.012)
            s.text('GR', 0.047, y1 - 0.045, 0.036, WHITE, 0.055)
            for a in range(12):
                t = a * np.pi / 6
                s.disc(0.047 + 0.022 * np.cos(t), y0 + 0.062 + 0.022 * np.sin(t), 0.0036, (250, 205, 20))
            text = ''.join(rng.choice(list(letters), 3)) + '-' + str(rng.integers(1000, 9999))
            s.text(text, 0.545, (y0 + y1) / 2, 0.125, BLACK, 0.84)
        cells[32 + c] = s
    sheet = Image.new('RGB', (CELL * GRID, CELL * GRID), (120, 122, 124))
    for k, s in cells.items():
        sheet.paste(s.done(), (k % GRID * CELL, k // GRID * CELL))
    return sheet


GLYPHS = ('ΑΒΓΔΕΖΗΘΙΚΛΜΝΞΟΠΡΣΤΥΦΧΨΩΆΈΉΊΌΎΏΪΫαβγδεζηθικλμνξοπρσςτυφχψωάέήίόύώϊϋΐΰ'
          'ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyzéèëïöüçñ0123456789.,:;-–/()\'"’&!?+°%€*#@·')
ARROWS = '↑→←↗↖'


def letters(folder):
    """Signed distance fields: sharp letters at every distance"""
    em, fine, spread, size = 58, 6, 7, 1024
    f = face(folder, 'Commissioner.ttf', em * fine, 640)
    up, down = f.getmetrics()
    items = []
    for ch in GLYPHS + ARROWS:
        pad = spread * fine
        if ch in ARROWS:  # drawn here: the font has none
            n = em * fine
            im = Image.new('L', (n + 2 * pad, n + 2 * pad), 0)
            a = {'↑': 0, '→': 90, '←': -90, '↗': 45, '↖': -45}[ch]
            q = np.array([(-0.085, 0.42), (0.085, 0.42), (0.085, -0.08), (0.30, 0.12), (0.30, -0.10), (0, -0.42), (-0.30, -0.10), (-0.30, 0.12), (-0.085, -0.08)])
            c, s = np.cos(np.radians(a)), np.sin(np.radians(a))
            q = np.c_[q[:, 0] * c - q[:, 1] * s, q[:, 0] * s + q[:, 1] * c] * n + n / 2 + pad
            ImageDraw.Draw(im).polygon([tuple(p) for p in q], fill=255)
            box = (0, -int(n * 0.86), n, n - int(n * 0.86))  # as if it stood on the line
            advance = 1.04
        else:
            box = f.getbbox(ch, anchor='ls')
            im = Image.new('L', (box[2] - box[0] + 2 * pad, box[3] - box[1] + 2 * pad), 0)
            ImageDraw.Draw(im).text((pad - box[0], pad - box[1]), ch, font=f, fill=255, anchor='ls')
            advance = f.getlength(ch) / (em * fine)
        a = np.asarray(im) > 127
        d = ndimage.distance_transform_edt(a) - ndimage.distance_transform_edt(~a)
        h, w = d.shape
        h2, w2 = -(-h // fine), -(-w // fine)
        d = np.pad(d, ((0, h2 * fine - h), (0, w2 * fine - w)), mode='edge')
        d = d.reshape(h2, fine, w2, fine).mean((1, 3)) / fine / spread  # -1 ... 1
        items.append((ch, np.clip(d * 0.5 + 0.5, 0, 1), box[0] - pad, box[1] - pad, advance))
    sheet, x, y, row = np.zeros((size, size), np.float32), 1, 1, 0
    records = []
    for ch, d, left, top, advance in sorted(items, key=lambda i: -i[1].shape[0]):
        h, w = d.shape
        if x + w + 1 > size:
            x, y, row = 1, y + row + 1, 0
        assert y + h + 1 <= size, 'the letters do not fit'
        sheet[y:y + h, x:x + w] = d
        e = em * fine
        records.append((ord(ch), advance, left / e, -top / e, (left + w * fine) / e, -(top + h * fine) / e, x / size, y / size, (x + w) / size, (y + h) / size))
        x, row = x + w + 1, max(row, h)
    records.append((32, 0.25, 0, 0, 0, 0, 0, 0, 0, 0))
    records.sort()
    return Image.fromarray(np.round(sheet * 255).astype(np.uint8)), records, spread / em


def main():
    folder = sys.argv[1]
    textures = os.path.join(ROOT, 'assets', 'textures')
    draw(folder).save(os.path.join(textures, 'roadsigns.png'), optimize=True)
    sheet, records, spread = letters(folder)
    sheet.save(os.path.join(textures, 'signfont.png'), optimize=True)
    out = os.path.join(ROOT, 'game', 'data', 'props')
    os.makedirs(out, exist_ok=True)
    with open(os.path.join(out, 'signfont.bin'), 'wb') as f:
        f.write(struct.pack('<If', len(records), spread) + b''.join(struct.pack('<I9f', *r) for r in records))
    print('%d letters, distance up to %.3f of the height of the font' % (len(records), spread))


if __name__ == '__main__':
    main()
