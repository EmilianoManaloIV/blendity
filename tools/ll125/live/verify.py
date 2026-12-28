"""Check normalized, independently captured four-editor Live Link observations."""

import argparse
import hashlib
import json
from pathlib import Path
import re
import sys

SCENES = "northlight freight festival mansion mixed outdoor night underwater character vr".split()
APPS = "unity unreal godot blender".split()
STAGES = "initial changed isolated rejoined deleted".split()
FIELDS = "transform material light camera group".split()
TOKEN = r"[A-Za-z0-9_.:-]{1,64}"
SHA = r"[0-9a-f]{64}"


def require(ok, reason):
    if not ok:
        raise ValueError(reason)


def unique(pairs):
    result = dict(pairs)
    require(len(result) == len(pairs), "duplicate JSON key")
    return result


def read(path):
    return json.loads(path.read_text(encoding="utf-8-sig"), object_pairs_hook=unique)


def label(record, key, pattern=None):
    value = record[key]
    require(isinstance(value, str) and value.strip() and
            (pattern is None or re.fullmatch(pattern, value)), f"invalid {key}")
    return value


def number(value, key):
    require(type(value) is int and value > 0, f"invalid {key}")
    return value


def digest(path):
    require(path.stat().st_size > 0, f"empty {path}")
    with path.open("rb") as stream:
        h = hashlib.sha256()
        for chunk in iter(lambda: stream.read(65536), b""):
            h.update(chunk)
        return h.hexdigest()


def provenance(record, scene, revision):
    require(record["mode"] == "live" and record["scene"] == scene and
            record["revision"] == revision and re.fullmatch("[0-9a-f]{40}", revision),
            "expected live run at requested scene and revision")
    for key in ("version", "hardware", "command"):
        label(record, key)
    label(record, "sender", TOKEN)
    label(record, "binding", r"[A-Za-z0-9_-]{1,128}")
    label(record, "binary", SHA)


def source(folder, gallery, scene, revision):
    record = read(folder / "source.json")
    provenance(record, scene, revision)
    require(record["drop"] in APPS, "unknown disconnected app")
    for ext in ("scene", "json"):
        path = gallery / f"{scene}.{ext}"
        require(record["inputs"][ext] == digest(path), f"wrong gallery {ext}")
    require(read(gallery / f"{scene}.json")["id"] == scene, "wrong gallery ID")
    times = [number(record["ms"][key], key) for key in
             "initial changed down isolated up rejoined deleted end".split()]
    require(all(a < b for a, b in zip(times, times[1:])), "sender timeline")
    states = record["states"]
    require(set(states) == set(STAGES[:3]), "unexpected source stages")
    for stage in STAGES[:3]:
        state = states[stage]
        for key in FIELDS + ["owner", "asset", "mesh", "uv2"]:
            label(state, key)
        for key in ("owner", "asset", "mesh", "uv2"):
            require(state[key] == states["initial"][key], f"{key} changed")
    for key in FIELDS:
        require(states["initial"][key] != states["changed"][key], f"no {key} edit")
    require(states["changed"]["transform"] != states["isolated"]["transform"],
            "no isolated edit")
    states["rejoined"] = states["isolated"]
    states["deleted"] = {**states["isolated"], "owner": None}
    return record


