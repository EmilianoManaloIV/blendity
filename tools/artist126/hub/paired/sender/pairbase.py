# SPDX-License-Identifier: GPL-2.0-or-later
"""One protected sender for a disposable native receiver trial. No socket commands."""

from contextlib import contextmanager
from datetime import datetime, timezone
import hashlib
import json
import os
from pathlib import Path
import re
import subprocess
import sys
from threading import Timer
import time
import uuid

FIXTURE = Path(__file__).resolve().parents[3] / "room/a126_room_fixture.py"
_ACTIVE = {}


def _digest(path):
    with path.open("rb") as stream:
        return hashlib.file_digest(stream, "sha256").hexdigest()


def _publish(path, data):
    temp = path.with_suffix(".part")
    with temp.open("x", encoding="utf-8") as stream:
        json.dump(data, stream, indent=2)
    temp.rename(path)


def _remaining():
    end = datetime.fromisoformat(os.environ.get("ROOM126_SLOT_END", ""))
    if end.tzinfo is None:
        raise ValueError("ROOM126_SLOT_END needs a UTC offset")
    seconds = (end - datetime.now(timezone.utc)).total_seconds()
    if seconds <= 5:
        raise TimeoutError("sender slot exhausted")
    return seconds - 5


def _prepare(root):
    for parent in root.parents:
        if (any((parent / name).exists() for name in
                (".git", "project.godot", "ProjectSettings", "Assets", "Blendity.project", "Blendity.settings"))
                or any(parent.glob("*.uproject")) or any(parent.glob("*.blend"))
                or any(parent.glob("*.scene"))):
            raise ValueError(f"choose scratch space outside projects: {parent}")
    root.mkdir()
    project = root / "project"
    for action in ("prepare", "verify"):
        subprocess.run([sys.executable, "-B", FIXTURE, action, project], check=True, timeout=30)
    env = {k: v for k, v in os.environ.items() if not k.upper().startswith("BLENDITY_")}
    for folder, key in (("prefs", "PREFS_DIR"), ("cache", "CACHE_DIR"), ("trash", "TRASH")):
        (root / folder).mkdir()
        env["BLENDITY_" + key] = str(root / folder)
    env.update(BLENDITY_PROJECT=str(project), BLENDITY_LIVELINK_AUTOSTART="0")
    return project, env


def _scope(root):
    lines = re.findall(rb"^PAIR126 ([^\r\n]*)\r?\n", (root / "sender.log").read_bytes(), re.M)
    if not lines:
        return None
    if len(lines) != 1 or not re.fullmatch(rb"[a-f0-9]{32}(/[a-f0-9]{32}){2}", lines[0]):
        raise ValueError("invalid or ambiguous pairing output")
    code = lines[0].decode("ascii")
    project, branch, scene = code.split("/")
    source = root / "project"
    marker = source / "room.scene.ll125/identity"
    if marker.read_bytes() != scene.encode("ascii"):
        raise ValueError("pairing differs from saved identity")
    ledger, = (root / "prefs/ll126-revisions").glob("*/Blendity.local.settings")
    rows = ledger.read_text(encoding="utf-8").splitlines()
    if (len(rows) != 6 or rows[0] != "revision126" or Path(rows[1]) != source
            or rows[2] != project or not re.fullmatch("[1-9][0-9]*", rows[3])
            or rows[4] != "standalone " + branch or not re.fullmatch("end [0-9]+", rows[5])):
        raise ValueError("pairing differs from standalone revisions")
    return dict(pair126=code, project=project, branch=branch, scene=scene)


def _port(root, process):
    record = json.loads((root / "prefs/livelink.json").read_bytes())
    port = record["port"]
    if (record["app"] != "Blendity" or record["protocol"] != "blendity-livelink/1"
            or record["scene"] != "room" or type(record["pid"]) is not int
            or record["pid"] != process.pid or type(port) is not int or not 0 < port <= 65535):
        raise ValueError("wrong sender discovery")
    return port


def check(info):
    """Reject stale handles, changed discovery and a sender lost before capture."""
    _remaining()
    current = _ACTIVE.get(info["run"])
    if current is None:
        raise RuntimeError("inactive sender")
    root, process, original = current
    if (info != original or process.poll() is not None or _port(root, process) != original["port"]
            or _scope(root) != {key: original[key] for key in ("pair126", "project", "branch", "scene")}):
        raise RuntimeError("sender changed or exited before capture")


