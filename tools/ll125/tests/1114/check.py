# SPDX-License-Identifier: GPL-2.0-or-later
"""Check the packaged Godot dependency closure. Optionally prepare a fresh game."""
import argparse
import io
from pathlib import Path, PurePosixPath
import re
import runpy
import sys
import zipfile

HERE = Path(__file__).resolve().parent
ROOT = HERE.parents[3]
ADDON = "addons/blendity_livelink/"
GAME = ("project.godot", "game.gd", "game.tscn", "hall.tres", "export_presets.cfg")


def dependencies(files):
    pending = ["game.gd"]
    seen = set()
    while pending:
        name = pending.pop()
        if name in seen:
            continue
        seen.add(name)
        source = files[name].decode("utf-8")
        for path in re.findall(r'preload\("([^"]+)"\)', source):
            pending.append(path[6:] if path.startswith("res://") else
                           str(PurePosixPath(name).parent / path))
    return seen


def main():
    args = argparse.ArgumentParser(description=__doc__)
    args.add_argument("--prepare", type=Path, help="new scratch project directory")
    dest = args.parse_args().prepare
    sys.path.insert(0, str(ROOT / "tools"))
    try:
        package = runpy.run_path(str(ROOT / "tools/package_bridges.py"))
    finally:
        sys.path.pop(0)
    entries = [(ADDON + rel, Path(full).read_bytes()) for full, rel in
               package["files_under"](ROOT / "bridges/godot" / ADDON)]
    data = io.BytesIO()
    package["write_zip"](data, entries)
    with zipfile.ZipFile(data) as archive:
        files = {name: archive.read(name) for name in archive.namelist()}
    files.update({name: (HERE / name).read_bytes() for name in GAME})
    closure = dependencies(files)
    companions = {path + ".uid" for path in closure if path.startswith(ADDON)}
    if len({files[path].strip() for path in companions}) != len(companions):
        raise ValueError("duplicate volume UID")
    for name in ("binding", "local_effect", "runtime", "channel", "depth"):
        path = ADDON + "volumes/" + name + ".gd"
        if path not in closure:
            raise ValueError("unreachable script " + path)
        saved = files.pop(path)
        try:
            dependencies(files)
        except KeyError as error:
            if error.args != (path,):
                raise
        else:
            raise ValueError("did not detect missing " + path)
        files[path] = saved
    if dependencies(files) != closure:
        raise ValueError("restored closure differs")
    print("1114 package closure OK, five missing scripts rejected and restored")
    if dest:
        dest.mkdir()
        for name in sorted(closure.union(GAME, companions)):
            path = dest / name
            path.parent.mkdir(exist_ok=True, parents=True)
            path.write_bytes(files[name])


if __name__ == "__main__":
    main()
