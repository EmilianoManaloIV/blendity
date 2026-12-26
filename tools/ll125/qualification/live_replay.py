# SPDX-License-Identifier: GPL-2.0-or-later
"""Bind the reviewed 1130 matrix to its strict receiver and relay captures."""
import hashlib
from pathlib import Path
import runpy

LIVE = runpy.run_path(str(Path(__file__).resolve().parents[1] / "live/verify.py"))


def check_gallery(gallery, plans):
    for scene in LIVE["SCENES"]:
        path = gallery / (scene + ".json")
        if LIVE["digest"](path) != plans[scene]:
            raise ValueError(f"wrong live gallery plan for {scene}")
        if LIVE["digest"](gallery / (scene + ".scene")) != LIVE["read"](path)["sha256"]:
            raise ValueError(f"wrong live gallery scene for {scene}")


def verified_cells(doc, revision, report, digest, plans):
    root = report.parent
    bases = [base for base in (root, root / "visual") if (base / "strict").is_dir()]
    if len(bases) != 1:
        raise ValueError("expected one strict live capture tree")
    base = bases[0]
    check_gallery(base / "gallery", plans)
    result = LIVE["verify"](base / "strict", base / "gallery", revision, wire=base / "wire")
    if hashlib.sha256(report.read_bytes()).hexdigest() != digest:
        raise ValueError("changed live report during replay")
    expected = {}
    for cell in result["cells"]:
        key = cell["scene"], cell["app"]
        if cell["status"] != "pass":
            raise ValueError(f'live replay blocked {key}: {cell.get("reason")}')
        expected[key] = cell

    for cell in doc["cells"]:
        key = cell["scene"], cell["app"]
        if expected.pop(key, None) != cell:
            raise ValueError(f"live report disagrees with strict replay at {key}")
    if expected:
        raise ValueError(f"missing {len(expected)} live observations")
    return result["cells"]
