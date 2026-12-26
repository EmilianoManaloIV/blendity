# SPDX-License-Identifier: GPL-2.0-or-later
"""Independent CPU regression checks for the captured Live Link deletion."""
import hashlib
import json
from pathlib import Path
import sys
import tempfile
import unittest
from unittest.mock import patch

ROOT = Path(__file__).resolve().parents[2]
sys.path[:0] = [str(ROOT / "tools/ll125" / part) for part in ("qualification", "live")]
import audit_driver
from live_fixture import REV, fixture, relay, v, write


class DeletionEvidence(unittest.TestCase):
    def setUp(self):
        temp = tempfile.TemporaryDirectory()
        self.addCleanup(temp.cleanup)
        self.base = Path(temp.name)
        self.scene = "mansion"
        self.strict = self.base / "strict"
        self.strict.mkdir()
        fixture(self.strict, self.scene)
        self.wire = self.base / "wire" / self.scene
        self.folder = self.strict / self.scene
        relay(self.wire, v.read(self.folder / "source.json")["ms"])
        scenes = patch.object(v, "SCENES", [self.scene])
        scenes.start()
        self.addCleanup(scenes.stop)

    def verify(self, wire=True):
        return v.verify(self.strict, self.strict, REV,
                        self.wire.parent if wire else None)["cells"]

    def assert_pass(self, wire=True):
        self.assertEqual([cell["status"] for cell in self.verify(wire)], ["pass"] * 4)

    def assert_blocked(self, reason):
        cells = self.verify()
        self.assertEqual([cell["status"] for cell in cells], ["blocked"] * 4)
        for cell in cells:
            self.assertIn(reason, cell["reason"])

    def reseal(self, frames, session=1, snapshot="end"):
        """Recompute the affected checkpoint, covering counters and exact bytes."""
        path = self.wire / f"{snapshot}.json"
        trace = v.read(path)
        conn = trace["connections"]["unity"][session]
        data = b"\n".join(frames) + b"\n"
        conn.update(frames=len(frames), sha256=hashlib.sha256(data).hexdigest(),
                    transforms=sum(json.loads(frame)["t"] == "transform" for frame in frames),
                    deletes=sum(json.loads(frame)["t"] == "delete" for frame in frames))
        write(path, trace)
        if snapshot == "end":
            (self.wire / f"unity-{session}.bin").write_bytes(data)

    def test_wire_requires_the_single_late_deletion_on_the_reconnected_session(self):
        sync, delete = b'{"t":"sync"}', b'{"t":"delete","id":13}'
        self.assert_pass()
        self.reseal([sync, delete, delete])
        self.assert_blocked("expected one deletion")
        self.reseal([sync, delete])
        self.reseal([sync, delete], snapshot="deleted")
        self.assert_blocked("premature deletion")
        self.reseal([sync], snapshot="deleted")
        self.reseal([sync, delete], session=0)
        self.reseal([sync])
        self.assert_blocked("expected one deletion")
        self.assert_pass(wire=False)

    def test_deletion_id_must_be_one_unambiguous_integer(self):
        sync = b'{"t":"sync"}'
        for delete, reason in (
                (b'{"t":"delete"}', "wrong deletion target"),
                (b'{"t":"delete","id":13.0}', "wrong deletion target"),
                (b'{"t":"delete","id":13,"id":13}', "duplicate JSON key")):
            with self.subTest(delete=delete):
                self.reseal([sync, delete])
                self.assert_blocked(reason)
        record = v.source(self.folder, self.strict, self.scene, REV)
        receiver = v.receiver(self.folder, record, "unity", relayed=True)
        self.reseal([sync, b'{"t":"delete","id":true}'])
        with self.assertRaisesRegex(ValueError, "wrong deletion target"):
            v.check_wire(self.wire, record, receiver, victim=1)

    def test_driver_reevaluates_raw_inputs_even_without_retained_audit(self):
        self.assert_pass()
        log = self.folder / "unity.log"
        write(log, dict(v.read(log), files={"unity1.json": "0" * 64}))
        export = log.with_suffix(".json")
        write(export, dict(v.read(export), raw=v.digest(log)))
        self.assert_blocked("ids")
        raw = self.base / "run" / self.scene
        raw.mkdir(parents=True)
        (raw / "ids").write_text("12 13", encoding="utf-8")
        self.assert_blocked("partial.json")
        (raw / "ids").write_text("12 14", encoding="utf-8")
        self.assert_blocked("driver probe IDs disagree")

    def test_retained_driver_result_must_agree_with_a_fresh_strict_audit(self):
        raw = self.base / "run" / self.scene
        raw.mkdir(parents=True)
        (raw / "ids").write_text("12 13", encoding="utf-8")
        audit_path = self.base / "audit.json"
        result = {"unity": {"inspections": 5}}
        report = {"revision": REV, "cases": {self.scene: result}}
        write(audit_path, report)
        with patch.object(audit_driver, "audit", return_value=result) as audit:
            self.assert_pass()
            audit.assert_called_once_with(self.base, self.scene, REV, strict=True,
                                          wire_root=self.wire.parent, gallery=self.strict)
            for count in (4, 5.0):
                with self.subTest(count=count):
                    case = {"unity": {"inspections": count}}
                    write(audit_path, dict(report, cases={self.scene: case}))
                    self.assert_blocked("driver audit disagrees")


if __name__ == "__main__":
    unittest.main()
