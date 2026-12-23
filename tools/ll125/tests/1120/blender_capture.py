# SPDX-License-Identifier: GPL-2.0-or-later
"""Run only on a disposable factory startup with a Hub Blender slot."""

from array import array
from hashlib import sha256
import json
from pathlib import Path
import sys
from tempfile import TemporaryDirectory
from unittest.mock import patch

import bpy

sys.path.insert(0, str(Path(__file__).resolve().parents[4] / "bridges" / "blender"))
from blendity_livelink import compare_capture as cc


def snapshot(scene):
    tree = scene.compositing_node_group
    return (scene.camera, scene.camera.data.lens, scene.world, scene.world.mist_settings.start,
            tree, tuple(n.name for n in tree.nodes), len(tree.links),
            tuple((layer.name, layer.use, layer.use_pass_mist, layer.world_override) for layer in scene.view_layers),
            scene.render.engine, scene.render.resolution_x, scene.render.filepath,
            scene.view_settings.exposure, scene.render.use_compositing,
            scene.cycles.film_exposure, scene.cycles.use_sample_subset,
            tuple(len(group) for group in (bpy.data.scenes, bpy.data.node_groups, bpy.data.cameras,
                                           bpy.data.objects, bpy.data.worlds)))


def run(profile):
    scene = bpy.context.scene
    original = snapshot(scene)
    q = dict(profile=profile, hardware="fixture", scene="room", revision="r1", camera="door",
             pose="factory", frame=scene.frame_current, time_us=0, seed=0, width=64, height=48,
             crop=[4, 3, 56, 42], eye="Mono", projection="Perspective", near_m=0.1,
             far_m=1000, lens=50, sensor_mm=36, pixel_aspect=1, shift_x=0, shift_y=0,
             exposure_ev=0, view="standard", samples=4, world=[0.125] * 3)
    with TemporaryDirectory() as root:
        def shoot(name, **fields):
            path = Path(root) / name
            pair = cc.capture(scene, scene.camera, dict(q, **fields), path)
            assert snapshot(scene) == original
            assert json.loads((path / "destination.json").read_text()) == pair
            for output, stride in (("Linear", 12), ("Display", 3)):
                payload = (path / f"destination.{output}.rgb").read_bytes()
                assert len(payload) == 56 * 42 * stride
                assert pair[output]["image"] == sha256(payload).hexdigest()
            print(profile, name, pair)
            linear = array("f", (path / "destination.Linear.rgb").read_bytes())
            if sys.byteorder != "little":
                linear.byteswap()
            return linear, (path / "destination.Display.rgb").read_bytes()

        with patch.object(cc, "_render", side_effect=RuntimeError("cancelled")):
            try:
                shoot("base", mist=dict(start=0, depth=1, color=[1, 0, 0]))
            except RuntimeError as error:
                assert str(error) == "cancelled"
            else:
                raise AssertionError("Expected cancellation")
        assert snapshot(scene) == original and not list(Path(root).iterdir())
        linear, display = shoot("base")
        bright, exposed = shoot("bright", exposure_ev=1)
        assert abs(linear[0] - 0.125) < 0.01 and abs(bright[0] - linear[0]) < 0.005
        assert 96 <= display[0] <= 102 and 134 <= exposed[0] <= 140
        fog, _ = shoot("fog", mist=dict(start=0, depth=1, color=[1, 0, 0]))
        center = (21 * 56 + 28) * 3
        assert fog[center] > 0.95 and fog[center + 1] < 0.05
        assert linear[center + 1] > 0.05
        try:
            shoot("base")
        except FileExistsError:
            pass
        else:
            raise AssertionError("Existing evidence was replaced")


if __name__ == "__main__":
    assert bpy.app.background and "--factory-startup" in sys.argv and not bpy.data.filepath
    scene = bpy.context.scene
    scene.compositing_node_group = bpy.data.node_groups.new("Local", "CompositorNodeTree")
    scene.compositing_node_group.nodes.new("CompositorNodeRLayers")
    scene.view_layers.new("Local").use = False
    bpy.context.view_layer.world_override = scene.world
    scene.view_settings.exposure = -2
    scene.cycles.film_exposure = 2
    scene.cycles.use_sample_subset = True
    scene.cycles.sample_subset_length = 1
    scene.world.mist_settings.start = 99
    profiles = ("BlenderCycles",) if "--cpu-only" in sys.argv else ("BlenderCycles", "BlenderEevee")
    scene.cycles.device = "CPU"
    for profile in profiles:
        run(profile)
    print("1120 Blender capture checks passed")
