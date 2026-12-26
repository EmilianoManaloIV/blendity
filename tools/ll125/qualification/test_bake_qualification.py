# SPDX-License-Identifier: GPL-2.0-or-later
"""Exercise the actual 1131 bundle validator from release qualification."""
import copy
import hashlib
import json
from pathlib import Path
import tempfile
import unittest
from unittest import mock

import bake_fixture
import qualify as q

HEAD = "a" * 40


class BakeEvidence(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        tmp = tempfile.TemporaryDirectory()
        cls.addClassCleanup(tmp.cleanup)
        cls.root = Path(tmp.name).resolve()
        cls.capture = bake_fixture.capture(cls.root, HEAD)
        cls.path = cls.root / "manifest.json"

    def setUp(self):
        self.doc = copy.deepcopy(self.capture)

    def statuses(self, digest=None):
        raw = json.dumps(self.doc).encode()
        self.path.write_bytes(raw)
        return dict(q.producer_rows("bake", self.doc, HEAD, self.path,
                                    digest or hashlib.sha256(raw).hexdigest()))

    def test_optional_channels_and_ineligible_routes_with_valid_measurements(self):
        cases = [("Unity/Built-in", route, status, "optional channel refused")
                 for route in ("direction", "mask") for status in ("imported", "preview")]
        cases += [("Unity/HDRP", "color", "imported", "color route contradicts"),
                  ("Unreal/Lumen", "native", "native", "native preflight refused")]
        for profile, route, status, reason in cases:
            with self.subTest(profile=profile, route=route, status=status):
                folder = self.root / profile
                raw = (folder / "probe.log").read_bytes()
                row = next(r for r in self.doc["rows"] if (r["profile"], r["route"]) == (profile, route))
                try:
                    row.clear()
                    row.update(bake_fixture.write_row(folder / route, profile, route, status, raw, {}))
                    with self.assertRaisesRegex(ValueError, reason):
                        self.statuses()
                finally:
                    row.clear()
                    row.update(bake_fixture.write_row(folder / route, profile, route, "refused", raw, {}))
        self.assertEqual(self.statuses()["bake/Unity/Built-in/mask"], "unavailable")

    def test_manifest_identity(self):
        with self.assertRaisesRegex(ValueError, "digest"):
            self.statuses("f" * 64)
        with self.assertRaisesRegex(ValueError, "manifest.json"):
            list(q.producer_rows("bake", self.doc, HEAD, self.root / "summary.json", "a" * 64))
        self.doc["revision"] = "b" * 40
        with self.assertRaisesRegex(ValueError, "stale"):
            self.statuses()

    def test_swapped_exception_manifest_between_reads(self):
        raw = json.dumps(self.doc).encode()
        self.path.write_bytes(raw)
        self.doc["rows"][1]["warning"] = "different"
        swapped = json.dumps(self.doc).encode()
        rows = q.template()["rows"]
        rows["input/1131"].update(report=self.path.name, sha256=hashlib.sha256(raw).hexdigest())
        errors = {"input/1130": "unused", "input/1132": "unused"}
        with mock.patch.object(Path, "read_bytes", side_effect=[swapped, raw, raw]):
            q.reconcile(rows, self.root, HEAD, errors)
        self.assertIn("digest mismatch", errors["input/1131"])

    def test_probe_digest_even_for_refusals(self):
        for i in (0, 1):
            self.doc = copy.deepcopy(self.capture)
            self.doc["rows"][i]["probe_sha256"] = self.doc["rows"][10]["probe_sha256"]
            with self.assertRaisesRegex(ValueError, "wrong probe log"):
                self.statuses()

    def test_raw_evidence_under_unchanged_manifest(self):
        folder = self.root / "Unity/Built-in"
        for name, reason in (("probe.log", "complete probe record"),
                             ("color/offline-A.bin", "lost A"),
                             ("mask/attempt.log", "warning missing"),
                             ("color/offline-frame.ppm", "bad frame size")):
            path = folder / name
            saved = path.with_suffix(".saved")
            path.rename(saved)
            try:
                path.write_bytes(b"changed")
                with self.assertRaisesRegex(ValueError, reason):
                    self.statuses()
            finally:
                saved.replace(path)
        self.assertEqual(self.statuses()["bake/Unity/Built-in/color"], "pass")

    def test_no_summary_or_placeholder_credit(self):
        with self.assertRaises(ValueError):
            list(q.producer_rows("bake", self.doc, HEAD))
        self.doc["rows"][0]["receiver_version"] = "pending"
        self.assertEqual(self.statuses()["bake/Unity/Built-in/color"], "failed")


if __name__ == "__main__":
    unittest.main()
