"""The outside of the Evo in fine detail: panels that are really round, forged wheels with ten split spokes, two-piece brake discs, mesh in the openings,
lenses in the lamps, a wing with a real section, the fins on the roof."""
import numpy as np

import build_car as bc
import build_e46 as e46
import e46_cabin as cab
import raytrace


# ---- round panels
def bend(P, N, extra, tolerance=0.00012, longest=0.040, passes=4):
    """Cuts triangles where the surface between their corners is curved and puts the new corners on the curve that the normals describe.
    What an edge does depends on the edge alone, so that neighbours stay closed."""
    for _ in range(passes):
        ends = np.unique(np.round(P.reshape(-1, 3) / 1e-5).astype(np.int64), axis=0, return_inverse=True)[1].reshape(-1, 3)
        a, b = ends, ends[:, [1, 2, 0]]
        edge = np.unique(np.stack([np.minimum(a, b), np.maximum(a, b)], 2).reshape(-1, 2), axis=0, return_inverse=True)[1].reshape(-1)
        q, m = P[:, [1, 2, 0]], N[:, [1, 2, 0]]
        d = q - P
        size = np.linalg.norm(d, axis=2)
        off = ((d * m).sum(2, keepdims=True) * m - (d * N).sum(2, keepdims=True) * N) / 8
        off[(N * m).sum(2) < 0.6] = 0
        far = np.linalg.norm(off, axis=2, keepdims=True)
        off *= np.minimum(1, 0.05 * size[..., None] / (far + 1e-12))
        count = np.bincount(edge)
        off = (np.stack([np.bincount(edge, off[..., i].ravel()) for i in range(3)], 1) / count[:, None])[edge].reshape(-1, 3, 3)
        cut = (np.linalg.norm(off, axis=2) > tolerance) | (size > longest)
        cut &= size > 0.0015
        cut = (np.bincount(edge, cut.ravel()) > 0)[edge].reshape(-1, 3)
        if not cut.any():
            break
        mp = (P + q) / 2 + off
        s = N + m
        mn = s - (d * s).sum(2, keepdims=True) / (size[..., None] ** 2 + 1e-15) * d
        mn = np.where(((N * m).sum(2) < 0.6)[..., None], s, mn)
        mn /= np.linalg.norm(mn, axis=2, keepdims=True) + 1e-12
        A, B = np.concatenate([P, mp], 1), np.concatenate([N, mn], 1)
        rule = {0: [(0, 1, 2)], 1: [(0, 3, 2), (3, 1, 2)], 2: [(0, 1, 4), (0, 4, 2)], 4: [(0, 1, 5), (5, 1, 2)], 3: [(3, 1, 4), (0, 3, 4), (0, 4, 2)], 6: [(5, 4, 2), (0, 1, 4), (0, 4, 5)],
                5: [(0, 3, 5), (3, 1, 2), (3, 2, 5)], 7: [(0, 3, 5), (3, 1, 4), (5, 4, 2), (3, 4, 5)]}
        code = cut[:, 0] + 2 * cut[:, 1] + 4 * cut[:, 2]
        op, on, oe = [], [], []
        for k, tris in rule.items():
            w = code == k
            for t in tris:
                op.append(A[w][:, t]), on.append(B[w][:, t]), oe.append(extra[w])
        P, N, extra = np.concatenate(op), np.concatenate(on), np.concatenate(oe)
    return P, N, extra


# ---- bodies
def lathe(profile, steps, toward=None):
    """Round body about the x axis from (radius, x); its front looks to the side on which `toward` = (radius, x) lies."""
    a = np.linspace(0, 2 * np.pi, steps, endpoint=False)
    p = np.asarray(profile, float)
    g = np.stack([np.stack([np.full(steps, x), r * np.cos(a), r * np.sin(a)], 1) for r, x in p])
    p0, p1, p2, p3 = g[:-1], g[1:], np.roll(g, -1, 1)[1:], np.roll(g, -1, 1)[:-1]
    t = np.stack([np.stack([p0, p1, p2], 2), np.stack([p0, p2, p3], 2)], 2)
    f = np.cross(t[:, 0, 0, 1] - t[:, 0, 0, 0], t[:, 0, 0, 2] - t[:, 0, 0, 0])
    if toward is not None:
        k = int(np.argmax(np.linalg.norm(f, axis=1)))
        if f[k] @ (np.array([toward[1], toward[0], 0.0]) - t[k, 0, 0].mean(0)) < 0:
            t = t[..., ::-1, :]
    t = t.reshape(-1, 3, 3)
    return t[np.linalg.norm(np.cross(t[:, 1] - t[:, 0], t[:, 2] - t[:, 0]), axis=1) > 1e-10]


