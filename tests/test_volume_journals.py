# SPDX-License-Identifier: GPL-2.0-or-later
"""CPU controls for 1386, using only temporary test doubles.

Acceptance cases decided from the spec and frozen v1 contract:
* Parse a valid receipt and reject duplicate, stale, malformed or unbound rows.
* Reject missing closure, reused session/port, unobserved or unsupported controls.
* Reject changed wall identity, missing parts, stale save, reused PID and false movement.
* Guard read-only audit, conflicting supplements and failed checker export.
* Exercise offline launch requirements without any native process.
"""
import hashlib
import json
from pathlib import Path
import sys
import tempfile
import unittest
from unittest.mock import patch

TOOLS = Path(__file__).resolve().parents[1] / "tools/ll125/volumes"
with patch.object(sys, "path", [str(TOOLS), *sys.path]):
    import journal
    from journal_inputs import Case, Evidence, decode, tracks


class JournalTests(unittest.TestCase):
    def setUp(self):
        scratch = tempfile.TemporaryDirectory()
        self.addCleanup(scratch.cleanup)
        self.run_dir = Path(scratch.name).resolve()
        self.folder = self.run_dir / "supplement/wall"
        self.peer = self.folder / "godot"
        self.peer.mkdir(parents=True)
        self.mixed = dict(revision="a"*40, binary="b"*64)
        self.plan = dict(self.mixed, case="wall", session="123a", reconnectedSession="123b",
                         phases=["before", "reconnected", "refreshed"])
        self.write("plan.json", json.dumps(self.plan))
        for name, value in (("port.txt", "4141"), ("port2.txt", "4142"),
                            ("godot.closed", "123a"), ("godot-1.ok", "123a"),
                            ("godot-2.ok", "123b"), ("godot-3.ok", "123b"),
                            ("godot/native.log", "temporary test double")):
            self.write(name, value)

    def write(self, name, value):
        (self.folder / name).write_text(value, encoding="utf8")

    def case(self):
        return Case(Evidence(self.run_dir), "godot", "wall", self.mixed)

    def row(self, tick, **data):
        return dict(engine="godot", case="wall", tick=tick, pid=2 if tick == 4 else 1,
                    generation=[1, 2, 2, 0][tick-1], phase=(self.plan["phases"] + ["offline"])[tick-1],
                    session=["123a", "123b", "123b", "offline"][tick-1],
                    raw="godot/native.log", data=data)

    def rows(self, topic, rows):
        self.write("godot/" + topic + ".jsonl", "".join(json.dumps(r)+"\n" for r in rows))

    def test_receipts_bind_to_peer_phase_process_and_artifact(self):
        row = self.row(1, observed=True)
        self.rows("events", [row])
        case = self.case()
        self.assertEqual(case.get("events", 1), {"observed": True})
        self.assertEqual(case.evidence.hashes["supplement/wall/godot/native.log"],
                         hashlib.sha256((self.peer / "native.log").read_bytes()).hexdigest())
        for key, bad in (("engine", "unity"), ("phase", "offline"), ("tick", True),
                         ("tick", 5), ("session", "123b"), ("generation", True),
                         ("pid", 0), ("data", []), ("raw", None), ("raw", "godot/../plan.json"),
                         ("raw", "godot/missing"), ("raw", "godot/events.jsonl"),
                         ("raw", "godot/events.JSONL")):
            with self.subTest(key=key, bad=bad), self.assertRaises((ValueError, OSError)):
                self.rows("events", [dict(row, **{key: bad})])
                self.case().load("events")
        self.write("godot/native.log", "  ")
        self.rows("events", [row])
        with self.assertRaises(ValueError):
            self.case().load("events")

    def test_ambiguous_or_stale_rows_block_ingest(self):
        for invalid in ('{"a":1,"a":2}', '{"x":NaN}', '[1e500]', '{'):
            with self.subTest(invalid=invalid), self.assertRaises(ValueError):
                decode(invalid)
        for ticks in ([1, 1], [2, 1]):
            self.rows("events", [self.row(i) for i in ticks])
            with self.assertRaises(ValueError):
                self.case().load("events")

    def test_reconnect_needs_new_endpoint_and_matching_closure(self):
        self.case()
        for name, bad in (("port2.txt", "4141"), ("godot.closed", "123b"),
                          ("godot-2.ok", "123a")):
            original = (self.folder / name).read_text()
            self.write(name, bad)
            with self.subTest(name=name), self.assertRaises(ValueError):
                self.case()
            self.write(name, original)
        for key, bad in (("binary", "c"*64), ("revision", "e"*40), ("reconnectedSession", "123a")):
            self.write("plan.json", json.dumps(dict(self.plan, **{key: bad})))
            with self.subTest(key=key), self.assertRaises(ValueError):
                self.case()

    def test_both_online_handshakes_required_and_offline_must_stay_disconnected(self):
        first = self.row(1, port=4141, capabilities=["vg124"], syncEnd=True)
        second = self.row(2, port=4142, capabilities=["vg124"], syncEnd=True)
        self.rows("sessions", [first, second])
        self.case().transport()
        for tail in ([], [second, self.row(4, **second["data"])],
                     [dict(second, data=dict(second["data"], syncEnd=False))],
                     [dict(second, data=dict(second["data"], capabilities=["other"]))]):
            self.rows("sessions", [first, *tail])
            with self.subTest(tail=tail), self.assertRaises(ValueError):
                self.case().transport()

    def test_saved_wall_must_survive_refresh_and_fresh_offline_process(self):
        self.write("godot/project", "project")
        save = dict(savedPath="godot/project", savedSha256=hashlib.sha256(b"project").hexdigest())
        parts = [str(i) for i in range(1, 67)]
        rows = [self.row(t, parts=parts, manualId="local", manualManaged=False, manualCenterMm=125,
                         firstXmm=300 if t < 3 else 50, **(save if t >= 3 else {}))
                for t in range(1, 5)]
        rows[-1]["data"]["networkConnected"] = False
        self.rows("wall", rows)
        self.assertEqual(journal.wall(self.case())["parts"], parts)
        for tick, change in ((1, dict(parts=parts[:-1]+["1"])), (2, dict(manualId="other")),
                             (2, dict(manualManaged=True)), (3, dict(firstXmm=300)),
                             (4, dict(manualCenterMm=126)), (4, dict(networkConnected=True)),
                             (4, dict(savedSha256="0"*64))):
            broken = rows.copy()
            broken[tick-1] = dict(rows[tick-1], data=dict(rows[tick-1]["data"], **change))
            self.rows("wall", broken)
            with self.subTest(change=change), self.assertRaises(ValueError):
                journal.wall(self.case())
        self.rows("wall", rows[:3] + [dict(rows[-1], pid=1)])
        with self.assertRaises(ValueError):
            journal.wall(self.case())

    def test_silence_requires_observed_windows(self):
        for sync in (True, False):
            self.assertEqual(journal.observed(dict(events=[], syncEvents=[], observed=True,
                                                   syncObserved=True), sync), [])
            with self.assertRaises(ValueError):
                journal.observed(dict(events=[], syncEvents=[], observed=False, syncObserved=False), sync)

    def test_walk_trace_rejects_missing_ticks_and_nonfinite_positions(self):
        path = self.run_dir / "unity-walks.txt"
        for line in ("0 1 2 (0,0,0)", "0 1 1 (0,NaN,0)", "0 1 1 (0,0,0)\n0 1 1 (0,0,0)"):
            path.write_text(line)
            with self.subTest(line=line), self.assertRaises(ValueError):
                tracks(Evidence(self.run_dir), self.run_dir, "unity")

    def test_sensor_counts_alone_do_not_prove_handoff(self):
        scopes = [["room1"], ["room1", "cell2"], ["cell2"], [], ["cell2"], []]
        rows = [dict(sensor="31", scopes=names, resident=int(bool(names)), inside=i < 3,
                     observed=True, events={0: ["Enter"], 3: ["Exit"]}.get(i, []))
                for i, names in enumerate(scopes)]

        def read():
            self.rows("cells", [self.row(1, installations=rows)])
            return journal.cells(self.case(), True)

        self.assertEqual(read()["cellEvents"], ["Enter", "Exit"])
        rows[3]["events"] = []
        rows[1]["events"] = ["Exit"]
        with self.assertRaisesRegex(ValueError, "cell transition"):
            read()
        rows[3]["events"] = ["Exit"]
        rows[1]["events"] = []
        initial = rows[1]
        for change in (dict(sensor="32"), dict(scopes=["room1", "room1"]),
                       dict(resident=2), dict(observed=False), dict(inside=False)):
            rows[1] = dict(initial, **change)
            with self.subTest(change=change), self.assertRaises(ValueError):
                read()

    def test_audit_rejects_conflicting_supplement_without_replacing_it(self):
        existing = self.run_dir / "godot.volumes.json"
        existing.write_bytes(b'{"walks":[1]}')
        with patch.object(journal, "peer", return_value={"walks": []}), patch.object(
                journal.check, "validate", return_value=dict(complete=True)):
            for engine in journal.check.baseline.ENGINES:
                for name in journal.check.baseline.CASES:
                    (self.run_dir / f"{engine}.{name}.json").write_text("{}")
            report = journal.audit(self.run_dir, self.run_dir, self.mixed["revision"])
        self.assertFalse(report["complete"])
        self.assertIn("existing", report["errors"]["godot"])
        self.assertEqual(existing.read_bytes(), b'{"walks":[1]}')
        self.assertEqual(list(self.run_dir.glob("*.volumes.json")), [existing])
        self.assertFalse((self.run_dir / journal.INDEX).exists())

    def test_failed_joint_check_leaves_run_untouched(self):
        with patch.object(journal, "peer", return_value={"walks": []}), patch.object(
                journal.check, "validate", return_value=dict(complete=False, errors={"baseline": "bad"})):
            for engine in journal.check.baseline.ENGINES:
                for name in journal.check.baseline.CASES:
                    (self.run_dir / f"{engine}.{name}.json").write_text("{}")
            report = journal.audit(self.run_dir, self.run_dir, self.mixed["revision"], export=True)
            self.assertEqual(report["errors"], {"checker": {"baseline": "bad"}})
            self.assertFalse(list(self.run_dir.glob("*.volumes.json")))
            self.assertFalse((self.run_dir / journal.INDEX).exists())

    def test_export_collision_preserves_existing_file_and_rolls_back_new_one(self):
        existing = self.run_dir / "unity.volumes.json"
        existing.write_bytes(b"unchanged")
        with self.assertRaises(FileExistsError):
            journal.emit(self.run_dir, {"godot.volumes.json": b"new", existing.name: b"new"})
        self.assertEqual(existing.read_bytes(), b"unchanged")
        self.assertFalse((self.run_dir / "godot.volumes.json").exists())


if __name__ == "__main__":
    unittest.main()
