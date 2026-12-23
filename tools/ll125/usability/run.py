"""Run the native joined workspace probe in isolated, serial child processes."""
import argparse
import json
import os
from pathlib import Path
import re
import struct
import subprocess
import sys
import zlib

from journeys import cases, digest, require, unique

TARGETS = ["godot", "unity", "identity", "reconnect", "diagnostics", "preflight", "decline",
           "compare", "zoom", "reset", "export"]
APPS = ["Blendity", "Unity", "Unreal", "Godot", "Blender"]


def parameters(case):
    theme, dpi, width, device = case.rsplit("-", 3)
    return theme.replace("-", " "), dpi, width, device


def inspect_run(folder, case):
    _, dpi, width, device = parameters(case)
    expected = int(width) * int(dpi) // 100, 6 * int(dpi)
    files = [folder / "events.tsv", folder / "views.json"]
    lines = files[0].read_text(encoding="utf-8").splitlines()
    require(lines and lines[-1].startswith("complete\t"), "unfinished trace")
    require(["case", *parameters(case)] in [line.split("\t") for line in lines], "wrong layout")
    targets = [line.split("\t")[1] for line in lines if line.startswith("target\t")]
    require(targets == TARGETS, "incomplete navigation")
    observations = [line for line in lines if line.startswith("observed\t")]
    require(observations == ["observed\tlivelink:client Unity 6000 (bridge 1.2.4)",
                             "observed\tlivelink:client Unity 6001 (bridge 1.2.5)"], "peer recovery")
    cube = lines[-2].split("\t")[-1]
    require(cube.isdecimal() and int(cube) > 0 and lines[-4:-1] ==
            [f"{stage}\t{cube}" for stage in ("undo", "redo", "offline")], "offline recovery")
    events = [line.split("\t") for line in lines if line[0].isdigit()]
    require(events and all(len(e) == 12 and int(e[0]) == i for i, e in enumerate(events, 1))
            and lines[-1] == f"complete\t{len(events)}", "inconsistent frames")
    require(len({e[-1] for e in events}) == 1 and int(events[0][-1]) > 0, "undo drift")
    actions = [e[1] for e in events]
    if device == "keyboard":
        require({"tab", "back", "escape", "focus"} <= set(actions)
                and actions[-6:] == ["escape", "release", "idle", "focus", "release", "idle"]
                and events[-4][9:11] == ["0", "0"] and int(events[-1][9]) > 0, "focus recovery")
    previous = 0
    for line in lines:
        if not line.startswith("target\t"):
            continue
        _, name, index, *bounds = line.split("\t")
        x, y, w, h = map(int, bounds)
        require(0 < int(index) <= len(events) and min(x, y) >= 0 and min(w, h) > 0
                and x + w <= expected[0] and y + h <= expected[1], f"clipped {name}")
        start = int(index)
        require(start > previous, "reused target frame")
        previous = start
        if device == "keyboard":
            require(actions[start:start+2] == ["enter", "release"], f"activation missed {name}")
            require(events[int(index)-1][7:11] == bounds, f"focus missed {name}")
        else:
            require(actions[start:start+3] == ["move", "down", "up"]
                    and all(x <= int(e[4]) < x+w and y <= int(e[5]) < y+h
                            for e in events[start:start+3]), f"click missed {name}")
    views = json.loads(files[1].read_text(encoding="utf-8"), object_pairs_hook=unique)
    require(isinstance(views, dict) and isinstance(views.get("views"), list)
            and all(isinstance(v, dict) for v in views["views"])
            and [(v.get("app"), v.get("status")) for v in views["views"]]
            == [(app, "Missing") for app in APPS], "unexpected capture status")
    files.append(folder / "diagnostics.txt")
    require(files[-1].read_text(encoding="utf-8").startswith("Live Link compatibility v1\n1. "),
            "no diagnostics")
    for shot in TARGETS + ["recovered"]:
        for suffix in (".png", "-gray.png"):
            path = folder / (shot + suffix)
            raw = path.read_bytes()
            header = raw[:24]
            require(raw.endswith(b"\x00\x00\x00\x00IEND\xaeB`\x82") and b"IDAT" in raw
                    and int.from_bytes(raw[29:33], "big") == zlib.crc32(raw[12:29]), f"incomplete {path}")
            require(header.startswith(b"\x89PNG\r\n\x1a\n") and len(header) == 24
                    and struct.unpack(">II", header[16:]) == expected, f"bad dimensions {path}")
            files.append(path)
    return {"frames": len(events), "sha256": {p.name: digest(p) for p in files}}


def environment(folder):
    env = os.environ.copy()
    for name in ("PROJECT", "PREFS_DIR", "TRASH", "CACHE_DIR", "AI_DIR"):
        path = folder / name.lower()
        path.mkdir()
        env["BLENDITY_" + name] = str(path)
    env.update(BLENDITY_JOURNEY_SCRATCH=str(folder), BLENDITY_VIEWPORT_DEVICE="cpu",
               BLENDITY_GI_DEVICE="cpu", BLENDITY_DENOISE_DEVICE="cpu")
    return env


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("binary", type=Path)
    parser.add_argument("output", type=Path, help="new scratch directory")
    parser.add_argument("--revision", required=True)
    parser.add_argument("--case", choices=list(cases()))
    args = parser.parse_args()
    if not re.fullmatch("[0-9a-f]{40}", args.revision):
        parser.error("expected full lowercase revision")
    binary = args.binary.resolve(strict=True)
    root = args.output.resolve()
    root.mkdir()
    results = {}
    summary = {"revision": args.revision, "binary_sha256": digest(binary),
               "scope": "loopback navigation only", "cases": results}
    failed = False
    for case in [args.case] if args.case else cases():
        folder = root / case
        folder.mkdir()
        try:
            with (folder / "driver.log").open("wb") as log:
                subprocess.run([str(binary), *parameters(case)], env=environment(folder),
                               cwd=folder, stdout=log, stderr=subprocess.STDOUT,
                               check=True, timeout=300)
            results[case] = inspect_run(folder, case)
        except (ValueError, OSError, subprocess.SubprocessError, IndexError) as error:
            results[case] = {"failure": str(error)}
            print(case, error, file=sys.stderr)
            failed = True
        (root / "measurements.json").write_text(json.dumps(summary, indent=2), encoding="utf-8")
    return int(failed)


if __name__ == "__main__":
    sys.exit(main())
