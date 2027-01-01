# SPDX-License-Identifier: GPL-2.0-or-later
"""Stand-alone Blender atlas transaction and loop triangle checks."""
import json
import zlib
from copy import deepcopy
from importlib import import_module
from pathlib import Path
import struct
import sys
from types import ModuleType, SimpleNamespace as NS
import unittest
from unittest.mock import Mock, patch

import numpy as np


def receiver():
    package = ModuleType("atlas_fixture")
    package.__path__ = [str(Path(__file__).resolve().parents[3] / "bridges/blender/blendity_livelink")]
    with patch.dict(sys.modules, {"atlas_fixture": package, "atlas_fixture.apply": Mock(), "bpy": Mock()}):
        return import_module("atlas_fixture.bulk"), import_module("atlas_fixture.native_bake"), import_module("atlas_fixture.stream")


bulk, native_bake, wire = receiver()
lightmaps = bulk.lightmaps
UV2 = bulk.mesh_assets.UV2_NAME
A = [(0, 0), (1, 0), (0, 1)]
B = [(0, 1), (1, 1), (1, 0)]


class Array:
    def __init__(self, field, values):
        self.field = field
        self.values = np.asarray(values)

    def __len__(self):
        return len(self.values)

    def foreach_get(self, field, target):
        assert field == self.field
        target[:] = self.values.ravel()

    def foreach_set(self, field, source):
        assert field == self.field
        self.values[:] = source.reshape(self.values.shape)


class Layers(dict):
    def new(self, name, do_init):
        layer = NS(uv=Array("vector", np.zeros_like(self["UVMap"].uv.values)))
        self[name] = layer
        return layer


class Mesh(dict):
    users = 1
    library = shape_keys = None
    is_editmode = False

    def __init__(self, indices):
        self.vertices = Array("co", [(0, 0, 0), (1, 0, 0), (0, 1, 0), (1, 1, 0)])
        self.loops = Array("vertex_index", indices)
        self.polygons = [None, None]
        self.materials = [{"blendity_key": 4}]
        self.uv_layers = Layers()
        self.uv_layers["UVMap"] = NS(uv=Array("vector", np.full((len(indices), 2), 0.375)))

    def copy(self):
        mesh = deepcopy(self)
        mesh.users = 0
        return mesh


class Object(dict):
    modifiers = material_slots = ()
    type = "MESH"
    mode = "OBJECT"
    animation_data = None
    users = 0

    def __init__(self, name, mesh):
        self.name = name
        self.data = mesh
        self.matrix_world = np.eye(4)


