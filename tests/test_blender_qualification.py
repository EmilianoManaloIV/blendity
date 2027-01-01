# SPDX-License-Identifier: GPL-2.0-or-later
"""Offline paired Blender checks. Run with Blender's Python and NumPy."""
import json
from pathlib import Path
import sys
from types import SimpleNamespace as NS
import unittest
from unittest.mock import Mock, patch

ROOT = Path(__file__).resolve().parents[1]
sys.path[:0] = [str(ROOT / path) for path in ("bridges/blender", "tests/artist126/blender",
                                               "tests/artist126/syncblender")]
import test_sync126 as fixture
from test_lighting_files import Images

EXR = b"\x76\x2f\x31\x01"
JPEG = b"\xff\xd8\xff"


class Decoded(Images):
    def load(self, path, check_existing):
        image = super().load(path, check_existing)
        image.is_float = path.endswith(".exr")
        image.colorspace_settings.name = "Linear Rec.709" if image.is_float else "sRGB"
        image.pixels = Mock()
        image.pixels.__len__ = lambda _: 4
        image.pixels.foreach_get.side_effect = lambda out: out.__setitem__(slice(None), [4, -.25, .5, 1])
        return image


class BlenderQualification(unittest.TestCase):
    def setUp(self):
        self.case = fixture.BlenderSync()
        self.addCleanup(self.case.doCleanups)
        self.case.setUp()
        self.snapshot = self.case.bridge._snapshot
        self.bpy = self.case.bpy

    def test_paired_offer_fits_and_falls_back_to_png_for_long_scope(self):
        hello = self.case.sync.hello
        offer = json.loads(hello("Blender", "peer", "p/b/s"))
        self.assertFalse(offer["png126"])
        for key in ("jpeg", "exrzip", "hdr126", "auto127", "enforce127"):
            self.assertIn(key + "=1", offer["ll125"])
        for n in range(80, 129):
            line = hello("Blender", "peer", "/".join(["a" * n] * 3))
            if json.loads(line)["png126"]:
                self.assertLessEqual(len(line), 512)
                self.assertNotIn("hdr126", json.loads(line)["ll125"])
                break
        else:
            self.fail("No compatibility fallback")

    def test_float_overlay_preserves_highlights_and_failure_keeps_previous_material(self):
        case = self.case
        msg = dict(case.texture(), format="exr")
        self.bpy.app.tempdir = ""
        self.bpy.data.images = images = Decoded()
        old = case.obj.data.materials[0]
        case.send(dict(msg, revision126=dict(msg["revision126"], op="preview")), EXR)
        self.assertEqual(list(case.mirror.overlay.data[1]), [4, -.25, .5, 1])
        self.assertFalse(images)
        for bad, payload in ((msg, JPEG), (dict(msg, width=2), EXR), (dict(msg, format="bmp"), EXR)):
            with self.assertRaises(ValueError):
                case.send(bad, payload)
            self.assertIs(old, case.obj.data.materials[0])
            self.assertFalse(images)
        case.send(msg, EXR)
        self.assertEqual(images[0].colorspace_settings.name, "Linear Rec.709")
        self.assertIs(case.build.call_args.args[2]["Base Map"], images[0])
        self.assertIsNone(case.mirror.overlay.route)

    def test_jpeg_data_map_is_packed_as_non_color(self):
        images = Decoded()
        msg = dict(format="jpeg", width=1, height=1, non_color=True)
        image = self.case.apply.texture_files.packed_texture(images, "", msg, JPEG, 1)
        self.assertEqual(image.colorspace_settings.name, "Non-Color")
        self.assertEqual(image.packed_file.data, JPEG)
        self.assertFalse(Path(image.filepath).exists())

    def test_wire_modes_preserve_history_across_an_omitted_directive(self):
        case = self.case
        msg = dict(case.texture(), format="jpeg")
        self.bpy.app.tempdir = ""
        self.bpy.data.images = Decoded()
        case.send(dict(msg, import_mode="automatic"), JPEG)
        old = case.target.textures[7]
        old.colorspace_settings.name = "Non-Color"
        case.obj.material_slots[0].material = case.obj.data.materials[0]
        header = dict(msg["revision126"], revision="4")
        with self.assertRaises(ValueError):
            case.send(dict(msg, revision126=header, import_mode="bad"), JPEG)
        self.assertIs(case.target.textures[7], old)
        case.send(dict(msg, revision126=header), JPEG)
        self.assertEqual(case.target.textures[7].colorspace_settings.name, "Non-Color")
        self.assertEqual(case.target.textures[7].get("blendity_last_space"), "sRGB")
        case.target.textures[7].colorspace_settings.name = "sRGB"
        case.obj.material_slots[0].material = case.obj.data.materials[0]
        case.send(dict(msg, format="exr", revision126=dict(header, revision="5"), import_mode="automatic"), EXR)
        self.assertEqual(case.target.textures[7].colorspace_settings.name, "Linear Rec.709")

    def test_automatic_preserves_color_choice_enforce_replaces_and_export_only_uses_decoder(self):
        case = self.case
        msg = dict(case.texture(), format="jpeg")
        self.bpy.app.tempdir = ""
        self.bpy.data.images = Decoded()
        case.send(msg, JPEG)
        case.target.textures[7].colorspace_settings.name = "Non-Color"
        for revision, mode, expected in ((4, "automatic", "Non-Color"), (5, "automatic", "Non-Color"),
                                         (6, "enforce", "sRGB")):
            # RNA material slots read directly from the rebound mesh.
            case.obj.material_slots[0].material = case.obj.data.materials[0]
            header = dict(msg["revision126"], revision=str(revision))
            directive = {"importMode": mode} if revision == 4 else {"import_mode": mode}
            case.send(dict(msg, revision126=header, **directive), JPEG)
            self.assertEqual(case.target.textures[7].colorspace_settings.name, expected)
        data = dict(msg, non_color=True, importMode="export_only")
        image = case.apply.texture_files.packed_texture(Decoded(), "", data, JPEG, 7)
        self.assertEqual(image.colorspace_settings.name, "sRGB")
        with self.assertRaises(ValueError):
            case.apply.texture_files.packed_texture(Decoded(), "", dict(data, importMode="bad"), JPEG, 7)

    def test_wire_export_only_keeps_empty_and_managed_images(self):
        case = self.case
        msg = dict(case.texture(), format="jpeg")
        self.bpy.app.tempdir = ""
        self.bpy.data.images = images = Decoded()
        case.send(dict(msg, import_mode="export_only"), JPEG)
        self.assertNotIn(7, case.target.textures)
        self.assertFalse(images)
        header = msg["revision126"]
        case.send(dict(msg, revision126=dict(header, revision="4"), import_mode="automatic"), JPEG)
        old = case.target.textures[7]
        case.obj.material_slots[0].material = case.obj.data.materials[0]
        case.send(dict(msg, revision126=dict(header, revision="5"), import_mode="export_only"), JPEG)
        self.assertIs(case.target.textures[7], old)
        self.assertEqual(list(images), [old])

    def test_disconnected_mirror_cannot_enroll_references(self):
        case = self.case
        with patch.object(self.snapshot, "reference_rows") as capture:
            with self.assertRaises(ValueError):
                case.mirror.reference_rows(case.session, case.target, self.bpy.context)
            capture.assert_not_called()

    def test_evaluated_affine_reference_skips_return_paths_and_copied_identities(self):
        native = fixture.Native
        original, linked, generated, child, copied = objects = [native() for _ in range(5)]
        mesh = NS(vertices=[NS(co=p) for p in [(0, 0, 0), (1, 0, 0), (0, 1, 0)]],
                  loop_triangles=[NS(vertices=(0, 1, 2))], calc_loop_triangles=Mock())
        evaluated = NS(to_mesh=Mock(return_value=mesh), to_mesh_clear=Mock(),
                       matrix_world=((-1, 2, 0, 3), (0, 1, 0, 4), (0, 0, 1, 5), (0, 0, 0, 1)))
        for obj in objects:
            obj.type, obj.mode, obj.data = "MESH", "OBJECT", native()
            obj.parent, obj.users_collection, obj.modifiers = None, [native()], []
            obj.evaluated_get, obj.visible_get = Mock(return_value=evaluated), Mock(return_value=True)
        linked.data = original.data
        generated["blendity_owner126"] = "moved"
        child.parent = generated
        copied.data["blendity_mesh_binding_126"] = "copy"
        self.bpy.data.collections.get.return_value = None
        self.bpy.data.objects, self.bpy.data.meshes = objects, [o.data for o in objects if o is not linked]
        ctx = NS(view_layer=NS(objects=objects), evaluated_depsgraph_get=Mock(),
                 scene=NS(unit_settings=NS(system="METRIC", scale_length=.5),
                          view_layers=[NS(name="Main", objects=["Room"])]))
        rows = lambda: list(self.snapshot.reference_rows(ctx))
        first, second = rows()
        self.assertNotEqual(first["object"], second["object"])
        self.assertEqual(first["asset"], second["asset"])
        self.assertEqual(first["positions"][-3:], [0, 0, -.5])
        self.assertEqual(first["triangles"], [0, 1, 2])
        self.assertEqual(first["world"], [-1, 0, 0, 0, 0, 1, 0, 0, -2, 0, 1, 0, 1.5, 2.5, -2, 1])
        self.assertEqual(first["layers"], ["Main"])
        self.assertEqual(set(first), set("object component asset world positions triangles layers collections visible".split()))
        self.assertEqual(rows(), [first, second])
        mesh.vertices[0].co = (float("nan"), 0, 0)
        self.assertFalse(rows())
        self.assertEqual(evaluated.to_mesh_clear.call_count, 6)
        mesh.vertices[0].co = (0, 0, 0)
        linked.update(original)
        self.assertFalse(rows())
        for obj in objects[2:]:
            obj.evaluated_get.assert_not_called()

    def test_failed_archive_keeps_valid_catalog_and_prior_revision(self):
        case = self.case
        case.start()
        case.obj["blendity_override"] = True
        msg = fixture.packet("delete", 8, dict(t="delete", id=17), "root")
        with self.assertRaises(ValueError):
            case.mirror.revision(case.target, msg, b"")
        self.assertIn(17, case.mirror.catalog.seen)
        self.assertFalse(case.obj.hide_viewport)
        del case.obj["blendity_override"]
        case.send(msg)
        self.assertTrue(case.obj.hide_viewport)
        case.send(fixture.packet("restore", 9, dict(t="restore126", id=17), "root"))
        with self.assertRaises(ValueError):
            case.send(msg)
        self.assertFalse(case.obj.hide_viewport)


if __name__ == "__main__":
    unittest.main()
