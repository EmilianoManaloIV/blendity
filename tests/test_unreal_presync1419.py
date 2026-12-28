# SPDX-License-Identifier: GPL-2.0-or-later
"""CPU controls for task 1419. Fixture rows do not establish native Unreal behavior."""
import json
from pathlib import Path
import runpy
import tempfile
import unittest

ROOT = Path(__file__).resolve().parents[1]
PROBES = ROOT / "tools/ll125/volumes/probes"
COLLECTOR = runpy.run_path(str(PROBES / "ue_volume.py"))
PORT, WORLD, SINK, RECEIVER = 40101, 1010, 2020, 3030
ACTOR = "HubPawn"
SYNC, ACTIVATION, COUNT = 33, 40, 43


def receipt(case, activation=ACTIVATION, watched=True):
    """Represent a connect, two pumps, then the real receiver's positive control."""
    profile = 42 if case == "mixed" else 43
    rows = []
    frame = 0

    def mark(kind, first, second, bound):
        rows.append(f"game-{kind} {first} {second} {frame} {WORLD} {SINK} {bound}")

    def watch(applied):
        rows.append(f"game-watch 1 {applied} {PORT} {WORLD} {SINK} {100 + applied} {ACTOR}")

    if watched:
        watch(0)
    mark("open", 1, PORT, 0)
    frame += 1
    mark("pending", 1, 0, 0)
    for applied in range(1, COUNT + 1):
        if watched and applied < activation:
            watch(applied)
        if watched and applied == activation:
            rows.append(f"game-bind 1 {applied} {RECEIVER} {SINK} 101 {profile}")
        receiver = RECEIVER if applied >= activation else 0
        tick = 100 + applied if receiver else 0
        rows.append(f"game-wire 1 {applied} {int(applied == SYNC)} {receiver} {SINK} {tick}")
        if applied in (SYNC, COUNT):
            frame += 1
            mark("pump", 1, applied, int(bool(receiver)))
    rows.append(f"game-attach 1 {frame} {RECEIVER} {SINK}")
    frame += 1
    rows.extend([
        f"game-ready 1 101 1 1 {profile} {frame} {ACTOR}",
        "game-site 10 2 X=0 Y=0 Z=100",
        f"game-control {frame + 1} Enter 101 {ACTOR} {profile} -1.00000000",
        f"game-control {frame + 4} Exit 101 {ACTOR} {profile} -1.00000000",
    ])
    frame += 6
    mark("seal", 1, COUNT, 1)
    return rows


def index_of(rows, prefix):
    return next(index for index, row in enumerate(rows) if row.startswith(prefix))


def edit(rows, prefix, transform):
    index = index_of(rows, prefix)
    return [*rows[:index], *transform(rows[index]), *rows[index + 1:]]


def change_field(row, index, value):
    fields = row.split()
    fields[index] = str(value)
    return [" ".join(fields)]