def bar(line, wide, deep, up, sides=5, round_=0.3):
    """Beam along a line with rounded corners. wide, deep: sizes at every point; up: where its face looks."""
    p = np.asarray(line, float)
    way = np.gradient(p, axis=0)
    way /= np.linalg.norm(way, axis=1, keepdims=True)
    up = np.broadcast_to(np.asarray(up, float), p.shape)
    side = np.cross(way, up)
    side /= np.linalg.norm(side, axis=1, keepdims=True)
    top = np.cross(side, way)
    rings = []
    for q, s, u, w, d in zip(p, side, top, np.broadcast_to(wide, len(p)), np.broadcast_to(deep, len(p))):
        r = round_ * w
        ring = []
        for cx, cy, a0, k in ((w / 2 - r, -r, 0, 1), (-w / 2 + r, -r, 90, 1), (-w * 0.40 + r * 0.4, -d + r * 0.4, 180, 0.4), (w * 0.40 - r * 0.4, -d + r * 0.4, 270, 0.4)):
            for a in np.radians(np.linspace(a0, a0 + 90, sides)):
                ring.append(q + s * (cx + r * k * np.cos(a)) + u * (cy + r * k * np.sin(a)))
        rings.append(ring)
    return cab.out(bc.extrude(rings))


def diamonds(size, height):
    """The three diamonds, lying in x and y, raised to z."""
    t = []
    for k in range(3):
        a = k * 2 * np.pi / 3
        m = np.array([[np.cos(a), np.sin(a), 0], [-np.sin(a), np.cos(a), 0], [0, 0, 1]])
        flat = np.array([(0, 0.02, 0), (0.25, 0.46, 0), (0, 0.90, 0), (-0.25, 0.46, 0)]) * [size, size, 1]
        mid = flat.mean(0)
        rings = [flat, flat + [0, 0, height * 0.7], (flat - mid) * 0.93 + mid + [0, 0, height]]
        t.append(cab.out(bc.extrude(rings)) @ m)
    return np.concatenate(t)


