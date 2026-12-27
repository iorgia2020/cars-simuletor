"""Makes the BMW M4 Competition of the game from the source model: scale, parts, materials, brake calipers, number plates,
light baked into every corner. Writes game/data/cars/bmw_m4_competition_2022/car.gcm.  build_car.py [rays per point]"""
import json
import os
import re
import struct
import sys

import numpy as np
from scipy.sparse import coo_matrix
from scipy.sparse.csgraph import connected_components

ROOT = os.path.join(os.path.dirname(os.path.abspath(__file__)), '..')
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import raytrace  # noqa: E402
import symbols  # noqa: E402

NAME = 'bmw_m4_competition_2022'
SOURCE = os.path.join(ROOT, 'assets', 'cars', NAME, 'source.glb')
OUT = os.path.join(ROOT, 'game', 'data', 'cars', NAME)
WHEELBASE = 2.857
RADIUS = {1: 0.3375, 3: 0.3375, 2: 0.3395, 4: 0.3395}  # 275/35 ZR19 in front, 285/30 ZR20 behind; the wheels of the source are 5 % too large
WIDTH = {1: 0.283, 3: 0.283, 2: 0.293, 4: 0.293}
MAT = {m: i for i, m in enumerate(re.findall(r'^CAR_MATERIAL\((\w+)\)', open(os.path.join(ROOT, 'shaders', 'carmaterials.inc')).read(), re.M))}
GLASS = MAT['WINDSCREEN']
glassy = lambda m: (np.asarray(m) >= GLASS) & (np.asarray(m) <= MAT['REARGLASS'])
CELLS = {'roundel': (0, 0, 512, 512), 'm4': (512, 0, 1024, 192), 'm': (512, 192, 1024, 384), 'plate': (0, 512, 1024, 736), 'm3': (0, 768, 512, 960)}  # badge texture, 1024 x 1024


def load():
    f = open(SOURCE, 'rb').read()
    n = struct.unpack('<I', f[12:16])[0]
    j, b = json.loads(f[20:20 + n]), f[20 + n + 8:]
    kind = {5121: 'u1', 5123: '<u2', 5125: '<u4', 5126: '<f4'}
    width = {'SCALAR': 1, 'VEC2': 2, 'VEC3': 3}

    def read(i):
        a = j['accessors'][i]
        v = j['bufferViews'][a['bufferView']]
        t, k = np.dtype(kind[a['componentType']]), width[a['type']]
        return np.ndarray((a['count'], k), t, b, v.get('byteOffset', 0) + a.get('byteOffset', 0), (v.get('byteStride') or t.itemsize * k, t.itemsize)).copy()

    meshes = []
    for m in j['meshes']:
        p = m['primitives'][0]
        meshes.append(dict(mat=j['materials'][p['material']]['name'], v=read(p['attributes']['POSITION']).astype(float), n=read(p['attributes']['NORMAL']).astype(float),
                           uv=read(p['attributes']['TEXCOORD_0']).astype(float),
                           i=read(p['indices']).reshape(-1, 3).astype(np.int64)))
    centre = [(m['v'].min(0) + m['v'].max(0)) / 2 for m in meshes if m['mat'] == 'Rubber']
    scale = WHEELBASE / abs(centre[0][1] - centre[1][1])
    zero = np.array([0, (centre[0][1] + centre[1][1]) / 2, 0])
    for m in meshes:  # x to the right, y up, z backwards, metres
        v = (m['v'] - zero) * scale
        m['v'] = np.stack([-v[:, 0], -v[:, 2], -v[:, 1]], 1)
        m['n'] = np.stack([-m['n'][:, 0], -m['n'][:, 2], -m['n'][:, 1]], 1)
        m['n'] /= np.linalg.norm(m['n'], axis=1, keepdims=True) + 1e-12
    return meshes


def split(meshes):
    """All triangles in one list, with the number of the connected piece (sorted by size inside every mesh)."""
    P, N, C, T, info = [], [], [], [], []
    for k, m in enumerate(meshes):
        q = np.round(m['v'] / 2e-4).astype(np.int64)
        w = np.unique(q, axis=0, return_inverse=True)[1].reshape(-1)
        t = w[m['i']]
        g = coo_matrix((np.ones(len(t) * 2), (np.r_[t[:, 0], t[:, 1]], np.r_[t[:, 1], t[:, 2]])), (w.max() + 1,) * 2)
        label = connected_components(g, False)[1][t[:, 0]]
        _, inv, count = np.unique(label, return_inverse=True, return_counts=True)
        order = np.argsort(-count)
        rank = np.empty_like(order)
        rank[order] = np.arange(len(order))
        P.append(m['v'][m['i']])
        N.append(m['n'][m['i']])
        T.append(m['uv'][m['i']])
        C.append(len(info) + rank[inv.reshape(-1)])
        info += [(k, m['mat'], int(count[x])) for x in order]
    return np.concatenate(P), np.concatenate(N), np.concatenate(C), info, np.concatenate(T)