class Geometry(unittest.TestCase):
    def check(self, *triangles):
        lightmaps.validate_charts(np.asarray(triangles, np.float32))

    def test_degenerate_and_outside(self):
        with self.assertRaisesRegex(ValueError, "triangle count"):
            self.check()
        for tri in ([(0, 0)] * 3, [A[0], A[0], A[1]], [(0, 0), (.25, .25), (1, 1)],
                    [A[0], A[1], (0, np.nan)], [A[0], A[1], (0, np.inf)],
                    [A[0], A[1], (0, -0.1)], [A[0], A[1], (0, 1.1)]):
            with self.subTest(tri=tri), self.assertRaises(ValueError):
                self.check(tri)

    def test_interiors_in_either_order_and_winding(self):
        for other in (A, [(0.1, 0.1), (0.2, 0.1), (0.1, 0.2)],
                      [(0.25, 0.95), (0.95, 0.25), (0.05, 0.85)],
                      [(0, 0), (1, 0), (0.25, 0.5)]):
            for first, second in ((A, other), (other, A)):
                for winding in (second, second[::-1]):
                    with self.subTest(first=first, second=winding), self.assertRaisesRegex(ValueError, "Overlapping"):
                        self.check(first, winding)

    def test_crossing_without_any_contained_vertex(self):
        up = [(0, 0.25), (1, 0.25), (0.5, 1)]
        down = [(0, 0.75), (1, 0.75), (0.5, 0)]
        with self.assertRaisesRegex(ValueError, "Overlapping"):
            self.check(up, down)

    def test_shared_edge_partial_edge_and_point(self):
        self.check(A, B)
        self.check(B[::-1], A)
        self.check(A, [(0.25, 0.75), (0.5, 0.5), (1, 1)])
        self.check(A, [(0.25, 0.75), (0.5, 1), (1, 1)])

    def test_thin_triangles_and_one_float_step_overlap(self):
        tiny = np.nextafter(np.float32(0), np.float32(1))
        self.check([(1, 1), (0, 0), (0, tiny)])
        with self.assertRaisesRegex(ValueError, "Overlapping"):
            self.check(A, [(0, 1), (1, 1), (np.nextafter(np.float32(1), np.float32(0)), 0)])

    def test_native_quad_follows_blender_loop_indices(self):
        mesh = Mesh([0, 1, 3, 2])
        mesh.calc_loop_triangles = Mock()
        mesh.loop_triangles = Array("loops", [(0, 1, 3), (1, 2, 3)])
        layer = mesh.uv_layers.new(UV2, False)
        layer.uv.values[:] = [(0, 0), (1, 0), (1, 1), (0, 1)]
        obj = Object("quad", mesh)
        with patch.object(lightmaps, "_MAX_TRIANGLES", 1), self.assertRaisesRegex(ValueError, "loop limit"):
            lightmaps.check_uv(obj, UV2)
        mesh.calc_loop_triangles.assert_not_called()
        lightmaps.check_uv(obj, UV2)
        mesh.calc_loop_triangles.assert_called_once()
        layer.uv.values[2] = (0, 0)
        with self.assertRaisesRegex(ValueError, "Overlapping"):
            lightmaps.check_uv(obj, UV2)
        layer.uv.values[2] = (0.5, 0.5)
        with self.assertRaisesRegex(ValueError, "Degenerate"):
            lightmaps.check_uv(obj, UV2)

    def test_native_preview_and_bake_reject_before_creating_resources(self):
        mesh = Mesh([0, 1, 2, 2, 1, 3])
        mesh.calc_loop_triangles = Mock()
        mesh.loop_triangles = Array("loops", [(0, 1, 2), (3, 4, 5)])
        layer = mesh.uv_layers.new(UV2, False)
        obj = Object("target", mesh)
        api = Mock()
        api.app.is_job_running.return_value = False
        api.app.background = False
        with patch.dict(sys.modules, {"bpy": api}), patch.object(native_bake, "bpy", api):
            for coords, error in ((A + A, "Overlapping"), (A + [(0, 0)] * 3, "Degenerate")):
                layer.uv.values[:] = coords
                with self.assertRaisesRegex(ValueError, error):
                    lightmaps.preview_material(obj, None, UV2)
                with self.assertRaisesRegex(ValueError, error):
                    native_bake.begin(None, obj, Mock(), uv_name=UV2)
                self.assertEqual(api.data.mock_calls, [])
        np.testing.assert_array_equal(mesh.uv_layers["UVMap"].uv.values, 0.375)

    def test_stacked_columns_and_explicit_work_limit(self):
        y = np.arange(8192, dtype=np.float32) / 8192
        column = np.zeros((len(y), 3, 2), np.float32)
        column[:, 1, 0] = 1
        column[:, :2, 1] = y[:, None]
        column[:, 2, 1] = y + 1 / 8192
        column = column[np.random.default_rng(1438).permutation(len(y))]
        lightmaps.validate_charts(column)
        lightmaps.validate_charts(column[:, :, ::-1])
        column[-1] = column[0]
        with self.assertRaisesRegex(ValueError, "Overlapping"):
            lightmaps.validate_charts(column)
        with patch.object(lightmaps, "_MAX_TRIANGLES", 1), self.assertRaisesRegex(ValueError, "triangle limit"):
            self.check(A, B)
        with patch.object(lightmaps, "_MAX_WORK", 1), self.assertRaisesRegex(ValueError, "work limit"):
            self.check(A, B)


class Registry(list):
    def add(self, item):
        self.append(item)
        return item

    def new(self, name, mesh):
        # Blender gives a staged replacement its own name until the old
        # object is unlinked from the preview collection.
        if any(item.name == name for item in self):
            name += ".001"
        return self.add(Object(name, mesh))

    def remove(self, item):
        self[:] = [entry for entry in self if entry is not item]