@contextmanager
def start(root, exe, frames=30000, *, check_peer=None):
    """Enter after explicit native pairing. Exit after a bounded clean shutdown."""
    _remaining()
    root, exe = Path(root), Path(exe)
    if not exe.is_absolute() or not exe.is_file() or type(frames) is not int or not 1 <= frames <= 1000000:
        raise ValueError("absolute executable and 1–1000000 frames required")
    root = root.parent.resolve(strict=True) / root.name
    project, env = _prepare(root)
    inputs = [exe, FIXTURE, *(p for p in project.rglob("*") if p.is_file())]
    hashes = {str(p): _digest(p) for p in inputs}
    args = [exe, "--headless-screenshot", root / "sender.png", "--size", "420x300", "--frames", str(frames)]
    for cmd in ("open " + (project / "room.scene").as_posix(), "blockout wait",
                "livelink identity enable", "livelink start 0", "livelink pair enable"):
        args.extend(["--cmd", cmd])
    run = uuid.uuid4().hex
    with (root / "sender.log").open("xb") as log:
        budget = _remaining()
        if check_peer is not None:
            check_peer()
        process = subprocess.Popen(args, cwd=project, env=env, stdout=log, stderr=subprocess.STDOUT)
        watchdog = Timer(budget, process.kill)
        try:
            watchdog.start()
            deadline = time.monotonic() + min(180, budget)
            while process.poll() is None and time.monotonic() < deadline:
                if check_peer is not None:
                    check_peer()
                scope = _scope(root)
                if scope:
                    break
                time.sleep(.1)
            else:
                raise RuntimeError(f"no live PAIR126 response, inspect {log.name}")
            info = dict(v=1, run=run, sender=process.pid, port=_port(root, process), mode="protect", **scope)
            _ACTIVE[run] = root, process, info.copy()
            check(info)
            _publish(root / "connect.json", info)
            yield info
            check(info)
            if process.wait(timeout=min(300, _remaining())) != 0:
                raise RuntimeError("sender failed")
            if _scope(root) != scope or any(_digest(p) != hashes[str(p)] for p in inputs):
                raise RuntimeError("sender inputs or identity changed")
            if json.loads((root / "connect.json").read_bytes()) != _ACTIVE[run][2]:
                raise RuntimeError("connection record changed during capture")
            _remaining()
            _publish(root / "receipt.json", dict(info, exit=0, frames=frames, hashes=hashes))
        finally:
            _ACTIVE.pop(run, None)
            watchdog.cancel()
            if process.poll() is None:
                process.kill()
            process.wait(timeout=5)


def verify(root, exe):
    """Recheck retained local evidence. Never open a path supplied by a receipt."""
    root, exe = Path(root).resolve(strict=True), Path(exe)
    info = json.loads((root / "connect.json").read_bytes())
    receipt = json.loads((root / "receipt.json").read_bytes())
    scope = _scope(root)
    if (not scope or info.get("v") != 1 or info.get("mode") != "protect"
            or not re.fullmatch("[a-f0-9]{32}", info["run"])
            or type(info["port"]) is not int or not 0 < info["port"] <= 65535
            or type(info["sender"]) is not int or info["sender"] <= 0
            or any(info.get(key) != value for key, value in scope.items())
            or any(receipt.get(key) != value for key, value in info.items())
            or type(receipt["exit"]) is not int or receipt["exit"] != 0
            or type(receipt["frames"]) is not int or not 1 <= receipt["frames"] <= 1000000):
        raise ValueError("sender receipt mismatch")
    project = root / "project"
    subprocess.run([sys.executable, "-B", FIXTURE, "verify", project], check=True, timeout=30)
    hashes = receipt["hashes"]
    # The verified fixture manifest enumerates the original materials and maps.
    # The editor can add other files, including its new persistent identity.
    manifest = json.loads((project / "room.json").read_bytes())
    names = ["room.scene", "room.json", *manifest["images"]]
    names.extend(m["path"] for m in manifest["materials"].values())
    inputs = [exe, FIXTURE, *(project / name for name in names)]
    if hashes != {str(p): _digest(p) for p in inputs}:
        raise ValueError("sender hash mismatch")
    return receipt