class UnrealPreSyncJournal(unittest.TestCase):
    def setUp(self):
        scratch = tempfile.TemporaryDirectory(prefix=".ue1419-test-", dir=ROOT)
        self.addCleanup(scratch.cleanup)
        self.scratch = Path(scratch.name)
        self.sample = 0

    @staticmethod
    def topic(journal, name):
        path = journal.out / f"{name}.jsonl"
        if not path.exists():
            return []
        return [json.loads(line)["data"] for line in path.read_text(encoding="utf8").splitlines()]

    def capture(self, case, rows, sync_receipts=(SYNC,)):
        self.sample += 1
        root = self.scratch / str(self.sample) / case
        root.mkdir(parents=True)
        if case == "controls":
            (root / "plan.json").write_text(
                json.dumps(dict(case=case, phases=["mansion"],
                                session="first-session", reconnectedSession="second-session")),
                encoding="utf8")
        journal = COLLECTOR["Journal"](root, case)
        (root / "port.txt").write_text(str(PORT), encoding="utf8")
        (root / "ue-sync.txt").write_text("".join(f"{PORT} {index}\n" for index in sync_receipts), encoding="utf8")
        hello = dict(t="client", vg=1, ll125=f"1|{'a' * 32}|ready|transport=1")
        (root / "ue-hello.jsonl").write_text(json.dumps(hello) + "\n", encoding="utf8")
        native = [f"step 1 {case} 1 {COUNT}"]
        if case == "mixed":
            native.append("mixed 1 HubIndependent impact")
        native.extend(rows)
        (root / "ue-native.txt").write_text("\n".join(native) + "\n", encoding="utf8")
        journal.record(1, [f"transport 1 {PORT} {COUNT}"])
        raw = json.loads((journal.out / "1.raw").read_text(encoding="utf8"))
        self.assertEqual(raw["native"], native)
        return journal

    def assert_gameplay_gap(self, rows, sync_receipts=(SYNC,)):
        journal = self.capture("mixed", rows, sync_receipts)
        self.assertTrue(any("Gameplay listener unavailable" in data["reason"]
                            for data in self.topic(journal, "gaps")))
        self.assertTrue(all("syncObserved" not in data and "syncEvents" not in data
                            for data in self.topic(journal, "events")))
        session, = self.topic(journal, "sessions")
        self.assertNotIn("gameplayWindow", session)
        self.assertTrue(session["syncEnd"])
        return journal

    def test_delayed_discovery_reports_binding_and_marker_separately(self):
        for case in ("mixed", "controls"):
            for activation in (SYNC - 1, ACTIVATION):
                with self.subTest(case=case, activation=activation):
                    journal = self.capture(case, receipt(case, activation))
                    event, = self.topic(journal, "events")
                    self.assertTrue(event["syncObserved"])
                    self.assertEqual(event["syncEvents"], [])
                    session, = self.topic(journal, "sessions")
                    self.assertEqual(session["gameplayWindow"], dict(
                        watchedBeforeConnect=True, alarmFirstBound=activation, syncEnds=[SYNC]))

    def test_native_watch_exercises_the_delegate_before_claiming_coverage(self):
        source = (PROBES / "HubObserve.cpp").read_text(encoding="utf8")
        witness = source[source.index("bool Watch("):source.index("bool Receive(")]
        arrival = source[source.index("void Spawned("):source.index("bool Start()")]
        self.assertIn("LastSpawn = Actor", arrival)
        self.assertLess(witness.index("SpawnActor<AActor>"), witness.index("LastSpawn.Get() != Witness"))
        self.assertLess(witness.index("!Advance()"), witness.index("TActorIterator<ABlendityVolumeGroup>"))
        self.assertLess(witness.index("TActorIterator<ABlendityVolumeGroup>"), witness.index('"game-watch '))
        connect = source.index("Client.ConnectTo")
        opening = source.rindex("Gameplay->Watch(0)", 0, connect)
        self.assertLess(source.rindex("Gameplay->Start()", 0, opening), opening)
        apply = source[source.index("bool Receive("):source.index("bool Apply(")]
        self.assertLess(apply.index("!Resolve(J, Members)"), apply.index("SpawnActorDeferred"))
        self.assertLess(apply.index("Current->HasActorBegunPlay()"), apply.index('"game-bind '))
        self.assertLess(apply.index('"game-bind '), apply.index("FinishSpawning"))
        self.assertLess(apply.index("!Current && !Watch(Count)"), apply.index('"game-wire '))

    def test_duplicate_or_future_marker_receipts_leave_a_gameplay_gap(self):
        for sync_receipts in ((SYNC, SYNC), (SYNC, COUNT + 1), (COUNT + 1, SYNC)):
            with self.subTest(sync_receipts=sync_receipts):
                self.assert_gameplay_gap(receipt("mixed"), sync_receipts)

    def test_older_early_receipt_still_requires_activation_before_marker(self):
        early = self.capture("mixed", receipt("mixed", SYNC - 1, watched=False))
        event, = self.topic(early, "events")
        self.assertTrue(event["syncObserved"])
        session, = self.topic(early, "sessions")
        self.assertNotIn("gameplayWindow", session)
        self.assert_gameplay_gap(receipt("mixed", watched=False))

    def test_missing_or_discontinuous_watch_does_not_certify_late_sync(self):
        good = receipt("mixed")
        marker = index_of(good, f"game-wire 1 {SYNC} ")
        reordered = good.copy()
        reordered[marker - 1:marker + 1] = reversed(reordered[marker - 1:marker + 1])
        invalid = {
            "no preconnect witness": good[1:],
            "preconnect witness follows open": [good[1], good[0], *good[2:]],
            "no witness at early marker": edit(good, f"game-watch 1 {SYNC} ", lambda row: []),
            "no witness after marker": edit(good, f"game-watch 1 {SYNC + 1} ", lambda row: []),
            "witness follows apply": reordered,
            "witness from another port": edit(good, "game-watch 1 1 ", lambda row: change_field(row, 3, PORT + 1)),
            "witness from another world": edit(good, "game-watch 1 1 ", lambda row: change_field(row, 4, WORLD + 1)),
            "witness from another sink": edit(good, "game-watch 1 1 ", lambda row: change_field(row, 5, SINK + 1)),
            "witness from another pawn": edit(good, "game-watch 1 1 ", lambda row: change_field(row, 7, "OtherPawn")),
            "witness reused old tick": edit(good, "game-watch 1 1 ", lambda row: change_field(row, 6, 100)),
            "witness reused apply index": edit(good, "game-watch 1 2 ", lambda row: change_field(row, 2, 1)),
        }
        for description, rows in invalid.items():
            with self.subTest(description=description):
                self.assert_gameplay_gap(rows)

    def test_marker_activation_absent_receiver_and_broken_crossing_leave_gaps(self):
        good = receipt("mixed")
        first = f"game-wire 1 {ACTIVATION} "
        bind = f"game-bind 1 {ACTIVATION} "
        invalid = {
            "activation at marker": receipt("mixed", SYNC),
            "no applied group": receipt("mixed", COUNT + 1),
            "missing native binding": edit(good, bind, lambda row: []),
            "binding from another apply": edit(good, bind, lambda row: change_field(row, 2, ACTIVATION - 1)),
            "binding from another sink": edit(good, bind, lambda row: change_field(row, 4, SINK + 1)),
            "reused inactive tick": edit(good, first, lambda row: change_field(row, 6, 100 + ACTIVATION - 1)),
            "replaced runtime group": edit(good, first, lambda row: change_field(row, 4, RECEIVER + 1)),
            "different control pawn": edit(good, "game-control 5 ", lambda row: change_field(row, 4, "OtherPawn")),
            "missing control exit": edit(good, "game-control 8 ", lambda row: []),
        }
        for description, rows in invalid.items():
            with self.subTest(description=description):
                self.assert_gameplay_gap(rows)

    def test_callbacks_preserve_raw_events_and_require_the_correct_frame_and_identity(self):
        good = receipt("mixed")
        wire = f"game-wire 1 {ACTIVATION} "
        current = f"game-event 2 Enter 101 {ACTOR} 42 -1.00000000"
        valid = edit(good, wire, lambda row: [current, row])
        next_tick = f"game-event 3 Exit 101 {ACTOR} 42 -1.00000000"
        valid = edit(valid, f"game-pump 1 {COUNT} ", lambda row: [next_tick, row])
        ready = f"game-event 4 Cancel 101 {ACTOR} 42 -1.00000000"
        valid = edit(valid, "game-ready 1 ", lambda row: [ready, row])
        captured = self.capture("mixed", valid)
        event, = self.topic(captured, "events")
        self.assertEqual(event["syncEvents"], ["Enter", "Exit", "Cancel"])
        self.assertTrue(any("Unexpected gameplay callback" in data["reason"]
                            for data in self.topic(captured, "gaps")))
        invalid = {
            "callback while no alarm exists": edit(good, "game-watch 1 1 ", lambda row: [current, row]),
            "callback from prior pump": edit(good, wire, lambda row: [current.replace("event 2", "event 1"), row]),
            "callback for another group": edit(good, wire, lambda row: [current.replace("Enter 101", "Enter 200"), row]),
            "callback for another pawn": edit(good, wire, lambda row: [current.replace(ACTOR, "OtherPawn"), row]),
            "callback from a future pump": edit(good, wire, lambda row: [next_tick, row]),
            "prior-frame callback before pump stamp": edit(good, f"game-pump 1 {COUNT} ", lambda row: [current, row]),
            "prior-frame callback before ready stamp": edit(good, "game-ready 1 ", lambda row: [next_tick, row]),
        }
        for description, rows in invalid.items():
            with self.subTest(description=description):
                self.assert_gameplay_gap(rows)


if __name__ == "__main__":
    unittest.main()
