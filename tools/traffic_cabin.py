"""Cabins for the simple cars whose models had only a black lump instead of a dashboard. Every car gets its own: dashboard, vents, radio, heater,
console, levers, door cards, steering wheel, pedals, carpet, and seats where the model had blocks. The body of the car is measured with rays, so that
everything ends at its walls."""
import os

import numpy as np
from PIL import Image, ImageDraw, ImageFont

import raytrace
from meshkit import Mesh, rounded, turn, unit

S2 = lambda x, a, b: (lambda t: t * t * (3 - 2 * t))(np.clip((np.asarray(x, float) - a) / (b - a), 0, 1))
CHROME, ALU, GLOSS, PLASTIC, RUBBER = 'c:c8cacd:12:1', 'c:a9abb0:32:1', 'c:0b0b0c:10:0', 'c:26272a:60:0', 'c:161617:85:0'

# look of the cabins. dash, lower, strip, insert of the doors, seats (outside, middle), carpet, lining of the levers; then what is fitted
STYLE = {
    'c3': dict(floor=.27, dash='303238', lower='4b4e55', strip=ALU, door='4a5068', seat=('33353c', '4d587a'), carpet='222327', vent='oval', wheel=(3, 0), badge='citroen', stack=('radio_rd', 'knobs'), lever='H5', build=1),
    'micra': dict(floor=.30, dash='2a2b2e', lower='3c3d41', strip=GLOSS, door='3f4147', seat=('2b2c30', '474a54'), carpet='1d1e20', vent='round', wheel=(3, 1), badge='nissan', stack=('radio_nissan', 'clima_round'), lever='H5', build=1),
    'leon': dict(floor=.27, dash='1c1d1f', lower='242528', strip=ALU, door='2b2c30', seat=('232428', '2e3036'), carpet='161719', vent='rect', wheel=(3, 1), badge='seat', stack=('screen_seat', 'clima_digital'), lever='H6', build=0, stitch='c:b01818:70:0'),
    'a2': dict(floor=.30, dash='2c2e33', lower='6d6e70', strip=ALU, door='7a7b7c', seat=('4a4b50', '5d5f66'), carpet='2b2c2f', vent='rect', wheel=(4, 0), badge='audi', stack=('radio_symphony', 'clima_digital'), lever='H5', build=0),
    'gran': dict(floor=.27, dash='1f2022', lower='2b2c2f', strip='c:4a2f1d:22:0', door='8b745a', seat=('8b745a', '9a8268'), carpet='1a1a1c', vent='rect', wheel=(3, 1), badge='bmw', stack=('radio_bmw', 'clima_digital'), lever='AUTO', build=1, tablet='screen_bmw'),
    'minis': dict(floor=.31, dash='1d1e20', lower='26272a', strip=GLOSS, door='34363b', seat=('202124', '3d4048'), carpet='151617', vent='round', wheel=(3, 1), badge='mini', stack=('mini', 'toggles'), lever='H6', build=1, stitch='c:8d9096:70:0'),
    'tt': dict(floor=.22, dash='1b1c1e', lower='232427', strip=ALU, door='6e3f22', seat=('6e3f22', '7c4a2a'), carpet='141416', vent='trio', wheel=(3, 1), badge='audi', stack=('radio_concert', 'clima_round'), lever='H6', build=0, flat=1),
    'beetle': dict(floor=.25, dash='2b2c2f', lower='8a8171', strip='paint', door='a0957f', seat=('a0957f', 'aba08b'), carpet='2a2a2c', vent='round', wheel=(4, 0), badge='vw', stack=('radio_vw', 'knobs'), lever='H5', build=0, vase=1),
    'patrol': dict(floor=.42, dash='3a3936', lower='56534c', strip='c:4b4841:55:0', door='6a665c', seat=('55524a', '696459'), carpet='2d2c29', vent='rect', wheel=(4, 0), badge='nissan', stack=('radio_nissan', 'knobs'), lever='H5', build=0, grab=1, second=1),
    'wrangler': dict(floor=.55, dash='2f302f', lower='3a3b39', strip='c:3a3b39:55:0', door='3a3b39', seat=('4a4437', '5b5443'), carpet='232322', vent='round', wheel=(4, 0), badge='jeep', stack=('radio_jeep', 'knobs'), lever='H5', build=1, grab=1, second=1, flatdash=1),
    'niro': dict(floor=.36, dash='232427', lower='232427', strip=GLOSS, door='36383d', seat=('26272a', '303236'), carpet='1b1b1c', vent='rect', wheel=(3, 1), badge='audi', stack=('radio_nissan', 'knobs'), lever='AUTO', build=0, doors=1),
    'etron': dict(floor=.47, dash='1b1c1e', lower='b3a68f', strip=ALU, door='b3a68f', seat=('b3a68f', 'bfb29b'), carpet='1b1b1c', vent='wide', wheel=(3, 1), badge='audi', stack=('screen_mmi', 'screen_clima'), lever='AUTO', build=0),
}
SEATS = {'leon': 5000, 'a2': 5000, 'tt': 5000, 'beetle': 5000, 'patrol': 5000, 'etron': 4000}  # modelled seats stay and get their colour; pieces with more triangles than this


def colour(hex_, rough=62, metal=0):
    return hex_ if ':' in hex_ or hex_ == 'paint' else 'c:%s:%d:%d' % (hex_, rough, metal)


# ---------------------------------------------------------------- the picture with all signs
TILES, SHEET = {}, 1024


ENGINES = {'c3': '1.4i 8V', 'micra': '1.2 DIG-S', 'leon': '1.4 TSI', 'a2': '1.4 16V', 'gran': 'TwinPower', 'mini': 'COOPER S', 'niro': 'GDi HYBRID', 'tt': '2.0 TFSI', 'beetle': '2.0', 'ccc': 'TURBO', 'etron': 'e-tron',
           'tesla': 'T E S L A', 'patrol': 'TURBO 24V', 'jeep': '4.0 LITER'}


def layout():
    x, y, high = 0, 0, 0
    for name, w, h in ([('screen_' + n, 256, 144) for n in ('seat', 'bmw', 'mmi', 'tesla', 'benz', 'kia', 'clima')] + [('mini', 192, 192), ('radio_rd', 256, 96), ('radio_nissan', 256, 96), ('radio_symphony', 256, 96), ('radio_bmw', 256, 96),
                       ('radio_concert', 256, 96), ('radio_vw', 256, 96), ('radio_jeep', 256, 96), ('clima_digital', 256, 72), ('dial_temp', 96, 96), ('dial_fan', 96, 96), ('dial_way', 96, 96)] +
                       [('badge_' + n, 96, 96) for n in ('citroen', 'nissan', 'seat', 'audi', 'bmw', 'mini', 'vw', 'jeep')] + [(n, 64, 64) for n in ('H5', 'H6', 'AUTO', '4x4', 'hazard', 'lock', 'esp', 'heat', 'ac', 'rear', 'fog', 'light', 'win', 'engine', 'air', 'vol', 'set', 'phone')] +
                       [('airbag', 128, 32), *[('eng_' + n, 128, 32) for n in ENGINES], ('jeep_bar', 192, 48), ('white', 16, 16)]):
        if x + w > SHEET:
            x, y, high = 0, y + high + 2, 0
        TILES[name] = (x, y, w, h)
        x, high = x + w + 2, max(high, h)
    assert y + high <= SHEET, y + high


layout()


