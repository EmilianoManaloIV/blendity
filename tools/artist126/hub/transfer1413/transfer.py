# SPDX-License-Identifier: GPL-2.0-or-later
"""Hub-only loopback trial between the 1407 test worker and a disposable Unity editor."""

import argparse
from datetime import datetime
import json
import os
from pathlib import Path
import queue
import re
import shutil
import socket
import struct
import subprocess
import sys
import threading

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE.parent / "room"))
from smoke import BRIDGE, child, digest, hashes, publish, read, require, wait

PROBE = HERE / "Checker1413.cs"
ORDERS = {"asset": ["bulk", "mesh", "chart"], "ordinary": ["mesh", "bulk", "chart"],
          "retry": ["mesh", "reject", "bulk", "chart"]}


def stage(root):
    require(root.is_absolute() and root.resolve() == root, "absolute scratch path")
    for parent in root.parents:
        for marker in (".git", "Assets", "ProjectSettings", "*.uproject", "project.godot", "Blendity.project"):
            require(not next(parent.glob(marker), None), "project ancestor")
    root.mkdir()
    project = root / "project"
    (project / "Assets").mkdir(parents=True)
    (project / "ProjectSettings").mkdir()
    package = project / "Packages" / BRIDGE.name
    shutil.copytree(BRIDGE, package)
    require(hashes(package) == hashes(BRIDGE), "package drift")
    shutil.copyfile(PROBE, package / "Editor" / PROBE.name)
    modules = "animation audio imgui imageconversion jsonserialize physics terrain terrainphysics ui uielements particlesystem director wind"
    publish(project / "Packages/manifest.json",
            {"dependencies": {"com.unity.modules." + m: "1.0.0" for m in modules.split()}})


def budget(seconds):
    end = datetime.fromisoformat(os.environ["ROOM126_SLOT_END"])
    require(end.utcoffset() is not None, "timezone required")
    left = (end - datetime.now(end.tzinfo)).total_seconds() - 30
    require(left > 0, "slot exhausted")
    return min(left, seconds)


def hello_peer(hello):
    require(hello["t"] == "client" and hello["app"].startswith("Unity ") and
            "pair126" not in hello and "lightmaps" in hello["caps"], "unpaired Unity required")
    version, peer, state, features = hello["ll125"].split("|")
    require(version == "1" and peer and state == "ready" and
            {"assets=1", "ack=1", "transport=1"} <= set(features.split(",")), "offer")
    return peer


def check_ack(ack, peer, mode, owner, revision, status):
    require(ack["t"] == "ll125_ack" and ack["feature"] == "assets" and
            type(ack["v"]) is int and ack["v"] == 1 and ack["peer"] == peer and
            ack["scene"] == "checker" and ack["session"] == mode and ack["owner"] == str(owner) and
            ack["revision"] == str(revision) and ack["status"] == status, "wrong receipt")


def sender_passed(log):
    lines = log.splitlines()
    require(sum(line.startswith(b"[ ok ] 1407:") for line in lines) == 2 and
            any(line.startswith(b"[ ok ] 1407: reusable, ordinary and baked") for line in lines) and
            any(line.startswith(b"[ ok ] 1407: reusable Live Link geometry") for line in lines) and
            re.fullmatch(rb"[1-9][0-9]* checks, 0 failed", lines[-1]), "missing 1407 checks")


def pump(process, log, messages):
    # Drain stdout continuously so a large GLB cannot fill a pipe while Unity waits.
    with log.open("xb") as output:
        for line in process.stdout:
            output.write(line)
            output.flush()
            if line.startswith(b"1413 "):
                messages.put(line)
    messages.put(None)