def classify(P, N, C, info):
    """Material and part of every triangle."""
    c, n = P.mean(1), N.mean(1)
    n /= np.linalg.norm(n, axis=1, keepdims=True) + 1e-12
    x, y, z = c.T
    ax = np.abs(x)
    mat = np.full(len(P), -1)
    src = np.array([i[1] for i in info])[C]
    mesh = np.array([i[0] for i in info])[C]
    size = np.array([i[2] for i in info])[C]

    def put(name, where):
        mat[where] = MAT[name]

    def ids(*a):
        return np.isin(C, a)

    put('PAINT', src == 'Paint')
    # ---- black parts outside and inside
    black = (src == 'Carbon') & (mesh < 8)
    outside = (z < -0.97) | (z > 1.95) | (y < 0.24) | (ax > 0.86)
    put('PLASTIC', black & outside)
    put('TRIM', black & ~outside)
    arch = np.zeros(len(P), bool)
    for zz in (-WHEELBASE / 2, WHEELBASE / 2):
        r = np.stack([y - 0.35, z - zz], 1)
        d = np.linalg.norm(r, axis=1)
        arch |= (d < 0.52) & ((r * n[:, 1:]).sum(1) < 0) & (ax < 0.90)
    skirt = ids(587)
    put('GLOSS', skirt & ~arch & ~((n[:, 1] < -0.75) & (y < 0.30)))
    put('PLASTIC', skirt & arch)
    side = ids(588, 589)
    put('GLOSS', side)
    put('RUBBER', side & (n[:, 0] * np.sign(x) < -0.2) & (ax < 0.84))
    put('MIRROR', side & (n[:, 2] > 0.90) & (ax > 0.87) & (y > 0.92) & (y < 1.10) & (z > -0.46))
    roof = ids(590)
    put('GLOSS', roof)
    put('PLASTIC', roof & (z < -0.80) & (y < 1.02))
    put('RUBBER', roof & (z > 1.94))
    put('CARBON', roof & (y > 1.2) & (n[:, 1] > 0.3) & (z > -0.10) & (z < 1.242))
    put('CARBON', ids(593, 594, 595, 596, 599, 600))
    put('GLOSS', ids(598, 605, 606, 617, 616, 604 + 0) | (black & (z < -2.10) & (ax < 0.36) & (y > 0.25)))
    put('EXHAUST', ids(601, 602, 603, 604))
    put('BELT', ids(649, 652))
    put('ALU', ids(643, 644, 647, 676, 712, 717, 632, 633) & True)
    put('GLOSS', ids(630))
    put('RUBBER', ids(648, 650))
    # ---- cabin
    cabin = src == 'Leather'
    put('TRIM', cabin)
    put('SYMBOL', ids(*symbols.PIECES))
    put('PEDAL', ids(*symbols.PEDALS))
    shell = ids(145)
    put('LEATHER', shell)
    put('CLOTH', shell & ((y > 1.12) | ((z > 1.12) & (y > 0.84)) | ((ax > 0.58) & (y > 0.96) & (z > -0.80) & (z < 1.7))))
    put('CARPET', shell & (((y < 0.44) & (np.abs(n[:, 1]) > 0.55)) | ((z < -0.62) & (y < 0.62) & (ax < 0.66))))
    put('SEAT', ids(146, 147, 149, 150, 151, 249, 250, 658, 665))
    put('LEATHER', ids(148, 152, 153, 157, 162))
    put('CLOTH', ids(174, 175, 194))
    put('CARPET', ids(163, 171, 176, 177))
    put('PIPING', ids(172, 173, 218, 219, 220, 221, 270, 271, 272, 273, 276, 281, 303))
    put('ALU', ids(170, 217, 193, 201, 280, 305, 306, 353, 354, 363))
    put('AMBIENT', ids(227, 262, 255, 287, 302, 278, 279))
    put('SCREEN_DIAL', ids(185))
    put('SCREEN_MID', ids(349))
    put('GLOSS', ids(164, 204, 304, 292, 265, 266, 158))
    # ---- lamps
    lamps = src == 'Plastic'
    put('LAMP_INSIDE', lamps)
    put('CHROME', ids(924, 925, 926, 927))
    put('LAMP_THIRD', ids(970))
    put('LAMP_TURN', ids(950, 951))
    put('LAMP_INSIDE', ids(962, 963))
    put('LED_LOW', ids(971, 972, 942, 943, 948, 949))
    put('LED_HIGH', ids(973, 974, 940, 941))
    put('LED_DAY', ids(975, 976, 977, 978))
    put('LAMP_REAR', src == 'material')
    put('REFLECTOR', ids(36, 37))
    # ---- glass
    glass = src == 'Glass'
    put('WINDOW', glass)
    put('WINDSCREEN', ids(12, 13))
    put('HEADGLASS', ids(10, 11, 20, 21))
    put('REARGLASS', ids(18, 19, 22, 23))
    put('LAMP_REVERSE', ids(30, 31))
    put('LAMP_PLATE', ids(28, 29))
    # ---- badges and wheels
    put('ALU', src == 'Badges')
    put('BADGE', ids(2, 3, 4, 5, 6, 7, 8, 9))
    put('RIM', src == 'Metal')
    put('TYRE', src == 'Rubber')
    put('DISC', src == 'MetalScratched')
    assert (mat >= 0).all(), sorted(set(src[mat < 0]))
    part = np.where(mesh < 8, 0, 1 + (mesh - 8) // 3)  # 0 body, 1 front left, 2 rear left, 3 front right, 4 rear right
    steering = ids(148, 616, 157, 265, 266, 4, 6, 230, 347, 351, 440, 441, 634, 647, 643, 644) | (ids(*[i for i, q in enumerate(info) if q[1] == 'Leather' and q[2] <= 60 and i > 200]))
    # What is inside the cabin gets its light through the windows
    lo = np.full((len(info), 3), 1e9)
    hi = np.full((len(info), 3), -1e9)
    np.minimum.at(lo, C, P.min(1))
    np.maximum.at(hi, C, P.max(1))
    mid = (lo + hi) / 2
    room = (np.abs(mid[:, 0]) < 0.76) & (mid[:, 1] > 0.24) & (mid[:, 1] < 1.33) & (mid[:, 2] > -0.95) & (mid[:, 2] < 1.9) & (hi[:, 2] - lo[:, 2] < 2.0)
    cabin = (src == 'Leather') | ((src == 'Carbon') & room[C]) | ids(4, 6, 0, 1, 970)
    cabin |= side & (n[:, 0] * np.sign(x) < -0.2) & (ax < 0.84)
    cabin |= (src == 'Glass') & ids(13, 14, 25, 27)  # the inner sheets of the windows
    door = ids(16, 17)
    cabin |= door & (n[:, 0] * np.sign(x) < 0)
    cabin |= roof & (n[:, 1] < -0.3) & (z > -0.75) & (z < 1.9) & (y > 1.0)
    return mat, part, steering, cabin


def plane_of(points):
    m = points.mean(0)
    u, s, vt = np.linalg.svd(points - m, full_matrices=False)
    return m, vt[2]


def subdivide(P, N, extra, longest, passes=4):
    """Cuts long edges in half. The rule looks only at the edge, so neighbours stay closed."""
    for _ in range(passes):
        e = np.linalg.norm(P[:, [1, 2, 0]] - P, axis=2) > longest  # edges 0-1, 1-2, 2-0
        code = e[:, 0] + 2 * e[:, 1] + 4 * e[:, 2]
        if not code.any():
            break
        mp, mn = (P + P[:, [1, 2, 0]]) / 2, N + N[:, [1, 2, 0]]
        mn /= np.linalg.norm(mn, axis=2, keepdims=True) + 1e-12
        A, B = np.concatenate([P, mp], 1), np.concatenate([N, mn], 1)  # corners 0 1 2, middles 3 4 5
        rule = {0: [(0, 1, 2)], 1: [(0, 3, 2), (3, 1, 2)], 2: [(0, 1, 4), (0, 4, 2)], 4: [(0, 1, 5), (5, 1, 2)], 3: [(3, 1, 4), (0, 3, 4), (0, 4, 2)], 6: [(5, 4, 2), (0, 1, 4), (0, 4, 5)],
                5: [(0, 3, 5), (3, 1, 2), (3, 2, 5)], 7: [(0, 3, 5), (3, 1, 4), (5, 4, 2), (3, 4, 5)]}
        op, on, oe = [], [], []
        for k, tris in rule.items():
            q = code == k
            for t in tris:
                op.append(A[q][:, t])
                on.append(B[q][:, t])
                oe.append(extra[q])
        P, N, extra = np.concatenate(op), np.concatenate(on), np.concatenate(oe)
    return P, N, extra


def smooth_normals(P, angle=35):
    """Normals for shapes made here."""
    f = np.cross(P[:, 1] - P[:, 0], P[:, 2] - P[:, 0])
    a = np.linalg.norm(f, axis=1, keepdims=True)
    u = f / (a + 1e-15)
    key = np.unique(np.round(P.reshape(-1, 3) / 1e-5).astype(np.int64), axis=0, return_inverse=True)[1].reshape(-1)
    N = np.empty_like(P)
    order = np.argsort(key)
    start = np.r_[0, np.nonzero(np.diff(key[order]))[0] + 1, len(key)]
    limit = np.cos(np.radians(angle))
    for a0, b0 in zip(start[:-1], start[1:]):
        g = order[a0:b0]
        t = g // 3
        w = (u[t] @ u[t].T > limit) @ f[t]
        N.reshape(-1, 3)[g] = w / (np.linalg.norm(w, axis=1, keepdims=True) + 1e-15)
    return N


def extrude(sections):
    """Closed body from a list of outlines with the same number of points."""
    s = np.array(sections)
    k, m = s.shape[:2]
    T = []
    for i in range(k - 1):
        for j in range(m):
            a, b, c, d = s[i, j], s[i, (j + 1) % m], s[i + 1, (j + 1) % m], s[i + 1, j]
            T += [(a, b, c), (a, c, d)]
    for i, flip in ((0, False), (k - 1, True)):
        mid = s[i].mean(0)
        for j in range(m):
            t = (mid, s[i, (j + 1) % m], s[i, j])
            T.append(t[::-1] if flip else t)
    return np.array(T)


def caliper(front):
    """Brake caliper around the disc: wheel centre at 0, x to the outside of the car, seen from the right side."""
    ro, ri, half, reach = (0.202, 0.112, 0.063, 0.62) if front else (0.195, 0.122, 0.055, 0.40)
    out = []
    prof = []  # cross-section in (radius, x): bridge over the disc and two cheeks, round edges
    for r, w in ((ri, 0.72), (ri + 0.010, 0.95), (ri + 0.028, 1.0), (ro - 0.022, 1.0), (ro + 0.004, 0.90), (ro + 0.017, 0.62)):
        prof.append((r, half * w))
    prof = prof + [(r, -w) for r, w in reversed(prof)]
    for k in np.linspace(-1, 1, 25):
        a = k * reach
        t = abs(k)
        thin = 1 - 0.34 * max(0, (t - 0.80) / 0.20) ** 2
        rib = 1 + (0.030 if front and 0.10 < (t * 3 % 1) < 0.72 and t < 0.9 else 0)  # six pistons show as three swellings on each side
        out.append([(x * thin * rib, (r if i % 12 in (0, 11) else r) * np.sin(a), (r - (r - (ri + ro) / 2) * (1 - thin)) * np.cos(a)) for i, (r, x) in enumerate(prof)])
    return extrude(out)


def badge_picture():
    from PIL import Image, ImageDraw, ImageFilter, ImageFont
    S = 4
    im = Image.new('RGBA', (1024 * S, 1024 * S), (0, 0, 0, 0))
    d = ImageDraw.Draw(im)
    bold = '/usr/share/fonts/truetype/freefont/FreeSansBold.ttf'
    # Roundel: silver rim, black ring with letters, quarters
    c, r = 256 * S, 250 * S
    d.ellipse((c - r, c - r, c + r, c + r), fill=(205, 208, 212, 255))
    r1 = 238 * S
    d.ellipse((c - r1, c - r1, c + r1, c + r1), fill=(12, 12, 14, 255))
    r2, r3 = 148 * S, 140 * S
    d.ellipse((c - r2, c - r2, c + r2, c + r2), fill=(205, 208, 212, 255))
    for q, col in ((180, (22, 104, 178)), (270, (240, 242, 244)), (0, (22, 104, 178)), (90, (240, 242, 244))):
        d.pieslice((c - r3, c - r3, c + r3, c + r3), q, q + 90, fill=col + (255,))
    f = ImageFont.truetype(bold, 84 * S)
    for ch, a in (('B', -46), ('M', 0), ('W', 46)):
        g = Image.new('RGBA', (160 * S, 160 * S), (0, 0, 0, 0))
        ImageDraw.Draw(g).text((80 * S, 80 * S), ch, font=f, fill=(240, 242, 244, 255), anchor='mm')
        g = g.rotate(-a, resample=Image.BICUBIC)
        k = 193 * S
        x, y = c + k * np.sin(np.radians(a)), c - k * np.cos(np.radians(a))
        im.alpha_composite(g, (int(x - 80 * S), int(y - 80 * S)))

    def stripes(x, y, h, w):
        for i, col in enumerate(((29, 155, 216), (24, 42, 107), (226, 28, 42))):
            a = x + i * w * 1.08
            d.polygon([(a + h * 0.30, y), (a + h * 0.30 + w, y), (a + w, y + h), (a, y + h)], fill=col + (255,))
        return x + 3 * w * 1.08

    it = ImageFont.truetype('/usr/share/fonts/truetype/freefont/FreeSansBoldOblique.ttf', 190 * S)
    for cell, text in (('m4', 'M4'), ('m', 'M'), ('m3', 'M3')):
        x0, y0, x1, y1 = [v * S for v in CELLS[cell]]
        e = stripes(x0 + 30 * S, y0 + 28 * S, 136 * S, 34 * S)
        d.text((e + 30 * S, y0 + 96 * S), text, font=it, fill=(214, 217, 222, 255), anchor='lm')
    # Greek number plate, 520 x 112 mm
    x0, y0, x1, y1 = [v * S for v in CELLS['plate']]
    d.rounded_rectangle((x0, y0, x1 - 1, y1 - 1), 16 * S, fill=(18, 18, 18, 255))
    d.rounded_rectangle((x0 + 5 * S, y0 + 5 * S, x1 - 6 * S, y1 - 6 * S), 13 * S, fill=(236, 236, 230, 255))
    d.rounded_rectangle((x0 + 5 * S, y0 + 5 * S, x0 + 88 * S, y1 - 6 * S), 13 * S, fill=(10, 50, 150, 255))
    d.rectangle((x0 + 60 * S, y0 + 5 * S, x0 + 88 * S, y1 - 6 * S), fill=(10, 50, 150, 255))
    for i in range(12):
        a = i * np.pi / 6
        px, py = x0 + 46 * S + 27 * S * np.sin(a), y0 + 66 * S - 27 * S * np.cos(a)
        star = [(px + (6 if k % 2 == 0 else 2.5) * S * np.sin(k * np.pi / 5), py - (6 if k % 2 == 0 else 2.5) * S * np.cos(k * np.pi / 5)) for k in range(10)]
        d.polygon(star, fill=(250, 205, 20, 255))
    d.text((x0 + 46 * S, y1 - 58 * S), 'GR', font=ImageFont.truetype(bold, 52 * S), fill=(245, 245, 245, 255), anchor='mm')
    narrow = ImageFont.truetype(bold, 176 * S)
    text = Image.new('L', (1500 * S, 224 * S), 0)
    ImageDraw.Draw(text).text((750 * S, 116 * S), 'YMM - 4022', font=narrow, fill=255, anchor='mm')
    box = text.getbbox()
    text = text.crop(box).resize((860 * S, 146 * S), Image.LANCZOS)
    im.paste((16, 16, 18, 255), (x0 + 112 * S, y0 + 39 * S), text)
    # colour runs out of the edges, so that small mip levels stay clean
    im = im.resize((1024, 1024), Image.LANCZOS)
    a = np.array(im).astype(float)
    solid = np.array(im.convert('RGBa')).astype(float)
    for k in (2, 6, 16, 48):
        b = np.array(Image.fromarray(solid.astype(np.uint8), 'RGBa').filter(ImageFilter.GaussianBlur(k))).astype(float)
        fill = b[..., :3] / np.maximum(b[..., 3:4], 1) * 255
        w = np.clip(a[..., 3:4] / 255, 0, 1)
        a[..., :3] = a[..., :3] * w + np.where(b[..., 3:4] > 0, fill, a[..., :3]) * (1 - w)
    Image.fromarray(np.clip(a, 0, 255).astype(np.uint8), 'RGBA').save(os.path.join(ROOT, 'assets', 'textures', 'badges_a.png'))


def cell_uv(name, u, v):
    x0, y0, x1, y1 = CELLS[name]
    return np.stack([(x0 + u * (x1 - x0)) / 1024, (y0 + v * (y1 - y0)) / 1024], -1)


def planar(P, right, down, pad=0.0):
    a, b = P @ right, P @ down
    return (a - a.min() + pad) / (a.max() - a.min() + 2 * pad), (b - b.min() + pad) / (b.max() - b.min() + 2 * pad)


def octahedral(n):
    n = n / np.maximum(np.abs(n).sum(1, keepdims=True), 1e-9)
    xy = n[:, :2].copy()
    neg = n[:, 2] < 0
    s = np.where(n[:, :2] >= 0, 1.0, -1.0)
    xy[neg] = ((1 - np.abs(n[:, [1, 0]])) * s)[neg]
    return xy


def signs(P, C, T, UV):
    """Every sign on a button gets its place in the picture of the signs. The source model tells which way up it is."""
    found, sizes = [], {}
    for piece, names in symbols.PIECES.items():
        w = np.nonzero(C == piece)[0]
        names = names if isinstance(names, tuple) else (names,)
        group = np.zeros(len(w), int)
        if len(names) > 1:  # separate rectangles: triangles that share corners belong together
            corners = [set(map(tuple, np.round(np.concatenate([P[t] / 2e-4, T[t] / 1e-3], 1)).astype(int))) for t in w]
            group = np.array([min(b for b in range(len(w)) if corners[a] & corners[b]) for a in range(len(w))])
        for name, g in zip(names, np.unique(group)):
            t = w[group == g]
            p, uv = P[t], T[t]
            lo, hi = uv.reshape(-1, 2).min(0), uv.reshape(-1, 2).max(0)
            d1, d2, u1, u2 = p[0, 1] - p[0, 0], p[0, 2] - p[0, 0], uv[0, 1] - uv[0, 0], uv[0, 2] - uv[0, 0]
            det = u1[0] * u2[1] - u1[1] * u2[0]
            if abs(det) < 1e-9:
                continue
            size = [np.linalg.norm((d1 * u2[1] - d2 * u1[1]) / det) * (hi[0] - lo[0]) * 1000, np.linalg.norm((d2 * u1[0] - d1 * u2[0]) / det) * (hi[1] - lo[1]) * 1000]
            key = name
            while key in sizes and abs(np.log(sizes[key][0] / sizes[key][1] / (size[0] / size[1]))) > 0.12:
                key += ' '  # the same sign in another shape
            if key not in sizes or sizes[key][0] < size[0]:
                sizes[key] = size
            found.append((t, key, (uv - lo) / np.maximum(hi - lo, 1e-6)))
    places = symbols.build(sizes)
    for t, key, q in found:
        x0, y0, x1, y1 = places[key]
        UV[t] = np.stack([x0 + q[..., 0] * (x1 - x0), y1 - q[..., 1] * (y1 - y0)], -1)  # the model counts from below
    print(len(found), 'signs,', len(sizes), 'pictures')


def right_size(P, part, mat):
    """Real wheels, body lower by the same amount."""
    sink = 0
    for w in (1, 2, 3, 4):
        q = P[(part == w) & (mat == MAT['TYRE'])].reshape(-1, 3)
        lo, hi = q.min(0), q.max(0)
        c, r, s = (lo + hi) / 2, (hi[1] - lo[1]) / 2, np.sign(lo[0] + hi[0])
        k, face = RADIUS[w] / r, max(abs(lo[0]), abs(hi[0])) * s
        x = part == w
        P[x] = (P[x] - np.array([face, c[1], c[2]])) * np.array([WIDTH[w] / (hi[0] - lo[0]), k, k]) + np.array([face, RADIUS[w], c[2]])
        sink += (r - RADIUS[w]) / 4
    P[(part == 0) | (part == 5)] -= np.array([0, sink, 0])
    print('body lower by %.4f m, roof at %.3f m' % (sink, P[..., 1].max()))


def main():
    rays = int(sys.argv[1]) if len(sys.argv) > 1 else 192
    P, N, C, info, T = split(load())
    mat, part, steer, cabin = classify(P, N, C, info)
    UV = np.zeros((len(P), 3, 2))
    signs(P, C, T, UV)
    right_size(P, part, mat)
    V3 = np.array

    P0, C0 = P, C  # P grows below
    # Steering wheel: axis through the plane of the rim
    rim = P[C == 148].reshape(-1, 3)
    top = rim[np.argsort(-rim[:, 1])[: len(rim) // 3]]
    hub, axis = P[C == 148].reshape(-1, 3).mean(0), plane_of(rim)[1]
    axis = axis * np.sign(axis[2]) * np.array([0, 1, 1])  # points to the driver
    axis /= np.linalg.norm(axis)
    emblem = P[C == 4].reshape(-1, 3).mean(0)
    dist = np.linalg.norm(np.cross(P.mean(1) - emblem, axis), axis=1)
    along = (P.mean(1) - emblem) @ axis
    steer &= (dist < 0.205) & (along > -0.13) & (along < 0.05)
    part[steer] = 5
    print('steering axis', axis.round(4), 'through', emblem.round(4), 'triangles', steer.sum())

    # Badges and screens get flat pictures
    def picture(i, cell, right, down, pad=0.0):
        q = C == i
        u, v = planar(P[q].reshape(-1, 3), np.array(right, float), np.array(down, float), pad)
        UV[q] = (cell_uv(cell, u, v) if cell else np.stack([u, v], -1)).reshape(-1, 3, 2)

    down = np.cross(axis, [1, 0, 0])
    picture(2, 'roundel', (1, 0, 0), (0, -1, 0))
    picture(3, 'roundel', (-1, 0, 0), (0, -0.55, -0.83))
    picture(4, 'roundel', (1, 0, 0), -np.cross(axis, [1, 0, 0]) * np.sign(np.cross(axis, [1, 0, 0])[1]))
    picture(5, 'm4', (1, 0, 0), (0, -1, 0))
    picture(8, 'm4', (-1, 0, 0), (0, -1, 0))
    picture(7, 'm4', (0, 0, 1), (0, -1, 0))
    picture(9, 'm4', (0, 0, -1), (0, -1, 0))
    picture(6, 'm', (1, 0, 0), (0, -1, 0))
    picture(185, None, (1, 0, 0), (0, -1, 0))
    picture(349, None, (1, 0, 0), (0, -1, 0))
    for i in (185, 349):
        q = P[C == i].reshape(-1, 3)
        print('screen', i, q.min(0).round(3), q.max(0).round(3), 'normal', N[C == i].reshape(-1, 3).mean(0).round(3))

    # Brake calipers: behind the axle at the front, in front of it at the rear
    centres = {}
    add_p, add_part = [], []
    for w in (1, 2, 3, 4):
        q = P[(part == w) & (mat == MAT['TYRE'])].reshape(-1, 3)
        centres[w] = (q.min(0) + q.max(0)) / 2
        front, left = w in (1, 3), w in (1, 2)
        disc = P[(part == w) & (mat == MAT['DISC'])].reshape(-1, 3)
        t = caliper(front)
        if not front:
            t[..., 2] *= -1
            t = t[:, ::-1]
        if left:
            t[..., 0] *= -1
            t = t[:, ::-1]
        t = t + np.array([(disc[:, 0].min() + disc[:, 0].max()) / 2, centres[w][1], centres[w][2]])
        f = np.cross(t[:, 1] - t[:, 0], t[:, 2] - t[:, 0])
        if (f * (t.mean(1) - t.reshape(-1, 3).mean(0))).sum() < 0:
            t = t[:, ::-1]
        add_p.append(t)
        add_part += [0] * len(t)
        print('wheel', w, centres[w].round(4), 'radius', round(float(np.ptp(q[:, 1]) / 2), 4), 'width', round(float(np.ptp(q[:, 0])), 3), 'disc x', disc[:, 0].min().round(3), disc[:, 0].max().round(3))
    A = np.concatenate(add_p)
    P, N = np.concatenate([P, A]), np.concatenate([N, smooth_normals(A)])
    mat, part = np.r_[mat, np.full(len(A), MAT['CALIPER'])], np.r_[part, np.zeros(len(A), int)]
    UV = np.concatenate([UV, np.zeros((len(A), 3, 2))])
    cabin = np.r_[cabin, np.zeros(len(A), bool)]

    # Number plates, lying on the surface behind them
    box, link, order = raytrace.build_bvh(P.astype(np.float32))
    T = P[order].astype(np.float32)
    markers = {}
    for back in (True, False):
        s = 1.0 if back else -1.0
        cy, half = (0.735, (0.26, 0.056)) if back else (0.453, (0.26, 0.056))
        zs = []
        for gx in np.linspace(-half[0], half[0], 15):
            for gy in np.linspace(-half[1], half[1], 5):
                t, _ = raytrace.nearest(box, link, T, np.array([gx, cy + gy, s * 4], np.float32), np.array([0, 0, -s], np.float32))
                zs.append((gy, s * (4 - t)))
        zs = np.array(zs)
        tilt = np.polyfit(zs[:, 0], zs[:, 1], 1)[0] * 0.8
        z0 = s * (np.max(s * (zs[:, 1] - tilt * zs[:, 0])) + 0.006)
        up = np.array([0, 1, tilt]) / np.hypot(1, tilt)
        right = np.array([s, 0, 0.0])
        nn = np.cross(right, up)
        mid = np.array([0, cy, z0])
        quad = [mid + right * (a * half[0]) + up * (b * half[1]) for a, b in ((-1, 1), (-1, -1), (1, -1), (1, 1))]
        rim_ = [q - nn * 0.012 for q in quad]
        uv = cell_uv('plate', np.array([0.004, 0.004, 0.996, 0.996]), np.array([0.01, 0.99, 0.99, 0.01]))
        tris = [((0, 1, 2), quad), ((0, 2, 3), quad)]
        tp = [[quad[i] for i in t] for t, _ in tris]
        tu = [[uv[i] for i in t] for t, _ in tris]
        for i in range(4):
            j = (i + 1) % 4
            tp += [[quad[i], rim_[i], rim_[j]], [quad[i], rim_[j], quad[j]]]
            tu += [[uv[0] * 0 + 0.004, uv[0] * 0 + 0.004, uv[0] * 0 + 0.004]] * 2
        tp, tu = np.array(tp), np.array(tu)
        tn = np.repeat((lambda f: f / np.linalg.norm(f, axis=1, keepdims=True))(np.cross(tp[:, 1] - tp[:, 0], tp[:, 2] - tp[:, 0]))[:, None], 3, 1)
        P, N, UV = np.concatenate([P, tp]), np.concatenate([N, tn]), np.concatenate([UV, tu])
        mat, part = np.r_[mat, np.full(2, MAT['BADGE']), np.full(8, MAT['GLOSS'])], np.r_[part, np.zeros(10, int)]
        cabin = np.r_[cabin, np.zeros(10, bool)]
        print('plate', 'rear' if back else 'front', mid.round(3), 'normal', nn.round(3))

    # Finer triangles where the baked light changes quickly
    inside = np.isin(mat, [MAT[m] for m in ('LEATHER', 'CLOTH', 'CARPET', 'SEAT', 'TRIM', 'CARBON', 'PLASTIC', 'GLOSS')])
    extra = np.concatenate([mat[:, None] + 256 * cabin[:, None], part[:, None], UV.reshape(-1, 6)], 1)
    keep = UV.reshape(-1, 6).any(1) | ~inside
    a = subdivide(P[~keep], N[~keep], extra[~keep], 0.09)
    P, N, extra = np.concatenate([P[keep], a[0]]), np.concatenate([N[keep], a[1]]), np.concatenate([extra[keep], a[2]])
    mat, part, UV = extra[:, 0].astype(int), extra[:, 1].astype(int), extra[:, 2:].reshape(-1, 3, 2)
    cabin, mat = mat >= 256, mat % 256
    print(len(P), 'triangles')

    # Light from outside. Wheels turn: for them the light is measured in eight positions
    clear = np.where(mat >= MAT['HEADGLASS'], 0.94, np.where(mat >= GLASS, 0.88, 0.0)).astype(np.float32)
    clear[np.isin(mat, [MAT['LAMP_REVERSE'], MAT['LAMP_PLATE']])] = 0.5
    dirs = raytrace.cosine_directions(rays)
    rect = np.array([-0.90, 0.90, -2.25, 2.45], np.float32)
    flat_p, flat_n = P.reshape(-1, 3), N.reshape(-1, 3)
    corner_part, corner_mat, corner_in = np.repeat(part, 3), np.repeat(mat, 3), np.repeat(cabin, 3)
    key = np.concatenate([np.round(flat_p / 2e-5), np.round(flat_n * 512), np.round(UV.reshape(-1, 2) * 8192), corner_mat[:, None], corner_part[:, None], corner_in[:, None]], 1).astype(np.int64)
    _, first, inv = np.unique(key, axis=0, return_index=True, return_inverse=True)
    inv = inv.reshape(-1)
    vp, vn, vm, vpart, vuv, vin = flat_p[first], flat_n[first], corner_mat[first], corner_part[first], UV.reshape(-1, 2)[first], corner_in[first]
    vn = vn / (np.linalg.norm(vn, axis=1, keepdims=True) + 1e-12)
    print(len(vp), 'corners,', rays, 'rays each')
    box, link, order = raytrace.build_bvh(P.astype(np.float32))
    vis = raytrace.sky_visibility(box, link, P[order].astype(np.float32), clear[order], vp.astype(np.float32), vn.astype(np.float32), dirs, 0.0, rect)
    low, high = vis[:, 0].copy(), vis[:, 0].copy()
    q = np.isin(vpart, (1, 2, 3, 4))
    around = np.zeros((8, q.sum()))
    height = np.zeros((8, q.sum()))
    cen = np.array([centres[w] for w in vpart[q]])
    for k in range(8):
        a = k * np.pi / 4
        rot = np.array([[1, 0, 0], [0, np.cos(a), -np.sin(a)], [0, np.sin(a), np.cos(a)]])
        PP = P.copy()
        for w in centres:
            s = part == w
            PP[s] = (P[s] - centres[w]) @ rot.T + centres[w]
        bx, lk, od = raytrace.build_bvh(PP.astype(np.float32))
        pp = (vp[q] - cen) @ rot.T + cen
        nn = vn[q] @ rot.T
        r = raytrace.sky_visibility(bx, lk, PP[od].astype(np.float32), clear[od], pp.astype(np.float32), nn.astype(np.float32), dirs[:: max(1, rays // 64)] if rays > 64 else dirs, 0.0, rect)
        around[k] = r[:, 0]
        height[k] = (pp - cen)[:, 1] / (np.linalg.norm((pp - cen)[:, 1:], axis=1) + 1e-6)
    hm, am = height.mean(0), around.mean(0)
    slope = ((height - hm) * (around - am)).sum(0) / (((height - hm) ** 2).sum(0) + 1e-6)
    low[q], high[q] = np.clip(am + slope * (-1 - hm), 0, 1), np.clip(am + slope * (1 - hm), 0, 1)
    bent = vis[:, 1:4].copy()
    bent[q] = vn[q]
    print('light: body mean %.2f, cabin mean %.2f' % (low[vm == MAT['PAINT']].mean(), low[(vm == MAT['LEATHER']) | (vm == MAT['SEAT'])].mean()))

    # Parts
    pivot = {0: np.zeros(3), 5: emblem, **{w: centres[w] for w in centres}}
    names = {0: 'body', 1: 'wheel_fl', 2: 'wheel_rl', 3: 'wheel_fr', 4: 'wheel_rr', 5: 'steering'}
    records, vb, ib = [], [], []
    tri = inv.reshape(-1, 3)
    good = (tri[:, 0] != tri[:, 1]) & (tri[:, 1] != tri[:, 2]) & (tri[:, 0] != tri[:, 2])
    tri, tmat, tpart = tri[good], mat[good], part[good]
    nvert = nind = 0

    def record(name, first_i, count_i, first_v, count_v, lo, hi, extra=(0, 0, 0, 0)):
        records.append(struct.pack('<48s48s4I3f3f4f', name.encode(), b'', first_i, count_i, first_v, count_v, *lo, *hi, *extra))

    for p in (0, 5, 1, 2, 3, 4):
        for is_glass in (False, True):
            t = tri[(tpart == p) & (glassy(tmat) == is_glass)]
            if not len(t):
                continue
            used, local = np.unique(t, return_inverse=True)
            local = local.reshape(-1, 3)
            seq = np.full(len(used), -1)  # corners in the order of first use
            fu = np.unique(local.reshape(-1), return_index=True)
            seq[fu[0][np.argsort(fu[1])]] = np.arange(len(used))
            used2 = np.empty_like(used)
            used2[seq] = used
            local, used = seq[local], used2
            v = np.zeros(len(used), np.dtype([('p', '<f4', 3), ('n', '<i2', 2), ('c', 'u1', 4), ('a', '<f4', 2), ('b', '<f4', 2)]))
            v['p'] = vp[used] - pivot[p]
            v['n'] = np.round(np.clip(octahedral(vn[used]), -1, 1) * 32767)
            v['c'] = np.stack([np.round(np.sqrt(np.clip(low[used], 0, 1)) * 255), vm[used], vin[used] * 255, np.round(np.sqrt(np.clip(high[used], 0, 1)) * 255)], 1)
            v['a'] = vuv[used]
            v['b'] = octahedral(bent[used])
            vb.append(v.tobytes())
            ib.append(local.astype('<u4').tobytes())
            record(names[p] + ('_glass' if is_glass else ''), nind, local.size, nvert, len(used), v['p'].min(0), v['p'].max(0), (*pivot[p], 0))
            print('%-14s %7d triangles %7d corners' % (names[p] + ('_glass' if is_glass else ''), len(local), len(used)))
            nvert += len(used)
            nind += local.size

    def marker(name, at, direction=(0, 0, 0)):
        record('@' + name, 0, 0, 0, 0, at, at, (*direction, 0))

    marker('steering_axis', emblem, axis)
    marker('eye', (-0.375, 1.118, 0.20))
    for i, nm in ((971, 'low_l'), (972, 'low_r'), (973, 'high_r'), (974, 'high_l'), (601, 'exhaust_1'), (602, 'exhaust_2'), (603, 'exhaust_3'), (604, 'exhaust_4')):
        pt = P0[C0 == i].reshape(-1, 3)
        marker(nm, (pt.min(0) + pt.max(0)) / 2)
    os.makedirs(OUT, exist_ok=True)
    with open(os.path.join(OUT, 'car.gcm'), 'wb') as f:
        f.write(struct.pack('<5I', 0x4D534347, 1, len(records), nvert, nind) + b''.join(records) + b''.join(vb) + b''.join(ib))
    print('car.gcm %.1f MB' % (os.path.getsize(os.path.join(OUT, 'car.gcm')) / 1e6))


if __name__ == '__main__':
    badge_picture()
    main()
