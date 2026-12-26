# SPDX-License-Identifier: GPL-2.0-or-later
"""CPU fixture controls for the Unreal probe. These rows are not live evidence."""
import json
from pathlib import Path
import runpy
import tempfile
import unittest

ROOT = Path(__file__).resolve().parents[1]
PROBE = runpy.run_path(str(ROOT / "tools/ll125/volumes/probes/ue_volume.py"))
ROUTE_Y = (-2000, 0, 0, -2000, 500, -2000, 1000, -2000)
ACTOR = "CrossingActor"
PHASES = ("mansion", "enabled", "triggerOff", "primitiveOff", "meshOff",
          "disabled", "disabledReconnect", "restored")


def editor_rows(generation, port, messages, group=None, callbacks=()):
    rows = [f"editor-start {generation} {port} 1"]
    if group:
        rows.append(f"editor-attach {group} 1")
    rows.append("editor-connect")
    rows.extend(callbacks)
    if group:
        rows.append(f"editor-detach {group} 200 1")
    return [*rows, f"editor-end {messages} {int(bool(group))}"]


def callback(frame, event, actor=ACTOR, profile=43):
    return f"callback {frame} {event} 200 {actor} {profile} -1.00000000"


def alarm_rows(enabled, callbacks=()):
    rows = (["profile 200 43 trigger alarm 1 {}", "begin 3", "binding 200 43 0 1",
             "alarm 1 1 1 1 1"] if enabled else ["begin 3", "alarm 0 0 0 0 1"])
    for frame in range(1, 25):
        y = ROUTE_Y[(frame - 1) // 3]
        rows.extend(row for row in callbacks if int(row.split()[1]) == frame)
        rows.append(f"target {frame} {ACTOR} X=0.000 Y={y}.000 Z=100.000")
    return [*rows, "alarm-end 1", "local-unload", "end"]


def observations(step, rows, prior_positive=False):
    return list(PROBE["observations"]("controls", step, [row.split() for row in rows], prior_positive))


def events(records):
    return [data for topic, data in records if topic == "events"]


class UnrealListenerWindows(unittest.TestCase):
    def assert_unobserved(self, records):
        self.assertFalse(any(event["observed"] for event in events(records)))
        self.assertTrue(any("alarm" in data["reason"].lower() for topic, data in records if topic == "gaps"))

    def test_editor_only_evidence_preserves_callback_order_and_no_gameplay_claim(self):
        group = "EditorVolume"
        callback_rows = [f"editor-callback 0 Enter {group} EditorActor 43 -1.00000000",
                         f"editor-callback 0 Exit {group} EditorActor 43 -1.00000000"]
        rows = editor_rows(2, 42002, 27, group, callback_rows)
        window = PROBE["editor_window"]([row.split() for row in rows], 2, dict(port=42002, messages=27))
        self.assertTrue(window["complete"])
        self.assertEqual(window["beforeConnect"], [group])
        self.assertEqual(window["callbacks"], [row.split()[2:] for row in callback_rows])
        self.assertEqual(events(observations(7, rows)), [])

    def test_editor_attachment_after_connect_or_incomplete_detach_cannot_cover_sync(self):
        group = "EditorVolume"
        valid = editor_rows(2, 42002, 27, group)
        cases = {
            "empty world": editor_rows(2, 42002, 27),
            "group spawned during bake": [valid[0], valid[2], valid[1], *valid[3:]],
            "failed attachment": [valid[0], f"editor-attach {group} 0", *valid[2:]],
            "callback after detach": [*valid[:-1], f"editor-callback 0 Exit {group} Pawn 43 -1", valid[-1]],
            "callback on another group": [*valid[:3], "editor-callback 0 Exit Other Pawn 43 -1", *valid[3:]],
            "stale generation": editor_rows(1, 42002, 27, group),
            "wrong port": editor_rows(2, 42001, 27, group),
            "missing bake boundary": valid[:-1],
            "stale bake boundary": editor_rows(2, 42002, 26, group),
        }
        for name, rows in cases.items():
            with self.subTest(name=name):
                window = PROBE["editor_window"]([row.split() for row in rows], 2, dict(port=42002, messages=27))
                self.assertFalse(window["complete"])

    def test_alarm_retains_every_callback_in_native_order(self):
        sequence = [callback(4, "Enter"), callback(5, "Stay"), callback(5, "Stay"), callback(10, "Exit")]
        records = observations(8, alarm_rows(True, sequence))
        self.assertEqual(events(records), [dict(events=["Enter", "Stay", "Stay", "Exit"], observed=True)])

        sequence[1] = callback(5, "Stay", actor="OtherActor")
        records = observations(8, alarm_rows(True, sequence))
        self.assert_unobserved(records)
        self.assertEqual(events(records)[0]["events"], ["Enter", "Stay", "Stay", "Exit"])

    def test_alarm_enabled_binding_failure_and_missing_or_wrong_member_remain_gaps(self):
        valid = alarm_rows(True, (callback(4, "Enter"), callback(10, "Exit")))
        cases = {
            "enabled binding failure": [row.replace("binding 200 43 0 1", "binding 200 43 0 0") for row in valid],
            "absent alarm group": [row for row in valid if not row.startswith("alarm")],
            "alarm member mismatch": [row.replace("alarm 1 1 1 1 1", "alarm 1 1 1 0 1") for row in valid],
            "wrong profile": [row.replace("profile 200 43", "profile 200 42") for row in valid],
            "unregistered listener": [row.replace("alarm-end 1", "alarm-end 0") for row in valid],
            "callback frames out of order": [row.replace("callback 4 ", "callback 11 ") for row in valid],
            "wrong callback profile": [row.replace(f"Enter 200 {ACTOR} 43", f"Enter 200 {ACTOR} 42") for row in valid],
        }
        for name, rows in cases.items():
            with self.subTest(name=name):
                self.assert_unobserved(observations(8, rows))

    def test_restored_crossing_rejects_invalid_callback_times_and_retains_the_callbacks(self):
        enter, exit = callback(4, "Enter"), callback(10, "Exit")
        valid = alarm_rows(True, (enter, exit))
        self.assertEqual(events(observations(8, valid)), [dict(events=["Enter", "Exit"], observed=True)])

        misplaced = valid.copy()
        misplaced.remove(enter)
        misplaced.insert(misplaced.index(next(row for row in misplaced if row.startswith("target 5 "))), enter)
        cases = {
            "both callbacks outside": alarm_rows(True, (callback(1, "Enter"), callback(2, "Exit"))),
            "callbacks after listener check": [row for row in valid[:-2] if row not in (enter, exit)]
                                              + [enter, exit, *valid[-2:]],
            "callback belongs to a different recorded tick": misplaced,
        }
        for name, rows in cases.items():
            with self.subTest(name=name):
                records = observations(8, rows)
                self.assert_unobserved(records)
                self.assertEqual(events(records), [dict(events=["Enter", "Exit"], observed=False)])

    def test_retirement_needs_prior_positive_and_a_complete_live_route(self):
        valid = alarm_rows(False)
        self.assertEqual(events(observations(7, valid, True)), [dict(events=[], observed=True)])
        self.assert_unobserved(observations(7, valid))
        head, route, tail = valid[:2], valid[2:26], valid[26:]
        cases = {
            "stationary": [*head, *(row.split(" Y=")[0] + " Y=-2000.000 Z=100.000" for row in route), *tail],
            "missing coordinates": [*head, " ".join(route[0].split()[:3]), *route[1:], *tail],
            "non-finite coordinate": [*head, route[0].replace("X=0.000", "X=nan"), *route[1:], *tail],
            "wrong waypoint": [*head, *route[:12], route[12].replace("Y=500.000", "Y=0.000"), *route[13:], *tail],
            "missing target frame": [*head, *route[:-1], *tail],
            "different target actor": [*head, *route[:-1], route[-1].replace(ACTOR, "OtherActor"), *tail],
            "play starts after route": [head[1], *route, *tail[:-1], head[0], tail[-1]],
            "listener check before route": [*head, tail[0], *route, *tail[1:]],
            "missing retired group": [head[0], *route, *tail[1:]],
            "listener unavailable at retirement": [head[0], "alarm 0 0 0 0 0", *route, *tail],
            "disabled group has an effect": [head[0], "alarm 0 0 1 0 1", *route, *tail],
        }
        for name, rows in cases.items():
            with self.subTest(name=name):
                self.assert_unobserved(observations(7, rows, True))

    def test_native_journal_keeps_connection_windows_and_requires_correct_positive(self):
        for enter_frame, qualifies in ((4, True), (2, False)):
            with self.subTest(enter_frame=enter_frame), tempfile.TemporaryDirectory() as directory:
                root = Path(directory) / "controls"
                root.mkdir()
                (root / "plan.json").write_text(json.dumps(dict(
                    case="controls", phases=PHASES, session="first", reconnectedSession="second",
                )), encoding="utf8")
                journal = PROBE["Journal"](root, "controls")
                for generation, port, peer, count in ((1, 42001, "a", 11), (2, 42002, "b", 23)):
                    port_file = "port.txt" if generation == 1 else "port2.txt"
                    (root / port_file).write_text(str(port), encoding="utf8")
                    hello = dict(
                        t="client", vg=1, ac=dict(versions=[2], mode="native",
                                                  features=["hull", "trigger", "filter"]),
                        ll125=f"1|{peer * 32}|ready|materials=1,ack=1,assets=1,atlas=1,transport=1",
                    )
                    with (root / "ue-hello.jsonl").open("a", encoding="utf8") as stream:
                        stream.write(json.dumps(hello) + "\n")
                    with (root / "ue-sync.txt").open("a", encoding="utf8") as stream:
                        stream.write(f"{port} {count}\n")
                    if generation == 2:
                        (root / "ue-closed.txt").write_text(
                            "1 42001 Blendity closed the connection\n", encoding="utf8")
                    start, stop = (1, 7) if generation == 1 else (7, 9)
                    for step in range(start, stop):
                        messages = count + step
                        rows = [f"step {step} controls 1 {messages}"]
                        if step == start:
                            rows.extend(editor_rows(generation, port, messages,
                                                    "ExistingVolume" if generation == 2 else None))
                        if step == 2:
                            rows.extend(alarm_rows(True, (callback(enter_frame, "Enter"), callback(10, "Exit"))))
                        elif step == 8:
                            rows.extend(alarm_rows(True, (callback(1, "Enter"), callback(2, "Exit"))))
                        elif step in (3, 6, 7):
                            rows.extend(alarm_rows(False))
                        (root / "ue-native.txt").write_text("\n".join(rows), encoding="utf8")
                        journal.record(step, [f"transport {generation} {port} {messages}"])
                first = json.loads((journal.out / "1.raw").read_text(encoding="utf8"))
                second = json.loads((journal.out / "7.raw").read_text(encoding="utf8"))
                self.assertFalse(first["session"]["editorWindow"]["complete"])
                self.assertEqual((second["session"]["port"], second["session"]["editorWindow"]["beforeConnect"]),
                                 (42002, ["ExistingVolume"]))
                self.assertTrue(second["session"]["editorWindow"]["complete"])
                event_path = journal.out / "events.jsonl"
                output = [json.loads(row) for row in event_path.read_text(encoding="utf8").splitlines()]
                reconnect_events = [row["data"] for row in output if row["generation"] == 2]
                expected_retired = [dict(events=[], observed=True)] if qualifies else []
                rejected_restored = dict(events=["Enter", "Exit"], observed=False)
                self.assertEqual(reconnect_events, [*expected_retired, rejected_restored])
                restored = json.loads((journal.out / "8.raw").read_text(encoding="utf8"))
                self.assertEqual([row for row in restored["native"] if row.startswith("callback ")],
                                 [callback(1, "Enter"), callback(2, "Exit")])


if __name__ == "__main__":
    unittest.main()
