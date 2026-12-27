"""Cuts regions out of the map of all of Greece, in the same file format, and the sights inside of them.
usage: cut_region.py <greece.map> <out.map> <first column> <last column> <first row> <last row> [the next rectangle ...] [-landmarks <landmarks.bin> <out.bin>]
Columns and rows are map squares of 2048 m. Square i,j starts at x = (i - 200) * 2048, z = (j - 192) * 2048 metres; x = E - 500000 and
z = 4250000 - N in the Greek Grid (EPSG:2100). The road graph is renumbered so that it only holds the roads of the region."""
import struct
import sys

import numpy as np
import zstandard

COLUMNS, ROWS = 456, 392
FAR_CELLS = 16  # far heights per square (one every 128 m)
FAR_MARGIN = 40  # squares of far mountains kept around the region

INDEX = np.dtype([('id', '<u4'), ('style', '<u4'), ('first', '<u4'), ('part', [('off', '<u8'), ('cl', '<u4'), ('ul', '<u4')], 7)])


class Map:
    def __init__(self, path):
        self.f = open(path, 'rb')
        magic, version, toc, size = struct.unpack('<4sIQQ', self.f.read(24))
        if magic != b'GRMP':
            sys.exit('not a map file: ' + path)
        self.f.seek(toc)
        t = self.f.read(size)
        self.sections = {}
        for k in range(struct.unpack('<I', t[:4])[0]):
            name, off, cl, ul = struct.unpack('<8sQQQ', t[4 + k * 32:36 + k * 32])
            self.sections[name.rstrip(b'\0').decode()] = (off, cl, ul)

    def raw(self, off, size):
        self.f.seek(off)
        return self.f.read(size)

    def section(self, name):
        off, cl, ul = self.sections[name]
        b = self.raw(off, cl)
        if b[:4] != b'\x28\xb5\x2f\xfd':
            return b
        return zstandard.ZstdDecompressor().decompress(b, max_output_size=ul)


def graph_arrays(g):
    nodes, edges = struct.unpack('<II', g[:8])
    p, out = 8, {}
    for name, kind, count in [('nx', '<i4', nodes), ('nz', '<i4', nodes), ('nflag', 'u1', nodes), ('a', '<u4', edges), ('b', '<u4', edges), ('length', '<f4', edges),
                              ('name', '<i4', edges), ('ref', '<i2', edges), ('flags', '<u2', edges), ('kind', 'u1', edges), ('speed', 'u1', edges), ('level', 'i1', edges),
                              ('tile', '<u4', edges)]:
        out[name] = np.frombuffer(g, kind, count, p)
        p += out[name].nbytes
    assert p == len(g), 'unexpected size of the road graph'
    return out


def inside(x, z, areas):
    return any((i0 - 200) * 2048 <= x < (i1 - 199) * 2048 and (j0 - 192) * 2048 <= z < (j1 - 191) * 2048 for i0, i1, j0, j1 in areas)


def landmarks(source, target, areas):
    """The same file as tools/build_landmarks.py writes, with what stands in the regions"""
    b = open(source, 'rb').read()
    magic, version, count, packed, size = struct.unpack('<4sIIII', b[:20])
    h = zstandard.ZstdDecompressor().decompress(b[20:20 + packed], max_output_size=size)
    body, at, out, blocks, where, n = b[20 + packed:], 0, bytearray(), [], {}, 0
    total = 0
    for _ in range(count):
        first = at
        at += 1 + h[at]
        x, z = struct.unpack_from('<dd', h, at)
        at += 48
        rings = h[at]
        at += 1
        for _ in range(rings):
            at += 11 + struct.unpack_from('<BffH', h, at)[3] * 8
        parts = struct.unpack_from('<12I', h, at)
        if inside(x, z, areas):
            out += h[first:at]
            for k in range(0, 12, 3):
                key = parts[k:k + 3]
                if key not in where:
                    where[key] = total
                    blocks.append(body[key[0]:key[0] + key[1]])
                    total += key[1]
                out += struct.pack('<III', where[key], key[1], key[2])
            n += 1
        at += 48
    head = zstandard.ZstdCompressor(level=19).compress(bytes(out))
    with open(target, 'wb') as f:
        f.write(struct.pack('<4sIIII', magic, version, n, len(head), len(out)) + head + b''.join(blocks))
    print('%d of %d sights, %.1f MB' % (n, count, (20 + len(head) + total) / 1e6))


