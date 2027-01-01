# SPDX-License-Identifier: GPL-2.0-or-later
"""Driver contract checks with process, telemetry and clock isolated."""
from pathlib import Path
import subprocess
import sys
import tempfile
import unittest
from unittest.mock import Mock, patch

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "tools/verification"))
import budgets127_driver as driver
from test_budgets127 import blender_fixture, fixture


class DriverTests(unittest.TestCase):
    def test_one_edit_finishes_before_the_next_and_restores_exactly(self):
        session = Mock()
        expected = [-1.49, -1.50] * 5

        def respond(token, obj, mesh, vertex, x):
            n = session.set_vertex.call_count
            self.assertEqual((token, obj, mesh, vertex, x), (f"id-{n}", 10, 0, 0, expected[n-1]))
            return dict(token=token, verified=True, frame=n, visible_x=x, wire_complete=True,
                        input_ns=n*10+1, visible_ns=n*10+2,
                        chunks=[dict(stream="geometry", bytes=2), dict(stream="geometry", bytes=3)])

        session.set_vertex.side_effect = respond
        with patch.object(driver.time, "monotonic_ns", side_effect=[n*10+i for n in range(1, 11) for i in (0, 3)]):
            updates = driver.edits(session, "id")
        self.assertEqual([e["streams"]["geometry"] for e in updates], [5]*10)

    def test_stale_or_partial_update_stops_dispatch(self):
        for change in (dict(token="other"), dict(verified=False), dict(visible_x=-1.5),
                       dict(synthetic=True), dict(wire_complete=False), dict(input_ns=0)):
            session = Mock()
            event = dict(token="id-1", verified=True, frame=1, visible_x=-1.49, wire_complete=True,
                         input_ns=2, visible_ns=3, chunks=[dict(stream="geometry", bytes=1)])
            session.set_vertex.return_value = {**event, **change}
            with patch.object(driver.time, "monotonic_ns", side_effect=[1, 4]), self.assertRaises(ValueError):
                driver.edits(session, "id")
            session.set_vertex.assert_called_once()

    def test_receiver_assets_count_distinct_ids(self):
        session = Mock()
        session.settled_assets.return_value = dict(meshes=["wall"]*6, materials=["one"], textures=["map"])
        with tempfile.TemporaryDirectory() as temp:
            session.engine = "unity"
            session.recovery_observation.return_value = dict(
                disk_cache_bytes=0, cache_root=temp, bundle_paths=["destination"], bundles=0)
            result = driver.snapshot(session, Path(temp))
            self.assertEqual(result["meshes"], 1)
            self.assertEqual(result["cache_bytes"], 0)
            session.recovery_observation.return_value["bundle_paths"] = []
            with self.assertRaisesRegex(ValueError, "missing Unity"):
                driver.snapshot(session, Path(temp))
            del session.settled_assets.return_value["textures"]
            with self.assertRaises(ValueError):
                driver.snapshot(session, Path(temp))

    @patch.object(driver, "preflight")
    def test_fresh_project_and_cooperative_close_on_failed_readiness(self, check):
        plan, _ = fixture()
        adapter = Mock()
        session = Mock(synthetic=False)
        session.context.return_value = plan["context"]
        session.ready.return_value = 0
        adapter.session.return_value = unittest.mock.MagicMock()
        adapter.session.return_value.__enter__.return_value = session
        child = Mock(pid=77)
        child.poll.return_value = None
        child.wait.return_value = 0
        with tempfile.TemporaryDirectory() as temp, patch.object(driver.subprocess, "Popen", return_value=child) as popen, \
                patch.object(driver.time, "monotonic_ns", return_value=1):
            root = Path(temp) / "trial"
            editor = Path(temp) / "Blendity.exe"
            editor.write_bytes(b"offline only")
            plan["builds"]["baseline"]["editor_sha256"] = driver.digest(editor)
            with self.assertRaisesRegex(ValueError, "interactive"):
                driver.launch(root, plan, "baseline", 1, editor, adapter, {})
            check.assert_called_once_with(adapter)
            session.close_editor.assert_called_once_with(77)
            child.wait.assert_called_once_with(timeout=30)
            self.assertFalse((root / "trial.json").exists())
            self.assertIn("--no-libs", popen.call_args.args[0])
            prefs = (root / "prefs_dir/prefs.txt").read_text()
            self.assertIn("keymap_preset=Blender", prefs)
            self.assertIn("update_check=0", prefs)
            self.assertIn("useraction=user.3|Room 3|select Wall 1", prefs)
            self.assertIn("user.5=Ctrl+Alt+Shift+F5", prefs)
            self.assertEqual(driver.move_keys(-1.49), ("G", "X", "0", ".", "0", "1", "Enter"))
            self.assertEqual(driver.move_keys(-1.50)[2], "-")
            self.assertTrue((root / "project/Assets/Scenes").is_dir())
            self.assertEqual(popen.call_args.kwargs["env"]["BLENDITY_TRASH"], str(root / "trash"))

    def test_idle_uses_current_working_set_before_pairing(self):
        session = Mock()
        session.ready.return_value = 100
        session.pair.side_effect = ValueError("stop before sync")
        row = dict(launch_ns=10)
        with patch.object(driver.time, "monotonic_ns", side_effect=[101, 102, 10000000100]), \
                patch.object(driver.time, "sleep") as wait, \
                patch.object(driver.soak_122, "memory", return_value=(12, 23)), \
                self.assertRaisesRegex(ValueError, "before sync"):
            driver.observe(row, session, Mock(), None)
        wait.assert_called_once()
        self.assertEqual(row["idle_bytes"], 12)

    @patch.object(driver, "preflight")
    def test_alternating_pairs_require_complete_report_before_writing_runs(self, check):
        plan, _ = fixture()
        plan["limits"] = driver.PROPOSED
        with tempfile.TemporaryDirectory() as temp, patch.object(driver, "launch", return_value={}) as launch:
            root = Path(temp) / "series"
            with self.assertRaises(KeyError):
                driver.collect(plan, plan["builds"], None, {}, root, "offline")
            check.assert_called_once_with(None)
            self.assertEqual([c.args[2] for c in launch.call_args_list],
                             ["baseline", "candidate", "candidate", "baseline"]*2 + ["baseline", "candidate"])
            self.assertFalse((root / "runs.json").exists())

    def test_isolation_flag_cannot_authorize_an_adapter_or_create_scratch(self):
        plan, _ = fixture()
        plan["limits"] = driver.PROPOSED
        fake = Mock()
        with tempfile.TemporaryDirectory() as temp, patch.dict(driver.os.environ, BLENDITY_MEASURE_ISOLATED="1"), \
                patch.object(driver.subprocess, "Popen") as spawn:
            root = Path(temp) / "unsafe"
            with self.assertRaisesRegex(ValueError, "joined native127_adapter"):
                driver.collect(plan, {}, fake, {}, root, "flag")
            with self.assertRaisesRegex(ValueError, "joined native127_adapter"):
                driver.launch(root, plan, "baseline", 1, None, fake, {})
            self.assertFalse(root.exists())
            spawn.assert_not_called()
            fake.session.assert_not_called()

    def test_old_adapter_and_denied_reservation_stop_before_writes(self):
        import types
        plan, _ = fixture()
        plan["limits"] = driver.PROPOSED
        adapter = types.ModuleType("native127_adapter")
        adapter.__file__ = str(Path(driver.__file__).with_name("native127_adapter.py"))
        with tempfile.TemporaryDirectory() as temp, patch.dict(sys.modules, native127_adapter=adapter):
            root = Path(temp) / "denied"
            with self.assertRaisesRegex(ValueError, "isolated Windows"):
                driver.collect(plan, {}, adapter, {}, root, "flag")
            adapter.preflight = Mock(side_effect=RuntimeError("unreserved host"))
            with self.assertRaisesRegex(RuntimeError, "unreserved host"):
                driver.collect(plan, {}, adapter, {}, root, "flag")
            self.assertFalse(root.exists())

    def test_each_launch_redirects_both_application_data_folders(self):
        with tempfile.TemporaryDirectory() as temp, patch.dict(driver.os.environ, APPDATA="old", LOCALAPPDATA="old"):
            for side in ("first", "second"):
                root = Path(temp) / side
                root.mkdir()
                env = driver.environment(root)
                for key, part in (("APPDATA", "Roaming"), ("LOCALAPPDATA", "Local")):
                    folder = Path(env[key])
                    self.assertEqual(folder, root / "profile/AppData" / part)
                    self.assertEqual(list(folder.iterdir()), [])
                    (folder / "state").touch()

    def test_expired_close_and_unresponsive_editor_keep_first_error_and_pid(self):
        session = Mock()
        child = Mock(pid=123)
        child.poll.return_value = None
        child.wait.side_effect = subprocess.TimeoutExpired("editor", 30)
        for problem in (TimeoutError("expired"), RuntimeError("focus lost")):
            session.close_editor.side_effect = problem
            original = ValueError("bad readiness")
            with patch.object(sys, "stderr") as stderr:
                driver.shutdown(session, child, original)
            child.wait.assert_called_with(timeout=30)
            self.assertEqual(str(original), "bad readiness")
            notes = str(getattr(original, "__notes__", stderr.write.call_args_list))
            self.assertIn(str(problem), notes)
            self.assertIn("PID 123", notes)
            self.assertIn("still running", notes)
            with self.assertRaises(type(problem)):
                driver.shutdown(session, child, None)

    def test_unreal_disk_evidence_must_match_and_be_nonempty(self):
        with tempfile.TemporaryDirectory() as temp:
            cache = Path(temp)
            session = Mock(engine="unreal")
            evidence = dict(cache_root=temp, disk_cache_bytes=0)
            session.recovery_observation.return_value = evidence
            for count in (0, 3):
                with self.assertRaises(ValueError):
                    driver.recovery(session, cache, dict(cache_bytes=count))
            evidence["disk_cache_bytes"] = 3
            self.assertEqual(driver.recovery(session, cache, dict(cache_bytes=3)), evidence)
            evidence["cache_root"] = str(cache.parent)
            with self.assertRaises(ValueError):
                driver.recovery(session, cache, dict(cache_bytes=3))

    def test_godot_counts_only_the_verified_catalog(self):
        with tempfile.TemporaryDirectory() as temp:
            cache = Path(temp)
            session = Mock(engine="godot")
            session.receiver.cache = cache
            session.receiver.loaded = True
            (cache / ".gdignore").write_bytes(b"ignore")
            with self.assertRaises(ValueError):
                driver.recovery(session, cache, {})
            (cache / "Blendity126").mkdir()
            (cache / "Blendity126/mesh").write_bytes(b"mesh")
            self.assertEqual(driver.recovery(session, cache, {})["disk_cache_bytes"], 4)
            (cache / "unexpected").touch()
            with self.assertRaises(ValueError):
                driver.recovery(session, cache, {})

    def test_blender_retains_both_diagnostics_without_qualifying_disk(self):
        _, runs = blender_fixture()
        row = runs[0]
        session = Mock(engine="blender")
        session.ready.return_value = 100
        session.settled_assets.return_value = dict(meshes=["wall"], materials=["one"], textures=["map"])
        child = Mock()
        child.poll.return_value = None
        with tempfile.TemporaryDirectory() as temp, patch.object(driver, "edits", return_value=row["updates"]), \
                patch.object(driver.time, "monotonic_ns", side_effect=[101, 102, 10000000100]), \
                patch.object(driver.time, "sleep"), patch.object(driver.soak_122, "memory", return_value=(12, 23)), \
                patch.object(driver.budgets, "inventory", side_effect=AssertionError("disk walk")):
            cache = Path(temp) / "recovery"
            cache.mkdir()
            session.recovery_observation.side_effect = [
                dict(row[key]["recovery"], cache_root=str(cache)) for key in ("before", "after")]
            row["launch_ns"] = 10
            for edit in row["updates"]:
                edit["input_ns"] += 100
                edit["visible_ns"] += 100
            driver.observe(row, session, child, cache)
            result = driver.budgets.read(cache.parent / "embedded-recovery.json")
            self.assertEqual((result["before"]["stage"], result["after"]["stage"]), (0, 11))
            self.assertEqual(driver.budgets.trial(row)["cache_growth_bytes"], [-30])
            self.assertIsNone(result["after"]["disk_cache_bytes"])

    def test_blender_embedded_catalog_never_becomes_zero_disk_growth(self):
        with tempfile.TemporaryDirectory() as temp:
            session = Mock(engine="blender")
            session.settled_assets.return_value = dict(meshes=["wall"], materials=["one"], textures=["map"])
            _, runs = blender_fixture()
            evidence = dict(runs[0]["before"]["recovery"], cache_root=temp)
            session.recovery_observation.return_value = evidence
            self.assertEqual(driver.snapshot(session, Path(temp))["cache_bytes"], 180)
            evidence["disk_cache_bytes"] = 0
            with self.assertRaisesRegex(ValueError, "disk substitution"):
                driver.snapshot(session, Path(temp))


if __name__ == "__main__":
    unittest.main()
