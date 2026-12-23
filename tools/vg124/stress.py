# SPDX-License-Identifier: GPL-2.0-or-later
"""Check reference traces. Supply --runner only in a Hub timing window."""
import argparse
import hashlib
import json
import os
from pathlib import Path
import subprocess
import sys
import tempfile
import time


def replay(scene, name, count):
    """Both reference traces have one actor and one union of all boxes."""
    actor, = scene["actors"]
    group, = scene["groups"]
    boxes = {box["part"]: box["bounds"] for box in scene["boxes"]}
    if (scene["name"] != name or len(scene["boxes"]) != count or len(boxes) != count
            or len(group["parts"]) != count or set(group["parts"]) != set(boxes)):
        raise ValueError(f"{name}: incomplete or duplicate regions")

    events = []
    occupied = False
    for tick, (x, y, z) in enumerate(actor["path"]):
        inside = any(a <= x <= d and b <= y <= e and c <= z <= f
                     for a, b, c, d, e, f in boxes.values())
        if inside != occupied:
            events.append([tick, actor["id"], group["id"], "Enter" if inside else "Exit"])
            occupied = inside
    if events != scene["expected"]["events"] or len(events) != 2 or occupied:
        raise ValueError(f"{name}: unexpected occupancy events {events}")
    return dict(boxes=count, events=events)


def verify(root):
    manifest = json.loads((root / "manifest.json").read_bytes())
    if manifest["version"] != 1:
        raise ValueError("unsupported fixture version")
    traces = {}
    for name in ("lobby", "stress", "courtyard", "disconnected", "floors", "mansion", "stairs"):
        filename = name + ".json"
        raw = (root / filename).read_bytes()
        if hashlib.sha256(raw).hexdigest() != manifest["files"][filename]:
            raise ValueError(f"{filename}: SHA-256 mismatch")
        if name in ("lobby", "stress"):
            traces[name] = replay(json.loads(raw), name, 2 if name == "lobby" else 1024)
    return traces


def peak_bytes(child):
    if os.name != "nt":
        import resource
        # This CLI starts exactly one child. macOS reports bytes and Linux KiB.
        peak = resource.getrusage(resource.RUSAGE_CHILDREN).ru_maxrss
        return peak if sys.platform == "darwin" else 1024 * peak

    import ctypes

    class ProcessMemoryCounters(ctypes.Structure):
        _fields_ = [("cb", ctypes.c_ulong), ("faults", ctypes.c_ulong),
                    ("peak_working_set", ctypes.c_size_t), ("remaining", ctypes.c_size_t * 7)]

    counters = ProcessMemoryCounters()
    counters.cb = ctypes.sizeof(counters)
    handle = ctypes.c_void_p(int(child._handle))
    if not ctypes.windll.kernel32.K32GetProcessMemoryInfo(handle, ctypes.byref(counters), counters.cb):
        raise ctypes.WinError()
    return counters.peak_working_set


def measure(runner):
    marker = "VG124 regions=10000 problems=0"
    with tempfile.TemporaryDirectory(prefix="vg124-") as scratch:
        env = os.environ.copy()
        for key in ("PROJECT", "TRASH", "PREFS_DIR", "CACHE_DIR", "AI_DIR"):
            path = Path(scratch) / key
            path.mkdir()
            env["BLENDITY_" + key] = str(path)
        argv = [str(runner.resolve(strict=True)), "--only", "vg124", "--out", scratch]
        start = time.perf_counter()
        with subprocess.Popen(argv, env=env, cwd=scratch, stdout=subprocess.PIPE,
                              text=True, errors="replace") as child:
            output, _ = child.communicate()
            elapsed = time.perf_counter() - start
            print(output, file=sys.stderr, end="")
            if child.returncode or marker not in output.splitlines():
                raise ValueError(f"vg124 failed verification (exit {child.returncode})")
            peak = peak_bytes(child)
            if peak <= 0:
                raise ValueError("missing peak resident memory measurement")
    return dict(marker=marker, elapsed_seconds=elapsed, peak_resident_bytes=peak)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--fixtures", type=Path, default=Path("tests/fixtures/vg124"))
    parser.add_argument("--runner", type=Path, help="path to blendity_stress")
    args = parser.parse_args()
    report = dict(fixtures=verify(args.fixtures))
    if args.runner:
        report["native"] = measure(args.runner)
    print(json.dumps(report, sort_keys=True))


if __name__ == "__main__":
    try:
        main()
    except (ValueError, OSError, KeyError, TypeError) as error:
        raise SystemExit(f"vg124: {error}")
