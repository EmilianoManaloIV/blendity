# SPDX-License-Identifier: GPL-2.0-or-later
"""Prepare or verify ten deterministic Blendity scene and route pairs."""
import argparse
import hashlib
import json
from pathlib import Path
import runpy

from legacy import legacy
from modern import cases

ROOT = Path(__file__).resolve().parents[3]
FIXTURES = ROOT / "tests/fixtures/vg124"
WRITER = runpy.run_path(str(ROOT / "examples/vg124/verify.py"))
REFERENCES = runpy.run_path(str(ROOT / "tools/vg124/live/inventory.py"))["references"]
NAMES = ("northlight", "freight", "festival", "mansion", "mixed",
         "outdoor", "night", "underwater", "character", "vr")


def digest(raw):
    return hashlib.sha256(raw).hexdigest()


def pinned(raw, expected, name):
    if digest(raw) != expected:
        raise ValueError(f"changed input {name}")
    return raw


def scenes(originals):
    manifest = json.loads(pinned((FIXTURES / "manifest.json").read_bytes(),
        "4ebbd470cb30e669b183c8382411a0f500c1112840e976130b2d88ca55043f3e", "manifest"))
    fixture = json.loads(pinned((FIXTURES / "mansion.json").read_bytes(),
                                manifest["files"]["mansion.json"], "mansion.json"))
    refs = REFERENCES(originals, FIXTURES)
    sources = {"northlight": "Northlight Exchange.scene", "freight": "Cross-Dock Freight.scene",
               "festival": "Festival Square.scene"}
    for name, source in sources.items():
        ref = refs[source]
        raw = pinned((originals / source).read_bytes(), ref["sha256"], source)
        yield name, raw, legacy(name, ref, fixture)
    mansion = pinned((ROOT / "examples/vg124/mansion.scene").read_text(encoding="utf8").encode(),
                     "6d566877be552eb59469f4e10a8e23f5dbcaa1be5e6426f302d57cb744574235", "mansion.scene")
    for name in ("mansion", "mixed"):
        record = legacy(name, None, fixture)
        record["fixtureSha256"] = manifest["files"]["mansion.json"]
        yield name, mansion, record
    for name, scene, record in cases(WRITER["scene"]):
        yield name, scene.encode(), record


def gallery(originals):
    files = {}
    for name, raw, record in scenes(originals):
        if name not in NAMES or name+".scene" in files:
            raise ValueError(f"unexpected case {name}")
        for key in ("route", "probes", "edits", "expected", "bindings", "captures",
                    "overrides", "failures", "setup"):
            if not record.get(key):
                raise ValueError(f"{name} missing {key}")
        ticks = [step["tick"] for step in record["route"]]
        if ticks != sorted(set(ticks)) or ticks[0] != 0:
            raise ValueError(f"{name} route clock")
        record.update(id=name, hz=60, seed=1126, sha256=digest(raw), version=1,
                      camera=dict(resolution=[1920, 1080], verticalFov=60, up=[0, 1, 0],
                                  exposureEV=0, jitter=False, autoExposure=False))
        files[name+".scene"] = raw
        files[name+".json"] = (json.dumps(record, sort_keys=True, indent=2, allow_nan=False)+"\n").encode()
    if len(files) != 20:
        raise ValueError("incomplete gallery")
    return files


def check(files, directory):
    result = hashlib.sha256()
    for name, expected in sorted(files.items()):
        path = directory / name
        if path.is_symlink() or path.read_bytes() != expected:
            raise ValueError(f"changed copy {path}")
        result.update(name.encode() + bytes.fromhex(digest(expected)))
    return result.hexdigest()


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("mode", choices=("prepare", "verify"))
    parser.add_argument("originals", type=Path)
    parser.add_argument("directory", type=Path)
    args = parser.parse_args()
    try:
        files = gallery(args.originals)
        if args.mode == "prepare":
            args.directory.mkdir()
            for name, raw in files.items():
                with (args.directory / name).open("xb") as output:
                    output.write(raw)
        print("10 CPU fixture pairs verified", check(files, args.directory))
    except (OSError, ValueError) as error:
        parser.error(str(error))


if __name__ == "__main__":
    main()
