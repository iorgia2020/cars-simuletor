"""Pictures of twigs, leaves and flowers that are drawn here. Colours are linear, the last channel is the coverage."""
import numpy as np
from PIL import Image, ImageDraw, ImageFilter

OVER = 4  # drawn larger, then reduced


def _finish(picture):
    v = np.asarray(picture, np.float32) / 255
    h, w = v.shape[0] // OVER, v.shape[1] // OVER
    v = np.dstack([v[..., :3] ** 2.2, v[..., 3]])
    a = v[..., 3:].reshape(h, OVER, w, OVER, 1).sum((1, 3))
    c = (v[..., :3] * v[..., 3:]).reshape(h, OVER, w, OVER, 3).sum((1, 3)) / np.maximum(a, 1e-4)
    empty = a[..., 0] < 1e-3
    c[empty] = c[~empty].mean(0)
    return np.dstack([c, a[..., 0] / OVER ** 2]).astype(np.float32)


def _shade(colour, k):
    return tuple(int(np.clip(c * k, 0, 255)) for c in colour) + (255,)


def pine_twig(seed=3, size=1024):
    """Aleppo and umbrella pine: needles in pairs, 7 to 11 cm long, only in brushes at the ends of the twigs. The stem starts at the bottom."""
    rng, n = np.random.default_rng(seed), size * OVER
    im = Image.new('RGBA', (n, n), (0, 0, 0, 0))
    d = ImageDraw.Draw(im)
    twigs = [((0.50, 0.985), (0.515, 0.22), 1.0)]
    for y, x1, y1 in ((0.86, 0.17, 0.70), (0.80, 0.83, 0.62), (0.68, 0.24, 0.45), (0.62, 0.79, 0.36), (0.52, 0.33, 0.22), (0.44, 0.68, 0.17), (0.74, 0.40, 0.56), (0.58, 0.60, 0.42)):
        twigs.append(((0.502, y), (x1 + rng.uniform(-0.03, 0.03), y1 + rng.uniform(-0.03, 0.03)), 0.62))
    needles = []
    for (x0, y0), (x1, y1), thick in twigs:
        along = np.array([x1 - x0, y1 - y0])
        across = np.array([-along[1], along[0]])
        bend = -0.16 * np.sign(x1 - x0 + 1e-9) if thick < 1 else 0.03  # twigs turn upwards
        curve = [np.array([x0, y0]) + along * t + across * bend * np.sin(t * np.pi) for t in np.linspace(0, 1, 24)]
        for a, b, t in zip(curve[:-1], curve[1:], np.linspace(0, 1, 23)):
            d.line([tuple(a * n), tuple(b * n)], fill=(104, 78, 54, 255), width=int(n * 0.0085 * thick * (1 - 0.55 * t)) + 1)
        for t in np.r_[rng.uniform(0.62, 1, 70), rng.uniform(0.90, 1, 95)]:  # the brush: longest around the tip
            k = min(int(t * 23), 22)
            base = curve[k] + (curve[k + 1] - curve[k]) * (t * 23 - k)
            way = np.arctan2(*(curve[k + 1] - curve[k])[::-1])
            spread = np.clip(rng.normal(0, 0.85), -1.9, 1.9) * (1.15 - 0.25 * t)
            for pair in (-0.05, 0.05):
                needles.append((rng.random(), base, way + spread + pair, rng.uniform(0.075, 0.128)))
    needles.sort(key=lambda q: q[0])
    for order, base, way, length in needles:  # those behind are darker
        mid = base + np.array([np.cos(way), np.sin(way)]) * length * 0.5
        tip = mid + np.array([np.cos(way), np.sin(way) + 0.10]) * length * 0.5
        c = _shade((104, 128, 62) if rng.random() > 0.04 else (150, 128, 70), 0.62 + 0.5 * order + rng.uniform(-0.08, 0.08))
        d.line([tuple(base * n), tuple(mid * n), tuple(tip * n)], fill=c, width=int(n * 0.0021) + 1)
    return _finish(im)


