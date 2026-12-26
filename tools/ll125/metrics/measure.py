"""Paired Live Link measurements. See README.md for the driver protocol."""
import argparse
import json
import math
import socket
import statistics
import subprocess
import sys

SIDES = ("baseline", "candidate")
SCENARIOS = ("idle", "room_transform", "transform", "reuse", "dirty", "heavy", "custom")


def require(condition, message):
    if not condition:
        raise ValueError(message)


def label(value):
    require(isinstance(value, str) and value.strip(), "expected nonempty identifier")
    return value


def number(value, integer=False):
    require(type(value) in ((int,) if integer else (float, int))
            and 0 <= value <= 2**64 - 1, f"invalid counter {value!r}")
    return value


def unique(items):
    result = dict(items)
    require(len(items) == len(result), "duplicate JSON key")
    return result


def metrics(app, context):
    """Derive per-repeat values without weighting long captures more heavily."""
    result = {key: number(app[key], True) for key in
              ("cpu_bytes", "gpu_bytes", "queue_depth", "captures")}
    for key in ("cpu_pct", "bake_ms"):
        result[key] = number(app[key])
    start = number(app["input_ns"], True)
    end = number(app["visible_ns"], True)
    require(end >= start, "visible before input")
    result["visible_ms"] = (end - start) / 1e6
    frames = app["frames_ms"]
    require(isinstance(frames, list) and frames and all(number(x) > 0 for x in frames),
            "missing or invalid frame durations")
    result["worst_frame_ms"] = max(frames)
    result["stalls"] = sum(x > 50 for x in frames)
    pages = app["pages"]
    require(isinstance(pages, list), "expected transmitted page IDs")
    result["page_count"] = len([label(page) for page in pages])
    streams = app["streams"]
    require(isinstance(streams, dict) and {"geometry", "image", "lightmap"} <= streams.keys(),
            "missing stream counters")
    for key, value in streams.items():
        result["bytes/" + label(key)] = number(value, True)
    require(bool(pages) == bool(streams["lightmap"]), "page IDs disagree with bytes")
    result["total_bytes"] = sum(streams.values())
    if "queue_bytes" in app or context["scenario"] == "heavy":
        result["queue_bytes"] = number(app["queue_bytes"], True)
    if context["scenario"] == "heavy":
        for key in ("queue_depth", "queue_bytes", "cpu_bytes", "gpu_bytes"):
            require(number(context["limits"][key], True) > 0, "missing positive limit")
        for key in ("picture_preserved", "cancel_ok"):
            require(type(app[key]) is bool, "expected boolean " + key)
    return result


def stats(values):
    ordered = sorted(values)
    return {"median": statistics.median(ordered),
            "p95": ordered[math.ceil(.95 * len(values)) - 1], "max": ordered[-1]}


def violations(context, rows, summary):
    scenario = context["scenario"]
    new = summary["candidate"]
    failures = []
    if scenario == "idle":
        old_cpu = summary["baseline"]["cpu_pct"]["median"]
        if new["cpu_pct"]["median"] > 1.05 * old_cpu:
            failures.append("cpu_pct: above 5% regression threshold, check noise")
    if scenario == "room_transform" and new["visible_ms"]["p95"] > 100:
        failures.append("visible_ms: p95 above 100 ms")
    for pair, app in enumerate(rows, 1):
        def check(ok, resource):
            if not ok:
                failures.append(f"pair {pair}: {resource}")

        if scenario == "idle":
            check(not app["captures"], "idle capture")
            check(not app["bake_ms"], "idle bake")
        if scenario in ("transform", "room_transform"):
            for key in ("geometry", "image", "lightmap"):
                check(not app["streams"][key], key + " retransmission")
        if scenario == "reuse":
            check(not app["pages"], "unchanged lightmap")
        if scenario == "dirty":
            check(app["pages"] == [context["dirty_page"]], "wrong lightmap pages")
            for key, count in app["streams"].items():
                check(not count or key in ("lightmap", "bindings"), "extra stream " + key)
        if scenario == "heavy":
            for key in ("queue_depth", "queue_bytes", "cpu_bytes", "gpu_bytes"):
                check(app[key] <= context["limits"][key], "limit exceeded " + key)
            for key in ("picture_preserved", "cancel_ok"):
                check(app[key], key)
            check(max(app["frames_ms"]) <= 50, "frame above 50 ms")
    return failures


