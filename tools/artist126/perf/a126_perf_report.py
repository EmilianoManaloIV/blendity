#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Read-only analysis of Blendity Live Link load and visible frame latency."""

import argparse
from collections import defaultdict
import json
from pathlib import Path
import re
from statistics import median
import sys

from a126_perf_plan import (
    CACHES, DESTINATIONS, MIN_UPLOAD_BYTES, PROFILES, SLOW_INTERVAL_MS, TIERS, UPLOAD_SOURCE_BYTES,
    WORKLOADS, build_plan, cell_key, destinations,
)
from a126_perf_trace import PREVIEW, check_edit, integer, validate_event

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "metrics"))
from a126_baseline_trace import check_receiver_epochs


# Transform has a proposed 16–33 ms range; only its upper bound counts as a miss.
# The other matrix targets are strict upper bounds.
TARGET_NS = {
    "transform": 33_000_000,
    "mesh": 50_000_000,
    "material": 100_000_000,
    "delete": 100_000_000,
    "complex_preview": 100_000_000,
    "texture_preview": 250_000_000,
    "complex_final": 500_000_000,
}
RESOURCE_FIELDS = ("cpu_ns", "gpu_ns", "peak_memory_bytes", "file_bytes", "missed_frames")
COMPARISON_FIELDS = ("device", "fixture", "workload_size", "versions", "settings")


def require(condition, message):
    if not condition:
        raise ValueError(message)


def object_with_fields(value, fields, label):
    require(isinstance(value, dict) and value.keys() == set(fields),
            f"{label} requires exactly: {', '.join(fields)}")
    return value


def text(value):
    return isinstance(value, str) and bool(value.strip())


def digest(value):
    return isinstance(value, str) and re.fullmatch(r"[0-9a-f]{64}", value) is not None


def check_metadata(row):
    object_with_fields(row, ("profile", "tier", "cache", "workload", "topology", "slow",
                             "evidence", *COMPARISON_FIELDS, "profile_settings",
                             "edits", "resources", "final", "interruption", "slow_interval_ms"), "run metadata")
    require(row["profile"] in PROFILES and row["tier"] in TIERS and row["cache"] in CACHES,
            "unknown profile, tier or cache")
    require(isinstance(row["workload"], str) and row["workload"] in WORKLOADS,
            "unknown workload")
    require(row["topology"] in (*DESTINATIONS, "all"), "unknown topology")
    peers = destinations(row["topology"])
    require(row["slow"] is None or row["slow"] in peers, "slow destination is disconnected")
    interval = 0 if row["slow"] is None else SLOW_INTERVAL_MS
    require(integer(row["slow_interval_ms"], interval, interval), "invalid slow apply interval")
    require(row["evidence"] in ("fixture", "partial", "live"), "unknown evidence type")
    for field in ("device", "fixture", "workload_size", "settings", "profile_settings"):
        require(text(row[field]), f"missing {field}")
    if row["workload"] in ("upload", "interrupted"):
        require(row["workload_size"] == str(UPLOAD_SOURCE_BYTES), "expected 4096-square RGBA upload")

    object_with_fields(row["versions"], ("blendity", *peers), "versions")
    require(all(text(value) for value in row["versions"].values()), "invalid build or bridge version")

    actions = [action for action, _, _ in WORKLOADS[row["workload"]]]
    object_with_fields(row["edits"], actions, "expected logical edits")
    require(all(isinstance(pair, list) and len(pair) == 2
                and all(integer(item, 1) for item in pair) for pair in row["edits"].values()),
            "each expected edit must be [object, edit] with positive integers")
    require(len({tuple(pair) for pair in row["edits"].values()}) == len(actions),
            "one trace edit is assigned to multiple actions")

    object_with_fields(row["resources"], ("sender", *peers), "resource samples")
    for name, counters in row["resources"].items():
        object_with_fields(counters, RESOURCE_FIELDS, f"{name} resource counters")
        require(all(integer(value) for value in counters.values()), "invalid resource counter")

    object_with_fields(row["final"], peers, "final destination readbacks")
    if row["workload"] != "interrupted":
        require(row["interruption"] is None, "unexpected interruption")


