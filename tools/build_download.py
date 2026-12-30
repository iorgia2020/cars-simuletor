"""The download for playing: one zip with the game, everything smaller than in the repository. Models are packed with zstd, the largest pictures halved, long sounds packed
to a quarter (tools/adpcm.py). The map is a part of Greece, so that the file stays below 400 MB.
usage: build_download.py <area.map> <landmarks of that area.bin> [out.zip]"""
import deflate
import concurrent.futures as cf
import os
import struct
import sys
import zipfile

import numpy as np
import zstandard

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import adpcm  # noqa: E402

ROOT = os.path.normpath(os.path.join(os.path.dirname(os.path.abspath(__file__)), '..'))
GAME, NAME = os.path.join(ROOT, 'game'), 'GreeceCarSimulator/'
WHEN = (2026, 12, 27, 4, 0, 0)
SMALL = ('asphalt_pale_a', 'concrete_a', 'concrete_n', 'sand_a', 'sand_n', 'asphalt_pale_n', 'asphalt_old_a', 'asphalt_old_n', 'outcrop_a', 'outcrop_n', 'soil_a', 'soil_n')  # down to 1024
TINY = ('roofflat_n', 'roofflat_a', 'litter_n', 'litter_a', 'car_carpet_n', 'car_carpet_a', 'cliff_grey_n', 'cliff_grey_a', 'scree_n', 'scree_a', 'car_cloth_n', 'car_grain_n', 'slate_n', 'sheet_n', 'cladding_n', 'slate_a', 'cladding_a', 'sheet_a', 'soil_n', 'plaster_mossy_n', 'wood_n', 'plaster_old_n', 'drystone_n')  # and the bumps of far trees: down to 512
PASSERS = ('sofia', 'eleni', 'marina', 'katerina', 'anna', 'petros', 'thanasis', 'sam', 'kostas', 'giannis', 'erik', 'alexis', 'officer')  # people of the streets, half as fine as in the repository
AREA = '''Ο ΧΑΡΤΗΣ ΣΕ ΑΥΤΟ ΤΟ ZIP
Όλη η Αττική με Πόρο και Αίγινα, η Μύκονος, η Σαντορίνη, και περίπου 22 x 22 χλμ γύρω από κάθε άλλη πόλη της λίστας:
Θεσσαλονίκη (38 x 38), Πάτρα, Ρίο - Αντίρριο, Λάρισα, Βόλος, Ιωάννινα, Καλαμάτα, Ηράκλειο, Χανιά, Ρόδος, Κέρκυρα, Καβάλα, Ναύπλιο, Μετέωρα, Μέτσοβο, Αράχωβα - Δελφοί, Μονεμβασιά.
Όπου τελειώνει μια περιοχή, ο δρόμος σταματάει. Όλη η Ελλάδα χωρίς κενά είναι στο GitHub (κάτω κάτω).

ΠΛΗΚΤΡΑ
'''


