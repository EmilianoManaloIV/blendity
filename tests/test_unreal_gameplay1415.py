# SPDX-License-Identifier: GPL-2.0-or-later
"""CPU controls for interpreting disposable Unreal gameplay receipts."""
import json
from pathlib import Path
import runpy
import tempfile
import unittest

ROOT = Path(__file__).resolve().parents[1]
PROBES = ROOT / "tools/ll125/volumes/probes"
HELPERS = runpy.run_path(str(PROBES / "ue_volume.py"))
PORTS = {1: 40101, 2: 40102}
WORLD, SINK = "1010", "2020"
ACTOR = "HubPawn"
CLIENT = Path("Source/BlendityLiveLink/Private/BlendityLinkClient.cpp")
SYNC_END = 16
PHASES = ["mansion", "enabled", "triggerOff", "primitiveOff", "meshOff",
          "disabled", "disabledReconnect", "restored"]


def fixture(step, frame=0):
    """Spell out one ordered raw receipt from the separate gameplay lifetime."""
    generation = 1 if step < 7 else 2
    count = 18 + (step if generation == 1 else step - 6)
    rows = []
    receiver = 3006 if step == 7 else 3000 + step

    def mark(kind, first, second, bound):
        rows.append(f"game-{kind} {first} {second} {frame} {WORLD} {SINK} {bound}")

    if step == 7:
        frame += 1
        mark("pump", 1, 24, 1)
        mark("closed", 1, PORTS[1], 1)
    if step in (1, 7):
        mark("open", generation, PORTS[generation], int(step == 7))
        for applied in range(1, count + 1):
            active = receiver if step == 7 or applied >= SYNC_END - 1 else 0
            serial = generation * 100 + applied if active else 0
            rows.append(f"game-wire {generation} {applied} {int(applied == SYNC_END)} "
                        f"{active} {SINK} {serial}")
            if applied == SYNC_END - 2:
                frame += 1
                mark("pump", generation, applied, int(bool(active)))
    frame += 1
    mark("pump", generation, count, 1)
    rows.append(f"game-attach {step} {frame} {receiver} {SINK}")
    frame += 1
    group = 101 if step == 1 else 200
    retired = step in (3, 6, 7)
    flags = "0 0 -" if retired else "1 1 43"
    rows.append(f"game-ready {step} {group} {flags} {frame} {ACTOR}")
    if not retired:
        rows.extend([
            "game-site " + ("10 2" if step == 1 else "20 1") + " X=0 Y=0 Z=100",
            f"game-control {frame + 1} Enter {group} {ACTOR} 43 -1.00000000",
            f"game-control {frame + 4} Exit {group} {ACTOR} 43 -1.00000000",
        ])
        frame += 6
    mark("seal", step, count, 1)
    session = dict(port=PORTS[generation], messages=count, sync=[[PORTS[generation], SYNC_END]])
    return rows, generation, session


def inspect(step, lines, generation, session, previous=None):
    return HELPERS["gameplay_window"](
        "controls", step, [line.split() for line in lines], generation, session, previous)


def replace(lines, kind, replacement):
    return [replacement if line.startswith(f"game-{kind} ") else line for line in lines]


def find(lines, kind):
    return next(i for i, line in enumerate(lines) if line.startswith(f"game-{kind} "))


def replace_at(lines, index, value):
    return [*lines[:index], value, *lines[index + 1:]]


def change_wire(line, index, value):
    fields = line.split()
    fields[index] = str(value)
    return " ".join(fields)


def without_receiver(line):
    return change_wire(change_wire(line, 4, 0), 6, 0)


def run_through(step):
    previous = None
    for number in range(1, step + 1):
        start = previous["frame"] if previous else 0
        previous = inspect(number, *fixture(number, start), previous=previous)
    return previous


