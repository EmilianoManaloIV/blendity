# SPDX-License-Identifier: GPL-2.0-or-later
"""Single-use, local Godot paired room trial. Only run starts processes."""
import argparse
from datetime import datetime
import hashlib
import json
import os
from pathlib import Path
import re
import secrets
import shutil
import subprocess
import sys

HERE = Path(__file__).resolve().parent
BRIDGE = HERE.parents[4] / "bridges/godot"
ADDON = Path("addons/blendity_livelink")
OWNERS = "10 11 12 20 21 22 23 30 40 41".split()
REQUIRED = (
    "protected removal pauses", "stage reverse test through explicit native removal",
    "protected Restore replay", "protected Unlink replay",
    "reopen reconciles interrupted rename and restarts retention",
    "explicit retirement preserves edited bytes",
    "a shared native material's texture is excluded from private Recovery",
    "newer source Undo restores exact bytes and owner",
    "separate confirmation sends one exact current reverse request",
    "undo and keep source revoke the exact outstanding event",
    "reconnect preserves Unlink without reverse traffic",
    "reverse response settles into fresh complete ready",
)


def require(ok, reason):
    if not ok:
        raise ValueError(reason)


def read(path):
    return json.loads(path.read_text(encoding="utf8"))


def digest(path):
    with path.open("rb") as stream:
        return hashlib.file_digest(stream, "sha256").hexdigest()


def prepare(root):
    require(root.is_absolute() and root.parent.is_dir() and root.name not in ("", ".", ".."),
            "use a new absolute trial directory")
    for parent in (root.parent.resolve(), *root.parent.resolve().parents):
        require(parent.name.lower() != "assets" and not any((parent / p).exists() for p in
                (".git", "project.godot", "Assets", "ProjectSettings", "Blendity.project", "Blendity.settings"))
                and not any(next(parent.glob(pattern), None) for pattern in ("*.scene", "*.uproject", "*.blend")),
                "project ancestor")
    root.mkdir()


def stage(root, kind, token):
    require(kind in ("local", "live") and re.fullmatch("[0-9a-f]{32}", token), "bad trial")
    project = root / kind
    project.mkdir()
    (project / "profile").mkdir()
    shutil.copytree(BRIDGE / ADDON, project / ADDON)
    shutil.copyfile(HERE / f"{kind}.gd", project / "probe.gd")
    if kind == "local":
        for script in ("scene126_test.gd", "project_catalog_test.gd"):
            shutil.copyfile(BRIDGE / script, project / script)
    else:
        (project / "trial.tscn").write_text('[gd_scene format=3]\n\n[node name="Trial" type="Node3D"]\n')
    name = "Local" if kind == "local" else "Room"
    (project / "project.godot").write_text(
        f'config_version=5\n[application]\nconfig/name="{name}{token}"\n', encoding="utf8")
    return project


def check_room(info, report):
    scope = {key: info[key] for key in ("project", "branch", "scene")}
    require(info["mode"] == "protect" and info["pair126"] == "/".join(scope.values()) == report["scope"]
            and info["run"] == report["run"], "wrong room")
    sync, inv, ready = (report[k] for k in ("sync", "inventory", "ready"))
    binding = dict(scope, peer=sync["peer"], session=sync["session"])
    require(all(isinstance(v, str) and v for v in binding.values()) and binding["peer"].startswith("godot-")
            and sync == dict(binding, t="sync126", mode="protect"), "wrong sync")
    revision = report["revision"]
    require(re.fullmatch("[1-9][0-9]{0,19}", revision) and int(revision) < 2**64
            and report["owners"] == report["reopened"] == OWNERS
            and type(inv["catalog126"]) in (int, float)
            and inv == dict(binding, t="inventory126", mode="protect", objects=OWNERS,
                            revision=revision, catalog126=1, retention_days=7), "wrong inventory or reload")
    require(re.fullmatch("godot_[a-f0-9]{32}", ready["destination"]) and type(ready["v"]) is int
            and ready == dict(binding, t="catalog126", v=1, action="ready", revision=revision,
                              destination=ready["destination"]), "wrong ready")


