"""Supplement 1130 driver inspections. No normalized live or renderer credit."""
import argparse
from collections import Counter
import hashlib
import json
from pathlib import Path
import subprocess
import sys

from qualify import SCENE_IDS, PROFILES, sha, unique


def read(path):
    return json.loads(path.read_bytes(), object_pairs_hook=unique)


def require(ok, reason):
    if not ok:
        raise ValueError(reason)


def session(prefix, connection):
    hello = read(prefix.with_suffix(".client"))
    version, peer, state, features = hello["ll125"].split("|")
    require((version, peer, state) == ("1", connection["peer"], "ready")
            and hello["bridge"] == "1.2.5", "wrong peer or bridge")
    caps = unique(pair.split("=") for pair in features.split(","))
    offered = all(caps.get(key) == "1" for key in ("lights", "environment", "ack"))
    world = False
    sent = None
    binding = ("peer", "scene", "session")
    wire = prefix.with_suffix(".bin")
    length = wire.stat().st_size
    with wire.open("rb") as stream:
        while line := stream.readline():
            msg = json.loads(line, object_pairs_hook=unique)
            size = msg.get("bin", 0)
            require(type(size) is int and size >= 0, "invalid payload size")
            require(stream.seek(size, 1) <= length, "truncated payload")
            if msg["t"] == "world":
                world = msg["mode"] == "gradient"
            if msg["t"] != "ll125_lights" or msg["owner"] != "0":
                continue
            body = msg["body"]
            require(world and sent is None and msg["feature"] == "lights"
                    and body["type"] == "environment" and type(body["mode"]) is int and body["mode"] == 0
                    and body["hdri_asset"] == "0", "unexpected gallery environment")
            require(all(msg[k] == connection[k] for k in binding), "wrong outbound binding")
            sent = msg["revision"]
    status = "unconfirmed" if sent is not None else "not sent"
    for line in prefix.with_suffix(".returns").read_bytes().splitlines():
        ack = json.loads(line, object_pairs_hook=unique)
        if (ack.get("t"), ack.get("feature"), ack.get("owner")) != ("ll125_ack", "lights", "0"):
            continue
        require(sent is not None and status == "unconfirmed" and ack["revision"] == sent
                and all(ack[k] == connection[k] for k in binding), "unmatched environment receipt")
        require(ack["status"] in ("applied", "rejected"), "unexpected environment status")
        status = ack["status"]
    return dict(offered=offered, legacy_gradient=world, receipt=status)


def summarize(root, revision, report, only=None):
    require(report["scope"] == "partial native inspections only" and sha(revision)
            and report["revision"] == revision, "wrong scope or revision")
    expected = {only} if only else set(SCENE_IDS)
    require(set(report["cases"]) == expected, "expected requested scene or all ten scenes")
    totals, sessions, issues = Counter(), {}, []
    for scene, apps in report["cases"].items():
        require(set(apps) == {app.lower() for app in PROFILES}, "expected four receivers")
        wire = root / "wire" / scene
        trace = read(wire / "end.json")
        for app, case in apps.items():
            connections = trace["connections"][app]
            require(len(connections) == 1 + (app == "blender"), "wrong session count")
            observed = Counter()
            for i, connection in enumerate(connections):
                name = f"{scene}/{app}-{i}"
                row = session(wire / f"{app}-{i}", connection)
                sessions[name] = row
                if row["receipt"] != "not sent":
                    observed["environment/" + row["receipt"]] += 1
                if not row["offered"] or row["receipt"] != "applied":
                    issues.append(name)
            tally = case["receipts"]
            require(observed == {k: v for k, v in tally.items() if k.startswith("environment/")},
                    "environment tally mismatch")
            if (not tally.get("lights/applied") or not tally.get("materials/applied")
                    or any(not k.endswith("/applied") for k in tally if not k.startswith("environment/"))):
                issues.append(scene + "/" + app + " light or material gap")
            totals.update(tally)
            totals["inspections"] += case["inspections"]
    return dict(scope="partial native inspections and environment receipts only",
                revision=revision, scenes=sorted(expected), totals=totals, sessions=sessions, gaps=issues,
                status="blocked" if issues else "partial", normalized_live_passes=0)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("root", type=Path)
    parser.add_argument("revision")
    parser.add_argument("--scene", choices=SCENE_IDS, help="spot check one completed driver scene")
    args = parser.parse_args()
    try:
        driver = Path(__file__).resolve().parents[1] / "live/audit_driver.py"
        command = [sys.executable, "-B", driver, args.root, args.revision]
        if args.scene:
            command.extend(["--scene", args.scene])
        proc = subprocess.run(command, stdout=subprocess.PIPE)
        require(proc.returncode == 0, "joined 1130 driver audit required")
        raw = proc.stdout if args.scene else (args.root / "audit.json").read_bytes()
        report = json.loads(raw, object_pairs_hook=unique)
        require(json.loads(proc.stdout, object_pairs_hook=unique) == report, "audit differs from raw capture")
        result = summarize(args.root, args.revision, report, args.scene)
        result["audit_sha256"] = hashlib.sha256(raw).hexdigest()
    except (ValueError, KeyError, TypeError, OSError, AttributeError, OverflowError, RecursionError) as exc:
        result = dict(status="blocked", error=str(exc), normalized_live_passes=0)
    print(json.dumps(result, indent=2))
    return int(result["status"] == "blocked")


if __name__ == "__main__":
    sys.exit(main())