class UnrealGameplaySync(unittest.TestCase):
    def test_world_listener_and_actor_survive_disabled_reconnect_and_restoration(self):
        previous = None
        for step in range(1, 9):
            with self.subTest(step=step):
                start = previous["frame"] if previous else 0
                result = inspect(step, *fixture(step, start), previous=previous)
                self.assertEqual(result["identity"], [WORLD, SINK])
                self.assertEqual(result["actor"], ACTOR)
                self.assertEqual(result["generation"], 1 if step < 7 else 2)
                self.assertGreater(result["frame"], start)
                self.assertEqual(result["events"], [])
                previous = result

    def test_missing_pre_apply_tick_does_not_become_silent_sync(self):
        lines, generation, session = fixture(1)
        attachment = find(lines, "attach")
        malformed = {
            "late open": [lines[1], lines[0], *lines[2:]],
            "attachment first": [lines[0], lines[attachment], *lines[1:attachment],
                                 *lines[attachment + 1:]],
            "no tick": [line for line in lines if not line.startswith("game-pump ")],
            "no final seal": lines[:-1],
            "native failure": [*lines, "game-failed"],
        }
        for name, damaged in malformed.items():
            with self.subTest(name=name), self.assertRaises(RuntimeError):
                inspect(1, damaged, generation, session)

    def test_earlier_receipt_cannot_stand_in_for_a_reconnect(self):
        previous = run_through(6)
        lines, generation, session = fixture(7, previous["frame"])
        malformed = {
            "missing closure": [lines[0], *lines[2:]],
            "connection before closure": [lines[0], lines[2], lines[1], *lines[3:]],
            "lost old world": replace(lines, "closed", lines[1].replace(WORLD, "9999")),
            "replaced listener": replace(lines, "open", lines[2].replace(SINK, "9999")),
            "lost binding": replace(lines, "open", lines[2][:-1] + "0"),
            "skipped tick": replace(lines, "closed", lines[1].replace(
                f" {previous['frame'] + 1} ", f" {previous['frame'] + 2} ")),
        }
        for name, damaged in malformed.items():
            with self.subTest(name=name), self.assertRaises(RuntimeError):
                inspect(7, damaged, generation, session, previous)
        for stale in ([], [[PORTS[1], 16]], [[PORTS[2], session["messages"] + 1]]):
            with self.subTest(sync=stale), self.assertRaises(RuntimeError):
                inspect(7, lines, generation, dict(session, sync=stale), previous)

    def test_stale_transport_pump_cannot_prove_listener_continuity(self):
        previous = run_through(1)
        lines, generation, session = fixture(2, previous["frame"] + 1)
        frame = previous["frame"] + 1
        lines.insert(0, f"game-pump 1 18 {frame} {WORLD} {SINK} 1")
        with self.subTest(phase="same connection"), self.assertRaises(RuntimeError):
            inspect(2, lines, generation, session, previous)

        previous = run_through(6)
        lines, generation, session = fixture(7, previous["frame"])
        wrong = [lines[0].replace(" 24 ", " 1 "), *lines[1:]]
        with self.subTest(phase="reconnect"), self.assertRaises(RuntimeError):
            inspect(7, wrong, generation, session, previous)

    def test_every_applied_message_and_sync_marker_must_be_observed(self):
        lines, generation, session = fixture(1)
        middle = next(i for i, line in enumerate(lines) if line.startswith("game-wire 1 8 "))
        sync = next(i for i, line in enumerate(lines) if line.startswith(f"game-wire 1 {SYNC_END} "))
        after_sync = sync + 1
        attach = find(lines, "attach")
        changes = {
            "missing intermediate apply": lines[:middle] + lines[middle + 1:],
            "sync marker removed": replace_at(lines, sync, change_wire(lines[sync], 3, 0)),
            "listener replaced": replace_at(lines, middle, change_wire(lines[middle], 5, 9999)),
            "receiver missing at sync": replace_at(lines, sync, without_receiver(lines[sync])),
            "receiver created only at sync end": replace_at(
                lines, sync - 1, without_receiver(lines[sync - 1])),
            "receiver changed after sync": replace_at(
                lines, after_sync, change_wire(lines[after_sync], 4, 9999)),
            "unrelated later receiver": replace_at(lines, attach, lines[attach].replace("3001", "9999")),
        }
        for name, damaged in changes.items():
            with self.subTest(name=name), self.assertRaises(RuntimeError):
                inspect(1, damaged, generation, session)

    def test_reconnect_checks_each_message_on_the_previous_receiver(self):
        previous = run_through(6)
        lines, generation, session = fixture(7, previous["frame"])
        first_wire = find(lines, "wire")
        fake = [line.replace("3006", "9999") for line in lines]
        wrong_target = replace_at(lines, first_wire, without_receiver(lines[first_wire]))
        no_wire = [line for line in lines if not line.startswith("game-wire ")]
        initial, _, _ = fixture(1)
        prior_serial = next(line.split()[6] for line in reversed(initial)
                            if line.startswith("game-wire "))
        stale_tick = replace_at(lines, first_wire,
                                change_wire(lines[first_wire], 6, prior_serial))
        for damaged in (fake, wrong_target, no_wire, stale_tick):
            with self.assertRaises(RuntimeError):
                inspect(7, damaged, generation, session, previous)

    def test_each_active_wire_apply_requires_a_fresh_native_tick(self):
        for step, previous in ((1, None), (7, run_through(6))):
            start = previous["frame"] if previous else 0
            lines, generation, session = fixture(step, start)
            sync = next(i for i, line in enumerate(lines)
                        if line.startswith(f"game-wire {generation} {SYNC_END} "))
            following = sync + 1
            previous_serial = int(lines[sync].split()[6])
            row = lines[following]
            invalid = {
                "missing serial": row.rsplit(" ", 1)[0],
                "active receiver did not tick": change_wire(row, 6, 0),
                "reused serial within same pump": change_wire(row, 6, previous_serial),
                "backwards serial": change_wire(row, 6, previous_serial - 1),
            }
            for name, damaged in invalid.items():
                with self.subTest(step=step, name=name), self.assertRaises(RuntimeError):
                    inspect(step, replace_at(lines, following, damaged), generation, session, previous)
        lines, generation, session = fixture(1)
        inactive = find(lines, "wire")
        with self.assertRaises(RuntimeError):
            inspect(1, replace_at(lines, inactive, change_wire(lines[inactive], 6, 1)),
                    generation, session)

    def test_positive_control_requires_order_owner_profile_and_same_pawn(self):
        lines, generation, session = fixture(1)
        control = find(lines, "control")
        site = find(lines, "site")
        malformed = {
            "missing positive": [line for line in lines if not line.startswith("game-control ")],
            "reversed edges": [*lines[:control], lines[control + 1], lines[control], *lines[control + 2:]],
            "wrong owner": replace(lines, "site", lines[site].replace("10 2", "20 1")),
            "wrong profile": [line.replace(" 43 -1.", " 42 -1.") for line in lines],
            "wrong actor": [line.replace(f"Enter 101 {ACTOR}", "Enter 101 UnrelatedPawn") for line in lines],
        }
        for name, damaged in malformed.items():
            with self.subTest(name=name), self.assertRaises(RuntimeError):
                inspect(1, damaged, generation, session)

    def test_static_hook_registers_before_connect_and_activation(self):
        source = (PROBES / "HubObserve.cpp").read_text(encoding="utf8")
        start = source.index("bool Start()", source.index("struct FGameplayWindow"))
        pre_spawn = source.index("AddOnActorPreSpawnInitialization", start)
        self.assertLess(source.index("BeginPlayInTestWorld", start), pre_spawn)
        receive = source.index("bool Receive(", pre_spawn)
        spawn = source.index("SpawnActorDeferred", receive)
        self.assertLess(source.index("Sink->Listening()", spawn), source.index("FinishSpawning", spawn))
        start_call = source.index("Gameplay->Start()")
        self.assertLess(start_call, source.index('Mark(TEXT("open")', start_call))
        self.assertLess(source.index('Mark(TEXT("open")', start_call),
                        source.index("Client.ConnectTo", start_call))

    def test_static_native_tick_receipt_follows_the_inherited_tick(self):
        handler = (PROBES / "HubVolumeHandler.h").read_text(encoding="utf8")
        tick = handler.index("void Tick(", handler.index("class AHubGameplayGroup"))
        self.assertLess(handler.index("Super::Tick(DeltaSeconds);", tick),
                        handler.index("CompletedFrame = GFrameCounter;", tick))

        observer = (PROBES / "HubObserve.cpp").read_text(encoding="utf8")
        advance = observer.index("bool Advance()")
        verified = observer.index("Group->CompletedFrame == RuntimeFrame", advance)
        self.assertLess(observer.index("Game.TickTestWorld(", advance), verified)
        receive = observer.index("bool Receive(", verified)
        self.assertLess(observer.index("if (!Advance() ||", receive),
                        observer.index('TEXT("game-wire ', receive))