def rim(own, r_out):
    """Forged wheel, pattern for the left side: its face looks to -x."""
    s = r_out / 0.2324
    own(lathe([(r * s, -w) for r, w in ((0.2324, 0.1000), (0.2324, 0.1078), (0.2314, 0.1098), (0.2294, 0.1106), (0.2272, 0.1102), (0.2256, 0.1088), (0.2246, 0.1060), (0.2225, 0.1010), (0.2180, 0.0975), (0.2125, 0.0950),
                                                 (0.2090, 0.0900), (0.2065, 0.0800), (0.2020, 0.0620), (0.1985, 0.0350), (0.1980, -0.0250), (0.2010, -0.0500), (0.2090, -0.0750), (0.2160, -0.0930), (0.2250, -0.1030), (0.2300, -0.1070))], 176, (0, -0.02)), 'RIM', 40)
    face = lambda r: -np.interp(r, [0.0, 0.055, 0.075, 0.110, 0.150, 0.190, 0.225], [0.0790, 0.0800, 0.0815, 0.0850, 0.0895, 0.0945, 0.0985])
    at = lambda r, a: np.array([face(r), r * np.cos(a), r * np.sin(a)])
    for k in range(10):
        a = k * np.pi / 5
        r = np.r_[np.linspace(0.050, 0.092, 9), np.linspace(0.099, 0.128, 5)]
        own(bar([at(q, a) for q in r], np.interp(r, [0.050, 0.064, 0.078, 0.092, 0.128], [0.0310, 0.0265, 0.0185, 0.0160, 0.0165]), np.interp(r, [0.05, 0.13], [0.036, 0.030]), (-1, 0, 0)), 'RIM', 38)
        for side in (-1, 1):
            r = np.linspace(0.1180, 0.2120 * s, 12)
            line = [at(q, a + side * np.interp(q, [0.118, 0.130, 0.160, 0.214], [np.radians(1.6), np.radians(3.0), np.radians(5.8), np.radians(9.0)])) for q in r]
            own(bar(line, np.interp(r, [0.118, 0.135, 0.195, 0.214], [0.0105, 0.0098, 0.0100, 0.0150]), np.interp(r, [0.118, 0.214], [0.029, 0.024]), (-1, 0, 0)), 'RIM', 38)
    own(lathe([(0.0300, -0.0700), (0.0305, -0.0800), (0.0325, -0.0822), (0.0350, -0.0826), (0.0660, -0.0826), (0.0700, -0.0818), (0.0725, -0.0790), (0.0730, -0.0560)], 96, (0.05, -0.3)), 'RIM', 35)
    own(lathe([(0.0298, -0.0720), (0.0298, -0.0830), (0.0290, -0.0848), (0.0270, -0.0856), (0.0180, -0.0866), (0.0008, -0.0870)], 64, (0.01, -0.3)), 'GLOSS', 35)
    turn = np.array([[0, 0, 1.0], [0, 1.0, 0], [-1.0, 0, 0]])
    own(diamonds(0.0180, 0.0016) @ turn + [-0.0862, 0, 0], 'CHROME', 20)
    for j in range(5):
        a = np.pi / 2 + (j + 0.5) * 2 * np.pi / 5
        c = np.array([0, 0.0525 * np.sin(a), 0.0525 * np.cos(a)])
        own(lathe([(0.0150, -0.0828), (0.0142, -0.0834), (0.0134, -0.0828), (0.0128, -0.0815)], 32, (0.0142, -0.3)) + c, 'RIM', 40)
        own(lathe([(0.0129, -0.08275), (0.0002, -0.08275)], 24, (0.005, -0.3)) + c, 'RUBBER', 40)
        own(lathe([(0.0106, -0.0828), (0.0106, -0.0920), (0.0092, -0.0952), (0.0070, -0.0985), (0.0040, -0.1006), (0.0004, -0.1012)], 6, (0.02, -0.0880)) + c, 'CHROME', 20)
    a = np.pi / 10
    c, w = np.array([-0.0960, 0.2085 * np.cos(a), 0.2085 * np.sin(a)]), np.array([-0.8, -0.6 * np.cos(a), -0.6 * np.sin(a)])
    own(cab.out(cab.tube([c, c + w * 0.016, c + w * 0.0162, c + w * 0.026], [0.0030, 0.0030, 0.0044, 0.0040], 14)), 'RIM', 40)


def disc(radius, thick, x):
    """Two-piece brake disc for the left side: rings with channels between them, aluminium pot, its bolts. x: middle."""
    t, inner = [], radius * 0.60
    for s in (-1, 1):
        a, b = x + s * thick / 2, x + s * thick * 0.18
        t.append(('DISC', lathe([(inner, b), (inner, a - s * 0.0006), (inner + 0.0008, a), (radius - 0.0010, a), (radius, a - s * 0.0010), (radius, b)], 144, (radius * 0.8, x + s))))
    for k in range(48):
        a = k * 2 * np.pi / 48
        m = np.array([[1, 0, 0], [0, np.cos(a), np.sin(a)], [0, -np.sin(a), np.cos(a)]])
        t.append(('DISC', e46.box((x - thick * 0.19, radius - 0.040, -0.0024), (x + thick * 0.19, radius - 0.0015, 0.0024)) @ m))
    t.append(('ALU', lathe([(inner + 0.010, x - thick / 2 - 0.0006), (inner + 0.010, x - thick / 2 - 0.0036), (inner - 0.006, x - thick / 2 - 0.0040), (inner - 0.013, x - thick / 2 - 0.0060), (inner - 0.016, x - thick / 2 - 0.0240), (inner - 0.020, x - thick / 2 - 0.0270), (0.030, x - thick / 2 - 0.0275)], 96, (0.05, x - 1))))
    for k in range(10):
        a = k * np.pi / 5
        t.append(('CHROME', lathe([(0.0062, x - thick / 2 - 0.0030), (0.0062, x - thick / 2 - 0.0062), (0.0050, x - thick / 2 - 0.0072), (0.0004, x - thick / 2 - 0.0074)], 12, (0.02, x - thick / 2 - 0.005)) + [0, (inner + 0.002) * np.cos(a), (inner + 0.002) * np.sin(a)]))
    return t


