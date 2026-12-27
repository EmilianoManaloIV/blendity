# SPDX-License-Identifier: GPL-2.0-or-later
"""Independent CPU geometry oracle. Pass --wire PATH to replay released Wall66."""
from collections import defaultdict
import json
import math
from pathlib import Path
import re
import struct
import sys
import unittest


def f32(value):
    return struct.unpack("<f", struct.pack("<f", value))[0]


def area(a, b, c):
    return (b[0]-a[0])*(c[1]-a[1]) - (b[1]-a[1])*(c[0]-a[0])


def verify(tris, built, uv):
    if len(tris) != len(built) or any(not 0 <= v <= 1 for p in uv.values() for v in p):
        raise ValueError("lost topology or invalid range")
    for face in built:
        if not area(*(uv[i] for i in face)):
            raise ValueError("collapsed chart")


def project(points, tris, uv0, *, generate=True, uv2=None):
    if not generate or uv2 is not None or len(set(uv0)) != 1:
        return None  # outside this fallback
    grid = math.ceil(math.sqrt(len(tris)))
    if not grid or grid > 128:
        raise ValueError("budget")
    resolution = max(64, 1 << (16*grid - 1).bit_length())
    cell = resolution/grid
    incident = defaultdict(set)
    for j, face in enumerate(tris):
        for i in face:
            if i < 0 or i >= len(points) or not all(map(math.isfinite, points[i])):
                raise ValueError("invalid position")
            incident[i].add(j)
    uv = {}
    charts = 0
    seen = set()
    for j, face in enumerate(tris):
        if j in seen:
            continue
        pair = set.union(*(incident[i] for i in face))
        ids = set().union(*(tris[n] for n in pair))
        if len(pair) > 2 or len(ids) != len(pair)+2 or any(incident[i]-pair for i in ids):
            raise ValueError("sharing")
        seen.update(pair)
        views = [{i: p[:k]+p[k+1:] for i in ids for p in [points[i]]} for k in range(3)]
        plane = max(views, key=lambda v: abs(area(*(v[i] for i in face))))
        if len(pair) == 2:
            other = tris[next(iter(pair-{j}))]
            a, b = set(face).intersection(other)
            x, y = ids-{a,b}
            if area(plane[a], plane[b], plane[x])*area(plane[a], plane[b], plane[y]) >= 0:
                raise ValueError("fold")
        axes = list(zip(*plane.values()))
        extent = max(max(row)-min(row) for row in axes)
        if not extent:
            raise ValueError("point")
        origin = (cell*(charts % grid), cell*(charts // grid))
        for i in ids:
            uv[i] = tuple(f32((o+2+(v-min(row))*(cell-4)/extent)/resolution)
                          for o, v, row in zip(origin, plane[i], axes))
        charts += 1
    verify(tris, tris, uv)
    for face in tris:
        a, b, c = (uv[i] for i in face)
        if abs(area(a, b, c))*resolution < max(math.dist(a,b), math.dist(b,c), math.dist(c,a)):
            raise ValueError("subtexel")
    return resolution, charts, uv


def walls(path):
    data = path.read_bytes()
    for match in re.finditer(b'glTF', data):
        start = match.start()
        size = struct.unpack_from('<I', data, start+12)[0]
        doc = json.loads(data[start+20:start+20+size])
        mesh = doc['meshes'][0]
        assert mesh['name'] == 'Wall66'
        primitive, = mesh['primitives']
        assert 'TEXCOORD_0' not in primitive['attributes']

        def read(index, fmt):
            a = doc['accessors'][index]
            view = doc['bufferViews'][a['bufferView']]
            offset = start+28+size+view['byteOffset']
            chunk = data[offset:offset+view['byteLength']]
            return list(struct.iter_unpack(fmt, chunk))

        yield read(primitive['attributes']['POSITION'], '<3f'), read(primitive['indices'], '<3I')


P = [(0,0,0), (2,0,0), (0,1,0), (2,1,0), (3,0,0)]
T = [(0,1,2), (2,1,3)]
WIRE = None


def run(p=P, t=T, **options):
    return project(p, t, [(0,0)]*len(p), **options)


class Charts(unittest.TestCase):
    def test_uniform_scale_and_padding(self):
        res, count, uv = run()
        self.assertEqual((res, count), (64, 1))
        self.assertEqual(uv[0], (2/64, 2/64))
        self.assertEqual(uv[3], (30/64, 16/64))
        self.assertEqual(run([(0,z,x) for x,z,_ in P], T[:1])[:2], (64, 1))

    def test_keep_other_routes(self):
        self.assertIsNone(run(generate=False))
        self.assertIsNone(run(uv2=[(0,0)]*5))
        self.assertIsNone(project(P, T, [(i,0) for i in range(5)]))

    def test_bad_geometry(self):
        for faces in (T+[(1,3,4)], [(0,1,2),(2,3,4)], [(0,1,4)], T[:1]*2):
            with self.assertRaises(ValueError):
                run(t=faces)
        for point in [(0.1,0.1,0), (math.nan,0,0)]:
            with self.assertRaises(ValueError):
                run(P[:3]+[point])

    def test_subtexel(self):
        with self.assertRaisesRegex(ValueError, "subtexel"):
            run([(0,0,0), (1,0,0), (0,0.001,0)], T[:1])

    def test_limit(self):
        with self.assertRaisesRegex(ValueError, 'budget'):
            run(t=T[:1]*16385)

    def test_build_loss(self):
        uv = run()[2]
        for built, modified in [(T[:1], uv), (T, {**uv, 1:uv[2]}),
                                (T, {**uv, 0:(0,math.nan)})]:
            with self.assertRaises(ValueError):
                verify(T, built, modified)

    def test_released_pair(self):
        if not WIRE:
            self.skipTest("requires --wire")
        first, second = walls(WIRE)
        self.assertNotEqual(first[0], second[0])
        for points, tris in (first, second):
            self.assertEqual((len(points),len(tris)), (1584,792))
            res, count, uv = run(points,tris)
            self.assertEqual((res,count,len(uv)), (512,396,1584))
            occupied = defaultdict(list)
            for face in tris:
                cells = set()
                for i in face:
                    xy = tuple(v*29 for v in uv[i])
                    for part in xy:
                        self.assertGreaterEqual(min(part%1, 1-part%1)*res/29, 2-2e-5)
                    cells.add(tuple(map(int, xy)))
                self.assertEqual(len(cells), 1)
                occupied[cells.pop()].append(face)
            self.assertEqual(len(occupied), 396)
            for a, b in occupied.values():
                self.assertEqual(len(set(a)&set(b)), 2)
            print(f"Wall66: {len(tris)} triangles, {len(uv)} corners, {count} cells, {res}px")


if __name__ == '__main__':
    if '--wire' in sys.argv:
        n = sys.argv.index('--wire')
        WIRE = Path(sys.argv[n+1])
        del sys.argv[n:n+2]
    unittest.main()
