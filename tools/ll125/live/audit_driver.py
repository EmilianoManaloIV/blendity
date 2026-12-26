# SPDX-License-Identifier: GPL-2.0-or-later
"""Recheck driver captures and tally negotiated receipts separately from inspections."""
import argparse
from collections import Counter
import json
from pathlib import Path

from driver import inspect
from relay import STEPS, offer
from verify import APPS, SCENES, STAGES, check_wire, driver_ids, digest, read, require


def receipts(folder, app, index, connection, box, victim):
    prefix = folder / f"{app}-{index}"
    require(offer(prefix.with_suffix(".client").read_bytes()) == (app, connection["peer"]),
            "wrong receiver hello")
    positions = []
    deletions = 0
    pending = set()
    observed = Counter()
    with prefix.with_suffix(".bin").open("rb") as stream:
        while line := stream.readline():
            msg = json.loads(line)
            stream.seek(msg.get("bin", 0), 1)
            if msg.get("id") == box and msg["t"] in ("object", "transform"):
                positions.append(msg["position"])
            if msg["t"] == "delete" and msg["id"] == victim:
                deletions += 1
            if msg["t"] in ("ll125_lights", "ll125_materials"):
                require(all(msg[k] == connection[k] for k in ("peer", "session", "scene")),
                        "wrong outbound binding")
                key = msg["feature"], msg["owner"], msg["revision"]
                require(key not in pending, "duplicate outbound revision")
                pending.add(key)
    expected = [1, 2, 3] if app != "blender" else ([3] if index else [1, 2])
    require(positions == [[-x, 0, 0] for x in expected], "wrong box trajectory")
    require(deletions == int(expected[-1] == 3), "wrong deletion target")
    for line in prefix.with_suffix(".returns").read_bytes().splitlines():
        ack = json.loads(line)
        require(all(ack[k] == connection[k] for k in ("peer", "session", "scene")),
                "wrong return binding")
        if ack["t"] != "ll125_ack" or ack["feature"] not in ("lights", "materials"):
            continue
        key = ack["feature"], ack["owner"], ack["revision"]
        require(key in pending, "unexpected receipt")
        pending.remove(key)
        category = "environment" if key[:2] == ("lights", "0") else key[0]
        observed[category + "/" + ack["status"]] += 1
    for feature, owner, revision in pending:
        category = "environment" if (feature, owner) == ("lights", "0") else feature
        observed[category + "/unconfirmed"] += 1
    return observed


def require_applied(counts, session):
    expected = {"materials/applied", "lights/applied", "environment/applied"}
    require(set(counts) == expected and all(n > 0 for n in counts.values()),
            f"{session} missing or unsuccessful receipts {dict(counts)}")


def audit(root, scene, revision, *, strict=False, wire_root=None, gallery=None):
    folder = root / "run" / scene
    wire = (wire_root if wire_root is not None else root / "wire") / scene
    if gallery is None:
        gallery = root / "gallery"
    raw = read(folder / "partial.json")
    trace = read(wire / "end.json")
    require(raw["scene"] == scene and raw["revision"] == revision ==
            (folder / "revision").read_text().strip(), "wrong run identity")
    require(read(folder / "exit.json") == dict.fromkeys(APPS + ["sender"], 0), "bad exit")
    require(digest(folder / "input.scene") == digest(gallery / (scene+".scene")),
            "wrong captured input")
    ms = trace["ms"]
    require(ms == raw["ms"] and trace["drop"] == "blender", "wrong timeline")
    require(all(ms[a] < ms[b] for a, b in zip(STEPS, STEPS[1:])), "unordered timeline")
    require(ms["down"] <= int((folder / "lost").read_text()) < ms["isolated"], "outage")
    sessions = [c for group in trace["connections"].values() for c in group]
    require(len({c["session"] for c in sessions}) == 5 and
            len({c["scene"] for c in sessions}) == 1, "bad bindings")
    box, victim = driver_ids(folder)
    result = {}
    for app in APPS:
        connections = trace["connections"][app]
        events = raw["events"][app]
        expected = [s for s in STAGES if app != "blender" or s != "isolated"]
        require([e["stage"] for e in events] == expected, "missing native inspection")
        for event in events:
            stage = event["stage"]
            index = STAGES.index(stage) + 1
            native = read(folder / f"{app}{index}.json")
            require(dict(native, stage=stage) == event, "native export mismatch")
            require(ms[stage] <= event["ms"] < ms[STEPS[STEPS.index(stage)+1]], "late snapshot")
            inspect(event, index, connections[-1 if index >= 4 else 0])
        check_wire(wire, dict(ms=ms, drop="blender", binding=connections[0]["scene"]),
                   dict(app=app, peer=connections[0]["peer"], events=events), victim)
        tally = Counter()
        for i, connection in enumerate(connections):
            counts = receipts(wire, app, i, connection, box, victim)
            if strict:
                require_applied(counts, f"{app}-{i}")
            tally.update(counts)
        result[app] = dict(inspections=len(events), receipts=tally)
    return result


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("root", type=Path)
    parser.add_argument("revision")
    parser.add_argument("--scene", choices=SCENES)
    args = parser.parse_args()
    scenes = [args.scene] if args.scene else SCENES
    print(json.dumps({"scope": "partial native inspections only", "revision": args.revision,
                      "cases": {s: audit(args.root, s, args.revision) for s in scenes}}, indent=2))