def receiver(folder, src, app, relayed=False):
    record = read(folder / f"{app}.json")
    provenance(record, src["scene"], src["revision"])
    require(record["app"] == app and record["origin"] == "receiver",
            "expected receiver export")
    for key in ("binding", "sender"):
        require(record[key] == src[key], f"wrong {key}")
    for key in ("profile", "project", "bridgeVersion"):
        label(record, key)
    require(record["bridgeVersion"] == "1.2.5", "wrong bridge version")
    label(record, "peer", TOKEN)
    require(record["raw"] == digest(folder / f"{app}.log"), "raw log mismatch")
    log = read(folder / f"{app}.log")
    for key in ("sender", "scene", "binding", "peer", "app", "revision", "binary", "mode"):
        require(log[key] == record[key], f"log mismatch {key}")
    require(json.dumps(log["events"], sort_keys=True) == json.dumps(record["events"], sort_keys=True),
            "applied snapshots disagree with receiver trace")
    dropped = src["drop"] == app
    expected_disconnects = [src["ms"]["down"]] if dropped else []
    if relayed and dropped:
        times = log["disconnects"]
        require(isinstance(times, list) and len(times) == 1 and
                src["ms"]["down"] <= number(times[0], "disconnect") < src["ms"]["isolated"],
                "receiver did not observe disconnect before isolation")
    else:
        require(log["disconnects"] == expected_disconnects, "unexpected disconnect history")
    reconnects = log["reconnects"]
    require(isinstance(reconnects, list) and len(reconnects) == int(dropped),
            "unexpected reconnect history")
    events = record["events"]
    stages = [s for s in STAGES if s != "isolated" or not dropped]
    require([e["stage"] for e in events] == stages, "missing or unexpected stage")
    ms = src["ms"]
    ends = dict(zip(STAGES, "changed down up deleted end".split()))
    session, seq = None, 0
    for event in events:
        stage = event["stage"]
        at = number(event["ms"], "ms")
        require(ms[stage] <= at < ms[ends[stage]], f"{stage} outside live window")
        current = label(event, "session", TOKEN)
        reconnect = dropped and stage == "rejoined"
        require((session != current) == (session is None or reconnect),
                f"{stage} session discontinuity")
        if reconnect:
            require(ms["up"] <= number(reconnects[0], "reconnect") <= at,
                    "reconnected outside recovery window")
        latest = number(event["seq"], "seq")
        require(reconnect or latest > seq, f"{stage} stale receiver sequence")
        seq, session = latest, current
        require(label(event, "local", SHA) == events[0]["local"], f"{stage} local overwrite")
        expected = src["states"][stage]
        require(isinstance(event["state"], dict) and
                json.dumps(event["state"], sort_keys=True) == json.dumps(expected, sort_keys=True),
                f"{stage} applied state mismatch")
    return record


def probe_ids(asset, owner):
    for value in (asset, owner):
        require(isinstance(value, str) and re.fullmatch(r"[1-9][0-9]{0,19}", value)
                and int(value) < 2**64, "invalid probe ID")
    require(asset != owner, "ambiguous probe IDs")
    return int(asset), int(owner)


def driver_ids(folder):
    asset, owner = (folder / "ids").read_text().split()
    return probe_ids(asset, owner)


def source_ids(src):
    state = src["states"]["initial"]
    return probe_ids(state["asset"], state["owner"])


def check_frames(path, conn, checkpoints, victim):
    """Recompute the relevant stage prefixes from captured bytes."""
    checksum = hashlib.sha256()
    transforms = deletes = 0
    checkpoints = list(checkpoints) + [conn]
    with path.open("rb") as stream:
        frames = 0
        for checkpoint in checkpoints:
            require(all(checkpoint[k] == conn[k] for k in ("session", "scene", "peer", "connected")),
                    "wrong stage connection")
            stop = number(checkpoint["frames"], "frames")
            require(frames <= stop <= conn["frames"], "nonmonotone frame count")
            while frames < stop:
                line = stream.readline((4 << 20) + 1)
                require(line.endswith(b"\n"), "partial wire frame")
                checksum.update(line)
                msg = json.loads(line, object_pairs_hook=unique)
                require(isinstance(msg, dict), "invalid wire frame")
                size = msg.get("bin", 0)
                require(type(size) is int and size >= 0, "invalid binary length")
                while size:
                    chunk = stream.read(min(65536, size))
                    require(chunk, "partial binary")
                    checksum.update(chunk)
                    size -= len(chunk)
                transforms += msg["t"] == "transform"
                if msg["t"] == "delete":
                    require(type(msg.get("id")) is int and msg["id"] == victim,
                            "wrong deletion target")
                    deletes += 1
                frames += 1
            require(checksum.hexdigest() == checkpoint["sha256"], "wire digest mismatch")
            require((transforms, deletes) == (checkpoint["transforms"], checkpoint["deletes"]),
                    "wire counters disagree with frames")
        require(not stream.read(1), "trailing wire data")


