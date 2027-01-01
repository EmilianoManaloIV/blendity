# SPDX-License-Identifier: GPL-2.0-or-later
"""Hub-only interactive smoke check of a fresh Q7 deployment on Windows."""
import argparse
import ctypes
from ctypes import wintypes as win
import json
import os
from pathlib import Path
import subprocess
import sys
import time

import deploy127_windows as delivery
import room127

sys.path.insert(0, str(Path(__file__).resolve().parents[1]))
from artist126.installer.rehearse import DESCRIPTORS, checked_root, entry_mode, verify_bridge_versions
sys.path.pop(0)


def windows(pid):
    """Read visible top-level windows belonging only to our child."""
    user = ctypes.windll.user32
    found = {}
    callback = ctypes.WINFUNCTYPE(win.BOOL, win.HWND, win.LPARAM)

    @callback
    def inspect(handle, _):
        owner = win.DWORD()
        hwnd = win.HWND(handle)
        user.GetWindowThreadProcessId(hwnd, ctypes.byref(owner))
        if owner.value == pid and user.IsWindowVisible(hwnd):
            title = ctypes.create_unicode_buffer(512)
            user.GetWindowTextW(hwnd, title, len(title))
            found[handle] = title.value
        return True

    if not user.EnumWindows(inspect, 0):
        raise ctypes.WinError()
    return found


def launch(command, folder, env, expected):
    # --startup-check bypasses the interactive resolver. Observe the real window.
    with (folder / "launch.log").open("xb") as log:
        child = subprocess.Popen(command, cwd=folder, env=env, stdout=log, stderr=subprocess.STDOUT)
        deadline = time.monotonic() + 90
        try:
            while child.poll() is None:
                visible = windows(child.pid)
                if expected in visible.values():
                    break
                if time.monotonic() >= deadline:
                    raise TimeoutError(f"PID {child.pid} expected {expected!r}, saw {visible}")
                time.sleep(0.2)
            else:
                raise RuntimeError(f"PID {child.pid} exited early ({child.returncode})")
        finally:
            if child.poll() is None:
                for handle in windows(child.pid):
                    if child.poll() is None:
                        ctypes.windll.user32.PostMessageW(win.HWND(handle), 0x0010, 0, 0)  # WM_CLOSE
                child.wait(timeout=60)
        if child.returncode:
            raise RuntimeError(f"PID {child.pid} exited with {child.returncode}")
        return child.pid


def exercise(target, folder, executable, direct, runs, expected_files):
    folder.mkdir()
    project = folder / "project"
    env = {k: v for k, v in os.environ.items() if not k.upper().startswith("BLENDITY_")}
    for name in ("prefs", "trash", "home", "temp", "local", "roaming"):
        (folder / name).mkdir()
    env.update(BLENDITY_PROJECT=str(project), BLENDITY_TRASH=str(folder / "trash"),
               BLENDITY_PREFS_DIR=str(folder / "prefs"), USERPROFILE=str(folder / "home"),
               HOME=str(folder / "home"), APPDATA=str(folder / "roaming"),
               LOCALAPPDATA=str(folder / "local"), TEMP=str(folder / "temp"), TMP=str(folder / "temp"))
    (folder / "prefs/prefs.txt").write_text("update_check=0\nlivelink_autostart=0\n", encoding="ascii")
    command = [str(target / executable)]
    if executable == "Blendity.exe":
        command.append("--no-libs")
    if direct:
        room127.prepare(project)
        (project / "Assets/Scenes").mkdir(exist_ok=True)
        command.extend(["--project", str(project), "--scene", str(project / "room.scene")])
        title = "Shared Room 1.2.7 - Blendity"
    else:
        project.mkdir()
        title = "Blendity Hub"
    # A previous process may have changed the next executable or its runtime files.
    delivery.verify(target, expected_files)
    run = dict(command=command, project=str(project), expected=title)
    runs.append(run)
    run["pid"] = launch(command, folder, env, title)
    if direct:
        room127.verify(project)
    elif any(project.iterdir()):
        raise ValueError(f"Hub wrote to the project before selection: {project}")


def receipt_for(target, recovery):
    if recovery.parent != target.parent or not recovery.name.startswith(".deploy127-"):
        raise ValueError("Expected Q7 sibling recovery directory")
    path = recovery / "receipt.json"
    entry_mode(path)
    data = json.loads(path.read_text(encoding="utf-8"))
    if data["target"] != str(target) or data["installed_id"] != target.stat().st_ino:
        raise ValueError("Stale or unrelated Q7 receipt")
    for key in ("before", "after", "preserved"):
        if not isinstance(data[key], dict):
            raise ValueError(f"Missing Q7 hash map: {key}")
    return data


def check(target, recovery, scratch):
    result = dict(target=str(target.absolute()), recovery=str(recovery.absolute()), scratch=str(scratch.absolute()),
                  launches=[], accepted=False, restored=False)
    try:
        target, recovery = checked_root(target), checked_root(recovery)
        receipt = receipt_for(target, recovery)
        scratch = checked_root(scratch.parent) / scratch.name
        if any(scratch.is_relative_to(tree) for tree in (target, recovery)):
            raise ValueError("Scratch must be outside deployment and recovery")
        scratch.mkdir()
    except Exception as error:
        result["input_error"] = str(error)
        return result

    try:
        delivery.verify(recovery / "previous", receipt["before"])
        delivery.verify(target, receipt["after"])
        for name, digest in receipt["preserved"].items():
            if receipt["before"].get(name) != digest or receipt["after"].get(name) != digest:
                raise ValueError(f"Changed preserved file: {name}")
        verify_bridge_versions(target, "1.2.7")
        result["bridges"] = {key: str(target / rel) for key, (rel, _) in DESCRIPTORS.items()}
        for edition, exe in (("Full", "Blendity-full.exe"), ("Lite", "Blendity.exe")):
            for mode in ("hub", "direct"):
                exercise(target, scratch / f"{edition}-{mode}", exe, mode == "direct",
                         result["launches"], receipt["after"])
        delivery.verify(target, receipt["after"])
        delivery.verify(recovery / "previous", receipt["before"])
        result.update(accepted=True, preserved=len(receipt["preserved"]))
    except (Exception, KeyboardInterrupt) as error:
        result["failure"] = repr(error)
        try:
            result["failed_tree"] = str(delivery.rollback(target, recovery))
            delivery.verify(target, receipt["before"])
            result["restored"] = True
        except (Exception, KeyboardInterrupt) as restore_error:
            result["restore_error"] = repr(restore_error)
    return result


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    for argument in ("target", "recovery", "scratch"):
        parser.add_argument(argument, type=Path)
    args = parser.parse_args()
    report = check(args.target, args.recovery, args.scratch)
    print(json.dumps(report, indent=2))
    sys.exit(0 if report["accepted"] else 1)