class UnrealGameplayJournal(unittest.TestCase):
    def setUp(self):
        scratch = tempfile.TemporaryDirectory(prefix=".ue1415-test-", dir=ROOT)
        self.addCleanup(scratch.cleanup)
        self.root = Path(scratch.name)

    @staticmethod
    def put(root, name, data):
        (root / name).write_text(data, encoding="utf8")

    def start(self, case):
        root = self.root / case
        root.mkdir()
        if case == "controls":
            self.put(root, "plan.json", json.dumps(dict(
                case=case, phases=PHASES, session="first", reconnectedSession="second")))
        journal = HELPERS["Journal"](root, case)
        self.put(root, "port.txt", str(PORTS[1]))
        hello = dict(t="client", vg=1, ll125=f"1|{'a' * 32}|ready|transport=1")
        self.put(root, "ue-hello.jsonl", json.dumps(hello) + "\n")
        self.put(root, "ue-sync.txt", f"{PORTS[1]} 16\n")
        return root, journal

    def record(self, journal, step, lines, generation, session):
        count = session["messages"]
        native = "\n".join([f"step {step} {journal.case} 1 {count}", *lines]) + "\n"
        self.put(journal.root, "ue-native.txt", native)
        journal.record(step, [f"transport {generation} {session['port']} {count}"])
        saved = json.loads((journal.out / f"{step}.raw").read_text(encoding="utf8"))
        self.assertEqual(saved["native"], native.splitlines())

    @staticmethod
    def data(journal, topic):
        path = journal.out / f"{topic}.jsonl"
        if path.exists():
            return [json.loads(row)["data"] for row in path.read_text(encoding="utf8").splitlines()]
        return []

    def test_staged_wire_hook_runs_inline_after_applied_message(self):
        plugin = self.root / "Lobby/Plugins/BlendityLiveLink"
        staged = plugin / CLIENT
        staged.parent.mkdir(parents=True)
        self.put(plugin.parent.parent, "Lobby.uproject", "{}")
        original = ROOT / "bridges/unreal/BlendityLiveLink" / CLIENT
        original_bytes = original.read_bytes()
        staged.write_bytes(original_bytes)
        (staged.parent / "HubVolumeHandler.h").write_bytes(
            (PROBES / "HubVolumeHandler.h").read_bytes())

        HELPERS["stage_client"](plugin)
        source = staged.read_text(encoding="utf8")
        apply = source.index("Applier->Apply(M);")
        hook = source.index('HubGameplayApplied(Applier->Volumes, Messages + 1, M.type == "sync_end"', apply)
        self.assertLess(hook, source.index("Messages++;", apply))
        self.assertLess(hook, source.index("ue-sync.txt", apply))
        self.assertEqual(original.read_bytes(), original_bytes)

    def test_gameplay_callbacks_stay_separate_from_positive_control_and_later_route(self):
        _, journal = self.start("controls")
        lines, generation, session = fixture(1)
        attach = find(lines, "attach")
        frame = int(lines[attach].split()[2])
        lines[attach + 1:attach + 1] = [
            f"game-event {frame} Enter 101 {ACTOR} 43 -1.00000000",
            f"game-event {frame + 1} Cancel 101 {ACTOR} 43 -1.00000000",
        ]
        lines.extend(["begin 1", "callback 9 Stay 101 LaterPawn 43 -1.00000000", "end"])
        self.record(journal, 1, lines, generation, session)
        event, = self.data(journal, "events")
        self.assertTrue(event["syncObserved"])
        self.assertEqual(event["syncEvents"], ["Enter", "Cancel"])
        self.assertEqual(event["events"], ["Stay"])
        self.assertTrue(any("Unexpected gameplay callback" in row["reason"]
                            for row in self.data(journal, "gaps")))

    def test_editor_and_later_route_cannot_supply_missing_gameplay_receipt(self):
        _, journal = self.start("controls")
        _, generation, session = fixture(1)
        lines = [
            f"editor-start 1 {PORTS[1]} 1",
            "editor-attach SavedAlarm 43 1",
            "editor-connect",
            "editor-detach SavedAlarm 43 1",
            f"editor-end {session['messages']} 1",
            "begin 1",
            "callback 9 Enter 101 LaterPawn 43 -1.00000000",
            "end",
        ]
        self.record(journal, 1, lines, generation, session)
        transport, = self.data(journal, "sessions")
        self.assertTrue(transport["editorWindow"]["complete"])
        event, = self.data(journal, "events")
        self.assertNotIn("syncObserved", event)
        self.assertNotIn("syncEvents", event)
        self.assertTrue(any("Gameplay listener unavailable" in row["reason"]
                            for row in self.data(journal, "gaps")))

    def test_deleted_editor_window_keeps_its_own_gap_with_complete_gameplay(self):
        _, journal = self.start("controls")
        self.record(journal, 1, *fixture(1))
        event, = self.data(journal, "events")
        self.assertTrue(event["syncObserved"])
        self.assertEqual(event["syncEvents"], [])
        self.assertTrue(any("editor" in row["reason"].lower() for row in self.data(journal, "gaps")))

    def test_unsupported_case_keeps_gap_even_with_valid_gameplay_shaped_rows(self):
        root, journal = self.start("effects")
        self.put(root, "plan.json", json.dumps(dict(
            case="effects", phases=["effects"], session="first", reconnectedSession="second")))
        self.record(journal, 1, *fixture(1))
        self.assertEqual(self.data(journal, "events"), [])
        self.assertTrue(any("gameplay alarm receiver" in row["reason"]
                            for row in self.data(journal, "gaps")))


if __name__ == "__main__":
    unittest.main()
