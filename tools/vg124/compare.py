# SPDX-License-Identifier: GPL-2.0-or-later
"""Audit round 1010 and group/receiver rows. No probes run unless explicitly requested."""
import argparse
import hashlib
import json
import math
from pathlib import Path
import statistics

LEGACY = ("empty", "no-group", "active", "dense")
NATIVE = ("index", "occupancy", "burst", "generation", "play", "reload", "transport", "idle")
ENGINES = ("unity", "godot", "unreal", "blender")
MEMORY = ("peak_bytes", "retained_bytes", "sync_bytes")
OLD = MEMORY + ("load_us", "start_us", "update_us", "render_us")
NEW = MEMORY + ("elapsed_us", "queue_length", "events")
BUILDS = ("base", "candidate")
N = 30


def require(condition, message):
    if not condition:
        raise ValueError(message)


def stats(values):
    low, _, high = statistics.quantiles(values, method="inclusive")
    fence = 1.5 * (high - low)
    return dict(median=statistics.median(values), p95=sorted(values)[math.ceil(.95*N)-1],
                outliers=[dict(run=i, value=x) for i, x in enumerate(values)
                          if x < low - fence or x > high + fence])


def audit(data, allowed, metrics, revisions=None):
    require(isinstance(data, dict) and type(data.get("schema")) is int and data["schema"] == 1,
            "expected schema 1")
    meta = data.get("metadata")
    require(isinstance(meta, dict) and meta.get("warmups") == 5 and meta.get("repeats") == N,
            "expected five warmups and thirty repetitions")
    builds = BUILDS if revisions is None or "base_rev" in meta else ("candidate",)
    for build in builds:
        key = build + "_rev"
        require(isinstance(meta.get(key), str) and meta[key].strip(), "missing " + key)
        if revisions:
            require(meta[key] == revisions[key], "revision mismatch")
    require(isinstance(data.get("rows"), list) and data["rows"], "empty rows")
    index = {}
    for row in data["rows"]:
        require(isinstance(row, dict), "bad row")
        scene, run, build = (row.get(k) for k in ("scene", "run", "build"))
        key = scene, run, build
        require(scene in allowed and type(run) is int and 0 <= run < N and build in builds,
                f"invalid sample {key}")
        require(key not in index, f"duplicate {key}")
        require(row.get("correct", True) is True, f"failed correctness {key}")
        for metric in metrics:
            x = row.get(metric)
            require(type(x) in (int, float) and 0 <= x < 2**64
                    and (metric.endswith("_us") or type(x) is int), f"invalid {key} {metric}")
        index[key] = row
    scenes = sorted({k[0] for k in index})
    require(len(index) == len(scenes)*N*len(builds), "missing pair or repetition")
    result = {}
    for scene in scenes:
        group = result[scene] = {}
        for metric in metrics:
            series = {b: [index[scene, i, b][metric] for i in range(N)] for b in builds}
            item = group[metric] = {b: stats(v) for b, v in series.items()}
            if "base" in series:
                item["paired_delta"] = stats([c-b for b, c in zip(*series.values())])
                old, new = (item[b]["p95"] for b in builds)
                item["p95_change_pct"] = 100*(new-old)/old if old else None
                item["investigate"] = new*10 > old*11
    return result


def legacy_results(baseline):
    results = audit(baseline, LEGACY, OLD)
    require(set(results) == set(LEGACY), "incomplete 1010 scenes")
    return results


def report(baseline, extras, correct):
    results = legacy_results(baseline)
    stream = stream_bytes = None
    for data in extras:
        group = audit(data, NATIVE + ENGINES, NEW, baseline["metadata"])
        require(not results.keys() & group.keys(), "repeated workload")
        if set(group).intersection(ENGINES):
            digest = data["metadata"].get("stream_sha256")
            require(isinstance(digest, str) and len(digest) == 64
                    and all(c in "0123456789abcdef" for c in digest), "missing engine stream digest")
            require(stream in (None, digest), "different engine streams")
            stream = digest
            for row in data["rows"]:
                if row["scene"] in ENGINES:
                    require(row.get("correct") is True and row["sync_bytes"] > 0,
                            "unverified engine replay")
                    require(stream_bytes in (None, row["sync_bytes"]), "engine byte count mismatch")
                    stream_bytes = row["sync_bytes"]
        results.update(group)
    missing = sorted(set(NATIVE + ENGINES) - results.keys())
    flags = [s + "/" + m for s in results for m, value in results[s].items()
             if value.get("investigate")]
    return dict(schema=1, correctness_confirmed=correct, missing=missing, investigate=flags,
                status="blocked" if missing or not correct else "investigate" if flags else "review",
                metadata=[x["metadata"] for x in [baseline] + extras], results=results)