def caliper(front, disc_r, middle, x):
    """Fixed caliper for the left side, lying over the disc. middle: its angle about the axle; returns its bodies and the frame of its name."""
    half, wide = (0.60, 0.039) if front else (0.50, 0.032)
    out_, deep = -0.0545, 0.048
    r0 = disc_r - wide * 0.62
    c = lambda a, r, q: np.array([q, r * np.cos(a), r * np.sin(a)])
    rings = []
    for u in np.linspace(-1, 1, 30):
        a = middle + half * u
        k = (1 - abs(u) ** 7) ** 0.45 if abs(u) < 1 else 0.02
        h, w = wide * (0.62 + 0.38 * k) - 0.010 * np.exp(-(u / 0.13) ** 2) * 0.5, (deep - out_) / 2 * (0.80 + 0.20 * k)
        ring = []
        for b in np.linspace(0, 2 * np.pi, 40, endpoint=False):
            s, t = np.sin(b), np.cos(b)
            e = 0.34
            ring.append(c(a, r0 + h * np.sign(s) * abs(s) ** e, (out_ + deep) / 2 + w * np.sign(t) * abs(t) ** e))
        rings.append(ring)
    t = [('CALIPER', cab.out(bc.extrude(rings)))]
    for u in ((-0.56, 0.56) if front else (0.0,)):  # covers of the pistons
        t.append(('CALIPER', lathe([(0.0200, out_ + 0.004), (0.0195, out_ - 0.0012), (0.0170, out_ - 0.0026), (0.0004, out_ - 0.0030)], 40, (0.01, -1)) + c(middle + half * u, r0, 0)))
    for u in (-0.86, -0.12, 0.12, 0.86):  # bolts that hold both halves
        t.append(('CHROME', lathe([(0.0052, out_ + 0.004), (0.0052, out_ - 0.0010), (0.0042, out_ - 0.0022), (0.0003, out_ - 0.0022)], 6, (0.01, -1)) + c(middle + half * u, r0 + wide * (0.60 if abs(u) < 0.5 else 0.35), 0)))
    a = middle + half * 0.84
    t.append(('CHROME', cab.out(cab.tube([c(a, r0 + wide * 0.7, 0.012), c(a, r0 + wide * 1.32, 0.012)], 0.0036, 10))))
    return t, c(middle, r0 - wide * 0.24, out_ - 0.0036)


