# SPDX-License-Identifier: GPL-2.0-or-later
"""Hub-only disposable paired UE 5.8 trial."""
import argparse
from contextlib import contextmanager
import datetime
import getpass
import json
import os
from pathlib import Path
import re
import secrets
import stat
import subprocess
import sys
import time

HERE = Path(__file__).resolve().parent
sys.path[:0] = [str(HERE.parent / "sender"), str(HERE.parents[1] / "room_unreal"),
                str(HERE.parents[4] / "tools/ll125/volumes")]
from room126 import replace, require, smoke

PRIVATE = Path("Live/Plugins/BlendityLiveLink/Source/BlendityLiveLink/Private")
PAIR = Path("Live/Saved/BlendityPair126.txt")


def isolated(root):
    require(root.is_absolute() and root.resolve() == root and
            re.fullmatch(r"[a-zA-Z0-9_:/ .-]+", root.as_posix()), "use a simple absolute scratch path")
    for parent in root.parents:
        require(not any((parent / name).exists() for name in (".git", "Assets", "project.godot", "ProjectSettings",
                "Blendity.project", "Blendity.settings")) and
                not any(any(parent.glob(pattern)) for pattern in ("*.uproject", "*.blend", "*.scene")), "outside projects only")


def stage(root):
    isolated(root)
    import sandbox
    root.mkdir()
    live = root / "Live"
    sandbox.project(live)
    private = root / PRIVATE
    (private / "HubObserve.cpp").unlink()
    token = secrets.token_hex(16)
    for name in ("BlendityLinkApplier", "BlendityLinkClient", "BlendityProjectSync"):
        replace(private / (name + ".h"), "private:", "private:\n\tfriend struct FPair1335;")
    replace(private / "BlendityProjectSync.h", "int32 Days = 7;", "std::string ProbeReady;\n\tint32 Days = 7;")
    store = private / "LinkCatalogStore.cpp"
    replace(store, "Link.Outbound = Ready;", "ProbeReady = Ready;\n\tLink.Outbound = Ready;")
    with store.open("a", encoding="utf8") as out:
        out.write('\n#include "Pair1335.inl"\n')
    probe = (HERE / "Pair1335.inl").read_text(encoding="utf8")
    (private / "Pair1335.inl").write_text(probe.replace("@RUN@", token).replace(
        "@PROJECT@", live.as_posix() + "/"), encoding="utf8")
    replace(private / "BlendityLiveLinkModule.cpp", "Client.Tick();",
            "extern void TickPair1335(FBlendityLinkClient&);\n\t\tTickPair1335(Client);")
    smoke.publish(root / "stage.json", dict(root=str(root), token=token, files=smoke.hashes(live)))
    return token


def blank(content, after_launch):
    if not after_launch:
        return not any(content.iterdir())
    developer = Path("Developers") / getpass.getuser()
    allowed = {p.as_posix() for p in (Path("Collections"), Path("Developers"),
                                     developer, developer / "Collections")}
    pending = [content]
    while pending:
        for child in pending.pop().iterdir():
            if not child.is_dir() or child.relative_to(content).as_posix() not in allowed:
                return False
            pending.append(child)
    return True


def staged(root, approval=None, *, after_launch=False):
    isolated(root)
    for path in [root, *root.rglob("*")]:
        meta = path.lstat()
        require(not path.is_symlink() and not getattr(meta, "st_file_attributes", 0) &
                stat.FILE_ATTRIBUTE_REPARSE_POINT and (path.is_dir() or meta.st_nlink == 1), "linked trial file")
    data = smoke.read(root / "stage.json")
    token = data["token"]
    require(data["root"] == str(root) and re.fullmatch("[0-9a-f]{32}", token), "wrong trial")
    live = root / "Live"
    require("Lobby.uproject" in data["files"] and "Content" in os.listdir(live) and
            blank(live / "Content", after_launch and approval is None), "expected blank Lobby")
    for name, digest in data["files"].items():
        file = live / name
        require(file.resolve().is_relative_to(live) and smoke.digest(file) == digest, f"changed {name}")
    if approval is not None:
        require(approval == token and set(os.listdir(root)) == {"Live", "stage.json"}, "approval or reuse")
        require(not any((live / name).exists() for name in ("approval.txt", "cold.txt", "live-report.txt",
                "ready1335.txt", "ready1335.part", "port1335.txt", "port1335.part",
                "Saved/Blendity126", "Saved/BlendityPair126.txt", "Saved/BlendityExpire126.txt")), "stale trial")
    return token


def scope(info):
    pair = info["pair126"]
    require(info["v"] == 1 and info["mode"] == "protect" and
            re.fullmatch(r"[0-9a-f]{32}(/[0-9a-f]{32}){2}", pair) and
            pair == "/".join(info[k] for k in ("project", "branch", "scene")) and
            type(info["port"]) is int and 0 < info["port"] < 65536 and
            re.fullmatch("[0-9a-f]{32}", info["run"]), "unexpected sender")
    return pair


def reports(token, info, live, cold):
    scope(info)
    run_id, first, restore, second, reverse, cancel, unlink = live.splitlines()
    require(run_id == token and restore == "interrupted restore retained" and
            unlink == "cancelled unlink retained", "incomplete actions")
    a, b, request, revoke = map(json.loads, (first, second, reverse, cancel))
    for ready in (a, b):
        require(ready == dict(t="catalog126", v=1, action="ready", project=info["project"],
                branch=info["branch"], scene=info["scene"], peer=ready["peer"], session=ready["session"],
                destination=ready["destination"], revision=ready["revision"]) and
                re.fullmatch("[1-9][0-9]*", ready["revision"]) and
                all(re.fullmatch("[A-Za-z0-9_-]{1,128}", ready[k]) for k in ("peer", "session", "destination")),
                "invalid ready")
    require(a["session"] != b["session"] and int(a["revision"]) < int(b["revision"]) and
            a["destination"] == b["destination"], "stale replay")
    require(request == dict(b, action="reverse", owner="30", event="1") and
            revoke == dict(request, action="cancel"), "confirmation or cancellation mismatch")
    require(cold.splitlines() == [token, b["destination"], b["revision"], "unlinked 30 retained 10"],
            "reload mismatch")


