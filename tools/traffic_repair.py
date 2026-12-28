"""Mends the source models of the simple cars before build_traffic.py puts them together: stray triangles, a torn roof, number plates that were half inside
the body or missing, triangles nobody can ever see, and outlines with corners."""
import numba as nb
import numpy as np
from scipy.sparse import coo_matrix
from scipy.sparse.csgraph import connected_components

import raytrace


def pieces(p, t):
    """Number of the connected piece of every triangle; corners in the same place belong together"""
    b = np.unique(np.round(p * 5000).astype(np.int64), axis=0, return_inverse=True)[1].reshape(-1)
    w = b[t]
    n = b.max() + 1
    g = coo_matrix((np.ones(len(w) * 2), (np.r_[w[:, 0], w[:, 1]], np.r_[w[:, 1], w[:, 2]])), (n, n))
    return connected_components(g, False)[1][w[:, 0]]


def edges(p, t):
    e = p[t]
    return np.linalg.norm(e - np.roll(e, -1, 1), axis=2).max(1)


def compact(p, n, uv, t):
    used, back = np.unique(t, return_inverse=True)
    return p[used], n[used], uv[used], back.reshape(-1, 3)


def crumpled(p, t):
    """BMW 2 Series Gran Tourer: pieces of the old roof that hang in the cabin"""
    f, c, e = p[t], p[t].mean(1), edges(p, t)
    q = np.concatenate([f * 0.75 + np.roll(f, 1, 1) * 0.25, (f + np.roll(f, 1, 1)) / 2, f * 0.25 + np.roll(f, 1, 1) * 0.75, c[:, None]], 1)
    return (((np.abs(f[:, :, 0]) < 0.66) & (f[:, :, 1] > 0.6) & (f[:, :, 1] < 1.38) & (f[:, :, 2] > 0.0) & (f[:, :, 2] < 1.70)).any(1)
            | (e > 0.14) & ((np.abs(q[:, :, 0]) < 0.76) & (q[:, :, 1] > 0.6) & (q[:, :, 1] < 1.35) & (q[:, :, 2] > 0.0) & (q[:, :, 2] < 1.70)).any(1)
            | (np.abs(c[:, 0]) < 0.67) & (c[:, 1] > 0.55) & (c[:, 1] < 1.44) & (c[:, 2] > -0.75) & (c[:, 2] < 1.72) & ((c[:, 2] > -0.05) | (np.abs(c[:, 0]) < 0.45)))


