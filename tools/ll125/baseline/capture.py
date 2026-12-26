"""Recheck retained 1.2.4 observations and summarize an optional isolated host run."""
import argparse
import hashlib
import json
import math
from pathlib import Path
import statistics
import sys

HERE = Path(__file__).resolve().parent
ROOT = HERE.parents[2]
sys.path.insert(0, str(ROOT / "tools/vg124/live"))
import verify as legacy

REFERENCE = "439a18a37aaf1b1869e652c4be4fb89f9c56d363"
SENDER = "e5edc13d90e7a480607c6b1be935b69e939740f1"
BINARY = "cc34008650291e4090d3003f6c261ccb884493956179266f8faac9ef85b2c792"
MANIFEST = "4ebbd470cb30e669b183c8382411a0f500c1112840e976130b2d88ca55043f3e"
FIXTURES = ROOT / "tests/fixtures/vg124"
METRICS = ("frame_ms", "visible_ms", "bake_ms", "cpu_bytes", "gpu_bytes", "queue_depth")
ERRORS = (OSError, ValueError, TypeError, KeyError, IndexError, RecursionError, OverflowError)


def digest(path):
    return hashlib.sha256(path.read_bytes()).hexdigest()


def scenes():
    path = FIXTURES / "manifest.json"
    legacy.require(digest(path) == MANIFEST, "fixture manifest drift")
    manifest = legacy.read(path)
    hashes = {case: manifest["sources"][name]["sha256"] for case, name in legacy.SCENES.items()}
    hashes["mansion"] = hashes["mixed"] = manifest["files"]["mansion.json"]
    return hashes


def history(run, originals):
    report = legacy.verify(run, originals, FIXTURES, SENDER)
    frozen = legacy.read(HERE / "exports.json")
    for key, row in report["results"].items():
        if row["status"] != "live":
            continue
        if digest(run / (key + ".json")) != frozen[key]:
            row.update(status="failed", reason="export differs from retained bytes")
            report["complete"] = False
    report["status"] = "verified" if report["complete"] else "incomplete"
    return report


def summary(values, integer):
    legacy.require(isinstance(values, list) and len(values) >= 5, "need five repeats")
    for v in values:
        legacy.require(type(v) in (int, float) and math.isfinite(v) and v >= 0, "invalid sample")
        legacy.require(not integer or type(v) is int, "count must be integer")
    ordered = sorted(values)
    median = statistics.median(ordered)
    legacy.require(math.isfinite(median), "invalid median")
    return dict(median=median, p95=ordered[math.ceil(.95 * len(values)) - 1], worst=ordered[-1])


def timings(path, hashes):
    if path is None:
        return dict(status="unavailable", reason="no isolated host capture")
    data = legacy.read(path)
    for field in ("host", "hardware", "engine_version", "renderer", "settings", "script", "slot"):
        legacy.require(isinstance(data[field], str) and data[field].strip(), field)
    legacy.require(data["engine"] in legacy.ENGINES, "engine")
    legacy.require(data["isolated"] is True and data["warmed_up"] is True, "isolation and warm-up")
    legacy.require(data["cache"] in ("cold", "warm"), "cache")
    legacy.exact(data["sha256"], hashes[data["case"]], "scene")
    legacy.exact(data["binary"], BINARY, "sender")
    legacy.exact(data["reference"], REFERENCE, "reference")
    streams = data["stream_bytes"]
    legacy.require(isinstance(streams, dict) and streams and all(k.strip() for k in streams), "streams")
    results = {k: summary(data[k], not k.endswith("_ms")) for k in METRICS}
    results["stream_bytes"] = {k: summary(v, True) for k, v in streams.items()}
    count = len(data["frame_ms"])
    legacy.require(all(len(data[k]) == count for k in METRICS)
                   and all(len(v) == count for v in streams.values()), "unpaired samples")
    json.dumps(data, allow_nan=False)
    return dict(status="recorded", raw=data, statistics=results)


def collect(action, *args):
    try:
        return action(*args)
    except ERRORS as exc:
        status = "unavailable" if isinstance(exc, OSError) else "failed"
        return dict(status=status, reason=str(exc))


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("run", type=Path)
    parser.add_argument("originals", type=Path)
    parser.add_argument("--timings", type=Path)
    args = parser.parse_args()
    hashes = collect(scenes)
    report = dict(reference=REFERENCE, sender=SENDER, binary=BINARY, scenes=hashes,
                  context=legacy.read(HERE / "context.json"))
    if "status" in hashes:
        report.update(historical=hashes, timings=hashes)
    else:
        report.update(historical=collect(history, args.run, args.originals),
                      timings=collect(timings, args.timings, hashes))
    print(json.dumps(report, indent=2, allow_nan=False))
    return int(not report["historical"].get("complete") or
               (args.timings is not None and report["timings"]["status"] != "recorded"))


if __name__ == "__main__":
    sys.exit(main())
