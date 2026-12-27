#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Merge local Blendity 1.2.6 Live Link observations from one host."""

import argparse
from collections import defaultdict
import json
from pathlib import Path
import sys
from time import monotonic_ns


KEY_FIELDS = ("run", "destination", "epoch", "object", "edit")
POSITIVE_FIELDS = ("run", "epoch", "object", "edit", "revision")
FIELDS = {*POSITIVE_FIELDS, "v", "destination", "kind", "stage", "ns", "bytes"}
DESTINATIONS = ("unity", "unreal", "godot", "blender")
KINDS = ("transform", "mesh", "material", "delete", "complex", "texture")
FINAL_STAGES = ("transfer", "applied", "rendered")
PREVIEW_STAGES = ("preview_transfer", "preview_applied", "preview_rendered")
STAGES = ("input", "release", *FINAL_STAGES, *PREVIEW_STAGES)
UINT64_MAX = (1 << 64) - 1


def _validate(event):
    if type(event) is not dict or event.keys() != FIELDS:
        raise ValueError("invalid observation fields")
    if type(event["v"]) is not int or event["v"] != 1:
        raise ValueError("unsupported observation version")
    for key in (*POSITIVE_FIELDS, "ns", "bytes"):
        value = event[key]
        minimum = int(key in POSITIVE_FIELDS)
        if type(value) is not int or not minimum <= value <= UINT64_MAX:
            raise ValueError(f"invalid observation {key}")
    for key, choices in (("destination", DESTINATIONS), ("kind", KINDS), ("stage", STAGES)):
        if type(event[key]) is not str or event[key] not in choices:
            raise ValueError(f"invalid observation {key}")
    if event["bytes"] and event["stage"] not in ("transfer", "preview_transfer"):
        raise ValueError("bytes require a transfer observation")


def stamp(*, run, epoch, destination, object, edit, revision, kind, stage, bytes=0, ns=None):
    """Return one validated observation, using the host clock when ns is omitted."""
    event = dict(v=1, run=run, epoch=epoch, destination=destination, object=object,
                 edit=edit, revision=revision, kind=kind, stage=stage,
                 ns=monotonic_ns() if ns is None else ns, bytes=bytes)
    _validate(event)
    return event


def _ordered(stages, names):
    times = [stages[name]["ns"] for name in names]
    if times != sorted(times):
        raise ValueError("observation clock order reversed")


def _edit_summary(stages):
    if len({event["kind"] for event in stages.values()}) != 1:
        raise ValueError("conflicting observation kinds")
    if "input" not in stages:
        raise ValueError("missing input observation")
    start = stages["input"]
    kind = start["kind"]
    release = kind == "complex"
    preview = not stages.keys().isdisjoint(PREVIEW_STAGES)
    required = {"input", *FINAL_STAGES}
    if release:
        required.add("release")
    if preview:
        if kind not in ("complex", "texture"):
            raise ValueError("preview requires a complex or texture edit")
        required.update(PREVIEW_STAGES)
    if stages.keys() != required:
        raise ValueError("missing or unexpected edit stages")

    initial = start["revision"]
    final = stages["applied"]["revision"]
    can_advance = release and preview
    if final < initial or (not can_advance and final != initial):
        raise ValueError("invalid final revision")
    final_names = ("release", *FINAL_STAGES) if release else FINAL_STAGES
    if any(stages[name]["revision"] != final for name in final_names):
        raise ValueError("conflicting final revisions")
    _ordered(stages, ("input", *final_names))

    final_ns = stages["rendered"]["ns"] - start["ns"]
    preview_ns = None
    sent_bytes = stages["transfer"]["bytes"]
    if preview:
        if any(stages[name]["revision"] != initial for name in PREVIEW_STAGES):
            raise ValueError("conflicting preview revisions")
        _ordered(stages, ("input", *PREVIEW_STAGES))
        if release and stages["preview_transfer"]["ns"] > stages["release"]["ns"]:
            raise ValueError("preview transfer follows release")
        preview_rendered = stages["preview_rendered"]["ns"]
        if preview_rendered >= stages["applied"]["ns"]:
            raise ValueError("preview frame must precede final apply")
        preview_ns = preview_rendered - start["ns"]
        sent_bytes += stages["preview_transfer"]["bytes"]

    return {
        **{key: start[key] for key in KEY_FIELDS},
        "revision": final,
        "kind": kind,
        "bytes": sent_bytes,
        "first_ns": final_ns if preview_ns is None else preview_ns,
        "final_ns": final_ns,
        "after_release_ns": stages["rendered"]["ns"] - stages["release"]["ns"] if release else None,
        "preview_ns": preview_ns,
    }