def roof(p, n, uv, t):
    """BMW 2 Series Gran Tourer: the triangles of the roof join the wrong corners, the corners themselves are right. A new skin through them, from the
    chrome above the windows of one side to that of the other, and the lip above the rear window"""
    from scipy.interpolate import RBFInterpolator
    ramp = lambda a, b, x: (lambda k: k * k * (3 - 2 * k))(np.clip((x - a) / (b - a), 0, 1))
    used = np.unique(t)
    q, up = p[used], n[used, 1]
    q = q[(q[:, 1] > 1.27) & (up > 0.35) & (q[:, 2] > -0.35) & (q[:, 2] < 2.05) & (np.abs(q[:, 0]) < 0.74)] * 1.0
    q[:, 0] = np.abs(q[:, 0])
    q = np.unique(q.round(3), axis=0)

    def surface(q, soft):
        a = np.unique(np.r_[q, q * [-1, 1, 1]].round(3), axis=0)
        return RBFInterpolator(a[:, [0, 2]], a[:, 1], neighbors=60, smoothing=soft, kernel='thin_plate_spline', degree=1)
    cell, high = [tuple(c) for c in np.round(q[:, [0, 2]] / [0.035, 0.10]).astype(int)], {}
    for c, y in zip(cell, q[:, 1]):
        high[c] = max(high.get(c, 0), y)
    keep = np.array([y > high[c] - 0.02 for c, y in zip(cell, q[:, 1])])
    for soft in (1e-2, 1e-3, 3e-4, 3e-4):  # the outer skin only
        side = surface(q[keep], soft)
        d = q[:, 1] - side(q[:, [0, 2]])
        keep = (d > -0.004) & (d < 0.006)

    def terms(x, z):
        x2, z = x * x, z - 0.9
        return np.stack([a * z ** b for a in (np.ones_like(x), x2, x2 * x2) for b in range(6)], -1)
    k = keep & (q[:, 0] < 0.58)
    f = np.linalg.lstsq(terms(q[k, 0], q[k, 2]), q[k, 1], rcond=None)[0]

    def height(x, z):  # calm in the middle, close to the model at the sides
        x = np.abs(x)
        w = ramp(0.44, 0.57, x)
        return (terms(x, z) @ f) * (1 - w) + side(np.c_[x.ravel(), z.ravel()]).reshape(x.shape) * w
    along = [-0.16, -0.1, 0.3, 0.8, 1.2, 1.5, 1.6, 1.7, 1.8, 1.9, 1.97]
    wide = lambda z: np.interp(z, along, [0.676, 0.672, 0.653, 0.659, 0.668, 0.673, 0.682, 0.687, 0.652, 0.597, 0.570])
    chrome = lambda z: np.interp(z, along, [1.400, 1.413, 1.458, 1.458, 1.430, 1.392, 1.372, 1.350, 1.345, 1.340, 1.340])

    c, e = p[t].mean(1), edges(p, t)
    inside = (np.abs(c[:, 0]) < 0.80) & (e > 0.30) & (c[:, 2] > -0.75) & (c[:, 1] > 0.45)
    top = (np.abs(p[t][:, :, 0]).max(1) < 0.63) & (c[:, 1] > np.where(c[:, 2] < 1.8, 1.36, 1.40)) & (c[:, 2] > -0.12) & (c[:, 2] < 1.99)
    rail = (np.abs(c[:, 0]) < wide(c[:, 2]) + np.where(c[:, 2] < 1.25, 0.004, -0.030)) & (c[:, 1] > chrome(c[:, 2]) + 0.002) & (c[:, 2] > -0.10) & (c[:, 2] < 1.99)
    t = t[~(inside | top | rail | crumpled(p, t))]

    a, b = np.meshgrid(np.sin(np.linspace(-1, 1, 45) * np.pi / 2 * 0.94) / np.sin(np.pi / 2 * 0.94), np.linspace(0, 1, 57))
    x = a * 0.66
    for _ in range(6):
        front, back = -0.138 - 0.02 * np.abs(a) ** 3, 1.965 - 0.100 * (np.abs(x) / 0.6) ** 4
        z = front + b * (back - front)
        x = a * wide(z)
    y, h = height(x, z), 2e-3
    nn = np.stack([-(height(x + h, z) - height(x - h, z)) / (2 * h), np.ones_like(y), -(height(x, z + h) - height(x, z - h)) / (2 * h)], -1)
    s = np.stack([x, y, z], -1)
    # down to the chrome at both sides
    skirt = lambda c, d: np.stack([c[:, 0] + d * 0.001, np.minimum(chrome(c[:, 2]), c[:, 1] - 0.004), c[:, 2]], -1)[:, None]
    out = lambda g, d: (np.array([d * 0.8, 0.6, 0]) * np.ones((len(g), 1)))[:, None]
    s = np.concatenate([skirt(s[:, 0], -1), s, skirt(s[:, -1], 1)], 1)
    nn = np.concatenate([out(nn, -1), nn, out(nn, 1)], 1)
    grids = [(s, nn)]
    # the lip above the rear window: its edge and the side that looks down
    fade = 1 - ramp(0.50, 0.60, np.abs(s[-1][:, :1]))
    lip = np.stack([s[-1], s[-1] - fade * [0, 0.017, 0.004], s[-1] - fade * [0, 0.030, 0.062]], 0)
    grids += [(lip[:2], np.tile([0, 0.1, 0.99], (2, lip.shape[1], 1))), (lip[1:], np.tile([0, -0.93, 0.36], (2, lip.shape[1], 1)))]
    for g, m in grids:
        r, w = g.shape[:2]
        i = (np.arange(r - 1)[:, None] * w + np.arange(w - 1)).reshape(-1)
        tt = np.r_[np.c_[i, i + w, i + 1], np.c_[i + 1, i + w, i + w + 1]]
        g, m = g.reshape(-1, 3), m.reshape(-1, 3)
        v = np.cross(g[tt[:, 1]] - g[tt[:, 0]], g[tt[:, 2]] - g[tt[:, 0]])
        tt = np.where((np.einsum('ij,ij->i', v, m[tt[:, 0]]) < 0)[:, None], tt[:, ::-1], tt)
        t = np.r_[t, tt + len(p)]
        p, n, uv = np.r_[p, g], np.r_[n, m / np.linalg.norm(m, axis=1, keepdims=True)], np.r_[uv, np.zeros((len(g), 2))]
    return p, n, uv, t


