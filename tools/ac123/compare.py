# SPDX-License-Identifier: GPL-2.0-or-later
"""Rebuild both 0934 summaries from one clean paired window. JSON on stdout."""
import argparse
from decimal import Decimal
import json
from pathlib import Path

import bench


def capture(manifest, raw, log):
    rows = [json.loads(line) for line in raw.read_text(encoding="utf8").splitlines()]
    data = bench.load(manifest)
    bench.require(isinstance(data, dict) and all(isinstance(r, dict) for r in rows),
                  "expected manifest and row objects")
    summary = bench.summarize(data, rows, log.read_text(encoding="utf8"))
    return dict(summary, raw_sha256=bench.sha(raw), log_sha256=bench.sha(log))


def pins(summary):
    # Paths and binaries necessarily differ. Keep source, runtime and flags pinned.
    build = dict(summary["build"])
    hashes = dict(summary["hashes"])
    for field in ("driver", "release", "build_log"):
        del build[field], hashes[field]
    del build["revision"]
    return dict(build=build, hashes=hashes, **{k: summary[k] for k in
                ("protocol", "plan", "machine", "models", "model_sha256", "python")})


def compare(reference, candidate):
    bench.require(pins(reference) == pins(candidate), "incompatible host, models or build")
    bench.require(reference["log_sha256"] == candidate["log_sha256"], "different windows")
    bench.require(reference["build"]["revision"] != candidate["build"]["revision"], "same revision")
    rows = {}
    for name, phase in bench.cases(reference):
        key = name + "/" + phase
        a, b = reference["series"][key], candidate["series"][key]
        if a["output_sha256"] != b["output_sha256"] or a["parts"] != b["parts"]:
            rows[key] = dict(action="changed output", p95_percent=None)
            continue
        if any(s["p95_ms"] <= s["resolution_ms"] for s in (a, b)):
            rows[key] = dict(action="below resolution", p95_percent=None)
            continue
        old, new = (Decimal(str(s["p95_ms"])) for s in (a, b))
        action = "report"
        if phase != "edit" and new * 10 > old * 11:
            action = "repeat reversed"
        rows[key] = dict(action=action, p95_percent=float((new-old)*100/old),
                         median_delta_ms=b["median_ms"]-a["median_ms"],
                         peak_delta_bytes=b["peak_bytes"]-a["peak_bytes"])
    return dict(reference=reference, candidate=candidate, comparisons=rows)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    for name in ("reference_manifest", "reference_raw", "candidate_manifest", "candidate_raw", "log"):
        parser.add_argument(name, type=Path)
    args = parser.parse_args()
    try:
        result = compare(capture(args.reference_manifest, args.reference_raw, args.log),
                         capture(args.candidate_manifest, args.candidate_raw, args.log))
        print(json.dumps(result, allow_nan=False, indent=2))
    except (AttributeError, ValueError, KeyError, IndexError, TypeError, OSError, ArithmeticError) as error:
        parser.error(str(error))
    if any(row["action"] != "report" for row in result["comparisons"].values()):
        raise SystemExit(1)


if __name__ == "__main__":
    main()