def check_wire(folder, src, record, victim):
    app = record["app"]
    end = read(folder / "end.json")
    require(end["ms"] == src["ms"] and end["drop"] == src["drop"], "wrong relay run")
    connections = end["connections"][app]
    dropped = app == src["drop"]
    require(len(connections) == 1 + dropped and connections[0]["peer"] == record["peer"],
            "unexpected connection history")
    checkpoints = {}
    for stage in ("isolated", "up", "deleted"):
        snapshot = read(folder / (stage + ".json"))
        require(snapshot["ms"] == {k: v for k, v in src["ms"].items() if v <= src["ms"][stage]},
                "wrong stage clock")
        checkpoints[stage] = snapshot["connections"][app][-1]
    for index, conn in enumerate(connections):
        require(conn["scene"] == src["binding"] and conn["sync"] is True, "wrong scene or no sync")
        cuts = [checkpoints["isolated"], checkpoints["up"]] if index == 0 else []
        if index == len(connections) - 1:
            cuts.append(checkpoints["deleted"])
        check_frames(folder / f"{app}-{index}.bin", conn, cuts, victim)
        require(conn["deletes"] == int(index == len(connections) - 1),
                "expected one deletion on final connection only")
    for event in record["events"]:
        recovered = dropped and event["stage"] in ("rejoined", "deleted")
        conn = connections[int(recovered)]
        require(event["session"] == conn["session"] and event["ms"] >= conn["connected"],
                "inspection outside bound connection")
    if not dropped:
        before = checkpoints["isolated"]
        after = checkpoints["up"]
        require(after["transforms"] > before["transforms"], "no isolated transform")
    require(checkpoints["deleted"]["deletes"] == 0, "premature deletion on wire")


def check_driver(wire, gallery, scene, revision, src):
    base = wire.parent
    # Qualification loads this script by path, outside the live script directory.
    sys.path.insert(0, str(Path(__file__).resolve().parent))
    try:
        from audit_driver import audit
    finally:
        sys.path.pop(0)
    require(driver_ids(base / "run" / scene) == source_ids(src), "driver probe IDs disagree")
    result = audit(base, scene, revision, strict=True, wire_root=wire, gallery=gallery)
    path = base / "audit.json"
    if path.exists():
        saved = read(path)
        require(saved["revision"] == revision and
                json.dumps(saved["cases"][scene], sort_keys=True) == json.dumps(result, sort_keys=True),
                "driver audit disagrees with retained result")


def verify(root, gallery, revision, wire=None):
    cells = []
    builds = {}
    for scene in SCENES:
        folder = root / scene
        rows = [{"scene": scene, "app": app, "status": "blocked"} for app in APPS]
        cells.extend(rows)
        try:
            active = "source"
            src = source(folder, gallery, scene, revision)
            require(builds.setdefault("sender", src["binary"]) == src["binary"],
                    "sender build changed")
            seen = set()
            if wire is not None:
                base = wire.parent
                raw = base / "run" / scene
                driver = any(path.exists() for path in
                             (raw / "ids", raw / "partial.json", base / "audit.json"))
                victim = source_ids(src)[1]
            for row in rows:
                active = app = row["app"]
                record = receiver(folder, src, app, wire is not None)
                if wire is not None:
                    check_wire(wire / scene, src, record, victim)
                    driver = driver or "files" in read(folder / f"{app}.log")
                require(builds.setdefault(app, record["binary"]) == record["binary"],
                        f"{app} build changed")
                identities = {(key, record[key]) for key in ("peer", "project", "raw")}
                require(not seen.intersection(identities), "duplicate receiver evidence")
                seen.update(identities)
                row["evidence"] = str(folder / f"{app}.json")
            if wire is not None and driver:
                active = "driver"
                check_driver(wire, gallery, scene, revision, src)
        except (OSError, ValueError, KeyError, TypeError, IndexError, RecursionError, OverflowError) as exc:
            for item in rows:
                item["reason"] = f"{active} {type(exc).__name__} {exc}"
        else:
            for item in rows:
                item["status"] = "pass"
    return {"revision": revision, "cells": cells}


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("run", type=Path)
    parser.add_argument("gallery", type=Path)
    parser.add_argument("revision")
    parser.add_argument("--wire", type=Path)
    args = parser.parse_args()
    result = verify(args.run, args.gallery, args.revision, args.wire)
    print(json.dumps(result, indent=2))
    return int(any(row["status"] != "pass" for row in result["cells"]))


if __name__ == "__main__":
    sys.exit(main())