def stray(car, group, name, p, n, uv, t):
    """Triangles that do not belong to the car"""
    c, e = p[t].mean(1), edges(p, t)
    s = np.ptp(p[t], axis=1)
    bad = np.zeros(len(t), bool)
    if car == 'ccc' and name.startswith('tx_MI_Interior'):
        bad = e > 0.80
    if car == 'gran' and name in ('paint', 'black') and group != 'hood':  # corners of the wrong side joined across the cabin
        q = p[t]
        q = np.concatenate([q * 0.75 + np.roll(q, 1, 1) * 0.25, (q + np.roll(q, 1, 1)) / 2, q * 0.25 + np.roll(q, 1, 1) * 0.75, c[:, None]], 1)
        bad = (e > 0.30) & ((np.abs(q[:, :, 0]) < 0.70) & (q[:, :, 1] > 0.55) & (q[:, :, 2] > -0.70) & (q[:, :, 2] < 1.70)).any(1)
        if name == 'paint':  # splinters in the windows beside the pillars
            bad |= (np.abs(c[:, 0]) > 0.60) & (p[t][:, :, 1].max(1) > 1.09) & (c[:, 1] > 1.03) & (c[:, 1] < 1.40) & (c[:, 2] > 0.03) & (c[:, 2] < 0.45)
            bad |= (np.abs(c[:, 0]) > 0.60) & (c[:, 1] > 0.92) & (c[:, 1] < 1.10) & (c[:, 2] > 0.04) & (c[:, 2] < 0.14) & (s[:, 2] < 0.03) & (s[:, 1] > 0.06) & (s[:, 0] > 0.05)
        if name == 'paint' and group != 'body':  # crumpled pieces of the old roof, those of the body: roof()
            bad |= crumpled(p, t)
    if car == 'mini21' and group == 'body':  # the cover of the boot was hung over the front seats
        bad = (s[:, 1] < 0.09) & (e > 0.45) & (c[:, 1] > 0.80) & (c[:, 1] < 1.02) & (c[:, 2] > -0.5) & (c[:, 2] < 1.0) & (np.abs(c[:, 0]) < 0.75)
    if car == 'mini21' and group == 'body':
        bad |= (e > 0.90) & (np.abs(c[:, 0]) < 0.55) & (c[:, 1] > 0.4) & (c[:, 1] < 1.0) & (c[:, 2] > -0.7) & (c[:, 2] < 0.2)
    return ~bad


@nb.njit(parallel=True, fastmath=True)
def _seen(box, link, tri, clear, place, normal, eyes, dirs, enough=1):
    n = len(place)
    out = np.zeros(n, np.uint8)
    for i in nb.prange(n):
        o, d = np.empty(3, np.float32), np.empty(3, np.float32)
        for side in (1.0, -1.0):
            count = 0
            for k in range(3):
                o[k] = place[i, k] + normal[i, k] * side * 0.0006
            for j in range(len(dirs) + len(eyes)):
                limit = 1e6
                if j < len(dirs):
                    f = dirs[j, 0] * normal[i, 0] + dirs[j, 1] * normal[i, 1] + dirs[j, 2] * normal[i, 2]
                    s = 1.0 if f * side > 0 else -1.0
                    for k in range(3):
                        d[k] = dirs[j, k] * s
                else:
                    e = eyes[j - len(dirs)]
                    for k in range(3):
                        d[k] = e[k] - o[k]
                    limit = np.sqrt(d[0] ** 2 + d[1] ** 2 + d[2] ** 2)
                    for k in range(3):
                        d[k] /= limit
                    if (d[0] * normal[i, 0] + d[1] * normal[i, 1] + d[2] * normal[i, 2]) * side <= 0:
                        continue
                if raytrace.through(box, link, tri, clear, o, d, limit) > 0.02:
                    count += 1
                    if count >= enough:
                        out[i] = 1
                        break
            if out[i]:
                break
    return out


def seen(P, T, clear, eyes):
    """Which triangles can be seen from outside, through the windows or from the seats"""
    tri = P[T].astype(np.float32)
    box, link, order = raytrace.build_bvh(tri)
    n = np.cross(tri[:, 1] - tri[:, 0], tri[:, 2] - tri[:, 0])
    n /= np.maximum(np.linalg.norm(n, axis=1, keepdims=True), 1e-12)
    k = np.arange(64) + 0.5
    y, a = 1 - k / 32, k * 2.399963
    dirs = np.c_[np.sqrt(1 - y * y) * np.cos(a), y, np.sqrt(1 - y * y) * np.sin(a)].astype(np.float32)
    out = np.zeros(len(T), bool)
    area = np.linalg.norm(np.cross(tri[:, 1] - tri[:, 0], tri[:, 2] - tri[:, 0]), axis=1)
    many = [(1 / 3, 1 / 3, 1 / 3), (0.8, 0.1, 0.1), (0.1, 0.8, 0.1), (0.1, 0.1, 0.8)]
    large = [(0.45, 0.45, 0.1), (0.1, 0.45, 0.45), (0.45, 0.1, 0.45), (0.94, 0.03, 0.03), (0.03, 0.94, 0.03), (0.03, 0.03, 0.94)]
    for j, w in enumerate(many + large):
        left = np.nonzero(~out & ((j < 4) | (area > 0.004)))[0]
        if len(left):
            place = np.einsum('j,ijk->ik', np.array(w, np.float32), tri[left])
            out[left] |= _seen(box, link, tri[order], clear[order], place.astype(np.float32), n[left], np.asarray(eyes, np.float32), dirs) > 0
    return out


