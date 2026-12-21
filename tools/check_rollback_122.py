#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Audit two scratch installation trees and their before/after PNGs (0910).

Exit 0 requires identical files and decoded RGB pixels. Exit 2 requests human review when
only the known numeric timing fields of the 960x540 Blockout fixture differ.
Other differences or missing inputs fail. This tool never launches an editor.
"""
import argparse
import hashlib
import json
import stat
from pathlib import Path

from image_compare import read_png


# Inclusive pixel bounds, specific to the 0865 Windows 960x540 fixture.
# scene_view.cpp prints render, frame and shading costs. editor.cpp repeats
# the frame cost in the status bar. Do not mask out labels or the viewport.
FIELDS = {
    "render_ms": (210, 160, 235, 171),
    "frame_ms": (299, 174, 318, 185),
    "shading_ms": (210, 188, 239, 199),
    "status_ms": (692, 523, 713, 537),
}


def inventory(root):
    if not root.is_dir() or root.is_symlink() or getattr(root, "is_junction", lambda: False)():
        raise ValueError(f"Expected a package directory: {root}")
    result = {}
    pending = [root]
    while pending:
        item = pending.pop()
        if item.is_symlink() or getattr(item, "is_junction", lambda: False)():
            raise ValueError(f"Unexpected link: {item}")
        mode = item.stat().st_mode
        if stat.S_ISDIR(mode):
            # rglob can suppress unreadable subtrees, including both bridge sets.
            pending.extend(item.iterdir())
        elif stat.S_ISREG(mode):
            digest = hashlib.sha256()
            with item.open("rb") as stream:
                for chunk in iter(lambda: stream.read(1024 * 1024), b""):
                    digest.update(chunk)
            result[item.relative_to(root).as_posix()] = digest.hexdigest()
        else:
            raise ValueError(f"Unexpected file type: {item}")
    if not result:
        raise ValueError(f"Empty package: {root}")
    return result


def compare(before, after, first, second, blockout=False):
    if before.samefile(after) or first.samefile(second):
        raise ValueError("Provide separate installations and separate screenshots")
    left, right = inventory(before), inventory(after)
    files = sorted(p for p in left.keys() | right.keys() if left.get(p) != right.get(p))
    w, h, a = read_png(str(first))
    w2, h2, b = read_png(str(second))
    if (w, h) != (w2, h2) or min(w, h) <= 0:
        raise ValueError("Screenshots must have matching positive dimensions")
    if blockout and (w, h) != (960, 540):
        raise ValueError("The Blockout timing fields require a 960x540 screenshot")
    counts = {}
    for i in range(0, len(a), 3):
        if a[i:i + 3] == b[i:i + 3]:
            continue
        y, x = divmod(i // 3, w)
        label = "other"
        if blockout:
            for key, (x0, y0, x1, y1) in FIELDS.items():
                if x0 <= x <= x1 and y0 <= y <= y1:
                    label = key
                    break
        counts[label] = counts.get(label, 0) + 1
    status = "fail" if files or counts.get("other") else "review" if counts else "match"
    return dict(status=status, before_files=len(left), after_files=len(right),
                changed_files=files, changed_rgb_pixels=sum(counts.values()), regions=counts)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    for arg in ("before", "after", "first", "second"):
        parser.add_argument(arg, type=Path)
    parser.add_argument("--blockout", action="store_true", help="classify the 0865 timing fields")
    args = parser.parse_args()
    result = compare(**vars(args))
    print(json.dumps(result, indent=2))
    return {"match": 0, "fail": 1, "review": 2}[result["status"]]


if __name__ == "__main__":
    raise SystemExit(main())