def relay(root, mode, conn, editor, sender):
    scratch = root / mode
    scratch.mkdir()
    env = {k: v for k, v in os.environ.items() if not k.upper().startswith("BLENDITY_")}
    for key in ("PROJECT", "TRASH", "PREFS_DIR", "CACHE_DIR", "TEST_DIR"):
        (scratch / key).mkdir()
        env["BLENDITY_" + key] = str(scratch / key)
    env.update(BLENDITY_TRANSFER1413=mode, BLENDITY_TEST_FILTER="1407:")
    log = scratch / "sender.log"
    conn.settimeout(budget(60))
    with conn.makefile("rb") as incoming, child(
            [sender, "--group", "ll125_1073"], env=env, cwd=scratch,
            stdin=subprocess.PIPE, stdout=subprocess.PIPE, stderr=subprocess.STDOUT) as driver:
        messages = queue.Queue()
        reader = threading.Thread(target=pump, args=(driver, log, messages), daemon=True)
        reader.start()

        def take(label):
            line = messages.get(timeout=budget(90))
            require(line and line.startswith(b"1413 " + label + b" "), "expected " + label.decode())
            return bytes.fromhex(line.split()[2].decode())

        def receive(limit):
            conn.settimeout(budget(60))
            line = incoming.readline(limit + 1)
            require(len(line) <= limit and line.endswith(b"\n"), "incomplete Unity line")
            return json.loads(line), line

        hello, line = receive(512)
        peer = hello_peer(hello)
        driver.stdin.write(line)
        driver.stdin.flush()
        ready = take(b"session")
        require(json.loads(ready) == dict(t="ll125", v=1, peer=peer, scene="checker",
                                          session=mode, ready=True), "sender binding")
        owner = int(take(b"owner"))
        require(0 < owner < 2**53, "owner")
        ordinary, chart = take(b"ordinary"), take(b"chart")
        require(ordinary.startswith(b"glTF") and chart.startswith(b"glTF") and chart != ordinary, "worker")
        count = 0

        def send(header, data=b""):
            nonlocal count
            if data:
                header["bin"] = len(data)
            conn.sendall(json.dumps(header, separators=(",", ":")).encode() + b"\n" + data)
            count += 1

        send(dict(t="object", id=owner, name="Checker", kind="mesh", active=True, materials=[1]))
        send(json.loads(ready))
        revision = 0
        for step in ORDERS[mode]:
            if step == "mesh":
                send(dict(t="mesh", id=owner, verts=4), ordinary)
            elif step == "chart":
                send(dict(t="lightmap", page="3", width=1, height=1), struct.pack("<fff", .5, .5, .5))
                send(dict(t="lightmapbind", id=owner, page="3", binding="7"))
                send(dict(t="mesh", id=owner, verts=4, lightmap="3", binding="7"), chart)
            else:
                offset = 0
                while True:
                    header = json.loads(take(b"chunk"))
                    require(header["offset"] == offset and header["raw"] > 0 and
                            header["key"] == "assets/" + str(owner), "chunk order")
                    send(header, take(b"bytes"))
                    offset += header["raw"]
                    if offset >= header["total"]:
                        break
                fresh = int(take(b"receipt"))
                require(offset == header["total"] and fresh > revision and header["rev"] == str(fresh), "revision")
                revision = fresh
                ack, line = receive(4096)
                publish(scratch / (step + ".json"), ack)
                check_ack(ack, peer, mode, owner, revision, "rejected" if step == "reject" else "applied")
                driver.stdin.write(line)
                driver.stdin.flush()
            path = root / (mode + "-" + step)
            path.with_suffix(".part").write_text(f"{count} {owner} {revision}", encoding="ascii")
            path.with_suffix(".part").rename(path)
            wait(path.with_suffix(".ok"), editor, budget(60))
        driver.stdin.close()
        require(driver.wait(timeout=budget(90)) == 0, "sender failed")
        reader.join(timeout=budget(10))
        require(not reader.is_alive() and messages.get_nowait() is None, "extra transfer")
        sender_passed(log.read_bytes())
        return dict(hello=hello, owner=owner, pid=driver.pid)


def evidence(root):
    files = [root / "unity.log"]
    for mode, steps in ORDERS.items():
        files.append(root / mode / "sender.log")
        for step in steps:
            files.extend([root / (mode + "-" + step + suffix) for suffix in ("", ".ok")])
            if step in ("bulk", "reject"):
                files.append(root / mode / (step + ".json"))
    return {p.relative_to(root).as_posix(): digest(p) for p in files}


def verify(root, sender, unity):
    record = read(root / "receipt.json")
    require(record["bridge"] == hashes(BRIDGE) and record["probe"] == digest(PROBE) and
            record["sender"] == digest(sender) and record["unity"] == digest(unity), "pin drift")
    require(record["evidence"] == evidence(root) and set(record["cases"]) == set(ORDERS), "evidence drift")
    guids = set()
    for mode, steps in ORDERS.items():
        case = record["cases"][mode]
        peer = hello_peer(case["hello"])
        sender_passed((root / mode / "sender.log").read_bytes())
        count = revision = 0
        guid = None
        for step in steps:
            path = root / (mode + "-" + step)
            current = path.with_suffix(".ok").read_text(encoding="utf-8-sig")
            require(re.fullmatch("[0-9a-f]{32}", current) and (guid is None or current == guid), "identity")
            guid = current
            n, owner, rev = map(int, path.read_text().split())
            require(n > count and owner == case["owner"], "message order")
            count = n
            if step in ("bulk", "reject"):
                require(rev > revision, "retry revision")
                check_ack(read(root / mode / (step + ".json")), peer, mode, owner, rev,
                          "rejected" if step == "reject" else "applied")
                revision = rev
            require(revision == rev, "revision drift")
        guids.add(guid)
    require(len(guids) == len(ORDERS), "owner mesh reused across scenes")


def run(root, sender, unity):
    budget(1)
    stage(root)
    record = dict(bridge=hashes(BRIDGE), probe=digest(PROBE), sender=digest(sender),
                  unity=digest(unity), cases={})
    budget(1)
    with socket.socket() as listener:
        listener.bind(("127.0.0.1", 0))
        listener.listen(1)
        (root / "permit").write_text(str(listener.getsockname()[1]), encoding="ascii")
        args = [unity, "-batchmode", "-nographics", "-projectPath", root / "project",
                "-executeMethod", "Blendity.LiveLink.CheckerEntry1413.Run", "-logFile", root / "unity.log"]
        env = dict(os.environ, CHECKER1413=root.as_posix())
        with child(args, env=env, cwd=root) as editor:
            record["editor"] = editor.pid
            for mode in ORDERS:
                listener.settimeout(budget(300 if mode == "asset" else 60))
                conn, _ = listener.accept()
                with conn:
                    record["cases"][mode] = relay(root, mode, conn, editor, sender)
            require(editor.wait(timeout=budget(60)) == 0, "Unity failed")
    record["evidence"] = evidence(root)
    publish(root / "receipt.json", record)
    verify(root, sender, unity)


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("action", choices=["stage", "run", "verify"])
    parser.add_argument("root", type=Path)
    parser.add_argument("--sender", type=Path)
    parser.add_argument("--unity", type=Path)
    args = parser.parse_args()
    if args.action == "stage":
        stage(args.root)
    else:
        require(args.sender and args.sender.is_absolute() and args.unity and args.unity.is_absolute(), "absolute pins")
        (run if args.action == "run" else verify)(args.root, args.sender, args.unity)
    print(args.action, "passed", args.root)