def outside(P, T, which):
    """Which of these triangles are seen from outside, the windows closed"""
    tri = P[T].astype(np.float32)
    box, link, order = raytrace.build_bvh(tri)
    q = tri[which]
    n = np.cross(q[:, 1] - q[:, 0], q[:, 2] - q[:, 0])
    n /= np.maximum(np.linalg.norm(n, axis=1, keepdims=True), 1e-12)
    k = np.arange(96) + 0.5
    y, a = 1 - k / 48, k * 2.399963
    dirs = np.c_[np.sqrt(1 - y * y) * np.cos(a), y, np.sqrt(1 - y * y) * np.sin(a)].astype(np.float32)
    out = np.zeros(len(q), bool)
    for w in [(1 / 3, 1 / 3, 1 / 3), (0.8, 0.1, 0.1), (0.1, 0.8, 0.1), (0.1, 0.1, 0.8), (0.45, 0.45, 0.1), (0.1, 0.45, 0.45), (0.45, 0.1, 0.45)]:
        left = np.nonzero(~out)[0]
        if len(left):
            place = np.einsum('j,ijk->ik', np.array(w, np.float32), q[left])
            out[left] |= _seen(box, link, tri[order], np.zeros(len(tri), np.float32), place.astype(np.float32), n[left], np.zeros((0, 3), np.float32), dirs, 7) > 0
    return out


def calm(p, n, t, radius=0.11, rounds=4):
    """Dents in the directions of the surface go, edges stay: what is mirrored in the paint runs smoothly"""
    from scipy.spatial import cKDTree
    near = cKDTree(p).query(p, 40, distance_upper_bound=radius)[1]
    ok = near < len(p)
    near = np.where(ok, near, 0)
    for _ in range(rounds):
        q = n[near]
        w = ok * np.clip(np.einsum('ijk,ik->ij', q, n) - 0.80, 0, 1)
        n = np.einsum('ij,ijk->ik', w, q)
        n /= np.maximum(np.linalg.norm(n, axis=1, keepdims=True), 1e-9)
    return n


def rounder(p, n, uv, t, longest=0.10, passes=3, most=0.012):
    """Splits long edges; the new corners lie on the curve that the directions of the surface describe, so that outlines lose their corners"""
    for _ in range(passes):
        weld = np.unique(np.round(p * 20000).astype(np.int64), axis=0, return_inverse=True)[1].reshape(-1)
        e = np.stack([t, np.roll(t, -1, 1)], -1).reshape(-1, 2)  # corner numbers; edge k of a triangle: k, k + 1
        w = np.sort(weld[e], axis=1)
        key, back, count = np.unique(w, axis=0, return_inverse=True, return_counts=True)
        back = back.reshape(-1)
        a, b = p[e[:, 0]], p[e[:, 1]]
        na, nb_ = n[e[:, 0]], n[e[:, 1]]
        long_ = np.linalg.norm(a - b, axis=1) > longest
        split = np.zeros(len(key), bool)
        split[back[long_]] = True
        if not split.any():
            break
        push = -(np.einsum('ij,ij->i', b - a, na)[:, None] * na + np.einsum('ij,ij->i', a - b, nb_)[:, None] * nb_) / 8
        push[np.einsum('ij,ij->i', na, nb_) < 0.75] = 0
        size = np.linalg.norm(push, axis=1, keepdims=True)
        push *= np.minimum(1, most / np.maximum(size, 1e-9))
        move = np.zeros((len(key), 3))
        np.add.at(move, back, push)
        move /= count[:, None]
        move[count < 2] = 0  # the edge of a sheet stays where the next part begins
        # one new corner for every pair of old corners that is split
        s = split[back]
        pair, own = np.unique(np.sort(e[s], axis=1), axis=0, return_inverse=True)
        of = np.zeros(len(pair), np.int64)
        of[own.reshape(-1)] = back[s]
        new = np.full(len(e), -1, np.int64)
        new[s] = own.reshape(-1) + len(p)
        i, j = pair.T
        q = (p[i] + p[j]) / 2 + move[of]
        m = n[i] + n[j]
        m /= np.maximum(np.linalg.norm(m, axis=1, keepdims=True), 1e-9)
        p, n, uv = np.r_[p, q], np.r_[n, m], np.r_[uv, (uv[i] + uv[j]) / 2]
        new = new.reshape(-1, 3)
        out = []
        for k in range(8):
            r = np.nonzero(((new >= 0) @ [1, 2, 4]) == k)[0]
            if not len(r):
                continue
            c, d = t[r], new[r]
            if k == 0:
                out.append(c)
            elif k == 7:
                out += [np.c_[c[:, 0], d[:, 0], d[:, 2]], np.c_[d[:, 0], c[:, 1], d[:, 1]], np.c_[d[:, 2], d[:, 1], c[:, 2]], d]
            elif k in (1, 2, 4):
                f = {1: 0, 2: 1, 4: 2}[k]
                x, y, z, q_ = c[:, f], c[:, (f + 1) % 3], c[:, (f + 2) % 3], d[:, f]
                out += [np.c_[x, q_, z], np.c_[q_, y, z]]
            else:
                f = {3: 1, 6: 2, 5: 0}[k]  # the corner between the two split edges
                y, z, x = c[:, f], c[:, (f + 1) % 3], c[:, (f + 2) % 3]
                q1, q0 = d[:, f], d[:, (f + 2) % 3]  # y-z, x-y
                short = np.linalg.norm(p[q0] - p[z], axis=1) < np.linalg.norm(p[x] - p[q1], axis=1)
                out += [np.c_[q0, y, q1], np.where(short[:, None], np.c_[x, q0, z], np.c_[x, q0, q1]), np.where(short[:, None], np.c_[q0, q1, z], np.c_[x, q1, z])]
        t = np.vstack(out)
    return p, n, uv, t


