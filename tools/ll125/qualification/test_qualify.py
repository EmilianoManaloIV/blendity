"""Synthetic qualification bundles only. No application results."""
import copy
import hashlib
import json
from pathlib import Path
import subprocess
import sys
import tempfile
import unittest

import bake_fixture
import qualify as q

HEAD = "a" * 40
LIVE = "live/Mansion/Unity"


class Qualification(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        folder = tempfile.TemporaryDirectory()
        cls.addClassCleanup(folder.cleanup)
        cls.root = Path(folder.name).resolve()
        cls.capture = bake_fixture.capture(cls.root / "1131", HEAD)

    def setUp(self):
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

        self.live = dict(revision=HEAD, cells=[
            dict(scene=scene, app=app.lower(), status="pass", evidence=app + ".json")
            for scene in q.SCENE_IDS for app in q.PROFILES])
        self.bake = copy.deepcopy(self.capture)
        for cell in self.bake["rows"]:
            if cell["status"] == "refused":
                self.rows[f'bake/{cell["profile"]}/{cell["route"]}'].update(
                    status="unavailable", reason="probe", warning="unsupported", fallback="keep", approved_by="Hub")
        self.visual = [dict(scene=scene, profile=profile, status="review", eyes={
            eye: dict(status="review", manifest="f"*64, failures=[], revision="scene1")
            for eye in (["Left", "Right"] if scene == "vr" else ["Mono"])})
            for scene in q.SCENE_IDS for profile in q.PROFILE_IDS]
        self.publish()

    def publish(self):
        for name, report in zip(("1130", "1131", "1132"), (self.live, self.bake, self.visual)):
            raw = json.dumps(report).encode()
            filename = "1131/manifest.json" if name == "1131" else name
            (self.root / filename).write_bytes(raw)
            self.rows["input/" + name].update(report=filename, sha256=hashlib.sha256(raw).hexdigest())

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
        self.assertEqual(result["passes"]["bake"], 85)
        self.assertEqual(sum(k.startswith("bake/") for k in result["exceptions"]), 25)

    def test_missing_and_stale_results_even_after_signoff(self):
        del self.rows["native/macOS/ci"]
        self.rows[LIVE]["revision"] = "f"*40
        self.rows["gate/rollback"]["status"] = "skipped"
        self.rows["input/1130"]["tester"] = " WRITER "
        self.data["critical"] = ["lost overrides"]
        self.assertEqual(set(self.result()["errors"]), {
            "native/macOS/ci", "gate/rollback", "input/1130", "critical",
            *(k for k in self.rows if k.startswith("live/"))})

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
        cell = next(c for c in self.visual if c["scene"] == "mansion" and c["profile"] == "UnrealPath")
        cell.update(status="blocked", eyes={"Mono": dict(status="blocked", reason="[Errno 2] missing pair.json")})
        self.publish()
        result = self.result()
        self.assertEqual(result["status"], "qualified")
        self.assertIn(key, result["exceptions"])
        self.assertEqual(result["passes"]["profile"], 109)

    def test_signed_claims_cannot_override_producers(self):
        self.live["cells"][0]["status"] = "blocked"
        self.rows["bake/Unity/Built-in/color"].update(
            status="unavailable", reason="probe", warning="unsafe", fallback="keep", approved_by="Hub")
        self.visual[0]["eyes"]["Mono"]["failures"] = ["sky"]
        self.publish()
        result = self.result()
        self.assertEqual(set(result["errors"]), {
            "live/Northlight/Unity", "bake/Unity/Built-in/color", "profile/Northlight/Unity/Built-in"})
        self.assertEqual(result["passes"]["live"], 39)

    def test_refusal_cannot_be_promoted_or_misreported(self):
        direction = "bake/Unity/Built-in/direction"
        mask = "bake/Unity/Built-in/mask"
        other = "bake/Unity/URP/mask"
        self.rows[direction] = dict(self.rows["bake/Unity/Built-in/color"])
        self.rows[mask]["fallback"] = "replace"
        self.rows[other]["warning"] = "different"
        result = self.result()
        self.assertEqual(set(result["errors"]), {direction, mask, other})
        self.assertEqual(result["passes"]["bake"], 85)
        self.assertFalse({direction, mask, other}.intersection(result["exceptions"]))

    def test_missing_measurements_and_bad_capture_cannot_be_waived(self):
        del self.bake["rows"][0]["observed"]
        self.bake["rows"][1]["observed"]["static_direct"][0] = 0
        self.visual[0].update(status="blocked", eyes={"Mono": dict(status="blocked", reason="bad pose")})
        self.rows["profile/Northlight/Unity/Built-in"].update(
            status="unavailable", reason="device", warning="missing", fallback="keep", approved_by="Hub")
        self.publish()
        self.assertEqual(set(self.result()["errors"]), {
            "input/1131", *(k for k in self.rows if k.startswith("bake/")), "profile/Northlight/Unity/Built-in"})

    def test_duplicate_control_and_missing_eye(self):
        self.live["cells"].append(self.live["cells"][0])
        self.bake["kind"] = "control"
        del self.visual[-1]["eyes"]["Right"]
        self.publish()
        result = self.result()
        for group, source in q.PRODUCERS.items():
            self.assertIn(source, result["errors"])
            self.assertNotIn(group, result["passes"])

    def test_stale_and_incomplete_producers(self):
        self.live["revision"] = "e"*40
        self.bake["rows"].pop()
        self.visual.pop()
        self.publish()
        self.assertTrue(set(q.PRODUCERS.values()).issubset(self.result()["errors"]))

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
