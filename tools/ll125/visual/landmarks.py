# SPDX-License-Identifier: GPL-2.0-or-later
"""Offline Mansion edge observations. Projection is not a measured landmark."""
import argparse
import hashlib
import json
import math
from pathlib import Path
from statistics import median
import struct

import frozen
import look_proof
from visual import number, require

PLAN = "bdea7a440f3db389a80277abab5a263faaf26766ee9c6aceee5ac968624ad97c"
WIDTH, HEIGHT = 1920, 1080
# examples/vg124/mansion.scene mesh 0, floor/front wall and doorway return.
# Scan normal to each edge. Neither surface moves in the west wall edit.
EDGES = {**{f"floor-{x}": ((x, 0, 0), 1) for x in (1, 2, 3)},
         **{f"jamb-{y}": ((4, y, 1), 0) for y in (1, 2, 2.5)}}


def project(camera, xyz, unity):
    """Return continuous top-left pixel coordinates or None outside the frustum."""
    def transform(matrix, vector):
        require(len(matrix) == 16, "matrix size")
        result = []
        for i in range(4):
            row = [matrix[f"e{i}{j}"] if unity else matrix[4*j+i] for j in range(4)]
            require(all(map(number, row)), "matrix value")
            result.append(sum(a*b for a, b in zip(row, vector)))
        return result

    require(len(xyz) == 3 and all(map(number, xyz)), "world point")
    view = transform(camera["worldToCamera" if unity else "view_matrix"], (*xyz, 1))
    x, y, z, w = transform(camera["projection" if unity else "projection_matrix"], view)
    # Unity's recorded CPU projection uses -w..w depth, Blendity uses 0..w.
    if w <= 0 or not (-w if unity else 0) <= z <= w:
        return None
    u, v = (1+x/w)*WIDTH/2, (1-y/w)*HEIGHT/2
    return [u, v] if 0 <= u < WIDTH and 0 <= v < HEIGHT else None


def observe(image, point, axis):
    """Locate a strong isolated linear RGB step across five parallel scanlines."""
    require(len(image) == WIDTH*HEIGHT*12, "linear image size")
    if point is None:
        return dict(reason="outside frustum")
    if not all(10 <= p < limit-10 for p, limit in zip(point, (WIDTH, HEIGHT))):
        return dict(reason="clipped scan")
    center = round(point[axis])
    def pixel(position, offset):
        xy = [math.floor(c) + offset for c in point]
        xy[axis] = position
        rgb = struct.unpack_from("<fff", image, 12*(xy[1]*WIDTH+xy[0]))
        require(all(map(number, rgb)), "nonfinite probe")
        return rgb

    # Fixed 3x5 linear RGB patches either side of the projection, never
    # recentered on a detected peak. These are not calibrated color targets.
    def patch(distance):
        samples = [pixel(center+distance+i, j) for i in range(3) for j in range(-2, 3)]
        return [median(channel) for channel in zip(*samples)]

    scores = {}
    for boundary in range(center-8, center+9):
        scores[boundary] = median(math.dist(pixel(boundary-1, j), pixel(boundary, j))
                                  for j in range(-2, 3))
    peak = max(scores, key=scores.get)
    strength = scores[peak]
    rival = max(value for i, value in scores.items() if i != peak)
    # Diagnostic confidence filters only. Do not select the nearest plausible peak.
    result = dict(strength=strength, rival=rival, before_rgb=patch(-6), after_rgb=patch(3))
    if strength < .01:
        return dict(result, reason="weak contrast")
    if strength <= 2*rival or abs(peak-center) == 8:
        return dict(result, reason="ambiguous or truncated edge")
    return dict(result, boundary=peak, residual=peak-point[axis])


def measure(frame, images):
    cameras = (frame["source"]["camera"], frame["unity"]["linear"]["camera"])
    rows = {}
    for name, (xyz, axis) in EDGES.items():
        row = dict(xyz=xyz, axis="xy"[axis])
        for i, role in enumerate(("reference", "destination")):
            point = project(cameras[i], xyz, bool(i))
            row[role] = dict(projected=point, **observe(images[role], point, axis))
        a, b = row["reference"], row["destination"]
        if "boundary" not in a or "boundary" not in b:
            row["status"] = "unobserved"
        else:
            row["delta_px"] = abs(a["boundary"] - b["boundary"])
            worst = max(row["delta_px"], abs(a["residual"]), abs(b["residual"]))
            row["status"] = "displaced" if worst > 1 else "candidate"
        rows[name] = row
    return rows


def controls(image, edges):
    """Challenge every observable destination edge in memory without changing the capture."""
    tested = []
    blank = bytes(len(image))
    for axis in (0, 1):
        shift = 3*12*(WIDTH if axis else 1)
        shifted = bytes(shift) + image[:-shift]
        for name, row in edges.items():
            original = row["destination"]
            if EDGES[name][1] != axis or "boundary" not in original:
                continue
            point = original["projected"]
            moved = observe(shifted, point, axis)
            require("boundary" not in observe(blank, point, axis), "blank edge")
            require(moved.get("boundary") == original["boundary"]+3
                    and abs(moved["residual"]) > 1, "shift control inconclusive")
            tested.append(name)
    return tested


def replay(root, gallery, revision, editor, unity, negatives=False):
    proof = look_proof.replay(root, gallery, revision, editor, unity)
    saved = root / "diagnostic.json"
    report = frozen.verify.read(saved)
    require(frozen.digest(saved) == proof["identity"]["files"]["diagnostic.json"]
            and report["inputs"]["json"] == PLAN, "wrong pilot or gallery")
    plan = frozen.verify.read(gallery / "mansion.json")
    require(frozen.digest(gallery / "mansion.json") == PLAN, "changed plan")
    frames = []
    for tick, frame in zip(frozen.TICKS, report["frames"]):
        folder = root / "run" / str(tick)
        images = dict(reference=frozen.collect.exr(folder / "reference.exr", reference_half=True),
                      destination=(folder / "receiver.linear.rgb").read_bytes())
        for role, raw in images.items():
            require(hashlib.sha256(raw).hexdigest() == frame["decoded"][role+".Linear.rgb"],
                    "changed linear capture")
        triggers = {}
        for probe in plan["probes"]:
            xyz = probe["xyz"]
            triggers[probe["observe"]] = dict(
                reference=project(frame["source"]["camera"], xyz, False),
                destination=project(frame["unity"]["linear"]["camera"], xyz, True))
        edges = measure(frame, images)
        result = dict(tick=tick, trigger_projections_only=triggers, edges=edges)
        if negatives:
            result["blank_and_shift_checked"] = controls(images["destination"], edges)
        frames.append(result)
    require(frozen.receipts(root / "run") == proof["identity"]["originals"], "changed evidence")
    return dict(status="blocked", challenge=proof["challenge"], revision=revision, frames=frames,
                reason="One-axis edge candidates only. Landmark identity and human review required.")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--negatives", action="store_true")
    parser.add_argument("root", type=Path)
    parser.add_argument("gallery", type=Path)
    for name in ("revision", "editor", "unity"):
        parser.add_argument("--"+name, required=True)
    print(json.dumps(replay(**vars(parser.parse_args())), indent=2, allow_nan=False))