def rear_lamps(parts, x0, x1, y0, y1):
    """Lamps that follow the body: a net of points is thrown on it from behind"""
    P, T, at = [], [], 0
    for g, m, p, n, uv, t in parts:
        if m in ('paint', 'black') and g in ('body', 'trunk'):
            P.append(p), T.append(t + at)
            at += len(p)
    tri = np.vstack(P)[np.vstack(T)].astype(np.float32)
    box, link, order = raytrace.build_bvh(tri)
    out = []
    for s in (-1, 1):
        a, b = np.meshgrid(np.linspace(0, 1, 25), np.linspace(-1, 1, 11), indexing='ij')
        x = x0 + (x1 - x0) * a
        half = (y1 - y0) / 2 * (0.62 + 0.38 * np.sin(np.pi * np.clip(a * 0.9 + 0.12, 0, 1))) * np.clip(np.minimum(a, 1 - a) / 0.05, 0.35, 1) ** 0.5
        y = (y0 + y1) / 2 + b * half
        d = np.array([[raytrace.nearest(box, link, tri[order], np.array([s * i, j, 6], np.float32), np.array([0, 0, -1], np.float32))[0] for i, j in zip(p, q)] for p, q in zip(x, y)])
        z = 6 - np.where(d < 9, d, np.nan)
        z = np.where(np.isfinite(z), z, np.nanmin(z))
        q = np.stack([s * x, y, z], -1)
        n = np.cross(np.gradient(q, axis=0), np.gradient(q, axis=1))
        n *= np.sign(n[..., 2:].sum())
        n /= np.maximum(np.linalg.norm(n, axis=2, keepdims=True), 1e-9)
        edge = np.minimum(np.minimum(a, 1 - a) * 12, (1 - np.abs(b)) * 5)
        q = q + n * (0.0045 * np.clip(edge, 0, 1) - 0.002)[..., None]
        i = (np.arange(24)[:, None] * 11 + np.arange(10)).reshape(-1)
        t = np.r_[np.c_[i, i + 11, i + 12], np.c_[i, i + 12, i + 1]]
        p = q.reshape(-1, 3)
        if np.cross(p[t[0, 1]] - p[t[0, 0]], p[t[0, 2]] - p[t[0, 0]])[2] < 0:
            t = t[:, ::-1]
        out.append(('lamp_r_' + ('l' if s < 0 else 'r'), 'led_r', p, n.reshape(-1, 3), np.zeros((len(p), 2)), t))
    return out


# height of the plates where the model has none or in the wrong place: front, rear
PLATE = {'niro': (0.435, 0.515), 'tesla': (0.415, None), 'wrangler': (None, 0.545), 'beetle': (0.50, None)}


