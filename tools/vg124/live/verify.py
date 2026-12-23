"""Check receiver exports from one joined Live Link candidate. See README.md."""
import argparse
import hashlib
import json
import math
import re
from pathlib import Path

from inventory import references


ENGINES = ("unity", "unreal", "godot", "blender")
SCENES = {"northlight": "Northlight Exchange.scene",
          "freight": "Cross-Dock Freight.scene", "festival": "Festival Square.scene"}
CASES = (*SCENES, "mansion", "mixed")


def require(condition, field):
    if not condition:
        raise ValueError(field)


def unique(pairs):
    result = {}
    for key, value in pairs:
        require(key not in result, f"duplicate key {key}")
        result[key] = value
    return result


def read(path):
    data = json.loads(path.read_bytes(), object_pairs_hook=unique)
    require(isinstance(data, dict), "expected JSON object")
    return data


def exact(actual, expected, field):
    # Distinguish booleans from integer IDs and ticks.
    require(json.dumps(actual, sort_keys=True, allow_nan=False) ==
            json.dumps(expected, sort_keys=True, allow_nan=False), field)


def trace(data, mansion):
    expected = mansion["expected"]
    exact(data["events"], expected["events"], "events")

    weights = data["weights"]
    require(isinstance(weights, list) and len(weights) == len(expected["weights"]), "weights")
    for row, target in zip(weights, expected["weights"]):
        require(isinstance(row, list) and len(row) == 3 and row[:2] == target[:2],
                "weight identity")
        samples = row[2]
        require(isinstance(samples, list) and len(samples) == len(target[2]), "weight samples")
        for tick, (value, wanted) in enumerate(zip(samples, target[2])):
            require(type(value) in (float, int) and 0 <= value <= 1 and
                    math.isclose(value, wanted, rel_tol=0, abs_tol=0.010000000000001),
                    f"weight {row[:2]} tick {tick}")


def memberships(mansion):
    owners = {box["part"]: box["owner"] for box in mansion["boxes"]}
    return sorted([group["id"], owners[part], part]
                  for group in mansion["groups"] for part in group["parts"])


def mixed(data, mansion):
    # Reference part 1 from both groups. Hide only the preview.
    base = sorted(memberships(mansion) + [["101", "10", "1"]])
    shapes = sorted([box["owner"], box["part"], True] for box in mansion["boxes"])
    expected = [base, base, [m for m in base if m[0] != "100"],
                [m for m in base if m != ["101", "10", "1"]],
                [m for m in base if m[1] != "11"], base]
    states = data["states"]
    require(isinstance(states, list) and len(states) == len(expected), "mixed states")
    start, end = data["start"], data["end"]
    require(type(start) is int and type(end) is int and 0 <= start < end, "interval")
    ticks = []
    for index, (state, members) in enumerate(zip(states, expected)):
        exact(state["groups"], ["100", "101"], f"mixed groups {index}")
        exact(state["members"], members, f"mixed memberships {index}")
        exact(state["parts"], [p for p in shapes if index != 4 or p[0] != "11"],
              f"mixed triggers {index}")
        tick = state["tick"]
        require(type(tick) is int and start <= tick <= end and
                (not ticks or tick > ticks[-1]), "mixed tick")
        ticks.append(tick)
    return data["session"], ticks


def edited(data, case, engine, ref):
    """Fixed-tick crossings in a scratch copy after the unchanged baseline."""
    post = data["edited"]
    if case == "northlight":
        members = [["300", o, p] for o, p, trigger in ref["parts"] if trigger]
    else:
        members = [["300", "9001", "1"], ["300", "9002", "1"]]
        if case == "festival":
            members.extend([["301", "9003", "1"], ["302", "9004", "1"]])
            exact(post["labels"], ["Floor", "Floor", "Stage"], "floor labels")
            exact(post["priorities"], [0, 0, 10], "stage priority")
    exact(post["members"], members, "edited membership")
    exact(post["groups"], sorted({m[0] for m in members}), "edited groups")
    exact(post["syncEvents"], [], "edited sync")
    exact(post["actions"], [], "edited actions")
    if engine == "blender":
        return
    if case == "northlight":
        exact(post["doorClear"], True, "doorway")
        exact(post["wallBlocked"], True, "wall")
    events = []
    for i in range({"northlight": 1, "freight": 48, "festival": 96}[case]):
        actor = str(400 + i)
        groups = [["300"]]
        if case == "festival":
            groups = [["300"], ["301"], ["300", "302"]]
        for tick, phase in ((4*i+1, "Enter"), (4*i+3, "Exit")):
            events.extend([tick, actor, g, phase] for g in groups[i % len(groups)])
    exact(post["events"], events, "edited crossings")
    if case == "festival":
        exact(post["winners"], ["300", "301", "302"] * 32, "stage effect")


