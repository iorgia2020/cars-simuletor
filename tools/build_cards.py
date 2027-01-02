"""Pictures of the parts for the cards of the workshop: the real models of the game under studio lamps, on a clear background.
Writes assets/textures/tune_cards.png and game/data/ui/tune_cards.ini. usage: build_cards.py [name ...]  (with names: single pictures into out/cards)"""
import os
import re
import struct
import sys

import numba as nb
import numpy as np
from PIL import Image

ROOT = os.path.normpath(os.path.join(os.path.dirname(os.path.abspath(__file__)), '..'))
sys.path.insert(0, os.path.join(ROOT, 'tools'))
import meshkit as mk  # noqa: E402
import raytrace as rt  # noqa: E402

CARS = os.path.join(ROOT, 'game', 'data', 'cars')
MAT = {m: i for i, m in enumerate(re.findall(r'^CAR_MATERIAL\((\w+)\)', open(os.path.join(ROOT, 'shaders', 'carmaterials.inc')).read(), re.M))}
VERTEX = np.dtype([('p', '<f4', 3), ('n', '<i2', 2), ('c', 'u1', 4), ('a', '<f4', 2), ('b', '<f4', 2)])
CELL = 256
# colour (linear), metal, roughness, clear coat, light of its own
LOOK = dict(PAINT=(0.50, 0.012, 0.012, 0.25, 0.32, 1, 0), GLOSS=(0.010, 0.010, 0.011, 0, 0.25, 1, 0), CARBON=(0.030, 0.031, 0.034, 0.3, 0.38, 1, 0), PLASTIC=(0.030, 0.030, 0.032, 0, 0.6, 0, 0), RUBBER=(0.018, 0.018, 0.018, 0, 0.7, 0, 0),
            TYRE=(0.022, 0.022, 0.023, 0, 0.75, 0, 0), RIM=(0.34, 0.35, 0.37, 0.9, 0.24, 0.6, 0), DISC=(0.42, 0.42, 0.42, 1, 0.28, 0, 0), CALIPER=(0.52, 0.02, 0.015, 0, 0.3, 1, 0), EXHAUST=(0.62, 0.60, 0.57, 1, 0.16, 0, 0),
            CHROME=(0.75, 0.75, 0.76, 1, 0.06, 0, 0), SEAT=(0.30, 0.045, 0.03, 0, 0.5, 0, 0), LEATHER=(0.026, 0.026, 0.028, 0, 0.5, 0, 0), CLOTH=(0.10, 0.10, 0.11, 0, 0.9, 0, 0), CARPET=(0.03, 0.03, 0.03, 0, 1, 0, 0), TRIM=(0.035, 0.036, 0.038, 0, 0.45, 0, 0),
            ALU=(0.60, 0.61, 0.62, 1, 0.30, 0, 0), BELT=(0.03, 0.03, 0.03, 0, 0.8, 0, 0), PIPING=(0.5, 0.5, 0.5, 0, 0.6, 0, 0), SYMBOL=(0.8, 0.8, 0.8, 0, 0.6, 0, 0), PEDAL=(0.5, 0.5, 0.5, 1, 0.4, 0, 0), BADGE=(0.7, 0.7, 0.72, 0.6, 0.2, 1, 0),
            MIRROR=(0.8, 0.8, 0.8, 1, 0.02, 0, 0), LED_DAY=(0.9, 0.9, 1.0, 0, 0.3, 0, 1.2), LED_LOW=(0.7, 0.7, 0.75, 0.5, 0.1, 0, 0), LED_HIGH=(0.7, 0.7, 0.75, 0.5, 0.1, 0, 0), LAMP_INSIDE=(0.02, 0.02, 0.02, 0, 0.3, 0, 0), LAMP_REAR=(0.5, 0.01, 0.01, 0, 0.15, 1, 0.1),
            LAMP_THIRD=(0.4, 0.01, 0.01, 0, 0.2, 1, 0), LAMP_TURN=(0.7, 0.3, 0.02, 0, 0.2, 1, 0), LAMP_REVERSE=(0.7, 0.7, 0.7, 0, 0.2, 1, 0), REFLECTOR=(0.4, 0.02, 0.02, 0, 0.2, 1, 0), WINDSCREEN=(0.012, 0.014, 0.016, 0, 0.03, 1, 0), WINDOW=(0.010, 0.012, 0.014, 0, 0.03, 1, 0),
            HEADGLASS=(0.10, 0.11, 0.12, 0, 0.04, 1, 0), REARGLASS=(0.20, 0.01, 0.01, 0, 0.06, 1, 0),
            STEEL=(0.46, 0.46, 0.47, 1, 0.34, 0, 0), IRON=(0.20, 0.195, 0.19, 1, 0.5, 0, 0), RED=(0.55, 0.018, 0.014, 0, 0.3, 1, 0), BLUE=(0.02, 0.10, 0.50, 0, 0.3, 1, 0), YELLOW=(0.75, 0.45, 0.02, 0, 0.35, 1, 0), BLACK=(0.02, 0.02, 0.022, 0, 0.4, 1, 0),
            SHELL=(0.40, 0.41, 0.42, 0.6, 0.34, 1, 0), CONE=(0.028, 0.029, 0.032, 0, 0.5, 0.4, 0), NEON=(0.30, 0.05, 1.0, 0, 0.3, 0, 2.6),
            GOLD=(0.80, 0.52, 0.20, 1, 0.25, 0, 0), GREEN=(0.02, 0.30, 0.08, 0, 0.4, 1, 0), GLOW=(0.10, 0.62, 1.0, 0, 0.5, 0, 2.2), HOT=(1.0, 0.45, 0.10, 0, 0.5, 0, 2.0), WHITE=(0.75, 0.75, 0.74, 0, 0.4, 0.5, 0))
KINDS = list(LOOK)
TABLE = np.array([LOOK[k] for k in KINDS], np.float32)
OF = {k: i for i, k in enumerate(KINDS)}
CARMAT = np.array([OF.get(m, OF['TRIM']) for m in MAT], np.int64)


def undo_octahedral(n):
    n = n.astype(np.float64) / 32767
    z = 1 - np.abs(n).sum(1)
    x = np.where(z < 0, (1 - np.abs(n[:, 1])) * np.where(n[:, 0] < 0, -1, 1), n[:, 0])
    y = np.where(z < 0, (1 - np.abs(n[:, 0])) * np.where(n[:, 1] < 0, -1, 1), n[:, 1])
    v = np.stack([x, y, z], 1)
    return v / np.maximum(np.linalg.norm(v, axis=1, keepdims=True), 1e-9)


