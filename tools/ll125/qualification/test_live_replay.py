# SPDX-License-Identifier: GPL-2.0-or-later
"""Exercise qualification with the real verifier and synthetic, local relay bytes."""
import copy
import hashlib
import json
from pathlib import Path
import subprocess
import sys
import tempfile
import unittest
from unittest.mock import patch

import live_fixture
import qualify as q


class LiveReplay(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        tmp = tempfile.TemporaryDirectory()
        cls.addClassCleanup(tmp.cleanup)
        cls.base = Path(tmp.name).resolve()
        cls.matrix = live_fixture.capture(cls.base)

    def setUp(self):
        pins = patch.object(q, "LIVE_PLANS", live_fixture.plans())
        pins.start()
        self.addCleanup(pins.stop)
        self.doc = copy.deepcopy(self.matrix)
        self.report = self.base / "checked-matrix.json"

    def replay(self, digest=None):
        raw = json.dumps(self.doc).encode()
        self.report.write_bytes(raw)
        return dict(q.producer_rows("live", self.doc, self.doc["revision"], self.report,
                                    digest or hashlib.sha256(raw).hexdigest()))

    def test_production_cli_rejects_synthetic_plan_pins(self):
        raw = json.dumps(self.doc).encode()
        self.report.write_bytes(raw)
        candidate = q.template()
        candidate["revision"] = live_fixture.REV
        candidate["rows"]["input/1130"].update(
            status="pass", revision=live_fixture.REV, observation="synthetic",
            source="b" * 40, author="writer", tester="tester", reviewer="reader",
            report=self.report.name, sha256=hashlib.sha256(raw).hexdigest())
        path = self.base / "candidate.json"
        path.write_text(json.dumps(candidate))
        proc = subprocess.run([sys.executable, "-B", q.__file__, path, "--revision", live_fixture.REV],
                              capture_output=True)
        self.assertEqual(proc.returncode, 1, proc.stderr)
        self.assertIn("wrong live gallery plan", json.loads(proc.stdout)["errors"]["input/1130"])

    def test_reordered_complete_matrix(self):
        self.doc["cells"].reverse()
        self.assertEqual(self.replay(), {k: "pass" for k in q.inventory() if k.startswith("live/")})

    def test_resealed_labels_and_missing_observations(self):
        for field, value in (("evidence", "reviewed"), ("status", "blocked"), ("app", "godot")):
            with self.subTest(field=field), self.assertRaises(ValueError):
                self.doc = copy.deepcopy(self.matrix)
                self.doc["cells"][-1][field] = value
                self.replay()
        self.doc["cells"].pop()
        with self.assertRaises(ValueError):
            self.replay()

    def test_changed_report_and_relabelled_pin(self):
        with self.assertRaisesRegex(ValueError, "changed live report"):
            self.replay("b" * 64)
        self.doc["revision"] = "c" * 40
        with self.assertRaisesRegex(ValueError, "live replay blocked"):
            self.replay()

    def test_substituted_gallery_even_with_matching_source_receipt(self):
        source = self.base / "strict/vr/source.json"
        original = source.read_bytes()
        self.addCleanup(source.write_bytes, original)
        for ext in ("json", "scene"):
            path = self.base / f"gallery/vr.{ext}"
            raw = path.read_bytes()
            try:
                path.write_bytes(raw + b" ")
                record = json.loads(original)
                record["inputs"][ext] = hashlib.sha256(path.read_bytes()).hexdigest()
                source.write_text(json.dumps(record))
                with self.assertRaisesRegex(ValueError, "wrong live gallery"):
                    self.replay()
            finally:
                path.write_bytes(raw)

    def test_no_direct_fallback_after_reconnect_stream_loss_or_damage(self):
        path = self.base / "wire/vr/unity-1.bin"
        raw = path.read_bytes()
        self.addCleanup(path.write_bytes, raw)
        path.unlink()
        with self.assertRaisesRegex(ValueError, "live replay blocked"):
            self.replay()
        path.write_bytes(raw.replace(b"delete", b"update"))
        with self.assertRaisesRegex(ValueError, "wire digest mismatch"):
            self.replay()

    def test_resealed_wrong_target_on_continuous_and_reconnected_streams(self):
        folder = self.base / "wire/mansion"
        end = folder / "end.json"
        original = end.read_bytes()
        for app, index in (("godot", 0), ("unity", 1)):
            path = folder / f"{app}-{index}.bin"
            raw = path.read_bytes()
            try:
                changed = raw.replace(b'"id":13', b'"id":12')
                self.assertNotEqual(changed, raw)
                path.write_bytes(changed)
                trace = json.loads(original)
                trace["connections"][app][index]["sha256"] = hashlib.sha256(changed).hexdigest()
                end.write_text(json.dumps(trace))
                with self.subTest(app=app), self.assertRaisesRegex(ValueError, "wrong deletion target"):
                    self.replay()
            finally:
                path.write_bytes(raw)
                end.write_bytes(original)

    def test_driver_audits_selected_wire_and_gallery(self):
        import sys
        sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "live"))
        try:
            import audit_driver
        finally:
            sys.path.pop(0)
        raw = self.base / "run/mansion"
        raw.mkdir(parents=True)
        self.addCleanup(raw.rmdir)
        ids = raw / "ids"
        ids.write_text("12 13")
        self.addCleanup(ids.unlink)
        alternate = self.base / "alternate"
        wire = self.base / "wire"
        wire.rename(alternate)
        self.addCleanup(alternate.rename, wire)
        with patch.object(audit_driver, "audit", side_effect=ValueError("selected capture")) as audit:
            cells = live_fixture.v.verify(self.base / "strict", self.base / "gallery",
                                          live_fixture.REV, alternate)["cells"]
            audit.assert_called_once_with(self.base, "mansion", live_fixture.REV, strict=True,
                                          wire_root=alternate, gallery=self.base / "gallery")
            mansion = [row for row in cells if row["scene"] == "mansion"]
            self.assertTrue(all("selected capture" in row["reason"] for row in mansion))
