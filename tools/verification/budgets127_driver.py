# SPDX-License-Identifier: GPL-2.0-or-later
"""Capture one reserved series of paired C5 room trials. See task 1531."""
import argparse
import hashlib
import json
import os
from pathlib import Path
import subprocess
import sys
import time
import uuid

import budgets127 as budgets
import native127
import room127
from budgets127 import require

TOOLS = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(TOOLS))
from ll125.metrics.capture import Capture
import soak_122

PROPOSED = dict(startup_ms=15000, idle_bytes=2**31, update_ms=2000,
                transfer_bytes=16 << 20, cache_growth_bytes=64 << 20,
                meshes=10, materials=3, textures=3)


def save(path, data):
    with path.open("x", encoding="utf-8") as output:
        json.dump(data, output, indent=2, allow_nan=False)


def digest(path):
    return hashlib.sha256(path.read_bytes()).hexdigest()


# Use the stock user-action preferences, never an instrumented sender binary.
ACTIONS = ("livelink identity enable", "livelink start 0", "select Wall 1", "edit vertex", "vsel 0")


def sender_preferences(path):
    bindings = []
    with path.open("x", encoding="utf-8") as output:
        output.write("update_check=0\nkeymap_preset=Blender\n")
        for index, command in enumerate(ACTIONS, 1):
            output.write(f"useraction=user.{index}|Room {index}|{command}\n")
            bindings.append(f"user.{index}=Ctrl+Alt+Shift+F{index}")
        output.write("keymap=" + ";".join(bindings) + "\n")


def move_keys(target):
    """Adapter sends these to the focused scratch Scene view, one frame per key."""
    require(target in (-1.49, -1.50), "unexpected wall target")
    distance = "0.01" if target == -1.49 else "-0.01"
    return ("G", "X", *distance, "Enter")


def environment(root):
    env = {k: v for k, v in os.environ.items()
           if not k.upper().startswith(("BLENDITY_", "ROOM126_", "ROOM127_"))}
    for key in ("PREFS_DIR", "CACHE_DIR", "AI_DIR", "TRASH", "BRIDGES_DIR"):
        folder = root / key.lower()
        folder.mkdir()
        env["BLENDITY_" + key] = str(folder)
    sender_preferences(root / "prefs_dir/prefs.txt")
    profile = root / "profile"
    profile.mkdir()
    roaming = profile / "AppData/Roaming"
    local = profile / "AppData/Local"
    roaming.mkdir(parents=True)
    local.mkdir()
    env.update(USERPROFILE=str(profile), HOME=str(profile),
               APPDATA=str(roaming), LOCALAPPDATA=str(local))
    temp = root / "temp"
    temp.mkdir()
    env.update(BLENDITY_PROJECT=str(root / "project"), BLENDITY_LIVELINK_AUTOSTART="0",
               TEMP=str(temp), TMP=str(temp), TMPDIR=str(temp))
    return env


def preflight(adapter):
    # Only the joined Q4 supervisor can authorize interactive work. An environment
    # assertion, a caller-provided module or the old adapter cannot substitute.
    import native127_adapter
    expected = Path(__file__).resolve().with_name("native127_adapter.py")
    require(adapter is native127_adapter and Path(adapter.__file__).resolve() == expected,
            "expected joined native127_adapter")
    check = getattr(adapter, "preflight", None)
    require(callable(check) and check() is not False, "isolated Windows session required")


