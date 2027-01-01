# SPDX-License-Identifier: GPL-2.0-or-later
"""Check the local 1.2.7 ownership table without touching projects or starting an editor."""

import argparse
import csv
from graphlib import TopologicalSorter
import json
from pathlib import Path
import unittest

ROOT = Path(__file__).resolve().parents[1]
BOARD = ROOT / "docs/testing/ownership127.csv"
IDS = {group + str(n) for group in "CHLRIABGUQ" for n in range(1, 9)}
FLAGS = {"startup": {"H1", "H8"}, "serialization": {"B2", "G7"},
         "livelink": {"L1", "R5", "I6", "A1"}, "panels": {"C7", "U8", "B8", "I8"}}


def check(rows, plan=None):
    tasks = {row["id"]: row for row in rows}
    if set(tasks) != IDS or len(rows) != len(IDS):
        raise ValueError("Missing or duplicate task")
    graph = {}
    paths = set()
    for key, row in tasks.items():
        if row["owner"] != key or row["build_owner"] != "Hub" or row["review"] != "code-reviewer":
            raise ValueError(key + " has incomplete ownership")
        deps = row["deps"].split()
        if set(deps) - IDS or len(set(deps)) != len(deps):
            raise ValueError(key + " has invalid dependencies")
        graph[key] = deps
        if not (ROOT / row["baseline_anchor"]).is_file():
            raise ValueError(key + " has no integration reference")
        if not row["proposed_file"].startswith(row["scope"].removesuffix("*")):
            raise ValueError(key + " falls outside its provisional scope")
        for field in ("proposed_file", "focused_test", "spec", "fragment", "hub_refinement"):
            path = row[field].casefold()
            if not path and field == "hub_refinement":
                continue
            if not path or path in paths or "*" in path:
                raise ValueError(key + " has a missing or conflicting " + field)
            paths.add(path)
    list(TopologicalSorter(graph).static_order())
    for flag, required in FLAGS.items():
        if any(flag not in tasks[key]["overlaps"].split() for key in required):
            raise ValueError("Missing overlap for " + flag)
    if plan is None:
        return
    if len(plan) != len(tasks) or {item["id"] for item in plan} != IDS:
        raise ValueError("Plan coverage differs")
    for item in plan:
        row = tasks[item["id"]]
        doc = f"{item['n']}-{item['slug']}.md"
        expected = dict(round=str(item["n"]), title=item["title"], scope=item["scope"],
                        deps=" ".join(item["deps"]), spec="docs/tasks/" + doc,
                        fragment="changelog.d/" + doc)
        if any(row[field] != value for field, value in expected.items()):
            raise ValueError("Stale plan entry for " + item["id"])


class OwnershipTests(unittest.TestCase):
    def setUp(self):
        with BOARD.open(encoding="utf-8", newline="") as source:
            self.rows = list(csv.DictReader(source))

    def test_all_tasks_have_disjoint_files_and_resolvable_inputs(self):
        check(self.rows)

    def test_valid_task_names_cannot_hide_a_cycle_or_a_stale_prerequisite(self):
        first, second = self.rows[:2]
        cycle = [dict(first, deps=second["id"]), dict(second, deps=first["id"])]
        with self.assertRaises(ValueError):
            check(cycle + self.rows[2:])
        plan = [dict(id=r["id"], n=int(r["round"]), scope=r["scope"], title=r["title"],
                     slug=Path(r["spec"]).stem.split("-", 1)[1], deps=r["deps"].split())
                for r in self.rows]
        check(self.rows, plan)
        plan[1]["deps"] = [] if second["deps"] else [first["id"]]
        with self.assertRaisesRegex(ValueError, "Stale plan entry"):
            check(self.rows, plan)

    def test_missing_or_duplicate_owner_is_rejected(self):
        for bad in (self.rows[:-1], self.rows[:-1] + self.rows[:1]):
            with self.assertRaises(ValueError):
                check(bad)

    def test_stale_inputs_and_overlapping_writes_are_rejected(self):
        for field, value in (("deps", "Z9"), ("deps", "C1"), ("owner", ""),
                             ("focused_test", self.rows[1]["focused_test"].upper()),
                             ("baseline_anchor", "docs/testing/missing127.cpp")):
            with self.subTest(field=field, value=value), self.assertRaises(ValueError):
                check([dict(self.rows[0], **{field: value})] + self.rows[1:])

    def test_each_shared_area_needs_a_warning(self):
        for flag, required in FLAGS.items():
            key = min(required)
            with self.subTest(flag=flag), self.assertRaises(ValueError):
                check([dict(r, overlaps="") if r["id"] == key else r for r in self.rows])


if __name__ == "__main__":
    parser = argparse.ArgumentParser()
    parser.add_argument("plan", type=Path, nargs="?")
    parser.add_argument("mirror", type=Path, nargs="?")
    args = parser.parse_args()
    if args.plan:
        with BOARD.open(encoding="utf-8", newline="") as source:
            check(list(csv.DictReader(source)), json.loads(args.plan.read_text(encoding="utf-8-sig")))
    if args.mirror and args.mirror.read_bytes() != BOARD.read_bytes():
        raise ValueError("External ownership board differs")
    unittest.main(argv=[__file__])