def newest_finals(edits, issues):
    finals = {}
    for (obj, _), stages, revision in sorted(edits, key=lambda item: item[1]["input"]["ns"]):
        before = finals.get(obj)
        if before and (revision <= before["revision"] or stages["rendered"]["ns"] < before["ns"]
                       or stages["input"]["epoch"] < before["epoch"]):
            issues.append(f"stale final for object {obj}")
        finals[obj] = dict(revision=revision, ns=stages["rendered"]["ns"],
                           epoch=stages["input"]["epoch"])
    return finals


def check_finals(readbacks, expected, issues):
    require(isinstance(readbacks, list), "final readbacks must be an array")
    read_ids = set()
    for row in readbacks:
        object_with_fields(row, ("object", "revision", "ns", "expected_digest", "observed_digest",
                                 "method"), "final readback")
        obj = row["object"]
        require(integer(obj, 1) and obj not in read_ids, "invalid or duplicate readback object")
        require(integer(row["revision"], 1) and integer(row["ns"]),
                "invalid readback revision or timestamp")
        require(digest(row["expected_digest"]) and digest(row["observed_digest"])
                and text(row["method"]), "invalid final content evidence")
        read_ids.add(obj)
        final = expected.get(obj)
        if (final is None or row["revision"] != final["revision"] or row["ns"] < final["ns"]
                or row["expected_digest"] != row["observed_digest"]):
            issues.append(f"final readback mismatch for object {obj}")
    if missing := expected.keys() - read_ids:
        issues.append(f"missing final readbacks for {', '.join(map(str, sorted(missing)))}")


def check_capture_actions(row, peer, actions, issues):
    workload = row["workload"]
    if workload in ("upload", "interrupted") and "upload" in actions:
        transfer = actions["upload"]
        start = transfer["transfer"]["ns"]
        finish = transfer["applied"]["ns"]
        for action, stages in actions.items():
            if action != "upload" and not start <= stages["input"]["ns"] < finish:
                issues.append(f"{action} occurred outside the upload window")
            if "release" in stages and not start <= stages["release"]["ns"] < finish:
                issues.append(f"{action} release occurred outside the upload window")
    if workload != "interrupted":
        return
    if row["interruption"] is None:
        issues.append("missing cancellation evidence")
        return

    cancel = object_with_fields(row["interruption"], ("object", "edit", "input_ns", "cancel_ns",
                                                        "expected_digest", "observed"), "cancellation")
    require(integer(cancel["object"], 1) and integer(cancel["edit"], 1)
            and integer(cancel["input_ns"]) and integer(cancel["cancel_ns"])
            and digest(cancel["expected_digest"]), "invalid cancellation evidence")
    peers = destinations(row["topology"])
    object_with_fields(cancel["observed"], peers, "cancellation readbacks")
    observed = object_with_fields(cancel["observed"][peer], ("ns", "digest", "method"),
                                  "cancellation readback")
    require(integer(observed["ns"]) and digest(observed["digest"]) and text(observed["method"]),
            "invalid cancellation readback")
    if "upload" in actions and "complex" in actions:
        upload = actions["upload"]
        start = upload["transfer"]["ns"]
        replacement = actions["complex"]["input"]
        if (not start <= cancel["input_ns"] < cancel["cancel_ns"] <= observed["ns"]
                < replacement["ns"] < upload["applied"]["ns"]
                or cancel["object"] != replacement["object"]
                or observed["digest"] != cancel["expected_digest"]
                or [cancel["object"], cancel["edit"]] in row["edits"].values()):
            issues.append("cancelled edit was not restored before the replacement edit")


def durations(stages):
    def elapsed(first, last):
        return stages[last]["ns"] - stages[first]["ns"]

    kind = stages["input"]["kind"]
    first = elapsed("input", "rendered")
    values = {"first_" + kind: first}
    if kind == "complex":
        values["complex_final"] = elapsed("release", "rendered")
    if kind == "texture":
        values["texture_final"] = first
    if all(stage in stages for stage in PREVIEW):
        preview = elapsed("input", "preview_rendered")
        values[kind + "_preview"] = preview
        values["first_" + kind] = min(first, preview)
    return values


