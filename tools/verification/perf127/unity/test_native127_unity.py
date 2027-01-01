# SPDX-License-Identifier: GPL-2.0-or-later
"""Offline contract tests. No Unity process, input actions or receiver receipts."""
from pathlib import Path
import tempfile
import unittest
from unittest.mock import Mock, patch

import native127_unity as unity


class UnityAdapter(unittest.TestCase):
    def setUp(self):
        directory = tempfile.TemporaryDirectory()
        self.addCleanup(directory.cleanup)
        self.root = Path(directory.name).resolve()
        self.source = self.root / "package"
        editor = self.source / "Editor"
        editor.mkdir(parents=True)
        (self.source / "package.json").write_text('{"name":"com.blendity.livelink"}')
        (editor / "LiveLinkClient.cs").write_text("static LiveLinkClient()\n        {\n        }")
        (editor / "LiveLinkRecovery.cs").write_text(
            "Environment.GetFolderPath(Environment.SpecialFolder.LocalApplicationData)")
        (self.root / "recovery").mkdir()
        self.env = dict(BLENDITY_MEASURE_DEADLINE_NS=str(2**63),
                        BLENDITY_MEASURE_UNITY_BASELINE=str(self.source))
        self.adapter = unity.receiver(self.root, "baseline", {"version": "2022.3.22f1_hash"}, "run", self.env)

    def test_bridge_copy_isolated_and_versioned(self):
        digest = unity.bridge_digest(self.source)
        with self.adapter as trial:
            self.assertEqual(digest, trial.digest)
            self.assertNotEqual(unity.bridge_digest(trial.package), digest)
            self.assertEqual(unity.bridge_digest(self.source), digest)
            self.assertIn("BLENDITY_UNITY_RECOVERY", (trial.package / "Editor/LiveLinkRecovery.cs").read_text())
            self.assertIn("Held = true", (trial.package / "Editor/LiveLinkClient.cs").read_text())
            self.assertFalse((self.source / "Editor/MeasureRoom.cs").exists())
            with self.assertRaises(ValueError):
                trial.bridge_sha256()

    def test_rejects_cached_and_occupied_projects(self):
        (self.root / "recovery/existing").touch()
        with self.assertRaises(ValueError):
            self.adapter.__enter__()
        with self.assertRaises(FileExistsError):
            unity.stage(self.source, self.root, "2022.3")

    def test_fails_closed_on_different_package(self):
        (self.source / "Editor/LiveLinkClient.cs").write_text("unrecognized")
        with self.assertRaisesRegex(ValueError, "unexpected bridge layout"):
            self.adapter.__enter__()

    def test_late_pair_and_bad_commands_never_launch(self):
        with patch.object(unity.subprocess, "Popen") as launch, self.adapter as trial:
            self.env["BLENDITY_MEASURE_PAIR"] = "p/b/"
            with self.assertRaises(ValueError):
                trial.pair(5000)
            with self.assertRaises(ValueError):
                trial.arm("run-1", 10, 0, 0, -1.49)
            with self.assertRaises(ValueError):
                trial.wait_visible("run-1", 1)
            launch.assert_not_called()

    def test_rejects_stale_wrong_and_unrendered_rows(self):
        row = dict(run="run", pid=10, token="run-1", stage=1, frame=2, rendered=True,
                   synthetic=False, visible_x=-1.49, revision=7)
        def verify(**replace):
            unity.validate(dict(row, **replace), "run", 10, 1, 1, 6, "run-1")
        verify()
        for key, value in dict(run="other", pid=11, token="run-2", stage=True, frame=1,
                               rendered=False, synthetic=True, revision=6, visible_x=-1.50).items():
            with self.subTest(field=key), self.assertRaises(ValueError):
                verify(**{key: value})

    def test_final_inventory_matches_last_edit(self):
        row = dict(run="run", pid=10, token="run-11", stage=11, frame=45, rendered=True,
                   synthetic=False, settled=True, visible_x=-1.5, revision=42,
                   meshes=["m"]*10, materials=["a"]*10, textures=["t"])
        def verify(**replace):
            unity.validate(dict(row, **replace), "run", 10, 11, 44, 42, "run-11")
        verify()
        for key, value in dict(revision=43, meshes=["m"]*9, materials=[], textures=[""], settled=False).items():
            with self.subTest(field=key), self.assertRaises(ValueError):
                verify(**{key: value})


    def test_unity_profile_is_private_cold_and_checked(self):
        env = unity.isolated_environment(self.root, {"APPDATA": "inherited", "LOCALAPPDATA": "inherited"})
        env["BLENDITY_MEASURE_WINDOWS_PROFILE"] = str(self.root)
        row = dict(env, windowsProfile=str(self.root))
        unity.check_profile(row, env)
        for key in ("APPDATA", "LOCALAPPDATA"):
            self.assertFalse(any(Path(env[key]).iterdir()))
            with self.assertRaises(ValueError):
                unity.check_profile(dict(row, **{key: str(self.root)}), env)
        with self.assertRaises(ValueError):
            unity.check_profile(dict(row, windowsProfile=env["USERPROFILE"]), env)
        with self.assertRaises(FileExistsError):
            unity.isolated_environment(self.root, env)

    def test_staged_preferences_are_scoped(self):
        source = self.source / "Editor/LiveLinkProject.cs"
        original = 'EditorPrefs.SetString(key, value); UnityEditor.EditorPrefs.GetString(key);'
        source.write_text(original)
        with self.adapter as trial:
            code = (trial.package / "Editor/LiveLinkProject.cs").read_text()
            self.assertEqual(code, 'TrialPrefs.SetString(key, value); TrialPrefs.GetString(key);')
            self.assertEqual(source.read_text(), original)
            self.assertNotIn("EditorPrefs.SetString(key, Pair)", (trial.package / "Editor/MeasureRoom.cs").read_text())

    def test_no_process_on_failed_host_check_and_no_retained_pair(self):
        host = Mock()
        host.preflight.side_effect = ValueError("untrusted desktop")
        with patch.dict("sys.modules", native127_adapter=host), patch.object(unity.subprocess, "Popen") as launch:
            with self.adapter as trial:
                self.env["BLENDITY_MEASURE_PAIR"] = "project/branch/room"
                with self.assertRaisesRegex(ValueError, "untrusted desktop"):
                    trial.pair(1234)
            launch.assert_not_called()
            self.assertNotIn("BLENDITY_MEASURE_PAIR", self.env)

    def test_verified_zero_and_actual_bundle_bytes(self):
        folder = self.root / "recovery/Blendity/UnityRecovery" / ("a" * 32)
        bundle = folder / ("b" * 32 + ".recovery")
        row = dict(stage=0, bundlePaths=[str(bundle)], bundleSizes=[-1])
        self.assertEqual(unity.recovery(self.root, row)["disk_cache_bytes"], 0)
        folder.mkdir(parents=True)
        bundle.write_bytes(b"abc")
        with self.assertRaises(ValueError):
            unity.recovery(self.root, row)
        row.update(bundleSizes=[3], stage=11)
        self.assertEqual(unity.recovery(self.root, row)["disk_cache_bytes"], 3)
        (folder / "unattributed").touch()
        with self.assertRaises(ValueError):
            unity.recovery(self.root, row)

    def test_no_inventory_or_wrong_backing_store_is_not_zero(self):
        with self.assertRaises(ValueError):
            self.adapter.recovery_observation()
        for paths, sizes in (([], []), ([str(self.root / "foreign")], [-1])):
            with self.assertRaises(ValueError):
                unity.recovery(self.root, dict(stage=0, bundlePaths=paths, bundleSizes=sizes))

    def test_exit_requires_cleanup_receipt_and_retains_initial_error(self):
        with self.assertRaisesRegex(ValueError, "initial error") as caught:
            with self.adapter as trial:
                trial.proc = Mock(pid=42)
                trial.proc.wait.return_value = 0
                raise ValueError("initial error")
        self.assertIn("PID 42", caught.exception.__notes__[0])
        trial.proc.wait.assert_called_once_with(timeout=30)


if __name__ == "__main__":
    unittest.main()
