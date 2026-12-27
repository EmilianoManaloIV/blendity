# SPDX-License-Identifier: GPL-2.0-or-later
"""CPU fixtures. Run with Python plus NumPy, without loading the add-on or bpy."""
import json
from pathlib import Path
import struct
import sys
from types import SimpleNamespace as NS
import unittest

import numpy as np

sys.path.insert(0, str(Path(__file__).resolve().parents[4] / "bridges/blender/blendity_livelink"))
from glb import MeshData
import mesh_assets as assets


def fixture(case="valid"):
    views, accessors, primitives, binary = [], [], [], bytearray()

    def add(rows, kind="VEC3", component=5126):
        data = np.asarray(rows, dtype="<f4" if component == 5126 else "<u4").tobytes()
        views.append(dict(buffer=0, byteOffset=len(binary), byteLength=len(data)))
        binary.extend(data)
        accessors.append(dict(bufferView=len(views)-1, componentType=component, count=len(rows), type=kind))
        return len(accessors)-1

    rigged = case != "joined"
    if rigged:
        bind = add([np.eye(4).ravel()], "MAT4")
    for i, ids in enumerate(([0, 1, 2], [0, 2, 3])):
        pos = [(0, 0, 0), (1, 0, 0), (1, 1, 0), (0, 1, 0)]
        at = dict(POSITION=add([pos[v] for v in ids]), _VERT=add(ids, "SCALAR"),
                  NORMAL=add([(0, i, 1-i)] * 3), TEXCOORD_0=add([(0, 0)] * 3, "VEC2"))
        if rigged:
            at["WEIGHTS_0"] = add([(1, 0, 0, 0)] * 3, "VEC4")
            at["JOINTS_0"] = add([(0,)*4]*3, "VEC4", 5125)
        if case != "legacy" and not (i and case == "partial"):
            uv = [[.25, .75], [.25, .25], [.75, .75]]
            if i:
                uv[0][0] = .875
            if case == "nan":
                uv[1][1] = np.nan
            at["TEXCOORD_1"] = add(uv, "VEC2")
            if case == "short":
                views[-1]["byteLength"] -= 4
        indices = [0, 1, 2, 0, 0, 1] if not i else [2, 1, 0]
        if case == "index":
            indices[0] = 3
        primitive = dict(attributes=at, indices=add(indices, "SCALAR", 5125))
        if rigged:
            primitive["targets"] = [dict(POSITION=add([(1, 0, 0)]*3))]
        primitive["extras"] = dict(slot=i+2 if rigged else 0)
        primitives.append(primitive)
    doc = dict(asset=dict(version="2.0"), buffers=[dict(byteLength=len(binary))],
               meshes=[dict(primitives=primitives)])
    if rigged:
        doc["skins"] = [dict(inverseBindMatrices=bind)]
    doc.update(accessors=accessors, bufferViews=views)
    data = json.dumps(doc).encode()
    data += b" " * (-len(data) % 4)
    return (struct.pack("<4s4I", b"glTF", 2, 28+len(data)+len(binary), len(data), 0x4E4F534A)
            + data + struct.pack("<II", len(binary), 0x004E4942) + binary)


class Mesh(dict):
    library = shape_keys = None
    materials = ()
    users = 1
    is_editmode = False


class MeshTests(unittest.TestCase):
    def test_corners(self):
        md = MeshData(fixture(), 4)
        eq = np.testing.assert_array_equal
        eq(md.loops, [0, 1, 2, 3, 2, 0])
        eq(md.slots, [2, 3])
        eq(md.normals[[0, 5]], [[0, 0, 1], [0, 1, 0]])
        eq(md.targets[0], [(1, 0, 0)]*4)
        eq(md.joints, np.zeros((4, 4)))
        eq(md.weights[:, 0], np.ones(4))
        eq(md.inverse_binds[0], np.eye(4).ravel())
        eq(md.uv, np.zeros((6, 2)))
        out = {}

        class Layers(list):
            active_index = 0

            def new(self, name, do_init):
                self.active_index = 1
                out["name"] = name
                return NS(uv=NS(foreach_set=out.__setitem__))

        me = NS(users=0, library=None, loops=md.loops, attributes={}, uv_layers=Layers(["UVMap"]))
        assets.write_uv2(me, md)
        self.assertEqual(out["name"], "Blendity UV2")
        self.assertEqual(me.uv_layers.active_index, 0)
        eq(out["vector"].reshape(-1, 2), [[.25, .25], [.25, .75], [.75, .25],
                                         [.75, .25], [.25, .75], [.875, .25]])
        eq(md.uv2[0], [.25, .75])
        me.users = 2
        with self.assertRaises(ValueError):
            assets.write_uv2(me, md)

    def test_legacy(self):
        md = MeshData(fixture("legacy"), 4)
        self.assertIsNone(md.uv2)
        assets.write_uv2(None, md)

    def test_rejection(self):
        for case in ("partial", "short", "nan", "index"):
            with self.subTest(case=case), self.assertRaises(ValueError):
                MeshData(fixture(case), 4)

    def test_reopen_replay_and_deform(self):
        obj = NS(data=Mesh(), modifiers=[], material_slots=[])
        msg, att = dict(verts=4, topology=1), fixture()
        assets.remember(obj, msg, att)
        obj.data = Mesh(json.loads(json.dumps(obj.data)))
        self.assertTrue(assets.preserve_existing(obj, msg, att))
        self.assertFalse(assets.preserve_existing(obj, dict(msg, shapes=["key"]), att))
        class Points(list):
            def foreach_get(self, name, out):
                out[:] = self[0]

        points = Points([[1, 2, 3]])
        obj.data.shape_keys = NS(key_blocks=[NS(name="Local", data=points)])
        self.assertTrue(assets.preserve_existing(obj, msg, b"changed"))
        assets.remember(obj, msg, att)
        points[0][0] = 9
        self.assertTrue(assets.preserve_existing(obj, msg, b"changed"))
        obj.data.shape_keys = None
        assets.remember(obj, msg, att)
        assets.deformed(obj)
        self.assertFalse(assets.preserve_existing(obj, msg, att))
        obj.data.users = 2
        self.assertTrue(assets.preserve_deform(obj))
        self.assertTrue(assets.preserve_existing(obj, msg, att))
        obj.data.users = 1

        class Material(dict):
            name_full = "Oak"

        original = Material(blendity_key=3)
        obj.data.materials = [original]
        assets.remember_materials(obj)
        self.assertFalse(assets.preserve_materials(obj))
        obj.material_slots.append(NS(link="OBJECT"))
        self.assertTrue(assets.preserve_materials(obj))
        obj.material_slots.clear()
        duplicate = Material(original)
        duplicate.name_full = "Oak.001"
        obj.data.materials = [duplicate]
        self.assertTrue(assets.preserve_materials(obj))
        obj.data.materials = [original]
        obj.modifiers.append(NS(type="ARMATURE", name="Rig", object=None))
        self.assertTrue(assets.preserve_deform(obj))
        self.assertTrue(assets.preserve_existing(obj, msg, att))


if __name__ == "__main__":
    unittest.main()
