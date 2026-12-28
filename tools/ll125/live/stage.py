# SPDX-License-Identifier: GPL-2.0-or-later
"""Stage repository-only gallery fixtures without opening external projects."""
import argparse
import json
from pathlib import Path
import sys

from verify import APPS, SCENES, digest, read, require

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "gallery"))
import gallery


def builtins():
    fixture = read(gallery.FIXTURES / "mansion.json")
    raw = (gallery.ROOT / "examples/vg124/mansion.scene").read_text(encoding="utf8").encode()
    for name in ("mansion", "mixed"):
        record = gallery.legacy(name, None, fixture)
        record["fixtureSha256"] = digest(gallery.FIXTURES / "mansion.json")
        yield name, raw, record
    for name, scene, record in gallery.cases(gallery.WRITER["scene"]):
        yield name, scene.encode(), record


def prepare(root, supplied=None):
    root.mkdir()
    for app in APPS + ["sender", "gallery", "wire", "run"]:
        (root / app).mkdir()
    if supplied:
        entries = ((name, (supplied / (name + ".scene")).read_bytes(),
                    read(supplied / (name + ".json"))) for name in SCENES)
    else:
        entries = builtins()
    for name, raw, record in entries:
        if supplied:
            require(record["id"] == name and record["sha256"] == gallery.digest(raw),
                    f"wrong input {name}")
            data = (supplied / (name + ".json")).read_bytes()
        else:
            record.update(id=name, hz=60, seed=1126, sha256=gallery.digest(raw), version=1,
                          camera=dict(resolution=[1920, 1080], verticalFov=60, up=[0, 1, 0],
                                      exposureEV=0, jitter=False, autoExposure=False))
            data = (json.dumps(record, sort_keys=True, indent=2, allow_nan=False)+"\n").encode()
        (root / "gallery" / (name + ".json")).write_bytes(data)
        for dest in ("gallery", "sender"):
            (root / dest / (name + ".scene")).write_bytes(raw)
        print(name, gallery.digest(raw))


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("root", type=Path)
    parser.add_argument("--verified-gallery", type=Path)
    args = parser.parse_args()
    prepare(args.root, args.verified_gallery)
