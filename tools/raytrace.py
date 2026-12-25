"""Small ray tracer for baking light into models (numba)."""
import numba as nb
import numpy as np


@nb.njit(cache=True)
def build_bvh(tri, leaf=4):
    n = len(tri)
    lo = np.empty((n, 3), np.float32)
    hi = np.empty((n, 3), np.float32)
    mid = np.empty((n, 3), np.float32)
    for i in range(n):
        for k in range(3):
            a, b, c = tri[i, 0, k], tri[i, 1, k], tri[i, 2, k]
            lo[i, k], hi[i, k] = min(a, b, c), max(a, b, c)
            mid[i, k] = (lo[i, k] + hi[i, k]) * 0.5
    order = np.arange(n)
    box = np.empty((2 * n + 2, 6), np.float32)
    link = np.empty((2 * n + 2, 2), np.int32)  # leaf: -(count), first; else: left child, right child
    stack = [(0, 0, n)]
    count = 1
    while stack:
        node, a, b = stack.pop()
        for k in range(3):
            l, h = 1e30, -1e30
            for i in range(a, b):
                l, h = min(l, lo[order[i], k]), max(h, hi[order[i], k])
            box[node, k], box[node, 3 + k] = l, h
        if b - a <= leaf:
            link[node, 0], link[node, 1] = -(b - a), a
            continue
        # best split of 12 per axis by surface area
        best, axis, place = 1e30, -1, 0.0
        for k in range(3):
            cl, ch = 1e30, -1e30
            for i in range(a, b):
                v = mid[order[i], k]
                cl, ch = min(cl, v), max(ch, v)
            if ch - cl < 1e-7:
                continue
            bins = 12
            cnt = np.zeros(bins, np.int64)
            bl = np.full((bins, 3), 1e30, np.float32)
            bh = np.full((bins, 3), -1e30, np.float32)
            for i in range(a, b):
                q = order[i]
                s = min(int((mid[q, k] - cl) / (ch - cl) * bins), bins - 1)
                cnt[s] += 1
                for m in range(3):
                    bl[s, m], bh[s, m] = min(bl[s, m], lo[q, m]), max(bh[s, m], hi[q, m])
            for s in range(1, bins):
                cost = 0.0
                for side in range(2):
                    l0 = np.full(3, 1e30, np.float32)
                    h0 = np.full(3, -1e30, np.float32)
                    c = 0
                    r = range(0, s) if side == 0 else range(s, bins)
                    for j in r:
                        if cnt[j] == 0:
                            continue
                        c += cnt[j]
                        for m in range(3):
                            l0[m], h0[m] = min(l0[m], bl[j, m]), max(h0[m], bh[j, m])
                    if c:
                        d = h0 - l0
                        cost += c * (d[0] * d[1] + d[1] * d[2] + d[2] * d[0])
                    else:
                        cost = 1e30
                if cost < best:
                    best, axis, place = cost, k, cl + (ch - cl) * s / bins
        m = a
        if axis >= 0:
            i, j = a, b - 1
            while i <= j:
                if mid[order[i], axis] < place:
                    i += 1
                else:
                    order[i], order[j] = order[j], order[i]
                    j -= 1
            m = i
        if m <= a or m >= b:
            m = (a + b) // 2
        link[node, 0], link[node, 1] = count, count + 1
        stack.append((count, a, m))
        stack.append((count + 1, m, b))
        count += 2
    return box[:count], link[:count], order


@nb.njit(fastmath=True, inline='always')
def _hit(t, ox, oy, oz, dx, dy, dz):
    e1x, e1y, e1z = t[1, 0] - t[0, 0], t[1, 1] - t[0, 1], t[1, 2] - t[0, 2]
    e2x, e2y, e2z = t[2, 0] - t[0, 0], t[2, 1] - t[0, 1], t[2, 2] - t[0, 2]
    px, py, pz = dy * e2z - dz * e2y, dz * e2x - dx * e2z, dx * e2y - dy * e2x
    det = e1x * px + e1y * py + e1z * pz
    if abs(det) < 1e-14:
        return -1.0
    inv = 1.0 / det
    sx, sy, sz = ox - t[0, 0], oy - t[0, 1], oz - t[0, 2]
    u = (sx * px + sy * py + sz * pz) * inv
    if u < -1e-6 or u > 1.000001:
        return -1.0
    qx, qy, qz = sy * e1z - sz * e1y, sz * e1x - sx * e1z, sx * e1y - sy * e1x
    v = (dx * qx + dy * qy + dz * qz) * inv
    if v < -1e-6 or u + v > 1.000001:
        return -1.0
    return (e2x * qx + e2y * qy + e2z * qz) * inv