def plate(car, parts, front):
    """A plate of 52 x 11.2 cm in its holder, resting on what is behind it: place, slope and light are right for every car"""
    old = [p[(p[:, 2] < 0) == front] for g, m, p, *_ in parts if m == 'plate']
    old = [p for p in old if len(p)]
    y, middle_x = PLATE.get(car, (None, None))[0 if front else 1], 0.0
    if old:
        q = np.vstack(old)
        middle_x = (q[:, 0].min() + q[:, 0].max()) / 2 if car == 'patrol' and not front else 0.0
    if y is None:
        q = np.vstack(old)
        y = (q[:, 1].min() + q[:, 1].max()) / 2
    P, T, at = [], [], 0
    for g, m, p, n, uv, t in parts:
        if m != 'plate' and not g.startswith(('wheel', 'cal', 'steer', 'door', 'rdoor', 'mirror')):
            P.append(p), T.append(t + at)
            at += len(p)
    P, T = np.vstack(P), np.vstack(T)
    tri = P[T]
    tri = tri[(np.abs(tri[:, :, 0]).min(1) < 0.9) & (tri[:, :, 1].min(1) < y + 0.3) & (tri[:, :, 1].max(1) > y - 0.3)].astype(np.float32)
    box, link, order = raytrace.build_bvh(tri)
    s = 1 if front else -1
    best = np.zeros((9, 25))
    ys, xs = np.linspace(-0.062, 0.062, 9), np.linspace(-0.27, 0.27, 25) + middle_x
    for i, b in enumerate(ys):
        for j, x in enumerate(xs):
            d = raytrace.nearest(box, link, tri[order], np.array([x, y + b, -6 * s], np.float32), np.array([0, 0, s], np.float32))[0]
            best[i, j] = d if d < 100 else 9  # small: far out
    row = best.min(1)
    row = np.where(row > row.min() + 0.10, np.nan, row)
    slopes, found = np.linspace(-0.45, 0.45, 91), None
    for k in slopes:  # the plane that rests on the body with the least air behind it
        a = np.nanmin(row - k * ys)
        air = np.nanmean(row - k * ys - a) + 0.02 * abs(k)
        if found is None or air < found[0]:
            found = air, a, k
    _, a, k = found
    z = -6 * s + a * s
    if car == 'wrangler' and not front:  # on the bumper of traffic_cabin.py
        z, k = max(p[:, 2].max() for g, m, p, *_ in parts if m == 'paint') + .088, 0
    up = np.array([0, 1.0, k * s])
    up /= np.linalg.norm(up)
    right = np.array([-1.0, 0, 0]) if front else np.array([1.0, 0, 0])  # as seen from outside
    out = np.cross(right, up)
    middle = np.array([middle_x, y, z])

    def slab(w, h, r, lift, thick):
        q = np.array([[cx * (w / 2 - r) + r * np.cos(v), cy * (h / 2 - r) + r * np.sin(v)] for cx, cy, v0 in ((1, 1, 0), (-1, 1, 90), (-1, -1, 180), (1, -1, 270)) for v in np.radians(v0 + np.linspace(0, 90, 5))])
        m = len(q)
        face = middle + out * (lift + thick) + q[:, :1] * right + q[:, 1:] * up
        back = face - out * thick
        side = q / np.linalg.norm(q, axis=1, keepdims=True)
        side = side[:, :1] * right + side[:, 1:] * up
        p = np.r_[face, face, back]
        n = np.r_[np.tile(out, (m, 1)), side, side]
        uv = np.c_[q[:, 0] / w + 0.5, 0.5 - q[:, 1] / h]
        i = np.arange(m)
        j = (i + 1) % m
        t = np.r_[np.c_[np.zeros(m - 2, int), i[1:-1], i[2:]], np.c_[m + i, 2 * m + i, 2 * m + j], np.c_[m + i, 2 * m + j, m + j]]
        return p, n, np.r_[uv, uv, uv], t
    return [('body', 'black') + slab(0.536, 0.128, 0.008, -0.022, 0.026), ('body', 'plate') + slab(0.520, 0.112, 0.006, 0.004, 0.0022)]