def check_receiver_epochs(history):
    """Check one run and destination, ordered by timestamp then epoch."""
    epoch_seen = 0
    for _, epoch, *_ in history:
        if epoch < epoch_seen:
            raise ValueError("stale receiver epoch")
        epoch_seen = epoch


def _validate_history(groups):
    histories = defaultdict(list)
    steps = ("input", *PREVIEW_STAGES, "release", *FINAL_STAGES)
    for (run, destination, epoch, alias, edit), stages in groups.items():
        for order, name in enumerate(steps):
            if name in stages:
                event = stages[name]
                histories[run, destination].append(
                    (event["ns"], epoch, edit, order, alias, event["revision"], name)
                )
    for history in histories.values():
        # Ties use the producer's epoch and edit, then intra-edit stage order.
        history.sort()
        check_receiver_epochs(history)
        displayed = {}
        for _, epoch, edit, _, alias, revision, name in history:
            preview = name.startswith("preview_")
            current = (revision, epoch, edit, preview)
            previous = displayed.get(alias)
            if name in ("rendered", "preview_rendered"):
                if current != previous:
                    raise ValueError("stale rendered revision")
                continue
            if name in ("transfer", "preview_transfer", "release"):
                continue

            promotes_preview = name == "applied" and previous == (revision, epoch, edit, True)
            if previous is not None and revision <= previous[0] and not promotes_preview:
                raise ValueError("stale or reused revision")
            if name != "input":
                displayed[alias] = current


def summarize(events):
    """Validate completed edits and return deterministic per-edit latency rows."""
    groups = defaultdict(dict)
    for event in events:
        _validate(event)
        stages = groups[tuple(event[key] for key in KEY_FIELDS)]
        stage = event["stage"]
        if stage in stages:
            raise ValueError("duplicate edit stage")
        stages[stage] = event
    if not groups:
        raise ValueError("no observations")

    rows = [_edit_summary(stages) for _, stages in sorted(groups.items())]
    _validate_history(groups)
    return rows


def _unique_fields(pairs):
    fields = {}
    for key, value in pairs:
        if key in fields:
            raise ValueError("duplicate observation field")
        fields[key] = value
    return fields


def _invalid_constant(_value):
    raise ValueError("invalid JSON constant")


def _read_events(paths):
    for path in paths:
        try:
            with path.open("rb") as stream:
                for line_number, line in enumerate(stream, start=1):
                    try:
                        yield json.loads(line.decode("utf-8"), object_pairs_hook=_unique_fields,
                                         parse_constant=_invalid_constant)
                    except (ValueError, RecursionError):
                        raise ValueError(f"invalid JSON observation at line {line_number}") from None
        except OSError:
            raise ValueError("observation file unreadable") from None


class _ArgumentParser(argparse.ArgumentParser):
    def error(self, message):
        super().error("invalid arguments; see --help")


def main(argv=None):
    parser = _ArgumentParser(description=__doc__)
    parser.add_argument("files", nargs="+", metavar="JSONL", type=Path)
    args = parser.parse_args(argv)
    try:
        result = summarize(_read_events(args.files))
    except ValueError as exc:
        print(f"Trace check failed: {exc}", file=sys.stderr)
        return 1
    print(json.dumps(result, indent=2, sort_keys=True))
    return 0


if __name__ == "__main__":
    sys.exit(main())
