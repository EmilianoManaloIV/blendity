# SPDX-License-Identifier: GPL-2.0-or-later
"""Hub-only runner. Stage and run are one operation so a directory cannot be reused."""
import argparse
from datetime import datetime
import hashlib
import json
import os
from pathlib import Path
import subprocess
import sys
import uuid

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE.parent.parent / "room_blender"))
from checks import check_inventory, require

FLAG = "--allow-disposable-removal"


def read(path):
    return json.loads(path.read_text(encoding="utf8"))


def write(path, data):
    with path.open("x", encoding="utf8") as stream:
        json.dump(data, stream, indent=2, allow_nan=False)


def stage(root, authorized):
    require(authorized and root.is_absolute(), "local disposable removal authorization and absolute path required")
    root.mkdir()
    token = uuid.uuid4().hex
    write(root / "stage.json", token)
    return token


def remaining():
    end = datetime.fromisoformat(os.environ["ROOM126_SLOT_END"])
    seconds = (end - datetime.now().astimezone()).total_seconds()
    require(seconds > 15, "Hub slot exhausted")
    return min(150, seconds - 10)


def validate(root):
    token = read(root / "stage.json")
    local, live = [read(root / (key + ".json")) for key in ("local", "live")]
    require(local["stage"] == live["stage"] == token and local["version"] == live["version"], "mixed runs")
    require(local["states"] == ["live", "unlink", "live"] and local["interrupted"] == [10, 11]
            and len(set(local["retained"])) == len(local["retained"]) == 2, "local recovery incomplete")
    ready, reverse, cancel = local["events"]
    require(ready["destination"] and ready == dict(t="catalog126", action="ready", v=1, project="p",
            branch="b", scene="s", peer="blender-a", session="socket-1", revision="10",
            destination=ready["destination"])
            and reverse == dict(ready, action="reverse", owner="17", event="1")
            and cancel == dict(reverse, action="cancel"), "reverse cancellation mismatch")
    info = read(root / "sender/connect.json")
    receipt = read(root / "sender/receipt.json")
    require(all(receipt[k] == v for k, v in info.items()) and receipt["exit"] == 0
            and info["mode"] == "protect" and info["run"] == live["run"], "sender mismatch")
    check_inventory(live["objects"], 0)
    line = live["ready"]
    require(line["action"] == "ready" and line["v"] == 1 and line["t"] == "catalog126"
            and all(line[k] == info[k] for k in ("project", "branch", "scene"))
            and line["session"] and line["peer"] and line["destination"]
            and int(line["revision"]) > 0 and sorted(live["objects"]) == sorted(live["inventory"]),
            "live inventory mismatch")


def hashes(root):
    result = {}
    for name in ("local.json", "live.json", "sender/receipt.json", "sender/connect.json",
                 "local/restore.blend", "local/unlink.blend", "local/reverse.blend", "local/recovery.blend"):
        path = root / name
        require(path.stat().st_size, name)
        with path.open("rb") as stream:
            result[name] = hashlib.file_digest(stream, "sha256").hexdigest()
    return result


def run(root, args):
    remaining()
    token = stage(root, args.allow_disposable_removal)
    sys.path.insert(0, str(HERE.parent / "sender"))
    import pairbase

    def launch(kind):
        folder = root / kind
        folder.mkdir()
        env = dict(os.environ, BLENDER_USER_RESOURCES=str(folder), BLENDER_USER_CONFIG=str(folder / "config"),
                   TEMP=str(folder), TMP=str(folder), TMPDIR=str(folder))
        cmd = [args.blender, "--background", "--factory-startup", "--disable-autoexec",
               "--python-exit-code", "7", "--python", HERE / "probe.py", "--", root, token, kind]
        if kind == "local":
            cmd.append(FLAG)
        with (folder / "output.log").open("xb") as log:
            subprocess.run(cmd, cwd=folder, env=env, stdout=log, stderr=subprocess.STDOUT,
                           check=True, timeout=remaining())
        read(root / (kind + ".json"))

    launch("local")
    with pairbase.start(root / "sender", args.exe, frames=30000) as info:
        launch("live")
        pairbase.check(info)
    pairbase.verify(root / "sender", args.exe)
    validate(root)
    write(root / "complete.json", hashes(root))


if __name__ == "__main__":
    parser = argparse.ArgumentParser()
    parser.add_argument("action", choices=["run", "verify"])
    parser.add_argument("root", type=Path)
    parser.add_argument("--blender", type=Path)
    parser.add_argument("--exe", type=Path, required=True)
    parser.add_argument(FLAG, action="store_true")
    args = parser.parse_args()
    if args.action == "run":
        require(all(p and p.is_absolute() and p.is_file() for p in (args.blender, args.exe)), "absolute binaries")
        run(args.root, args)
    else:
        sys.path.insert(0, str(HERE.parent / "sender"))
        import pairbase
        pairbase.verify(args.root / "sender", args.exe)
    validate(args.root)
    require(read(args.root / "complete.json") == hashes(args.root), "changed evidence")
    print("Paired Blender checks passed", args.root)
