# SPDX-License-Identifier: GPL-2.0-or-later
"""Validate reference inputs, optionally run both joined Blendity test programs."""
import argparse
import hashlib
import json
import os
from pathlib import Path
import re
import subprocess
import tempfile

ROOT = Path(__file__).resolve().parents[2]
CASES = "courtyard disconnected floors lobby mansion stairs stress".split()
PRODUCERS = (1014, 1015, 1016, 1017, 1018, 1020, 1021, 1026, 1036, 1037, 1038, 1039, 1040, 1041)


def digest(path):
    return hashlib.sha256(path.read_bytes()).hexdigest()


def check_inputs(folder):
    manifest = json.loads((folder / "manifest.json").read_bytes())
    if manifest["version"] != 1:
        raise ValueError("Expected fixture manifest v1")
    for name in CASES:
        path = folder / (name + ".json")
        if digest(path) != manifest["files"][path.name]:
            raise ValueError(f"Reference digest mismatch for {path}")
    # Pin the independent trace mirrored by test_1053.cpp, including the seam.
    lobby = json.loads((folder / "lobby.json").read_bytes())
    xs = [-1, .5, 2, 3.75, 4, 4.25, 7.5, 9]
    if (lobby["actors"] != [{"id": "200", "path": [[x, 2, 2] for x in xs]}]
            or lobby["boxes"] != [{"owner": "10", "part": str(i + 1),
                                   "bounds": [4*i, 0, 0, 4*i+4, 4, 4]} for i in range(2)]
            or lobby["groups"] != [{"id": "100", "parts": ["1", "2"]}]
            or lobby["expected"]["events"] != [[1, "200", "100", "Enter"], [7, "200", "100", "Exit"]]
            or lobby["expected"]["weights"] != [["200", "100", [0, .5, 1, 1, 1, 1, .5, 0]]]):
        raise ValueError("Lobby reference changed. Reconcile the native journey.")
    print("Verified seven fixture hashes and lobby trace", digest(folder / "manifest.json"), flush=True)


def suite(label, binary):
    print(label, binary, digest(binary), flush=True)
    groups = ["vg124_1053", "physics"] + [f"vg124_{n}" for n in PRODUCERS]
    groups.extend(sorted("ac123_" + p.stem[5:] for p in (ROOT / "tests/ac123").glob("test_*.cpp")))
    with tempfile.TemporaryDirectory(prefix="vg124-") as scratch:
        env = dict(os.environ, BLENDITY_TEST_DIR=scratch, BLENDITY_PREFS_DIR=scratch + "/prefs", BLENDITY_CACHE_DIR=scratch + "/cache")
        for key in ("BLENDITY_TEST_RANGE", "BLENDITY_TEST_FILTER", "BLENDITY_TEST_ALSO"):
            env.pop(key, None)

        def run(*args):
            return subprocess.check_output([str(binary), *args], cwd=ROOT, env=env,
                                           text=True, errors="replace")

        missing = set(groups + ["ac123_stairs", "ac123_model"]) - set(run("--list-groups").splitlines())
        if missing:
            raise ValueError(f"{label} missing groups {sorted(missing)}")
        for group in groups:
            print(label, group, flush=True)
            try:
                output = run("--group", group)
            except subprocess.CalledProcessError as error:
                print(error.output)
                raise
            print(output, end="", flush=True)
            marker = "1053 Jolt=" + ("1" if label == "full" else "0")
            if group == "vg124_1053" and marker not in output:
                raise ValueError(f"{label} expected {marker}")
            if not re.search(r"(?m)^[1-9]\d* checks, 0 failed\s*\Z", output):
                raise ValueError(f"{label} {group} missing successful nonzero check count")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--fixtures", type=Path, default=ROOT / "tests/fixtures/vg124")
    parser.add_argument("--check", action="store_true", help="verify fixtures only")
    for variant in ("full", "lean"):
        parser.add_argument("--" + variant, type=Path)
    args = parser.parse_args()
    if args.check:
        if args.full or args.lean:
            parser.error("--check is fixture-only")
    elif not args.full or not args.lean or digest(args.full) == digest(args.lean):
        parser.error("provide distinct --full and --lean test programs or use --check")
    check_inputs(args.fixtures)
    if not args.check:
        suite("full", args.full.resolve())
        suite("lean", args.lean.resolve())


if __name__ == "__main__":
    main()