class Scene:
    def __init__(self):
        self.t, self.n, self.m = [], [], []

    def add(self, tri, nor, mat):
        self.t.append(np.asarray(tri, np.float32)), self.n.append(np.asarray(nor, np.float32)), self.m.append(np.asarray(mat, np.int64))
        return self

    def part(self, car, file, *names, only=None, swap=None, where=None, at=(0, 0, 0), placed=False):
        """Pieces of a car's model; only: materials that are kept, swap: {material: other}, where: function of the middles"""
        b = open(os.path.join(CARS, car, file), 'rb').read()
        _, _, n, nv, ni = struct.unpack('<5I', b[:20])
        v = np.frombuffer(b, VERTEX, nv, 20 + n * 152)
        i = np.frombuffer(b, '<u4', ni, 20 + n * 152 + nv * 36)
        for k in range(n):
            r = b[20 + k * 152:20 + (k + 1) * 152]
            if r[:48].split(b'\0')[0].decode() not in names:
                continue
            fi, ci, fv, cv = struct.unpack('<4I', r[96:112])
            t = i[fi:fi + ci].reshape(-1, 3).astype(np.int64) + fv
            m = CARMAT[np.minimum(v['c'][t[:, 0], 1], len(CARMAT) - 1)]
            keep = np.ones(len(t), bool)
            if only:
                keep &= np.isin(m, [OF[o] for o in only])
            if where is not None:
                keep &= where(v['p'][t].mean(1))
            for a, c in (swap or {}).items():
                m = np.where(m == OF[a], OF[c], m)
            t, m = t[keep], m[keep]
            hub = np.array(struct.unpack('<3f', r[136:148]), np.float32) if placed else 0  # the wheels are drawn around their hubs
            self.add(v['p'][t] + np.asarray(at, np.float32) + hub, undo_octahedral(v['n'][t.ravel()]).reshape(-1, 3, 3), m)
        return self

    def cut(self, car, *names):
        """Takes away what stands before the loudspeakers of the Smart, as the shader does it."""
        b = open(os.path.join(CARS, car, 'tuning.gcm'), 'rb').read()
        t, n, m = self.done()
        keeps = [OF[k] for k in ('CONE', 'CHROME', 'RUBBER', 'NEON', 'ALU')]
        holes = [struct.unpack('<3f3f4f', b[20 + k * 152 + 112:172 + k * 152]) for k in range(struct.unpack('<I', b[8:12])[0]) if b[20 + k * 152:68 + k * 152].split(b'\0')[0].decode() in ['@hole_' + n for n in names]]
        for _ in range(7):  # large triangles are divided first
            c, size = t.mean(1), np.linalg.norm(t - t[:, [1, 2, 0]], axis=2).max(1)
            near = np.zeros(len(t), bool)
            for q in holes:
                d = np.linalg.norm(c - np.array(q[:3]), axis=1)
                near |= (d < q[9] + size) & (d > q[9] - size)
            near &= (size > 0.007) & ~np.isin(m, keeps)
            if not near.any():
                break
            parts = []
            for v in (t[near], n[near]):
                a, e, f = v[:, 0], v[:, 1], v[:, 2]
                x, y, z = (a + e) / 2, (e + f) / 2, (f + a) / 2
                parts.append(np.concatenate([np.stack(w, 1) for w in ((a, x, z), (x, e, y), (z, y, f), (x, y, z))]))
            t, n, m = np.concatenate([t[~near], parts[0]]), np.concatenate([n[~near], parts[1]]), np.concatenate([m[~near], np.tile(m[near], 4)])
        c, keep = t.mean(1), np.ones(len(t), bool)
        for q in holes:
            keep &= np.isin(m, keeps) | (np.linalg.norm(c - np.array(q[:3]), axis=1) > q[9])
        self.t, self.n, self.m = [t[keep]], [n[keep]], [m[keep]]
        return self

    def kit(self, k, kind, at=(0, 0, 0), rot=None):
        p, n, _, _, _, t = k.arrays()
        r = np.eye(3) if rot is None else rot
        p, n = p @ r.T + np.asarray(at, float), n @ r.T
        return self.add(p[t], n[t], np.full(len(t), OF[kind]))

    def done(self):
        return np.concatenate(self.t), np.concatenate(self.n), np.concatenate(self.m)


# the lamps around the thing: direction, cosine of the edge, strength, colour
LAMPS = np.array([(0.1, 0.96, 0.25, 0.74, 3.4, 1.0, 0.99, 0.97), (-0.80, 0.36, 0.48, 0.90, 7.0, 1.0, 0.96, 0.90), (0.86, 0.22, -0.46, 0.93, 9.0, 0.72, 0.86, 1.0), (0.55, 0.18, 0.81, 0.965, 3.2, 1.0, 0.98, 0.95), (-0.5, 0.1, -0.86, 0.95, 5.0, 1.0, 0.70, 0.55)], np.float32)
LAMPS[:, :3] /= np.linalg.norm(LAMPS[:, :3], axis=1, keepdims=True)


@nb.njit(fastmath=True)
def studio(d0, d1, d2, lamps, shining):
    g = 0.5 * (d1 + 1)
    r = 0.035 + 0.16 * g * g
    c0, c1, c2 = r, r * 1.03, r * 1.10
    if shining:
        for i in range(len(lamps)):
            t = d0 * lamps[i, 0] + d1 * lamps[i, 1] + d2 * lamps[i, 2]
            if t > lamps[i, 3]:
                s = min((t - lamps[i, 3]) / 0.02, 1.0) * lamps[i, 4]
                c0, c1, c2 = c0 + lamps[i, 5] * s, c1 + lamps[i, 6] * s, c2 + lamps[i, 7] * s
    return c0, c1, c2


