# SPDX-License-Identifier: GPL-2.0-or-later
"""Offline contract tests only. Fixtures never enter native measurement reports."""
import sys
from types import SimpleNamespace as NS
import json
from pathlib import Path
import tempfile
import unittest
from unittest.mock import MagicMock, Mock, patch

import native127_blender as adapter


class ReceiverTests(unittest.TestCase):
    def setUp(self):
        temp = tempfile.TemporaryDirectory()
        self.addCleanup(temp.cleanup)
        self.root = Path(temp.name)
        package = self.root / "source"
        package.mkdir()
        (package / "__init__.py").write_text("# fixture")
        (self.root / "recovery").mkdir()
        self.env = dict(BLENDITY_MEASURE_BLENDER_BASELINE=str(package),
                        BLENDITY_MEASURE_DEADLINE_NS="9000000000000000000")
        for key, name in (("APPDATA", "Roaming"), ("LOCALAPPDATA", "Local")):
            path = self.root / "profile" / "AppData" / name
            path.mkdir(parents=True)
            self.env[key] = str(path)
        self.receiver = self.enterContext(adapter.receiver(self.root, "baseline",
            dict(path="unused", version="fixture"), "run", self.env))

    def test_stage_preserves_source_and_late_pair_only_in_child_environment(self):
        receiver = self.receiver
        self.env.update(BLENDITY_MEASURE_PAIR="p/b/s", AppData="outside",
                        BLENDER_USER_CACHE="outside")
        process = Mock(pid=5)
        process.poll.return_value = None
        process.wait.return_value = 0
        adapter.write(receiver.folder / "connected.json", dict(run="run", pid=5,
                      version="fixture", settings=receiver.settings(), digest=receiver.hash))
        with patch.object(adapter.subprocess, "Popen", return_value=process) as launch:
            receiver.pair(42100)
        args = launch.call_args.args[0]
        self.assertIn("--factory-startup", args)
        self.assertNotIn("--background", args)
        self.assertEqual(launch.call_args.kwargs["env"]["BLENDITY_MEASURE_PAIR"], "p/b/s")
        env = launch.call_args.kwargs["env"]
        self.assertNotIn("AppData", env)
        self.assertEqual(Path(env["BLENDER_USER_CACHE"]), receiver.folder / "cache")
        for key in ("APPDATA", "LOCALAPPDATA", "BLENDER_USER_CACHE"):
            path = Path(env[key]).resolve(strict=True)
            self.assertTrue(path.is_relative_to(receiver.folder))
            self.assertFalse(any(path.iterdir()))
        self.assertNotEqual(env["APPDATA"], env["LOCALAPPDATA"])
        self.assertNotIn("p/b/s", (receiver.folder / "config.json").read_text())
        (receiver.package / "__init__.py").write_text("changed")
        self.assertNotEqual(adapter.bridge_digest(receiver.package), adapter.bridge_digest(receiver.source))
        self.assertEqual(adapter.bridge_digest(receiver.source), receiver.hash)

    def test_legacy_profile_or_skipped_recovery_observation_blocks_progress(self):
        self.env.update(BLENDITY_MEASURE_PAIR="p/b/s", LOCALAPPDATA=str(self.root))
        with patch.object(adapter.subprocess, "Popen") as launch, self.assertRaisesRegex(ValueError, "LOCALAPPDATA"):
            self.receiver.pair(42100)
        launch.assert_not_called()
        self.receiver.child = Mock()
        self.receiver.child.wait.return_value = 0
        self.receiver.stage = 1
        self.receiver.recovery = dict(disk_cache_bytes=None)
        with self.assertRaisesRegex(ValueError, "skipped Blender"):
            self.receiver.arm("run-1", 10, 0, 0, -1.49)

    def test_empty_disk_never_claims_zero_recovery_bytes(self):
        receiver = self.receiver
        with self.assertRaises(ValueError):
            receiver.recovery_observation()
        assets = dict(meshes=["mesh"], materials=["material"], textures=["texture"])
        for stage in (0, 11):
            receiver.stage = stage
            embedded = dict(index_utf8_bytes=500, recovery_meshes=0)
            row = dict(assets, embedded=embedded, stage=stage, revision=stage + 1, run=receiver.run, verified=True)
            with patch.object(receiver, "_arm"), patch.object(receiver, "wait_visible", return_value=row):
                self.assertEqual(receiver.settled_assets(), assets)
            evidence = receiver.recovery_observation()
            self.assertIsNone(evidence["disk_cache_bytes"])
            self.assertEqual(evidence["cache_root"], str(receiver.root / "recovery"))
            self.assertEqual(evidence["embedded"], embedded)
            self.assertEqual(evidence["stage"], stage)
            self.assertEqual(evidence["run_id"], receiver.run)
            self.assertIs(evidence["verified"], True)

    def test_embedded_index_counts_only_verified_pins(self):
        self.enterContext(patch.dict(sys.modules, {"bpy": MagicMock(), "bpy_extras.view3d_utils": MagicMock()}))
        import wall_frame
        raw = json.dumps(dict(v=1, folders=dict(Recovery={"key": {}}), pins={"key": "pin"}),
                         ensure_ascii=False) + " "
        link = Mock()
        link.applier.collection = {"index": raw}
        link.mirror126.catalog.recovery = {"key": ("backup", 123)}
        mesh = MagicMock()
        mesh.use_fake_user, mesh.users, mesh.name_full = True, 1, "backup"
        mesh.__getitem__.return_value = "pin"
        mesh.vertices, mesh.edges, mesh.polygons, mesh.loops = range(4), range(4), range(1), range(4)
        catalog = Mock(INDEX="index", TAG="tag")
        catalog.scan.return_value = {}, {"key": (mesh, dict(state="recovery", at=123))}
        catalog.eligible.return_value = True
        result = wall_frame.embedded_recovery(link, catalog)
        self.assertEqual(result["index_utf8_bytes"], len(raw.encode()))
        self.assertEqual((result["recovery_meshes"], result["vertices"]), (1, 4))
        link.mirror126.catalog.current.assert_called_once()
        mesh.users = 2
        with self.assertRaises(ValueError):
            wall_frame.embedded_recovery(link, catalog)

    def test_resource_resolution_outside_receiver_is_rejected(self):
        bpy = MagicMock()
        self.enterContext(patch.dict(sys.modules, {"bpy": bpy, "bpy_extras.view3d_utils": MagicMock()}))
        import wall_frame
        bpy.utils.user_resource.return_value = str(self.root)
        with self.assertRaisesRegex(ValueError, "unexpected Blender resource"):
            wall_frame.check_paths(self.receiver.folder)

    def test_wrong_edit_or_expired_slot_never_launches(self):
        with self.assertRaises(ValueError):
            self.receiver.arm("run-1", 10, 0, 0, -1.49)
        self.env["BLENDITY_MEASURE_PAIR"] = "p/b/s"
        self.receiver.deadline = 0
        with patch.object(adapter.subprocess, "Popen") as launch, self.assertRaises(ValueError):
            self.receiver.pair(42100)
        launch.assert_not_called()

    def test_stale_or_incomplete_draw_rejected(self):
        request = dict(stage=1, target=-1.49, token="run-1", run="run", pid=5, previous=2)
        row = dict(request, frame=10, revision=3, visible_x=-1.49, owners=adapter.OWNERS,
                   meshes=["wall"] * 10, materials=["screen"] * 10, textures=["a", "b"])
        adapter.validate(row, request, 9, 2)
        for invalid in (dict(frame=9), dict(token="old"), dict(revision=2), dict(visible_x=-1.5),
                        dict(owners=[10]), dict(textures=[]), dict(materials=[""]), dict(meshes=[])):
            with self.subTest(invalid=invalid), self.assertRaises(ValueError):
                adapter.validate(dict(row, **invalid), request, 9, 2)

    def test_draw_callback_waits_for_final_revision_and_evaluated_vertex(self):
        bpy = MagicMock()
        utils = MagicMock()
        self.enterContext(patch.dict(sys.modules, {"bpy": bpy, "bpy_extras.view3d_utils": utils}))
        import wall_frame
        observer = wall_frame.Observer.__new__(wall_frame.Observer)
        observer.root = self.root
        observer.stage, observer.frame = 1, 0
        observer.area = bpy.context.area
        observer.sock, observer.binding = object(), {"session": "fixture"}
        mirror = Mock(binding=observer.binding)
        observer.link = NS(sock=observer.sock, mirror126=mirror, applier=Mock())
        record = {"stamps": {"mesh": [3, "preview"]}}
        wall = MagicMock()
        wall.name = "Wall 1"
        mirror.check.return_value = record, wall
        vertex = NS(x=-1.50)
        wall.evaluated_get.return_value.data.vertices = [NS(co=vertex)]
        bpy.context.region_data = NS(view_perspective="ORTHO", view_distance=14, view_location=(0, 0, 1.5),
                                     view_rotation=(2**-.5, 2**-.5, 0, 0))
        bpy.context.space_data.shading.type = "WIREFRAME"
        bpy.context.region = NS(width=900, height=600)
        pixel = MagicMock(x=50, y=60)
        utils.location_3d_to_region_2d.return_value = pixel
        adapter.write(self.root / "arm-1.json", dict(previous=2, target=-1.49))
        path = self.root / "frame-1.json"
        with patch.object(wall_frame, "inventory", return_value={"meshes": ["wall"]}):
            observer.draw()
            self.assertFalse(path.exists())
            record["stamps"]["mesh"][1] = "final"
            observer.draw()
            self.assertFalse(path.exists())
            vertex.x = -1.49
            observer.draw()
        self.assertFalse((self.root / "error.json").exists())
        row = json.loads(path.read_text())
        self.assertEqual((row["revision"], row["visible_x"], row["frame"]), (3, -1.49, 3))


if __name__ == "__main__":
    unittest.main()