def check(data, engine, case, revision, refs, mansion, digest):
    require(data["mode"] in ("live", "replay"), "mode")
    for key, target in dict(engine=engine, case=case, revision=revision, bridge="1.2.4",
                            source="receiver").items():
        exact(data[key], target, key)
    require(re.fullmatch("[0-9a-f]{64}", data["binary"]), "binary")
    require(isinstance(data["session"], str) and data["session"].strip(), "session")
    if case in SCENES:
        ref = refs[SCENES[case]]
        for field in ("sha256", "parts", "meshes"):
            exact(data[field], ref[field], field)
        exact(data["groups"], [], "old scene groups")
        edited(data, case, engine, ref)
        if case == "northlight" and engine != "blender":
            exact(data["support"], [True] * 48, "stair traversals")
            exact(data["rays"], [True] * 1400, "helical stair support")
    else:
        exact(data["sha256"], digest, "mansion sha256")
        exact(data["syncEvents"], [], "unexpected sync event")
        exact(data["actions"], [], "unbound actions")
        if case == "mixed":
            return mixed(data, mansion)
        if engine == "blender":
            exact(data["parts"], [], "stale mansion parts")
            exact(data["meshes"], [], "stale mansion meshes")
        exact(data["groups"], ["100", "101"], "mansion groups")
        exact(data["members"], memberships(mansion), "mansion memberships")
        if engine != "blender":
            trace(data, mansion)


def verify(run, sources, fixtures, revision):
    require(re.fullmatch("[0-9a-f]{40}", revision), "candidate revision")
    refs = references(sources, fixtures)
    path = fixtures / "mansion.json"
    digest = hashlib.sha256(path.read_bytes()).hexdigest()
    exact(digest, read(fixtures / "manifest.json")["files"][path.name], "mansion digest")
    mansion = read(path)
    results, binaries, peers = {}, set(), []
    for engine in ENGINES:
        for case in CASES:
            key = f"{engine}.{case}"
            capture = run / (key + ".json")
            row = results[key] = {"coverage": "metadata" if engine == "blender" else "runtime"}
            try:
                if not capture.exists():
                    row.update(status="unavailable", reason="missing export")
                    continue
                data = read(capture)
                if data["mode"] == "unavailable":
                    require(isinstance(data["reason"], str) and data["reason"].strip(), "reason")
                    row.update(status="unavailable", reason=data["reason"])
                    continue
                peer = check(data, engine, case, revision, refs, mansion, digest)
                row.update(status=data["mode"], session=data["session"], binary=data["binary"])
                if data["mode"] == "live":
                    binaries.add(data["binary"])
                    if peer:
                        peers.append(peer)
            except (OSError, ValueError, KeyError, TypeError, RecursionError) as exc:
                row.update(status="failed", reason=str(exc))
    simultaneous = len(peers) == len(ENGINES) and all(peer == peers[0] for peer in peers)
    complete = simultaneous and len(binaries) == 1 and all(
        row["status"] == "live" for row in results.values())
    return dict(revision=revision, results=results, simultaneous=simultaneous,
                single_binary=len(binaries) == 1, complete=complete)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("run", type=Path)
    parser.add_argument("--sources", type=Path, required=True)
    parser.add_argument("--fixtures", type=Path, default=Path("tests/fixtures/vg124"))
    parser.add_argument("--revision", required=True)
    try:
        report = verify(**vars(parser.parse_args()))
    except (OSError, ValueError, KeyError, TypeError, RecursionError) as exc:
        report = dict(complete=False, error=str(exc))
    print(json.dumps(report, indent=2))
    return 0 if report["complete"] else 1


if __name__ == "__main__":
    raise SystemExit(main())