@nb.njit(fastmath=True)
def through(box, link, tri, clear, o, d, limit):
    """Share of the light that comes along a ray: 0 behind something solid. clear: transparency of every triangle."""
    left = 1.0
    ix, iy, iz = 1.0 / (d[0] if abs(d[0]) > 1e-9 else 1e-9), 1.0 / (d[1] if abs(d[1]) > 1e-9 else 1e-9), 1.0 / (d[2] if abs(d[2]) > 1e-9 else 1e-9)
    stack = np.empty(64, np.int32)
    stack[0] = 0
    sp = 1
    while sp:
        sp -= 1
        n = stack[sp]
        a, b = (box[n, 0] - o[0]) * ix, (box[n, 3] - o[0]) * ix
        t0, t1 = min(a, b), max(a, b)
        a, b = (box[n, 1] - o[1]) * iy, (box[n, 4] - o[1]) * iy
        t0, t1 = max(t0, min(a, b)), min(t1, max(a, b))
        a, b = (box[n, 2] - o[2]) * iz, (box[n, 5] - o[2]) * iz
        t0, t1 = max(t0, min(a, b)), min(t1, max(a, b))
        if t1 < max(t0, 0.0) or t0 > limit:
            continue
        l = link[n, 0]
        if l < 0:
            for i in range(link[n, 1], link[n, 1] - l):
                t = _hit(tri[i], o[0], o[1], o[2], d[0], d[1], d[2])
                if 1e-5 < t < limit:
                    left *= clear[i]
                    if left < 0.02:
                        return 0.0
        else:
            stack[sp] = l
            stack[sp + 1] = link[n, 1]
            sp += 2
    return left


@nb.njit(fastmath=True)
def nearest(box, link, tri, o, d):
    best, which = 1e30, -1
    ix, iy, iz = 1.0 / (d[0] if abs(d[0]) > 1e-9 else 1e-9), 1.0 / (d[1] if abs(d[1]) > 1e-9 else 1e-9), 1.0 / (d[2] if abs(d[2]) > 1e-9 else 1e-9)
    stack = np.empty(64, np.int32)
    stack[0] = 0
    sp = 1
    while sp:
        sp -= 1
        n = stack[sp]
        a, b = (box[n, 0] - o[0]) * ix, (box[n, 3] - o[0]) * ix
        t0, t1 = min(a, b), max(a, b)
        a, b = (box[n, 1] - o[1]) * iy, (box[n, 4] - o[1]) * iy
        t0, t1 = max(t0, min(a, b)), min(t1, max(a, b))
        a, b = (box[n, 2] - o[2]) * iz, (box[n, 5] - o[2]) * iz
        t0, t1 = max(t0, min(a, b)), min(t1, max(a, b))
        if t1 < max(t0, 0.0) or t0 > best:
            continue
        l = link[n, 0]
        if l < 0:
            for i in range(link[n, 1], link[n, 1] - l):
                t = _hit(tri[i], o[0], o[1], o[2], d[0], d[1], d[2])
                if 1e-5 < t < best:
                    best, which = t, i
        else:
            stack[sp] = l
            stack[sp + 1] = link[n, 1]
            sp += 2
    return best, which


@nb.njit(parallel=True, fastmath=True)
def sky_visibility(box, link, tri, clear, pos, nor, dirs, ground, rect, push=0.0015):
    """For every point the share of the light from outside (cosine weighted) and the direction it mostly comes from.
    dirs: directions on the half ball around +z, cosine weighted. ground: height of the road, light from below the car (rect) is dim."""
    n = len(pos)
    out = np.zeros((n, 4), np.float32)
    for i in nb.prange(n):
        nx, ny, nz = nor[i]
        s = 1.0 if nz >= 0 else -1.0  # frame around the normal (Duff et al.)
        a = -1.0 / (s + nz)
        b = nx * ny * a
        t1 = (1.0 + s * nx * nx * a, s * b, -s * nx)
        t2 = (b, s + ny * ny * a, -ny)
        o = np.empty(3, np.float32)
        d = np.empty(3, np.float32)
        for k in range(3):
            o[k] = pos[i, k] + nor[i, k] * push
        total, bx, by, bz = 0.0, 0.0, 0.0, 0.0
        turn = (i * 0.618034) % 1.0 * 6.2831853
        ct, st = np.cos(turn), np.sin(turn)
        for j in range(len(dirs)):
            x, y, z = dirs[j, 0] * ct - dirs[j, 1] * st, dirs[j, 0] * st + dirs[j, 1] * ct, dirs[j, 2]
            d[0] = t1[0] * x + t2[0] * y + nx * z
            d[1] = t1[1] * x + t2[1] * y + ny * z
            d[2] = t1[2] * x + t2[2] * y + nz * z
            limit, light = 1e6, 1.0
            if d[1] < -1e-4 and o[1] > ground:
                limit = (ground - o[1]) / d[1]
                gx, gz = o[0] + d[0] * limit, o[2] + d[2] * limit
                inside = min(gx - rect[0], rect[1] - gx, gz - rect[2], rect[3] - gz)
                light = 0.10 + 0.90 * min(max(0.5 - inside / 0.5, 0.0), 1.0)
            v = through(box, link, tri, clear, o, d, limit) * light
            total += v
            bx, by, bz = bx + d[0] * v, by + d[1] * v, bz + d[2] * v
        out[i, 0] = total / len(dirs)
        l = np.sqrt(bx * bx + by * by + bz * bz)
        if l > 1e-6:
            out[i, 1], out[i, 2], out[i, 3] = bx / l, by / l, bz / l
        else:
            out[i, 1], out[i, 2], out[i, 3] = nx, ny, nz
    return out


def cosine_directions(n):
    i = np.arange(n) + 0.5
    r, a = np.sqrt(i / n), i * 2.399963229728653
    return np.stack([r * np.cos(a), r * np.sin(a), np.sqrt(1 - r * r)], 1).astype(np.float32)
