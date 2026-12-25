"""Tread and sidewall of the tyres -> assets/textures/car_tyre_*.png"""
import os
import numpy as np
from PIL import Image, ImageDraw, ImageFilter, ImageFont

OUT = os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', 'assets', 'textures')


def normal_map(h, metres_x, metres_y, name, wrap_x=True):
    """h: height in metres, x to the right, y down."""
    H, W = h.shape
    dx = (np.roll(h, -1, 1) - np.roll(h, 1, 1)) / (2 * metres_x / W)
    dy = (np.roll(h, -1, 0) - np.roll(h, 1, 0)) / (2 * metres_y / H)
    if not wrap_x:
        dx[:, [0, -1]] = 0
    n = np.dstack([-dx, dy, np.ones_like(h)])
    n /= np.linalg.norm(n, axis=2, keepdims=True)
    Image.fromarray(np.round((n * 0.5 + 0.5) * 255).astype(np.uint8)).save(os.path.join(OUT, name))


# Tread: 1024 wide = 0.30 m across the tyre, 512 high = 0.1325 m (1/16 of the circumference), repeats along y
S = 2
W, H = 1024 * S, 512 * S
im = Image.new('L', (W * 3, H * 3), 255)
d = ImageDraw.Draw(im)


def groove(points, width, value=0):
    for ox in (0,):
        for oy in (-H, 0, H):
            q = [(W + x * W, H + y * H + oy) for x, y in points]
            d.line(q, fill=value, width=int(width * W / 0.30), joint='curve')


for x, w in ((0.285, 0.0100), (0.445, 0.0115), (0.605, 0.0115), (0.755, 0.0055)):  # long grooves in millimetres
    groove([(x, -0.2), (x, 1.2)], w)
for k in range(4):  # shoulder blocks and sipes
    y = k / 4
    groove([(-0.05, y + 0.02), (0.10, y), (0.255, y - 0.06)], 0.0042)
    groove([(0.10, y + 0.125), (0.235, y + 0.08)], 0.0012, 40)
    groove([(0.78, y + 0.06), (0.92, y), (1.05, y - 0.02)], 0.0040)
    groove([(0.315, y + 0.10), (0.395, y + 0.02)], 0.0022, 30)
    groove([(0.475, y + 0.16), (0.545, y + 0.09)], 0.0018, 40)
    groove([(0.63, y + 0.10), (0.72, y + 0.05)], 0.0014, 60)
h = np.array(im.crop((W, H, 2 * W, 2 * H)).filter(ImageFilter.GaussianBlur(2.2)).resize((1024, 512), Image.LANCZOS)).astype(float) / 255
h[0], h[-1] = (h[0] + h[-1]) / 2, (h[0] + h[-1]) / 2
rng = np.random.default_rng(3)
grain = rng.random(h.shape)
normal_map(h * 0.0045 + grain * 0.00005, 0.30, 0.1325, 'car_tyre_n.png', False)
c = 0.10 + 0.90 * h ** 1.3
Image.fromarray(np.round(np.clip(c * (0.93 + 0.07 * grain), 0, 1) * 255).astype(np.uint8)).convert('RGB').save(os.path.join(OUT, 'car_tyre_a.png'))

# Sidewall: 4096 along the whole circumference (2.0 m), 256 from the rim (top) to the shoulder (bottom), 0.090 m
W, H = 4096, 256
im = Image.new('L', (W * 2, H * 2), 90)
d = ImageDraw.Draw(im)
for y, w in ((14, 10), (40, 4), (430, 4), (452, 4), (474, 4)):
    d.rectangle((0, y, W * 2, y + w), fill=150)
for x in range(0, W * 2, 22):
    d.line((x, 392, x + 18, 424), fill=125, width=5)
bold = '/usr/share/fonts/truetype/freefont/FreeSansBoldOblique.ttf'
big, small = ImageFont.truetype(bold, 190), ImageFont.truetype('/usr/share/fonts/truetype/freefont/FreeSansBold.ttf', 74)
for k in range(2):
    d.text((k * W + 1000, 216), 'SPORT  COMPETITION', font=big, fill=215, anchor='mm')
    d.text((k * W + 2900, 170), '285/30 ZR20 (99Y) EXTRA LOAD', font=small, fill=190, anchor='mm')
    d.text((k * W + 2900, 262), 'RADIAL TUBELESS  DOT 1722', font=small, fill=165, anchor='mm')
h = np.array(im.resize((W, H), Image.LANCZOS).filter(ImageFilter.GaussianBlur(0.7))).astype(float) / 255
normal_map(h * 0.0016 + rng.random(h.shape) * 0.00003, 2.0, 0.090, 'car_tyre_side_n.png')
print('ok')
