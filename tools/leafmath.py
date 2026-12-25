"""The slow loops behind build_plants.py (numba): light inside a crown, pictures of a plant for far away."""
import numba as nb
import numpy as np


@nb.njit(cache=True)
def leaf_density(centre, area, low, cell, size):
    """Leaf area per volume in a grid, spread over the eight nearest cells"""
    grid = np.zeros((size[0], size[1], size[2]), np.float32)
    for i in range(len(centre)):
        q = (centre[i] - low) / cell - 0.5
        b = np.floor(q)
        f = q - b
        for c in range(8):
            w, at = 1.0, [0, 0, 0]
            for k in range(3):
                s = (c >> k) & 1
                w *= f[k] if s else 1 - f[k]
                at[k] = int(b[k]) + s
            if 0 <= at[0] < size[0] and 0 <= at[1] < size[1] and 0 <= at[2] < size[2]:
                grid[at[0], at[1], at[2]] += w * area[i]
    return grid / cell ** 3


@nb.njit(parallel=True, cache=True)
def open_sky(points, grid, low, cell, directions, extinction, ground):
    """How much light reaches a point through the leaves: share of all directions, and the mean direction it comes from"""
    n, size = len(points), grid.shape
    share, mean = np.zeros(n, np.float32), np.zeros((n, 3), np.float32)
    reach = 0
    for k in range(3):
        reach = max(reach, size[k])
    for i in nb.prange(n):
        total, weight, m = 0.0, 0.0, np.zeros(3)
        for d in range(len(directions)):
            v = directions[d]
            depth = 0.0
            for s in range(int(reach * 1.8)):
                q = (points[i] - low) / cell + v * (s + 0.7)
                a, b, c = int(np.floor(q[0])), int(np.floor(q[1])), int(np.floor(q[2]))
                if not (0 <= a < size[0] and 0 <= b < size[1] and 0 <= c < size[2]):
                    break
                depth += grid[a, b, c]
            light = np.exp(-depth * cell * extinction)
            if v[1] < 0:  # what comes from below was reflected by the ground
                light *= ground
            else:
                weight += 1
            total += light
            m += v * light
        share[i] = total / (weight * (1 + ground))
        l = np.sqrt((m * m).sum()) + 1e-9
        mean[i] = m / l
    return share, mean


@nb.njit(cache=True)
def draw(screen, tri, uv, normal, light, tint, leaf, depth_out, normal_out, light_out, colour_out):
    """Triangles onto a square picture. screen: x, y in pixels and depth (small is near); leaf: rgba picture, linear"""
    h, w = depth_out.shape
    th, tw = leaf.shape[:2]
    for t in range(len(tri)):
        a, b, c = tri[t]
        ax, ay, bx, by, cx, cy = screen[a, 0], screen[a, 1], screen[b, 0], screen[b, 1], screen[c, 0], screen[c, 1]
        area = (bx - ax) * (cy - ay) - (by - ay) * (cx - ax)
        if abs(area) < 1e-9:
            continue
        x0, x1 = max(int(np.ceil(min(ax, bx, cx) - 0.5)), 0), min(int(np.floor(max(ax, bx, cx) - 0.5)), w - 1)
        y0, y1 = max(int(np.ceil(min(ay, by, cy) - 0.5)), 0), min(int(np.floor(max(ay, by, cy) - 0.5)), h - 1)
        for y in range(y0, y1 + 1):
            for x in range(x0, x1 + 1):
                px, py = x + 0.5, y + 0.5
                u = ((bx - px) * (cy - py) - (by - py) * (cx - px)) / area
                v = ((cx - px) * (ay - py) - (cy - py) * (ax - px)) / area
                q = 1 - u - v
                if u < 0 or v < 0 or q < 0:
                    continue
                z = u * screen[a, 2] + v * screen[b, 2] + q * screen[c, 2]
                if z >= depth_out[y, x]:
                    continue
                s = u * uv[a, 0] + v * uv[b, 0] + q * uv[c, 0]
                r = u * uv[a, 1] + v * uv[b, 1] + q * uv[c, 1]
                texel = leaf[int((r - np.floor(r)) * th) % th, int((s - np.floor(s)) * tw) % tw]
                if texel[3] < 0.5:
                    continue
                depth_out[y, x] = z
                for k in range(3):
                    normal_out[y, x, k] = u * normal[a, k] + v * normal[b, k] + q * normal[c, k]
                    colour_out[y, x, k] = texel[k] * tint[a]
                light_out[y, x] = u * light[a] + v * light[b] + q * light[c]
