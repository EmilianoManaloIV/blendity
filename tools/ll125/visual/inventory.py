# SPDX-License-Identifier: GPL-2.0-or-later
"""Inventory finished j1130 native observations separately from visual acceptance."""
import argparse
from collections import Counter
import json
from pathlib import Path
import re
import subprocess
import sys

from collect import ERRORS, require, schedule, verify, visual
from stage_jobs import package_files


def inspect_scene(package, gallery, root, scene, revision):
    folder = root / "run" / scene
    inputs, _ = schedule(gallery, scene)
    for ext, digest in inputs.items():
        require(verify.digest(root / "gallery" / f"{scene}.{ext}") == digest, "wrong gallery " + ext)
    if not (folder / "partial.json").is_file():
        return dict(status="pending", started=folder.exists())
    # Use the package's full native/relay checks, never treat the partial export
    # as a normalized live/verify.py pass or as an image.
    proc = subprocess.run([sys.executable, "-B", str(package / "tools/ll125/live/audit_driver.py"),
                           str(root), revision, "--scene", scene], capture_output=True, text=True)
    require(proc.returncode == 0, proc.stderr[-500:])
    audit = json.loads(proc.stdout)["cases"][scene]
    data = verify.read(folder / "partial.json")
    require(data["revision"] == revision and data["scene"] == scene, "changed observation")
    for app in verify.APPS:
        flags = verify.read(folder / f"{app}.command.json")
        audit[app]["mode"] = next((f for f in flags if f.lower() in (
            "-nographics", "-nullrhi", "--headless", "-b", "--background")), "inspect log")
    controls = {}
    for event in data["events"]["unity"]:
        controls[event["stage"]] = dict(unity_fov=event.get("fov"),
                                         unity_intensity=event.get("intensity"))
    for event in data["events"]["blender"]:
        for obj in event["objects"]:
            if obj["name"] == "LL1130Camera":
                controls[event["stage"]]["blender_lens"] = obj.get("lens")
            elif obj["name"] == "LL1130Light":
                controls[event["stage"]]["blender_energy"] = obj.get("energy")
    images = [str(p.relative_to(folder)) for p in folder.rglob("*") if p.is_file()
              and p.suffix.lower() in (".png", ".rgb", ".exr", ".blend", ".unity", ".umap", ".tscn")]
    return dict(status="partial", observations=audit, controls=controls,
                assets=sorted(images), digest=verify.digest(folder / "partial.json"))


def inventory(package, package_sha, gallery, root, revision):
    package_files(package, package_sha)
    require(re.fullmatch("[0-9a-f]{40}", revision), "run revision")
    scenes = {}
    counts = Counter()
    receipts = {app: Counter() for app in verify.APPS}
    for scene in visual.SCENES:
        try:
            row = inspect_scene(package, gallery, root, scene, revision)
        except ERRORS as error:
            row = dict(status="blocked", reason=str(error))
        scenes[scene] = row
        counts[row["status"]] += 1
        for app, info in row.get("observations", {}).items():
            receipts[app].update(info["receipts"])
            counts["inspections"] += info["inspections"]
    return dict(package=package_sha, revision=revision, root=str(root), counts=counts,
                receipts=receipts, scenes=scenes, visual_credit=False)


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("package", type=Path)
    parser.add_argument("package_sha")
    parser.add_argument("gallery", type=Path)
    parser.add_argument("root", type=Path)
    parser.add_argument("revision")
    report = inventory(**vars(parser.parse_args()))
    print(json.dumps(report, indent=2, allow_nan=False))
    sys.exit(int(report["counts"]["partial"] != len(visual.SCENES)))
