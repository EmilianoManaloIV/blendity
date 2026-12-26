# SPDX-License-Identifier: GPL-2.0-or-later
"""CPU checks for the Blender comparison worker, without loading the add-on."""
from array import array
from copy import deepcopy
from hashlib import sha256
import json
from pathlib import Path
import struct
import sys
from tempfile import TemporaryDirectory
from types import ModuleType, SimpleNamespace as NS
import unittest
from unittest.mock import Mock, patch

package = ModuleType("capture1120")
package.__path__ = [str(Path(__file__).resolve().parents[4] / "bridges/blender/blendity_livelink")]
with patch.dict(sys.modules, {package.__name__: package}):
    from capture1120 import compare_capture as worker, look


def request(**changes):
    q = dict(profile="BlenderCycles", hardware="cpu1", scene="mansion", revision="rev1",
             camera="door", pose="eye1", frame=42, time_us=1750000, seed=0, width=4,
             height=4, crop=[1, 0, 2, 2], eye="Right", projection="Perspective",
             near_m=0.125, far_m=400, lens=50, sensor_mm=36, pixel_aspect=0.5,
             shift_x=-0.1, shift_y=0.25, exposure_ev=-2, view="standard", samples=16)
    q.update(changes)
    return q


def scene():
    return NS(render=NS(image_settings=NS(), use_border=True), cycles=NS(film_exposure=2, use_sample_subset=True),
              eevee=NS(),
              view_settings=NS(exposure=3), display_settings=NS())


class Profiles(unittest.TestCase):
    def test_incomplete_or_unsupported_requests_fail_before_render(self):
        for key in request():
            q = request()
            del q[key]
            with self.subTest(missing=key), self.assertRaises(ValueError):
                look.validate(q)
        for change in [dict(crop=c) for c in ([-1, 0, 1, 1], [0, 3, 1, 2], [3, 0, 2, 1],
                                              [0, 0, 0, 1], [False, 1, 1, 1])] + [
            dict(bloom=True), dict(profile="Unknown"), dict(eye="Both"), dict(view="Raw"),
            dict(near_m=400), dict(lens=0), dict(projection="Orthographic"), dict(pixel_aspect=0),
            dict(world=[1, float("nan"), 0]), dict(mist=dict(start=0, depth=0, color=[1]*3)),
            dict(exposure_ev=float("inf")), dict(samples=True), dict(pose=""),
        ]:
            with self.subTest(change=change), self.assertRaises(ValueError):
                look.validate(request(**change))

    def test_horizontal_camera_and_locked_exposure_for_each_engine(self):
        for q, engine, view in [
            (request(seed=37), "CYCLES", "Standard"),
            (request(profile="BlenderEevee", projection="Orthographic", sensor_mm=0,
                     lens=8, pixel_aspect=2, view="agx"), "BLENDER_EEVEE", "AgX"),
        ]:
            with self.subTest(engine=engine):
                look.validate(q)
                s, camera = scene(), NS(dof=NS(use_dof=True))
                look.configure(s, camera, q)
                r = s.render
                self.assertEqual(r.engine, engine)
                self.assertEqual(r.pixel_aspect_x / r.pixel_aspect_y, q["pixel_aspect"])
                self.assertFalse(r.use_border)
                self.assertEqual(camera.sensor_fit, "HORIZONTAL")
                self.assertEqual((camera.clip_start, camera.clip_end), (0.125, 400))
                self.assertEqual((camera.shift_x, camera.shift_y), (-0.1, 0.25))
                self.assertFalse(camera.dof.use_dof)
                self.assertEqual(s.display_settings.display_device, "sRGB")
                self.assertEqual(s.view_settings.view_transform, view)
                self.assertEqual((s.view_settings.exposure, s.view_settings.gamma), (-2, 1))
                if engine == "CYCLES":
                    self.assertEqual((camera.type, camera.lens, camera.sensor_width), ("PERSP", 50, 36))
                    self.assertEqual((s.cycles.seed, s.cycles.samples), (37, 16))
                    self.assertEqual(s.cycles.film_exposure, 1)
                    self.assertFalse(s.cycles.use_sample_subset)
                    self.assertEqual(s.cycles.use_layer_samples, "IGNORE")
                else:
                    self.assertEqual((camera.type, camera.ortho_scale), ("ORTHO", 8))
                    self.assertEqual(s.eevee.taa_render_samples, 16)

    def test_blender_clamping_exposure_cannot_silently_change_the_pair(self):
        class LimitedView:
            exposure = property(lambda self: 0, lambda self, value: None)

        s = scene()
        s.view_settings = LimitedView()
        with self.assertRaisesRegex(ValueError, "exposure"):
            look.configure(s, NS(dof=NS()), request())


class Layers(list):
    def __getitem__(self, key):
        return next(layer for layer in self if layer.name == key)


