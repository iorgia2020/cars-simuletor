"""Reads binary FBX files: nodes, skinned meshes, animation curves. Only what tools/build_people.py needs."""
import struct
import zlib

import numpy as np


class Node:
    def __init__(self, name, props):
        self.name, self.props, self.kids = name, props, []

    def get(self, name):
        for k in self.kids:
            if k.name == name:
                return k

    def all(self, name):
        return [k for k in self.kids if k.name == name]

    def value(self, name, default=None):
        k = self.get(name)
        return k.props[0] if k and k.props else default


def read(path):
    b = open(path, 'rb').read()
    if b[:20] != b'Kaydara FBX Binary  ':
        raise SystemExit(path + ' is not a binary FBX file')
    version = struct.unpack('<I', b[23:27])[0]
    wide = version >= 7500
    root = Node('', [])

    def prop(p):
        t = chr(b[p])
        p += 1
        if t in 'YCIFDL':
            f = {'Y': '<h', 'C': '<?', 'I': '<i', 'F': '<f', 'D': '<d', 'L': '<q'}[t]
            n = struct.calcsize(f)
            return struct.unpack(f, b[p:p + n])[0], p + n
        if t in 'SR':
            n = struct.unpack('<I', b[p:p + 4])[0]
            d = b[p + 4:p + 4 + n]
            return (d.decode('utf-8', 'replace') if t == 'S' else d), p + 4 + n
        n, packed, size = struct.unpack('<III', b[p:p + 12])
        d = b[p + 12:p + 12 + size]
        if packed:
            d = zlib.decompress(d)
        return np.frombuffer(d, {'f': '<f4', 'd': '<f8', 'l': '<i8', 'i': '<i4', 'b': 'u1'}[t], n), p + 12 + size

    def node(p, parent):
        if wide:
            end, count, _ = struct.unpack('<QQQ', b[p:p + 24])
            p += 24
        else:
            end, count, _ = struct.unpack('<III', b[p:p + 12])
            p += 12
        if end == 0:
            return None
        n = b[p]
        name = b[p + 1:p + 1 + n].decode()
        p += 1 + n
        props = []
        for _ in range(count):
            v, p = prop(p)
            props.append(v)
        me = Node(name, props)
        parent.kids.append(me)
        while p < end:
            q = node(p, me)
            if q is None:
                break
            p = q
        return end

    p = 27
    while p < len(b):
        q = node(p, root)
        if q is None:
            break
        p = q
    return version, root


def properties(node):
    out = {}
    q = node.get('Properties70')
    for k in (q.kids if q else []):
        out[k.props[0]] = k.props[4:] if len(k.props) > 5 else (k.props[4] if len(k.props) > 4 else None)
    return out


def euler(r, order=0):
    """Rotation matrix (column vectors) of angles in degrees; order 0 is x first, then y, then z."""
    x, y, z = np.radians(np.asarray(r, float))
    cx, sx, cy, sy, cz, sz = np.cos(x), np.sin(x), np.cos(y), np.sin(y), np.cos(z), np.sin(z)
    X = np.array([[1, 0, 0], [0, cx, -sx], [0, sx, cx]])
    Y = np.array([[cy, 0, sy], [0, 1, 0], [-sy, 0, cy]])
    Z = np.array([[cz, -sz, 0], [sz, cz, 0], [0, 0, 1]])
    return {0: Z @ Y @ X, 1: Y @ Z @ X, 2: X @ Z @ Y, 3: Z @ X @ Y, 4: Y @ X @ Z, 5: X @ Y @ Z}[order]


class Scene:
    def __init__(self, path):
        self.version, self.root = read(path)
        objects = self.root.get('Objects')
        self.items = {k.props[0]: k for k in objects.kids if k.props}
        self.links = [tuple(c.props) for c in self.root.get('Connections').kids]
        self.below, self.above = {}, {}
        for c in self.links:
            self.below.setdefault(c[2], []).append((c[1], c[3] if len(c) > 3 else ''))
            self.above.setdefault(c[1], []).append((c[2], c[3] if len(c) > 3 else ''))
        self.models = {i: k for i, k in self.items.items() if k.name == 'Model'}
        self.props = {i: properties(k) for i, k in self.models.items()}
        g = self.root.get('GlobalSettings')
        self.settings = properties(g) if g else {}

    def label(self, i):
        return self.items[i].props[1].split('\0')[0]

    def parent(self, i):
        for p, _ in self.above.get(i, []):
            if p in self.models:
                return p
        return None

    def children(self, i, kind=None):
        return [k for k, _ in self.below.get(i, []) if k in self.items and (kind is None or self.items[k].name == kind)]

    def local(self, i, t=None, r=None, s=None):
        p = self.props[i]
        v = lambda n, d: np.array(p.get(n) if p.get(n) is not None else d, float)
        t = v('Lcl Translation', (0, 0, 0)) if t is None else np.asarray(t, float)
        r = v('Lcl Rotation', (0, 0, 0)) if r is None else np.asarray(r, float)
        s = v('Lcl Scaling', (1, 1, 1)) if s is None else np.asarray(s, float)
        order = int(p.get('RotationOrder') or 0)
        R = euler(v('PreRotation', (0, 0, 0))) @ euler(r, order) @ np.linalg.inv(euler(v('PostRotation', (0, 0, 0))))
        m = np.eye(4)
        m[:3, :3] = R * s
        m[:3, 3] = t
        return m

    def curves(self):
        """{model: {'T'|'R'|'S': [x, y, z curves as (times s, values)]}} of the first take."""
        out = {}
        for i, k in self.items.items():
            if k.name != 'AnimationCurveNode':
                continue
            for m, what in self.above.get(i, []):
                if m not in self.models or what not in ('Lcl Translation', 'Lcl Rotation', 'Lcl Scaling'):
                    continue
                c = [None] * 3
                for q, axis in self.below.get(i, []):
                    if q in self.items and self.items[q].name == 'AnimationCurve':
                        n = self.items[q]
                        c['XYZ'.index(axis[-1])] = (n.get('KeyTime').props[0] / 46186158000.0, np.array(n.get('KeyValueFloat').props[0], float))
                d = properties(k)
                out.setdefault(m, {})[what[4]] = [c[a] if c[a] is not None else (np.zeros(1), np.array([float(d.get('d|' + 'XYZ'[a]) or 0)])) for a in range(3)]
        return out