def main():
    args = sys.argv[1:]
    sights = None
    if '-landmarks' in args:
        k = args.index('-landmarks')
        sights = args[k + 1:k + 3]
        del args[k:k + 3]
    source, target = args[:2]
    areas = [tuple(map(int, args[k:k + 4])) for k in range(2, len(args), 4)]  # columns from, to, rows from, to
    if sights:
        landmarks(*sights, areas)
    m = Map(source)
    pack = zstandard.ZstdCompressor(level=19)

    index = m.section('INDEX')
    tiles = np.frombuffer(index, INDEX, struct.unpack('<I', index[:4])[0], 4)
    column, row = tiles['id'] % COLUMNS, tiles['id'] // COLUMNS
    keep = tiles[np.any([(column >= i0) & (column <= i1) & (row >= j0) & (row <= j1) for i0, i1, j0, j1 in areas], axis=0)].copy()

    g = graph_arrays(m.section('GRAPH'))
    wanted = np.zeros(COLUMNS * ROWS, bool)
    wanted[keep['id']] = True
    edges = np.nonzero(wanted[g['tile']])[0]
    nodes = np.unique(np.concatenate([g['a'][edges], g['b'][edges]]))
    number = np.full(len(g['nx']), 0xFFFFFFFF, np.uint32)
    number[nodes] = np.arange(len(nodes))
    parts = [struct.pack('<II', len(nodes), len(edges))]
    parts += [g[k][nodes].tobytes() for k in ('nx', 'nz', 'nflag')]
    parts += [number[g['a'][edges]].astype('<u4').tobytes(), number[g['b'][edges]].astype('<u4').tobytes()]
    parts += [g[k][edges].tobytes() for k in ('length', 'name', 'ref', 'flags', 'kind', 'speed', 'level', 'tile')]
    keep['first'] = np.searchsorted(edges, keep['first'])

    far = m.section('FARDEM')
    w, h = struct.unpack('<II', far[:8])
    low, high = np.frombuffer(far, 'u1', w * h, 8).reshape(h, w), np.frombuffer(far, 'u1', w * h, 8 + w * h).reshape(h, w)
    height = np.cumsum((low.astype(np.uint16) | high.astype(np.uint16) << 8).view(np.int16).astype(np.int32), axis=1).astype(np.int16)
    window = np.full_like(height, -40)
    for i0, i1, j0, j1 in areas:
        x0, x1 = max(0, (i0 - FAR_MARGIN) * FAR_CELLS), min(w, (i1 + 1 + FAR_MARGIN) * FAR_CELLS)
        y0, y1 = max(0, (j0 - FAR_MARGIN) * FAR_CELLS), min(h, (j1 + 1 + FAR_MARGIN) * FAR_CELLS)
        window[y0:y1, x0:x1] = height[y0:y1, x0:x1]
    d = np.diff(window.astype(np.int32), axis=1, prepend=0)
    far = struct.pack('<II', w, h) + (d & 255).astype('u1').tobytes() + ((d >> 8) & 255).astype('u1').tobytes()

    places = []
    for r in m.section('SEARCH').decode().split('\x01'):
        q = r.split('\x02')
        if len(q) >= 6 and inside(float(q[3]), float(q[4]), areas):
            places.append(r)

    with open(target, 'wb') as f:
        f.write(b'\0' * 64)
        for t in keep:
            for p in t['part']:
                if p['off']:
                    b = m.raw(int(p['off']), int(p['cl']))
                    p['off'] = f.tell()
                    f.write(b)
        toc = []

        def add(name, data, compress=True):
            b = pack.compress(data) if compress else data
            toc.append(struct.pack('<8sQQQ', name.encode(), f.tell(), len(b), len(data)))
            f.write(b)

        add('INDEX', struct.pack('<I', len(keep)) + keep.tobytes())
        add('GRAPH', b''.join(parts))
        add('FARDEM', far)
        add('SEARCH', '\x01'.join(places).encode())
        for name in ('NAMES', 'REFS', 'AIR'):
            add(name, m.section(name))
        add('FARCOL', m.section('FARCOL'), False)
        at = f.tell()
        f.write(struct.pack('<I', len(toc)) + b''.join(toc))
        end = f.tell()
        f.seek(0)
        f.write(struct.pack('<4sIQQ', b'GRMP', 1, at, end - at))
    print('%d squares, %d roads, %.0f km, %d places, %.1f MB' % (len(keep), len(edges), g['length'][edges].sum() / 1000, len(places), end / 1e6))


main()