class Links(dict):
    def link(self, item):
        self[item.name] = item
        item.users += 1

    def unlink(self, item):
        del self[item.name]
        item.users -= 1


class Transaction(unittest.TestCase):
    def setUp(self):
        self.owners = {i: Object(str(i), Mesh([0, 1, 2, 2, 1, 3])) for i in (7, 8)}
        for i, obj in self.owners.items():
            obj["blendity_id"] = str(i)
        self.link = NS(_get=self.owners.get, collection=NS(objects=list(self.owners.values())),
                       scene=NS(collection=NS(children=Links())), binding={"scene": "fixture"})
        self.data = NS(objects=Registry(), meshes=Registry(), materials=Registry(), images=Registry())
        self.data.collections = NS(new=lambda name: NS(name=name, users=0, objects=Links()))
        self.data.objects.new = Mock(wraps=self.data.objects.new)

        def material(preview, name):
            image = self.data.images.add(NS(users=0, pixels=preview.rgba.copy()))
            node = NS(type="TEX_IMAGE", image=image)
            return self.data.materials.add(NS(users=0, node_tree=NS(nodes=[node])))

        api = NS(context=NS(view_layer=NS(update=Mock())), data=self.data)
        for change in (patch.object(bulk, "bpy", api), patch.object(lightmaps, "_preview_material", material)):
            change.start()
            self.addCleanup(change.stop)

    def send(self, revision, second, complete=False):
        page = struct.pack("<4sIII32x3f", b"BAP1", 1, 1, 0, revision, 2, 0.5)
        key = 14695981039346656037
        for byte in page:
            key = ((key ^ byte) * 1099511628211) & ((1 << 64) - 1)
        body = dict(pages=[dict(id=str(key), size=len(page))], bindings=[], corners=[], clears=[], directLights=[])
        bindings, streams = [], []
        for i, charts in ((7, (A, B)), (8, second)):
            obj = self.owners[i]
            place = bulk.placement(bulk.world(obj))
            bindings.append(struct.pack("<4s4Q5f", b"BAB1", key, revision, place, revision, 16, .5, 1,
                                        0 if i == 7 else .5, 0))
            body["bindings"].append(dict(owner=str(i), size=56))
            # Send the second triangle first, reversing both windings. Each
            # corner gets its own source loop, including the seam vertices.
            corners = bytearray()
            for order, uv in zip(((3, 1, 2), (2, 1, 0)), (charts[1][::-1], charts[0][::-1])):
                for vertex, point in zip(order, uv):
                    x, y, z = obj.data.vertices.values[vertex]
                    corners.extend(struct.pack("<II5f", vertex, len(corners) // 28, -x, z, -y, *point))
            streams.append(corners)
            body["corners"].append(dict(owner=str(i), size=len(corners)))
        if not complete:
            return bulk.atlas(self.link, dict(revision=str(revision), body=body), page + b"".join(bindings + streams))
        other = page[:-4] + struct.pack("<f", 7)
        other_key = 14695981039346656037
        for byte in other:
            other_key = ((other_key ^ byte) * 1099511628211) & ((1 << 64) - 1)
        bindings[1] = b"BAB1" + struct.pack("<Q", other_key) + bindings[1][12:]
        pages = dict(sorted(((key, page), (other_key, other))))
        body["pages"] = [dict(id=str(k), size=len(v)) for k, v in pages.items()]
        body["bake127"] = bulk.bake_content(pages, dict(zip((7, 8), bindings)), dict(zip((7, 8), streams)), [], [])
        return body, b"".join(list(pages.values()) + bindings + streams)

    def test_complete_atlas_chunk_receipts_and_rollback(self):
        session = wire.Session("peer", bulk.LL125_HANDLERS)
        scope = dict(peer="peer", scene="fixture", session="s1", v=1)
        session.dispatch(self.link, dict(scope, t="ll125", ready=True), b"")

        def submit(revision, packet, status):
            body, attachment = packet
            inner = dict(scope, t="ll125_atlas", feature="atlas", owner="0", version=1,
                         revision=str(revision), body=body)
            data = json.dumps(inner).encode() + b"\n" + attachment
            outer = dict(scope, t="ll125_chunk", key="atlas", rev=str(revision), total=len(data),
                         codec="raw", offset=0, raw=len(data), bin=len(data), crc=zlib.crc32(data))
            if status == "rejected":
                with self.assertRaises(ValueError):
                    session.dispatch(self.link, outer, data)
            else:
                session.dispatch(self.link, outer, data)
            self.assertEqual(json.loads(session.outgoing), dict(scope, t="ll125_ack", feature="atlas",
                             owner="0", revision=str(revision), version=1, status=status))
            session.outgoing.clear()

        first = self.send(1, (A, B), True)
        submit(1, first, "applied")
        original = self.link.atlas_items
        folder = self.link.atlas_folder.objects
        visible = folder.copy()
        submit(1, first, "applied")
        self.assertIs(self.link.atlas_items, original)
        body, data = self.send(2, (A, B), True)
        submit(1, (body, data), "rejected")
        submit(2, (body, data[:119] + bytes([data[119] ^ 1]) + data[120:]), "rejected")
        submit(2, (dict(body, pages=body["pages"][:1]), data[:60] + data[120:]), "rejected")
        link = folder.link
        def fail_second(item):
            if len(folder) == 3:
                raise RuntimeError("Native link failed")
            link(item)
        with patch.object(folder, "link", fail_second):
            submit(2, (body, data), "rejected")
        self.assertEqual(folder, visible)
        self.assertIs(self.link.atlas_items, original)
        self.assertEqual(self.link.atlas_revision, 1)
        submit(2, (body, data), "applied")
        submit(1, first, "rejected")
        self.assertEqual(self.link.atlas_revision, 2)
        clear = dict(pages=[], bindings=[], corners=[], clears=["7", "8"], directLights=[],
                     bake127=bulk.bake_content({}, {}, {}, [7, 8], []))
        submit(3, (clear, b""), "applied")
        self.assertFalse(folder)
        self.assertFalse(self.link.atlas_items)
        self.assertEqual(bulk.bake_content({}, {}, {}, [7, 8, 9], []), "12385267693019846912")

    def test_bad_second_owner_preserves_entire_atlas_and_retry_succeeds(self):
        self.send(1, (A, B))
        active = self.link.atlas_items
        pages = self.link.atlas_pages
        resources = [item for row in active.values() for item in row[5]]
        folder = self.link.atlas_folder
        linked = folder.objects.copy()
        self.data.objects.new.reset_mock()
        for bad in ((A, A), (A, [(0, 0)] * 3)):
            with self.assertRaisesRegex(ValueError, "UV2"):
                self.send(2, bad)
            self.data.objects.new.assert_not_called()
            self.assertIs(self.link.atlas_items, active)
            self.assertIs(self.link.atlas_pages, pages)
            self.assertEqual(self.link.atlas_revision, 1)
            self.assertEqual(self.link.atlas_lighting, 1)
            self.assertEqual(folder.objects, linked)
            self.assertEqual([id(item) for row in active.values() for item in row[5]], list(map(id, resources)))
            self.assertEqual(len(self.data.objects), 2)
            self.assertEqual(len(self.data.images), 2)
            self.assertEqual(len(self.data.materials), 2)
        seam = [(0.75, 0.75), (1, 1), (1, 0.5)]
        self.send(2, (A, seam))
        self.assertEqual(self.link.atlas_revision, 2)
        self.assertEqual(self.link.atlas_lighting, 2)
        self.assertEqual(len(folder.objects), 2)
        self.assertEqual(len(self.data.images), 2)
        self.assertEqual(len(self.data.materials), 2)
        result = self.link.atlas_items[8][5]
        np.testing.assert_array_equal(result[1].uv_layers[UV2].uv.values, A + seam)
        np.testing.assert_array_equal(result[3].pixels[0, 0], [2, 2, 0.5, 1])
        for obj in self.owners.values():
            self.assertEqual(list(obj.data.uv_layers), ["UVMap"])
            np.testing.assert_array_equal(obj.data.uv_layers["UVMap"].uv.values, 0.375)
            self.assertEqual(obj.data.materials, [{"blendity_key": 4}])


if __name__ == "__main__":
    unittest.main()
