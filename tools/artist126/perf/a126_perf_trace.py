# SPDX-License-Identifier: GPL-2.0-or-later
"""Validate 007's v1 records and expose timing and identity to the matrix check."""

MAIN = ("input", "transfer", "applied", "rendered")
PREVIEW = ("preview_transfer", "preview_applied", "preview_rendered")
KINDS = ("transform", "mesh", "material", "delete", "complex", "texture")
STAGES = (*MAIN, *PREVIEW, "release")
EVENT_KEYS = {"v", "run", "epoch", "destination", "object", "edit", "revision",
              "kind", "stage", "ns", "bytes"}
UINT64_MAX = (1 << 64) - 1


def integer(value, minimum=0, maximum=UINT64_MAX):
    return type(value) is int and minimum <= value <= maximum


def validate_event(event, destinations):
    if not isinstance(event, dict) or event.keys() != EVENT_KEYS:
        raise ValueError("trace record must use exactly the 007 v1 fields")
    if not integer(event["v"], 1, 1):
        raise ValueError("unsupported trace version")
    for field in ("run", "epoch", "object", "edit", "revision"):
        if not integer(event[field], 1):
            raise ValueError(f"invalid trace {field}")
    if event["destination"] not in destinations or event["kind"] not in KINDS:
        raise ValueError("unknown trace destination or kind")
    stage = event["stage"]
    if stage not in STAGES or not integer(event["ns"]) or not integer(event["bytes"]):
        raise ValueError("invalid stage, timestamp or bytes")
    if stage not in ("transfer", "preview_transfer") and event["bytes"]:
        raise ValueError("only transfer stages carry bytes")


def before(stages, *sequence):
    times = [stages[stage]["ns"] for stage in sequence]
    if times != sorted(times):
        raise ValueError("trace stages out of timestamp order")


def check_edit(stages, kind):
    if missing := set(MAIN) - stages.keys():
        raise ValueError(f"missing stages: {', '.join(sorted(missing))}")
    if any(event["kind"] != kind for event in stages.values()):
        raise ValueError("trace kind changes within one edit")
    before(stages, *MAIN)
    first_revision = stages["input"]["revision"]
    final_revision = stages["rendered"]["revision"]
    if any(stages[stage]["revision"] != final_revision for stage in MAIN[1:]):
        raise ValueError("final stages disagree on revision")
    if kind == "complex":
        if "release" not in stages:
            raise ValueError("complex edit is missing release")
        before(stages, "input", "release", "transfer")
        if final_revision < first_revision or stages["release"]["revision"] != final_revision:
            raise ValueError("stale or mismatched release revision")
    elif "release" in stages or first_revision != final_revision:
        raise ValueError("unexpected release or revision change")
    preview = set(PREVIEW) & stages.keys()
    if preview:
        if kind not in ("complex", "texture") or preview != set(PREVIEW):
            raise ValueError("incomplete or unexpected preview")
        before(stages, "input", *PREVIEW)
        if stages["preview_rendered"]["ns"] >= stages["applied"]["ns"]:
            raise ValueError("preview frame must precede final apply")
        if kind == "complex":
            before(stages, "preview_transfer", "release")
        if any(stages[stage]["revision"] != first_revision for stage in PREVIEW):
            raise ValueError("preview stages disagree with input revision")
    return final_revision
