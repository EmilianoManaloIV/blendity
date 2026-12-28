# SPDX-License-Identifier: GPL-2.0-or-later
"""Verify source and package inventory behavior without launching an editor."""

from contextlib import redirect_stderr, redirect_stdout
import hashlib
import io
import json
import os
from pathlib import Path
import subprocess
import sys
import tempfile
import unittest
from unittest.mock import patch

HERE = Path(__file__).resolve().parent
ROOT = HERE.parents[2]
sys.path.insert(0, str(ROOT / "tools/artist126/metrics"))
import a126_baseline_pin as baseline


class SourcePins(unittest.TestCase):
    def test_release_source_and_all_bridges_match(self):
        self.assertEqual(
            baseline.verify_source(ROOT),
            {
                "commit": "727fe12adfed8370659e21271e9b94654251219c",
                "version": "1.2.5",
                "bridge_trees": {
                    "unity": "57fcf69492957b78536fc5f1275259f3bfb01ff3",
                    "unreal": "275e44cbe35da3f4250a5fde2a1793332c5aeffa",
                    "godot": "637019732295f3f54cd93ac383c32290990b37b7",
                    "blender": "a97829333a3e428a6e9092b5ce462cc0db3ad7c3",
                },
            },
        )

    def test_source_refuses_changed_version_and_bridge_pin(self):
        with patch.object(baseline, "VERSION", "1.2.6"):
            with self.assertRaisesRegex(baseline.BaselineError, "version: baseline pin mismatch"):
                baseline.verify_source(ROOT)
        with patch.dict(baseline.BRIDGES, blender="0" * 40):
            with self.assertRaisesRegex(baseline.BaselineError, "blender: baseline tree pin mismatch"):
                baseline.verify_source(ROOT)

    def test_source_uses_selected_repository_even_with_inherited_git_directory(self):
        git_dir = subprocess.check_output(
            ["git", "rev-parse", "--absolute-git-dir"], cwd=ROOT, text=True
        ).strip()
        with tempfile.TemporaryDirectory(dir=HERE, prefix="scratch-1156-source-") as folder:
            subprocess.run(["git", "init", "--quiet", folder], cwd=ROOT, check=True)
            result = subprocess.run(
                [sys.executable, "-B", str(ROOT / "tools/artist126/metrics/a126_baseline_pin.py"),
                 "source", "--repo", folder],
                cwd=ROOT, capture_output=True, text=True,
                env={**os.environ, "GIT_DIR": git_dir},
            )
        self.assertEqual(result.returncode, 1, result.stdout)
        self.assertEqual(result.stdout, "")
        self.assertIn("source: local Git object unavailable", result.stderr)
        self.assertNotIn(folder, result.stderr)


class ScratchInventory(unittest.TestCase):
    def setUp(self):
        scratch = tempfile.TemporaryDirectory(dir=HERE, prefix="scratch-1156-")
        self.addCleanup(scratch.cleanup)
        self.folder = Path(scratch.name)
        self.payloads = {role: (role + "\n").encode() for role in baseline.ARTIFACTS}
        self.paths = {role: self.folder / f"opaque-private-{role}" for role in self.payloads}
        for role, path in self.paths.items():
            path.write_bytes(self.payloads[role])

    def inventory_args(self):
        args = ["inventory"]
        for role, path in self.paths.items():
            args.extend([f"--{role}", str(path)])
        return args

    def test_inventory_is_repeatable_and_keeps_artifacts_unchanged(self):
        stdout = io.StringIO()
        with redirect_stdout(stdout):
            self.assertEqual(baseline.main(self.inventory_args()), 0)
        self.assertNotIn("opaque-private", stdout.getvalue())
        report = json.loads(stdout.getvalue())
        self.assertEqual(
            report, {"sha256": {role: hashlib.sha256(data).hexdigest()
                                for role, data in self.payloads.items()}}
        )
        receipt = self.folder / "expected.json"
        for encoding in ("utf-8", "utf-8-sig", "utf-16"):
            with self.subTest(encoding=encoding):
                receipt.write_bytes(stdout.getvalue().encode(encoding))
                self.assertEqual(baseline.inventory_artifacts(self.paths, receipt), report)
        for role, path in self.paths.items():
            self.assertEqual(path.read_bytes(), self.payloads[role])

    def test_inventory_rejects_missing_or_empty_files_without_printing_a_path(self):
        self.paths["godot"].unlink()
        stderr, stdout = io.StringIO(), io.StringIO()
        with redirect_stderr(stderr), redirect_stdout(stdout):
            self.assertEqual(baseline.main(self.inventory_args()), 1)
        self.assertIn("godot", stderr.getvalue())
        self.assertNotIn("opaque-private", stderr.getvalue())
        self.assertEqual(stdout.getvalue(), "")
        self.paths["godot"].touch()
        with self.assertRaisesRegex(baseline.BaselineError, "godot: artifact is empty"):
            baseline.inventory_artifacts(self.paths)

    def test_inventory_rejects_incomplete_arguments_without_printing_a_path(self):
        stderr = io.StringIO()
        with redirect_stderr(stderr), self.assertRaises(SystemExit) as error:
            baseline.main(["inventory", "--opaque-private-input"])
        self.assertEqual(error.exception.code, 2)
        self.assertNotIn("opaque-private-input", stderr.getvalue())

    def test_inventory_rejects_artifact_drift_and_duplicate_manifest_fields(self):
        receipt = self.folder / "expected.json"
        report = baseline.inventory_artifacts(self.paths)
        receipt.write_text(json.dumps(report), encoding="utf-8")
        self.paths["unreal"].write_bytes(b"changed bytes")
        with self.assertRaisesRegex(baseline.BaselineError, "artifact digest mismatch"):
            baseline.inventory_artifacts(self.paths, receipt)
        receipt.write_text('{"sha256": {}, "sha256": {}}', encoding="utf-8")
        with self.assertRaisesRegex(baseline.BaselineError, "duplicate expected manifest field"):
            baseline.inventory_artifacts(self.paths, receipt)


if __name__ == "__main__":
    unittest.main()