def summarize(raw, context, name):
    rows = {side: [r["sample"]["apps"][name] for r in raw if r["side"] == side and r["pair"]]
            for side in SIDES}
    summary = {}
    for side in SIDES:
        series = [metrics(app, context) for app in rows[side]]
        summary[side] = {key: stats([s[key] for s in series]) for key in series[0]}
        summary[side]["frame_ms"] = stats([x for app in rows[side] for x in app["frames_ms"]])
    changes = {}
    for key, old in summary["baseline"].items():
        new = summary["candidate"][key]
        changes[key] = {stat: new[stat] - old[stat] for stat in old}
        delta = changes[key]["median"]
        changes[key]["direction"] = "higher" if delta > 0 else "lower" if delta < 0 else "unchanged"
    return {"summary": summary, "change": changes,
            "violations": violations(context, rows["candidate"], summary)}


def collect(command, pairs, synthetic):
    raw, revisions = [], {}
    reference = None
    for pair in range(pairs + 1):
        for side in (SIDES if pair % 2 else reversed(SIDES)):
            request = {"side": side, "pair": pair}
            process = subprocess.run(command, input=json.dumps(request).encode(),
                                     stdout=subprocess.PIPE, check=True)
            sample = json.loads(process.stdout, object_pairs_hook=unique)
            require(synthetic or sample.get("synthetic", False) is False,
                    "synthetic driver requires --synthetic")
            revision = label(sample["revision"])
            require(revisions.setdefault(side, revision) == revision, "revision drift")
            context = sample["context"]
            for key in ("hardware", "scene", "path", "input"):
                label(context[key])
            require(context["cache"] in ("cold", "warm"), "unknown cache state")
            require(context["scenario"] in SCENARIOS, "unknown scenario")
            if context["scenario"] == "dirty":
                label(context["dirty_page"])
            apps = sample["apps"]
            require(isinstance(apps, dict) and apps, "no applications")
            shape = {}
            for name, app in apps.items():
                try:
                    shape[label(name)] = (label(app["profile"]), sorted(metrics(app, context)))
                except (ValueError, TypeError, KeyError) as error:
                    raise ValueError(f"{side} pair {pair} {name}: {error}") from error
            signature = json.dumps([context, shape], sort_keys=True, allow_nan=False)
            if reference is None:
                reference = signature
            require(reference == signature, f"unmatched context or counters: {side} pair {pair}")
            raw.append(dict(request, sample=sample))
    require(revisions["baseline"] != revisions["candidate"], "identical revisions")
    return {"schema": 1, "synthetic": synthetic, "raw": raw, "revisions": revisions,
            "apps": {name: summarize(raw, context, name) for name in apps}}


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    mode = parser.add_mutually_exclusive_group(required=True)
    mode.add_argument("--synthetic", action="store_true")
    mode.add_argument("--hub-slot")
    parser.add_argument("--pairs", type=int, default=5)
    parser.add_argument("driver", nargs=argparse.REMAINDER)
    args = parser.parse_args()
    command = args.driver[1:] if args.driver[:1] == ["--"] else args.driver
    if args.pairs < 5 or not command or not (args.synthetic or args.hub_slot.strip()):
        parser.error("need a driver, at least five pairs and a valid mode")
    try:
        with socket.socket() as lock:
            if hasattr(socket, "SO_EXCLUSIVEADDRUSE"):
                lock.setsockopt(socket.SOL_SOCKET, socket.SO_EXCLUSIVEADDRUSE, 1)
            try:
                lock.bind(("127.0.0.1", 49128))
            except OSError as error:
                raise ValueError("measurement slot busy or unavailable") from error
            report = collect(command, args.pairs, args.synthetic)
            report["hub_slot"] = args.hub_slot
            print(json.dumps(report, allow_nan=False))
            return int(any(app["violations"] for app in report["apps"].values()))
    except (ValueError, KeyError, TypeError, OSError, OverflowError,
            subprocess.CalledProcessError) as error:
        parser.error(str(error))


if __name__ == "__main__":
    sys.exit(main())