def picture(path):
    big = 2
    im = Image.new('RGB', (SHEET * big,) * 2, (14, 14, 15))
    d = ImageDraw.Draw(im)
    font = lambda s, bold=True: ImageFont.truetype('/usr/share/fonts/truetype/dejavu/DejaVuSans%s.ttf' % ('-Bold' if bold else ''), int(s * big))
    W, G, R, B = (222, 224, 226), (120, 122, 126), (206, 40, 30), (70, 150, 230)

    def spot(name):
        x, y, w, h = [k * big for k in TILES[name]]
        return x, y, w, h

    def text(name, u, v, s, size, c=W, a='mm', bold=True):
        x, y, w, h = spot(name)
        d.text((x + u * w, y + v * h), s, font=font(size, bold), fill=c, anchor=a)

    def rect(name, u0, v0, u1, v1, c, r=0.0, line=None, wide=1):
        x, y, w, h = spot(name)
        d.rounded_rectangle([x + u0 * w, y + v0 * h, x + u1 * w, y + v1 * h], r * h, fill=c, outline=line, width=int(wide * big))

    def disc(name, u, v, r, c=None, line=None, wide=1):  # r: part of the height
        x, y, w, h = spot(name)
        d.ellipse([x + u * w - r * h, y + v * h - r * h, x + u * w + r * h, y + v * h + r * h], fill=c, outline=line, width=int(wide * big))

    def lines(name, pts, c=W, wide=2):
        x, y, w, h = spot(name)
        d.line([(x + u * w, y + v * h) for u, v in pts], fill=c, width=int(wide * big), joint='curve')

    def road_map(name, u0, v0, u1, v1, land=(34, 40, 48), way=(96, 104, 116)):
        x, y, w, h = spot(name)
        box = [int(x + u0 * w), int(y + v0 * h), int(x + u1 * w), int(y + v1 * h)]
        m = Image.new('RGB', (box[2] - box[0], box[3] - box[1]), land)
        q, r = ImageDraw.Draw(m), np.random.default_rng(len(name))
        a, b = m.size
        q.polygon([(0, b), (0, b * .72), (a * .22, b * .8), (a * .34, b)], fill=(24, 52, 82))
        for _ in range(16):
            p = r.random((2, 2)) * [a, b]
            e = p[1] - p[0]
            q.line([tuple(p[0] - e * 2), tuple(p[1] + e * 2)], fill=way, width=big * int(r.integers(1, 3)))
        p = [(a * .5, b), (a * .5, b * .62), (a * .62, b * .44), (a * .6, b * .2), (a * .75, 0)]
        q.line(p, fill=(60, 140, 240), width=4 * big, joint='curve')
        q.polygon([(a * .5, b * .56), (a * .47, b * .68), (a * .53, b * .68)], fill=(250, 250, 250))
        im.paste(m, box[:2])
    # screens
    n = 'screen_seat'
    rect(n, 0, 0, 1, 1, (16, 17, 20))
    road_map(n, .20, .14, .80, 1)
    for i, s in enumerate(('RADIO', 'MEDIA', 'PHONE', 'VOICE')):
        text(n, .10, .2 + i * .2, s, 11)
    for i, s in enumerate(('NAV', 'TRAFFIC', 'CAR', 'SETUP')):
        text(n, .90, .2 + i * .2, s, 11)
    text(n, .5, .07, '12:40      27°C', 11)
    n = 'screen_bmw'
    rect(n, 0, 0, 1, 1, (12, 14, 18))
    road_map(n, .36, .12, 1, 1)
    for i, s in enumerate(('Media', 'Radio', 'Telephone', 'Navigation', 'Office', 'Settings')):
        if i == 3:
            rect(n, 0, .135 + i * .14, .35, .255 + i * .14, (170, 74, 20))
        text(n, .03, .195 + i * .14, s, 13, a='lm', bold=False)
    text(n, .03, .06, 'iDrive', 11, G, 'lm')
    text(n, .97, .06, '12:40', 12, W, 'rm')
    n = 'screen_mmi'
    rect(n, 0, 0, 1, 1, (8, 9, 11))
    for i, (s, c) in enumerate((('Radio', (200, 60, 40)), ('Media', (220, 150, 40)), ('Phone', (70, 170, 90)), ('Nav', (60, 130, 220)), ('Car', (150, 150, 158)), ('Charge', (40, 170, 180)), ('Sound', (170, 90, 190)), ('Setup', (110, 116, 126)))):
        u, v = .18 + (i % 4) * .22, .33 + (i // 4) * .38
        rect(n, u - .06, v - .13, u + .06, v + .08, c, .04)
        text(n, u, v + .16, s, 10, bold=False)
    text(n, .92, .06, '12:40', 11, W, 'rm')
    n = 'screen_clima'
    rect(n, 0, 0, 1, 1, (8, 9, 11))
    text(n, .15, .4, '21.5', 26, bold=False), text(n, .85, .4, '21.5', 26, bold=False), text(n, .5, .3, 'AUTO', 15, B), text(n, .5, .6, 'A/C     SYNC     MAX', 10, G)
    rect(n, .3, .8, .7, .83, B)
    n = 'screen_tesla'
    rect(n, 0, 0, 1, 1, (232, 233, 235))
    road_map(n, .33, 0, 1, .88, (222, 226, 224), (250, 250, 250))
    text(n, .16, .17, '0', 24, (30, 30, 32), bold=False), text(n, .16, .27, 'KM/H', 8, (90, 90, 94)), text(n, .05, .05, 'P R N D', 9, (60, 60, 64), 'lm'), text(n, .16, .35, '412 km', 8, (60, 120, 70))
    rect(n, .10, .42, .22, .78, (150, 154, 160), .08), rect(n, .115, .50, .205, .58, (40, 44, 50), .02), rect(n, .115, .68, .205, .73, (40, 44, 50), .02)
    rect(n, 0, .88, 1, 1, (245, 245, 246))
    text(n, .5, .94, '‹  21.0°  ›', 11, (40, 40, 44))
    n = 'screen_benz'
    rect(n, 0, 0, 1, 1, (9, 10, 13))
    road_map(n, 0, .12, 1, .86)
    text(n, .04, .06, 'COMAND', 10, W, 'lm'), text(n, .96, .06, '12:40', 10, W, 'rm'), text(n, .5, .93, 'Navi    Radio    Media    Tel    System', 10, W)
    n = 'screen_kia'
    rect(n, 0, 0, 1, 1, (10, 12, 16))
    road_map(n, 0, .13, .62, 1)
    text(n, .81, .25, 'ENERGY', 11, B), text(n, .81, .45, '4.1', 26, bold=False), text(n, .81, .6, 'L/100km', 9, G), text(n, .81, .8, 'EV 38 km', 12, (90, 200, 120)), text(n, .03, .065, '12:40', 11, W, 'lm')
    n = 'mini'
    disc(n, .5, .5, .5, (10, 11, 13)), disc(n, .5, .5, .47, None, (225, 110, 30), 4)
    road_map(n, .20, .25, .80, .68)
    text(n, .5, .17, '12:40', 12), text(n, .5, .77, 'NAVIGATION', 11), text(n, .5, .87, 'MINI Connected', 8, G)

    def radio(n, lcd, back, words, keys, title):
        rect(n, 0, 0, 1, 1, (24, 25, 27)), rect(n, .20, .08, .80, .46, back, .05, (60, 60, 62))
        text(n, .5, .27, words, 15, lcd)
        for i in range(6):
            rect(n, .21 + i * .10, .56, .295 + i * .10, .76, (44, 45, 48), .04), text(n, .2525 + i * .10, .66, str(i + 1), 9)
        for i, s in enumerate(keys[:3]):
            rect(n, .03, .10 + i * .29, .16, .32 + i * .29, (44, 45, 48), .04), text(n, .095, .21 + i * .29, s, 8)
        for i, s in enumerate(keys[3:6]):
            rect(n, .84, .10 + i * .29, .97, .32 + i * .29, (44, 45, 48), .04), text(n, .905, .21 + i * .29, s, 8)
        text(n, .5, .89, title, 8, G)
    radio('radio_rd', (255, 150, 40), (40, 18, 4), 'FM  102.7', ('SRC', 'BAND', 'AUDIO', 'MENU', 'TA', 'ESC'), 'CD MP3')
    radio('radio_nissan', (250, 170, 60), (34, 20, 6), 'FM1  95.8', ('FM', 'AM', 'CD', 'AUX', 'TEL', 'MENU'), 'AUDIO')
    radio('radio_symphony', (240, 60, 40), (36, 4, 4), 'FM 98.8  CD 1', ('AM', 'FM', 'CD', 'RDS', 'TP', 'SCAN'), 'symphony')
    radio('radio_bmw', (255, 120, 40), (30, 12, 4), '12:40   +27°C', ('AM', 'FM', 'CD', 'TEL', 'MODE', 'MENU'), 'Professional')
    radio('radio_concert', (240, 60, 40), (36, 4, 4), 'FM 102.7', ('AM', 'FM', 'CD', 'RDS', 'TP', 'SCAN'), 'concert')
    radio('radio_vw', (90, 150, 255), (4, 10, 40), 'FM1  98.8', ('AM', 'FM', 'CD', 'TP', 'MIX', 'SCAN'), 'gamma')
    radio('radio_jeep', (90, 230, 190), (2, 30, 24), 'FM 104.6', ('AM', 'FM', 'CD', 'SEEK', 'SCAN', 'SET'), 'JEEP')
    n = 'clima_digital'
    rect(n, 0, 0, 1, 1, (22, 23, 25)), rect(n, .30, .12, .70, .58, (6, 7, 9), .06)
    text(n, .39, .35, '21°', 14, (255, 140, 50)), text(n, .61, .35, '21°', 14, (255, 140, 50)), text(n, .5, .35, 'AUTO', 7, (255, 140, 50))
    for i, s in enumerate(('A/C', 'ECON', 'AUTO', 'MAX', 'REAR', 'OFF')):
        rect(n, .045 + i * .155, .68, .18 + i * .155, .93, (44, 45, 48), .05), text(n, .1125 + i * .155, .805, s, 8)
    for i, s in enumerate(('−', '+', '−', '+')):
        u = (.09, .21, .79, .91)[i]
        disc(n, u, .34, .22, (46, 47, 50), (90, 90, 94)), text(n, u, .33, s, 14)
    # rings around the knobs of the heater
    for n, kind in (('dial_temp', 0), ('dial_fan', 1), ('dial_way', 2)):
        disc(n, .5, .5, .49, (20, 21, 23))
        for i in range(11 if kind == 0 else 5 if kind == 1 else 7):
            m = (11, 5, 7)[kind] - 1
            a = np.radians(-130 + 260 * i / m)
            u, v = .5 + .40 * np.sin(a), .5 - .40 * np.cos(a)
            if kind == 0:
                disc(n, u, v, .035 + .003 * abs(i - 5), (60 + 16 * i, 70, 225 - 18 * i))
            elif kind == 1:
                text(n, u, v, str(i), 13)
            else:
                lines(n, [(u - .05, v + .03), (u, v - .04), (u + .05, v + .03)], wide=1.6)
    # emblems, drawn simply
    n = 'badge_citroen'
    disc(n, .5, .5, .48, (30, 31, 33), G)
    for k in (.0, .2):
        lines(n, [(.24, .52 + k), (.5, .28 + k), (.76, .52 + k)], W, 7)
    n = 'badge_nissan'
    disc(n, .5, .5, .40, (30, 31, 33), W, 5), rect(n, .04, .40, .96, .60, (30, 31, 33), 0, W, 2), text(n, .5, .5, 'NISSAN', 17)
    n = 'badge_seat'
    disc(n, .5, .5, .48, (30, 31, 33), G)
    lines(n, [(.76, .26), (.40, .26), (.26, .40), (.74, .60), (.60, .74), (.24, .74)], W, 9)
    n = 'badge_audi'
    rect(n, 0, 0, 1, 1, (30, 31, 33))
    for i in range(4):
        disc(n, .20 + i * .20, .5, .145, None, W, 3)
    n = 'badge_bmw'
    x, y, w, h = spot(n)
    disc(n, .5, .5, .49, (16, 16, 18), W, 2)
    for a in range(4):
        d.pieslice([x + .18 * w, y + .18 * h, x + .82 * w, y + .82 * h], a * 90, a * 90 + 90, fill=(40, 110, 200) if a % 2 == 0 else (235, 236, 238))
    disc(n, .5, .5, .32, None, W, 1.5)
    for s, u, v in (('B', .27, .19), ('M', .5, .10), ('W', .73, .19)):
        text(n, u, v, s, 12)
    n = 'badge_mini'
    rect(n, 0, 0, 1, 1, (22, 23, 25)), disc(n, .5, .5, .24, (12, 12, 13), W, 3), text(n, .5, .5, 'MINI', 12)
    for s in (-1, 1):
        for k in range(4):
            lines(n, [(.5 + s * .26, .40 + k * .065), (.5 + s * (.48 - k * .04), .40 + k * .065)], W, 2.4)
    n = 'badge_vw'
    disc(n, .5, .5, .48, (22, 34, 66), W, 5), lines(n, [(.32, .16), (.44, .46), (.5, .34), (.56, .46), (.68, .16)], W, 5), lines(n, [(.14, .36), (.34, .80), (.5, .50), (.66, .80), (.86, .36)], W, 5)
    n = 'badge_jeep'
    rect(n, 0, 0, 1, 1, (28, 29, 30)), text(n, .5, .5, 'Jeep', 30)
    # keys
    for n in ('H5', 'H6'):
        rect(n, 0, 0, 1, 1, (20, 20, 22))
        m = 3
        for i in range(m):
            u = .22 + i * .28
            lines(n, [(u, .24), (u, .5 if (n == 'H5' and i == 3) else .76)], W, 1.6)
        lines(n, [(.22, .5), (.78, .5)], W, 1.6)
        for i, s in enumerate('135246'[:6 if n == 'H6' else 6]):
            text(n, .22 + (i % 3) * .28, .12 if i < 3 else .89, 'R' if n == 'H5' and i == 5 else s, 11)
    n = 'AUTO'
    rect(n, 0, 0, 1, 1, (12, 12, 13))
    for i, s in enumerate('PRND'):
        text(n, .5, .14 + i * .24, s, 13, R if s == 'P' else W)
    for n, s, c in (('4x4', '4x4', W), ('ac', 'A/C', W), ('esp', 'ESP', W), ('air', 'AIR', W), ('vol', 'VOL', W), ('set', 'SET', W), ('engine', 'ENGINE\nSTART\nSTOP', W)):
        rect(n, 0, 0, 1, 1, (34, 35, 38))
        if '\n' in s:
            for i, q in enumerate(s.split('\n')):
                text(n, .5, .26 + i * .24, q, 10, c)
        else:
            text(n, .5, .5, s, 17, c)
    for n in ('hazard', 'lock', 'heat', 'rear', 'fog', 'light', 'win', 'phone'):
        rect(n, 0, 0, 1, 1, (34, 35, 38))
    lines('hazard', [(.5, .2), (.84, .78), (.16, .78), (.5, .2), (.84, .78)], (240, 50, 34), 4), lines('hazard', [(.5, .42), (.66, .68), (.34, .68), (.5, .42)], (240, 50, 34), 2)
    rect('lock', .28, .46, .72, .80, W, .05), lines('lock', [(.36, .46), (.36, .28), (.5, .20), (.64, .28), (.64, .46)], W, 3)
    for k in range(3):
        lines('heat', [(.3 + k * .2, .76), (.36 + k * .2, .6), (.26 + k * .2, .44), (.32 + k * .2, .26)], (240, 130, 40), 2.6), lines('rear', [(.36 + k * .14, .66), (.40 + k * .14, .5), (.36 + k * .14, .36)], W, 2.4)
        lines('fog', [(.10, .34 + k * .16), (.42, .30 + k * .16)], (90, 200, 100), 2.4), lines('light', [(.10, .34 + k * .16), (.42, .34 + k * .16)], W, 2.4)
    rect('rear', .16, .22, .84, .78, None, .08, W, 2.4)
    for n, c in (('fog', (90, 200, 100)), ('light', W)):
        x, y, w, h = spot(n)
        d.pieslice([x + .26 * w, y + .22 * h, x + .88 * w, y + .80 * h], -90, 90, fill=c)
    lines('win', [(.2, .76), (.2, .42), (.44, .22), (.8, .22), (.8, .76), (.2, .76)], W, 2.6), lines('win', [(.2, .5), (.8, .5)], W, 2)
    lines('phone', [(.28, .28), (.34, .56), (.52, .72), (.74, .74)], (90, 200, 100), 7)
    for n, words in ENGINES.items():
        rect('eng_' + n, 0, 0, 1, 1, (27, 28, 30)), text('eng_' + n, .5, .5, words, 16, (205, 60, 45) if n in ('tt', 'leon') else W)
    rect('airbag', 0, 0, 1, 1, (30, 31, 33)), text('airbag', .5, .5, 'SRS AIRBAG', 14, G)
    rect('jeep_bar', 0, 0, 1, 1, (32, 33, 32)), text('jeep_bar', .5, .5, 'Jeep', 30, (170, 172, 170))
    rect('white', 0, 0, 1, 1, W)
    im.resize((SHEET,) * 2, Image.LANCZOS).save(path)


# ---------------------------------------------------------------- pieces on a surface
class Face:
    """A place on a surface: middle, right, up and out"""

    def __init__(self, at, right, up):
        self.at = np.asarray(at, float)
        self.r = unit(right)
        self.o = unit(np.cross(self.r, unit(up)))
        self.u = np.cross(self.o, self.r)
        self.m = np.stack([self.r, self.u, self.o], 1)

    def p(self, x, y, z=0.0):
        return self.at + self.r * x + self.u * y + self.o * z

    def on(self, x, y, z=0.0):
        return Face(self.p(x, y, z), self.r, self.u)

    def turned(self, a):
        c, s = np.cos(a), np.sin(a)
        return Face(self.at, self.r * c + self.u * s, self.u * c - self.r * s)


class Cabin:
    def __init__(self):
        self.mesh, self.now = {}, 'body'  # now: the part that everything without a name goes to

    def of(self, mat, part='body'):
        return self.mesh.setdefault((self.now if part == 'body' else part, colour(mat)), Mesh())

    def grid(self, P, mat, toward, part='body', uv=None):
        """A sheet through a net of points; toward: a point it looks at, or a direction (length 4: direction, 0)"""
        P = np.asarray(P, float)
        a, b = P.shape[:2]
        du, dv = np.gradient(P, axis=0), np.gradient(P, axis=1)
        n = np.cross(du, dv)
        i = np.arange(a - 1)[:, None] * b + np.arange(b - 1)
        i = i.reshape(-1)
        t = np.r_[np.c_[i, i + b, i + b + 1], np.c_[i, i + b + 1, i + 1]]
        look = np.asarray(toward[:3], float) if len(toward) == 4 else np.asarray(toward, float) - P.reshape(-1, 3).mean(0)
        if np.dot(n.reshape(-1, 3).mean(0), look) < 0:
            n, t = -n, t[:, ::-1]
        self.of(mat, part).put(P.reshape(-1, 3), n.reshape(-1, 3), t, (0, 0, 0), 0, uv)

    def box(self, f, x, y, z, w, h, d, mat, bevel=0.002, part='body'):
        """middle x y on the face, its back at the height z, thickness d"""
        self.of(mat, part).box(f.p(x, y, z + d / 2), (w, h, d), (0, 0, 0), 0, bevel, f.m)

    def pad(self, f, x, y, z, w, h, d, r, mat, part='body', soft=0.004, dome=0.0):
        """rounded plate with soft edges"""
        rings = [(1, z), (1, z + d - soft)] + [(1 - (1 - np.cos(a)) * soft / min(w, h) * 2, z + d - soft + np.sin(a) * soft) for a in np.radians((30, 60, 90))]
        P, N = [], []
        for k, (s, zz) in enumerate(rings):
            q = rounded(w - (1 - s) * min(w, h), h - (1 - s) * min(w, h), min(r, min(w, h) * .499), 4)
            P.append([f.p(a, b, zz) for a, b in q])
            o = unit(q)
            l = (0, 0, .5, .87, 1)[k]
            N.append(o @ np.array([f.r, f.u]) * np.sqrt(1 - l * l) + f.o * l)
        P, N = np.array(P), np.array(N)
        P += f.r * x + f.u * y
        m = P.shape[1]
        t = []
        for k in range(len(rings) - 1):
            i = np.arange(m)
            j = (i + 1) % m
            t += [np.c_[k * m + i, k * m + j, k * m + m + j], np.c_[k * m + i, k * m + m + j, k * m + m + i]]
        c = len(rings) * m
        i = np.arange(m)
        t.append(np.c_[np.full(m, c), (len(rings) - 1) * m + i, (len(rings) - 1) * m + (i + 1) % m])
        self.of(mat, part).put(np.r_[P.reshape(-1, 3), [f.p(x, y, z + d + dome)]], np.r_[N.reshape(-1, 3), [f.o]], np.vstack(t), (0, 0, 0), 0)

    def sign(self, f, x, y, z, w, h, tile, part='body', round_=False):
        a, b, c, d = TILES[tile]
        if round_:
            v = np.linspace(0, 2 * np.pi, 33)[:-1]
            q = np.r_[[[0, 0]], np.c_[np.cos(v), np.sin(v)] / 2]
            t = [[0, 1 + k, 1 + (k + 1) % 32] for k in range(32)]
        else:
            q, t = np.array([[-.5, -.5], [.5, -.5], [.5, .5], [-.5, .5]]), [[0, 1, 2], [0, 2, 3]]
        uv = np.c_[(a + .5 + (q[:, 0] + .5) * (c - 1)) / SHEET, (b + .5 + (.5 - q[:, 1]) * (d - 1)) / SHEET]
        self.mesh.setdefault((self.now if part == 'body' else part, 'cabin_signs'), Mesh()).put([f.p(x + i * w, y + j * h, z) for i, j in q], f.o, t, (0, 0, 0), 0, uv)

    def turn(self, f, x, y, z, profile, mat, sides=20, part='body', sharp=35):
        """turned around the direction out; profile: radius, height"""
        r = np.stack([f.r, f.o, -f.u], 1)
        self.of(mat, part).lathe(profile, (0, 0, 0), 0, sides, f.p(x, y, z), r, 0.0, sharp)

    def tube(self, pts, r, mat, sides=10, part='body'):
        self.of(mat, part).tube(pts, r, (0, 0, 0), 0, sides)

    # ------------------------------------------------ fittings
    def vent(self, f, x, y, w, h, kind, ring=ALU):
        if kind in ('round', 'trio'):
            r = h / 2
            self.turn(f, x, y, -.004, [(r * 1.0, 0), (r * 1.0, .010), (r * .95, .013), (r * .86, .011), (r * .84, .003)], ring, 28)
            self.turn(f, x, y, 0, [(r * .86, .0015), (0.0001, .0015)], 'c:050506:90:0', 24)
            for k in (-2, -1, 0, 1, 2):
                l = np.sqrt(max(.80 ** 2 - (k * .30) ** 2, 0)) * r
                self.box(f, x, y + k * .30 * r, .004, 2 * l, .0022, .0055, PLASTIC, 0)
            self.box(f, x, y, .006, .006, .5 * r, .007, PLASTIC, .001)
            return
        r = h * (.48 if kind == 'oval' else .16)
        self.pad(f, x, y, -.004, w, h, .011, r, ring if kind != 'wide' else PLASTIC, soft=.003)
        self.pad(f, x, y, .0065, w - .010, h - .010, .0012, max(r - .005, .002), 'c:050506:90:0', soft=.0005)
        m = max(int(h / .0095), 3)
        for k in range(m):
            v = (k + .5) / m - .5
            l = w - .014 - (2 * (r - np.sqrt(max(r * r - max(abs(v) * h - h / 2 + r, 0) ** 2, 0))) if kind == 'oval' else 0)
            self.box(f, x, y + v * (h - .012), .0078, l, .0021, .0048, PLASTIC, 0)
        self.box(f, x, y, .0085, .010, .012, .0065, PLASTIC, .0015)

    def knob(self, f, x, y, r, deep, mat=PLASTIC, dial=None, ring=None):
        if dial:
            self.sign(f, x, y, .0012, r * 3.0, r * 3.0, dial, round_=True)
        self.turn(f, x, y, 0, [(r, 0), (r, deep * .8), (r * .94, deep * .95), (r * .85, deep), (.0001, deep)], mat, 24)
        if ring:
            self.turn(f, x, y, deep * .75, [(r * 1.03, 0), (r * 1.03, deep * .12), (r * .98, deep * .14)], ring, 24)
        self.box(f, x, y + r * .55, deep * .98, .0022, r * .75, .0010, 'c:d8d8da:60:0', 0)

    def key(self, f, x, y, w, h, tile, up=.004, mat=PLASTIC, part='body'):
        self.pad(f, x, y, 0, w, h, up, min(w, h) * .16, mat, part, soft=.0012)
        s = min(w, h) * .78
        self.sign(f, x, y, up + .0004, s, s, tile, part)


# ---------------------------------------------------------------- the car around it
class Room:
    """Walls of the car, measured from its middle"""

    def __init__(self, parts, eye, floor):
        P, T, at = [], [], 0
        for g, m, p, n, uv, t in parts:
            if m not in ('glass', 'lens') and not m.startswith('c:') and not g.startswith(('wheel', 'cal', 'steer', 'mirror')):
                c = p[t].mean(1)
                t = t[np.abs(c[:, 0]) > 0.02]
                P.append(p), T.append(t + at)
                at += len(p)
        tri = np.vstack(P)[np.vstack(T)].astype(np.float32)
        self.box, self.link, order = raytrace.build_bvh(tri)
        self.arches = []
        self.tri, self.eye, self.floor = tri[order], np.asarray(eye, float), floor
        ys, zs = np.arange(floor, eye[1] + .25, .025), np.arange(eye[2] - 1.1, eye[2] + 1.6, .05)
        X = np.array([[min(self.ray([.40, y, z], [1, 0, 0]) + .40, self.ray([-.40, y, z], [-1, 0, 0]) + .40) for z in zs] for y in ys])
        self.ys, self.zs = ys, zs
        sill = []
        for j in range(len(zs)):
            col, y = X[:, j], np.nan
            for i in range(int(.30 / .025), len(ys)):
                if col[i] > 1.3 or (np.isfinite(col[i - 2]) and col[i - 2] < 1.3 and col[i] < col[i - 2] - .10):
                    y = ys[i - 1]
                    break
            sill.append(y)
        sill = np.array(sill)
        k = np.isfinite(sill) & (zs > eye[2] - .60) & (zs < eye[2] + .75)
        f = np.polyfit(zs[k], sill[k], 1)
        for _ in range(4):
            d = sill - np.polyval(f, zs)
            q = k & (np.abs(d) < .05)
            if q.sum() > 5:
                f = np.polyfit(zs[q], sill[q], 1)
        self.sill_ = f
        # the wall: holes filled from below, small steps smoothed
        for j in range(len(zs)):
            last = np.nan
            for i in range(len(ys)):
                if X[i, j] > 1.3 or X[i, j] < .42:
                    X[i, j] = last
                last = X[i, j]
        from scipy.ndimage import distance_transform_edt, median_filter, gaussian_filter, minimum_filter
        bad = ~np.isfinite(X)
        X = X[tuple(distance_transform_edt(bad, return_distances=False, return_indices=True))]
        self.X = np.minimum(gaussian_filter(median_filter(X, 5), 1), minimum_filter(np.maximum(X, .50), 3) + .004)

    def ray(self, o, d):
        return min(raytrace.nearest(self.box, self.link, self.tri, np.array(o, np.float32), np.array(d, np.float32))[0], 9)

    def side(self, y, z):
        from scipy.ndimage import map_coordinates
        y, z = np.broadcast_arrays(np.asarray(y, float), np.asarray(z, float))
        x = map_coordinates(self.X, np.array([(y.ravel() - self.ys[0]) / .025, (z.ravel() - self.zs[0]) / .05]), order=1, mode='nearest').reshape(y.shape)
        for wy, wz, r in self.arches:  # the cabin keeps clear of the wheels
            x = np.minimum(x, .485 + 1.5 * np.maximum(np.hypot(y - wy, z - wz) - r - .012, 0))
        return x

    def sill(self, z):
        return np.polyval(self.sill_, z)


def windscreen(parts, eye):
    """Lower edge of the windscreen seen from the driver: height, place"""
    P, T, at = [], [], 0
    for g, m, p, n, uv, t in parts:
        if m == 'glass' and (g == 'glass_f' or g == 'body'):
            P.append(p), T.append(t + at)
            at += len(p)
    tri = np.vstack(P)[np.vstack(T)].astype(np.float32)
    box, link, order = raytrace.build_bvh(tri)
    y, last = eye[1] + .1, None
    while y > eye[1] - .35:
        d = raytrace.nearest(box, link, tri[order], np.array([.2, y, eye[2] - .3], np.float32), np.array([0, 0, -1], np.float32))[0]
        if d < 2:
            last = y, eye[2] - .3 - d
        y -= .01
    return last


def smooth_line(points, m):
    q = np.asarray(points, float)
    s = np.r_[0, np.cumsum(np.linalg.norm(np.diff(q, axis=0), axis=1))]
    for _ in range(2):  # corners cut twice
        q = np.vstack([q[:1]] + [np.array([a * .75 + b * .25, a * .25 + b * .75]) for a, b in zip(q[:-1], q[1:])] + [q[-1:]])
    s = np.r_[0, np.cumsum(np.linalg.norm(np.diff(q, axis=0), axis=1))]
    t = np.linspace(0, s[-1], m)
    return np.stack([np.interp(t, s, q[:, k]) for k in range(q.shape[1])], 1)


def helm(B, C, tilt, st):
    """The steering wheel, around its own middle: part 'steer'. Returns the direction of the shaft"""
    spokes, modern = st['wheel']
    f = Face((0, 0, 0), (1, 0, 0), (0, np.cos(tilt), -np.sin(tilt)))
    R, r = .1665, .0158
    lea, part = 'c:17181a:58:0', 'steer'
    flat = st.get('flat')
    a = np.linspace(0, 2 * np.pi, 73)
    rad = np.full(73, R)
    if flat:
        low = np.maximum(-np.sin(a), 0)
        rad = np.where(low * R > .148, .148 / np.maximum(low, .1), R)
    b = np.linspace(0, 2 * np.pi, 15)
    thumb = 1 + .22 * np.exp(-((np.abs(np.degrees(np.arctan2(np.sin(a), np.abs(np.cos(a)))) - 22)) / 13) ** 2)
    P = np.array([[f.p(np.cos(i) * (q + r * k * np.cos(j)), np.sin(i) * (q + r * k * np.cos(j)), r * .92 * np.sin(j)) for j in b] for i, q, k in zip(a, rad, thumb)])
    N = np.array([[f.r * np.cos(i) * np.cos(j) + f.u * np.sin(i) * np.cos(j) + f.o * np.sin(j) for j in b] for i in a])
    m = len(b)
    i = (np.arange(72)[:, None] * m + np.arange(m - 1)).reshape(-1)
    B.of(lea, part).put(P.reshape(-1, 3), N.reshape(-1, 3), np.r_[np.c_[i, i + m, i + m + 1], np.c_[i, i + m + 1, i + 1]], (0, 0, 0), 0)
    if st.get('stitch'):
        for i in np.linspace(0, 2 * np.pi, 130)[:-1]:
            B.of(st['stitch'], part).box(f.p(np.cos(i) * (R - r), np.sin(i) * (R - r), .004) if not flat or np.sin(i) > -.8 else f.p(0, 0, -.02), (.0012, .0040, .0012), (0, 0, 0), 0, 0, f.turned(i).m)
    # hub
    hub = PLASTIC if not modern else 'c:1d1e20:55:0'
    w, h = (.150, .118) if modern else (.158, .150)
    B.pad(f, 0, -.012, -.045, w, h, .058, .040, hub, part, .014, .003)
    B.turn(f, 0, 0, -.12, [(.030, 0), (.034, .04), (.045, .085)], PLASTIC, 20, part)
    B.sign(f, 0, -.004, .0168, .044 if st['badge'] != 'jeep' else .05, .044, 'badge_' + st['badge'], part, st['badge'] in ('citroen', 'seat', 'bmw', 'vw', 'nissan'))
    B.sign(f, 0, -.052, .0155, .034, .0085, 'airbag', part)
    angles = {3: (4, 176, 270), 4: (12, 168, 232, 308)}[spokes]
    for q in angles:
        g = f.turned(np.radians(q))
        down = q == 270
        wide = .046 if not down else .060
        if spokes == 4:
            wide = .034
        end = R - r * .6 if not (down and flat) else .140
        rows = []
        for s in np.linspace(0, 1, 7):
            x = .052 + (end - .052) * s
            hw = wide / 2 * (1.15 - .45 * np.sin(np.pi * min(s * 1.05, 1)) if not down else 1.0 - .25 * s)
            z = .004 * (1 - s) - .002
            rows.append([g.p(x, u * hw, z + t) for u, t in ((-1, -.006), (-.9, .004), (0, .0065), (.9, .004), (1, -.006), (.9, -.011), (0, -.012), (-.9, -.011))])
        B.of(ALU if modern else hub, part).loft(rows, (0, 0, 0), 0, caps=False)
        if modern and not down:
            s = 1 if q < 90 else -1
            k = f.on(s * .103, .008, .0045)
            B.pad(k, 0, 0, 0, .046, .030, .0045, .008, GLOSS, part, .0012)
            for j, t in enumerate(('vol', 'set', 'phone', 'air')[:4] if s > 0 else ('set', 'vol', 'air', 'phone')):
                B.sign(k, (-.011, .011)[j % 2], (.007, -.007)[j // 2], .0049, .0095, .0095, t, part)
    if modern and spokes == 3 and st['badge'] != 'jeep':
        B.pad(f, 0, -.112, .0025, .030, .030, .0055, .006, GLOSS, part, .0015)
    return f.o


def seat(B, at, w, h, st, back=1.0, lean=16, rest=True, sport=1.0):
    """One seat: cushion with side bolsters, back, head rest, seams. at: middle of the rear edge of the cushion (where back and cushion meet), top"""
    outer, middle = colour(st['seat'][0], 72), colour(st['seat'][1], 88)
    at = np.asarray(at, float)

    def shell(place, length, wide, thick, bolster, m=15, k=19, taper=0.10):
        u = np.linspace(-1, 1, k)
        rows_t = np.linspace(0, 1, m)
        top, low = [], []
        for t in rows_t:
            e = np.clip(min(t, 1 - t) / .09, 0, 1)
            e = np.sqrt(1 - (1 - e) ** 2)
            ww = wide / 2 * (1 - taper * abs(t - .35)) * (.90 + .10 * e)
            hump = bolster * (np.exp(-((np.abs(u) - .80) / .17) ** 2)) * np.sin(np.pi * np.clip(t * .9 + .08, 0, 1)) ** .6
            edge = np.sqrt(np.clip(1 - np.clip((np.abs(u) - .82) / .18, 0, 1) ** 2, 0, 1))
            puff = .007 * np.abs(np.sin(t * np.pi * 5)) ** .5 * (np.abs(u) < .55)
            top.append([place(a * ww, t * length, (thick * .5 + b + c) * d * e + thick * .5 * (1 - e) * 0) for a, b, c, d in zip(u, hump, puff, edge)])
            low.append([place(a * ww, t * length, -thick * .45 * d * e) for a, d in zip(u, edge)])
        top, low = np.array(top), np.array(low)
        c = top.mean((0, 1)) * 2 - low.mean((0, 1))
        i0, i1 = 5, k - 5
        B.grid(top[:, :i0 + 1], outer, c + (top[:, 0].mean(0) - c) * .3)
        B.grid(top[:, i0:i1], middle, c)
        B.grid(top[:, i1 - 1:], outer, c + (top[:, -1].mean(0) - c) * .3)
        B.grid(low, colour(st['seat'][0], 75), low.mean((0, 1)) * 2 - top.mean((0, 1)))
        for j in (i0, i1 - 1):  # piping between the two cloths
            q = top[1:-1, j]
            B.tube(q + unit(c - q) * .0008, .0022, st.get('stitch', outer), 5)
    length = .49
    r = np.radians(9)
    fwd = np.array([0, np.sin(r), -np.cos(r)])
    up = np.array([0, np.cos(r), np.sin(r)])
    shell(lambda x, s, z: at + [x, 0, 0] + fwd * (s - .03) + up * (z - .045), length + .03, w, .10, .038 * sport)
    q = np.radians(lean)
    bup, out = np.array([0, np.cos(q), np.sin(q)]), np.array([0, np.sin(q), -np.cos(q)])
    shell(lambda x, s, z: at + [x, 0, 0] + bup * (s - .05) + out * (z + .045 * np.sin(np.pi * np.clip(s / h, 0, 1)) - .035), h + .05, w * .97, .105, .045 * sport, taper=.30)
    if rest:
        f = Face(at + bup * (h + .085) - out * .010, (-1, 0, 0), bup)
        for s in (-1, 1):
            B.tube([f.p(s * .055, -.11, 0), f.p(s * .055, .0, 0)], .0055, CHROME, 8)
        rows = [[f.p(a * wx, b * hy, z) for a, b in rounded(2, 2, .62, 4)]
                for wx, hy, z in ((.02, .02, -.047), (.098, .064, -.040), (.112, .078, -.012), (.113, .080, .022), (.100, .070, .046), (.02, .012, .052))]
        B.of(outer).loft(rows, (0, 0, 0), 0, caps=True)


def build(car, parts, eye, wheels, wr, edges, doors=False):
    """All new parts of the cabin; doors: only the cards of the doors.
    edges: outlines of the doors from the side (length, height)"""
    st = STYLE[car]
    eye = np.asarray(eye, float)
    fy = st['floor']
    room = Room(parts, eye, fy)
    wy, wz = windscreen(parts, eye)
    B = Cabin()
    reach = wr + (.075 if car not in ('wrangler', 'patrol') else .10)
    outer = [float(room.side(min(w[1] + reach * .8, room.ys[-1]), np.clip(w[2], room.zs[0], room.zs[-1]))) for w in wheels]
    room.arches = [(w[1], w[2], reach) for w in wheels]
    dash, lower, strip = colour(st['dash'], 66), colour(st['lower'], 68), colour(st['strip'])
    C = eye + [0, -.245, -.445]
    tilt = np.radians(18 if car not in ('patrol', 'wrangler') else 24)
    axis = helm(B, C, tilt, st)
    zf = max(C[2] - .195, wz + .10)  # face of the dashboard
    yt = min(wy - .012, eye[1] - .105)
    box = st.get('flatdash')

    # ------------------------------------------------ dashboard
    def half(z):  # half width at the height of the face
        return room.side(yt - .10, z) - .072

    def shape(x):
        e = np.clip(abs(x) / .72, 0, 1.2)
        z1 = zf - .050 * e ** 3 + (.012 if x > 0 else 0) * np.exp(-((abs(x) - .05) / .2) ** 2) * 0
        if box:
            return [(wy - .004, wz - .015), (yt + .004, zf - .06), (yt + .002, zf - .012), (yt - .008, zf + .002), (yt - .17, zf + .006), (yt - .19, zf + .004), (yt - .30, zf - .030), (yt - .33, zf - .06), (yt - .33, zf - .20)]
        hood = .016 * np.exp(-((x - eye[0]) / .17) ** 4)
        return [(wy - .004, wz - .015), (yt + .004 + hood * .6, (wz + zf) / 2 - .02), (yt + .003 + hood, z1 - .045), (yt - .010 + hood, z1 - .006), (yt - .045, z1 + .006), (yt - .150, z1 + .014), (yt - .185, z1 + .002),
                (yt - .290, z1 - .022), (yt - .335, z1 - .055), (yt - .345, z1 - .11), (yt - .34, z1 - .22)]
    many = 34
    W = float(half(zf))
    xs = np.linspace(-1, 1, 41)
    net = np.zeros((41, many, 3))
    for i, a in enumerate(xs):
        l = smooth_line(shape(a * W), many)
        x = np.sign(a) * np.minimum(abs(a) * W, 9)
        limit = room.side(l[:, 0], l[:, 1]) - .070
        net[i] = np.c_[np.clip(np.full(many, a) * np.maximum(limit, .5), -limit, limit), l]
        if abs(a) < .8:  # straight in the middle, only the ends follow the doors
            net[i, :, 0] = a * W * (1 - 0) + 0 * x
    split = int(np.argmin(np.abs(net[20, :, 1] - (yt - .168)) + (np.arange(many) < 8) * 9))
    B.grid(net[:, :split + 1], dash, eye)
    B.grid(net[:, split:], lower, eye - [0, .5, 0] if False else (0, 0, 1, 0))

    for i in (0, 40):  # its ends, seen when a door is open
        q = net[i]
        B.of(dash).put(np.r_[q, [[q[0, 0], q[-1, 1], q[-1, 2]]]], (np.sign(q[0, 0]), 0, 0), [[k, k + 1, many][::1 if i else -1] for k in range(many - 1)], (0, 0, 0), 0)

    def on(x, y):
        """The face of the dashboard at x and the height y, looking to the seats"""
        i = np.clip(np.interp(x, net[:, split, 0], np.arange(41)), 0, 39.999)
        a, t = int(i), i - int(i)
        l = net[a] * (1 - t) + net[a + 1] * t
        k = np.nonzero((l[:-1, 1] >= y) & (l[1:, 1] < y) & (l[:-1, 2] > zf - .10))[0]
        k = k[0] if len(k) else split
        s = (l[k, 1] - y) / max(l[k, 1] - l[k + 1, 1], 1e-6)
        p = l[k] * (1 - s) + l[k + 1] * s
        lo, hi = l[max(k - 2, 0)], l[min(k + 3, many - 1)]
        left, right = net[max(a - 1, 0), k], net[min(a + 2, 40), k]
        return Face((x, p[1], p[2]), right - left, lo - hi)

    def panel(x0, x1, y0, y1, mat, lift=.004, m=16):
        """A cover that follows the dashboard"""
        g = np.array([[on(x, y).p(0, 0, lift if (0 < i < m) and (0 < j < 5) else -.003) for j, y in enumerate(np.r_[y0, np.linspace(y0 + .002, y1 - .002, 4), y1])] for i, x in enumerate(np.r_[x0, np.linspace(x0 + .002, x1 - .002, m - 1), x1])])
        B.grid(g, mat, eye)
    mid = 0.0
    face = yt - .088
    # trim across the whole width
    if not box:
        panel(eye[0] + .20, .93 * W, yt - .165, yt - .140, strip, .003, 24)
        panel(-.95 * W, eye[0] - .20, yt - .165, yt - .140, strip, .003, 6)
    kind = st['vent']
    ring = {'round': CHROME if car in ('minis', 'beetle') else PLASTIC, 'trio': ALU, 'rect': PLASTIC, 'oval': ALU, 'wide': PLASTIC}[kind]
    vw, vh = {'round': (.075, .075), 'trio': (.070, .070), 'rect': (.115, .058), 'oval': (.120, .060), 'wide': (.150, .040)}[kind]
    B.vent(on(-W + .085, face), 0, 0, min(vw, .12), vh, kind, ring)
    B.vent(on(W - .085, face), 0, 0, min(vw, .12), vh, kind, ring)
    top = st['stack'][0]
    tall = {'screen_seat': (.180, .102), 'screen_mmi': (.235, .125), 'mini': (.165, .165)}.get(top)
    if kind == 'trio':
        for k in (-1, 0, 1):
            B.vent(on(mid + k * .086, face + .012), 0, 0, vw, vh, kind, ring)
        B.key(on(mid, yt - .150), 0, .002, .026, .020, 'hazard')
    elif top == 'mini':
        f = on(mid, face - .012)
        B.turn(f, 0, 0, -.02, [(.100, 0), (.100, .030), (.096, .036), (.088, .036), (.086, .030)], CHROME, 48)
        B.sign(f, 0, 0, .013, .172, .172, 'mini', round_=True)
        for s in (-1, 1):
            B.vent(on(mid + s * .142, face), 0, 0, .040, .085, 'rect', PLASTIC)
    elif tall:
        f = on(mid, face - (.008 if top == 'screen_seat' else .02))
        B.pad(f, 0, 0, -.012, tall[0] + .022, tall[1] + .022, .022, .008, GLOSS, soft=.003)
        B.sign(f, 0, 0, .0105, tall[0], tall[1], top)
        for s in (-1, 1):
            if kind == 'wide':
                B.vent(on(mid + s * .20, face + .015), 0, 0, .115, .036, 'rect', PLASTIC)
            else:
                B.vent(on(mid + s * (tall[0] / 2 + .042), face), 0, 0, .040, .085, 'rect', PLASTIC)
                B.knob(f, s * (tall[0] / 2 + .002), -tall[1] / 2 - .004, .008, .012)
        if top == 'screen_seat':
            B.key(on(mid, yt - .150), 0, 0, .026, .016, 'hazard')
    else:
        for s in (-1, 1):
            B.vent(on(mid + s * (.066 if kind != 'round' else .052), face + .006), 0, 0, min(vw, .108), vh, kind, ring)
        B.key(on(mid, face + .006), 0, -.036 if kind == 'round' else 0, .018, .018, 'hazard') if kind != 'oval' else B.key(on(mid, yt - .150), 0, 0, .024, .016, 'hazard')
    # in front of the passenger: lid of the glove box, airbag
    gx0, gx1 = .20, W - .06
    panel(gx0, gx1, yt - .310, yt - .195, lower, .006, 14)
    f = on((gx0 + gx1) / 2, yt - .212)
    B.pad(f, 0, 0, .004, .075, .018, .010, .006, PLASTIC, soft=.003)
    B.sign(on(W - .19, yt - .118), 0, 0, .0012, .046, .0115, 'airbag')
    if st.get('grab'):
        a, b = on(.24, yt - .10), on(W - .16, yt - .10)
        B.tube(smooth_line([a.p(0, 0, 0), a.p(0, .0, .040), a.p(.03, 0, .046), b.p(-.03, 0, .046), b.p(0, 0, .040), b.p(0, 0, 0)], 20), .0125, RUBBER, 12)
        if car == 'wrangler':
            m_ = Face((a.p(0, 0, .058) + b.p(0, 0, .058)) / 2, (1, 0, 0), (0, 1, 0))
            B.box(m_, 0, 0, -.022, .13, .030, .022, RUBBER, .005)
            B.sign(m_, 0, 0, .0005, .10, .025, 'jeep_bar')
    if st.get('vase'):  # the flower of the New Beetle
        f = on(.115, yt - .03)
        B.tube([f.p(0, -.07, .016), f.p(0, .06, .020)], [.007, .012], 'c:cfe3ea:8:0', 14)
        B.tube([f.p(0, -.03, .018), f.p(.002, .10, .022)], .0018, 'c:3f7a34:70:0', 6)
        g = Face(f.p(.002, .105, .024), f.r, f.u)
        for k in range(8):
            h = g.turned(k * np.pi / 4)
            B.pad(h, .013, 0, 0, .020, .009, .002, .004, 'c:f3f1ea:70:0', soft=.0008)
        B.turn(g, 0, 0, 0, [(.0062, 0), (.0055, .004), (.0001, .0055)], 'c:e6b52a:75:0', 12)
    # light switch and keys beside the driver
    f = on(-W + .085, yt - .205)
    B.turn(f, 0, 0, -.002, [(.027, 0), (.027, .004), (.024, .006)], PLASTIC, 24)
    B.knob(f, 0, 0, .017, .016)
    B.sign(f, 0, -.0, .0168, .017, .017, 'light', round_=True)
    for k, t in enumerate(('fog', 'esp', 'win')):
        B.key(on(-W + .135 + k * .026, yt - .205), 0, 0, .021, .017, t)

    # ------------------------------------------------ middle: radio, heater
    half_w = .128
    head = on(mid, yt - .178)
    base = np.array([0, fy + .27, zf + .155])
    A = np.array([0, yt - .172, head.at[2] + .012])
    F = Face((A + base) / 2, (1, 0, 0), A - base)
    H = np.linalg.norm(A - base)
    rows = []
    for v in np.linspace(-.5, .5, 9):
        w = half_w * (1.06 - .10 * np.cos(v * np.pi))
        c = F.p(0, v * H)
        rows.append([c + [s * w * k, 0, 0] + F.o * o - np.array([0, 0, 1]) * d for s, k, o, d in ((-1, 1, 0, .26), (-1, 1, -.012, 0), (-1, .97, -.003, 0), (-1, .90, 0, 0), (1, .90, 0, 0), (1, .97, -.003, 0), (1, 1, -.012, 0), (1, 1, 0, .26))])
    B.grid(np.array(rows), lower, (0, .2, 1, 0))
    v = H / 2 - .012
    if top.startswith('radio'):
        B.pad(F, 0, v - .043, -.002, .196, .080, .008, .006, PLASTIC, soft=.002)
        B.sign(F, 0, v - .043, .0064, .186, .070, top)
        for s in (-1, 1):
            B.knob(F, s * .1035, v - .043, .0105, .016, ring=CHROME if car in ('minis', 'tt', 'a2') else None)
        v -= .094
    else:
        v -= .012
    climate = st['stack'][1]
    if climate == 'clima_digital':
        B.pad(F, 0, v - .031, -.002, .206, .060, .007, .006, PLASTIC, soft=.002)
        B.sign(F, 0, v - .031, .0054, .196, .0551, 'clima_digital')
        v -= .072
    elif climate == 'screen_clima':
        B.pad(F, 0, v - .060, -.002, .226, .124, .010, .008, GLOSS, soft=.002)
        B.sign(F, 0, v - .060, .0084, .206, .108, 'screen_clima')
        v -= .134
    elif climate == 'toggles':
        for k, t in enumerate(('win', 'esp', 'engine', 'fog', 'win')):
            f = F.on((k - 2) * .040, v - .10)
            if t == 'engine':
                B.pad(f, 0, 0, 0, .036, .040, .008, .012, 'c:a01714:30:0', soft=.003), B.sign(f, 0, 0, .0084, .026, .026, 'engine')
            else:
                B.box(f, 0, 0, 0, .012, .034, .012, CHROME, .003, ), B.sign(f, 0, -.027, .001, .012, .012, t)
        for k, d in enumerate(('dial_way', 'dial_fan', 'dial_temp')):
            B.knob(F, (k - 1) * .070, v - .040, .019, .016, dial=d, ring=CHROME)
        v -= .130
    else:
        r = .021 if climate == 'knobs' else .024
        for k, d in enumerate(('dial_way', 'dial_fan', 'dial_temp')):
            B.knob(F, (k - 1) * .078, v - .040, r, .019, dial=d, ring=ALU if climate == 'clima_round' else None)
        v -= .084
    if v > -H / 2 + .05:
        for k, t in enumerate(('ac', 'rear', 'heat', 'lock', 'esp')):
            B.key(F, (k - 2) * .038, v - .012, .032, .020, t)
        v -= .036
    if v > -H / 2 + .06:  # an open box with a socket
        hh = v + H / 2 - .024
        B.pad(F, 0, v - hh / 2, -.002, .190, hh, .004, .010, 'c:0c0c0d:85:0', soft=.001)
        B.turn(F, .060, v - hh / 2, .001, [(.014, 0), (.014, .004), (.011, .005)], CHROME, 20)
        B.turn(F, .060, v - hh / 2, .002, [(.011, .002), (.0001, .002)], RUBBER, 16)
    if st.get('tablet'):
        f = Face((mid, yt + .058, zf - .055), (1, 0, 0), (0, 1, -.12))
        B.pad(f, 0, 0, -.012, .250, .106, .014, .010, GLOSS, soft=.003)
        B.sign(f, 0, 0, .0024, .218, .092, st['tablet'])
        B.box(f, 0, -.062, -.012, .12, .05, .012, PLASTIC, .003)

    # ------------------------------------------------ console between the seats
    z0, z1 = zf + .09, eye[2] + .30
    zs = np.linspace(z0, z1, 25)
    hgt = fy + .215 + .055 * S2(zs, z0 + .14, z0 - .02) + (.10 * S2(zs, z1 - .30, z1 - .24))
    rows = []
    for z, y in zip(zs, hgt):
        w = .088 + .030 * S2(z, z0 + .16, z0)
        rows.append([(s * k * w, fy + (y - fy) * t, z) for s, k, t in ((-1, 1.06, 0), (-1, 1.0, .82), (-1, .97, .95), (-1, .86, 1.0), (1, .86, 1.0), (1, .97, .95), (1, 1.0, .82), (1, 1.06, 0))])
    B.grid(np.array(rows), lower, (0, 1, 0, 0))
    B.grid(np.array([rows[-1][:4], rows[-1][:3:-1]]), lower, (0, 0, 1, 0))
    top_ = lambda z: Face((0, np.interp(z, zs, hgt), z), (1, 0, 0), (0, 0, -1))
    zg = z0 + .20
    g = top_(zg)
    if st['lever'] == 'AUTO':
        B.pad(g, 0, 0, -.004, .120, .200, .008, .014, GLOSS, soft=.002)
        k = Face(g.p(-.012, .03, .0), (1, 0, 0), (0, .25, -1))
        rows = [[k.p(a * wx, b * wy_, z) for a, b in rounded(2, 2, .7, 3)] for wx, wy_, z in ((.012, .016, 0), (.012, .016, .035), (.018, .030, .052), (.019, .034, .074), (.015, .028, .086), (.004, .006, .090))]
        B.of('c:17181a:40:0').loft(rows, (0, 0, 0), 0)
        B.sign(k, 0, 0, .0906, .016, .022, 'AUTO')
        B.turn(g, .026, -.052, .004, [(.026, 0), (.026, .010), (.023, .014), (.0001, .014)], ALU, 32)
        for a, b, t in ((.0, -.052, 'set'), (.042, -.086, 'air'), (.012, -.086, 'vol')):
            B.key(g, a - .030, b, .018, .014, t)
    else:
        for n, (dx, dz, s) in enumerate([(0, 0, 1.0)] + ([(-.052, .055, .72)] if st.get('second') else [])):
            a = g.on(dx, -dz)
            B.pad(a, 0, 0, -.003, .085 * s, .100 * s, .008, .020, CHROME if car in ('tt', 'minis', 'a2') else PLASTIC, soft=.003)
            rows = [[a.p(q[0] * w + sway, q[1] * w - .030 * h_, .004 + .105 * h_ * s) for q in rounded(2, 2, .75, 3)] for h_, w, sway in ((0, .036 * s, 0), (.12, .033 * s, .001), (.22, .026 * s, 0), (.30, .027 * s, .001), (.42, .019 * s, 0), (.50, .020 * s, 0), (.72, .012 * s, 0), (.8, .011, 0))]
            B.of('c:151516:70:0').loft(rows, (0, 0, 0), 0, caps=False)
            t0, t1 = a.p(0, -.020, .07 * s), a.p(0, -.036, .165 * s)
            B.tube([t0, t1], .0055, CHROME, 10)
            k = Face(t1, (1, 0, 0), (0, .3, -1))
            B.turn(k, 0, 0, -.018, [(.010, 0), (.0165, .012), (.0215, .026), (.0215, .034), (.0165, .043), (.0001, .046)], 'c:17181a:45:0' if car not in ('tt',) else ALU, 22, sharp=60)
            B.sign(k, 0, 0, .0278, .021, .021, st['lever'] if n == 0 else '4x4', round_=True)
    # hand brake, cups, arm rest
    if st['lever'] != 'AUTO':
        zb = zg + .14
        a, b = top_(zb).p(.030, 0, .008), top_(zb + .19).p(.030, 0, .012)
        d = unit(a + [0, .042, 0] - b)
        B.tube([b, b + d * .09], .010, PLASTIC, 10)
        B.tube([b + d * .085, b + d * .10, b + d * .185, b + d * .200], [.011, .0145, .0135, .010], 'c:1a1a1c:60:0', 14)
        B.turn(Face(b + d * .200, (1, 0, 0), np.cross(d, [1, 0, 0])), 0, 0, 0, [(.0065, 0), (.0060, .010), (.0001, .011)], CHROME, 12)
    else:
        zb = zg + .11
    for k in range(2):
        a = top_(zb + .035 + k * .080)
        x = -.030 if st['lever'] != 'AUTO' else 0
        B.turn(a, x, 0, .0, [(.038, 0), (.038, .004), (.035, .005), (.034, .001)], ALU if car in ('tt', 'leon', 'gran', 'etron') else PLASTIC, 26)
        B.turn(a, x, 0, .0006, [(.034, 0), (.0001, 0)], 'c:070708:90:0', 24)
    a = top_(z1 - .11)
    B.pad(a, 0, 0, -.004, .165, .250, .042, .024, colour(st['seat'][0], 70), soft=.014)

    # ------------------------------------------------ floor and wall in front of the feet
    back = min(room.ray([.1, room.sill(eye[2] + .9) - .12, eye[2] + .8], [0, 0, 1]) + eye[2] + .8, eye[2] + 2.4)
    zr = min(eye[2] + 1.02, back - .28)  # where the rear bench leans
    if car in ('wrangler',):
        zr = eye[2] + .74
    zz = np.r_[wz - .02, wz + .02, wz + .08, np.linspace(wz + .20, zr + .10, 14)]
    toe = wz + .16
    yy = lambda z: fy + .012 + (yt - .32 - fy) * S2(z, toe + .10, wz + .02)
    F_ = np.array([[(a * (room.side(np.maximum(yy(z), fy + .03), z) - .060), yy(z) + .10 * np.exp(-(a * 5.2) ** 4), z) for a in np.linspace(-1, 1, 25)] for z in zz])
    B.grid(F_, colour(st['carpet'], 95), (0, 1, .3, 0))
    from traffic_lids import BOOT
    zz, low = np.linspace(zr + .10, back - .01, 6), min(fy + .20, min(y for x, y in BOOT[car][0]) - .085)
    B.grid(np.array([[(a * min(room.side(low + .08, z) - .01, .62 if z > back - .25 else 9), low, z) for a in (-1, -.5, 0, .5, 1)] for z in zz]), colour(st['carpet'], 95), (0, 1, 0, 0))  # boot
    zf_ = F_[:, 12, 2]

    def ground(x, z):
        i = np.clip(np.interp(z, zf_, np.arange(len(zf_))), 0, len(zf_) - 1.001)
        a, b = F_[int(i)], F_[int(i) + 1]
        return np.interp(x, a[:, 0], a[:, 1]) * (1 - i % 1) + np.interp(x, b[:, 0], b[:, 1]) * (i % 1)
    for x in (eye[0], -eye[0]):  # mats
        m_ = np.array([[(x + a * .19, max(ground(x + a * .19 + q, z) for q in (-.03, 0, .03)) + .010, z) for a in np.linspace(-1, 1, 9)] for z in np.linspace(toe + .02, eye[2] - .28, 17)])
        B.grid(m_, 'c:%s:95:0' % st['lower'] if car not in ('etron', 'beetle', 'a2') else 'c:3a3a3c:95:0', (0, 1, 0, 0))
    # pedals
    zp = min(C[2] - .30, toe + .16)
    for x, w, l, y in (((.13, .050, .115, .155), (.0, .070 if st['lever'] == 'AUTO' else .052, .058, .185)) + (((-.115, .052, .058, .185),) if st['lever'] != 'AUTO' else ())):
        f = Face((eye[0] + .035 + x, max(yy(zp), fy) + y - .03, zp + .012), (1, 0, 0), (0, 1, -.55))
        B.pad(f, 0, 0, 0, w, l, .010, .006, RUBBER if car not in ('tt', 'leon', 'minis') else ALU, soft=.002)
        for k in range(4):
            B.box(f, 0, (k - 1.5) * l / 5, .009, w * .8, .004, .003, RUBBER, .001)
        B.tube([f.p(0, 0, 0), f.p(0, .06, -.05), f.p(0, .20, -.09)], .007, 'c:3a3b3d:45:1', 8)
    # column with its levers
    col = np.array([0, 0, 0]) + C
    f = Face(C - axis * .055, (1, 0, 0), (0, np.cos(tilt), -np.sin(tilt)))
    rows = [[f.p(a * wx, b * wy_ - .014, z) for a, b in rounded(2, 2, .7, 4)] for wx, wy_, z in ((.052, .044, .012), (.058, .050, 0), (.060, .056, -.06), (.066, .060, -.19))]
    B.of(PLASTIC).loft(rows, (0, 0, 0), 0)
    for s in (-1, 1):
        a = f.p(s * .055, .012, -.012)
        B.tube([a, f.p(s * .10, .020, -.010), f.p(s * .150, .030, -.004)], [.0065, .0060, .0075], PLASTIC, 10)
        B.tube([f.p(s * .150, .030, -.004), f.p(s * .185, .036, 0)], [.0105, .0095], PLASTIC, 12)
    B.turn(Face(f.p(.060, -.030, -.07), (0, 0, -1), (0, 1, 0)), 0, 0, 0, [(.013, 0), (.013, .004), (.009, .005), (.0001, .005)], CHROME, 18)

    # ------------------------------------------------ doors and sides
    if doors:
        B.mesh = {}
    door_z = (wz + .06, eye[2] + .28)
    for s in (-1, 1):
        name = 'door_l' if s < 0 else 'door_r'
        door, behind = edges[name], edges.get('r' + name)

        def lower_edge(poly, z):
            import shapely
            line = poly.intersection(shapely.LineString([(z, -1), (z, 3)]))
            return (line.bounds[1] if not line.is_empty else fy) + .010

        def upper_edge(poly, z):
            import shapely
            line = poly.intersection(shapely.LineString([(z, -1), (z, 3)]))
            return line.bounds[3] if not line.is_empty else 9

        def card(z0_, z1_, front, poly):
            zs_ = np.linspace(z0_, z1_, 31 if front else 15)
            arm = min(room.sill(eye[2]) - .20, C[1] - .165)
            G = []
            for z in zs_:
                y1 = room.sill(z) - .004
                if poly is not None:
                    y1 = min(y1, upper_edge(poly, z) - .006)
                bottom = lower_edge(poly, z) if poly is not None else fy - .01
                e = S2(z, zf - .02, zf + .10) * S2(z, z1_ - .02, z1_ - .10) if front else .3 * S2(z, z0_ + .02, z0_ + .08)
                l = [(y1 - .012, .002), (y1 + .004, .020), (y1 - .006, .040), (y1 - .035, .046), (arm + .065, .044 + .004 * e), (arm + .040, .050 + .012 * e), (arm + .022, .056 + .046 * e), (arm, .058 + .050 * e), (arm - .022, .056 + .036 * e),
                     (arm - .050, .050 + .006 * e), (fy + .22, .050), (fy + .18, .058 + .022 * e), (fy + .10, .056 + .026 * e), (fy + .055, .050), (fy - .01, .048)]
                l = [(a, b) for a, b in l if a > bottom + .012] + [(bottom, .048)]
                l = smooth_line(l, 34)
                G.append(np.c_[s * (room.side(l[:, 0], z) - l[:, 1]), l[:, 0], np.full(34, z)])
            G = np.array(G)
            middle = G[15 if front else 7, :, 1]
            m0 = max(int(np.argmin(np.abs(middle - (middle.max() - .049)) + (np.arange(34) > 20))), 2)
            m1 = int(np.argmin(np.abs(G[15 if front else 7, :, 1] - (arm + .045))))
            m2 = int(np.argmin(np.abs(G[15 if front else 7, :, 1] - (arm - .045))))
            m1 = max(m1, m0 + 3)
            m2 = max(m2, m1 + 3)
            look = (-s, 0, 0, 0)
            B.grid(G[:, :m0 + 1], dash if not st.get('vase') else 'paint', look)
            B.grid(G[:, m0:m1 + 1], colour(st['door'], 80), look)
            B.grid(G[:, m1:m2 + 1], dash, look)
            B.grid(G[:, m2:], lower, look)

            def place(z, y):
                i = np.clip((z - z0_) / (z1_ - z0_) * (len(zs_) - 1), 0, len(zs_) - 1.001)
                l = G[int(i)] * (1 - i % 1) + G[int(i) + 1] * (i % 1)
                k = int(np.argmin(np.abs(l[:, 1] - y)))
                lo, hi = l[max(k - 1, 0)], l[min(k + 1, 33)]
                return Face((l[k, 0], y, z), (0, 0, s), lo - hi if (lo - hi)[1] > 0 else hi - lo)
            return place, arm
        def plain(z0_, z1_, y1):
            """Trim of the body before, below and behind the doors"""
            if z1_ - z0_ > .02:
                g = np.array([[(s * (float(room.side(y, z)) - .056), y, z) for y in np.linspace(fy - .01, y1(z) if callable(y1) else y1, 9)] for z in np.linspace(z0_, z1_, 9)])
                B.grid(g, lower, (-s, 0, 0, 0))
        z0d, _, z1d, _ = door.bounds
        z1d = min(z1d, max(z for z, y in door.exterior.coords if y < room.sill(z) - .02))
        plain(wz + .04, z0d + .004, room.sill)
        around, room.arches = room.arches, []
        B.now = name
        place, arm = card(z0d + .008, z1d - .008, True, door)
        zc = C[2]
        f = place(zc + .02, arm + .105)  # the lever that opens the door in its shell
        B.pad(f, 0, 0, -.003, .115, .042, .005, .018, PLASTIC, soft=.0015)
        B.pad(f, .012 * s, .001, .001, .080, .020, .012, .008, CHROME if car not in ('patrol', 'wrangler', 'micra') else PLASTIC, soft=.003)
        f = Face(place(zc + .16, arm).at + [-s * .004, .026, 0], (0, 0, s), (-s, .25, 0))
        f = Face((s * (float(room.side(arm, zc + .15)) - .088), arm + .020, zc + .15), (0, 0, s), (s, 0, 0)) if s < 0 else Face((s * (float(room.side(arm, zc + .15)) - .088), arm + .020, zc + .15), (0, 0, s), (s, 0, 0))
        if f.o[1] < 0:
            f = Face(f.at, -f.r, f.u)
        B.pad(f, 0, 0, -.004, .130, .036, .010, .010, GLOSS, soft=.002)
        for k in range(4 if s < 0 else 1):
            B.key(f.on(0, 0, .006), (k - 1.5) * .029 if s < 0 else 0, 0, .023, .024, 'win' if k < 3 else 'lock', .004)
        f = place(max(zf + .16, z0d + .15), max(fy + .145, lower_edge(door, max(zf + .16, z0d + .15)) + .10))
        B.turn(f, 0, 0, -.004, [(.082, 0), (.082, .007), (.078, .010), (.074, .006)], PLASTIC, 36)
        B.turn(f, 0, 0, 0, [(.075, .0045), (.0001, .010)], 'c:101011:92:0', 30)
        for k in range(4):
            B.turn(f, 0, 0, .0052 + .0009 * (3 - k), [(.016 + k * .016, 0), (.0172 + k * .016, .0012), (.0184 + k * .016, 0)], PLASTIC, 28)
        B.now = 'body'
        end = min(zr + .16, back - .03)
        if behind is not None:
            r0, _, r1, _ = behind.bounds
            r1 = max(z for z, y in behind.exterior.coords if y < room.sill(z) - .02)
            plain(z1d - .004, r0 + .004, room.sill)
            B.now = 'rdoor_l' if s < 0 else 'rdoor_r'
            hold = card(max(r0, z1d) + .008, r1 - .008, False, behind)[0]
            f = hold(zc + .16 + (r0 - z0d), arm + .105)
            B.pad(f, 0, 0, -.003, .115, .042, .005, .018, PLASTIC, soft=.0015)
            B.pad(f, .012 * s, .001, .001, .080, .020, .012, .008, CHROME, soft=.003)
            B.now, room.arches = 'body', around
            plain(r1 - .004, end, room.sill)
            for a, b, poly in ((z0d, z1d, door), (r0, r1, behind)):
                plain(a, b, lambda z: lower_edge(poly, np.clip(z, a + .01, b - .01)) + .002)
        else:
            room.arches = around
            plain(z0d, z1d, lambda z: lower_edge(door, np.clip(z, z0d + .01, z1d - .01)) + .004)
            card(z1d + .004, end, False, None)
        # the post between them, and the step below the door
        a, b = max(door_z[0], wheels[0][2] + reach + .02), min(zr, wheels[1][2] - reach - .02)
        B.box(Face((s * (float(room.side(fy + .03, eye[2])) - .062), fy + .030, (a + b) / 2), (0, 0, 1), (0, 1, 0)), 0, 0, -.035, b - a, .050, .070, lower, .008)

    if doors:
        return finish(B), C, axis
    # ------------------------------------------------ seats
    hip = eye + [0, -.66 if car not in ('patrol', 'wrangler') else -.68, .125]
    hip[1] = max(hip[1], fy + .235)
    if st['build']:
        tall_ = min(.60, eye[1] - hip[1] - .04)
        for x in (eye[0], -eye[0]):
            w = min(.50, 2 * (float(room.side(hip[1], eye[2])) - .075 - abs(x)), 2 * (abs(x) - .095))
            seat(B, (x, hip[1], hip[2]), w, tall_, st, sport=1.3 if car == 'minis' else 1.0 if car != 'wrangler' else .6)
            B.box(Face((x, (hip[1] + fy) / 2 - .03, hip[2] - .22), (1, 0, 0), (0, 1, 0)), 0, 0, -.20, w * .8, hip[1] - fy - .08, .40, 'c:1c1c1e:70:0', .01)
        wide = 2 * (min(float(room.side(hip[1] + .05, zr - .2)), float(room.side(hip[1] + .3, zr))) - .06)
        n = 2 if car in ('minis', 'wrangler') else 3
        if car == 'wrangler':
            wide = min(wide, 1.02)
        for k in range(n):
            seat(B, ((k - (n - 1) / 2) * wide / n, hip[1] + .015, zr), wide / n * 1.03, tall_ * .92, st, lean=20, rest=n == 2 or k != 1, sport=.35)
        B.box(Face((0, fy + .12, zr - .22), (1, 0, 0), (0, 1, 0)), 0, 0, -.22, wide * .98, hip[1] - fy - .02, .44, 'c:1c1c1e:70:0', .01)
    if car not in ('wrangler', 'patrol'):  # cover above the boot
        zs_ = np.linspace(zr + .20, back - {'tt': .42, 'beetle': .30, 'leon': .16}.get(car, .05), 5)
        y = room.sill(eye[2] + .8) - .035
        wide = [min(room.ray([.02, y + d, z], [1, 0, 0]) + .02 for d in (-.04, 0, .03)) - .03 for z in zs_]
        g = np.array([[(a * min(room.side(y - .03, z) - .02, w_), y + .006 * (1 - abs(a)), z) for a in np.linspace(-1, 1, 9)] for z, w_ in zip(zs_, wide)])
        if zs_[-1] - zs_[0] > .08:
            B.grid(g, colour(st['carpet'], 95), (0, 1, 0, 0))
            B.grid(g - [0, .015, 0], colour(st['carpet'], 95), (0, -1, 0, 0))

    # ------------------------------------------------ under the roof: sun visors, lamp
    if car != 'wrangler':
        z, y = wz, None
        while z < eye[2] + .3:
            d = room.ray([.36, wy + .02, z], [0, 1, 0])
            if d < 1 and wy + d > eye[1] + .06:
                y = wy + .02 + d
                break
            z += .02
        if y:
            z += .015
            y1 = wy + .02 + min(room.ray([.36, wy + .02, z + .15], [0, 1, 0]), 1)
            d = unit([0, (y1 if y1 < y + .2 else y + .03) - y, .15])
            for s in (-1, 1):
                f = Face(np.array([s * .36, y - .020, z + .085]) + [0, d[1] / d[2] * .075, 0], (1, 0, 0), -d)
                if f.o[1] > 0:
                    f = Face(f.at, -f.r, f.u)
                B.pad(f, 0, 0, -.004, .36, .150, .017, .022, 'c:8e8d88:85:0', soft=.006)
                B.sign(f, .12, .05, .0135, .040, .010, 'airbag')
            yl = wy + .02 + min(room.ray([.04, wy + .02, z + .13], [0, 1, 0]), 1)
            if yl < y + .2:
                f = Face((0, yl - .004, z + .13), (1, 0, 0), (0, 0, -1))
                f = Face(f.at, -f.r, f.u) if f.o[1] > 0 else f
                B.pad(f, 0, 0, -.004, .150, .110, .022, .016, 'c:8e8d88:75:0', soft=.006)
                B.pad(f, 0, .012, .016, .100, .040, .004, .010, 'c:e8e8e2:20:0', soft=.0015)
                for k in (-1, 1):
                    B.key(f.on(0, 0, .017), k * .035, -.030, .022, .014, 'light')

    if car == 'wrangler':  # rear bumper with its hooks, below the plate
        back_ = max(p[:, 2].max() for g, m, p, *_ in parts if m == 'paint')
        B.box(Face((0, .545, back_ - .02), (1, 0, 0), (0, 1, 0)), 0, 0, 0, 1.62, .135, .085, 'c:1b1b1c:60:0', .012)
        for s in (-1, 1):
            B.box(Face((s * .40, .50, back_ - .30), (1, 0, 0), (0, 1, 0)), 0, 0, 0, .09, .10, .30, 'c:161617:70:0', .006)
            B.tube(smooth_line([(s * .62, .56, back_ + .06), (s * .62, .56, back_ + .11), (s * .62, .52, back_ + .13), (s * .62, .49, back_ + .10)], 12), .011, 'c:55575b:50:1', 10)
    # ------------------------------------------------ what one sees through the grille and beside the wheels
    black = 'c:0c0c0d:90:0'
    for e in (0, 1):
        w = np.asarray(wheels[e], float)
        r = reach
        low = np.degrees(np.arcsin(np.clip((.24 if fy < .4 else fy - .06) - w[1], -.9 * r, 0) / r))
        a = np.radians(np.linspace(low, 180 - low, 24))
        for s in (-1, 1):
            xo = min(abs(w[0]) + .05, outer[e] - .02) if e else abs(w[0]) + .02
            xo = .64 if car == 'wrangler' else xo
            L = np.array([[(s * x, w[1] + r * np.sin(q), w[2] + r * np.cos(q)) for x in (xo, .50)] for q in a])
            B.grid(L, colour(st['carpet'], 95), tuple(w * [s, 1, 1]))
            q = L[:, 1]
            B.of(st['carpet'] and colour(st['carpet'], 95)).put(np.r_[q, [[s * .50, w[1], w[2]]]], (s, 0, 0), [[k, k + 1, 24][::1 if s < 0 else -1] for k in range(23)], (0, 0, 0), 0)
    lo = min(p[:, 2].min() for g, m, p, *_ in parts if m == 'paint')
    hi = max(p[:, 2].max() for g, m, p, *_ in parts if m == 'paint')
    zg = lo + .36
    G = np.array([[(x, y, zg) for x in np.linspace(-.80, .80, 9)] for y in (0, 1)])
    for i in range(9):
        x = G[0, i, 0]
        x = G[:, i, 0] = np.clip(x, *(np.array([-1, 1]) * (min(room.ray([.05, y, zg], [1, 0, 0]) for y in (.45, .55, .65)) + .02)))[()]
        G[0, i, 1], G[1, i, 1] = (fy - .02 if fy > .4 else .22), .40 + min(room.ray([x if abs(x) > .03 else .03, .40, zg], [0, 1, 0]), .40) - .02
    yb = fy - .05 if fy > .4 else min(fy - .03, .24)
    q = (-.60, .60) if fy > .4 and car != 'etron' else (-.70, .70)
    B.grid(np.array([[(x * k, yb, z) for x in q] for z, k in ((lo + .36, 1), (hi - .55, 1), (hi - .30, .80))]), black, (0, -1, 0, 0))
    out = []
    for (part, mat), m in B.mesh.items():
        p, n, c, u, k, t = m.arrays()
        out.append((part, mat, p, n, u, t[:, ::1]))
    return out, C, axis


def finish(B):
    out = []
    for (part, mat), m in B.mesh.items():
        p, n, c, u, k, t = m.arrays()
        out.append((part, mat, p, n, u, t))
    return out


def screens(car, parts, eye, wheels, wr, edges):
    """Pictures on the screens of the cars whose cabins came with the model"""
    B = Cabin()
    if car == 'niro':
        wall = [x for x in parts if x[1] in ('paint', 'glass') or x[0].startswith(('door', 'rdoor')) or x[1].startswith('c:77')]
        wall = [(x[0], 'black' if x[1].startswith('c:') else x[1], *x[2:]) for x in wall]
        return build(car, wall, eye, wheels, wr, edges, True)[0]
    if car == 'mini21':  # trim before the backs of the rear lamps
        for x in (-1, 1):
            B.box(Face((x * .645, .755, 1.42), (1, 0, 0), (0, 1, 0)), 0, 0, -.02, .20, .42, .02, 'c:26272a:70:0', .004)
    if car == 'ccc':
        f = Face((0, 1.075, -.665), (1, 0, 0), (0, 1, -.16))
        B.pad(f, 0, 0, -.012, .235, .125, .014, .010, GLOSS, soft=.003)
        B.sign(f, 0, 0, .0024, .212, .112, 'screen_benz')
        B.box(f, 0, -.070, -.012, .10, .06, .012, PLASTIC, .003)
    return finish(B)


def cap(x, r, sign):
    """Cap in the middle of a rim"""
    B = Cabin()
    f = Face((x, 0, 0), (0, 0, -1), (0, 1, 0))
    B.turn(f, 0, 0, -.010, [(r, 0), (r, .012), (r * .93, .0145), (r * .80, .0155), (.0001, .0165)], 'c:3a3b3e:30:1' if sign else 'c:8d8f93:28:1', 28)
    if sign:
        B.sign(f, 0, 0, .0070, r * 1.5, r * 1.5, sign, round_=True)
    return finish(B)