def recovery(session, cache, inventory):
    engine = session.engine
    require(engine in native127.ROOMS, "unknown recovery store")
    if engine == "godot":
        # observe.gd checks user:// at startup. settled_assets rejects foreign data.
        # Do not include Godot's project marker in the catalog byte count.
        require(session.receiver.cache == cache and session.receiver.loaded, "unverified Godot cache")
        files = [p for p in cache.rglob("*") if p.is_file() and p.name != ".gdignore"]
        require(files and all("Blendity126" in p.relative_to(cache).parts for p in files),
                "missing or contaminated Godot catalog")
        size = sum(p.stat().st_size for p in files)
        require(size > 0, "empty Godot catalog")
        return dict(cache_root=str(cache), disk_cache_bytes=size, catalog_files=len(files))

    evidence = session.recovery_observation()
    require(Path(evidence["cache_root"]) == cache and cache.resolve(strict=True) == cache,
            "wrong receiver recovery root")
    if engine == "blender":
        # The collection index is embedded. Its length comes only from the verified receiver.
        budgets.embedded_bytes(evidence)
    else:
        size = budgets.counter(evidence, "disk_cache_bytes")
        require(size == inventory["cache_bytes"], "receiver and disk sizes disagree")
        if engine == "unity":
            # A1 verifies destinations even when no recovery bundle has been written yet.
            require(evidence["bundle_paths"] and (size or evidence["bundles"] == 0),
                    "missing Unity recovery destinations")
        else:
            require(size > 0, "missing recovery store")
    return evidence


def snapshot(session, cache):
    counts = {}
    assets = session.settled_assets()
    for key, ids in assets.items():
        require(isinstance(ids, list) and ids and all(budgets.label(i) for i in ids),
                f"missing {key} identities")
        counts[key] = len(set(ids))
    require(set(counts) == set(budgets.ASSETS), "incomplete receiver inventory")
    if session.engine == "blender":
        evidence = recovery(session, cache, None)
        return dict(counts, identities=assets, recovery=evidence, cache_metric=budgets.BLENDER_METRIC,
                    cache_bytes=evidence["embedded"]["index_utf8_bytes"])
    result = budgets.inventory(cache, **counts)
    evidence = recovery(session, cache, result)
    return dict(result, identities=assets, recovery=evidence, cache_metric=budgets.DISK_METRIC,
                cache_bytes=evidence["disk_cache_bytes"])


def edits(session, run_id):
    updates = []
    previous_frame = -1
    for index in range(10):
        token = f"{run_id}-{index + 1}"
        target = -1.49 if index % 2 == 0 else -1.50
        start = time.monotonic_ns()
        event = session.set_vertex(token, 10, 0, 0, target)
        require(event["wire_complete"] is True, "partial wire evidence")
        require(event["token"] == token and event["verified"] is True
                and event.get("synthetic", False) is False, "unverified presentation")
        frame = budgets.counter(event, "frame")
        require(frame > previous_frame and abs(event["visible_x"] - target) <= 1e-5,
                "stale frame or wrong vertex")
        previous_frame = frame
        require(start <= event["input_ns"] < event["visible_ns"] <= time.monotonic_ns(),
                "observation outside edit")
        chunks = event["chunks"]
        require(isinstance(chunks, list) and chunks, "no wire evidence")
        capture = Capture("wall-1", {budgets.label(chunk["stream"]) for chunk in chunks})
        capture.mark("input", event["input_ns"])
        for chunk in chunks:
            capture.sent(chunk["stream"], chunk["bytes"])
        capture.mark("visible", event["visible_ns"])
        updates.append(dict(capture.data, evidence=event))
    return updates


def observe(row, session, child, cache):
    ready = session.ready(child.pid)
    require(row["launch_ns"] < ready <= time.monotonic_ns(), "invalid interactive timestamp")
    delay = ready + 10**10 - time.monotonic_ns()
    if delay > 0:
        time.sleep(delay / 1e9)
    idle = time.monotonic_ns()
    rss, _ = soak_122.memory(child)
    require(rss and idle - ready <= 11 * 10**9, "missed idle sample")
    row.update(ready_ns=ready, idle_ns=idle, idle_bytes=rss)
    session.pair()
    row["before"] = snapshot(session, cache)
    row["updates"] = edits(session, row["run_id"])
    row["after"] = snapshot(session, cache)
    require(child.poll() is None, "editor exited during trial")
    if session.engine == "blender":
        save(cache.parent / "embedded-recovery.json", dict(
            run_id=row["run_id"], before=row["before"]["recovery"], after=row["after"]["recovery"]))
    budgets.trial(row)