# the plain cabins: parts of the source that make way for those of traffic_cabin.py (corner with the smallest and the largest numbers of each part)
OLD_CABIN = {
    'c3': [(-.73, .27, -1.62, .74, 1.01, 1.6), (.13, .37, -.41, .59, 1.24, .25), (-.58, .37, -.41, -.12, 1.24, .25), (-.69, .36, .73, .71, 1.03, 1.35), (.59, .25, -1.66, .71, 1.03, 1.55), (-.71, .25, -1.66, -.58, 1.03, 1.55)],
    'micra': [(-.8, .3, -1.71, .8, 1.1, 1.5), (.11, .32, -.38, .62, 1.28, .27), (-.58, .32, -.38, -.14, 1.28, .23), (-.79, .29, -1.78, .8, .29, 1.67), (-.63, .35, .7, .65, 1.04, 1.18), (-.69, .29, -.77, -.65, 1.05, 1.13), (.65, .29, -.77, .69, 1.05, 1.13)],
    'leon': [(-.66, .27, -1.94, .63, 1.02, 1.79)],
    'a2': [(-.72, .30, -1.64, .73, 1.05, 1.62), (.65, .22, -1.42, .69, 1.05, 1.47), (-.69, .22, -1.42, -.65, 1.05, 1.47)],
    'gran': [(-.91, .24, -2.05, .89, 1.16, 2.07), (.19, .27, -.39, .8, 1.34, .37), (-.77, .27, -.39, -.16, 1.34, .37), (-.76, .26, 1.01, .79, 1.09, 1.6), (-.92, .3, -1.41, -.74, 1.09, 2.), (.75, .3, -1.41, .92, 1.09, 2.)],
    'minis': [(-.91, .31, -1.83, .91, 1.05, 1.59), (.17, .35, -.08, .64, 1.3, .51), (-.62, .35, -.09, -.15, 1.3, .51), (-.58, .37, .7, .62, 1.05, 1.33), (-.73, .42, -1.4, -.69, 1.04, 1.41), (.69, .42, -1.4, .73, 1.04, 1.41),
              (-.92, .32, .87, -.57, .97, 1.37), (.57, .32, .87, .92, .97, 1.37)],
    'tt': [(-.89, .22, -1.88, .87, .94, 1.74), (.64, .24, -1.01, .88, .93, 1.27), (-.88, .24, -1.01, -.64, .93, 1.27)],
    'beetle': [(-.65, .25, -1.89, .64, .94, 1.84), (-.65, .18, -1.79, -.59, .93, .7), (.59, .18, -1.79, .65, .93, .7), (.53, .18, .66, .66, .93, 1.36), (-.66, .18, .66, -.53, .93, 1.36)],
    'patrol': [(-.85, .38, -.9, .87, 1.26, 2.16), (-.85, .42, -1.25, -.76, 1.25, 2.04), (.76, .42, -1.25, .85, 1.25, 2.04)],
    'wrangler': [(-.85, .44, -1.49, .85, 1.17, 1.89), (-.7, .57, -.34, .7, 1.23, .67), (.08, .58, .03, .6, 1.53, .73), (-.6, .58, .03, -.07, 1.53, .73), (-.49, .9, 1.19, .5, 1.33, 1.42), (-.51, 1.03, -.23, -.16, 1.37, .09)],
    'etron': [(-.93, .45, -1.18, .95, 1.2, 2.27), (.68, .41, -1.23, .9, 1.19, 1.84), (-.9, .41, -1.23, -.72, 1.19, 1.84)]}


OLD_WHEEL = {'c3': (-.361, .976, -.538), 'micra': (-.361, .993, -.629), 'leon': (-.331, .944, -.793), 'minis': (-.455, 1.023, -.491), 'tt': (-.411, .886, -0.568)}


def without_cabin(car, parts, seats=None, cloth=None):
    """seats: modelled seats, pieces with more triangles than this, stay and get the material cloth"""
    left, out = [np.array(b) * ([0.935, 1, 1] * 2 if car == 'gran' else 1) for b in OLD_CABIN[car]], []
    for g, m, p, n, uv, t in parts:
        if g == 'steer':
            continue
        if g != 'steer' and (left or car in OLD_WHEEL) and not g.startswith('wheel') and m not in ('paint', 'glass'):
            k = pieces(p, t)
            keep = np.ones(len(t), bool)
            cushion = np.zeros(len(t), bool)
            for i in np.unique(k):
                q = p[t[k == i]].reshape(-1, 3)
                box = np.r_[q.min(0), q.max(0)]
                if car in OLD_WHEEL and np.abs((box[:3] + box[3:]) / 2 - OLD_WHEEL[car]).max() < 0.012:
                    keep[k == i] = False
                    continue
                for j, b in enumerate(left):
                    if np.abs(box - b).max() < 0.012:
                        keep[k == i] = False
                        del left[j]
                        break
                else:
                    if seats and (k == i).sum() > seats and box[0] > -.9 and box[2] > -.6 and box[4] > .85 and box[5] < 2.0:
                        cushion |= k == i
            if cushion.any():
                out.append((g, cloth) + compact(p, n, uv, t[cushion]))
            t = t[keep & ~cushion]
        if len(t):
            out.append((g, m) + compact(p, n, uv, t))
    if left:
        print(car, 'NOT FOUND', left)
    return out


