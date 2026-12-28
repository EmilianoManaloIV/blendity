# SPDX-License-Identifier: GPL-2.0-or-later
"""Godot probe controls. Optional --wall F checks actual raw observations in place."""
import hashlib
import json
from pathlib import Path
import re
import sys
import unittest

PROBES = Path(__file__).parent / "probes"
SOURCE = (PROBES / "godot_volume.gd").read_text(encoding="utf8")
ENTRY = (PROBES / "glive.gd").read_text(encoding="utf8")


def require(ok, message):
    if not ok:
        raise ValueError(message)


def check_shapes(rows, refreshed):
    require(len(rows) == 67, "wall shape count")
    seen = set()
    manual = []
    for row in rows:
        require(row["owner"] == "10" and row["owned"] is True and row["area"] is False
                and row["disabled"] is False and row["shape"] == "BoxShape3D", "wall ownership")
        if row["manual"] != "":
            require(isinstance(row["manual"], str) and re.fullmatch("[0-9a-f]{32}", row["manual"]),
                    "manual identity")
            require(not row["part"] and row["managed"] is False and row["generated"] is False
                    and row["local"][0] == [.125, 0, 0], "manual box")
            manual.append(row["manual"])
            continue
        part = row["part"]
        require(row["generated"] is True and row["managed"] is True and part not in seen, "part")
        seen.add(part)
        level, col = divmod(int(part)-1, 11)
        x = 5-col + (.25 if refreshed and col == 0 else 0)
        require(row["local"][0] == [x, level+.5, 0], "part center")
    require(len(manual) == 1 and seen == set(map(str, range(1, 67))), "wall inventory")
    return manual[0]


def audit(folder):
    root = folder / "godot"
    digest = hashlib.sha256((root / "wall.tscn").read_bytes()).hexdigest()
    journal = [json.loads(line) for line in (root / "wall.jsonl").read_text().splitlines()]
    require(len(journal) == 4, "wall stages")
    phases = ("before", "reconnected", "refreshed", "offline")
    for tick, (row, phase) in enumerate(zip(journal, phases), 1):
        path = f"godot/{tick}.raw.json"
        raw = json.loads((folder / path).read_bytes())
        require(row["tick"] == tick and row["raw"] == path and row["phase"] == raw["phase"] == phase
                and row["pid"] == raw["pid"] and row["generation"] == raw["generation"] == (1, 2, 2, 0)[tick-1], phase)
        data = row["data"]
        identity = check_shapes(raw["shapes"], tick >= 3)
        require(identity == data["manualId"] == journal[0]["data"]["manualId"], "manual replacement")
        require((row["pid"] == journal[0]["pid"]) == (tick != 4), "process reuse")
        if tick >= 3:
            require(data["savedPath"] == "godot/wall.tscn" and data["savedSha256"] == digest, "scene")
        if tick == 4:
            require(raw["runtimePath"] == "Blendity Live Link/BlendityVolumes", "saved runtime")
            require(raw["sha256"] == digest and data["networkConnected"] is False
                    and not raw["frames"], "offline")
    require(journal[0]["session"] != journal[1]["session"] == journal[2]["session"], "reconnect")


def function(name):
    return SOURCE.split("func " + name + "(", 1)[1].split("\nfunc ", 1)[0]


def check_handshake(hello, raw, data):
    require(hello.get("app") == "Godot" and hello.get("t") == "client"
            and type(hello.get("vg")) is int and hello["vg"] == 1, "hello")
    require(raw["offer"] == hello and raw["port"] == data["port"], "connection")
    require(data["capabilities"] == hello["caps"] + ["vg124"], "offer capabilities")
    require(data["syncEnd"] is True and
            [kind for _, kind in raw["frames"] if kind in ("sync", "sync_end")]
            == ["sync", "sync_end"], "sync frames")


def audit_baselines(run):
    from journal_inputs import Case, Evidence
    evidence = Evidence(run)
    for name in ("mixed", "freight"):
        case = Case(evidence, "godot", name, None)
        case.transport()
        data = case.get("sessions", 1)
        require(evidence.fields[f"godot/{name}/sessions/1"][1] == f"{name}/godot/1.raw.json",
                "session sidecar")
        raw = evidence.record(case.folder, "godot/1.raw.json")
        require(raw["phase"] == name and raw["pid"] == case.pids[False]
                and raw["generation"] == 1, "baseline identity")
        hello = evidence.record(case.folder, "godot/1.hello")
        check_handshake(hello, raw, data)


