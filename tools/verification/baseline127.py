# SPDX-License-Identifier: GPL-2.0-or-later
"""Verify the frozen local Windows binaries and create disposable 1.2.6 projects."""
import argparse
import hashlib
import json
from pathlib import Path
import stat
import subprocess
import tempfile

ROOT = Path(__file__).resolve().parents[2]
PIN = Path(__file__).with_suffix(".json")
PROJECTS = {"room": "examples/artist126/room", "volumes": "examples/vg124"}


def digest(path):
    return hashlib.sha256(path.read_bytes()).hexdigest()


def plain(path):
    info = path.lstat()
    if (stat.S_ISLNK(info.st_mode) or
            getattr(info, "st_file_attributes", 0) & stat.FILE_ATTRIBUTE_REPARSE_POINT):
        raise ValueError(f"Linked path: {path}")
    return info


def plain_path(path):
    # Resolving first would hide a junction. Inspect each component from the root.
    path = path.absolute()
    for parent in reversed(path.parents):
        plain(parent)
    return plain(path)


def git(*args):
    return subprocess.check_output(["git", *args], cwd=ROOT)


def check_inputs(dist, pin):
    tree = git("rev-parse", pin["commit"] + "^{tree}").decode().strip()
    if tree != pin["tree"] or git("show", tree + ":VERSION").strip() != b"1.2.6":
        raise ValueError("Unexpected source tree or version")
    if pin["version"] != "1.2.6" or set(pin["executables"]) != {"Blendity.exe", "Blendity-full.exe"}:
        raise ValueError("Incomplete distribution pin")
    inventory = set()
    for project, root in PROJECTS.items():
        names = git("ls-tree", "-r", "--name-only", tree + ":" + root).decode().splitlines()
        for name in names:
            if project == "room" or name.endswith(".scene"):
                inventory.add(project + "/" + name)
    if inventory != set(pin["files"]):
        raise ValueError("Fixture inventory mismatch")
    for name, expected in pin["executables"].items():
        path = dist / name
        info = plain_path(path)
        if not stat.S_ISREG(info.st_mode) or info.st_nlink != 1:
            raise ValueError(f"Non-regular or shared executable: {path}")
        if digest(path) != expected:
            raise ValueError(f"Executable changed: {path}")


def verify_copy(folder, files):
    plain_path(folder)
    for name, expected in files.items():
        path = folder / name
        info = plain_path(path)
        if not stat.S_ISREG(info.st_mode) or info.st_nlink != 1 or digest(path) != expected:
            raise ValueError(f"Changed or shared file: {path}")


def freeze(dist, scratch):
    pin = json.loads(PIN.read_text())
    check_inputs(dist, pin)
    plain_path(scratch.absolute().parent)
    try:
        plain(scratch)
    except FileNotFoundError:
        scratch.mkdir()
    plain_path(scratch)
    folder = Path(tempfile.mkdtemp(prefix="baseline127-", dir=scratch))
    (folder / "trash").mkdir()
    # Read canonical Git blobs so checkout line endings and working edits cannot leak in.
    for name in pin["files"]:
        project, relative = name.split("/", 1)
        source = PROJECTS[project] + "/" + relative
        data = git("cat-file", "blob", pin["tree"] + ":" + source)
        path = folder / name
        path.parent.mkdir(parents=True, exist_ok=True)
        with path.open("xb") as output:
            output.write(data)
    verify_copy(folder, pin["files"])
    with (folder / "baseline.json").open("x", encoding="utf-8") as output:
        json.dump(pin, output, indent=2)
    return folder


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("dist", type=Path)
    args = parser.parse_args()
    print(freeze(args.dist, ROOT / "build"))
