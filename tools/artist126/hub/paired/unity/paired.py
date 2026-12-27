# SPDX-License-Identifier: GPL-2.0-or-later
"""Hub only. Stage or run a new paired Unity trial, or verify its saved evidence."""

import argparse
import json
from datetime import datetime
import os
from pathlib import Path
import re
import secrets
import shutil
import sys

HERE = Path(__file__).resolve().parent
sys.path[:0] = [str(HERE.parents[1] / "room"), str(HERE.parent / "sender")]
import smoke
from smoke import digest, hashes, publish, read, require

PROBE = HERE / "PairProbe.cs"
SCENES = ("Room", "Cases")
ROOM_OWNERS = [10, 11, 12, 20, 21, 22, 23, 30, 40, 41]


def stage(root):
    require(root.is_absolute() and root.resolve() == root, "absolute scratch path required")
    for parent in root.parents:
        markers = ("Assets", "ProjectSettings", ".git", "project.godot", "*.uproject",
                   "*.blend", "*.scene", "Blendity.project", "Blendity.settings")
        require(not any(next(parent.glob(pattern), None) for pattern in markers),
                "choose scratch outside projects")
    root.mkdir()
    smoke.prepare(root / "room")
    package = root / "room/unity/Packages" / smoke.BRIDGE.name
    require(hashes(package) == hashes(smoke.BRIDGE), "bridge drift")
    shutil.copyfile(PROBE, package / "Editor" / PROBE.name)


def budget(seconds):
    end = datetime.fromisoformat(os.environ["ROOM126_SLOT_END"])
    require(end.utcoffset() is not None, "slot needs time zone")
    remaining = (end - datetime.now(end.tzinfo)).total_seconds()
    require(remaining > 15, "no editor time remaining")
    return min(seconds, remaining - 10)


def run(root, sender, unity, authorize, frames, same_update=False, expect_retained=False):
    require(authorize is True, "explicit local --authorize-fixture required")
    budget(1)
    import pairbase
    stage(root)
    project = root / "room/unity"
    token = secrets.token_hex(16)
    receipt = dict(token=token, bridge=hashes(smoke.BRIDGE), probe=digest(PROBE),
                   unity=digest(unity), sender=digest(sender), pids=[], sameUpdate=same_update)
    for phase in ("first", "reload"):
        budget(1)
        env = dict(os.environ, ROOM126_DIR=str(root), PAIR126_LOCAL=token, PAIR126_PHASE=phase,
                   BLENDITY_PREFS_DIR=str(root / "room/prefs"))
        publish(root / (phase + ".permit"), dict(token=token, project=project.as_posix(),
                                                 sameUpdate=same_update))
        args = [unity, "-batchmode", "-projectPath", project, "-executeMethod",
                "Blendity.LiveLink.PairEntry.Run", "-logFile", root / (phase + ".log")]
        with smoke.child(args, cwd=root, env=env) as process:
            receipt["pids"].append(process.pid)
            if phase == "first":
                smoke.wait(root / "waiting", process, budget(240))
                with pairbase.start(root / "sender", sender, frames=frames) as info:
                    pairbase.check(info)
                    check_connection(info)
                    publish(root / "connect.json", info)
                    smoke.wait(root / "live.json", process, budget(120))
                    pairbase.check(info)
            require(process.wait(timeout=budget(240)) == 0, phase + " Unity failed")
        if phase == "first":
            receipt["scenes"] = scenes(project)
    receipt["proof"] = evidence(root)
    publish(root / "receipt.json", receipt)
    verify(root, sender, unity, expect_retained)


def scenes(project):
    return {name: digest(project / "Assets" / (name + ".unity")) for name in SCENES}


def evidence(root):
    return {name: digest(root / name) for name in
            ("live.json", "first.json", "reload.json", "connect.json", "sender/receipt.json")}


def check_connection(info):
    require(type(info["port"]) is int and 0 < info["port"] <= 65535
            and type(info["sender"]) is int and info["sender"] > 0, "sender process")
    require(all(re.fullmatch("[a-f0-9]{32}", info[k]) for k in ("project", "branch", "scene", "run")),
            "invalid scope")
    require(info["mode"] == "protect" and type(info["v"]) is int and info["v"] == 1 and
            info["pair126"] == "/".join(info[k] for k in ("project", "branch", "scene")), "sender mismatch")


