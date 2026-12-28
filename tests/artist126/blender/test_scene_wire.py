# SPDX-License-Identifier: GPL-2.0-or-later
"""Scene bridge wire checks with Python and NumPy."""
import json
from pathlib import Path
import sys
import unittest
from types import SimpleNamespace

import numpy as np

from scene_fixture import MESH, UV0, UV1, deform, revision_header, room_glb

sys.path.insert(0, str(Path(__file__).resolve().parents[3] / "bridges/blender/blendity_livelink"))
from glb import MeshData
from mesh_assets import bind_generated, deform_positions, mark_generated, may_animate_shapes, owned_data, protect_binding
from stream import Session, Stream


class SceneWireTests(unittest.TestCase):
    def test_shared_corner_indices_keep_two_independent_uv_layers_and_slots(self):
        md = MeshData(room_glb(), MESH["verts"])
        np.testing.assert_array_equal(md.loops, [0, 1, 2, 0, 2, 3])
        np.testing.assert_array_equal(md.slots, [0, 1])
        np.testing.assert_array_equal(md.uv, UV0)
        np.testing.assert_array_equal(md.uv2, UV1)

    def test_legacy_attachment_needs_no_uv2(self):
        self.assertIsNone(MeshData(room_glb(uv2=False), MESH["verts"]).uv2)

    def test_malformed_mesh_and_deform_inputs_fail_validation(self):
        valid = room_glb()
        for att in (valid[:-1], valid + b"\x00", *(room_glb(failure=case) for case in
                                                ("position", "uv", "index", "slot"))):
            with self.subTest(length=len(att)), self.assertRaises(ValueError):
                MeshData(att, MESH["verts"])
        np.testing.assert_equal(deform_positions(deform(2)[1], MESH["verts"])[0, 0], 2)
        for att in (deform(1)[1][:-4], deform(np.nan)[1]):
            with self.assertRaises(ValueError):
                deform_positions(att, MESH["verts"])

    def test_incomplete_packet_waits_without_dispatching(self):
        wire = Stream()
        valid = room_glb()
        wire.feed(('{"t":"mesh","bin":%d}\n' % len(valid)).encode() + valid[:-1])
        self.assertIsNone(wire.next_message())
        wire.feed(valid[-1:])
        self.assertEqual(wire.next_message(), ({"t": "mesh", "bin": len(valid)}, valid))

    def test_saved_mesh_binding_survives_reopen_and_protects_local_copies(self):
        class Mesh(dict):
            library = override_library = None

        class Object(dict):
            pass

        obj = Object()
        obj.data = Mesh()
        obj.data.name_full = "Room"
        mark_generated(obj.data)
        bind_generated(obj)
        saved = json.loads(json.dumps([obj, obj.data]))

        reopened = Object(saved[0])
        reopened.data = Mesh(saved[1])
        reopened.data.name_full = "Room"
        self.assertTrue(owned_data(reopened))
        self.assertFalse(protect_binding(reopened))

        copied = Mesh(reopened.data)
        copied.name_full = "Room.001"
        reopened.data = copied
        self.assertFalse(owned_data(reopened))
        self.assertTrue(protect_binding(reopened))

        copied.name_full = "Room"
        copied.library = object()
        self.assertFalse(owned_data(reopened))
        self.assertTrue(protect_binding(reopened))

    def test_scalar_shape_guard_never_reads_shape_coordinates(self):
        class Shape:
            def __init__(self, name):
                self.name = name

            @property
            def data(self):
                raise AssertionError("scalar weight delivery traversed shape coordinates")

        class Mesh(dict):
            library = override_library = None
            users = 1
            is_editmode = False

        class Object(dict):
            pass

        obj = Object()
        obj.data = Mesh(blendity_mesh_shapes_126='["Basis", "Raise"]')
        obj.data.shape_keys = SimpleNamespace(key_blocks=[Shape("Basis"), Shape("Raise")])
        self.assertTrue(may_animate_shapes(obj))
        obj.data.shape_keys.key_blocks[1].name = "Artist key"
        self.assertFalse(may_animate_shapes(obj))
        obj.data.shape_keys.key_blocks[1].name = "Raise"
        obj.data.users = 2
        self.assertFalse(may_animate_shapes(obj))

    def test_unnegotiated_nested_revision_does_not_reach_legacy_dispatch(self):
        class Receiver:
            def apply(self, msg, att):
                received.append(msg["t"])

        received = []
        receiver = Receiver()
        stream = Stream()
        session = Session("test", {})
        final = room_glb()
        for op, revision in [("preview", revision_header("preview")), ("final", revision_header("final")),
                             ("cancel", revision_header("cancel")), ("delete", revision_header("delete")),
                             ("null", None), ("malformed", "preview")]:
            with self.subTest(case=op):
                deleting = op == "delete"
                attachment = b"" if deleting else room_glb(x=6)
                legacy_frame = {"t": "delete", "id": MESH["id"]} if deleting else MESH
                msg = dict(legacy_frame, bin=len(attachment), revision126=revision)
                stream.feed(json.dumps(msg).encode() + b"\n" + attachment)
                with self.assertRaisesRegex(ValueError, "revision126"):
                    session.dispatch(receiver, *stream.next_message())
        self.assertEqual(received, [])
        session.dispatch(receiver, MESH, final)
        self.assertEqual(received, ["mesh"])

    def test_revision126_cannot_alias_the_legacy_mesh_handler(self):
        state = []

        class Receiver:
            def apply(self, msg, att):
                state.append((msg, att))

        session = Session("test", {})
        for msg in (dict(MESH, type="revision126"), {"t": "revision126"}):
            with self.assertRaises(ValueError):
                session.dispatch(Receiver(), msg, room_glb())
        self.assertEqual(state, [])
        session.dispatch(Receiver(), MESH, room_glb())
        self.assertEqual(state, [(MESH, room_glb())])


if __name__ == "__main__":
    unittest.main()
