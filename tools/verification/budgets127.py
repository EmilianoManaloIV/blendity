# SPDX-License-Identifier: GPL-2.0-or-later
"""Check room trials against the conditions agreed before capture (task 1531)."""
import argparse
import json
from pathlib import Path
import re
import stat
import sys

sys.path.insert(0, str(Path(__file__).resolve().parents[2]))
from tools.ll125.metrics.measure import SIDES, label, number, require, stats, unique
sys.path.pop(0)

# Freeze these independently so a regenerated fixture cannot silently change a comparison.
# C1 baseline127.json executables and SHA-256 of C5 room127.fixture()["room.scene"].
BASELINE = {
    "Blendity.exe": "48ed2c6b1a0eb408034db3e2a129a4b87125a67ff3e1256053ddb5dcf49c1576",
    "Blendity-full.exe": "6bb122509edfb0ba6bc272824a20f1c7c7406d46b04ceca73c91266af2927461",
}
ROOM = "77ea009f7caa057b492abbb10a65101b111fd520b5f2dc8e6376e3a7a275b509"
ASSETS = ("meshes", "materials", "textures")
METRICS = ("startup_ms", "idle_bytes", "update_ms", "transfer_bytes", "cache_growth_bytes", *ASSETS)


def counter(row, key):
    return number(row[key], integer=True)


def check_plan(plan, sides):
    label(plan["agreement"])
    context = plan["context"]
    for key in ("hardware", "os", "driver", "engine", "settings"):
        label(context[key])
    require(context["cache"] == "cold" and context["workload"] == "wall-1", "wrong workload")
    require(context["room_sha256"] == ROOM, "wrong C5 room")
    builds = plan["builds"]
    require(builds["baseline"]["editor_sha256"] == BASELINE[context["executable"]], "wrong C1 build")
    for side in sides:
        for key in ("editor_sha256", "bridge_sha256"):
            require(re.fullmatch("[a-f0-9]{64}", builds[side][key]), f"invalid {side} {key}")
    if "candidate" in sides:
        require(builds["candidate"]["editor_sha256"] != builds["baseline"]["editor_sha256"],
                "candidate repeats baseline editor")
    require(set(plan["limits"]) == set(METRICS), "wrong limit names")
    for key in METRICS:
        counter(plan["limits"], key)


def inventory(cache, *, meshes, materials, textures):
    """Take a read-only snapshot of a settled scratch cache and receiver counts."""
    root = Path(cache)
    pending = [root]
    size = 0
    while pending:
        path = pending.pop()
        info = path.lstat()
        require(not (getattr(info, "st_file_attributes", 0) & stat.FILE_ATTRIBUTE_REPARSE_POINT),
                f"linked cache path: {path}")
        if stat.S_ISDIR(info.st_mode):
            pending.extend(path.iterdir())
            continue
        require(stat.S_ISREG(info.st_mode) and info.st_nlink == 1 and path != root,
                f"unexpected cache entry: {path}")
        size += info.st_size
    return dict(cache_bytes=size, meshes=meshes, materials=materials, textures=textures)


BLENDER_METRIC = "blender_catalog_index_utf8_bytes"
DISK_METRIC = "recovery_files_logical_bytes"


def cache_metric(context):
    engine = label(context["engine"]).split()[0].lower()
    return BLENDER_METRIC if engine == "blender" else DISK_METRIC


def embedded_bytes(evidence):
    require(evidence["storage"] == "embedded_blender_catalog" and evidence["disk_cache_bytes"] is None
            and evidence["verified"] is True, "unverified Blender catalog or disk substitution")
    catalog = evidence["embedded"]
    size = counter(catalog, "index_utf8_bytes")
    require(size and re.fullmatch("[0-9a-f]{64}", catalog["index_sha256"]), "invalid catalog index")
    meshes = counter(catalog, "recovery_meshes")
    require(counter(catalog, "catalog_pins") >= meshes, "missing catalog pins")
    for key in ("vertices", "edges", "polygons", "loops"):
        require(not counter(catalog, key) or meshes, "geometry without recovery meshes")
    return size