def mend(car, parts, fine):
    """The parts of one model, mended"""
    out = []
    for g, m, p, n, uv, t in parts:
        if not len(t):
            continue
        if car == 'gran' and g == 'body' and m == 'paint':
            p, n, uv, t = roof(p, n, uv, t)
        if car == 'gran' and m == 'paint':
            n = calm(p, n, t)
            for side in (-1, 1):  # the doors: one calm curve instead of the dents of the model
                k = (p[:, 0] * side > 0.80) & (n[:, 0] * side > 0.72) & (p[:, 1] > 0.38) & (p[:, 1] < 1.02) & (p[:, 2] > -0.95) & (p[:, 2] < 1.05)
                if k.sum() > 60:
                    y, z = p[k, 1] - 0.7, p[k, 2]
                    f = lambda y, z: np.stack([y ** a * z ** b for a in range(4) for b in range(5) if a + b < 6], 1)
                    w = np.linalg.lstsq(f(y, z), p[k, 0] * side, rcond=None)[0]
                    e = 1e-3
                    q = np.c_[np.full(k.sum(), side), -(f(y + e, z) - f(y, z)) @ w / e, -(f(y, z + e) - f(y, z)) @ w / e]
                    q /= np.linalg.norm(q, axis=1, keepdims=True)
                    edge = np.clip(np.minimum(np.minimum(p[k, 1] - 0.38, 1.02 - p[k, 1]), np.minimum(p[k, 2] + 0.95, 1.05 - p[k, 2])) / 0.08, 0, 1)[:, None] * 0.85
                    n[k] = q * edge + n[k] * (1 - edge)
                    n[k] /= np.linalg.norm(n[k], axis=1, keepdims=True)
        if car == 'minis' and g == 'glass_f':  # splinters: the same corners joined again
            from scipy.spatial import Delaunay
            p, k = np.unique(np.round(p, 4), axis=0, return_index=True)
            n, uv = n[k], uv[k]
            a = p[:, 1:] - p[:, 1:].mean(0)
            t = Delaunay(np.c_[p[:, 0], a @ np.linalg.svd(a, full_matrices=False)[2][0]]).simplices.astype(np.int64)
            t = np.where((np.einsum('ij,ij->i', np.cross(p[t[:, 1]] - p[t[:, 0]], p[t[:, 2]] - p[t[:, 0]]), n[t[:, 0]]) < 0)[:, None], t[:, ::-1], t)
        t = t[stray(car, g, m, p, n, uv, t)]
        if len(t):
            p, n, uv, t = compact(p, n, uv, t)
            if car == 'gran' and not g.startswith('wheel'):
                p = p * [0.935, 1, 1]
                n = n / [0.935, 1, 1]
                n /= np.maximum(np.linalg.norm(n, axis=1, keepdims=True), 1e-9)
            out.append((g, m, p, n, uv, t))
    if car == 'tt' and not fine:  # its rear lamps were only a line in the paint; for the finest model see lined() in build_traffic.py
        out += rear_lamps(out, 0.46, 0.80, 0.665, 0.785)
    if car == 'mini21':  # bright red corners of the picture showed on the panel beside the seats
        fixed = []
        for g, m, p, n, uv, t in out:
            if m.startswith('tx_') and g.startswith('door'):
                c = p[t].mean(1)
                k = (np.abs(c[:, 0]) > 0.60) & (np.abs(c[:, 0]) < 0.715) & (c[:, 1] > 0.52) & (c[:, 1] < 0.68) & (c[:, 2] > -0.20) & (c[:, 2] < 0.56)
                if k.any():
                    fixed.append((g, 'c:26272a:62:0') + compact(p, n, uv, t[k]))
                t = t[~k]
            fixed.append((g, m) + compact(p, n, uv, t))
        out = fixed
    if car == 'niro':  # the inner side of doors and posts took its picture from the wrong place
        fixed = []
        for g, m, p, n, uv, t in out:
            if m == 'tx_MI_KiaNiro_Details01' and not g.startswith(('trunk', 'wheel', 'mirror')):
                c, d = p[t].mean(1), n[t].mean(1)
                toward = -np.sign(c[:, 0]) * d[:, 0] * 0.9 - d[:, 1] * (c[:, 1] - 1.1) * 2
                k = (toward > 0.15) & (c[:, 1] > 0.30) & (c[:, 2] > -1.10) & (c[:, 2] < 1.75) & (np.abs(c[:, 0]) < 0.84) & ((np.abs(c[:, 0]) > 0.45) | (c[:, 1] > 1.40))
                post = c[:, 1] > 1.06
                for q, name in ((k & post, 'c:77777a:80:0'), (k & ~post, 'c:26272a:62:0')):
                    if q.any():
                        fixed.append((g, name) + compact(p, n, uv, t[q]))
                t = t[~k]
            if len(t):
                fixed.append((g, m) + compact(p, n, uv, t))
        out = fixed
    new = plate(car, out, True) + plate(car, out, False)
    return [x for x in out if x[1] != 'plate'] + new