def shutdown(session, child, original):
    failures = []
    try:
        if child.poll() is None:
            session.close_editor(child.pid)
    except BaseException as error:
        failures.append(error)
    try:
        require(child.wait(timeout=30) == 0, "editor did not close cleanly")
    except BaseException as error:
        failures.append(error)
    if not failures:
        return
    problem = original if original is not None else failures[0]
    for error in failures:
        message = f"Scratch editor PID {child.pid}: {error!r}"
        if isinstance(error, subprocess.TimeoutExpired):
            message += " still running, supervised recovery required"
        if hasattr(problem, "add_note"):
            problem.add_note(message)
        else:
            print(message, file=sys.stderr)
    if original is None:
        raise problem


def launch(root, plan, side, pair, editor, adapter, runtime):
    preflight(adapter)
    root.mkdir()
    project = root / "project"
    room127.prepare(project)
    # hub_recovery::project_root recognizes a legacy project by this directory.
    (project / "Assets/Scenes").mkdir(exist_ok=True)
    cache = root / "recovery"
    cache.mkdir()
    env = environment(root)
    scene = project / "room.scene"
    context = plan["context"]
    build = plan["builds"][side]
    run_id = uuid.uuid4().hex
    argv = [editor, "--project", project, "--scene", scene]
    if editor.name == "Blendity.exe":
        argv.append("--no-libs")  # sample the editor, not a launcher waiting for Full
    with adapter.session(root, side, runtime, run_id, env.copy()) as session:
        require(session.context() == context and session.synthetic is False, "unmatched native context")
        require(editor.name == context["executable"] and digest(editor) == build["editor_sha256"],
                "editor differs from plan")
        room127.verify(project)
        require(digest(scene) == budgets.ROOM and not any(cache.iterdir()), "changed room or warm cache")
        row = dict(side=side, pair=pair, run_id=run_id, context=context, build=build,
                   agreement=plan["agreement"])
        prefs = (root / "prefs_dir/prefs.txt").read_text(encoding="utf8").splitlines()
        require([v for v in prefs if v.startswith("update_check=")] == ["update_check=0"],
                "sender update checks must be disabled")
        with (root / "editor.log").open("xb") as log:
            row["launch_ns"] = time.monotonic_ns()
            child = subprocess.Popen(argv, env=env, cwd=project, stdout=log, stderr=subprocess.STDOUT)
            try:
                session.bind_sender(child, editor, build["editor_sha256"])
                observe(row, session, child, cache)
                require(session.bridge_sha256() == build["bridge_sha256"], "loaded bridge drift")
            except BaseException as error:
                shutdown(session, child, error)
                raise
            else:
                shutdown(session, child, None)
    save(root / "trial.json", row)
    return row


def collect(plan, editors, adapter, runtime, root, slot):
    budgets.check_plan(plan, budgets.SIDES)
    require(plan["limits"] == PROPOSED, "limits differ from Hub agreement")
    budgets.label(slot)
    preflight(adapter)
    root = native127.new_root(root)
    save(root / "plan.json", plan)
    save(root / "reservation.json", dict(slot=slot, runtime=runtime))
    runs = []
    for pair in range(1, 6):
        order = budgets.SIDES if pair % 2 else reversed(budgets.SIDES)
        for side in order:
            runs.append(launch(root / f"{pair}-{side}", plan, side, pair, editors[side], adapter, runtime))
    result = budgets.report(plan, runs)
    save(root / "runs.json", runs)
    save(root / "report.json", result)
    return int(bool(result["violations"]))


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("plan", type=Path)
    parser.add_argument("scratch", type=Path)
    parser.add_argument("baseline", type=Path)
    parser.add_argument("candidate", type=Path)
    parser.add_argument("--adapter", required=True, choices=["native127_adapter"])
    parser.add_argument("--hub-slot", required=True)
    args = parser.parse_args()
    import native127_adapter
    preflight(native127_adapter)
    plan = budgets.read(args.plan)
    engine, version = plan["context"]["engine"].split(" ", 1)
    runtime = native127.select(native127.discover(), engine, version)
    editors = dict(baseline=args.baseline.resolve(), candidate=args.candidate.resolve())
    return collect(plan, editors, native127_adapter, runtime, args.scratch, args.hub_slot)


if __name__ == "__main__":
    sys.exit(main())
