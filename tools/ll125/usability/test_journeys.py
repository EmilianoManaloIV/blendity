"""Synthetic observation tests only. No editor is run."""
from pathlib import Path
import tempfile
import unittest

import journeys as j


class Audit(unittest.TestCase):
    def setUp(self):
        scratch = tempfile.TemporaryDirectory(dir=Path(__file__).parent)
        self.addCleanup(scratch.cleanup)
        self.root = Path(scratch.name).resolve()
        fixture = self.root / "fixture.json"
        fixture.write_bytes(b'{"synthetic":true}')
        self.data = j.plan()
        self.data.update(revision="a" * 40, operator="test", host="mock",
                         fixture_sha256=j.digest(fixture))
        for key, row in self.data["cases"].items():
            recording = self.root / (key + ".mock")
            recording.write_bytes(key.encode())
            row.update(recording=recording.name, recording_sha256=j.digest(recording),
                       selection="wall,lamp", original="before", previous_picture="page1")
            for index, event in enumerate(row["events"]):
                step = event["step"]
                event.update(input=key.split("-")[-1] + " synthetic", time_ms=index,
                             selection=row["selection"], picture="page1", status=step,
                             state="after" if step in ("accept", "redo") else "before",
                             result=j.STEPS[step], **dict.fromkeys(j.AUDIT, True))
        self.row = self.data["cases"]["Dark-150-320-keyboard"]

    def verify(self):
        j.check(self.data, self.root, "a" * 40)

    def test_matrix(self):
        self.assertEqual(len(self.data["cases"]), 60)
        self.verify()
        del self.data["cases"]["High-Contrast-200-800-pointer"]
        with self.assertRaisesRegex(ValueError, "matrix"):
            self.verify()

    def test_failures_and_recovery(self):
        events = {e["step"]: e for e in self.row["events"]}
        for step, field, value in [
                ("connect", "result", "ready"), ("repair", "input", "pointer click"),
                ("compare", "selection", "floor"), ("cancel", "picture", "partial"),
                ("compare", "picture", "partial"), ("reject", "picture", "partial"), ("accept", "state", "before"),
                ("undo", "state", "after"), ("redo", "state", "before"),
                ("reopen", "state", "after"), ("restore", "time_ms", False),
                *(("diagnose", flag, False) for flag in j.AUDIT)]:
            with self.subTest(step=step, field=field):
                original = events[step][field]
                events[step][field] = value
                with self.assertRaisesRegex(ValueError, step):
                    self.verify()
                events[step][field] = original
        self.verify()

    def test_evidence(self):
        path = self.root / self.row["recording"]
        path.write_bytes((self.root / "fixture.json").read_bytes())
        original = self.row["recording_sha256"]
        self.row["recording_sha256"] = self.data["fixture_sha256"]
        with self.assertRaisesRegex(ValueError, "reused"):
            self.verify()
        self.row["recording_sha256"] = original
        path.write_bytes(b"edited")
        with self.assertRaisesRegex(ValueError, "recording changed"):
            self.verify()
        path.unlink()
        with self.assertRaisesRegex(ValueError, "missing"):
            self.verify()
        (self.root / "fixture.json").unlink()
        with self.assertRaisesRegex(ValueError, "fixture"):
            self.verify()