def check_logs(root, info):
    logs = [(root / f"{kind}.log").read_text(encoding="utf8") for kind in ("local", "live")]
    for log in logs:
        require(not any(x in log for x in ("ERROR:", "FAIL ", "leaked", "still in use")), "Godot diagnostics")
    local, live = (log.splitlines() for log in logs)
    passed = [line[5:] for line in local if line.startswith("PASS ")]
    require(len(passed) >= 108 and set(REQUIRED) <= set(passed)
            and [line for line in local if line.startswith("1317 ")] ==
            [f"1317 {len(passed)} checks, 0 failures"], "incomplete local checks")
    reports = [json.loads(line[9:]) for line in live if line.startswith("ROOM1333 ")]
    require(len(reports) == 1, "missing or duplicate room capture")
    check_room(info, reports[0])


def evidence(root):
    files = ["local.log", "live.log", "sender/connect.json", "sender/receipt.json",
             "local/project_catalog_test.gd", "local/scene126_test.gd", "live/trial.tscn"]
    for kind in ("local", "live"):
        files.extend([f"{kind}/project.godot", f"{kind}/probe.gd"])
        files.extend(path.relative_to(root).as_posix() for path in (root / kind / ADDON).rglob("*.gd"))
    return {file: digest(root / file) for file in sorted(files)}


def verify(root, sender):
    sys.path.insert(0, str(HERE.parent / "sender"))
    import pairbase

    info = read(root / "sender/connect.json")
    receipt = read(root / "receipt.json")
    require(receipt["sender"] == digest(sender) and receipt["files"] == evidence(root)
            and receipt["run"] == info["run"], "changed capture")
    checked = pairbase.verify(root / "sender", sender)
    require(all(checked.get(key) == value for key, value in info.items()), "wrong sender receipt")
    check_logs(root, info)


def launch(project, godot, extra):
    deadline = datetime.fromisoformat(os.environ["ROOM126_SLOT_END"])
    remaining = deadline.timestamp() - datetime.now().timestamp()
    require(remaining > 30 and deadline.tzinfo, "slot expired")
    env = dict(os.environ)
    for key in ("PAIR_LOCAL", "PAIR_CONNECT"):
        env.pop(key, None)
    for key in ("APPDATA", "LOCALAPPDATA", "XDG_DATA_HOME", "XDG_CONFIG_HOME", "XDG_CACHE_HOME", "HOME"):
        env[key] = str(project / "profile")
    with (project.parent / f"{project.name}.log").open("xb") as log:
        subprocess.run([godot, "--headless", "--path", project, "--script", "res://probe.gd"],
                       env=dict(env, **extra), cwd=project, stdout=log, stderr=subprocess.STDOUT,
                       check=True, timeout=min(180, remaining - 20))


def run(root, sender, godot, authorize):
    require(authorize is True, "authorize local fixture removal, confirmation and expiry")
    require(all(p.is_absolute() and p.is_file() for p in (sender, godot)), "absolute binaries required")
    sys.path.insert(0, str(HERE.parent / "sender"))
    import pairbase

    require(not any((godot.parent / name).exists() for name in ("_sc_", "._sc_")), "portable Godot")
    prepare(root)
    token = secrets.token_hex(16)
    launch(stage(root, "local", token), godot, {"PAIR_LOCAL": token})
    with pairbase.start(root / "sender", sender, frames=30000) as info:
        require(info["mode"] == "protect", "wrong mode")
        launch(stage(root, "live", info["run"]), godot, {"PAIR_CONNECT": json.dumps(info)})
        pairbase.check(info)
    check_logs(root, info)
    receipt = dict(files=evidence(root), run=info["run"], sender=digest(sender), godot=digest(godot))
    with (root / "receipt.json").open("x", encoding="utf8") as file:
        json.dump(receipt, file, indent=2)
    verify(root, sender)


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("action", choices=("run", "verify"))
    parser.add_argument("root", type=Path)
    parser.add_argument("--godot", type=Path)
    parser.add_argument("--sender", type=Path, required=True)
    parser.add_argument("--authorize-local-fixture-actions", action="store_true")
    args = parser.parse_args()
    if args.action == "verify":
        verify(args.root, args.sender)
    else:
        if not args.sender or not args.godot:
            parser.error("run requires --sender and --godot")
        run(args.root, args.sender, args.godot, args.authorize_local_fixture_actions)
    print("1333 receiver checks passed")