# ---- openings
def mesh(P, cell=0.0135, wide=0.0021, deep=0.0060, lift=0.0030, way=(0, 0, 1)):
    """Honeycomb lying on the triangles P, seen from the front (along +z)."""
    bx, lk, od = raytrace.build_bvh(P.astype(np.float32))
    T, w = P[od].astype(np.float32), np.array(way, np.float32)
    lo, hi = P.reshape(-1, 3).min(0), P.reshape(-1, 3).max(0)
    seen = {}

    def on(i, j):
        if (i, j) not in seen:
            x, y = i * cell / 2, j * cell / (2 * np.sqrt(3))
            t, k = raytrace.nearest(bx, lk, T, np.array([x, y, lo[2] - 0.5], np.float32), w)
            seen[i, j] = None if k < 0 or t > 2 else np.array([x, y, lo[2] - 0.5 + t - lift])
        return seen[i, j]

    out = []
    for i in range(int(lo[0] / cell * 2) - 2, int(hi[0] / cell * 2) + 3):
        for j in range(int(lo[1] / cell * 2 * np.sqrt(3)) - 2, int(hi[1] / cell * 2 * np.sqrt(3)) + 3):
            if j % 6 != (0 if i % 2 == 0 else 3):
                continue  # middle of a cell
            for a, b in (((i, j + 2), (i + 1, j + 1)), ((i + 1, j + 1), (i + 1, j - 1)), ((i + 1, j - 1), (i, j - 2))):
                a, b = on(*a), on(*b)
                if a is None or b is None or abs(a[2] - b[2]) > 0.02:
                    continue
                d = (b - a) / np.linalg.norm(b - a)
                s = np.cross(d, w)
                s *= wide / 2 / np.linalg.norm(s)
                e, back = d * wide * 0.28, np.array([0, 0, deep])
                q = [a - e - s * 1.3 + back, a - e - s, a - e + s, a - e + s * 1.3 + back]
                r = [b + e - s * 1.3 + back, b + e - s, b + e + s, b + e + s * 1.3 + back]
                for k in range(3):
                    out += [[q[k], r[k], r[k + 1]], [q[k], r[k + 1], q[k + 1]]]
    t = np.array(out)
    f = np.cross(t[:, 1] - t[:, 0], t[:, 2] - t[:, 0])
    n = f[2] / np.linalg.norm(f[2])  # the face of the first bar
    return t[:, ::-1] if n[2] > 0 else t


# ---- lamps
def lens(centre, radius, high, rings, steps=72):
    """Round lamp of the back: pressed rings on a dome that looks to +z."""
    r = np.linspace(radius, 0.0004, rings * 6 + 1)
    z = high * (1 - (r / radius) ** 2) + 0.0011 * np.abs(np.sin(np.linspace(0, rings * np.pi, len(r))))
    t = lathe(list(zip(r, z)), steps, (radius * 0.5, 1))
    return t[..., [1, 2, 0]] + centre


def ring(centre, radius, thick, way, steps=72, sides=12):
    a = np.linspace(0, 2 * np.pi, sides + 1)
    t = lathe([(radius + thick * np.cos(b), thick * np.sin(b)) for b in a], steps, (radius + 1, 0))
    t = t[..., [1, 2, 0]]
    w = np.array(way, float)
    w /= np.linalg.norm(w)
    x = np.cross([0, 1.0, 0], w)
    x /= np.linalg.norm(x)
    t = t @ np.stack([x, np.cross(w, x), w]) + centre
    c = t.mean(1) - centre
    c -= np.outer(c @ w, w)
    core = centre + c / np.linalg.norm(c, axis=1, keepdims=True) * radius
    f = np.cross(t[:, 1] - t[:, 0], t[:, 2] - t[:, 0])
    return t[:, ::-1] if (f * (t.mean(1) - core)).sum() < 0 else t


