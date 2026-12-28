"""Acceptance regressions for the isolated bake matrix."""
import json
from pathlib import Path
import tempfile
import unittest

import check


class BakeEvidence(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        tmp = tempfile.TemporaryDirectory()
        cls.addClassCleanup(tmp.cleanup)
        cls.root = Path(tmp.name).resolve() / "bundle"
        check.demo(cls.root)
        cls.manifest = cls.root / "manifest.json"
        cls.document = cls.manifest.read_bytes()

    def setUp(self):
        self.doc = json.loads(self.document)
        self.rows = self.doc["rows"]

    def test_complete_control_matrix(self):
        kind, counts = check.validate(self.root)
        self.assertEqual(kind, "control")
        self.assertEqual(sum(counts.values()), 110)
        self.assertGreater(counts["refused"], 0)
        self.assertEqual(len({row["profile"] for row in self.rows}), 11)

    def test_malformed_or_incomplete(self):
        self.addCleanup(self.manifest.write_bytes, self.document)
        first = self.rows[0]
        for invalid in ([], [first, first], [dict(first, profile="Unknown")]):
            self.doc["rows"] = invalid
            self.manifest.write_text(json.dumps(self.doc), encoding="utf-8")
            with self.assertRaises(ValueError):
                check.validate(self.root)
        self.manifest.write_bytes(b'{"kind":"control","kind":"capture"}')
        with self.assertRaisesRegex(ValueError, "duplicate"):
            check.validate(self.root)

    def find_case(self, route, refused=False):
        row = next(r for r in self.rows if r["route"] == route
                   and (r["status"] == "refused") == refused)
        return self.root / row["profile"] / route, row

    def test_bad_measurements(self):
        for route, field, value in (
            ("color", "static_direct", [1, 1]),
            ("color", "moving_direct", [False, True]),
            ("color", "uv2", [3, 4, 1, 2]),
            ("color", "linear_rgb", [1, 0, 0, 0, 1, 0]),
            ("direction", "incoming_rgba", [0.5, 0.5, 0, 1]),
            ("mask", "visibility_rgba", [1, 1, 1, 1]),
            ("dynamic", "lux_at_1m_2m", [100, 50]),
            ("native", "job", ["estimate", "progress", "validate", "commit"]),
            ("partial", "sent_pages", [["A", "B"], []]),
            ("partial", "sent_pages", [["A"], ["A"]]),
            ("stale", "attached", True),
            ("cancel", "job", ["estimate", "explicit_start", "progress", "cancel", "commit"]),
            ("volume", "sample_kind", "descriptor"),
            ("recapture", "sample_revision", 13),
        ):
            folder, row = self.find_case(route)
            changed = dict(row, observed=dict(row["observed"], **{field: value}))
            with self.subTest(route=route, field=field), self.assertRaisesRegex(ValueError, field):
                check.check_row(folder, changed)

    def test_refusal_requires_warning_and_safe_fallback(self):
        folder, row = self.find_case("mask", refused=True)
        for change in (dict(warning=" "), dict(fallback="overwrite")):
            with self.assertRaises(ValueError):
                check.check_row(folder, dict(row, **change))

    def test_damaged_or_unexpected_artifacts(self):
        for route, name in (
            ("color", "before.ppm"), ("mask", "after.ppm"), ("recapture", "offline.ppm"),
            ("native", "after-native.bin"), ("partial", "after-B.bin"),
            ("cancel", "after-A.bin"), ("volume", "offline-A.bin"), ("mask", "attempt.log"),
        ):
            folder, row = self.find_case(route, refused=name == "attempt.log")
            path = folder / name
            original = path.read_bytes()
            try:
                path.write_bytes(b"" if name == "attempt.log" else original[:-1] + b"\x7f")
                with self.subTest(route=route, name=name), self.assertRaises(ValueError):
                    check.check_row(folder, row)
            finally:
                path.write_bytes(original)

    def test_relabelled_demo_is_not_a_capture(self):
        self.addCleanup(self.manifest.write_bytes, self.document)
        self.doc["kind"] = "capture"
        self.manifest.write_text(json.dumps(self.doc), encoding="utf-8")
        with self.assertRaises((KeyError, ValueError)):
            check.validate(self.root)

    def test_refusal_matches_attempt_log(self):
        folder, row = self.find_case("mask", refused=True)
        with self.assertRaises(ValueError):
            check.check_row(folder, dict(row, warning="A different rejection"))

    def test_contradictory_refusal_and_native_progress(self):
        folder, row = self.find_case("mask", refused=True)
        row["observed"]["job"] = ["commit"]
        with self.assertRaisesRegex(ValueError, "measurements"):
            check.check_row(folder, row)
        for route in ("partial", "volume"):
            folder, row = self.find_case(route)
            row['status'] = 'native'
            row['observed'].pop('job', None)
            with self.assertRaisesRegex(ValueError, "measurements"):
                check.check_row(folder, row)
            row["observed"]["job"] = ["estimate", "explicit_start", "progress", "validate", "commit"]
            check.check_row(folder, row)