@nb.njit(parallel=True, fastmath=True)
def render(box, link, tri, nor, mat, table, lamps, eye, right, up, forward, size, spp, floor_, seed):
    out = np.zeros((size, size, 4), np.float32)
    for j in nb.prange(size):
        np.random.seed(seed + j * 7919)
        o, d = np.empty(3, np.float32), np.empty(3, np.float32)
        for i in range(size):
            R, G, B, A = 0.0, 0.0, 0.0, 0.0
            for s in range(spp):
                x, y = (i + np.random.random()) / size * 2 - 1, 1 - (j + np.random.random()) / size * 2
                l = 0.0
                for k in range(3):
                    o[k] = eye[k]
                    d[k] = forward[k] + right[k] * x + up[k] * y
                    l += d[k] * d[k]
                l = l ** 0.5
                for k in range(3):
                    d[k] /= l
                t0, t1, t2, a = 1.0, 1.0, 1.0, 0.0
                r, g, b = 0.0, 0.0, 0.0
                shining = True
                for bounce in range(5):
                    t, w = rt.nearest(box, link, tri, o, d)
                    if w < 0:
                        if bounce == 0:
                            if d[1] < -1e-3 and floor_ > -1e8:  # its shadow on the ground
                                h = (floor_ - o[1]) / d[1]
                                p0, p1, p2 = o[0] + d[0] * h, floor_ + 1e-4, o[2] + d[2] * h
                                u, v = np.random.random(), np.random.random() * 6.2831853
                                q = u ** 0.5
                                o[0], o[1], o[2] = p0, p1, p2
                                d[0], d[1], d[2] = q * np.cos(v), (1 - u) ** 0.5, q * np.sin(v)
                                _, w = rt.nearest(box, link, tri, o, d)
                                if w >= 0:
                                    a = 0.62
                            break
                        e0, e1, e2 = studio(d[0], d[1], d[2], lamps, shining)
                        r, g, b = r + t0 * e0, g + t1 * e1, b + t2 * e2
                        break
                    a = 1.0
                    T, N = tri[w], nor[w]
                    p0, p1, p2 = o[0] + d[0] * t, o[1] + d[1] * t, o[2] + d[2] * t
                    ax, ay, az = T[1, 0] - T[0, 0], T[1, 1] - T[0, 1], T[1, 2] - T[0, 2]
                    bx, by, bz = T[2, 0] - T[0, 0], T[2, 1] - T[0, 1], T[2, 2] - T[0, 2]
                    cx, cy, cz = p0 - T[0, 0], p1 - T[0, 1], p2 - T[0, 2]
                    d00, d01, d11 = ax * ax + ay * ay + az * az, ax * bx + ay * by + az * bz, bx * bx + by * by + bz * bz
                    d20, d21 = cx * ax + cy * ay + cz * az, cx * bx + cy * by + cz * bz
                    den = max(d00 * d11 - d01 * d01, 1e-20)
                    v = (d11 * d20 - d01 * d21) / den
                    u = (d00 * d21 - d01 * d20) / den
                    n0 = N[0, 0] * (1 - u - v) + N[1, 0] * v + N[2, 0] * u
                    n1 = N[0, 1] * (1 - u - v) + N[1, 1] * v + N[2, 1] * u
                    n2 = N[0, 2] * (1 - u - v) + N[1, 2] * v + N[2, 2] * u
                    g0, g1, g2 = ay * bz - az * by, az * bx - ax * bz, ax * by - ay * bx
                    if g0 * d[0] + g1 * d[1] + g2 * d[2] > 0:
                        g0, g1, g2 = -g0, -g1, -g2
                    if n0 * g0 + n1 * g1 + n2 * g2 < 0:
                        n0, n1, n2 = -n0, -n1, -n2
                    l = max((n0 * n0 + n1 * n1 + n2 * n2) ** 0.5, 1e-9)
                    n0, n1, n2 = n0 / l, n1 / l, n2 / l
                    M = table[mat[w]]
                    if M[6] > 0:
                        r, g, b = r + t0 * M[0] * M[6], g + t1 * M[1] * M[6], b + t2 * M[2] * M[6]
                    c = min(max(-(n0 * d[0] + n1 * d[1] + n2 * d[2]), 0.02), 1.0)
                    f5 = (1 - c) ** 5
                    coat = (0.04 + 0.96 * f5) * M[5]
                    z = np.random.random()
                    rough, spec = M[4], False
                    often = max(coat, 0.35) if coat > 0 and bounce == 0 else coat  # the shine of the lacquer is looked at more often than it counts
                    if z < often:
                        rough, spec = 0.03, True
                        t0, t1, t2 = t0 * coat / often, t1 * coat / often, t2 * coat / often
                    else:
                        z = (z - often) / max(1 - often, 1e-6)
                        k = (1 - coat) / max(1 - often, 1e-6)
                        t0, t1, t2 = t0 * k, t1 * k, t2 * k
                        pm = M[3] if M[3] > 0.99 else M[3] + (1 - M[3]) * (0.04 + 0.96 * f5) * (1 - 0.7 * M[4])
                        if M[3] < 0.05 and M[4] > 0.45:
                            pm = 0.0  # rubber and dull plastic: only scattered light
                        if z < pm:
                            spec = True
                            if M[3] > 0.05:
                                k = f5 * (1 - M[4])
                                t0, t1, t2 = t0 * (M[0] + (1 - M[0]) * k), t1 * (M[1] + (1 - M[1]) * k), t2 * (M[2] + (1 - M[2]) * k)
                        else:
                            t0, t1, t2 = t0 * M[0], t1 * M[1], t2 * M[2]
                    shining = spec
                    l = max((g0 * g0 + g1 * g1 + g2 * g2) ** 0.5, 1e-12)
                    o[0], o[1], o[2] = p0 + g0 / l * 2e-4, p1 + g1 / l * 2e-4, p2 + g2 / l * 2e-4
                    if not spec:  # one of the lamps directly
                        i_ = int(np.random.random() * len(lamps))
                        q0, q1 = np.random.random(), np.random.random() * 6.2831853
                        ct = 1 - q0 * (1 - lamps[i_, 3])
                        st = max(1 - ct * ct, 0.0) ** 0.5
                        w0, w1, w2 = lamps[i_, 0], lamps[i_, 1], lamps[i_, 2]
                        sg = 1.0 if w2 >= 0 else -1.0
                        aa = -1.0 / (sg + w2)
                        bb = w0 * w1 * aa
                        hx, hy = st * np.cos(q1), st * np.sin(q1)
                        d[0] = (1 + sg * w0 * w0 * aa) * hx + bb * hy + w0 * ct
                        d[1] = sg * bb * hx + (sg + w1 * w1 * aa) * hy + w1 * ct
                        d[2] = -sg * w0 * hx - w1 * hy + w2 * ct
                        cn = n0 * d[0] + n1 * d[1] + n2 * d[2]
                        if cn > 0 and g0 * d[0] + g1 * d[1] + g2 * d[2] > 0:
                            _, w = rt.nearest(box, link, tri, o, d)
                            if w < 0:
                                k = min((ct - lamps[i_, 3]) / 0.02, 1.0) * lamps[i_, 4] * cn * 2 * (1 - lamps[i_, 3]) * len(lamps)
                                r, g, b = r + t0 * lamps[i_, 5] * k, g + t1 * lamps[i_, 6] * k, b + t2 * lamps[i_, 7] * k
                    q0, q1 = np.random.random(), np.random.random() * 6.2831853
                    if spec:  # a mirror whose direction is a little uncertain
                        al = rough * rough
                        ct = ((1 - q0) / (1 + (al * al - 1) * q0)) ** 0.5
                        st = max(1 - ct * ct, 0.0) ** 0.5
                    else:
                        st, ct = q0 ** 0.5, (1 - q0) ** 0.5
                    sg = 1.0 if n2 >= 0 else -1.0
                    aa = -1.0 / (sg + n2)
                    bb = n0 * n1 * aa
                    hx, hy = st * np.cos(q1), st * np.sin(q1)
                    h0 = (1 + sg * n0 * n0 * aa) * hx + bb * hy + n0 * ct
                    h1 = sg * bb * hx + (sg + n1 * n1 * aa) * hy + n1 * ct
                    h2 = -sg * n0 * hx - n1 * hy + n2 * ct
                    if spec:
                        k = 2 * (d[0] * h0 + d[1] * h1 + d[2] * h2)
                        h0, h1, h2 = d[0] - k * h0, d[1] - k * h1, d[2] - k * h2
                        if h0 * n0 + h1 * n1 + h2 * n2 < 0:
                            k = 2 * (h0 * n0 + h1 * n1 + h2 * n2)
                            h0, h1, h2 = h0 - k * n0, h1 - k * n1, h2 - k * n2
                    l = max((h0 * h0 + h1 * h1 + h2 * h2) ** 0.5, 1e-9)
                    d[0], d[1], d[2] = h0 / l, h1 / l, h2 / l
                    if t0 + t1 + t2 < 0.01:
                        break
                m = max(r, max(g, b))  # single very bright paths would leave dots
                if m > 6:
                    r, g, b = r * 6 / m, g * 6 / m, b * 6 / m
                R, G, B, A = R + r, G + g, B + b, A + a
            out[j, i, 0], out[j, i, 1], out[j, i, 2], out[j, i, 3] = R / spp, G / spp, B / spp, A / spp
    return out


