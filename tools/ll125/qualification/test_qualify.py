"""Synthetic qualification bundles only. No application results."""
import hashlib
import json
from pathlib import Path
import subprocess
import sys
import tempfile
import unittest

import qualify as q

HEAD = "a" * 40
LIVE = "live/Mansion/Unity"


class Qualification(unittest.TestCase):
    def setUp(self):
        folder = tempfile.TemporaryDirectory()
        self.addCleanup(folder.cleanup)
        self.root = Path(folder.name).resolve()
        self.data = q.template()
        self.data.update(revision=HEAD, prepared_by="Hub", signed_by="Audit")
        self.rows = self.data["rows"]
        for name, package in self.data["packages"].items():
            package.update(revision=HEAD, **self.file(name))
        evidence = self.file("results")
        for key, row in self.rows.items():
            row.update(status="pass", revision=HEAD, observation=key + " observed", **evidence)
            if key.startswith("live/"):
                row.update(session="four peers")
            if key.startswith("input/"):
                row.update(source="b"*40, author="writer", tester="engineer", reviewer="reader")

    def file(self, name):
        path = self.root / name
        path.write_bytes(name.encode())
        return dict(report=name, sha256=hashlib.sha256(path.read_bytes()).hexdigest())

    def result(self, sign=True):
        if sign:
            self.data["reviewed_digest"] = self.result(False)["digest"]
        return q.qualify(self.data, self.root, HEAD)

    def test_separate_matrices(self):
        result = self.result()
        self.assertEqual(result["errors"], {})
        self.assertEqual(result["passes"]["live"], 40)
        self.assertEqual(result["passes"]["profile"], 110)
        self.assertEqual(result["passes"]["bake"], 110)

    def test_missing_and_stale_results_even_after_signoff(self):
        del self.rows["native/macOS/ci"]
        self.rows[LIVE]["revision"] = "f"*40
        self.rows["gate/rollback"]["status"] = "skipped"
        self.rows["input/1130"]["tester"] = " WRITER "
        self.data["critical"] = ["lost overrides"]
        self.assertEqual(set(self.result()["errors"]), {
            "native/macOS/ci", LIVE, "gate/rollback", "input/1130", "critical"})

    def test_changed_bundle_needs_review_and_shared_session(self):
        self.result()
        self.rows["live/Mansion/Blender"]["session"] = "later"
        self.assertEqual(set(self.result(False)["errors"]), {"signoff", "live/Mansion/Blender"})

    def test_distinct_packages_and_current_builds(self):
        packages = self.data["packages"]
        packages["full"]["revision"] = "e"*40
        packages["upm"] = packages["unitypackage"]
        self.assertEqual(set(self.result()["errors"]), {"full", "unitypackage"})

    def test_optional_fallback_is_visible(self):
        key = "profile/Mansion/Unreal/Path tracing"
        self.rows[key].update(status="unavailable", reason="GPU", warning="unsupported", fallback="Lumen")
        self.assertIn(key, self.result()["errors"])
        self.rows[key].update(approved_by="Hub")
        result = self.result()
        self.assertEqual(result["status"], "qualified")
        self.assertIn(key, result["exceptions"])
        self.assertEqual(result["passes"]["profile"], 109)

    def test_package_recovery_and_duplicate_keys_on_disk(self):
        path = self.root / "candidate.json"
        self.result()
        path.write_text(json.dumps(self.data))

        def run(code):
            proc = subprocess.run([sys.executable, "-B", q.__file__, path, "--revision", HEAD],
                                  capture_output=True)
            self.assertEqual(proc.returncode, code, proc.stderr)
            return json.loads(proc.stdout)["errors"]

        self.assertFalse(run(0))
        (self.root / "godot").write_bytes(b"changed")
        self.assertIn("godot", run(1))
        self.file("godot")
        self.assertFalse(run(0))
        path.write_text('{"critical":[],' + path.read_text()[1:])
        self.assertIn("duplicate", run(1)["input"])


if __name__ == "__main__":
    unittest.main()
