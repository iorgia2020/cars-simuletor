"""Signs on the buttons of the BMW M4: drawn here in millimetres, packed into one picture (assets/textures/car_symbols_a.png)."""
import math
import os

import numpy as np
from PIL import Image, ImageDraw, ImageFont

ROOT = os.path.join(os.path.dirname(os.path.abspath(__file__)), '..')
WIDE, HIGH, DENSITY, OVER = 2048, 1024, 17, 4  # pixels of the picture, pixels per millimetre, supersampling
WHITE, RED, GREY = (226, 228, 230), (196, 22, 24), (120, 122, 124)

# Piece of the source model -> sign. Two signs: the piece consists of two separate rectangles
PIECES = {
    # steering wheel
    440: 'horn', 441: 'horn', 347: 'AIRBAG', 444: 'm1', 433: 'm2', 443: 'distance', 515: 'CANCEL', 489: 'RESUME', 516: 'SET', 490: 'LIM', 487: 'minus', 488: 'plus', 393: 'right', 434: 'right',
    406: 'microphone', 413: 'plus', 435: 'minus', 432: 'phone', 436: 'list', 442: 'wheelheat', 412: 'plus', 491: 'minus',
    # stalks
    355: ('right', 'B'), 544: 'C', 543: 'highbeam', 551: 'right', 350: 'drop', 379: 'minus', 389: 'plus', 380: 'OFF', 381: 'AUTO',
    # lights
    566: 'AUTO', 565: 'OFF', 498: 'parklamp', 499: 'lowbeam', 552: 'foglamp', 553: 'highbeam', 550: 'dimmer', 567: 'zero',
    # doors
    365: 'unlock', 568: 'unlock', 369: 'lock', 569: 'lock', 366: 'window', 370: 'window', 556: 'window', 371: 'mirrorside', 372: 'mirrorfold', 368: 'trunk', 367: 'hood', 373: '1', 374: '2',
    375: 'SET', 562: '1', 560: '2', 559: 'SET',
    # middle of the dashboard
    461: 'hazard', 470: 'safety', 378: 'seatheat', 520: 'seatheat', 362: ('defrost', 'MAX'), 426: 'REAR', 425: 'reardefrost', 420: 'airflow', 527: 'airflow', 452: 'AUTO', 532: 'AUTO', 446: 'fan',
    469: 'fan', 472: 'SYNC', 480: 'A/C', 521: 'recirculate', 522: 'MAX', 523: 'A/C', 376: 'MEDIA', 377: 'MODE', 429: 'VOL', 430: 'power', 455: '1', 454: '2', 448: '3', 481: '4', 464: '5',
    466: '6', 524: '7', 528: '8', 357: ('right', 'right'), 497: 'right', 496: 'right',
    # console
    450: 'start', 359: 'parkassist', 421: 'sonar', 422: 'skid', 428: 'startstop', 424: 'OFF', 423: 'exhaust', 360: 'M MODE', 457: 'SETUP', 459: 'hold', 356: ('H', 'AUTO'), 445: 'parkbrake',
    471: 'MEDIA', 465: 'HOME', 467: 'house', 468: 'COM', 533: 'NAV', 534: 'MAP', 475: 'BACK', 531: 'OPTION', 474: 'up', 525: 'up', 529: 'up', 449: 'up', 451: 'up', 456: 'bars', 447: 'P',
    # roof and pillars
    478: 'SOS', 473: 'sunroof', 460: 'lamp', 483: 'lamp', 427: 'lamp', 526: 'lamp', 477: 'noairbag', 479: 'OFF', 482: 'ON', 364: 'AIRBAG', 554: 'AIRBAG',
    # shining sign on the seats, pedals
    437: 'stripe1', 495: 'stripe1', 438: 'stripe2', 492: 'stripe2', 439: 'stripe3', 493: 'stripe3', 335: 'full', 336: 'full', 341: 'full', 343: 'full',
    431: 'throttle', 314: 'brake', 317: 'rest'}
PEDALS = (431, 314, 317)


