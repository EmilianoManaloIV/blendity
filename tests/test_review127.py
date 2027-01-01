# SPDX-License-Identifier: GPL-2.0-or-later
"""Scratch checks using the Q3 and Q4 producer contracts."""
import copy
import hashlib
import json
from pathlib import Path
import sys
import tempfile
import unittest

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "tools/verification"))
import review127 as review
from artist_flow127 import CASES
from native127 import FEATURES, compare
from test_budgets127 import blender_fixture, fixture
import test_connected_room127 as room_cases
import connected_room127 as q2


class ReviewTests(unittest.TestCase):
    def setUp(self):
        scratch = tempfile.TemporaryDirectory()
        self.addCleanup(scratch.cleanup)
        self.root = Path(scratch.name).resolve()
        self.record = dict(authors=["producer"], reviewer="independent", verdict="approve", findings=[], checks={})
        for key in ("source", "documentation", "upgrade-recovery", "independent-review"):
            self.log(key, key)
        self.log("Q3", "".join(f"[ ok ] {case} (1 ms)\r\n" for case in CASES) + "30 checks, 0 failed\r\n")
        for engine in review.ENGINES:
            plan, runs = blender_fixture() if engine == "blender" else fixture()
            for item in [plan, *runs]:
                item["context"]["engine"] = engine + " 1"
            observed = dict.fromkeys(FEATURES, True)
            for kind, value in zip(review.INPUTS, (plan, runs, observed)):
                self.log(f"{kind}-{engine}", json.dumps(value))
            runtime = dict(version="1", path=str(self.root / engine))
            self.log("Q4-" + engine, json.dumps(compare(engine, runtime, plan, runs, observed)))
        for key, (case, engine) in review.TRIALS.items():
            runtime = dict(version="1", path=str(self.root / engine))
            steps = [["test"]]
            if case == "connected":
                steps = [["py", "-B", "connected_room127.py", str(self.root / "connected"),
                          "tests", "sender", runtime["path"]]]
            self.log(key, json.dumps(dict(case=case, engine=engine, steps=steps,
                                          runtime=runtime, status="commands completed")))
        self.connected_fixture()

    def connected_fixture(self):
        case = room_cases.ConnectedRoom()
        case.setUp()
        (self.root / "connected").mkdir()
        for index, report in enumerate(case.reports):
            report.update(run="a"*32, pid=42)
            self.log(f"Q2-capture{index}", json.dumps(report))
        pins = {}
        for target in q2.TARGETS:
            stage = self.root / "connected" / target
            stage.mkdir()
            for name in ("room.scene", "Blendity.settings"):
                (stage / name).write_text(target + name)
            pins[target] = q2.hashes(stage)
        receipt = dict(run="a"*32, pid=42, probe=q2.digest(q2.PROBE), bridge=q2.hashes(q2.smoke.BRIDGE),
                       inputs=pins, binaries=["d"*64, "e"*64, "f"*64],
                       captures=[self.record["checks"][key]["sha256"] for key in review.CONNECTED[1:]])
        self.log("Q2-receipt", json.dumps(receipt))
    def log(self, key, text):
        data = text.encode()
        name = "connected/" + key[3:] + ".json" if key in review.CONNECTED else key
        (self.root / name).write_bytes(data)
        self.record["checks"][key] = dict(candidate="joined", log=name, status="passed",
                                          sha256=hashlib.sha256(data).hexdigest())

    def gaps(self):
        return review.evidence(self.record, self.root, "joined")

    def test_repeat_preserves_evidence_and_rejects_local_edits(self):
        names = [item["log"] for item in self.record["checks"].values()]
        before = review.snapshot(self.root, names)
        self.assertEqual([], self.gaps())
        self.assertEqual([], self.gaps())
        self.assertEqual(before, review.snapshot(self.root, reversed(names)))
        (self.root / "documentation").write_text("changed")
        self.assertNotEqual(before, review.snapshot(self.root, names))
        self.assertTrue(self.gaps())

    def test_review_must_be_independent_and_cover_upgrade(self):
        self.record["reviewer"] = " Producer "
        self.assertTrue(self.gaps())
        self.record["reviewer"] = "reviewer"
        del self.record["checks"]["upgrade-recovery"]
        self.assertTrue(self.gaps())

    def test_resolution_needs_affected_rerun_on_joined_source(self):
        self.record["findings"].append(dict(issue="missing backup", resolution="prompt", reruns=["direct"]))
        self.assertTrue(self.gaps())
        self.log("direct", "scene upgrade")
        self.assertEqual([], self.gaps())
        self.record["checks"]["direct"]["candidate"] = "old"
        self.assertTrue(self.gaps())

    def test_native_reports_cannot_swap_engines_or_hide_unverified_results(self):
        report = json.loads((self.root / "Q4-unity").read_bytes())
        self.log("Q4-blender", json.dumps(report))
        self.assertTrue(self.gaps())
        report["plan"]["context"]["engine"] = "blender 1"
        report["violations"] = ["disk"]
        self.log("Q4-blender", json.dumps(report))
        self.assertTrue(self.gaps())
        report["violations"] = []
        report["capabilities"][FEATURES[0]] = "unverified"
        self.log("Q4-blender", json.dumps(report))
        self.assertTrue(self.gaps())

    def test_raw_blender_catalog_cannot_be_replaced_with_disk_or_omitted(self):
        path = self.root / "runs-blender"
        original = path.read_bytes()
        for index in (0, -1):
            runs = json.loads(original)
            runs[index]["before"]["recovery"]["embedded"]["index_sha256"] = "c"*64
            self.log(path.name, json.dumps(runs))
            self.assertTrue(self.gaps())
            runs = json.loads(original)
            runs[index]["after"]["recovery"]["disk_cache_bytes"] = 0
            self.log(path.name, json.dumps(runs))
            self.assertTrue(self.gaps())
            runs[index]["after"]["recovery"].pop("embedded")
            runs[index]["after"]["recovery"]["disk_cache_bytes"] = None
            self.log(path.name, json.dumps(runs))
            self.assertTrue(self.gaps())

    def test_planned_or_different_runtime_is_not_execution(self):
        path = self.root / "room-unreal"
        report = json.loads(path.read_bytes())
        report["status"] = "planned"
        self.log(path.name, json.dumps(report))
        self.assertTrue(self.gaps())
        report["status"] = "commands completed"
        report["runtime"]["version"] = "2"
        self.log(path.name, json.dumps(report))
        self.assertTrue(self.gaps())

    def test_connected_trial_and_each_linked_artifact_are_required(self):
        checks = self.record["checks"]
        for key in ("connected-unity", *review.CONNECTED):
            with self.subTest(key=key):
                saved = checks.pop(key)
                self.assertTrue(self.gaps())
                checks[key] = dict(saved, candidate="old")
                self.assertTrue(self.gaps())
                checks[key] = saved
        stage = self.root / "connected/desktop/room.scene"
        original = stage.read_bytes()
        stage.write_bytes(b"stale")
        self.assertTrue(self.gaps())
        stage.write_bytes(original)
        path = self.root / "connected-unity"
        trial = json.loads(path.read_bytes())
        for change in (dict(status="failed"), dict(runtime=dict(version="other")), dict(steps=[["test"]])):
            self.log("connected-unity", json.dumps(dict(trial, **change)))
            self.assertTrue(self.gaps())

    def test_capture_digest_and_connected_semantics_must_both_match(self):
        receipt = json.loads((self.root / "connected/receipt.json").read_bytes())
        second = json.loads((self.root / "connected/capture1.json").read_bytes())
        self.log("Q2-capture1", json.dumps(second, indent=1))
        self.assertTrue(self.gaps())
        for change in (dict(run="b"*32), dict(stage=0), dict(pid=99), dict(opened=0), dict(items=[])):
            with self.subTest(field=next(iter(change))):
                self.log("Q2-capture1", json.dumps(dict(second, **change)))
                receipt["captures"][1] = self.record["checks"]["Q2-capture1"]["sha256"]
                self.log("Q2-receipt", json.dumps(receipt))
                self.assertTrue(self.gaps())

    def test_comparison_needs_complete_report_and_original_measurements(self):
        report = json.loads((self.root / "Q4-unity").read_bytes())
        for path in ([(key,) for key in report] + [("plan", key) for key in report["plan"]]
                     + [("trials", 0, "values"), ("plan", "context", "room_sha256"),
                        ("plan", "builds", "baseline", "editor_sha256")]):
            with self.subTest(path=path):
                incomplete = copy.deepcopy(report)
                part = incomplete
                for key in path[:-1]:
                    part = part[key]
                del part[path[-1]]
                self.log("Q4-unity", json.dumps(incomplete))
                self.assertTrue(self.gaps())
        self.log("Q4-unity", json.dumps(report))
        for kind in review.INPUTS:
            key = kind + "-unity"
            saved = self.record["checks"].pop(key)
            self.assertTrue(self.gaps())
            self.record["checks"][key] = saved
        runs = json.loads((self.root / "runs-unity").read_bytes())
        runs[0]["idle_bytes"] += 1
        self.log("runs-unity", json.dumps(runs))
        self.assertTrue(self.gaps())

    def test_summary_alone_cannot_replace_artist_workflow(self):
        self.log("Q3", "30 checks, 0 failed")
        with self.assertRaises(ValueError):
            self.gaps()

    def test_declaration_alone_does_not_run_a_group(self):
        (self.root / "tests").mkdir()
        name = "tests/test_flow.cpp"
        (self.root / name).write_text("namespace {\nvoid helper() {}\n}  // namespace\nvoid run_flow() {}")
        runner = self.root / "tests/test_main.cpp"
        runner.write_text("extern void run_flow(); // run_flow();")
        self.assertTrue(review.registration(self.root, [name]))
        runner.write_text("extern void run_flow(); run_flow();")
        self.assertFalse(review.registration(self.root, [name]))

    def test_changes_needed_and_reused_reports_block_review(self):
        self.record["verdict"] = "changes needed"
        self.assertTrue(self.gaps())
        self.record["verdict"] = "approve"
        self.record["checks"]["source"] = self.record["checks"]["documentation"]
        self.assertTrue(self.gaps())

    def test_launchers_must_select_the_group_that_calls_the_fixture(self):
        folder = self.root / "tools/verification"
        folder.mkdir(parents=True)
        table = ""
        for name, symbol in (("artist_flow127", "run_artist_flow127_tests"),
                             ("connected_room127", "tests_connected_room127")):
            table += '{"p127_' + name + '", [] { extern void ' + symbol + '(); ' + symbol + '(); }},'
            (folder / (name + ".py")).write_text(f'subprocess.run([tests, "--group", "p127_{name}"])')
        self.assertFalse(review.launcher_gaps(self.root, table))
        self.assertTrue(review.launcher_gaps(self.root, table.replace("; tests_connected_room127();", ";")))
        (folder / "connected_room127.py").write_text(
            'subprocess.run([tests, "--group", "blockout"])  # "--group", "p127_connected_room127"')
        self.assertEqual(["connected_room127.py must select --group p127_connected_room127"],
                         review.launcher_gaps(self.root, table))

    def test_missing_board_row_blocks_review(self):
        board = self.root / review.BOARD
        board.parent.mkdir(parents=True)
        board.write_text("id,round\nC1,1459\n")
        self.assertTrue(review.documentation(self.root, set()))


if __name__ == "__main__":
    unittest.main()