def check_crossing(events, window, group, enabled):
    start, stop = window["start"], window["stop"]
    require(0 <= start <= stop <= len(events) and window["fromFrame"] < window["toFrame"], "bounds")
    require(window["group"] == group and window["actor"], "window identity")
    kinds = []
    for frame, observed, actor, kind in events[start:stop]:
        require(window["fromFrame"] <= frame <= window["toFrame"], "frame")
        require(observed == group and actor == window["actor"], "signal identity")
        kinds.append(kind)
    if enabled:
        require(kinds == ["Enter"] + ["Stay"] * (len(kinds)-2) + ["Exit"], "trigger edges")
    else:
        require(not kinds, "disabled trigger")


def audit_windows(run):
    from journal_inputs import Case, Evidence, PHASES
    evidence = Evidence(run)
    mixed = evidence.record(evidence.run, "godot.mixed.json")
    for name, count in (("freight", 2), ("controls", 8)):
        case = Case(evidence, "godot", name, mixed)
        case.transport()
        identity = None
        for tick in range(1, count+1):
            data = case.get("events", tick)
            path = f"godot/{tick}.raw.json"
            location = (case.folder / path).relative_to(evidence.run).as_posix()
            require(evidence.fields[f"godot/{name}/events/{tick}"][1] == location, "events sidecar")
            raw = evidence.record(case.folder, path)
            require(raw["generation"] == (2 if tick >= 7 else 1), "generation")
            require(data["observed"] is True and raw["listeners"], "missing listener")
            if tick == 1:
                identity = raw["listenerId"]
                require(0 < raw["listeningSinceUsec"] <= raw["frames"][0][0], "late listener")
            require(identity and identity == raw["listenerId"] and
                    all(item[1] == identity for item in raw["listeners"]), "replacement")
            require(raw["pid"] == case.pids[False] and raw["phase"] == PHASES[name][tick-1],
                    "capture identity")
            events, windows = raw["signals"], raw["triggerWindows"]
            if name == "controls":
                if tick == 1:
                    alarm = raw["alarmId"]
                require(alarm and raw["alarmId"] == alarm and raw["alarmVisible"] is False,
                        "lost alarm target")
                expected = [[0, "Enter", False, True], [len(events)-1, "Exit", True, False]]
                require(raw["actions"] == (expected if tick in (2, 4, 5, 8) else []), "alarm control")
            if tick in (1, 7):
                require([kind for _, kind in raw["frames"] if kind in ("sync", "sync_end")]
                        == ["sync", "sync_end"], "sync frames")
                require(data["syncObserved"] is True and data["syncEvents"] == [], "sync")
            if tick == 1:
                require(not events and not windows, "load signals")
                continue
            freight = name == "freight"
            require(len(windows) == (48 if freight else 1), "window count")
            index = 0
            for window in windows:
                require(window["start"] == index, "unattributed signals")
                check_crossing(events, window, "300" if freight else "200",
                               freight or tick in (2, 4, 5, 8))
                index = window["stop"]
            require(index == len(events), "trailing signals")
            require(data["boundary"] == (index if freight else 0), "event boundary")
            kinds = [row[3] for row in events[data["boundary"]:]]
            if tick == 8:
                require(data["stays"] == kinds.count("Stay"), "stay count")
                kinds = [kind for kind in kinds if kind != "Stay"]
            require(data["events"] == kinds, "journal events")
            if freight:
                require([q["overlap"] for q in raw["queries"] if "untagged" in q] == [True],
                        "missing untagged overlap")


def check_quiet(raw, data, identity, sync):
    require(identity and raw["listenerId"] == identity and raw["listeners"] and
            all(item[1] == identity for item in raw["listeners"]), "listener replacement")
    require(raw["groups"] == {} and all(t != "vg1" for _, t in raw["frames"]), "unexpected group")
    require(data["observed"] is True and data["boundary"] == 0 and data["events"] == []
            and raw["signals"] == [] and raw["actions"] == [], "unexpected callbacks")
    stages = raw["coverage"]
    require(all(ok is True for _, _, ok in stages), "lost subscription")
    require([name for name, _, _ in stages] ==
            (["connect", "sync", "sync_end", "settled"] if sync else ["settled"]), "coverage")
    times = [time for _, time, _ in stages]
    require(0 < raw["listeningSinceUsec"] <= times[0] and times == sorted(times), "late listener")
    frames = [(time, kind) for time, kind in raw["frames"] if kind in ("sync", "sync_end")]
    require([kind for _, kind in frames] == (["sync", "sync_end"] if sync else []), "sync frames")
    if sync:
        require(data["syncObserved"] is True and data["syncEvents"] == [], "sync silence")
        require(times[1] <= frames[0][0] <= times[2] <= frames[1][0] <= times[3], "sync interval")