class Pen:
    """Draws in millimetres on one sign."""

    def __init__(self, w, h):
        self.w, self.h = w, h
        fine = DENSITY * min(1, 20 / max(w, h))  # large things need less
        self.k = fine * OVER
        self.im = Image.new('RGBA', (max(int(round(w * fine)), 4) * OVER, max(int(round(h * fine)), 4) * OVER), (0, 0, 0, 0))
        self.d = ImageDraw.Draw(self.im)
        self.s = min(w, h)
        self.t = max(0.075 * self.s, 0.24)  # width of a line

    def p(self, q):
        return [(x * self.k, y * self.k) for x, y in q]

    def line(self, q, t=None, c=WHITE, closed=False):
        t = t or self.t
        q = list(q) + ([q[0]] if closed else [])
        self.d.line(self.p(q), fill=c + (255,), width=max(int(t * self.k), 1), joint='curve')
        for x, y in q:
            r = t / 2
            self.d.ellipse([(x - r) * self.k, (y - r) * self.k, (x + r) * self.k, (y + r) * self.k], fill=c + (255,))

    def area(self, q, c=WHITE):
        self.d.polygon(self.p(q), fill=c + (255,))

    def ring(self, x, y, r, t=None, c=WHITE, a=0, b=360):
        t = t or self.t
        self.d.arc([(x - r) * self.k, (y - r) * self.k, (x + r) * self.k, (y + r) * self.k], a, b, fill=c + (255,), width=max(int(t * self.k), 1))

    def disc(self, x, y, r, c=WHITE):
        self.d.ellipse([(x - r) * self.k, (y - r) * self.k, (x + r) * self.k, (y + r) * self.k], fill=c + (255,))

    def box(self, x0, y0, x1, y1, r=0.0, c=WHITE, line=None):
        a = [x0 * self.k, y0 * self.k, x1 * self.k, y1 * self.k]
        if line:
            self.d.rounded_rectangle(a, r * self.k, outline=c + (255,), width=max(int(line * self.k), 1))
        else:
            self.d.rounded_rectangle(a, r * self.k, fill=c + (255,))

    def wave(self, x, y0, y1, amp, turns=1.5, t=None, c=WHITE):
        self.line([(x + amp * math.sin(k / 24 * turns * 2 * math.pi), y0 + (y1 - y0) * k / 24) for k in range(25)], t, c)

    def text(self, s, x=None, y=None, w=None, h=None, c=WHITE):
        """Letters as large as fit into w x h around the point."""
        x, y = self.w / 2 if x is None else x, self.h / 2 if y is None else y
        w, h = w or self.w * 0.96, h or self.h * 0.92
        f = ImageFont.truetype(os.path.join(ROOT, 'game', 'data', 'fonts', 'strong.ttf'), 400)
        a = f.getbbox(s, anchor='ls')
        cap = -f.getbbox('H', anchor='ls')[1]
        k = min(w / (a[2] - a[0]), h / cap)
        f = ImageFont.truetype(os.path.join(ROOT, 'game', 'data', 'fonts', 'strong.ttf'), max(int(400 * k * self.k), 6))
        a = f.getbbox(s, anchor='ls')
        self.d.text((x * self.k - (a[0] + a[2]) / 2, y * self.k + cap * k * self.k / 2), s, font=f, fill=c + (255,), anchor='ls')

    def car(self, x, y, w, t=None, c=WHITE, filled=False):
        """Side view, nose to the left; w: length, y: ground."""
        h = w * 0.36
        q = [(0, .22), (.03, .52), (.24, .60), (.38, .98), (.70, .98), (.86, .62), (.98, .56), (1, .22)]
        q = [(x + a * w, y - b * h) for a, b in q]
        if filled:
            self.area(q, c)
        else:
            self.line(q, t, c, True)
        for a in (.2, .8):
            self.disc(x + a * w, y - .16 * h, .10 * w, c)

    def headlamp(self, x, y, r, c=WHITE, flip=False):
        """Reflector seen from the side: opening to the left."""
        m = -1 if flip else 1
        q = [(x, y - r)] + [(x + m * r * 1.35 * math.cos(a), y + r * math.sin(a)) for a in np.linspace(-math.pi / 2, math.pi / 2, 20)] + [(x, y + r)]
        self.line(q, None, c, True)


