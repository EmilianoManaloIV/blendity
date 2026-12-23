# SPDX-License-Identifier: GPL-2.0-or-later
"""No engines needed. Replay generated frames through the Blender metadata receiver."""
import argparse
import json
import os
from pathlib import Path
import sys
import tempfile
import unittest

import harness


def replay(directory, name, bridge):
    objects = {}
    receiver = bridge.Receiver(objects.get)
    trace = harness.read(directory / (name + ".json"))
    rejected = 0
    wanted = {}
    for line in (directory / (name + ".stream")).read_bytes().splitlines():
        message = json.loads(line)
        if message["t"] == "object":
            objects[message["id"]] = {}
        if message["t"] != "vg1":
            continue
        if name in harness.SCENES or name == "disabled":
            for member in message["members"]:
                key = member["owner"], message["group"]
                group = wanted.setdefault(key, {k: v for k, v in message.items()
                                               if k not in ("t", "op", "index", "count", "members")})
                group.setdefault("members", []).append(member)
        try:
            receiver.accept(message)
        except ValueError:
            rejected += 1
    if bool(rejected) != (name in ("duplicate", "missing-owner", "reorder")):
        raise ValueError(f"{name}: unexpected rejection count {rejected}")
    if [str(k) for k in objects] != trace["owners"]:
        raise ValueError(f"{name}: wrong owners")
    actual = {}
    for oid, obj in objects.items():
        if bridge.KEY in obj:
            data = json.loads(obj[bridge.KEY])
            if data["version"] != 1 or not data["groups"]:
                raise ValueError(f"{name}: unexpected metadata")
            for group in data["groups"]:
                key = str(oid), group["group"]
                if key in actual:
                    raise ValueError(f"{name}: duplicate group {key}")
                actual[key] = group
    if wanted != actual:
        raise ValueError(f"{name}: incorrect owner metadata")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--sources", type=Path, default=harness.ROOT / "tests/fixtures/vg124")
    parser.add_argument("--bridge", type=Path, default=harness.ROOT / "bridges/blender/blendity_livelink")
    args = parser.parse_args()
    sys.path.insert(0, str(args.bridge.resolve()))
    import vg124
    with tempfile.TemporaryDirectory() as tmp:
        cases = Path(tmp) / "cases"
        harness.generate(args.sources, cases)
        golden = harness.ROOT / "tests/fixtures/vg124-wire/lobby.inc"
        if golden.read_text().strip() != 'R"vg(' + (cases / "lobby.jsonl").read_text().strip() + ')vg"':
            raise ValueError("native lobby fixture differs from generated stream")
        for case in sorted(cases.glob("*.stream")):
            replay(cases, case.stem, vg124)
            print(case.stem, "metadata replay passed")
    suite = unittest.defaultTestLoader.discover(str(Path(__file__).parent))
    os.environ["VG124_SOURCES"] = str(args.sources.resolve())
    suite.addTests(unittest.TestLoader().discover(str(harness.ROOT / "tests/fixtures/vg124-wire")))
    if not unittest.TextTestRunner().run(suite).wasSuccessful():
        raise SystemExit(1)


if __name__ == "__main__":
    main()