def cache_growth(row):
    metric = cache_metric(row["context"])
    before, after = row["before"], row["after"]
    for endpoint, stage in ((before, 0), (after, 11)):
        size = counter(endpoint, "cache_bytes")
        require(endpoint.get("cache_metric", DISK_METRIC) == metric, "mixed recovery metrics")
        if metric == DISK_METRIC:
            if "recovery" in endpoint:
                require(counter(endpoint["recovery"], "disk_cache_bytes") == size,
                        "disk recovery size mismatch")
            continue
        evidence = endpoint["recovery"]
        require(evidence["run_id"] == row["run_id"] and counter(evidence, "stage") == stage
                and embedded_bytes(evidence) == size, "wrong Blender inventory or logical size")
    if metric == BLENDER_METRIC:
        revision = counter(before["recovery"], "revision")
        require(revision > 0, "missing initial Blender revision")
        for index, update in enumerate(row["updates"], 1):
            event = update["evidence"]
            current = counter(event, "revision")
            require(event["verified"] is True and event["wire_complete"] is True
                    and event["token"] == f"{row['run_id']}-{index}" and current > revision,
                    "unverified or stale Blender revision")
            revision = current
        require(counter(after["recovery"], "revision") == revision, "wrong final Blender revision")
    return after["cache_bytes"] - before["cache_bytes"]


def trial(row):
    launch, ready, idle = (counter(row, key) for key in ("launch_ns", "ready_ns", "idle_ns"))
    require(launch < ready and 10**10 <= idle - ready <= 11 * 10**9, "startup or idle ordering")
    require(counter(row, "idle_bytes") > 0, "empty working set")
    updates = row["updates"]
    require(isinstance(updates, list) and len(updates) == 10, "expected ten edits")
    previous, total, durations = idle, 0, []
    for edit in updates:
        start, end = counter(edit, "input_ns"), counter(edit, "visible_ns")
        require(previous <= start < end, "overlapping or stale edit")
        previous = end
        durations.append((end - start) / 1e6)
        streams = edit["streams"]
        require({"geometry", "image", "lightmap"} <= streams.keys(), "missing stream")
        # A restored revision may reuse geometry with only a binding message.
        sent = sum(counter(streams, label(key)) for key in streams)
        require(sent > 0, "missing transfer")
        total += sent

    before, after = row["before"], row["after"]
    growth = cache_growth(row)
    values = dict(startup_ms=[(ready - launch) / 1e6], idle_bytes=[row["idle_bytes"]],
                  update_ms=durations, transfer_bytes=[total], cache_growth_bytes=[growth])
    for key in ASSETS:
        values[key] = [counter(before, key), counter(after, key)]
        require(min(values[key]) > 0, f"empty room inventory: {key}")
    return values


def report(plan, runs, baseline_only=False):
    sides = SIDES[:1] if baseline_only else SIDES
    check_plan(plan, sides)
    require(isinstance(runs, list), "expected trial array")
    expected = {(side, pair) for side in sides for pair in range(1, 6)}
    series = {side: {key: [] for key in METRICS} for side in sides}
    seen, trials, failures = set(), [], []
    for row in runs:
        run = label(row["run_id"])
        require(run not in seen and row.get("synthetic", False) is False, "duplicate or synthetic run")
        seen.add(run)
        side, pair = row["side"], counter(row, "pair")
        require((side, pair) in expected, f"{run}: unexpected or repeated pair")
        expected.remove((side, pair))
        require(row["agreement"] == plan["agreement"] and row["context"] == plan["context"]
                and row["build"] == plan["builds"][side], f"{run}: conditions changed")
        values = trial(row)
        item = dict(run_id=run, side=side, pair=pair, values=values)
        if cache_metric(row["context"]) == BLENDER_METRIC:
            # Bind the original catalog digests and counts to the replayed report.
            item["catalog"] = {key: row[key]["recovery"] for key in ("before", "after")}
        trials.append(item)
        for key, samples in values.items():
            series[side][key].extend(samples)
            if max(samples) > plan["limits"][key]:
                failures.append(dict(run_id=run, metric=key, observed=max(samples)))
    require(not expected, f"missing trials: {sorted(expected)}")
    summary = {side: {key: stats(samples) for key, samples in data.items()}
               for side, data in series.items()}
    result = dict(plan=plan, trials=trials, summary=summary, violations=failures,
                  cache_metric=cache_metric(plan["context"]))
    if not baseline_only:
        result["change"] = {
            key: {stat: summary["candidate"][key][stat] - old for stat, old in baseline.items()}
            for key, baseline in summary["baseline"].items()}
    return result


def read(path):
    return json.loads(path.read_text(encoding="utf-8-sig"), object_pairs_hook=unique)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("plan", type=Path)
    parser.add_argument("runs", type=Path)
    parser.add_argument("--baseline-only", action="store_true")
    args = parser.parse_args()
    try:
        result = report(read(args.plan), read(args.runs), args.baseline_only)
        print(json.dumps(result, indent=2, allow_nan=False))
        return int(bool(result["violations"]))
    except (OSError, ValueError, KeyError, TypeError, AttributeError) as error:
        parser.error(f"invalid evidence: {error}")


if __name__ == "__main__":
    sys.exit(main())
