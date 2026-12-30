"""A small reader for the dense, embedded glTF subset used by the workshop."""
import io
import json
from pathlib import Path
import struct

import numpy as np
from PIL import Image

MAX_BYTES = 96 << 20
DTYPES = {5120: 'i1', 5121: 'u1', 5122: '<i2', 5123: '<u2', 5125: '<u4', 5126: '<f4'}
WIDTH = {'SCALAR': 1, 'VEC2': 2, 'VEC3': 3, 'VEC4': 4, 'MAT4': 16}


def require(condition, message):
    if not condition:
        raise ValueError(message)


def integer(n, minimum=0, maximum=MAX_BYTES):
    require(type(n) is int and minimum <= n <= maximum, 'Index or length outside supported range')
    return n


def at(items, index):
    return items[integer(index, maximum=len(items) - 1)]


def strict_json(raw):
    def reject(value):
        raise ValueError('Non-finite number in JSON')
    def pairs(rows):
        unique = dict(rows)
        require(len(unique) == len(rows), 'Duplicate JSON fields')
        return unique
    return json.loads(raw, parse_constant=reject, object_pairs_hook=pairs)


class GLB:
    """Resolve byte ranges before any geometry is passed to the CPU tessellator."""
    def __init__(self, path):
        with Path(path).open('rb') as src:
            data = src.read(MAX_BYTES + 1)
        require(28 < len(data) <= MAX_BYTES, 'Expected a GLB no larger than 96 MiB')
        magic, version, size, n, kind = struct.unpack_from('<4sIIII', data)
        require((magic, version, size, kind) == (b'glTF', 2, len(data), 0x4E4F534A)
                and n % 4 == 0 and n <= min(size - 28, 4 << 20), 'Malformed GLB header')
        self.raw = data
        doc = self.doc = strict_json(data[20:n+20].decode('utf8'))
        count, binary = struct.unpack_from('<II', data, 20+n)
        require(binary == 0x004E4942 and count % 4 == 0 and count + 28 + n == size
                and len(doc['buffers']) == 1 and doc['asset']['version'] == '2.0',
                'Expected a single embedded glTF 2.0 binary buffer')
        length = integer(doc['buffers'][0]['byteLength'], 1)
        require(0 <= count - length <= 3, 'Incorrect buffer length')
        self.binary = memoryview(data)[28+n:28+n+length]
        require(not doc.get('extensionsRequired'), 'Bake extensions and compression before export')

        def visit(value):
            if isinstance(value, list):
                for item in value:
                    visit(item)
            if isinstance(value, dict):
                require('uri' not in value and 'extensions' not in value,
                        'Use an embedded GLB with no external files or extensions')
                for item in value.values():
                    visit(item)
        visit(doc)
        require(0 < len(doc['accessors']) <= 2048 and len(doc['bufferViews']) <= 3072
                and 0 < len(doc['nodes']) <= 512, 'Unexpected scene complexity')
        for i in range(len(doc['bufferViews'])):
            self.view(i)

    def view(self, index):
        v = at(self.doc['bufferViews'], index)
        start = integer(v.get('byteOffset', 0))
        count = integer(v['byteLength'], 1)
        require(v['buffer'] == 0 and start + count <= len(self.binary), 'Buffer view exceeds its backing bytes')
        return self.binary[start:start+count]

    def array(self, index, kind=None, components=None):
        a = at(self.doc['accessors'], index)
        require(a['type'] in WIDTH and a['componentType'] in DTYPES and 'sparse' not in a
                and not a.get('normalized'), 'Use dense non-normalized attributes')
        if kind:
            require(a['type'] == kind, 'Unexpected attribute width')
        if components:
            require(a['componentType'] in components, 'Unexpected component type')
        n = integer(a['count'], 1, 1_500_000)
        col = WIDTH[a['type']]
        dt = np.dtype(DTYPES[a['componentType']])
        view = self.view(a['bufferView'])
        offset = integer(a.get('byteOffset', 0))
        row = col * dt.itemsize
        stride = integer(at(self.doc['bufferViews'], a['bufferView']).get('byteStride', row), row, 252)
        require(offset % dt.itemsize == stride % dt.itemsize == 0 and
                offset + (n - 1) * stride + row <= len(view), 'Accessor exceeds buffer view')
        arr = np.ndarray((n, col), dt, view, offset, (stride, dt.itemsize))
        require(np.isfinite(arr).all(), 'Non-finite geometry or keyframes')
        return arr if col > 1 else arr[:, 0]

    def image(self, index):
        image = at(self.doc['images'], index)
        raw = self.view(image['bufferView'])
        with Image.open(io.BytesIO(raw), formats=['PNG', 'JPEG']) as im:
            require(1 <= min(im.size) and max(im.size) <= 4096, 'Use textures up to 4096 pixels per edge')
            im.verify()
        return raw

    def surface(self, *, static=False):
        doc = self.doc
        require(len(doc['meshes']) == 1 and len(doc['meshes'][0]['primitives']) == 1,
                'Join the character into one material and one mesh before export')
        shape = doc['meshes'][0]['primitives'][0]
        attr = shape['attributes']
        require(shape.get('mode', 4) == 4 and 'targets' not in shape, 'Expected indexed triangles without morphs')
        if static:
            require(len(doc['nodes']) == 1 and doc['nodes'][0].get('mesh') == 0
                    and len(doc['scenes']) == 1 and doc['scenes'][0]['nodes'] == [0]
                    and not doc['nodes'][0].get('children')
                    and all(k not in doc['nodes'][0] for k in ('matrix', 'scale', 'translation', 'rotation'))
                    and not any(doc.get(k) for k in ('skins', 'animations'))
                    and 'JOINTS_0' not in attr, 'Apply transforms, then export one unrigged mesh facing +Z with +Y up')
            require(set(attr) <= {'POSITION', 'NORMAL', 'TEXCOORD_0', 'TANGENT'}
                    and len(doc['accessors']) <= 12 and len(doc['materials']) == 1,
                    'Bake secondary UV sets, colors and materials into one base color texture')
            for i in range(len(doc['accessors'])):
                self.array(i)
        v = self.array(attr['POSITION'], 'VEC3', {5126})
        uv = self.array(attr['TEXCOORD_0'], 'VEC2', {5126})
        require(len(uv) == len(v) and uv.min() >= -.0001 and uv.max() <= 1.0001, 'Invalid UV atlas')
        for semantic, fmt in [('NORMAL', 'VEC3'), ('TANGENT', 'VEC4')]:
            if semantic in attr:
                values = self.array(attr[semantic], fmt, {5126})
                require(np.abs(values).max() <= 1.01, 'Non-unit normals or tangents')
        for key in attr:
            require(len(self.array(attr[key])) == len(v), 'Vertex attribute counts differ')
        f = self.array(shape['indices'], 'SCALAR', {5121, 5123, 5125})
        require(f.size % 3 == 0 and f.max() < len(v), 'Invalid triangle indices')
        require(36 <= f.size <= 900_000 and 12 <= len(v) <= 450_000, 'Use 12–300,000 triangles')
        require(np.abs(v).max() <= 1.e5 and np.min(np.ptp(v, axis=0)) > 1.e-7, 'Need a solid, non-flat subject')
        mat = at(doc['materials'], shape['material'])['pbrMetallicRoughness']
        require(1 <= len(doc['images']) <= 5, 'Use a single atlas')
        for i in range(len(doc['images'])):
            self.image(i)
        require(len(doc['textures']) <= 8, 'Unexpected texture count')
        for tex in doc['textures']:
            at(doc['images'], tex['source'])
        for layer in (mat, at(doc['materials'], shape['material'])):
            for key, info in layer.items():
                if key.endswith('Texture'):
                    at(doc['textures'], info['index'])
                    require(info.get('texCoord', 0) == 0, 'Use a single primary UV set')
        base = at(doc['textures'], mat['baseColorTexture']['index'])['source']
        return v, f.reshape(-1, 3), uv, self.image(base), attr