def lamps(B, parts):
    for i in (10, 11, 12, 18, 19, 20):
        q = parts[i][2].reshape(-1, 3)
        c, r = (q.min(0) + q.max(0)) / 2, np.ptp(q[:, 0]) / 2
        B.make(lens(c, r * 0.985, r * 0.20, 9 if i not in (11, 19) else 7), 'LAMP_REVERSE' if i in (11, 19) else 'LAMP_REAR', cabin=False, angle=60)
        B.make(ring(c + [0, 0, 0.001], r * 1.02, 0.0030, (0, 0, 1)), 'CHROME', cabin=False, angle=60)
    for bowl, bulb, dome in ((35, 34, 0.0290), (47, 46, 0.0290), (37, 36, 0.0), (49, 48, 0.0)):
        q, b = parts[bowl][2].reshape(-1, 3), parts[bulb][2].reshape(-1, 3)
        c = (q.min(0) + q.max(0)) / 2
        r = np.ptp(q[:, 1]) / 2
        edge = q[np.linalg.norm(q[:, :2] - c[:2], axis=1) > r * 0.93]
        way = np.linalg.svd(edge - edge.mean(0))[2][2]
        way *= -np.sign(way[2])
        B.make(ring(edge.mean(0), r * 1.03, 0.0032, way), 'CHROME', cabin=False, angle=60)
        if dome:  # the lens of the projector in its collar
            at = (b.min(0) + b.max(0)) / 2
            f = cab.frame(at - way * 0.004, np.cross([0, 1.0, 0], way), (0, 1, 0))
            if f[0][2] @ way < 0:
                f = (f[0] * np.array([[-1], [1], [-1]]), f[1])
            z = np.linspace(0, np.pi / 2 * 0.97, 14)
            t = lathe([(dome * np.cos(a), 0.014 * np.sin(a)) for a in z], 56, (0.01, 1))[..., [1, 2, 0]]
            B.make(cab.put(t, f), 'CHROME', cabin=False, angle=60)
            t = lathe([(dome + 0.0005, -0.010), (dome + 0.0005, 0.0012), (dome + 0.0030, 0.0030), (dome + 0.0055, 0.0020), (dome + 0.0065, -0.012)], 56, (dome + 0.003, 1))[..., [1, 2, 0]]
            B.make(cab.put(t, f), 'LAMP_INSIDE', cabin=False, angle=40)


# ---- wing and roof
def wing(B):
    """Blade of carbon with a real section, a small edge at its end."""
    top = [(0, 0), (0.006, 0.0075), (0.020, 0.0115), (0.050, 0.0135), (0.090, 0.0130), (0.140, 0.0100), (0.182, 0.0065), (0.192, 0.0055)]
    low = [(0.192, 0.0010), (0.182, 0.0005), (0.140, -0.0030), (0.090, -0.0075), (0.050, -0.0092), (0.020, -0.0080), (0.006, -0.0050)]
    a = cab.spline([(z, y, 0) for z, y in top], 34)[:, :2]
    b = cab.spline([(z, y, 0) for z, y in low + [(0, 0)]], 34)[:-1, :2]
    s = np.concatenate([a, b])
    s[:, 1] += 0.030 * (s[:, 0] / 0.192) ** 1.6  # rises to the back
    rings = [[(x, 1.2760 + y - 0.004 * (x / 0.585) ** 2, 1.988 + z) for z, y in s] for x in np.linspace(-0.585, 0.585, 34)]
    B.make(cab.out(bc.extrude(rings)), 'CARBON', 'spoiler_0', False, angle=50)


def fins(B, roof):
    """Eight small fins at the end of the roof."""
    bx, lk, od = raytrace.build_bvh(roof.astype(np.float32))
    T = roof[od].astype(np.float32)

    def top(x, z):
        t, k = raytrace.nearest(bx, lk, T, np.array([x, 1.8, z], np.float32), np.array([0, -1, 0], np.float32))
        return 1.8 - t if k >= 0 and t < 0.6 else None

    end = max(z for z in np.arange(0.3, 1.6, 0.005) if (top(0.02, z) or 0) > 1.30)
    print('roof ends at', round(float(end), 3), round(float(top(0.02, end)), 3))
    for k in range(8):
        x0 = (k - 3.5) * 0.105
        last = end - 0.028 - 0.10 * (x0 / 0.42) ** 2
        rows = []
        for s in np.r_[np.linspace(0, 1, 18), 1.03, 1.06]:
            z = last - 0.105 + 0.105 * min(s, 1.06)
            h = 0.0245 * np.sin(min(s, 1) * np.pi / 2) ** 1.3 * (1 if s <= 1 else 0.86 if s < 1.05 else 0.0)
            w = 0.0045 + 0.0125 * min(s, 1) ** 0.8
            rows.append([(x0 + w * t, (top(x0 + w * t, z) or 1.4) - 0.0012 + h * (1 - abs(t) ** 2.2) ** 0.8, z) for t in np.linspace(-1, 1, 15)])
        t = cab.sheet(rows, (x0, 4, last))
        B.make(t, 'PAINT', cabin=False, angle=50)