def check_ac2(payload):
    from journal_inputs import decode
    offer = decode(payload.decode("utf8"))
    ac = offer["ac"]
    require(offer["t"] == "client" and offer["app"] == "Godot" and len(payload) <= 511,
            "Godot client")
    features = ac["features"]
    require(ac["mode"] == "native" and isinstance(features, list)
            and all(isinstance(item, str) for item in features) and "trigger" in features,
            "trigger capability")
    # wire.cpp tokens() checks these lexemes before binary64 conversion.
    limits = [ac[k] for k in ("parts", "vertices", "triangles")]
    if "bytes" in ac:
        limits.append(ac["bytes"])
    require(2 in ac["versions"] and all(type(n) is int for n in limits + ac["versions"]),
            "AC2 integer tokens")
    require(1 <= ac["parts"] <= 65535 and all(1 <= n <= 65535 for n in ac["versions"])
            and all(0 <= ac[k] <= 65535 for k in ("vertices", "triangles"))
            and 256 <= ac.get("bytes", 256) <= 4294967295, "AC2 limits")
    return offer


def trigger_set(wire):
    from sync_proof import Stream
    stream = Stream()
    stream.feed(wire)
    messages = [message for message, _ in stream.messages()]
    require(not stream.pending_bytes(), "partial wire")
    require(not any(m["t"] == "vg1" for m in messages), "legacy VG1")
    updates = [m for m in messages if m.get("id") == 20 and m["t"] in ("collider", "colliderSet")]
    # A hello arriving after initial sync can upgrade a legacy removal once.
    # Never accept a removal after the set or a disabled final state.
    if len(updates) == 2 and updates[0]["t"] == "collider" and updates[0].get("shape") == "none":
        updates.pop(0)
    require(len(updates) == 1 and updates[0]["t"] == "colliderSet"
            and updates[0]["op"] == "set" and updates[0]["v"] == 2, "owner 20 AC2 set")
    parts = updates[0]["parts"]
    require(len(parts) == 1 and parts[0]["part"] == "1" and parts[0]["trigger"] is True
            and parts[0]["shape"] == "box", "owner 20 trigger")


def audit_legacy(evidence, case, raw):
    original = evidence.read(case.folder.parent / "controls", "godot/1.hello")
    sent = evidence.read(case.folder, "godot/1.hello")
    require(check_ac2(original).get("vg") == 1 and original.endswith(b',"vg":1}\n'), "control VG1")
    offer = check_ac2(sent)
    require(sent == original.removesuffix(b',"vg":1}\n') + b'}\n' and "vg" not in offer
            and raw["offer"] == offer, "only VG1 omitted")
    trigger_set(evidence.read(case.folder, "godot/1.wire"))
    shapes = [row for row in raw["shapes"] if row["owner"] == "20"]
    require(len(shapes) == 1 and shapes[0]["area"] is True and shapes[0]["disabled"] is False
            and shapes[0]["part"] == "1" and shapes[0]["shape"] == "BoxShape3D"
            and shapes[0]["generated"] is True and shapes[0]["members"] == {}, "applied trigger")


def audit_silence(run):
    from journal_inputs import Case, Evidence, PHASES
    # Positive group-200 visits must exercise the same local alarm implementation.
    audit_windows(run)
    evidence = Evidence(run)
    mixed = evidence.record(evidence.run, "godot.mixed.json")
    for name in ("legacy", "wall"):
        case = Case(evidence, "godot", name, mixed)
        case.transport()
        for tick, phase in enumerate(PHASES[name], 1):
            data = case.get("events", tick)
            path = f"godot/{tick}.raw.json"
            location = (case.folder / path).relative_to(evidence.run).as_posix()
            require(evidence.fields[f"godot/{name}/events/{tick}"][1] == location, "events sidecar")
            raw = evidence.record(case.folder, path)
            require(raw["phase"] == phase and raw["pid"] == case.pids[False] and
                    raw["generation"] == min(tick, 2), "capture identity")
            if tick == 1:
                identity = raw["listenerId"]
            check_quiet(raw, data, identity, tick <= 2)
            if name == "legacy":
                audit_legacy(evidence, case, raw)
                legacy = case.get("legacy", 1)
                require(evidence.fields["godot/legacy/legacy/1"][1] == location, "legacy sidecar")
                require(legacy["traffic"] is True and legacy["actions"] == [] and
                        raw["alarmId"] and raw["alarmVisible"] is False, "legacy action")
                require("vg" not in raw["offer"] and
                        [q["overlaps"] for q in raw["queries"] if "sensor" in q]
                        == [[False, True, False]], "legacy crossing")
        if name == "wall":
            audit(case.folder)


