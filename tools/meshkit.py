"""Small kit for modelling things with exact sizes: tubes, boxes with round edges, turned shapes, plates, lofts.
Every corner gets a position, a direction, a colour (linear), a material number and one more number for the shader."""
import numpy as np


def unit(v):
    v = np.asarray(v, float)
    return v / np.maximum(np.linalg.norm(v, axis=-1, keepdims=True), 1e-12)


def turn(axis, degrees):
    a, c, s = unit(axis), np.cos(np.radians(degrees)), np.sin(np.radians(degrees))
    k = np.array([[0, -a[2], a[1]], [a[2], 0, -a[0]], [-a[1], a[0], 0]])
    return np.eye(3) * c + s * k + (1 - c) * np.outer(a, a)


class Mesh:
    def __init__(self):
        self.p, self.n, self.c, self.u, self.m, self.t, self.count = [], [], [], [], [], [], 0

    # triangles are listed counter-clockwise as seen from outside
    def put(self, p, n, tri, colour, material, uv=None, extra=0.0):
        p = np.asarray(p, float).reshape(-1, 3)
        k = len(p)
        self.p.append(p)
        self.n.append(unit(np.broadcast_to(np.asarray(n, float), (k, 3))))
        self.c.append(np.broadcast_to(np.asarray(colour, float)[:3], (k, 3)))
        self.u.append(np.zeros((k, 2)) if uv is None else np.asarray(uv, float).reshape(-1, 2))
        self.m.append(np.tile([float(material), float(extra)], (k, 1)))
        self.t.append(np.asarray(tri, np.int64).reshape(-1, 3) + self.count)
        self.count += k

    def add(self, other, at=(0, 0, 0), rot=None, scale=1.0, mirror=False):
        r = np.eye(3) if rot is None else rot
        for p, n, c, u, m in zip(other.p, other.n, other.c, other.u, other.m):
            q, d = p * scale, n
            if mirror:
                q, d = q * [-1, 1, 1], d * [-1, 1, 1]
            self.p.append(q @ r.T + np.asarray(at, float))
            self.n.append(d @ r.T)
            self.c.append(c)
            self.u.append(u)
            self.m.append(m)
        for t in other.t:
            self.t.append((t[:, ::-1] if mirror else t) + self.count)
        self.count += other.count

    def arrays(self):
        return np.vstack(self.p), np.vstack(self.n), np.vstack(self.c), np.vstack(self.u), np.vstack(self.m), np.vstack(self.t)

    # ------------------------------------------------ shapes
    def tube(self, points, radius, colour, material, sides=12, caps=True, extra=0.0, flat=False):
        p = np.asarray(points, float).reshape(-1, 3)
        r = np.broadcast_to(np.asarray(radius, float), (len(p),))
        d = np.zeros_like(p)
        d[1:-1] = unit(p[2:] - p[:-2])
        d[0], d[-1] = unit(p[1] - p[0]), unit(p[-1] - p[-2])
        a = np.array([1.0, 0, 0]) if abs(d[0][0]) < 0.9 else np.array([0, 0, 1.0])
        x = unit(np.cross(d[0], a))
        rings, normals, along = [], [], np.concatenate([[0], np.cumsum(np.linalg.norm(np.diff(p, axis=0), axis=1))])
        w = np.linspace(0, 2 * np.pi, sides + 1) + (np.pi / sides if flat else 0)
        uv = []
        for i in range(len(p)):
            x = unit(x - d[i] * np.dot(x, d[i]))
            y = np.cross(d[i], x)
            o = np.outer(np.cos(w), x) + np.outer(np.sin(w), y)
            slope = 0.0
            if len(p) > 1:
                j, k = max(i - 1, 0), min(i + 1, len(p) - 1)
                slope = (r[j] - r[k]) / max(along[k] - along[j], 1e-6)
            rings.append(p[i] + o * r[i])
            normals.append(unit(o + d[i] * slope))
            uv.append(np.c_[w * r[i], np.full(sides + 1, along[i])])
        if flat:  # sides with edges
            for s in range(sides):
                q = np.array([[rings[i][s], rings[i][s + 1]] for i in range(len(p))]).reshape(-1, 3)
                n = unit(normals[0][s] + normals[0][s + 1])
                t = [[2 * i, 2 * i + 1, 2 * i + 3, 2 * i, 2 * i + 3, 2 * i + 2] for i in range(len(p) - 1)]
                self.put(q, n, t, colour, material, np.array([[uv[i][s], uv[i][s + 1]] for i in range(len(p))]), extra)
        else:
            t, m = [], sides + 1
            for i in range(len(p) - 1):
                for s in range(sides):
                    q = i * m + s
                    t.append([q, q + 1, q + m + 1, q, q + m + 1, q + m])
            self.put(np.vstack(rings), np.vstack(normals), t, colour, material, np.vstack(uv), extra)
        if caps:
            for i, s in ((0, -1), (-1, 1)):
                if r[i] < 1e-5:
                    continue
                q = np.vstack([p[i], rings[i][:-1]])
                t = [[0, 1 + k, 1 + (k + 1) % sides][::s] for k in range(sides)]
                self.put(q, d[i] * s, t, colour, material, (q - p[i])[:, [0, 2]], extra)

    def box(self, centre, size, colour, material, bevel=0.0, rot=None, extra=0.0, faces=None, skip=()):
        """size: whole edges. bevel: radius of the round edges. faces: other material for some sides, {'z+': (material, extra, colour)}"""
        h, b = np.asarray(size, float) / 2, min(bevel, min(size) * 0.499)
        r = np.eye(3) if rot is None else rot
        c = np.asarray(centre, float)
        names = ['x+', 'x-', 'y+', 'y-', 'z+', 'z-']
        corner = {}  # corner signs, face -> index in the list
        p, n, uv = [], [], []
        quads = []
        for f, name in enumerate(names):
            a, s = f // 2, 1 - 2 * (f % 2)
            i, j = [(1, 2), (2, 0), (0, 1)][a]
            around = [(-1, -1), (1, -1), (1, 1), (-1, 1)] if s > 0 else [(-1, -1), (-1, 1), (1, 1), (1, -1)]
            quad = []
            for si, sj in around:
                q = np.zeros(3)
                q[a], q[i], q[j] = s * h[a], si * (h[i] - b), sj * (h[j] - b)
                g = [0, 0, 0]
                g[a], g[i], g[j] = s, si, sj
                corner[tuple(g), a] = len(p)
                quad.append(len(p))
                p.append(q)
                nn = np.zeros(3)
                nn[a] = s
                n.append(nn)
                uv.append([si * h[i], sj * h[j]] if a != 0 else [-s * sj * h[j], si * h[i]])
            quads.append((name, quad))
        P, N, U = np.array(p) @ r.T + c, np.array(n) @ r.T, np.array(uv)
        rest = []
        for name, q in quads:
            if name in skip:
                continue
            t = [[q[0], q[1], q[2]], [q[0], q[2], q[3]]]
            if faces and name in faces:
                m, e, col = faces[name]
                idx = np.array(q)
                x = np.array([[0, 1], [1, 1], [1, 0], [0, 0]], float) if False else None
                self.put(P[idx], N[idx], [[0, 1, 2], [0, 2, 3]], col, m, self._face_uv(name, np.array(p)[idx], h), e)
            else:
                rest += t
        if b > 0:
            for a in range(3):  # edges along the axis a
                i, j = [(1, 2), (2, 0), (0, 1)][a]
                for si in (1, -1):
                    for sj in (1, -1):
                        g0, g1 = [0, 0, 0], [0, 0, 0]
                        g0[a], g1[a] = -1, 1
                        g0[i] = g1[i] = si
                        g0[j] = g1[j] = sj
                        q = [corner[tuple(g0), i], corner[tuple(g1), i], corner[tuple(g1), j], corner[tuple(g0), j]]
                        out = np.zeros(3)
                        out[i], out[j] = si, sj
                        A, B, C = (np.array(p)[k] for k in q[:3])
                        if np.dot(np.cross(B - A, C - A), out) < 0:
                            q = q[::-1]
                        rest += [[q[0], q[1], q[2]], [q[0], q[2], q[3]]]
            for sx in (1, -1):
                for sy in (1, -1):
                    for sz in (1, -1):
                        q = [corner[(sx, sy, sz), a] for a in range(3)]
                        A, B, C = (np.array(p)[k] for k in q)
                        if np.dot(np.cross(B - A, C - A), [sx, sy, sz]) < 0:
                            q = q[::-1]
                        rest.append(q)
        if rest:
            self.put(P, N, rest, colour, material, U, extra)

    @staticmethod
    def _face_uv(name, p, h):  # 0..1 over the side, right and down as seen from outside
        a, s = 'xyz'.index(name[0]), 1 if name[1] == '+' else -1
        if a == 2:
            u, v = p[:, 0] * s / (2 * h[0]) + 0.5, 0.5 - p[:, 1] / (2 * h[1])
        elif a == 0:
            u, v = -p[:, 2] * s / (2 * h[2]) + 0.5, 0.5 - p[:, 1] / (2 * h[1])
        else:
            u, v = p[:, 0] / (2 * h[0]) + 0.5, p[:, 2] * s / (2 * h[2]) + 0.5
        return np.c_[u, v]

    def lathe(self, profile, colour, material, sides=24, at=(0, 0, 0), rot=None, extra=0.0, sharp=35.0, sector=360.0, start=0.0):
        """profile: radius and height from the bottom to the top, turned around the y axis"""
        q = np.asarray(profile, float)
        r = np.eye(3) if rot is None else rot
        d = np.diff(q, axis=0)
        nn = unit(np.c_[d[:, 1], -d[:, 0]])  # outside of every piece
        w = np.radians(start + np.linspace(0, sector, sides + 1))
        along = np.concatenate([[0], np.cumsum(np.linalg.norm(d, axis=1))])
        for i in range(len(d)):
            ends = []
            for k, o in ((i, i - 1), (i + 1, i + 1)):
                n = nn[i]
                if 0 <= o < len(d) and np.dot(nn[i], nn[o]) > np.cos(np.radians(sharp)):
                    n = unit(nn[i] + nn[o])
                ends.append((q[k], n, along[k]))
            p, n2, uv = [], [], []
            for (pt, nr, s) in ends:
                p.append(np.c_[np.sin(w) * pt[0], np.full(len(w), pt[1]), np.cos(w) * pt[0]])
                n2.append(np.c_[np.sin(w) * nr[0], np.full(len(w), nr[1]), np.cos(w) * nr[0]])
                uv.append(np.c_[w * max(q[:, 0].max(), 1e-3), np.full(len(w), s)])
            m = len(w)
            t = []
            for s in range(m - 1):
                if q[i][0] > 1e-6:
                    t.append([s, s + 1, m + s + 1])
                if q[i + 1][0] > 1e-6:
                    t.append([s, m + s + 1, m + s])
            self.put(np.vstack(p) @ r.T + np.asarray(at, float), np.vstack(n2) @ r.T, t, colour, material, np.vstack(uv), extra)

    def loft(self, rings, colour, material, caps=True, extra=0.0, smooth=True):
        """rings with the same number of corners; caps: True: from their middle, 'strip': the second half of a ring runs back below the first"""
        R = np.asarray(rings, float)
        k, m = R.shape[:2]
        middle = R.mean(1)
        out = 0.0  # which way round are the rings?
        for i in range(k - 1):
            a, b, c, d = R[i], np.roll(R[i], -1, 0), np.roll(R[i + 1], -1, 0), R[i + 1]
            out += np.einsum('ij,ij->', np.cross(c - a, d - b), (a + c) / 2 - (middle[i] + middle[i + 1]) / 2)
        if out < 0:
            R = R[:, ::-1] if caps != 'strip' else np.roll(R[:, ::-1], 0, 1)
        n = np.zeros_like(R)
        for i in range(k - 1):
            for s in range(m):
                a, b, c, d = R[i, s], R[i, (s + 1) % m], R[i + 1, (s + 1) % m], R[i + 1, s]
                f = np.cross(c - a, d - b)
                for q in ((i, s), (i, (s + 1) % m), (i + 1, (s + 1) % m), (i + 1, s)):
                    n[q] += f
        t = []
        for i in range(k - 1):
            for s in range(m):
                a, b, c, d = i * m + s, i * m + (s + 1) % m, (i + 1) * m + (s + 1) % m, (i + 1) * m + s
                t += [[a, b, c], [a, c, d]]
        self.put(R.reshape(-1, 3), n.reshape(-1, 3), t, colour, material, R.reshape(-1, 3)[:, [0, 2]], extra)
        if caps == 'strip':
            for i, j in ((0, 1), (-1, -2)):
                q, look = R[i], middle[i] - middle[j]
                tt = [[a, a + 1, m - 2 - a, m - 1 - a] for a in range(m // 2 - 1)]
                tt = [t3 for w in tt for t3 in ([w[0], w[1], w[2]], [w[0], w[2], w[3]])]
                if np.dot(np.cross(q[tt[0][1]] - q[tt[0][0]], q[tt[0][2]] - q[tt[0][0]]), look) < 0:
                    tt = [t3[::-1] for t3 in tt]
                self.put(q, look, tt, colour, material, q[:, [0, 2]], extra)
        elif caps:
            for i, s in ((0, -1), (-1, 1)):
                c = R[i].mean(0)
                q = np.vstack([c, R[i]])
                tt = [[0, 1 + j, 1 + (j + 1) % m][::s] for j in range(m)]
                f = np.cross(R[i][1] - c, R[i][2] - c) * s
                self.put(q, f, tt, colour, material, q[:, [0, 2]], extra)

    def plate(self, outline, thickness, colour, face, back, edge, frame=None, uv=None):
        """A flat plate from its outline (counter-clockwise, seen from the front, which looks to +z).
        face, back, edge: (material, extra, colour); uv: function from the outline to picture coordinates"""
        o = np.asarray(outline, float)
        m = len(o)
        r, at = frame if frame else (np.eye(3), np.zeros(3))
        c = o.mean(0)
        flat = np.vstack([c, o])
        tri = [[0, 1 + j, 1 + (j + 1) % m] for j in range(m)]
        place = lambda q, z: np.c_[q, np.full(len(q), z)] @ r.T + at
        self.put(place(flat, thickness / 2), r @ [0, 0, 1], tri, face[2], face[0], uv(flat) if uv else flat, face[1])
        self.put(place(flat, -thickness / 2), r @ [0, 0, -1], [t[::-1] for t in tri], back[2], back[0], flat, back[1])
        for j in range(m):
            a, b = o[j], o[(j + 1) % m]
            q = np.vstack([place(np.array([a, b]), thickness / 2), place(np.array([b, a]), -thickness / 2)])
            d = b - a
            self.put(q, r @ [d[1], -d[0], 0], [[0, 2, 1], [0, 3, 2]], edge[2], edge[0], np.zeros((4, 2)), edge[1])


def rounded(w, h, r, steps=5):
    """Outline of a rectangle with round corners"""
    out = []
    for cx, cy, a in ((w / 2 - r, h / 2 - r, 0), (-w / 2 + r, h / 2 - r, 90), (-w / 2 + r, -h / 2 + r, 180), (w / 2 - r, -h / 2 + r, 270)):
        for k in range(steps + 1):
            t = np.radians(a + 90 * k / steps)
            out.append([cx + r * np.cos(t), cy + r * np.sin(t)])
    return np.array(out)


def polygon(points, r, steps=4):
    """Outline with round corners from a convex polygon, counter-clockwise"""
    q, out = np.asarray(points, float), []
    m = len(q)
    for i in range(m):
        a, b, c = q[i - 1], q[i], q[(i + 1) % m]
        d0, d1 = unit(a - b), unit(c - b)
        half = np.arccos(np.clip(np.dot(d0, d1), -1, 1)) / 2
        t = r / np.tan(half)
        o = b + unit(d0 + d1) * r / np.sin(half)
        s, e = b + d0 * t - o, b + d1 * t - o
        for k in range(steps + 1):
            f = unit(s * (1 - k / steps) + e * (k / steps))
            out.append(o + f * r)
    return np.array(out)


def disc(r, sides=32):
    t = np.arange(sides) * 2 * np.pi / sides
    return np.c_[np.cos(t), np.sin(t)] * r