def draw(name, w, h):
    p = Pen(w, h)
    name = name.strip()
    W, H, s, t = w, h, p.s, p.t
    cx, cy = w / 2, h / 2
    if name == 'full':
        p.box(0, 0, W, H)
    elif name.startswith('stripe'):
        p.box(0, 0, W, H, 0, {'1': (60, 168, 222), '2': (30, 52, 140), '3': (214, 26, 40)}[name[-1]])
    elif name in ('m1', 'm2'):
        p.box(0, 0, W, H, s * 0.22, RED)
        p.text(name.upper(), w=W * 0.62, h=H * 0.44)
    elif name == 'start':
        p.box(0, 0, W, H, s * 0.30, (150, 14, 16))
        for k, x in enumerate(('START', 'STOP', 'ENGINE')):
            p.text(x, y=H * (0.27 + 0.23 * k), w=W * 0.52, h=H * 0.115)
    elif name == 'plus':
        r = min(s * 0.45, 2.4)
        p.line([(cx - r, cy), (cx + r, cy)], max(t, r * .28))
        p.line([(cx, cy - r), (cx, cy + r)], max(t, r * .28))
    elif name == 'minus':
        r = min(W * 0.45, 2.4)
        p.line([(cx - r, cy), (cx + r, cy)], max(min(H * .9, r * .28), .3))
    elif name == 'right':
        r = s * 0.44
        p.area([(cx - r * .75, cy - r), (cx + r * .95, cy), (cx - r * .75, cy + r)])
    elif name == 'up':
        r = s * 0.40
        p.area([(cx - r, cy + r * .55), (cx, cy - r * .65), (cx + r, cy + r * .55)])
    elif name == 'zero':
        p.ring(cx, cy, s * 0.40)
    elif name == 'horn':
        k = s / 10
        p.area([(cx - 4.2 * k, cy - 1.0 * k), (cx - 1.0 * k, cy - 1.0 * k), (cx + 3.2 * k, cy - 3.6 * k), (cx + 3.2 * k, cy + 3.6 * k), (cx - 1.0 * k, cy + 1.0 * k), (cx - 4.2 * k, cy + 1.0 * k)])
        p.line([(cx - 3.4 * k, cy + 1.2 * k), (cx - 2.9 * k, cy + 3.0 * k), (cx - 1.7 * k, cy + 3.0 * k), (cx - 1.4 * k, cy + 1.0 * k)], .7 * k)
        for d in (-2.4, 0, 2.4):
            p.line([(cx + 4.6 * k, cy + d * k), (cx + 6.6 * k, cy + d * 1.5 * k)], .7 * k)
    elif name == 'microphone':
        r = W * 0.22
        p.box(cx - r, H * .04, cx + r, H * .56, r)
        p.ring(cx, H * .40, W * .40, None, WHITE, 0, 180)
        p.line([(cx, H * .67), (cx, H * .90)])
        p.line([(cx - W * .26, H * .92), (cx + W * .26, H * .92)])
    elif name == 'phone':
        r = s * .40
        p.ring(cx + r * .55, cy - r * .55, r * 1.25, r * .42, WHITE, 88, 182)
        p.disc(cx - r * .62, cy - r * .42, r * .34)
        p.disc(cx + r * .42, cy + r * .62, r * .34)
    elif name == 'list':
        for k in range(3):
            y = H * (.18 + .32 * k)
            p.disc(W * .14, y, t * .7)
            p.line([(W * .32, y), (W * .92, y)])
    elif name == 'distance':
        p.car(W * .02, H * .86, W * .46)
        for k in range(3):
            p.line([(W * (.60 + .14 * k), H * .30), (W * (.60 + .14 * k), H * .84)], t * 1.3)
    elif name == 'wheelheat':
        r = W * .36
        p.ring(cx, H * .36, r)
        p.line([(cx - r, H * .36), (cx + r, H * .36)])
        p.line([(cx, H * .36), (cx, H * .36 + r)])
        for k in (-1, 0, 1):
            p.wave(cx + k * W * .26, H * .74, H * .97, W * .05)
    elif name == 'highbeam':
        r = s * .36
        p.headlamp(W * .54, cy, r)
        for k in range(4):
            y = cy + (k - 1.5) * r * .56
            p.line([(W * .04, y), (W * .44, y)])
    elif name in ('lowbeam', 'foglamp'):
        r = s * .36
        p.headlamp(W * .54, cy, r)
        for k in range(3 if name == 'foglamp' else 4):
            y = cy + (k - (1 if name == 'foglamp' else 1.5)) * r * (.72 if name == 'foglamp' else .56)
            p.line([(W * .04, y + r * .28), (W * .44, y - r * .10)])
        if name == 'foglamp':
            p.wave(W * .24, H * .10, H * .92, W * .04)
    elif name == 'parklamp':
        r = H * .24
        for f in (False, True):
            x = cx + (W * .07 if not f else -W * .07)
            m = -1 if f else 1
            p.headlamp(x, cy, r, WHITE, f)
            for a in (-35, 0, 35):
                b = math.radians(a)
                p.line([(x + m * r * 1.8 * math.cos(b), cy + r * 1.7 * math.sin(b)), (x + m * r * 2.5 * math.cos(b), cy + r * 2.3 * math.sin(b))])
    elif name == 'dimmer':
        p.headlamp(W * .42, cy, s * .26)
        for a in range(-60, 61, 30):
            b = math.radians(a)
            p.line([(W * .42 + s * .46 * math.cos(b), cy + s * .40 * math.sin(b)), (W * .42 + s * .60 * math.cos(b), cy + s * .50 * math.sin(b))])
    elif name in ('lock', 'unlock'):
        p.box(cx - s * .34, H * .46, cx + s * .34, H * .94, s * .06)
        x = cx if name == 'lock' else cx + s * .40
        p.ring(x, H * .40, s * .24, t * 1.2, WHITE, 180, 360)
        p.line([(x - s * .24 + t * .6, H * .40), (x - s * .24 + t * .6, H * .50)], t * 1.2)
        if name == 'lock':
            p.line([(x + s * .24 - t * .6, H * .40), (x + s * .24 - t * .6, H * .50)], t * 1.2)
    elif name == 'window':
        p.line([(W * .08, H * .92), (W * .08, H * .60), (W * .36, H * .10), (W * .92, H * .10), (W * .92, H * .92)], None, WHITE, True)
        p.line([(W * .08, H * .60), (W * .92, H * .60)])
        p.line([(W * .60, H * .22), (W * .60, H * .48)])
        p.area([(W * .50, H * .42), (W * .70, H * .42), (W * .60, H * .56)])
    elif name in ('mirrorside', 'mirrorfold'):
        p.box(W * .10, H * .18, W * .56, H * .74, H * .16, WHITE, t)
        p.line([(W * .56, H * .60), (W * .72, H * .86)])
        if name == 'mirrorfold':
            p.ring(W * .66, H * .52, H * .34, None, WHITE, 250, 40)
            p.area([(W * .84, H * .62), (W * .98, H * .62), (W * .90, H * .84)])
        else:
            p.area([(W * .80, H * .22), (W * .96, H * .40), (W * .80, H * .58)])
    elif name == 'trunk':
        p.car(W * .06, H * .94, W * .84)
        p.line([(W * .72, H * .46), (W * .96, H * .10)], t * 1.3)
    elif name == 'hood':
        p.car(W * .10, H * .94, W * .84)
        p.line([(W * .34, H * .52), (W * .06, H * .16)], t * 1.3)
    elif name == 'hazard':
        r = s * .46
        for k, c in ((1.0, RED), (.52, RED)):
            q = [(cx + r * k * math.sin(a), cy + r * .14 - r * k * math.cos(a)) for a in (0, 2 * math.pi / 3, 4 * math.pi / 3)]
            p.line(q, t * 1.25, c, True)
    elif name == 'safety':
        q = [(cx, H * .05), (W * .90, H * .20), (W * .86, H * .62), (cx, H * .96), (W * .14, H * .62), (W * .10, H * .20)]
        p.line(q, None, WHITE, True)
        p.car(W * .24, H * .64, W * .52)
    elif name == 'seatheat':
        p.line([(W * .20, H * .10), (W * .32, H * .66), (W * .70, H * .66)], t * 1.7)
        p.line([(W * .30, H * .84), (W * .72, H * .84)], t * 1.1)
        for k in range(3):
            p.wave(W * (.48 + .18 * k), H * .14, H * .52, W * .035)
    elif name in ('defrost', 'reardefrost'):
        if name == 'defrost':
            q = [(W * .08, H * .80), (W * .20, H * .26)] + [(W * (.20 + .60 * k / 12), H * (.26 - .16 * math.sin(math.pi * k / 12))) for k in range(13)] + [(W * .92, H * .80)]
            p.line(q, None, WHITE, True)
        else:
            p.box(W * .12, H * .12, W * .88, H * .84, H * .08, WHITE, t)
        for k in range(3):
            x = W * (.32 + .18 * k)
            p.wave(x, H * .34, H * .97, W * .03)
    elif name == 'airflow':
        p.disc(W * .60, H * .16, s * .11)
        p.line([(W * .62, H * .34), (W * .60, H * .66), (W * .36, H * .70), (W * .28, H * .94)], t * 1.6)
        p.line([(W * .05, H * .36), (W * .38, H * .36)])
        p.area([(W * .36, H * .26), (W * .52, H * .36), (W * .36, H * .46)])
        p.line([(W * .05, H * .60), (W * .16, H * .78)])
        p.area([(W * .06, H * .80), (W * .24, H * .72), (W * .20, H * .92)])
    elif name == 'fan':
        for k in range(4):
            a = k * math.pi / 2 + .3
            c0, s0 = math.cos(a), math.sin(a)
            r = s * .46
            q = [(.10, 0), (.42, -.34), (.86, -.30), (1.0, .06), (.62, .20)]
            p.area([(cx + r * (x * c0 - y * s0), cy + r * (x * s0 + y * c0)) for x, y in q])
        p.disc(cx, cy, s * .09)
    elif name == 'recirculate':
        p.car(W * .10, H * .96, W * .80)
        p.ring(W * .52, H * .42, H * .13, t * .8, WHITE, 160, 80)
    elif name == 'power':
        p.ring(cx, H * .54, s * .36, None, WHITE, 300, 240)
        p.line([(cx, H * .08), (cx, H * .48)])
    elif name == 'bars':
        for k in range(3):
            x = W * (.24 + .22 * k)
            p.line([(x, H * .84), (x + W * .16, H * .16)], t * 1.7)
    elif name == 'parkassist':
        p.box(W * .02, H * .08, H * .84, H * .92, H * .12, WHITE, t)
        p.text('P', x=H * .46, w=H * .5, h=H * .46)
        p.car(H * 1.02, H * .84, W - H * 1.10)
    elif name == 'sonar':
        p.car(W * .02, H * .92, W * .62)
        for k in range(3):
            p.ring(W * .62, H * .60, W * (.12 + .09 * k), None, WHITE, 320, 40)
    elif name == 'skid':
        p.car(W * .16, H * .52, W * .68)
        for x in (.30, .64):
            p.wave(W * x, H * .60, H * .96, W * .07)
    elif name == 'startstop':
        p.ring(cx, cy, s * .42, None, WHITE, 320, 270)
        p.text('A', w=s * .42, h=s * .36)
        p.area([(cx + s * .02, cy - s * .55), (cx + s * .22, cy - s * .40), (cx + s * .02, cy - s * .26)])
    elif name == 'exhaust':
        for k in range(2):
            y = H * (.36 + .30 * k)
            p.line([(W * .06, y), (W * .46, y)], t * 2.0)
            p.ring(W * .50, y, s * .10)
        for k in range(3):
            p.ring(W * .52, H * .51, W * (.18 + .10 * k), None, WHITE, 318, 42)
    elif name == 'hold':
        p.car(W * .16, H * .74, W * .64)
        p.line([(W * .06, H * .92), (W * .94, H * .92)])
    elif name == 'parkbrake':
        r = s * .30
        p.ring(cx, cy, r)
        p.text('P', w=r * .9, h=r * .95)
        p.ring(cx, cy, r * 1.45, None, WHITE, 135, 225)
        p.ring(cx, cy, r * 1.45, None, WHITE, 315, 45)
    elif name == 'house':
        p.line([(W * .08, H * .50), (cx, H * .10), (W * .92, H * .50)])
        p.line([(W * .22, H * .46), (W * .22, H * .90), (W * .78, H * .90), (W * .78, H * .46)])
    elif name == 'lamp':
        p.headlamp(cx, H * .30, s * .20)
        for a in (-28, 0, 28):
            b = math.radians(90 + a)
            p.line([(cx + s * .34 * math.cos(b), H * .34 + s * .34 * math.sin(b)), (cx + s * .60 * math.cos(b), H * .34 + s * .60 * math.sin(b))])
    elif name == 'sunroof':
        p.disc(cx, cy, s * .16)
        for k in range(8):
            b = k * math.pi / 4
            p.line([(cx + s * .26 * math.cos(b), cy + s * .26 * math.sin(b)), (cx + s * .42 * math.cos(b), cy + s * .42 * math.sin(b))])
    elif name == 'noairbag':
        p.disc(W * .36, H * .22, s * .11)
        p.line([(W * .34, H * .42), (W * .38, H * .74), (W * .60, H * .78), (W * .66, H * .96)], t * 1.5)
        p.ring(W * .62, H * .44, s * .20)
        p.line([(W * .14, H * .06), (W * .88, H * .94)])
    elif name == 'drop':
        r = s * .24
        p.disc(cx, cy + r * .5, r)
        p.area([(cx - r * .92, cy + r * .1), (cx, cy - r * 1.7), (cx + r * .92, cy + r * .1)])
    elif name in ('throttle', 'brake', 'rest'):
        rows = max(int(H / 13), 2)
        for k in range(rows):
            y = H * (k + .5) / rows
            p.box(W * .12, y - 3.0, W * .88, y + 3.0, 3.0, (18, 18, 18))
    else:
        p.text(name)
    return p.im.resize((p.im.width // OVER, p.im.height // OVER), Image.LANCZOS)


def build(sizes, file='car_symbols_a.png', high=HIGH, draw=draw):
    """sizes: name -> (width, height) in millimetres. Returns the places in the picture: name -> (x0, y0, x1, y1), 0 to 1."""
    im = Image.new('RGBA', (WIDE, high), WHITE + (0,))
    gap, out = 8, {}
    top = np.zeros(WIDE, int)  # how far every column is filled
    pictures = {n: draw(n, *s) for n, s in sizes.items()}
    for n, q in sorted(pictures.items(), key=lambda i: -i[1].height):
        w, h = q.width + gap, q.height + gap
        y, x = min((int(top[x:x + w].max()), x) for x in range(0, WIDE - w, 4))
        assert y + h <= high, 'the picture of the signs is full'
        im.paste(q, (x, y))
        top[x:x + w] = y + h
        out[n] = (x / WIDE, y / high, (x + q.width) / WIDE, (y + q.height) / high)
    a = np.array(im).astype(float)  # the colour also stands beside the lines, so that small versions stay clean
    a[..., :3] = np.where(a[..., 3:] < 250, np.where(a[..., 3:] > 0, a[..., :3], np.array(WHITE)), a[..., :3])
    Image.fromarray(a.astype(np.uint8), 'RGBA').save(os.path.join(ROOT, 'assets', 'textures', file))
    return out