class Controls(unittest.TestCase):
    def test_remove_only_volume_offer(self):
        body = function("open_generation")
        self.assertNotIn("JSON.stringify(offer)", body)
        self.assertIn("text.trim_suffix(suffix)", body)
        self.assertIn("JSON.parse_string(text) != offer", body)
        self.assertIn("cs.disabled", function("legacy_crossing"))
        self.assertIn("sensor.overlaps_body(actor)", function("legacy_crossing"))

    def test_integer_offer_survives_legacy_edit(self):
        # Exercise the literal used by the probe against the bridge offer.
        import ast
        gd = PROBES.parents[3] / "bridges/godot/addons/blendity_livelink/link_colliders.gd"
        declaration = gd.read_text(encoding="utf8").split("const OFFER := ", 1)[1]
        ac = json.loads(declaration.split("}", 1)[0] + "}")
        client = dict(t="client", app="Godot", ac=ac, vg=1, caps=["skins"])
        text = json.dumps(client, sort_keys=True, separators=(",", ":")) + "\n"
        body = function("open_generation")
        suffix = ast.literal_eval(body.split("var suffix = ", 1)[1].splitlines()[0])
        self.assertTrue(text.endswith(suffix))
        self.assertIn(r'text.trim_suffix(suffix) + "}\n"', body)
        sent = (text.removesuffix(suffix) + "}\n").encode()
        del client["vg"]
        self.assertEqual(check_ac2(sent), client)

    def test_trigger_requires_exact_feature_in_array(self):
        for features in ("notrigger", ["notrigger"], [True, "trigger"]):
            ac = dict(mode="native", features=features, versions=[2], parts=1, triangles=0, vertices=0)
            with self.assertRaisesRegex(ValueError, "trigger capability"):
                check_ac2(json.dumps(dict(t="client", app="Godot", ac=ac)).encode())

    def test_reject_decimal_ac2_tokens(self):
        # Shape of the retained d3d9 legacy error, including numerically equal 2.0.
        ac = dict(mode="native", features=["trigger"], versions=[2], parts=65535,
                  triangles=124, vertices=64)
        for name, value in ac.items():
            if name not in ("versions", "parts", "triangles", "vertices"):
                continue
            bad = {**ac, name: [2.0] if name == "versions" else float(value)}
            payload = json.dumps(dict(t="client", app="Godot", ac=bad)).encode()
            with self.assertRaisesRegex(ValueError, "AC2 integer tokens"):
                check_ac2(payload)

    def test_removal_is_not_a_legacy_crossing(self):
        for payload in (b'{"t":"collider","id":20,"shape":"none"}\n',
                        b'{"t":"colliderSet","id":20,"op":"remove","v":2}\n'):
            with self.assertRaisesRegex(ValueError, "owner 20 AC2 set"):
                trigger_set(payload)

    def test_group_free_listener(self):
        self.assertIn('"wall","legacy"', function("watch"))
        self.assertNotIn("set_meta", function("watch"))
        drain = function("drain")
        self.assertLess(drain.index('checkpoint("sync")'), drain.index("tree.a.apply"))
        self.assertLess(drain.index("tree.a.apply"), drain.index('checkpoint("sync_end")'))
        self.assertIn("attached()", function("checkpoint"))
        self.assertIn("sensor.overlaps_body(actor)", function("legacy_crossing"))
        self.assertIn("alarm.visible =", function("contact"))
        self.assertIn("runtime.owner != scene", function("reopen"))
        self.assertNotIn("Runtime.new()", function("reopen"))

    def test_reject_false_silence(self):
        raw = dict(listenerId="42", listeners=[[1, "42"]], groups={}, frames=[], signals=[],
                   actions=[], coverage=[], listeningSinceUsec=4)
        data = dict(observed=True, boundary=0, events=[])
        for change, reason in [({"listeners": []}, "replacement"), ({"listenerId": "43"}, "replacement"),
                               ({"frames": [[5, "vg1"]]}, "group"), ({"signals": ["Stay"]}, "callbacks"),
                               ({"actions": ["Enter"]}, "callbacks"), ({}, "coverage"),
                               ({"coverage": [["connect", 6, False]]}, "subscription")]:
            with self.assertRaisesRegex(ValueError, reason):
                check_quiet(dict(raw, **change), data, "42", True)

    def test_freight_listener_precedes_connection(self):
        self.assertLess(ENTRY.index("extra.watch(a.root)"), ENTRY.index("peer.connect_to_host"))
        self.assertLess(function("execute").index("watch(tree.a.root)"),
                        function("execute").index("open_generation()"))
        self.assertIn("Runtime.new()", function("watch"))
        self.assertIn("runtime.is_connected", function("attached"))
        self.assertIn("extra.begin_trigger(actor)", ENTRY)
        self.assertIn('extra.end_trigger("300",true)', ENTRY)
        self.assertIn("area.overlaps_body(actor)", function("baseline"))
        self.assertIn("windows.size() != 48", function("callbacks"))
        self.assertIn("and window_valid", function("callbacks"))

    def test_reject_missing_or_unrelated_callbacks(self):
        window = dict(start=0, stop=1, fromFrame=5, toFrame=10, actor="a", group="300")
        for row in ([6, "300", "a", "Enter"], [6, "300", "b", "Exit"],
                    [6, "200", "a", "Enter"], [11, "300", "a", "Enter"]):
            with self.assertRaises(ValueError):
                check_crossing([row], window, "300", True)
        with self.assertRaisesRegex(ValueError, "disabled trigger"):
            check_crossing([[6, "300", "a", "Cancel"]], window, "300", False)
        with self.assertRaisesRegex(ValueError, "trigger edges"):
            check_crossing([], dict(window, stop=0), "300", True)

    def test_baseline_transport_before_ack(self):
        self.assertIn('mode in ["mixed","freight"]', ENTRY)
        route = ['var hello=Discovery.hello("Godot")', 'peer.put_data(hello)!=OK',
                 'if extra and not extra.baseline_hello(peer.get_connected_port(),hello)',
                 'extra.received(pair[0])', 'extra.baseline(tick)', 'save("godot-%s.ok"']
        positions = [ENTRY.index(step) for step in route]
        self.assertEqual(positions, sorted(positions))
        self.assertIn('publish("godot/1.hello",text)', function("baseline_hello"))
        self.assertIn('if tick == 1: record_session()', function("baseline"))
        self.assertIn('"offer":offer,"port":port', function("baseline"))
        self.assertIn('if offer.get("vg") == 1: caps.append("vg124")', function("record_session"))
        self.assertIn('record("sessions",{"port":port,"capabilities":caps,"syncEnd":synced})',
                      function("record_session"))

    def test_reject_unproven_handshake(self):
        hello = dict(t="client", app="Godot", vg=1, caps=["skins"])
        raw = dict(offer=hello, port=1234, frames=[[1, "sync"]])
        data = dict(port=1234, capabilities=["skins", "vg124"], syncEnd=True)
        for change, reason in [({"port": 23}, "connection"), ({"capabilities": ["vg"]}, "capabilities"),
                               ({"syncEnd": False}, "sync frames"), ({}, "sync frames")]:
            with self.assertRaisesRegex(ValueError, reason):
                check_handshake(hello, raw, {**data, **change})
        with self.assertRaisesRegex(ValueError, "hello"):
            check_handshake(dict(hello, vg=0), raw, data)

    def test_opt_in_and_offline(self):
        self.assertIn('OS.get_environment("VG_SUPPLEMENT")', ENTRY)
        self.assertLess(ENTRY.index("extra.execute()"), ENTRY.index('read("port.txt")'))
        self.assertLess(function("execute").index("return await reopen()"),
                        function("execute").index("open_generation()"))
        for forbidden in ("open_generation", "box(", "Applier", "ResourceSaver", ".ok"):
            self.assertNotIn(forbidden, function("reopen"))
        self.assertIn("CACHE_MODE_IGNORE", function("reopen"))

    def test_transport(self):
        for needle in ("tree.Stream.new()", "StreamPeerTCP.new()", "port2.txt", "generation,FileAccess.WRITE"):
            self.assertIn(needle, function("open_generation"))
        self.assertLess(function("reconnect").index("STATUS_NONE"), function("reconnect").index("godot.closed"))
        self.assertIn("synced and not stream.pending_bytes()", function("barrier"))
        self.assertIn("stream.error.is_empty()", function("drain"))
        self.assertIn('offer.erase("vg")', function("open_generation"))

    def test_reconnect_poll_can_close_socket(self):
        # n83fix controls tick 6: poll delivered FIN. The old loop queried
        # Winsock after close, got -1 and aborted before publishing the receipt.
        body = function("reconnect")
        expected = [
            "if peer.get_status() != StreamPeerTCP.STATUS_CONNECTED: return false",
            "while true:",
            "if Time.get_ticks_msec()-start > 420000: return false",
            "if peer.poll() != OK: return false",
            "var status = peer.get_status()",
            "if status == StreamPeerTCP.STATUS_NONE: break",
            "if status != StreamPeerTCP.STATUS_CONNECTED: return false",
            "if peer.get_available_bytes() != 0: return false",
            "await tree.process_frame",
            "wire.close()",
        ]
        lines = [line.strip() for line in body.splitlines() if line.strip() and not line.strip().startswith("#")]
        self.assertEqual(lines[2:2+len(expected)], expected)
        self.assertEqual(body.count("get_available_bytes()"), 1)
        self.assertLess(body.index("wire.close()"), body.index("godot.closed"))
        self.assertLess(body.index("godot.closed"), body.index("open_generation()"))

    def test_barrier_reads_one_valid_count(self):
        body = function("barrier")
        self.assertLess(body.index("peer.get_status() != StreamPeerTCP.STATUS_CONNECTED"),
                        body.index("peer.get_available_bytes()"))
        self.assertIn("if available < 0: return false", body)
        self.assertIn("if not drain(available): return false", body)
        self.assertIn("peer.get_data(available)", function("drain"))
        self.assertNotIn("get_available_bytes", function("drain"))

    def test_attachment_split_after_header(self):
        # link_stream consumes the newline before any binary payload arrives.
        # A zero unread byte count alone does not establish a frame boundary.
        self.assertIn("stream._header.is_empty()", function("barrier"))
        self.assertIn("extra.synced and stream._header.is_empty()", ENTRY)
        self.assertIn("complete and not stream.pending_bytes()", ENTRY)

    def test_queries_and_callbacks(self):
        self.assertIn("collide_with_areas = areas", function("ray"))
        self.assertIn("collide_with_bodies = not areas", function("ray"))
        self.assertIn("cs == mixed_box", function("ray"))
        # Connection and verification now share the same four channels.
        for method in ("listen", "attached"):
            self.assertIn("for pair in channels()", function(method))
        self.assertIn("group_stayed", function("channels"))
        self.assertIn("group_cancelled", function("channels"))
        self.assertIn("runtime.bind_local", function("camera_samples"))
        self.assertIn("map_get_path", function("routes"))
        self.assertIn("gaps", function("observe"))

    def test_invalid_manual_identity(self):
        for bad in (True, False, 1, "a"*31, "z"*32):
            row = dict(owner="10", owned=True, area=False, disabled=False, shape="BoxShape3D",
                       manual=bad, generated=False, managed=False, part="", local=[[.125, 0, 0]])
            with self.assertRaisesRegex(ValueError, "manual identity"):
                check_shapes([row] * 67, False)

    def test_invalid_wall_inputs(self):
        # Invalid in-memory inputs only. No fixture is written or exported.
        row = dict(owner="10", owned=True, area=False, disabled=False, shape="BoxShape3D",
                   manual="", generated=True, managed=True, part="1", local=[[5, .5, 0]])
        for change, reason in [({"owner": "11"}, "ownership"), ({"disabled": True}, "ownership"),
                               ({"manual": "a"*32}, "manual box"), ({}, "part$")]:
            with self.assertRaisesRegex(ValueError, reason):
                check_shapes([dict(row, **change)] * 67, False)
        with self.assertRaisesRegex(ValueError, "center"):
            check_shapes([row] * 67, True)
        with self.assertRaisesRegex(ValueError, "count"):
            check_shapes([], False)


if __name__ == "__main__":
    if len(sys.argv) == 3 and sys.argv[1] == "--baselines":
        audit_baselines(Path(sys.argv[2]))
    elif len(sys.argv) == 3 and sys.argv[1] == "--windows":
        audit_windows(Path(sys.argv[2]))
    elif len(sys.argv) == 3 and sys.argv[1] == "--silence":
        audit_silence(Path(sys.argv[2]))
    elif len(sys.argv) == 3 and sys.argv[1] == "--wall":
        audit(Path(sys.argv[2]))
    else:
        unittest.main()
