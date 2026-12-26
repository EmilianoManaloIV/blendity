# SPDX-License-Identifier: GPL-2.0-or-later
"""Standalone checks for negotiated lighting and isolated texture staging."""
from importlib import import_module
import json
from pathlib import Path
import sys
from tempfile import TemporaryDirectory
from types import SimpleNamespace
import unittest
from unittest.mock import MagicMock, patch

from lighting_fixture import GROUP, HELLO, OWNER, PEER, REFLECTION, lighting, material, png

sys.path.insert(0, str(Path(__file__).resolve().parents[3] / "bridges/blender/blendity_livelink"))
import discovery
import photometry
from stream import Session
import texture_files


class ProbeTests(unittest.TestCase):
    def setUp(self):
        self.obj = {}
        self.link = SimpleNamespace(scene=SimpleNamespace(render=SimpleNamespace(engine="BLENDER_EEVEE")),
                                    _get=lambda oid: self.obj if str(oid) == OWNER else None)
        self.session = Session(PEER, photometry.LL125_HANDLERS)
        self.session.dispatch(self.link, HELLO, b"")

    def send(self, body, revision, **binding):
        result = self.session.dispatch(self.link, lighting(body, revision, **binding), b"")
        self.assertEqual(result, json.loads(self.session.outgoing)["status"] == "applied")
        self.session.outgoing.clear()
        return result

    def test_offer_only_claims_active_probe_metadata_and_fits_existing_hello(self):
        handlers = photometry.LL125_HANDLERS
        self.assertFalse(photometry.offer_features({}))
        self.assertFalse(photometry.offer_features({"lights": (1, object())}))
        other = dict(assets=1, atlas=1, materials=1, edits=1, transport=1, ack=1)
        offer = discovery.hello("Blender 5.2.2", PEER, other | {"lights": 1} | photometry.offer_features(handlers))
        self.assertLess(len(offer), 513)
        self.assertEqual(set(json.loads(offer)["ll125"].split("|")[-1].split(",")),
                         {key + "=1" for key in other | dict(lights=1, probes=1, environment=1, lighting126=1)})

    def test_group_replaces_authored_order_and_compares_destinations(self):
        self.assertTrue(self.send(GROUP, 1))
        saved = json.loads(self.obj["blendity_probe_group"])
        self.assertEqual(saved["positions"], [[-2, 3, 1], [0, -8, 4]])
        self.assertEqual(saved["dering"], GROUP["dering"])
        self.assertFalse(saved["enabled"])
        self.assertNotIn("sh", saved)
        self.assertIn("source SH ignored", saved["status"])
        self.assertIn("bake a local EEVEE Volume", saved["status"])
        self.link.scene.render.engine = "CYCLES"
        self.assertTrue(self.send(GROUP, 2))
        self.assertIn("Cycles path tracing", self.link.status125)
        self.assertTrue(self.send(dict(GROUP, positions=[], sh=[]), 3))
        self.assertEqual(json.loads(self.obj["blendity_probe_group"])["positions"], [])

    def test_bad_stale_or_overridden_group_preserves_last_complete_metadata(self):
        self.assertTrue(self.send(GROUP, 1))
        saved = self.obj["blendity_probe_group"]
        for body in (dict(GROUP, sh=[[0]*27]), dict(GROUP, sh=[[float("nan")]*27]*2),
                     dict(GROUP, sh=[[0]*26]*2), dict(GROUP, positions=[[0, 1, True]]),
                     dict(GROUP, enabled=1), dict(GROUP, dering=dict(mode=2, width=1)),
                     dict(GROUP, retire=True)):
            self.assertFalse(self.send(body, 2))
            self.assertEqual(self.obj["blendity_probe_group"], saved)
        self.assertFalse(self.send(dict(type="probe_group", retire=True), 1))
        with self.assertRaisesRegex(ValueError, "Stale Live Link session"):
            self.send(dict(type="probe_group", retire=True), 2, session="stale")
        self.obj["blendity_override"] = True
        self.assertFalse(self.send(dict(type="probe_group", retire=True), 2))
        photometry.clear_probe_metadata(self.obj)
        self.assertEqual(self.obj["blendity_probe_group"], saved)
        del self.obj["blendity_override"]
        self.assertTrue(self.send(dict(type="probe_group", retire=True), 2))
        self.assertNotIn("blendity_probe_group", self.obj)
        self.assertTrue(self.send(GROUP, 3))
        photometry.clear_probe_metadata(self.obj)
        self.assertNotIn("blendity_probe_group", self.obj)

    def test_rejected_probe_binding_does_not_consume_the_next_revision(self):
        self.assertTrue(self.send(GROUP, 1))
        saved = self.obj["blendity_probe_group"]
        retire = dict(type="probe_group", retire=True)
        for wrong in (dict(peer="different-peer"), dict(scene="different-scene")):
            with self.subTest(binding=wrong), self.assertRaisesRegex(ValueError, "Stale Live Link session"):
                self.send(retire, 2, **wrong)
        self.assertFalse(self.send(retire, 2, owner="18"))
        with self.assertRaisesRegex(ValueError, "Unsupported revision126"):
            self.send(retire, 2, revision126={})
        self.assertFalse(self.session.outgoing)
        self.assertEqual(self.obj["blendity_probe_group"], saved)
        self.assertTrue(self.send(retire, 2))

    def test_reflection_describes_sender_placement_and_capture_settings(self):
        self.assertTrue(self.send(REFLECTION, 3))
        saved = json.loads(self.obj["blendity_probe_reflection"])
        fields = ("global", "projection", "blend_m", "intensity", "mode", "importance",
                  "resolution", "near_m", "far_m", "hdr", "mask")
        self.assertEqual({k: saved[k] for k in fields}, {k: REFLECTION[k] for k in fields})
        self.assertEqual(saved["center"], [-2, -5, 4])
        self.assertEqual(saved["size"], [2, 6, 4])
        self.assertIn("recapture with EEVEE Sphere", saved["status"])
        self.assertFalse(self.send(dict(REFLECTION, far_m=.1), 4))
        self.assertEqual(json.loads(self.obj["blendity_probe_reflection"]), saved)


