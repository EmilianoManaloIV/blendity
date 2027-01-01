# SPDX-License-Identifier: GPL-2.0-or-later
"""Offline controls only. No process or native measurement is started."""
from pathlib import Path
import sys
import tempfile
import unittest
from unittest.mock import Mock, patch

import native127_godot as adapter


class Isolation(unittest.TestCase):
    def test_requires_shared_preflight_and_matching_profile_and_deadline(self):
        env = dict(BLENDITY_MEASURE_WINDOWS_PROFILE="reserved", BLENDITY_MEASURE_DEADLINE_NS="1")
        host = Mock()
        with patch.dict(sys.modules, native127_adapter=host), patch.dict(adapter.os.environ, env):
            self.assertEqual(adapter.isolation(adapter.HERE, env), "reserved")
            host.check_profile.assert_called_once_with(adapter.HERE, env)
            for key in env:
                with self.assertRaisesRegex(ValueError, "reservation"):
                    adapter.isolation(adapter.HERE, dict(env, **{key: "different"}))
            host.preflight.return_value = False
            with self.assertRaisesRegex(ValueError, "reservation"):
                adapter.isolation(adapter.HERE, env)


class Controls(unittest.TestCase):
    def setUp(self):
        temp = tempfile.TemporaryDirectory(dir=adapter.HERE)
        self.addCleanup(temp.cleanup)
        base = Path(temp.name)
        self.source = base / "addon"
        self.source.mkdir()
        for name in ("link_client", "project_sync", "link_glb"):
            (self.source / (name + ".gd")).write_text("# offline input")
        self.root = base / "trial"
        (self.root / "recovery").mkdir(parents=True)
        self.env = {"BLENDITY_MEASURE_GODOT_BASELINE": str(self.source),
                    "BLENDITY_MEASURE_DEADLINE_NS": "1"}
        self.env["BLENDITY_MEASURE_WINDOWS_PROFILE"] = "offline-reservation"
        guard = patch.object(adapter, "isolation", return_value="offline-reservation")
        self.guard = guard.start()
        self.addCleanup(guard.stop)
        self.session = adapter.receiver(self.root, "baseline", {}, "unit", self.env)

    def test_staging_is_private_and_late_pairing_is_observed(self):
        with patch.object(adapter.subprocess, "Popen") as launch, self.session as s:
            self.env["BLENDITY_MEASURE_PAIR"] = "p/b/s"
            self.assertEqual(s.env["BLENDITY_MEASURE_PAIR"], "p/b/s")
            self.assertEqual(adapter.digest(s.entries), adapter.bridge_digest(self.source))
            (self.source / "link_glb.gd").write_text("changed")
            self.assertNotEqual(adapter.digest(s.entries), adapter.bridge_digest(self.source))
            self.assertEqual(adapter.digest(s.entries), adapter.bridge_digest(s.project / "addons/blendity_livelink"))
            with self.assertRaisesRegex(ValueError, "attested"):
                s.bridge_sha256()
            with self.assertRaisesRegex(ValueError, "slot"):
                s.pair(1234)
            launch.assert_not_called()

    def test_dirty_cache_is_refused_before_staging(self):
        (self.root / "recovery/old").touch()
        with self.assertRaisesRegex(ValueError, "fresh"):
            self.session.__enter__()
        self.assertFalse(self.session.project.exists())

    def test_wrong_route_or_unarmed_wait_never_starts_input(self):
        with self.session as s:
            s.started = True
            for route in [(11, 0, 0, -1.49), (10, 0, 1, -1.49), (10, 0, 0, -1.50)]:
                with self.assertRaisesRegex(ValueError, "unexpected"):
                    s.arm("x", *route)
            with self.assertRaisesRegex(ValueError, "unarmed"):
                s.wait_visible("x", 1)
            self.assertFalse(list(s.events.glob("request-*")))

    def test_stale_incomplete_and_malformed_input_rejected(self):
        # Parser fixtures only, never written to evidence directories.
        fixture = dict(run="unit", step="edit1", revision="8", frame=4, x=-1.49,
                       meshes=["m"] * 10, materials=["a"] * 10, textures=["t"] * 2)
        def parse(**change):
            return adapter.validate(fixture | change, "unit", "edit1", 3, 7, -1.49)
        self.assertEqual(parse(), 8)
        for invalid in (dict(frame=3), dict(run="other"), dict(revision="7"), dict(step="edit2"),
                        dict(revision="08"), dict(revision=str(2**64)), dict(x=-1.50),
                        dict(x=float("nan")), dict(meshes=["m"] * 9), dict(materials=[]),
                        dict(textures=["t", ""])):
            with self.subTest(invalid=invalid), self.assertRaises(ValueError):
                parse(**invalid)

    def test_denied_host_cannot_stage_receiver(self):
        self.guard.side_effect = RuntimeError("unreserved host")
        with self.assertRaisesRegex(RuntimeError, "unreserved"):
            self.session.__enter__()
        self.assertFalse(self.session.project.exists())

    def test_live_catalog_is_required_and_rechecked(self):
        s = self.session
        with self.assertRaisesRegex(ValueError, "missing live"):
            s.recovery_observation()
        s.user = s.cache / "app_userdata/test"
        scope = "a" * 32
        key = "Meshes/" + "b" * 64 + "-1.bin"
        path = s.user / "Blendity126" / scope / key
        path.parent.mkdir(parents=True)
        (s.user / ".gdignore").touch()
        s.loaded = {"link_client.gd": "offline"}
        s.process = Mock()
        s.process.poll.return_value = None
        s.catalog = dict(scope=scope, files={})
        with self.assertRaisesRegex(ValueError, "empty"):
            s.recovery_observation()
        path.write_bytes(b"abc")
        s.catalog["files"][key] = dict(size=3, digest=adapter.hashlib.sha256(b"abc").hexdigest())
        self.assertEqual(s.recovery_observation(), dict(cache_root=str(s.cache), disk_cache_bytes=3, catalog_files=1))
        path.write_bytes(b"xyz")
        with self.assertRaisesRegex(ValueError, "content"):
            s.recovery_observation()
        path.unlink()
        with self.assertRaisesRegex(ValueError, "content"):
            s.recovery_observation()
        path.with_suffix(".part").touch()
        with self.assertRaisesRegex(ValueError, "invalid catalog"):
            s.recovery_observation()

    def test_foreign_and_linked_payloads_are_rejected(self):
        cache = self.session.cache
        user = cache / "private"
        user.mkdir()
        other = cache / "another/Blendity126/file"
        other.parent.mkdir(parents=True)
        other.write_bytes(b"x")
        evidence = dict(scope="a"*32, files={"file": {}})
        with self.assertRaisesRegex(ValueError, "foreign"):
            adapter.catalog_inventory(cache, user, evidence)
        other.unlink()
        (user / "link").hardlink_to(self.source / "link_client.gd")
        with self.assertRaisesRegex(ValueError, "unexpected recovery"):
            adapter.catalog_inventory(cache, user, evidence)
        with self.assertRaisesRegex(ValueError, "unexpected Godot"):
            adapter.catalog_inventory(cache, self.source, evidence)

    def test_cleanup_waits_after_failed_stop_and_preserves_original_error(self):
        s = self.session
        s.process = Mock(pid=123)
        s.process.poll.return_value = None
        s.process.wait.side_effect = TimeoutError("still open")
        s._write = Mock(side_effect=OSError("stop failed"))
        original = ValueError("measurement failed")
        s.__exit__(ValueError, original, None)
        s.process.wait.assert_called_once_with(timeout=10)
        self.assertIn("PID 123", str(original.__notes__))
        self.assertIn("still open", str(original.__notes__))
        self.assertIn("stop failed", str(original.__notes__))

    def test_production_hook_reads_drawn_surface_and_final_lane(self):
        script = (adapter.HERE / "observe.gd").read_text()
        for evidence in ("RenderingServer.frame_post_draw.connect(observe)", "wall.mesh.surface_get_arrays",
                         "glb.vertex_of", "-points[i].x", "is_position_in_frustum", "Engine.get_frames_drawn()",
                         "Sync.RECORDS", 'lane.get("op") != "final"', "Sync.newer(revision, last_revision)",
                         "client.project.display.active", "Sync.owned", "get_active_material", "client.auto_connect = false"):
            self.assertIn(evidence, script)
        self.assertNotIn("request.target", script)


if __name__ == "__main__":
    unittest.main()