def calm(c):  # takes the grain of the few rays out, edges stay
    n = np.log1p(np.clip(c, 0, 8) * 4)
    pad = np.pad(n, ((3, 3), (3, 3), (0, 0)), 'edge')
    mean = lambda q: sum(np.roll(np.roll(q, y, 0), x, 1) for y in (-1, 0, 1) for x in (-1, 0, 1)) / 9
    soft = mean(pad)
    total, weight = np.zeros_like(n), np.zeros(n.shape[:2] + (1,))
    h, w = n.shape[:2]
    for y in range(-3, 4):
        for x in range(-3, 4):
            q, m = pad[3 + y:3 + y + h, 3 + x:3 + x + w], soft[3 + y:3 + y + h, 3 + x:3 + x + w]
            d = ((m - soft[3:3 + h, 3:3 + w]) ** 2).sum(-1, keepdims=True)
            k = np.exp(-d / 0.012 - (x * x + y * y) / 7.0)
            total, weight = total + q * k, weight + k
    return np.expm1(total / weight) / 4


def picture(scene, turn, pitch, fov=26, fill=0.90, spp=240, floor_=True, size=CELL, shift=(0, 0), focus=None):
    """turn: degrees, 0 looks at the front (-z side), 90 at the right side; the whole thing fills the picture"""
    t, n, m = scene.done()
    if focus is not None:
        lo, hi = np.array(focus[0], float), np.array(focus[1], float)
    else:
        lo, hi = t.reshape(-1, 3).min(0).astype(float), t.reshape(-1, 3).max(0).astype(float)
    c = (lo + hi) / 2
    a, e = np.radians(turn), np.radians(pitch)
    back = np.array([np.sin(a) * np.cos(e), np.sin(e), -np.cos(a) * np.cos(e)])
    f = -back
    r = np.cross(f, [0, 1, 0])
    r /= np.linalg.norm(r)
    u = np.cross(r, f)
    q = np.array([[x, y, z] for x in (lo[0], hi[0]) for y in (lo[1], hi[1]) for z in (lo[2], hi[2])]) - c
    if focus is None:
        s = t.reshape(-1, 3)[:: max(1, len(t) // 20000)].astype(float) - c
        q = s
    k = np.tan(np.radians(fov / 2))
    dist = max((np.abs(q @ r) / k + q @ back).max(), (np.abs(q @ u) / k + q @ back).max()) / fill
    # centred in the picture, not around the middle of the box
    x, y = (q @ r) / (dist - q @ back) / k, (q @ u) / (dist - q @ back) / k
    c = c + (r * (x.max() + x.min()) / 2 + u * (y.max() + y.min()) / 2) * k * dist
    eye = c + back * dist
    box, link, order = rt.build_bvh(t)
    lift = float(t[..., 1].min()) if floor_ else -1e9
    im = render(box, link, t[order], n[order], m[order], TABLE, LAMPS, eye.astype(np.float32), (r * k).astype(np.float32), (u * k).astype(np.float32), f.astype(np.float32), size, spp, lift, 11)
    c, a = im[..., :3] / np.maximum(im[..., 3:], 1e-3), im[..., 3:]
    c = calm(c)
    c = c * 1.15
    c = (c * (2.51 * c + 0.03)) / (c * (2.43 * c + 0.59) + 0.14)  # like the picture of the game
    c = np.where(c < 0.0031308, c * 12.92, 1.055 * np.clip(c, 0, 1) ** (1 / 2.4) - 0.055)
    return Image.fromarray((np.clip(np.concatenate([c, a], -1), 0, 1) * 255 + 0.5).astype('u1'), 'RGBA')


# ------------------------------------------------ things that the cars do not have as single parts
def gear(teeth, r, h, bore):
    k = mk.Mesh()
    n = teeth * 8
    a = np.arange(n) * 2 * np.pi / n
    p = np.arange(n) % 8
    rad = np.where((p >= 1) & (p <= 3), r * 1.10, np.where((p == 0) | (p == 4), r * 1.02, r * 0.93))
    ring = lambda q, y: np.c_[np.cos(a) * q, np.full(n, y), np.sin(a) * q]
    k.loft([ring(rad, 0), ring(rad, h)], (1, 1, 1), 0, caps=False)
    for y, s in ((0, -1), (h, 1)):
        o, i = ring(rad, y), ring(np.full(n, bore), y)
        v = np.vstack([o, i])
        t = []
        for j in range(n):
            q = [j, (j + 1) % n, n + (j + 1) % n, n + j]
            t += [[q[0], q[2], q[1]], [q[0], q[3], q[2]]] if s > 0 else [[q[0], q[1], q[2]], [q[0], q[2], q[3]]]
        k.put(v, (0, s, 0), t, (1, 1, 1), 0)
    k.loft([ring(np.full(n, bore), h), ring(np.full(n, bore), 0)], (1, 1, 1), 0, caps=False)
    return k


def coilover(s, at=(0, 0, 0), spring='RED'):
    k = mk.Mesh()
    k.lathe([(0.001, 0.0), (0.016, 0.0), (0.016, 0.03), (0.026, 0.035), (0.026, 0.23), (0.020, 0.235)], (1, 1, 1), 0, sides=40)
    s.kit(k, 'YELLOW', at)
    k = mk.Mesh()
    k.lathe([(0.0085, 0.23), (0.0085, 0.42)], (1, 1, 1), 0, sides=24)
    s.kit(k, 'CHROME', at)
    k = mk.Mesh()
    for y in (0.115, 0.135):
        k.lathe([(0.026, y), (0.046, y), (0.046, y + 0.012), (0.026, y + 0.012)], (1, 1, 1), 0, sides=36)
    k.lathe([(0.001, 0.405), (0.058, 0.405), (0.062, 0.412), (0.062, 0.424), (0.030, 0.432), (0.026, 0.448), (0.001, 0.448)], (1, 1, 1), 0, sides=48)
    s.kit(k, 'BLACK', at)
    k = mk.Mesh()
    f = np.linspace(0, 1, 220)
    w = f * 2 * np.pi * 6.2
    k.tube(np.c_[np.cos(w) * 0.044, 0.155 + f * 0.245, np.sin(w) * 0.044], 0.0062, (1, 1, 1), 0, sides=12)
    return s.kit(k, spring, at)


def brake(s, at=(0, 0, 0), caliper='RED'):
    k = mk.Mesh()
    k.lathe([(0.075, -0.016), (0.175, -0.016), (0.175, -0.004), (0.168, -0.003), (0.168, 0.003), (0.175, 0.004), (0.175, 0.016), (0.075, 0.016), (0.075, -0.016)], (1, 1, 1), 0, sides=96)
    r = mk.turn((1, 0, 0), 90)
    s.kit(k, 'DISC', at, r)
    k = mk.Mesh()
    k.lathe([(0.034, -0.012), (0.078, -0.012), (0.078, 0.045), (0.034, 0.045), (0.034, -0.012)], (1, 1, 1), 0, sides=64)
    s.kit(k, 'BLACK', at, r)
    k = mk.Mesh()
    for ring in range(4):  # drilled
        for i in range(24):
            a = (i + ring * 0.29) * 2 * np.pi / 24
            q = 0.094 + ring * 0.0215
            k.lathe([(0.001, 0.0163), (0.0032, 0.0163), (0.0032, 0.0166), (0.001, 0.0166)], (1, 1, 1), 0, sides=10, at=(np.cos(a) * q, 0, np.sin(a) * q))
            k.lathe([(0.001, -0.0166), (0.0032, -0.0166), (0.0032, -0.0163), (0.001, -0.0163)], (1, 1, 1), 0, sides=10, at=(np.cos(a) * q, 0, np.sin(a) * q))
    s.kit(k, 'BLACK', at, r)
    k = mk.Mesh()
    A = np.radians(np.linspace(18, 92, 15))
    rows = []
    for a in A:
        e = 0.7 + 0.3 * np.sin((a - A[0]) / (A[-1] - A[0]) * np.pi) ** 0.5
        rows.append([[np.cos(a) * q, np.sin(a) * q, z] for q, z in ((0.108 + 0.02 * (1 - e), -0.040), (0.196 * (0.96 + 0.04 * e), -0.040), (0.202 * (0.96 + 0.04 * e), -0.020), (0.202 * (0.96 + 0.04 * e), 0.020), (0.196 * (0.96 + 0.04 * e), 0.040), (0.108 + 0.02 * (1 - e), 0.040), (0.108, 0.021), (0.182, 0.019), (0.182, -0.019), (0.108, -0.021))])
    k.loft(rows, (1, 1, 1), 0)
    s.kit(k, caliper, at)
    k = mk.Mesh()
    for a in (35, 55, 75):
        q = np.radians(a)
        for z in (-1, 1):
            k.lathe([(0.001, 0), (0.017, 0), (0.017, 0.004), (0.013, 0.006), (0.001, 0.006)], (1, 1, 1), 0, sides=24, at=(np.cos(q) * 0.142, np.sin(q) * 0.142, z * 0.040), rot=mk.turn((1, 0, 0), 90 * z))
    return s.kit(k, 'STEEL', at)


def exhaust(s, tips='EXHAUST', body='STEEL'):
    k = mk.Mesh()
    k.loft([[[x, 0.06 * np.sin(a) * e, 0.13 * np.cos(a) * e + 0.0] for a in np.linspace(0, 2 * np.pi, 40, False)] for x, e in ((-0.30, 0.72), (-0.285, 0.95), (-0.27, 1.0), (0.27, 1.0), (0.285, 0.95), (0.30, 0.72))], (1, 1, 1), 0)
    s.kit(k, body)
    k = mk.Mesh()
    for x in (-0.36, -0.36):
        pass
    k.tube([(0.05, 0, 0.12), (0.06, 0.01, 0.24), (0.02, 0.03, 0.38), (-0.10, 0.04, 0.50), (-0.16, 0.04, 0.70)], 0.030, (1, 1, 1), 0, sides=24)
    k.tube([(-0.02, 0, 0.12), (-0.03, 0.01, 0.24), (-0.10, 0.03, 0.36), (-0.24, 0.04, 0.48), (-0.28, 0.04, 0.70)], 0.030, (1, 1, 1), 0, sides=24)
    s.kit(k, body)
    k = mk.Mesh()
    for x in (-0.23, -0.12, 0.12, 0.23):
        k.tube([(x * 0.95, 0, -0.10), (x, 0.004, -0.17), (x, 0.01, -0.21)], 0.030, (1, 1, 1), 0, sides=28, caps=False)
        k.lathe([(0.030, 0.0), (0.046, 0.004), (0.049, 0.020), (0.049, 0.115), (0.046, 0.118), (0.043, 0.115), (0.043, 0.02), (0.030, 0.012)], (1, 1, 1), 0, sides=40, at=(x, 0.01, -0.19), rot=mk.turn((1, 0, 0), -90))
    return s.kit(k, tips)


def ecu(s):
    k = mk.Mesh()
    k.box((0, 0.02, 0), (0.20, 0.030, 0.15), (1, 1, 1), 0, bevel=0.004)
    for i in range(11):
        k.box((-0.085 + i * 0.017, 0.040, 0.012), (0.006, 0.014, 0.115), (1, 1, 1), 0, bevel=0.0015)
    s.kit(k, 'ALU')
    k = mk.Mesh()
    k.box((-0.045, 0.022, -0.084), (0.075, 0.030, 0.030), (1, 1, 1), 0, bevel=0.003)
    k.box((0.050, 0.022, -0.084), (0.085, 0.030, 0.030), (1, 1, 1), 0, bevel=0.003)
    s.kit(k, 'BLACK')
    k = mk.Mesh()
    for x0, n in ((-0.075, 9), (0.016, 10)):
        for i in range(n):
            for j in range(3):
                k.box((x0 + i * 0.0072, 0.014 + j * 0.008, -0.1005), (0.003, 0.003, 0.004), (1, 1, 1), 0)
    s.kit(k, 'GOLD')
    k = mk.Mesh()
    k.box((0, 0.0485, 0.012), (0.10, 0.004, 0.055), (1, 1, 1), 0, bevel=0.001)
    s.kit(k, 'BLACK')
    k = mk.Mesh()
    x = np.linspace(-0.042, 0.042, 40)
    k.tube(np.c_[x, np.full(40, 0.0512), 0.030 - 0.034 * np.clip((x + 0.042) / 0.05, 0, 1) ** 0.7 + 0.012 * np.clip((x - 0.01) / 0.03, 0, 1) ** 2], 0.0012, (1, 1, 1), 0, sides=6)
    return s.kit(k, 'GLOW')


def gearbox(s):
    for teeth, r, x, z, y, m in ((26, 0.090, -0.06, 0.0, 0.0, 'STEEL'), (17, 0.058, 0.093, 0.035, 0.0, 'IRON'), (15, 0.052, -0.06, 0.0, 0.040, 'STEEL'), (28, 0.096, 0.093, 0.035, 0.040, 'STEEL')):
        s.kit(gear(teeth, r, 0.030, 0.020), m, (x, y, z))
    k = mk.Mesh()
    k.lathe([(0.001, -0.03), (0.020, -0.03), (0.020, 0.13), (0.016, 0.134), (0.001, 0.134)], (1, 1, 1), 0, sides=28, at=(-0.06, 0, 0))
    k.lathe([(0.001, -0.03), (0.020, -0.03), (0.020, 0.10), (0.016, 0.104), (0.001, 0.104)], (1, 1, 1), 0, sides=28, at=(0.093, 0, 0.035))
    return s.kit(k, 'CHROME')


def service(s):
    k = mk.Mesh()  # an open-end wrench and a ratchet
    k.box((0, 0.012, 0), (0.030, 0.010, 0.26), (1, 1, 1), 0, bevel=0.004)
    k.lathe([(0.020, 0.004), (0.036, 0.004), (0.038, 0.008), (0.038, 0.016), (0.036, 0.020), (0.020, 0.020), (0.020, 0.004)], (1, 1, 1), 0, sides=40, at=(0, 0, 0.155))
    for a in (-1, 1):
        k.box((a * 0.022, 0.012, -0.150), (0.018, 0.016, 0.050), (1, 1, 1), 0, bevel=0.005, rot=mk.turn((0, 1, 0), a * 12))
    k.box((0, 0.012, -0.128), (0.050, 0.016, 0.026), (1, 1, 1), 0, bevel=0.006)
    s.kit(k, 'CHROME', (-0.05, 0.0, 0), mk.turn((0, 1, 0), 32))
    k = mk.Mesh()
    k.lathe([(0.001, 0.0), (0.019, 0.0), (0.020, 0.004), (0.020, 0.030), (0.017, 0.034), (0.001, 0.034)], (1, 1, 1), 0, sides=36, at=(0, 0.004, -0.10))
    k.box((0, 0.020, -0.03), (0.014, 0.012, 0.11), (1, 1, 1), 0, bevel=0.004)
    s.kit(k, 'CHROME', (0.05, 0.022, 0), mk.turn((0, 1, 0), -38))
    k = mk.Mesh()
    k.box((0, 0.020, 0.075), (0.026, 0.022, 0.125), (1, 1, 1), 0, bevel=0.010)
    s.kit(k, 'RED', (0.05, 0.022, 0), mk.turn((0, 1, 0), -38))
    k = mk.Mesh()
    k.lathe([(0.001, 0.0), (0.040, 0.0), (0.041, 0.004), (0.041, 0.100), (0.036, 0.112), (0.014, 0.116), (0.014, 0.135), (0.001, 0.135)], (1, 1, 1), 0, sides=48, at=(0.02, 0, 0.12))
    return s.kit(k, 'YELLOW')


M4, E46, SMART = 'bmw_m4_competition_2022', 'bmw_m3_e46_2003', 'smart_fortwo_brabus_2004'
WHOLE = ('body', 'body_glass', 'door_l', 'door_l_glass', 'door_r', 'door_r_glass', 'hood', 'trunk', 'trunk_glass', 'bumper_f', 'bumper_f_glass', 'bumper_r', 'mirror_l', 'mirror_r', 'wheel_fl', 'wheel_fr', 'wheel_rl', 'wheel_rr')


def car(paint=(0.50, 0.012, 0.012), rough=0.32, coat=1.0, extra=()):
    TABLE[OF['PAINT']] = (*paint, 0.25, rough, coat, 0)
    s = Scene().part(E46, 'car.gcm', *WHOLE, placed=True)
    if extra:
        s.part(E46, 'tuning.gcm', *extra)
    return s


def smart(*extra, without=(), stock=True):
    s = Scene().part(SMART, 'car.gcm', *[n for n in WHOLE + ('hood_2', 'trunk_2', 'steering') + (('skirts_0', 'diffuser_0') if stock else ()) if n not in without], placed=True)
    return s.part(SMART, 'tuning.gcm', *extra) if extra else s


def standard_paint():
    TABLE[OF['PAINT']] = LOOK['PAINT']


def names_of(file):
    b = open(os.path.join(ROOT, 'game', 'data', 'cars', 'scania_r730_2014', file), 'rb').read()
    return [b[20 + i * 152:68 + i * 152].split(b'\0')[0].decode() for i in range(struct.unpack_from('<I', b, 8)[0])]


LORRY = names_of('tuning.gcm')
TRUCK = [n for n in names_of('car.gcm') if not n.startswith('needle')]


def jobs():
    """name -> function that gives the picture"""
    S = Scene
    wheel = dict(turn=-62, pitch=8, fov=22)
    J = {}
    J['wheels'] = J['wheels_0'] = lambda: picture(S().part(M4, 'car.gcm', 'wheel_fl'), **wheel)
    for k in (1, 2, 3):
        J['wheels_%d' % k] = lambda k=k: picture(S().part(M4, 'tuning.gcm', 'rim%d_fl' % k).part(M4, 'car.gcm', 'wheel_fl', only=('TYRE',)), **wheel)
    J['tyres'] = lambda: picture(S().part(M4, 'car.gcm', 'wheel_fl', only=('TYRE',)), -50, 14, 24)
    J['splitter'] = lambda: picture(S().part(M4, 'tuning.gcm', 'splitter'), 28, 22)
    J['skirts'] = lambda: picture(S().part(M4, 'tuning.gcm', 'skirts'), 52, 20)
    J['bumper'] = lambda: picture(S().part(E46, 'car.gcm', 'bumper_f', 'bumper_f_glass').part(E46, 'tuning.gcm', 'canards'), 28, 12)
    J['bumper_0'] = lambda: picture(S().part(E46, 'car.gcm', 'bumper_f', 'bumper_f_glass'), 28, 12)
    J['spoiler'] = J['spoiler_2'] = lambda: picture(S().part(M4, 'tuning.gcm', 'wing'), 152, 14)
    J['spoiler_1'] = lambda: picture(S().part(M4, 'tuning.gcm', 'lip'), 152, 22)
    J['spoiler_0'] = lambda: picture(S().part(E46, 'car.gcm', 'trunk'), 152, 24)
    J['diffuser'] = lambda: picture(S().part(M4, 'tuning.gcm', 'diffuser'), 156, -6)
    J['hood_0'] = J['hood_3'] = lambda: picture(S().part(E46, 'car.gcm', 'hood'), 30, 30)
    J['hood'] = J['hood_1'] = J['hood_2'] = lambda: picture(S().part(E46, 'car.gcm', 'hood', swap=dict(PAINT='CARBON')), 30, 30)
    J['fenders'] = lambda: picture(S().part(E46, 'car.gcm', *WHOLE, placed=True), 58, 8, 30, focus=((0.2, 0.05, -2.05), (0.95, 0.95, -0.65)), fill=0.86)
    J['tint'] = lambda: picture(S().part(E46, 'car.gcm', 'door_r', 'door_r_glass', 'mirror_r'), 76, 8)
    J['tips'] = lambda: picture(exhaust(S()), 24, 8, focus=((-0.30, -0.05, -0.32), (-0.05, 0.07, -0.12)), fill=0.74)
    J['tips_1'] = lambda: picture(exhaust(S(), 'BLACK'), 24, 8, focus=((-0.30, -0.05, -0.32), (-0.05, 0.07, -0.12)), fill=0.74)
    J['tips_2'] = lambda: picture(exhaust(S(), 'BLUE'), 24, 8, focus=((-0.30, -0.05, -0.32), (-0.05, 0.07, -0.12)), fill=0.74)
    J['exhaust'] = J['exhaust_1'] = lambda: picture(exhaust(S()), 34, 26)
    J['exhaust_0'] = lambda: picture(exhaust(S(), 'EXHAUST', 'IRON'), 34, 26)
    J['exhaust_2'] = lambda: picture(exhaust(S(), 'BLUE', 'EXHAUST'), 34, 26)
    J['engine'] = lambda: picture(S().part(M4, 'car.gcm', 'bay'), 14, 46, 26, floor_=False)
    J['swap'] = lambda: picture(S().part(M4, 'car.gcm', 'bay'), -38, 34, 22, floor_=False, focus=((-0.42, 0.45, -2.0), (0.42, 0.95, -1.0)))
    J['charger'] = J['charger_2'] = lambda: picture(S().part(E46, 'tuning.gcm', 'turbo'), 40, 24)
    J['charger_1'] = lambda: picture(S().part(E46, 'tuning.gcm', 'super'), 40, 24)
    J['charger_3'] = lambda: picture(S().part(E46, 'tuning.gcm', 'turbos'), 20, 30)
    J['cooler'] = J['cooler_1'] = lambda: picture(S().part(M4, 'tuning.gcm', 'cooler1'), 28, 16)
    J['cooler_2'] = lambda: picture(S().part(M4, 'tuning.gcm', 'cooler2'), 28, 16)
    J['ecu'] = lambda: picture(ecu(S()), 28, 38)
    J['gearbox'] = lambda: picture(gearbox(S()), 20, 36)
    J['height'] = lambda: picture(coilover(S()), 20, 8)
    J['height_0'] = lambda: picture(coilover(S(), spring='IRON'), 20, 8)
    J['height_2'] = lambda: picture(coilover(S(), spring='BLUE'), 20, 8)
    J['height_3'] = lambda: picture(coilover(coilover(S(), (-0.075, 0, 0), 'RED'), (0.075, 0, 0.03), 'RED'), 20, 8)
    J['brakes'] = J['brakes_2'] = lambda: picture(brake(S()), 36, 12)
    J['brakes_0'] = lambda: picture(brake(S(), caliper='IRON'), 36, 12)
    J['brakes_1'] = lambda: picture(brake(S(), caliper='YELLOW'), 36, 12)
    for k, (rough, coat) in enumerate(((0.32, 1.0), (0.30, 0.0), (0.55, 0.0))):
        J['finish_%d' % k] = lambda rough=rough, coat=coat: picture(car((0.02, 0.10, 0.42), rough, coat), 34, 9, 24)
    kits = lambda k: ['kit%d_%s' % (k, q) for q in 'fsrth'] + (['kit2_b'] if k == 2 else [])
    J['kit'] = J['kit_2'] = lambda: picture(smart(*kits(2), stock=False), 34, 9, 24)
    J['kit_0'] = lambda: picture(smart(), 34, 9, 24)
    J['kit_1'] = lambda: picture(smart(*kits(1), stock=False), 34, 9, 24)
    speaker = dict(turn=-58, pitch=8, fov=24)
    J['doorsound'] = J['doorsound_2'] = lambda: picture(S().part(SMART, 'car.gcm', 'door_l', only=('PAINT', 'GLOSS', 'PLASTIC')).part(SMART, 'tuning.gcm', 'doors2_l').cut(SMART, 'doors2_l'), **speaker, focus=((-0.72, 0.40, -0.56), (-0.60, 0.86, 0.30)), fill=0.94)
    J['doorsound_1'] = lambda: picture(S().part(SMART, 'tuning.gcm', 'doors1_l', where=lambda p: p[:, 1] < 0.9).cut(SMART, 'doors1_l'), 52, 8, 24)
    J['doorsound_0'] = lambda: picture(S().part(SMART, 'car.gcm', 'door_l', 'door_l_glass'), -60, 8, 24)
    J['bootsound'] = J['bootsound_2'] = lambda: picture(S().part(SMART, 'tuning.gcm', 'boot2').cut(SMART, 'boot2'), 158, 14, 24)
    J['bootsound_1'] = lambda: picture(S().part(SMART, 'tuning.gcm', 'boot1').cut(SMART, 'boot1'), 158, 14, 24)
    J['nosesound'] = J['nosesound_1'] = lambda: picture(S().part(SMART, 'tuning.gcm', 'front1'), 16, 6, 24, floor_=False)
    J['roofsound'] = J['roofsound_2'] = lambda: picture(S().part(SMART, 'tuning.gcm', 'roof2'), 30, 14, 24, floor_=False)
    J['roofsound_1'] = lambda: picture(S().part(SMART, 'tuning.gcm', 'roof1'), 30, 14, 24, floor_=False)
    J['neon'] = lambda: picture(smart('neon', 'wing2'), 34, 4, 24)
    front = lambda p: p[:, 2] > 0.12
    J['horn'] = J['horn_1'] = J['horn_2'] = lambda: picture(S().part(SMART, 'tuning.gcm', 'roof2', where=front), 26, 24, 24)
    J['spoiler_3'] = lambda: picture(S().part(SMART, 'tuning.gcm', 'wing2'), 152, 10, 24)
    J['swap_6'] = lambda: picture(S().part(SMART, 'tuning.gcm', 'swap6'), 158, 32, 24)
    J['group_sound'] = lambda: picture(smart('neon', 'roof2', 'front1', 'doors2_l', 'doors2_r').cut(SMART, 'front1', 'doors2_l', 'doors2_r'), 34, 9, 24)
    lorry = lambda *a: S().part('scania_r730_2014', 'tuning.gcm', *a, swap=dict(CALIPER='BLUE'))
    views = dict(grille=('_h', 24, 8), letters=('_h', 16, 8), bull=('_f', 28, 10), lip=('_f', 28, 8), rooflamps=('', 24, 8), beacon=('', 24, 14), marker=('', 40, 10), visor=('', 28, -8), roofbox=('', 34, 16), trumpets=('', 34, 18),
                 antenna=('', 70, 6), stacks=('', 140, 12), deck=('', 150, 26), rear=('', 156, 14), flaps=('', 160, 8), guards=('', 130, 22), tanks=('', 62, 16), siderail=('', 62, 16), mirrors=('_mr', 30, 8), stripes=('', 74, 4), sign=('', 10, 6), nuts=('_fr', 74, 8))
    for place, (end, turn, pitch) in views.items():
        factory = place in ('grille', 'letters', 'visor', 'rear', 'flaps', 'tanks')
        for k in range(0 if factory else 1, 7):
            if '%s_%d%s' % (place, k, end) in LORRY:
                more = ['stripes_%d_dr' % k] if place == 'stripes' else []
                J['%s_%d' % (place, k)] = lambda place=place, k=k, end=end, turn=turn, pitch=pitch, more=more: picture(lorry('%s_%d%s' % (place, k, end), *more), turn, pitch, 24, spp=90, floor_=False)
    full = lambda *a: S().part('scania_r730_2014', 'car.gcm', *TRUCK, placed=True).part('scania_r730_2014', 'tuning.gcm', *a)
    J['lorry_front'] = lambda: picture(full('grille_1_h', 'letters_0_h', 'bull_2_f', 'visor_2', 'tanks_0', 'rear_0'), 30, 8, 24, spp=90)
    J['lorry_roof'] = lambda: picture(lorry('rooflamps_4', 'trumpets_2', 'beacon_1'), 28, 12, 24, spp=90, floor_=False)
    J['lorry_side'] = lambda: picture(full('grille_0_h', 'letters_0_h', 'visor_0', 'tanks_1', 'stacks_2', 'siderail_1', 'stripes_1', 'stripes_1_dr', 'rear_1', 'guards_2'), 104, 9, 24, spp=90)
    J['service'] = lambda: picture(service(S()), 20, 34)
    J['group_look'] = lambda: picture(car((0.50, 0.012, 0.012), extra=('splitter', 'wing', 'canards', 'skirts')), 34, 9, 24)
    J['group_paint'] = lambda: picture(car((0.62, 0.10, 0.01)), 34, 9, 24)
    J['group_upgrades'] = lambda: picture(S().part(E46, 'tuning.gcm', 'turbos'), 20, 30)
    J['group_wheels'] = lambda: picture(S().part(M4, 'tuning.gcm', 'rim2_fl').part(M4, 'car.gcm', 'wheel_fl', only=('TYRE',)), **wheel)
    J['group_fit'] = lambda: picture(coilover(brake(S()), (0.27, -0.16, 0.02)), 24, 9)
    seat = lambda p: (np.abs(p[:, 0] + 0.37) < 0.30) & (p[:, 1] > 0.18) & (p[:, 1] < 1.25) & (p[:, 2] > -0.15) & (p[:, 2] < 0.95)
    J['group_cabin'] = lambda: picture(S().part(M4, 'car.gcm', 'body', only=('SEAT', 'LEATHER', 'PIPING', 'TRIM', 'CARBON', 'ALU'), where=seat), 28, 12)
    return J


def with_colours(im):  # the picture of the paint booth: the car in many colours at once
    import colorsys
    a = np.asarray(im).astype(float)
    h, w = a.shape[:2]
    out = a.copy()
    y, x = np.mgrid[0:h, 0:w]
    wave = (x / w * 1.1 + 0.18 * np.sin(y / h * 7 + x / w * 5) + 0.10 * np.sin(x / w * 23)) % 1.0
    red = np.clip((a[..., 0] - a[..., 2]) / 90, 0, 1)
    v = a[..., 0] / 255
    rgb = np.array([[colorsys.hsv_to_rgb(k / 64, 0.85, 1.0)] for k in range(64)]).reshape(64, 3)[(wave * 64).astype(int) % 64]
    for c in range(3):
        out[..., c] = a[..., c] * (1 - red) + red * np.clip(rgb[..., c] * v * 255 * 1.1 + 40 * v * v, 0, 255)
    return Image.fromarray(out.astype('u1'), 'RGBA')


if __name__ == '__main__':
    J = jobs()
    out = os.path.join(ROOT, 'out', 'cards')
    os.makedirs(out, exist_ok=True)
    names = sys.argv[1:] or list(J)
    done = {}
    for k in names:
        f = J[k]
        same = next((q for q in done if J[q] is f), None)
        if same:
            done[k] = done[same]
            continue
        standard_paint()
        im = f()
        if k == 'group_paint':
            im = with_colours(im)
        im.save(os.path.join(out, k + '.png'))
        done[k] = im
        print(k, flush=True)
    if sys.argv[1:]:  # the others as they were
        for k in J:
            if k not in done:
                same = next((q for q in J if J[q] is J[k] and os.path.exists(os.path.join(out, q + '.png'))), None)
                if same is None:
                    sys.exit('no picture of ' + k)
                done[k] = done[same] if same in done else Image.open(os.path.join(out, same + '.png'))
    for k in ('mechanic',):  # photographed in the game
        p = os.path.join(ROOT, 'assets', 'textures', 'card_%s.png' % k)
        if os.path.exists(p):
            done[k] = Image.open(p).convert('RGBA').resize((CELL, CELL), Image.LANCZOS)
    cells, pictures = {}, []
    for k, im in done.items():
        i = next((i for i, q in enumerate(pictures) if q is im), None)
        if i is None:
            i = len(pictures)
            pictures.append(im)
        cells[k] = i
    rows = (len(pictures) + 7) // 8
    atlas = Image.new('RGBA', (8 * CELL, rows * CELL), (16, 21, 29, 0))
    for i, im in enumerate(pictures):
        atlas.paste(im, (i % 8 * CELL, i // 8 * CELL))
    atlas.save(os.path.join(ROOT, 'assets', 'textures', 'tune_cards.png'))
    os.makedirs(os.path.join(ROOT, 'game', 'data', 'ui'), exist_ok=True)
    with open(os.path.join(ROOT, 'game', 'data', 'ui', 'tune_cards.ini'), 'w') as f:
        f.write('# Pictures of the workshop in textures/tune_cards.dds. Written by tools/build_cards.py\n[cards]\ncolumns = 8\nrows = %d\n[cells]\n' % rows + ''.join('%s = %d\n' % (k, v) for k, v in sorted(cells.items())))
    print(len(pictures), 'pictures')