def validate(r, info, live, first, reload, *, expect_retained=False):
    check_connection(info)
    require(live["run"] == info["run"] and live["pair"] == info["pair126"], "sender mismatch")
    require(len(set(r["pids"])) == 2 and re.fullmatch("[a-f0-9]{32}", r["token"]), "restart missing")
    before_pid, after_pid = r["pids"]
    for report, pid in ((live, before_pid), (first, before_pid), (reload, after_pid)):
        require(report["token"] == r["token"] and report["pid"] == pid, "stale capture")
    require(live["session"] and live["revision"].isdigit() and int(live["revision"]) > 0
            and live["days"] == 7 and live["owners"] == reload["owners"]
            and live["owners"] == ROOM_OWNERS, "room inventory")
    for key, before in (("room", live), ("assets", first)):
        values = before[key]
        require(values == reload[key] and len(values) == 3 and len({v[:32] for v in values}) == 3
                and all(re.fullmatch("[0-9a-f]{32}:[0-9A-F]{64}:[0-9A-F]{64}", v)
                        for v in values), key + " GUID or bytes changed")
    require(first["state"] == "interrupted-restored-unlinked-packed" and
            reload["state"] == ("retained-pinned-reverse-cancel" if expect_retained else
                                "committed-pinned-reverse-cancel") and
            first["bundle"] == reload["bundle"] and re.fullmatch("[0-9A-F]{64}", first["bundle"]),
            "incomplete recovery")
    require(type(r["sameUpdate"]) is bool and first["sameUpdate"] is reload["sameUpdate"]
            is r["sameUpdate"], "comparison mode")
    for report, ids, session, revision, before, after in (
            (first, (71, 72), "trial1", "1", "0", "1"),
            (reload, (71,), "reload", "5", "1", "2")):
        rows = report["deletions"]
        require(type(rows) is list and len(rows) == len(ids), "missing destruction")
        instances = set()
        for row, owner in zip(rows, ids):
            instance = row["instance"]
            require(type(instance) is int and instance != 0 and instance not in instances and
                    type(row["matches"]) is int and type(row["owner"]) is int and
                    type(row["observed"]) is int and row["observed"] == instance and
                    row == dict(owner=owner, instance=instance, observed=instance, matches=1,
                                session=session, revision=revision, before=before, after=after),
                    "wrong destruction receipt")
            instances.add(instance)
    reverse, cancel = map(json.loads, reload["events"])
    require(reverse["t"] == "catalog126" and reverse["v"] == 1 and reverse["action"] == "reverse"
            and reverse["owner"] == "71" and reverse["event"] == "2" and reverse["revision"] == "5"
            and reverse["project"] == "fixture" and reverse["branch"] == "local"
            and reverse["scene"] == "cases" and reverse["session"] == "reload"
            and reverse["peer"] and reverse["destination"] == first["destination"] == reload["destination"]
            and re.fullmatch("unity_[0-9a-f]{32}", reverse["destination"])
            and cancel == dict(reverse, action="cancel"), "wrong reverse/cancellation")


def verify(root, sender, unity, expect_retained=False):
    r = read(root / "receipt.json")
    info = read(root / "connect.json")
    import pairbase
    source = pairbase.verify(root / "sender", sender)
    require(all(source[k] == v for k, v in info.items()), "sender receipt")
    require(r["bridge"] == hashes(smoke.BRIDGE) and r["probe"] == digest(PROBE)
            and r["unity"] == digest(unity) and r["sender"] == digest(sender)
            and r["scenes"] == scenes(root / "room/unity") and r["proof"] == evidence(root), "drift")
    validate(r, info, *(read(root / (name + ".json")) for name in ("live", "first", "reload")),
             expect_retained=expect_retained)


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("action", choices=["stage", "run", "verify"])
    parser.add_argument("root", type=Path)
    parser.add_argument("--authorize-fixture", action="store_true")
    parser.add_argument("--expect-retained", action="store_true", help="require keep in place, no cleanup credit")
    parser.add_argument("--same-update", action="store_true")
    parser.add_argument("--frames", type=int, default=30000)
    for key in ("sender", "unity"):
        parser.add_argument("--" + key, type=Path)
    args = parser.parse_args()
    if args.action == "stage":
        stage(args.root)
    else:
        if not args.sender or not args.unity:
            parser.error("provide --sender and --unity")
        paths = args.root, args.sender.resolve(strict=True), args.unity.resolve(strict=True)
        if args.action == "run":
            run(*paths, args.authorize_fixture, args.frames, args.same_update, args.expect_retained)
        else:
            verify(*paths, args.expect_retained)
    print(args.action, "passed", args.root, "retained only" if args.expect_retained else "")