def half(b, side=4096, strip=False):
    """A picture without its largest size, when that is as large as this. strip: any shape"""
    h = bytearray(b[:128])
    height, width = struct.unpack('<II', h[12:20])
    m = struct.unpack('<I', h[28:32])[0]
    off = 148 if h[84:88] == b'DX10' else 128
    if ((height, width) != (side, side) and not strip) or m < 2:
        return b
    total = len(b) - off
    blocks = sum(max(1, (width >> i) + 3 >> 2) * max(1, (height >> i) + 3 >> 2) for i in range(m))
    size = total // blocks
    if size * blocks != total or size not in (8, 16):
        return b
    top = (width // 4) * (height // 4) * size
    h[12:20] = struct.pack('<II', height // 2, width // 2)
    h[20:24] = struct.pack('<I', (width // 8) * (height // 8) * size)
    h[28:32] = struct.pack('<I', m - 1)
    return bytes(h) + b[128:off] + b[off + top:]


def ordered(b, pieces):
    """The bytes of the corners sorted: src/core/Files.cpp puts them back. pieces: (bytes in a row, length); corners as difference to the one before, with + 256 as they are"""
    out, at = [b'GCSP' + struct.pack('<2I', len(b), len(pieces)) + b''.join(struct.pack('<2I', *q) for q in pieces)], 0
    for row, length in pieces:
        whole, row = row & 256, row & 255
        a = np.frombuffer(b, 'u1', length, at)
        if row == 4:
            d = np.diff(np.frombuffer(b, '<u4', length // 4, at).astype(np.int64), prepend=0).astype(np.int32)
            a = ((d << 1) ^ (d >> 31)).astype('<u4').view('u1')
        elif row > 1:
            a = a.reshape(-1, row).copy()
            if not whole:
                a[1:] ^= a[:-1].copy()
        out.append(a.reshape(-1, row).T.tobytes() if row > 1 else a.tobytes())
        at += length
    assert at == len(b)
    return b''.join(out)


def packed(path):
    q = zstandard.ZstdCompressionParameters.from_level(19, window_log=26)
    b = bytearray(open(path, 'rb').read())
    if os.path.basename(path) == 'car.gcm':  # places to 1/16 mm: short numbers pack better
        vertex = np.dtype([('p', '<f4', 3), ('n', '<i2', 2), ('c', 'u1', 4), ('a', '<f4', 2), ('b', '<f4', 2)])
        _, _, parts, count, _ = struct.unpack('<5I', b[:20])
        v = np.frombuffer(b, vertex, count, 20 + parts * 152)
        v['p'] = np.round(v['p'] * 16384) / 16384
        v['a'] = np.round(v['a'] * 8192) / 8192
    pieces = []
    if path.endswith('.gcm'):
        _, _, parts, corners, sides = struct.unpack('<5I', b[:20])
        pieces = [(1, 20 + parts * 152), (36, corners * 36), (4, sides * 4)]
    if os.path.basename(path) == 'people.bin':  # places to 1/8 mm
        vertex = np.dtype([('p', '<f4', 3), ('n', '<i2', 2), ('c', 'u1', 4), ('a', '<f4', 2), ('b', '<f4', 2)])
        bones, people = struct.unpack('<2I', b[8:16])
        at = 20 + 36 * bones
        for _ in range(people):
            nv, ni = struct.unpack('<2I', b[at + 32:at + 40])
            at += 52 + 11 * 12 + 60 * bones
            v = np.frombuffer(b, vertex, nv, at)
            v['p'], v['a'] = np.round(v['p'] * 8192) / 8192, np.round(v['a'] * 4096) / 4096
            pieces += [(1, at - sum(n for _, n in pieces)), (36, nv * 36), (4, ni * 4)]
            at += nv * vertex.itemsize + ni * 4
        pieces.append((1, len(b) - at))
    b, ways = bytes(b), []  # what packs best depends on the model
    for corners in (36, 36 + 256, 1):
        ways.append(ordered(b, [(corners if row == 36 else row, n) for row, n in pieces]))
    return min((zstandard.ZstdCompressor(compression_params=q).compress(w) for w in (b, *ways)), key=len)


class Tight:
    """Packs like the zip of Windows, a few percent smaller (libdeflate)"""
    def __init__(self):
        self.parts = []

    def compress(self, b):
        self.parts.append(bytes(b))
        return b''

    def flush(self):
        return bytes(deflate.deflate_compress(b''.join(self.parts), 12))


first_way = zipfile._get_compressor
zipfile._get_compressor = lambda how, level=None: Tight() if how == zipfile.ZIP_DEFLATED else first_way(how, level)


def read_me():
    s = open(os.path.join(ROOT, 'DIAVASE-ME.txt'), encoding='utf-8').read()
    for a, b in ((' - ΟΛΗ Η ΕΛΛΑΔΑ\n', ' - ΟΛΑ ΣΕ ΕΝΑ ZIP\n'), ('game\\GreeceCarSimulator.exe', 'GreeceCarSimulator\\GreeceCarSimulator.exe'), ('ΠΛΗΚΤΡΑ\n', AREA),
                 ('Εδώ είναι ο χάρτης όλης της Ελλάδας:', 'Αυτή η έκδοση έχει μόνο ένα κομμάτι του χάρτη. Όλη η Ελλάδα είναι στο GitHub:')):
        if s.count(a) != 1:
            sys.exit('DIAVASE-ME.txt has %d times: %s' % (s.count(a), a))
        s = s.replace(a, b)
    return s


def main():
    area, landmarks = sys.argv[1:3]
    out = sys.argv[3] if len(sys.argv) > 3 else os.path.join(ROOT, 'dist', 'GreeceCarSimulator.zip')
    os.makedirs(os.path.dirname(out), exist_ok=True)
    z = zipfile.ZipFile(out, 'w', zipfile.ZIP_DEFLATED, compresslevel=9)
    put = lambda n, b, how=zipfile.ZIP_DEFLATED: z.writestr(zipfile.ZipInfo(NAME + n, WHEN), b, how, 9)
    put('DIAVASE-ME.txt', read_me().replace('\n', '\r\n'))
    models, tex = [], []
    for d, _, files in os.walk(GAME):
        if '/data/map' in d.replace('\\', '/'):
            continue
        for f in sorted(files):
            p = os.path.join(d, f)
            n = os.path.relpath(p, GAME).replace('\\', '/')
            if f.endswith('.gcm') or f == 'people.bin':
                models.append((p, n + '.zst'))
            elif n.startswith('data/textures/'):
                b = half(open(p, 'rb').read())
                if f[:-4] in SMALL or f.startswith('person_') or f == 'murals_a.dds':
                    b = half(b, 2048)
                far = '_bark' in f or (f.startswith('person_') and f.endswith('_n.dds') and not f.startswith('person_man_'))
                far = far or (f.startswith('person_') and f.split('_')[1] in PASSERS) or f[:-4] in TINY
                if f.startswith('plant_') and f.endswith('_far_n.dds'):  # six views of a far tree side by side: their bumps
                    b = half(b, strip=True)
                tex.append((half(b, 1024) if far else b, n + '.zst'))
            elif n.startswith('data/sounds/') and f.endswith('.wav') and os.path.getsize(p) > 300000:
                b = adpcm.pack(open(p, 'rb').read())
                put(n, b[0] if b else open(p, 'rb').read())
            else:
                put(n, open(p, 'rb').read())
    with cf.ThreadPoolExecutor(3) as ex:
        for (p, n), b in zip(models, ex.map(lambda q: packed(q[0]), models)):
            put(n, b, zipfile.ZIP_STORED)
    pack = lambda q: zstandard.ZstdCompressor(level=19).compress(q[0])
    with cf.ThreadPoolExecutor(3) as ex:
        for (_, n), b in zip(tex, ex.map(pack, tex)):
            put(n, b, zipfile.ZIP_STORED)
    for f in ('venues.bin', 'stations.bin', 'rocks.bin'):
        put('data/map/' + f, open(os.path.join(GAME, 'data', 'map', f), 'rb').read())
    z.write(landmarks, NAME + 'data/map/landmarks.bin', zipfile.ZIP_STORED)
    z.write(area, NAME + 'data/map/greece.map', zipfile.ZIP_STORED)
    z.close()
    print('%s: %.1f MB' % (out, os.path.getsize(out) / 1e6))


if __name__ == '__main__':
    main()
