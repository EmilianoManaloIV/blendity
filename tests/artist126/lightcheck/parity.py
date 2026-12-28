# SPDX-License-Identifier: GPL-2.0-or-later
"""Run with python -B parity.py and a C++17 compiler on PATH (MSVC, GCC or Clang)."""

import os
from pathlib import Path
import shutil
import subprocess
import sys
import tempfile

HERE = Path(__file__).resolve().parent
ROOT = HERE.parents[2]
LIGHTING = ROOT / "src" / "editor" / "artist126" / "lighting"
sys.path.insert(0, str(ROOT / "tools" / "artist126" / "lightcheck"))
import check


def production_results():
    compiler = os.environ.get("CXX") or next(
        (name for name in ("cl", "c++", "g++", "clang++") if shutil.which(name)), None
    )
    if not compiler:
        raise SystemExit("Set CXX to a C++17 compiler or run in a developer shell.")
    sources = [HERE / "lighting_parity.cpp"]
    sources.extend(LIGHTING / f"a126_lighting_{part}.cpp" for part in ("policy", "timing", "binding"))
    with tempfile.TemporaryDirectory() as tmp:
        exe = Path(tmp) / ("probe.exe" if os.name == "nt" else "probe")
        if Path(compiler).stem.lower() == "cl":
            flags = ["/nologo", "/std:c++17", "/EHsc", f"/I{LIGHTING}", f"/Fe:{exe}"]
        else:
            flags = ["-std=c++17", f"-I{LIGHTING}", "-o", str(exe)]
        subprocess.run([compiler, *flags, *sources], cwd=tmp, check=True)
        return subprocess.check_output([exe], cwd=tmp, text=True).splitlines()


def compare_policy(project, obj, mask, status, native, transfer, rebuild):
    guidance = {
        "Unsupported": ("Metadata Only", "none"),
        "Transfer": ("Applied", "transfer"),
        "Rebuild": ("Needs Local Bake", "rebuild"),
        "NeedsSourceBake": ("Needs Source Bake", "source-bake"),
        "NeedsLocalBake": ("Needs Local Bake", "none"),
        "PackageMissing": ("Missing Package", "none"),
        "LocalOverride": ("Local Override", "none"),
    }
    keys = ("native", "compatible_data", "can_rebuild", "package_missing", "local_override")
    support = {key: bool(int(mask) & (1 << bit)) for bit, key in enumerate(keys)}
    actual = check.decision(project if obj == "inherit" else obj, support)
    expected = guidance[status]
    if actual != expected:
        raise AssertionError(f"{project}, {obj}, {support}: expected {expected}, got {actual}")
    creates = support["native"] and not support["package_missing"] and not support["local_override"]
    flags = (creates, actual[1] == "transfer", actual[1] == "rebuild")
    if flags != tuple(map(int, (native, transfer, rebuild))):
        raise AssertionError(f"{project}, {obj}, {support}: unexpected native or work flags")


def compare_schedule(timing, cheap, affected, released, full_drag, full, *manual):
    schedule = {"smart": "smart-automatic", "automatic": "fully-automatic", "manual": "manual"}[timing]
    if full_drag != "deferred":
        raise AssertionError(f"{timing}: full work offered during editing")
    if timing == "manual":
        if [cheap, affected, released, full] != ["deferred"] * 4:
            raise AssertionError("Manual work offered without Bake Changes")
        trace = [["cheap-edit", "outdated"], ["expensive-edit", "outdated"],
                 ["editing-stopped", "outdated"], ["bake-changes", *manual]]
    else:
        trace = [["cheap-edit", cheap], ["expensive-edit", "queued" if affected == "deferred" else affected],
                 ["editing-stopped", released], ["full-scene", full]]
        if full == "prompted":
            trace.append(["cancel", "retained"])
    if not check.check_schedule(schedule, trace):
        raise AssertionError(f"{schedule}: rejected production trace {trace}")


def main():
    counts = {"policy": 0, "timing": 0}
    for line in production_results():
        group, *values = line.split()
        if group == "policy":
            compare_policy(*values)
        else:
            compare_schedule(*values)
        counts[group] += 1
    if counts != {"policy": 384, "timing": 3}:
        raise AssertionError(f"Incomplete production results: {counts}")
    print("384 policy decisions and 3 queue traces matched.")


if __name__ == "__main__":
    main()