def evidence(root, info):
    folder = PAIR.parent / "Blendity126" / scope(info)
    files = [PAIR, "Live/ready1335.txt", "Live/port1335.txt", "Live/approval.txt", "stage.json", "sender/connect.json", "sender/receipt.json", "Live/live-report.txt",
             folder / "catalog126.bin", folder / "live.txt"]
    return {str(f): smoke.digest(root / f) for f in files}


def verify(root, sender, editor):
    token = staged(root, after_launch=True)
    info = smoke.read(root / "sender/connect.json")
    import pairbase
    receipt = pairbase.verify(root / "sender", sender)
    require((root / "Live/approval.txt").read_text() == token and
            receipt["exit"] == 0 and all(receipt[k] == v for k, v in info.items()) and
            (root / PAIR).read_text() == scope(info), "wrong sender receipt")
    require((root / "Live/ready1335.txt").read_bytes() == token.encode() and
            (root / "Live/port1335.txt").read_bytes() == f"{token}:{info['port']}".encode(), "wrong handshake")
    proof = smoke.read(root / "proof.json")
    require(proof == dict(token=token, sender=smoke.digest(sender), editor=smoke.digest(editor),
            files=evidence(root, info), cold=smoke.digest(root / "Live/cold.txt")), "changed evidence")
    reports(token, info, *( (root / "Live" / name).read_text(encoding="utf8")
                            for name in ("live-report.txt", "cold.txt")))


def budget():
    remaining = (datetime.datetime.fromisoformat(os.environ["ROOM126_SLOT_END"]) -
                 datetime.datetime.now(datetime.timezone.utc)).total_seconds()
    require(remaining > 10, "slot ended")
    return min(360, remaining - 5)


@contextmanager
def launch(root, editor, token, *flags):
    budget()
    label = "cold" if "-Cold1335" in flags else "live"
    profile = root / ("prefs-" + label)
    profile.mkdir()
    args = [editor, root / "Live/Lobby.uproject", "/Engine/Maps/Entry", "-unattended", "-nosplash",
            "-NoSound", "-NoSourceControl", "-NoLiveCoding", "-NoAssetRegistryCache",
            f"-Pair1335={token}", *flags]
    with (root / (label + ".log")).open("xb") as log, smoke.child(
            args, cwd=root, stdout=log, stderr=subprocess.STDOUT,
            env=dict(os.environ, BLENDITY_PREFS_DIR=str(profile))) as process:
        yield process


def alive(process):
    require(process.poll() is None, "editor exited before pairing")


def wait_ready(root, process, token):
    ready = root / "Live/ready1335.txt"
    deadline = time.monotonic() + budget()
    while time.monotonic() < deadline:
        alive(process)
        try:
            data = ready.read_bytes()
        except FileNotFoundError:
            pass
        else:
            require(data == token.encode(), "wrong editor readiness")
            return
        time.sleep(.1)
    raise TimeoutError("editor readiness")


def capture(root, process, token, info, check):
    pair = scope(info)
    alive(process)
    check(info)
    (root / PAIR).parent.mkdir(exist_ok=True)
    with (root / PAIR).open("x", encoding="ascii") as file:
        file.write(pair)
    port = root / "Live/port1335.txt"
    with port.with_suffix(".part").open("x", encoding="ascii") as file:
        file.write(f"{token}:{info['port']}")
    port.with_suffix(".part").rename(port)
    deadline = time.monotonic() + budget()
    while process.poll() is None:
        check(info)
        if time.monotonic() >= deadline:
            raise TimeoutError("live editor capture")
        time.sleep(.1)
    require(process.poll() == 0 and (root / "Live/live-report.txt").is_file(), "live editor failed")
    check(info)


def run(root, sender, editor, approval):
    token = staged(root, approval or "")
    import pairbase
    proof = dict(token=token, sender=smoke.digest(sender), editor=smoke.digest(editor))
    with (root / "Live/approval.txt").open("x", encoding="ascii") as file:
        file.write(token)
    with launch(root, editor, token) as process:
        wait_ready(root, process, token)
        with pairbase.start(root / "sender", sender, frames=90000, check_peer=lambda: alive(process)) as info:
            capture(root, process, token, info, pairbase.check)
    proof["files"] = evidence(root, info)
    with launch(root, editor, token, "-Cold1335") as process:
        require(process.wait(timeout=budget()) == 0, "cold editor failed")
    proof["cold"] = smoke.digest(root / "Live/cold.txt")
    smoke.publish(root / "proof.json", proof)
    verify(root, sender, editor)


if __name__ == "__main__":
    cli = argparse.ArgumentParser(description=__doc__)
    cli.add_argument("action", choices=("stage", "run", "verify"))
    cli.add_argument("root", type=Path)
    cli.add_argument("--sender", type=Path)
    cli.add_argument("--editor", type=Path)
    cli.add_argument("--approve-remove-ramp")
    args = cli.parse_args()
    if args.action == "stage":
        print(stage(args.root))
    else:
        require(args.sender.is_absolute() and args.editor.is_absolute(), "absolute binaries required")
        if args.action == "run":
            run(args.root, args.sender, args.editor, args.approve_remove_ramp)
        else:
            verify(args.root, args.sender, args.editor)
        print("Paired Unreal reports verified")