class Image:
    def __init__(self, path, images):
        self.filepath = path
        self._images = images
        self.name = Path(path).name
        self.colorspace_settings = SimpleNamespace(name="sRGB")
        self.size = (1, 1)
        self.packed_file = None
        self.users = 0
        self.is_dirty = self.use_fake_user = False
        self.library = self.override_library = None
        self.alpha_mode = "STRAIGHT"
        self.source = "FILE"
        self.props = {}

    @property
    def name(self):
        return self._name

    @name.setter
    def name(self, stem):
        suffix = 0
        occupied = {other.name for other in self._images if other is not self}
        self._name = stem
        while self._name in occupied:
            suffix += 1
            self._name = f"{stem}.{suffix:03}"

    @property
    def name_full(self):
        return self.name

    def __setitem__(self, key, value):
        self.props[key] = value

    def get(self, key):
        return self.props.get(key)

    def pack(self):
        self.packed_file = SimpleNamespace(data=Path(self.filepath).read_bytes())


class Images(list):
    def load(self, path, check_existing):
        assert check_existing is False
        image = Image(path, self)
        self.append(image)
        return image

    def get(self, name):
        return next((image for image in self if image.name == name), None)


class TextureTests(unittest.TestCase):
    def test_received_png_is_staged_packed_and_failure_discards_only_candidate(self):
        images = Images()
        pixels = png((255, 64, 0))
        with TemporaryDirectory() as directory:
            out = texture_files.packed_png(images, directory, dict(width=1, height=1, non_color=True), pixels, 10)
            self.assertEqual(list(Path(directory).iterdir()), [])
            self.assertEqual(out.packed_file.data, pixels)
            self.assertEqual(out.props["blendity_texture"], 10)
            self.assertEqual(out.colorspace_settings.name, "Non-Color")
            with self.assertRaisesRegex(ValueError, "dimensions"):
                texture_files.packed_png(images, directory, dict(width=2, height=1), pixels, 10)
            with self.assertRaisesRegex(ValueError, "PNG"):
                texture_files.packed_png(images, directory, {}, b"junk", 10)
            self.assertEqual(list(Path(directory).iterdir()), [])
        self.assertEqual(images, [out])

    def test_external_file_roles_do_not_share_blender_image_color_space(self):
        images = Images()
        with TemporaryDirectory() as directory:
            path = Path(directory) / "source.png"
            path.write_bytes(png((255, 64, 0)))
            display = images.load(str(path), check_existing=False)
            cache, retired = {}, []
            data = texture_files.resolve_external(images, cache, retired, str(path), True)
            self.assertIsNot(display, data)
            self.assertEqual(display.colorspace_settings.name, "sRGB")
            self.assertEqual(data.colorspace_settings.name, "Non-Color")
            self.assertIsNone(data.packed_file)
            self.assertEqual(data.filepath, str(path))
            self.assertIs(texture_files.resolve_external(images, cache, retired, str(path), True), data)
            path.write_bytes(png((0, 0, 255)) + b"changed")
            fresh = texture_files.resolve_external(images, cache, retired, str(path), True)
            self.assertIsNot(fresh, data)
            self.assertEqual(retired, [data])
            data.users = 1
            texture_files.retire_unused(images, cache, {}, retired)
            self.assertIn(data, images)
            data.users = 0
            texture_files.retire_unused(images, cache, {}, retired)
            self.assertNotIn(data, images)
            path.unlink()
            self.assertIsNone(texture_files.resolve_external(images, cache, retired, str(path), True))
            texture_files.retire_unused(images, cache, {}, retired, [fresh, display])
            self.assertEqual(images, [display])
            self.assertFalse(cache)


    def test_switching_external_paths_reclaims_only_clean_unreferenced_images(self):
        images, cache, retired = Images(), {}, []
        with TemporaryDirectory() as directory:
            for filename, protection in (("clean.png", None), ("used.png", "users"),
                                         ("dirty.png", "dirty"), ("packed.png", "packed"),
                                         ("override.png", "override"), ("active.png", None)):
                path = Path(directory) / filename
                path.write_bytes(png((255, 64, 0)))
                image = texture_files.resolve_external(images, cache, retired, str(path), False)
                if protection == "users":
                    image.users = 1
                elif protection == "dirty":
                    image.is_dirty = True
                elif protection == "packed":
                    image.pack()
                elif protection == "override":
                    image["blendity_override"] = True
            prior = [image for image in images if image.name != "active.png"]
            texture_files.retire_unused(images, cache, {}, retired, prior)
            self.assertEqual([image.name for image in images],
                             ["used.png", "dirty.png", "packed.png", "override.png", "active.png"])
            self.assertNotIn("clean.png", [Path(key[0]).name for key in cache])

    def test_missing_map_preserves_the_prior_material_and_discards_partial_loads(self):
        fake_bpy = MagicMock()
        fake_bpy.types = SimpleNamespace(Panel=object, AddonPreferences=object, Operator=object)
        fake_bpy.app.handlers.persistent = lambda f: f
        fake_bpy.path.abspath.side_effect = lambda path: path
        fake_bpy.data.images = Images()
        bridge = Path(__file__).resolve().parents[3] / "bridges/blender"
        with patch.dict(sys.modules, {"bpy": fake_bpy, "mathutils": MagicMock()}), patch.object(
                sys, "path", [str(bridge), *sys.path]):
            apply = import_module("blendity_livelink.apply")
        receiver = apply.Applier.__new__(apply.Applier)
        previous = SimpleNamespace(name="Working material", node_tree=object())
        receiver.materials = {101: previous}
        receiver.textures, receiver.external_images, receiver.material_msgs = {}, {}, {}
        receiver.retired_images = []
        with TemporaryDirectory() as directory:
            source = Path(directory) / "valid.png"
            source.write_bytes(png((255, 64, 0)))
            message = material(101, "Base Map", source, name="Waiting for textures")
            message["maps"]["Normal Map"] = {"path": str(Path(directory) / "missing.png"), "non_color": True}
            with patch.object(apply, "bpy", fake_bpy), patch.object(apply, "build_material") as rebuild:
                receiver.on_material(message, b"")
            rebuild.assert_not_called()
            self.assertIs(receiver.materials[101], previous)
            self.assertEqual(previous.name, "Working material")
            self.assertIn("Normal Map", receiver.status125)
            self.assertEqual(fake_bpy.data.images, [])
            self.assertEqual(receiver.external_images, {})
            self.assertIs(receiver.material_msgs[101], message)


    def test_fresh_applier_reclaims_previous_graph_images_in_both_file_modes(self):
        fake_bpy = MagicMock()
        fake_bpy.types = SimpleNamespace(Panel=object, AddonPreferences=object, Operator=object)
        fake_bpy.app.handlers.persistent = lambda f: f
        fake_bpy.data.images = Images()
        bridge = Path(__file__).resolve().parents[3] / "bridges/blender"
        self.enterContext(patch.dict(sys.modules, {"bpy": fake_bpy, "mathutils": MagicMock()}))
        self.enterContext(patch.object(sys, "path", [str(bridge), *sys.path]))
        apply = import_module("blendity_livelink.apply")

        class Material(dict):
            name = "Working material"
            node_tree = SimpleNamespace(nodes=[])

        previous = Material()

        def adopt(receiver):
            receiver.materials[101] = previous

        def build(mat, gltf, inputs, toon):
            for node in mat.node_tree.nodes:
                node.image.users -= 1
            mat.node_tree.nodes = [SimpleNamespace(type="TEX_IMAGE", image=image) for image in inputs.values()]
            for node in mat.node_tree.nodes:
                node.image.users += 1

        for mock in (patch.object(apply, "bpy", fake_bpy), patch.object(apply, "build_material", build),
                     patch.object(apply.Applier, "_collection"), patch.object(apply.Applier, "_adopt_existing", adopt),
                     patch.object(apply.Applier, "_exclusive_material", return_value=True)):
            self.enterContext(mock)

        with TemporaryDirectory() as directory:
            fake_bpy.app.tempdir = directory
            fake_bpy.path.abspath.side_effect = lambda path: str(Path(directory) / path[2:]) if path.startswith("//") else path
            source = Path(directory) / "available.png"
            pixels = png((255, 64, 0))
            source.write_bytes(pixels)
            message = material(101, "Base Map", "", texture=8, name=previous.name)
            message["maps"]["Normal Map"] = {"path": str(source), "non_color": True}
            texture = dict(t="texture", key=8, width=1, height=1)
            for replay in range(4):
                receiver = apply.Applier(object())
                assert not receiver.textures and not receiver.external_images
                old = set(fake_bpy.data.images)
                receiver.apply(message)
                self.assertEqual(len(fake_bpy.data.images), 2 if replay else 0)
                receiver.apply(texture, pixels)
                self.assertEqual(len(fake_bpy.data.images), 2)
                self.assertFalse(old.intersection(fake_bpy.data.images))
                self.assertEqual(len(previous.node_tree.nodes), 2)
                # Blender can store a project-relative path across save/reopen.
                previous.node_tree.nodes[1].image.filepath = f"//{source.name}"

    def test_pruning_never_removes_copied_relinked_repacked_or_locally_edited_images(self):
        images, cache, retired = Images(), {}, []
        pixels = png((255, 64, 0))
        with TemporaryDirectory() as directory:
            path = Path(directory) / "source.png"
            path.write_bytes(pixels)
            source = texture_files.resolve_external(images, cache, retired, str(path), False)
            copy = images.load(str(path), check_existing=False)
            copy.props.update(source.props)
            source.name += ".renamed"
            external = texture_files.resolve_external(images, cache, retired, str(path), True)
            external.filepath = str(Path(directory) / "artist.png")
            packed = {}
            for key, mutate in (
                    (10, lambda image: setattr(image, "packed_file", None)),
                    (11, lambda image: setattr(image.packed_file, "data", png((0, 64, 255)))),
                    (12, lambda image: setattr(image, "library", object())),
                    (13, lambda image: setattr(image, "override_library", object())),
                    (14, lambda image: setattr(image.colorspace_settings, "name", "Non-Color")),
                    (15, lambda image: setattr(image, "use_fake_user", True)),
                    (16, lambda image: setattr(image, "users", 1))):
                image = texture_files.packed_png(images, directory, dict(name=f"image {key}"), pixels, key)
                mutate(image)
            current = texture_files.packed_png(images, directory, dict(name="current"), pixels, 17)
            packed[17] = current
            clean = texture_files.packed_png(images, directory, dict(name="unused"), pixels, 18)
            texture_files.retire_unused(images, {}, packed, [], list(images))
            self.assertNotIn(clean, images)
            self.assertEqual(len(images), 11)


if __name__ == "__main__":
    unittest.main()