def _palmate(size, lobes, seed, notch, teeth):
    """Outline and veins of a leaf with fingers (plane tree, vine): points around the base, y up, about one unit high"""
    rng = np.random.default_rng(seed)
    outline = []
    for i, (angle, length, width) in enumerate(lobes):
        a = np.radians(angle + rng.uniform(-3, 3))
        way, side = np.array([np.sin(a), np.cos(a)]), np.array([np.cos(a), -np.sin(a)])
        steps = 14
        edge = []
        for t in np.linspace(-1, 1, steps * 2 + 1):
            s = 1 - abs(t)
            w = width * (np.sin(np.pi * min(1 - s, 1) ** 0.75)) * np.sign(t)
            tooth = teeth * width * (1 if int(abs(t) * steps) % 3 == 0 else 0) * np.sign(t) * (0 < s < 0.8)
            edge.append(way * (notch + (1 - notch) * s) * length + side * (w + tooth))
        outline += edge
    return np.array(outline), [(np.radians(a), l) for a, l, _ in lobes]


def palmate_leaves(boxes, lobes, colour, seed, size=1024, notch=0.42, teeth=0.22, texture=None):
    """One leaf in every box (u0, v0, u1, v1); its stalk is at the top of the box"""
    n = size * OVER
    im = Image.new('RGBA', (n, n), (0, 0, 0, 0))
    d = ImageDraw.Draw(im)
    for k, (u0, v0, u1, v1) in enumerate(boxes):
        rng = np.random.default_rng(seed + k)
        points, veins = _palmate(size, lobes, seed + k, notch, teeth)
        body = np.r_[points, [[0, 0]]]
        low, high = np.minimum(body.min(0), [-0.1, -0.16]), body.max(0)

        def at(q):
            q = (np.asarray(q) - low) / (high - low)
            return tuple(np.array([u0 + (u1 - u0) * q[0], v0 + (v1 - v0) * q[1]]) * n)

        base = _shade(colour, 1.0 if k == 0 else 0.86)
        d.line([at((0, -0.16)), at((0, 0.05))], fill=_shade((150, 150, 80), 1), width=int(n * 0.006))
        # Every finger as its own surface, joined by the hand
        step = len(points) // len(veins)
        for j in range(len(veins)):
            finger = points[j * step:(j + 1) * step]
            d.polygon([at(q) for q in finger] + [at((0, 0))], fill=base)
        hand = [points[j * step + step // 4] for j in range(len(veins))] + [points[j * step + 3 * step // 4] for j in range(len(veins))]
        hand.sort(key=lambda q: np.arctan2(q[0], q[1]))
        d.polygon([at(q * 0.92) for q in hand] + [at((0, 0))], fill=base)
        for a, l in veins:
            way = np.array([np.sin(a), np.cos(a)])
            d.line([at((0, 0)), at(way * l * 0.94)], fill=_shade(colour, 1.45), width=int(n * 0.0032))
            for t in np.linspace(0.2, 0.85, 7):
                for s in (-0.75, 0.75):
                    q = np.array([np.sin(a + s), np.cos(a + s)]) * l * 0.20 * (1.1 - t)
                    d.line([at(way * l * t), at(way * l * t + q)], fill=_shade(colour, 1.25), width=int(n * 0.0015))
    v = np.asarray(im, np.float32)
    noise = np.asarray(Image.fromarray(np.random.default_rng(seed).integers(0, 255, (64, 64), np.uint8)).resize((n, n), Image.BICUBIC), np.float32) / 255
    v[..., :3] *= (0.86 + 0.28 * noise)[..., None]
    return _finish(Image.fromarray(np.clip(v, 0, 255).astype(np.uint8), 'RGBA').filter(ImageFilter.GaussianBlur(OVER * 0.4)))


def _leaf_photo(picture, box):
    w, h = picture.size
    return picture.crop((int(box[0] * w), int(box[1] * h), int(box[2] * w), int(box[3] * h)))


def _paste(sheet, leaf, base, angle, length, light, wide=1.0):
    """Lays a photographed leaf (stalk at the top of the picture) on the sheet: its stalk at base, pointing to angle (0 = right, down positive)"""
    scale = length / leaf.height
    q = leaf.resize((max(int(leaf.width * scale * wide), 2), max(int(length), 2)), Image.LANCZOS)
    v = np.asarray(q, np.float32).copy()
    v[..., :3] = np.clip(v[..., :3] * light, 0, 255)
    side = int(length * 2.1)
    room = Image.new('RGBA', (side, side), (0, 0, 0, 0))
    room.paste(Image.fromarray(v.astype(np.uint8), 'RGBA'), (side // 2 - q.width // 2, side // 2))
    room = room.rotate(90 - np.degrees(angle), Image.BICUBIC)
    sheet.alpha_composite(room, (int(base[0] - side // 2), int(base[1] - side // 2))) if min(base) - side // 2 >= 0 else None


def oleander_sheet(leaf_picture, flower=(232, 96, 140), seed=5, size=1024):
    """Left half: two shoots with long leaves; right half: two heads of flowers. Everything grows from the bottom upwards."""
    rng, n = np.random.default_rng(seed), size * 2
    sheet = Image.new('RGBA', (n, n), (0, 0, 0, 0))
    d = ImageDraw.Draw(sheet)
    leaves = [_leaf_photo(leaf_picture, (0.0, 0, 0.5, 1)), _leaf_photo(leaf_picture, (0.5, 0, 1.0, 1))]
    for row in (0, 1):
        foot, top = np.array([0.25, 0.485 + 0.5 * row]) * n, np.array([0.25, 0.10 + 0.5 * row]) * n
        d.line([tuple(foot), tuple(top)], fill=(120, 118, 70, 255), width=int(n * 0.006))
        items = []
        for t in np.linspace(0.12, 1.0, 9):  # three leaves at every knot
            for j in range(3):
                a = -np.pi / 2 + (j - 1) * rng.uniform(0.62, 1.0) * (1.15 - 0.5 * t) + rng.uniform(-0.15, 0.15)
                items.append((rng.random(), foot + (top - foot) * t, a, n * rng.uniform(0.15, 0.19) * (0.75 if t > 0.95 else 1)))
        for order, base, a, length in sorted(items, key=lambda q: q[0]):
            _paste(sheet, leaves[int(rng.integers(0, 2))], base, a, length, 0.62 + 0.5 * order, 1.15)
    for row in (0, 1):  # flowers
        middle = np.array([0.75, 0.25 + 0.5 * row]) * n
        for _ in range(26):
            c = middle + rng.normal(0, 0.055, 2) * n
            d.line([tuple(middle + [0, 0.2 * n]), tuple(c)], fill=(96, 120, 62, 255), width=int(n * 0.002))
        for order in np.linspace(0, 1, 34):
            c = middle + np.clip(rng.normal(0, 0.075, 2), -0.155, 0.155) * n
            r, turn = n * rng.uniform(0.026, 0.036), rng.uniform(0, 6.28)
            squash = rng.uniform(0.55, 1.0)
            for k in range(5):
                a = turn + k * 1.2566
                p = c + np.array([np.cos(a), np.sin(a) * squash]) * r * 0.62
                ring = [p + np.array([np.cos(b) * np.cos(a) * 0.62 - np.sin(b) * np.sin(a) * 0.42, (np.cos(b) * np.sin(a) * 0.62 + np.sin(b) * np.cos(a) * 0.42) * squash]) * r for b in np.linspace(0, 6.28, 16)]
                d.polygon([tuple(q) for q in ring], fill=_shade(flower, 0.72 + 0.36 * order + rng.uniform(-0.06, 0.06)))
            d.ellipse([tuple(c - r * 0.16), tuple(c + r * 0.16)], fill=(250, 214, 200, 255))
    v = np.asarray(sheet.resize((size, size), Image.LANCZOS), np.float32) / 255
    c = v[..., :3] ** 2.2
    empty = v[..., 3] < 0.02
    c[empty] = c[~empty].mean(0)
    return np.dstack([c, v[..., 3]]).astype(np.float32)


def with_orange(sheet, box, colour=(0.62, 0.20, 0.012), seed=4):
    """A patch with the skin of an orange for the fruit"""
    h, w = sheet.shape[:2]
    u0, v0, u1, v1 = (int(q * s) for q, s in zip(box, (w, h, w, h)))
    noise = np.random.default_rng(seed).normal(0, 1, (v1 - v0, u1 - u0, 1))
    sheet[v0:v1, u0:u1, :3] = np.array(colour) * (1 + 0.08 * noise)
    sheet[v0:v1, u0:u1, 3] = 1
    return sheet


def outline_from_uv(picture, uv, tri, size=512):
    """The picture of a leaf that was cut out by its triangles only: the triangles become its coverage"""
    im = Image.new('L', (size * OVER, size * OVER), 0)
    d = ImageDraw.Draw(im)
    for t in tri:
        d.polygon([tuple(q * size * OVER) for q in uv[t]], fill=255, outline=255)
    cover = np.asarray(im.resize((size, size), Image.BOX), np.float32) / 255
    rgb = np.asarray(picture.convert('RGB').resize((size, size), Image.LANCZOS), np.float32) / 255
    return np.dstack([rgb ** 2.2, cover]).astype(np.float32)