def collect(baseline, probe, runtime, scratch, revision, engine=None, stream=None):
    import baseline as runner
    legacy_results(baseline)
    require(revision == baseline["metadata"]["candidate_rev"], "probe revision mismatch")
    probe = probe.resolve(strict=True)
    runtime = runtime.resolve(strict=True)
    if engine:
        require(stream is not None and stream.is_file(), "provide 1050 lobby.stream")
        stream = stream.resolve()
        stream_hash = runner.digest(stream)
        stream_bytes = stream.stat().st_size

    def check_runtime():
        dlls = {p.name: runner.digest(p) for p in runtime.glob("*.dll")}
        require(runtime.is_dir() and baseline["metadata"].get("hashes", {}).get("dlls") == dlls,
                "runtime differs from 1010")
    if not engine:
        check_runtime()
    scratch.mkdir(exist_ok=False)
    source = stream if engine else scratch / "fixture.txt"
    if not engine:
        source.write_text("analytic-grid-v1", encoding="ascii")
    digest = runner.digest(probe)
    rows = []
    for i in range(-5, N):
        for scene in ((engine,) if engine else NATIVE):
            values = runner.invoke(probe, runtime, scratch, scene, source)
            require(isinstance(values, dict), "invalid response")
            if engine:
                require(values.get("correct") is True and values.get("sync_bytes") == stream_bytes,
                        "failed replay or wrong byte count")
            require(set(values) == (set(NEW) | ({"correct"} if engine else set())), "bad probe")
            if i >= 0:
                rows.append(dict(scene=scene, build="candidate", run=i, **values))
    if engine:
        require(stream_hash == runner.digest(stream), "changed stream")
    else:
        check_runtime()
    require(digest == runner.digest(probe), "changed probe")
    rev = baseline["metadata"]["candidate_rev"]
    data = dict(schema=1, metadata=dict(candidate_rev=rev, warmups=5, repeats=N,
                                       probe_sha256=digest, fixture="analytic-grid-v1"), rows=rows)
    if engine:
        data["metadata"].update(fixture=stream.name, stream_sha256=stream_hash)
    audit(data, NATIVE + ENGINES, NEW, baseline["metadata"])
    (scratch / "samples.json").write_text(json.dumps(data, indent=2), encoding="utf8")
    return data


def self_test():
    def fixture(names, metrics):
        return dict(schema=1, metadata=dict(warmups=5, repeats=N, base_rev="a", candidate_rev="b"),
                    rows=[dict(scene=s, run=i, build=b, **dict.fromkeys(metrics, 0))
                          for i in reversed(range(N)) for s in names for b in BUILDS])
    base = fixture(LEGACY, OLD)
    extra = fixture(NATIVE + ENGINES, NEW)
    extra["metadata"]["stream_sha256"] = hashlib.sha256(b"test").hexdigest()
    for row in extra["rows"]:
        row.update(correct=True, sync_bytes=100)
    assert report(base, [extra], False)["status"] == "blocked"
    assert report(base, [extra], True)["status"] == "review"
    assert report(base, [], True)["missing"]
    extra["rows"][-1]["sync_bytes"] += 1
    expect_bad(base, [extra])
    expect_bad(dict(base, rows=[r for r in base["rows"] if r["scene"] != "active"]))
    for r in base["rows"]:
        r["load_us"] = r["run"] + (4 if r["build"] == "candidate" else 0)
    base["rows"][1]["load_us"] = 999
    value = report(base, [], False)["results"]["empty"]["load_us"]
    assert value["paired_delta"]["median"] == 4 and value["investigate"]
    assert value["candidate"]["p95"] == 32 and value["candidate"]["outliers"][0]["run"] == 29
    for bad in (None, -1, float("nan"), True):
        base["rows"][0]["load_us"] = bad
        expect_bad(base)
    base["rows"][0]["load_us"] = 1
    base["rows"].append(base["rows"][0])
    expect_bad(base)
    del base["rows"][-2:]
    expect_bad(base)


def expect_bad(data, extras=None):
    try:
        report(data, extras or [], True)
    except ValueError:
        return
    raise AssertionError("accepted invalid sample")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("baseline", nargs="?", type=Path)
    parser.add_argument("--samples", action="append", type=Path, default=[])
    parser.add_argument("--collect", nargs=3, type=Path, metavar=("PROBE", "RUNTIME", "NEW_DIR"))
    parser.add_argument("--engine", choices=ENGINES)
    parser.add_argument("--stream", type=Path)
    parser.add_argument("--probe-rev")
    parser.add_argument("--correct", action="store_true")
    parser.add_argument("--self-test", action="store_true")
    args = parser.parse_args()
    if args.self_test:
        self_test()
        return
    if not args.baseline:
        parser.error("baseline required")
    try:
        base, *extra = [json.loads(p.read_text(encoding="utf-8-sig"))
                        for p in [args.baseline] + args.samples]
        if args.collect:
            extra.append(collect(base, *args.collect, args.probe_rev, args.engine, args.stream))
        output = report(base, extra, args.correct)
        print(json.dumps(output, indent=2, allow_nan=False))
        if output["status"] != "review":
            raise SystemExit(1)
    except (ValueError, OSError) as error:
        parser.error(str(error))


if __name__ == "__main__":
    main()
