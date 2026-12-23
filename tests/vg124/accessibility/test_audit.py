# SPDX-License-Identifier: GPL-2.0-or-later
"""Synthetic report checks. No editor run or visual sign-off is implied."""
import copy
import json
import os
from pathlib import Path
import sys
import unittest

ROOT = Path(__file__).resolve().parents[3]
sys.path.insert(0, str(ROOT))
from tools.vg124 import accessibility as audit

FIXTURES = Path(os.environ.get("VG_FIXTURES", ROOT / "tests/fixtures/vg124"))
REV = "a" * 40


class AuditTests(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.inputs = audit.fixtures(FIXTURES)

    def setUp(self):
        self.report = copy.deepcopy(audit.template(*self.inputs))
        self.report.update(operator="test", revision=REV)
        members = ["4", "1", "3"]
        observed = dict(group=members, redo=members, repair=members,
                        damage=["1", "4"], leaks=["1", "2", "3"],
                        navigate=["1", "513", "1024", "1"])
        for run in self.report["runs"].values():
            run.update(keyboard_only=True, grayscale=True, no_clipping=True)
            for key, row in run["steps"].items():
                row.update(keys="Tab", focus="row", visible_text="test",
                           passed=True, parts=observed.get(key, []))
        for roles in self.report["contrast"].values():
            for role in roles:
                roles[role] = ["#767676", "#ffffff"]
        self.narrow = self.report["runs"]["280px@200%"]

    def reject(self, report):
        with self.assertRaises((ValueError, KeyError)):
            audit.validate(report, REV, *self.inputs)

    def test_complete_report_and_unfilled_template(self):
        audit.validate(self.report, REV, *self.inputs)
        self.reject(audit.template(*self.inputs))

    def test_stale_and_duplicate_inputs(self):
        self.reject(dict(self.report, revision="b" * 40))
        self.reject(dict(self.report, fixtures={}))
        with self.assertRaises(ValueError):
            json.loads('{"safe":false,"safe":true}', object_pairs_hook=audit.unique)

    def test_keyboard_focus_visibility_and_safe_defaults(self):
        for flag in ("keyboard_only", "grayscale", "no_clipping"):
            with self.subTest(flag=flag):
                self.narrow[flag] = False
                self.reject(self.report)
                self.narrow[flag] = True
        for key, change in [
                ("cancel", {"focus": "  "}), ("discover", {"keys": ""}),
                ("seed_2", {"passed": False}), ("invalid", {"visible_text": ""}),
                ("safe", {"passed": 1}), ("legacy", {"passed": False}),
                ("leaks", {"visible_text": ""}), ("leaks", {"parts": ["1", "3"]}),
                ("group", {"parts": ["1", "2", "3", "4"]}),
                ("repair", {"parts": ["1", "1", "4"]}), ("undo", {"parts": ["3"]}),
                ("navigate", {"parts": ["1", "1024", "513", "1"]})]:
            with self.subTest(step=key, change=change):
                bad = copy.deepcopy(self.report)
                bad["runs"]["280px@200%"]["steps"][key].update(change)
                self.reject(bad)
        del self.narrow["steps"]["repair"]
        self.reject(self.report)

    def test_contrast_just_below_threshold_and_malformed_rgb(self):
        for color in ("#777777", "#zzz000"):
            self.report["contrast"]["Emiliano Light"]["failure"] = [color, "#ffffff"]
            self.reject(self.report)

    def test_stress_members_match_owners_and_order(self):
        stress = self.inputs[1]
        lines = audit.stress_scene(stress).splitlines()
        owners = [line.split()[1] for line in lines if line.startswith("object ")]
        self.assertEqual(owners, [box["owner"] for box in stress["boxes"]])
        registry, = [line.split(" ", 1)[1] for line in lines if line.startswith("volume_groups ")]
        fields = registry.split("|")
        self.assertEqual(fields[0], "vg1")
        self.assertEqual(fields[2], "1024")
        for i, box in enumerate(stress["boxes"]):
            start = 3 + 28*i
            self.assertEqual(fields[start:start+2], [box["part"], box["owner"]])
            center = [(lo+hi)/2 for lo, hi in zip(box["bounds"][:3], box["bounds"][3:])]
            self.assertEqual(list(map(float, fields[start+16:start+19])), center)
        start = 3 + 28*1024
        self.assertEqual(fields[start:start+2], ["1", "100"])
        self.assertEqual(fields[start+3], "1024")
        self.assertEqual(fields[start+4:start+1028], stress["groups"][0]["parts"])
        bad = copy.deepcopy(stress)
        bad["boxes"][1]["owner"] = owners[0]
        with self.assertRaises(ValueError):
            audit.stress_scene(bad)

    def test_shells_are_separate_and_only_the_first_roof_is_removed(self):
        mansion = self.inputs[0]
        for removed in ([], [1]):
            lines = audit.mesh_scene(mansion, removed).splitlines()
            self.assertEqual(lines[0], "blendity_scene 1")
            self.assertEqual([s.split()[1] for s in lines if s.startswith("object ")], ["10", "11"])
            for index, owner in enumerate(("10", "11")):
                bounds = [b for i, b in enumerate(mansion["solids"])
                          if i not in removed and mansion["solidOwners"][i] == owner]
                start = lines.index(f'mesh {index} "Shell {owner}" 0 {8*len(bounds)} {12*len(bounds)}') + 1
                body = lines[start:lines.index("end", start)]
                vertices = [list(map(float, s.split()[1:])) for s in body if s.startswith("v ")]
                faces = [list(map(int, s.split()[2:])) for s in body if s.startswith("f 3 ")]
                self.assertEqual(len(vertices), 8 * len(bounds))
                self.assertEqual(len(faces), 12 * len(bounds))
                for i, box in enumerate(bounds):
                    axes = list(zip(*vertices[i*8:i*8+8]))
                    self.assertEqual(list(map(min, axes)) + list(map(max, axes)), box)
                    for face in faces[i*12:i*12+12]:
                        self.assertEqual(len(set(face)), 3)
                        self.assertTrue(all(v // 8 == i for v in face))


if __name__ == "__main__":
    unittest.main()
