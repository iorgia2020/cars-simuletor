"""Reads binary glTF files: triangles in world space with their materials, and the pictures."""
import io
import json
import struct

import numpy as np
from PIL import Image

KIND = {5120: 'i1', 5121: 'u1', 5122: '<i2', 5123: '<u2', 5125: '<u4', 5126: '<f4'}
WIDTH = {'SCALAR': 1, 'VEC2': 2, 'VEC3': 3, 'VEC4': 4, 'MAT4': 16}


class Gltf:
    def __init__(self, path):
        data = open(path, 'rb').read()
        size = struct.unpack('<I', data[12:16])[0]
        self.json = json.loads(data[20:20 + size])
        self.data = data[28 + size:]

    def read(self, index):
        a = self.json['accessors'][index]
        kind, width, count = np.dtype(KIND[a['componentType']]), WIDTH[a['type']], a['count']
        if 'bufferView' not in a:
            return np.zeros((count, width), np.float32)
        view = self.json['bufferViews'][a['bufferView']]
        step = view.get('byteStride') or kind.itemsize * width
        v = np.ndarray((count, width), kind, self.data, view.get('byteOffset', 0) + a.get('byteOffset', 0), (step, kind.itemsize)).copy()
        if a.get('normalized') and kind.kind != 'f':
            v = v.astype(np.float32) / np.iinfo(kind).max
        return v

    def material(self, index):
        return self.json['materials'][index] if index >= 0 else {}

    def colour_texture(self, index):
        """Number of the colour picture of a material, or None"""
        m = self.material(index)
        t = m.get('pbrMetallicRoughness', {}).get('baseColorTexture')
        t = t or m.get('extensions', {}).get('KHR_materials_pbrSpecularGlossiness', {}).get('diffuseTexture')
        return t['index'] if t else None

    def normal_texture(self, index):
        t = self.material(index).get('normalTexture')
        return t['index'] if t else None

    def picture(self, texture):
        view = self.json['bufferViews'][self.json['images'][self.json['textures'][texture].get('source', 0)]['bufferView']]
        first = view.get('byteOffset', 0)
        return Image.open(io.BytesIO(self.data[first:first + view['byteLength']]))

    def _place(self, node):
        if 'matrix' in node:
            return np.array(node['matrix'], float).reshape(4, 4).T
        x, y, z, w = node.get('rotation', [0, 0, 0, 1])
        m = np.eye(4)
        m[:3, :3] = np.array([[1 - 2 * (y * y + z * z), 2 * (x * y - z * w), 2 * (x * z + y * w)], [2 * (x * y + z * w), 1 - 2 * (x * x + z * z), 2 * (y * z - x * w)],
                              [2 * (x * z - y * w), 2 * (y * z + x * w), 1 - 2 * (x * x + y * y)]]) * np.array(node.get('scale', [1, 1, 1]))
        m[:3, 3] = node.get('translation', [0, 0, 0])
        return m

    def primitives(self):
        """List of dict(path, material (number), name (of the material), p, n, uv, tri)"""
        found = []

        def visit(index, matrix, path):
            node = self.json['nodes'][index]
            matrix, path = matrix @ self._place(node), path + '/' + node.get('name', str(index))
            for prim in self.json['meshes'][node['mesh']]['primitives'] if 'mesh' in node else []:
                if prim.get('mode', 4) != 4:
                    continue
                at = prim['attributes']
                p = self.read(at['POSITION']).astype(float) @ matrix[:3, :3].T + matrix[:3, 3]
                tri = self.read(prim['indices']).reshape(-1) if 'indices' in prim else np.arange(len(p))
                tri = tri[:len(tri) // 3 * 3].reshape(-1, 3).astype(np.int64)
                if np.linalg.det(matrix[:3, :3]) < 0:
                    tri = tri[:, ::-1]
                if 'NORMAL' in at:
                    n = self.read(at['NORMAL']).astype(float) @ np.linalg.inv(matrix[:3, :3])
                else:
                    face = np.cross(p[tri[:, 1]] - p[tri[:, 0]], p[tri[:, 2]] - p[tri[:, 0]])
                    n = np.zeros_like(p)
                    for k in range(3):
                        np.add.at(n, tri[:, k], face)
                n /= np.linalg.norm(n, axis=1, keepdims=True) + 1e-20
                uv = self.read(at['TEXCOORD_0']).astype(float) if 'TEXCOORD_0' in at else np.zeros((len(p), 2))
                m = prim.get('material', -1)
                found.append(dict(path=path, material=m, name=self.material(m).get('name', ''), p=p, n=n, uv=uv, tri=tri))
            for child in node.get('children', []):
                visit(child, matrix, path)

        for root in self.json['scenes'][self.json.get('scene', 0)]['nodes']:
            visit(root, np.eye(4), '')
        return found


def join(parts):
    """Several pieces as one: p, n, uv, tri"""
    first = np.cumsum([0] + [len(q['p']) for q in parts])
    return (np.concatenate([q['p'] for q in parts]), np.concatenate([q['n'] for q in parts]), np.concatenate([q['uv'] for q in parts]),
            np.concatenate([q['tri'] + f for q, f in zip(parts, first)]))