def distribution(name, samples):
    ordered = sorted(samples)
    target = TARGET_NS.get(name.removeprefix("first_"))
    misses = None
    if target is not None:
        misses = sum(sample > target if name == "first_transform" else sample >= target
                     for sample in ordered)
    return dict(samples=len(samples), median_ns=median(ordered),
                p95_ns=ordered[(95 * len(ordered) + 99) // 100 - 1], worst_ns=ordered[-1],
                target_ns=target, target_misses=misses)


def summarize_peer(row, peer, groups):
    kinds = {action: kind for action, kind, _ in WORKLOADS[row["workload"]]}
    action_by_edit = {tuple(pair): action for action, pair in row["edits"].items()}
    issues, complete, actions = [], [], {}
    samples = defaultdict(list)
    total_bytes = 0
    # Include incomplete edits too. A reconnect invalidates later callbacks on every alias.
    history = sorted((event["ns"], event["epoch"])
                     for stages in groups.values() for event in stages.values())
    try:
        check_receiver_epochs(history)
    except ValueError as error:
        issues.append(str(error))
    for pair, stages in sorted(groups.items()):
        action = action_by_edit.get(pair)
        if action is None:
            issues.append(f"unexpected edit {pair}")
            continue
        try:
            revision = check_edit(stages, kinds[action])
        except ValueError as error:
            issues.append(f"{action}: {error}")
            continue
        actions[action] = stages
        complete.append((pair, stages, revision))
        for name, value in durations(stages).items():
            samples[name].append(value)
        total_bytes += stages["transfer"]["bytes"]
        if "preview_transfer" in stages:
            total_bytes += stages["preview_transfer"]["bytes"]
        if kinds[action] in ("complex", "texture") and "preview_rendered" not in stages:
            issues.append(f"{action}: missing required preview frame")
    if missing := kinds.keys() - actions.keys():
        issues.append(f"missing complete actions: {', '.join(sorted(missing))}")
    check_capture_actions(row, peer, actions, issues)
    if "upload" in actions and actions["upload"]["transfer"]["bytes"] < MIN_UPLOAD_BYTES:
        issues.append("final upload payload is smaller than the load fixture minimum")
    if row["slow"] == peer:
        slow_ns = SLOW_INTERVAL_MS * 1_000_000
        for action, stages in actions.items():
            if stages["applied"]["ns"] - stages["transfer"]["ns"] < slow_ns:
                issues.append(f"{action}: slow consumer delay was not observed")
            if "preview_applied" in stages:
                preview_delay = stages["preview_applied"]["ns"] - stages["preview_transfer"]["ns"]
                if preview_delay < slow_ns:
                    issues.append(f"{action}: slow preview consumer delay was not observed")
        applied = sorted(stages[stage]["ns"] for stages in actions.values()
                         for stage in ("preview_applied", "applied") if stage in stages)
        if any(second - first < slow_ns
               for first, second in zip(applied, applied[1:])):
            issues.append("slow apply cadence was not observed")
    finals = newest_finals(complete, issues)
    check_finals(row["final"][peer], finals, issues)
    return dict(issues=issues, transferred_bytes=total_bytes, resources=row["resources"][peer],
                expected_final=finals, observed_final=row["final"][peer],
                latency={name: distribution(name, samples[name]) for name in sorted(samples)}), actions, samples


def check_same_inputs(actions_by_peer):
    inputs = {}
    issues = []
    for peer, actions in actions_by_peer.items():
        for action, stages in actions.items():
            first = stages["input"]
            final = stages["rendered"]
            identity = first["ns"], first["revision"], final["revision"]
            if inputs.setdefault(action, identity) != identity:
                issues.append(f"{peer}: {action} does not match the shared input and final revision")
            if first["kind"] == "complex":
                release = stages["release"]["ns"]
                if inputs.setdefault((action, "release"), release) != release:
                    issues.append(f"{peer}: {action} does not match the shared release")
    return issues


def grouped_events(events, manifest):
    grouped = defaultdict(lambda: defaultdict(lambda: defaultdict(dict)))
    for event in events:
        validate_event(event, DESTINATIONS)
        run, peer, obj, edit = (event[key] for key in ("run", "destination", "object", "edit"))
        require(run in manifest, f"trace event for unknown run {run}")
        require(peer in destinations(manifest[run]["topology"]), f"run {run} has unexpected {peer} trace")
        stages = grouped[run][peer][(obj, edit)]
        require(event["stage"] not in stages, f"run {run}, {peer}: duplicate stage for {(obj, edit)}")
        if stages:
            require(next(iter(stages.values()))["epoch"] == event["epoch"],
                    f"run {run}, {peer}: edit spans reconnect epochs")
        stages[event["stage"]] = event
    return grouped


def comparison_key(row):
    # Qualification differs by receiver topology, never across them.
    return (*cell_key(row)[1:], json.dumps({field: row[field] for field in COMPARISON_FIELDS},
                                          sort_keys=True))


def combined_latency(raw_samples, selected):
    pooled = defaultdict(lambda: defaultdict(list))
    for run in selected:
        for peer, samples in raw_samples[run].items():
            for name, durations_ns in samples.items():
                pooled[peer][name].extend(durations_ns)
    return {peer: {name: distribution(name, samples) for name, samples in sorted(rows.items())}
            for peer, rows in pooled.items()}


def check_candidate_identity(rows):
    tiers_by_device = defaultdict(set)
    packages_by_receiver = defaultdict(set)
    for row in rows:
        tiers_by_device[row["device"].strip()].add(row["tier"])
        for peer in destinations(row["topology"]):
            packages_by_receiver[peer].add(row["versions"][peer].strip())
    issues = [f"device {device!r} was used for both hardware tiers"
              for device, tiers in sorted(tiers_by_device.items()) if len(tiers) > 1]
    for peer, packages in sorted(packages_by_receiver.items()):
        if len(packages) > 1:
            issues.append(f"{peer} receiver package varies across cells: {', '.join(sorted(packages))}")
    return issues


def report(manifest, events):
    object_with_fields(manifest, ("v", "runs"), "manifest")
    require(integer(manifest["v"], 1, 1) and isinstance(manifest["runs"], dict) and manifest["runs"],
            "invalid manifest version or run index")
    runs = {}
    for key, row in manifest["runs"].items():
        require(isinstance(key, str) and re.fullmatch(r"[1-9][0-9]*", key) is not None,
                "invalid run ID")
        try:
            check_metadata(row)
        except ValueError as error:
            raise ValueError(f"run {key}: {error}") from error
        run = int(key)
        require(integer(run, 1), "run ID exceeds uint64")
        runs[run] = row

    grouped = grouped_events(events, runs)
    run_reports = []
    compared = defaultdict(lambda: defaultdict(list))
    raw_samples = {}
    live_by_candidate = defaultdict(list)
    for run, row in sorted(runs.items()):
        peers, actions, raw_samples[run] = {}, {}, {}
        for peer in destinations(row["topology"]):
            try:
                peers[peer], actions[peer], raw_samples[run][peer] = summarize_peer(row, peer, grouped[run][peer])
            except ValueError as error:
                raise ValueError(f"run {run}, {peer}: {error}") from error
        issues = check_same_inputs(actions)
        verified = not issues and all(not details["issues"] for details in peers.values())
        evidence = row["evidence"] if verified else "partial"
        result = dict(run=run, capture=row["evidence"], evidence=evidence, verified=verified,
                      cell=dict(zip(("profile", "tier", "cache", "workload", "topology", "slow"), cell_key(row))),
                      provenance={name: row[name] for name in (*COMPARISON_FIELDS, "profile_settings")},
                      issues=issues, sender_resources=row["resources"]["sender"], destinations=peers)
        run_reports.append(result)
        if evidence == "live":
            compared[comparison_key(row)][row["profile"]].append(run)
            live_by_candidate[row["versions"]["blendity"]].append(row)

    comparisons = []
    comparable_runs = set()
    for profiles in compared.values():
        missing = [profile for profile in PROFILES if profile not in profiles]
        latency_by_profile = {}
        for profile, group in profiles.items():
            by_settings = defaultdict(list)
            for run in group:
                by_settings[runs[run]["profile_settings"]].append(run)
            latency_by_profile[profile] = [
                dict(profile_settings=settings, runs=selected,
                     destinations=combined_latency(raw_samples, selected))
                for settings, selected in sorted(by_settings.items())
            ]
        comparisons.append(dict(runs_by_profile=dict(profiles), missing_profiles=missing,
                                latency_by_profile=latency_by_profile))
        if not missing:
            for group in profiles.values():
                comparable_runs.update(group)
    by_candidate = defaultdict(set)
    for run in comparable_runs:
        row = runs[run]
        by_candidate[row["versions"]["blendity"]].add(cell_key(row))
    candidates = {row["versions"]["blendity"] for row in runs.values() if row["evidence"] == "live"}
    plan = build_plan()["cells"]
    coverage = {}
    for candidate in sorted(candidates):
        matched = by_candidate[candidate]
        coverage[candidate] = dict(matched_live_cells=len(matched),
                                   qualification_issues=check_candidate_identity(live_by_candidate[candidate]),
                                   missing_cells=[cell for cell in plan if cell_key(cell) not in matched])
    matched = by_candidate[next(iter(candidates))] if len(candidates) == 1 else set()
    missing = [cell for cell in plan if cell_key(cell) not in matched]
    qualification_issues = [issue for candidate in coverage.values()
                            for issue in candidate["qualification_issues"]]
    if len(candidates) > 1:
        qualification_issues.append("live evidence mixes Blendity candidates")
    complete = not missing and not qualification_issues and all(
        result["evidence"] == "live" for result in run_reports)
    return dict(v=1, runs=run_reports, comparisons=comparisons, coverage_by_candidate=coverage,
                qualification_issues=qualification_issues,
                required_cells=len(plan), matched_live_cells=len(matched),
                missing_cells=missing, complete=complete)


def unique_fields(pairs):
    result = {}
    for key, value in pairs:
        require(key not in result, f"duplicate JSON field {key}")
        result[key] = value
    return result


def reject_constant(value):
    raise ValueError(f"invalid JSON number {value}")


def parse_json(source):
    return json.loads(source, object_pairs_hook=unique_fields, parse_constant=reject_constant)


def load_events(paths):
    for path in paths:
        with path.open(encoding="utf-8") as stream:
            for number, line in enumerate(stream, start=1):
                if line.strip():
                    try:
                        yield parse_json(line)
                    except ValueError as error:
                        raise ValueError(f"{path}:{number}: {error}") from error


def main(argv=None):
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("manifest", type=Path, nargs="?")
    parser.add_argument("events", type=Path, nargs="*")
    parser.add_argument("--plan", action="store_true", help="emit the required capture matrix")
    parser.add_argument("--require-live", action="store_true", help="fail on missing matched live cells")
    args = parser.parse_args(argv)
    if args.plan:
        if args.manifest or args.events or args.require_live:
            parser.error("--plan takes no capture arguments")
        print(json.dumps(build_plan(), indent=2))
        return 0
    if not args.manifest or not args.events:
        parser.error("supply a manifest and one or more v1 JSONL trace files")
    try:
        summary = report(parse_json(args.manifest.read_text(encoding="utf-8")), load_events(args.events))
    except (OSError, ValueError) as error:
        print(f"perf report: {error}", file=sys.stderr)
        return 2
    print(json.dumps(summary, indent=2))
    if any(not result["verified"] for result in summary["runs"]):
        return 1
    return int(args.require_live and not summary["complete"])


if __name__ == "__main__":
    sys.exit(main())