def staged():
    bpy = Mock(app=NS(background=True, version=(5, 2, 0)))
    eye = Mock()
    eye.name, eye.type = "eye", "CAMERA"
    eye.evaluated_get.return_value.matrix_world = [[1, 0, 0, 1], [0, 1, 0, 0],
                                                   [0, 0, 1, 0], [0, 0, 0, 1]]
    source = scene()
    source.camera = eye
    source.objects = {eye.name: eye}
    source.frame_current, source.frame_subframe = 42, 0
    source.unit_settings = NS(scale_length=1)
    source.world, source.compositing_node_group = "sky", "authored"
    source.view_layers = Layers([NS(name="A", use=True, cycles=NS()), NS(name="B", use=True)])
    source.timeline_markers = ["cut"]
    source.collection = NS(objects=NS(link=Mock()))
    source.animation_data_clear = Mock()
    source.name = "Stage"

    def copy_scene():
        duplicate = deepcopy(source)
        duplicate.name = "Copy"
        return duplicate

    source.copy = copy_scene
    bpy.context.scene, bpy.context.view_layer = source, source.view_layers["A"]
    bpy.data.cameras.new.side_effect = lambda name: NS(dof=NS())
    bpy.data.objects.new.side_effect = lambda name, data: NS(data=data)
    bpy.data.images = [Mock(type="IMAGE", name="Render Result"), Mock(type="RENDER_RESULT")]
    return bpy, source, eye


class Capture(unittest.TestCase):
    def test_explicit_world_overrides_layer_only_on_disposable_copy(self):
        bpy, source, eye = staged()
        source.view_layers["A"].world_override = "local"
        background = NS(type="BACKGROUND", inputs={"Color": NS(), "Strength": NS()})
        bpy.data.worlds.new.return_value = NS(node_tree=NS(nodes=[background]))
        with worker._stage(bpy, source, eye, request(world=[1, 0, 0])) as (temp, _, _):
            self.assertIsNone(temp.view_layers["A"].world_override)
            self.assertIs(temp.world, bpy.data.worlds.new.return_value)
            self.assertEqual(background.inputs["Color"].default_value, (1, 0, 0, 1))
        self.assertEqual(source.view_layers["A"].world_override, "local")
        bpy.data.worlds.remove.assert_called_once()

    def test_wrong_staged_frame_stops_before_creating_a_render_scene(self):
        bpy, source, eye = staged()
        with TemporaryDirectory() as root, patch.dict(sys.modules, {"bpy": bpy}):
            with self.assertRaises(ValueError):
                worker.capture(source, eye, request(frame=43), Path(root) / "capture")
            self.assertEqual(list(Path(root).iterdir()), [])
        bpy.ops.render.render.assert_not_called()
        bpy.data.cameras.new.assert_not_called()

    def test_incomplete_nonfinite_and_transparent_frames_fail(self):
        for pixel in ([float("nan"), 1, 0, 1], [0, 1, 0, 0.5], [1, 1, 1]):
            with self.subTest(pixel=pixel), self.assertRaises(ValueError):
                worker._rgb(array("f", pixel * 16), request(), True)

    def test_cancel_then_retry_preserves_scene_and_publishes_one_pair(self):
        bpy, source, eye = staged()
        render = bpy.ops.render.render
        render.side_effect = [{"CANCELLED"}, {"FINISHED"}]
        # Bottom row starts at pixel 0. The top middle two pixels are 13 and 14.
        linear = array("f", [v for i in range(16) for v in (i, -0.5, 2, 1)])
        display = array("f", [v for i in range(16) for v in (i / 255, 1, 0, 1)])

        def read(api, path, q, is_linear):
            return worker._rgb(linear if is_linear else display, q, is_linear)

        with TemporaryDirectory() as root, patch.dict(sys.modules, {"bpy": bpy}), \
                patch.object(worker, "_read", read):
            target = Path(root) / "capture"
            with self.assertRaises(RuntimeError):
                worker.capture(source, eye, request(), target)
            self.assertEqual(list(Path(root).iterdir()), [])
            self.assertEqual(bpy.data.scenes.remove.call_count, 1)
            worker.capture(source, eye, request(), target)
            bpy.data.images[0].save_render.assert_not_called()
            bpy.data.images[1].save_render.assert_called_once()
            data = json.loads((target / "destination.json").read_text())
            compare = json.loads((target / "compare.json").read_text())
            self.assertFalse(compare["has_depth"])
            self.assertEqual(compare["frames"]["Linear"], dict(data["Linear"], color_space="linear-sRGB"))
            self.assertEqual(compare["frames"]["Display"], data["Display"])
            indices = (13, 14, 9, 10)
            for output, payload, space, view in [
                ("Linear", b"".join(struct.pack("<fff", i, -0.5, 2) for i in indices), "Rec709", "identity"),
                ("Display", bytes(v for i in indices for v in (i, 255, 0)), "sRGB", "standard"),
            ]:
                self.assertEqual((target / f"destination.{output}.rgb").read_bytes(), payload)
                record = data[output]
                self.assertEqual(record["image"], sha256(payload).hexdigest())
                self.assertEqual((record["color_space"], record["view"]), (space, view))
                for field in ("frame", "eye", "pose", "crop", "exposure_ev", "profile"):
                    self.assertEqual(record[field], request()[field])
            with self.assertRaises(FileExistsError):
                worker.capture(source, eye, request(exposure_ev=1), target)
            self.assertEqual(json.loads((target / "destination.json").read_text()), data)
        self.assertEqual(render.call_count, 2)
        for group in (bpy.data.scenes, bpy.data.objects, bpy.data.cameras):
            self.assertEqual(group.remove.call_count, 2)
        self.assertIs(source.camera, eye)
        self.assertEqual((source.world, source.compositing_node_group), ("sky", "authored"))
        self.assertEqual(source.timeline_markers, ["cut"])
        self.assertTrue(all(layer.use for layer in source.view_layers))
        self.assertTrue(source.render.use_border)
        self.assertEqual(source.view_settings.exposure, 3)
