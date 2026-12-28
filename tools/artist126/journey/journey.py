# SPDX-License-Identifier: GPL-2.0-or-later
"""Generate and check evidence for the Blendity 1.2.6 artist journeys."""

import argparse
import hashlib
import json
from pathlib import Path
import re
import sys


PERSONAS = ("first_time_contributor", "experienced_artist")
REFERENCES = ("072_connected_git", "088_accessibility", "089_patterned_room")
TASKS = {
    "model": ("target_edit", "undo_redo", "other_surfaces_intact"),
    "commit": ("staged_bytes_exact", "unstaged_and_ignored_intact"),
    "recover_conflict": ("conflict_observed", "cancel_preserved_conflict", "both_versions_usable",
                         "resolution_fresh_status"),
    "reset_workspace": ("layout_changed", "layout_persisted",
                        "defaults_restored", "saved_room_reopens"),
}
OUTCOMES = ("pass", "fail", "cancelled", "blocked")


def artifact_template():
    return {"path": "", "sha256": ""}


def template():
    return {
        "version": 1,
        "revision": "",
        "references": {
            name: {"revision": "", **artifact_template()} for name in REFERENCES
        },
        "participants": {
            persona: {
                "code": "",
                "tasks": {
                    task: [{
                        "revision": "",
                        "outcome": "",
                        "observation": "",
                        "evidence": artifact_template(),
                        "checks": dict.fromkeys(checks),
                        "change": None,
                    }]
                    for task, checks in TASKS.items()
                },
            }
            for persona in PERSONAS
        },
    }


def require(condition, message):
    if not condition:
        raise ValueError(message)


def object_with_keys(value, keys, label):
    require(isinstance(value, dict) and set(value) == set(keys),
            f"{label}: expected keys {', '.join(keys)}")


def matches(pattern, value):
    return isinstance(value, str) and re.fullmatch(pattern, value) is not None


def text_present(value):
    return isinstance(value, str) and bool(value.strip())


def sha256(path):
    digest = hashlib.sha256()
    with path.open("rb") as stream:
        for block in iter(lambda: stream.read(1024 * 1024), b""):
            digest.update(block)
    return digest.hexdigest()


def check_artifact(item, root, label):
    require(isinstance(item, dict), f"{label}: expected evidence object")
    path_text = item.get("path")
    require(text_present(path_text), f"{label}: missing evidence path")
    relative = Path(path_text)
    require(not relative.anchor and ".." not in relative.parts,
            f"{label}: evidence path must be relative to the worksheet")
    path = (root / relative).resolve()
    require(root in path.parents and path.is_file() and path.stat().st_size > 0,
            f"{label}: evidence missing, empty or outside the worksheet directory")
    fingerprint = item.get("sha256")
    require(matches(r"[0-9a-f]{64}", fingerprint), f"{label}: invalid SHA-256")
    require(sha256(path) == fingerprint, f"{label}: evidence SHA-256 mismatch")
    return fingerprint


def check_attempt(row, checks, root, seen, remedies, previous, label):
    keys = ("revision", "outcome", "observation", "evidence", "checks", "change")
    object_with_keys(row, keys, label)
    require(matches(r"[0-9a-f]{40}", row["revision"]),
            f"{label}: expected full attempt revision")
    require(row["outcome"] in OUTCOMES, f"{label}: missing or invalid outcome")
    require(text_present(row["observation"]), f"{label}: missing observation")
    fingerprint = check_artifact(row["evidence"], root, label)
    require(fingerprint not in seen and fingerprint not in remedies, f"{label}: reused evidence")
    seen.add(fingerprint)
    object_with_keys(row["checks"], checks, f"{label} checks")
    for name, value in row["checks"].items():
        require(value is None or type(value) is bool, f"{label}: invalid {name}")
        if row["outcome"] == "pass":
            require(value is True, f"{label}: unconfirmed {name}")
    change = row["change"]
    if change is None:
        require(previous in (None, "pass"), f"{label}: retest needs a fix or remedy")
        return
    require(previous is not None, f"{label}: change has no preceding attempt")
    object_with_keys(change, ("summary", "evidence"), f"{label} change")
    require(text_present(change["summary"]), f"{label}: missing fix or remedy summary")
    fix = check_artifact(change["evidence"], root, f"{label} fix or remedy")
    require(fix not in seen, f"{label}: fix reuses observation or dependency evidence")
    remedies.add(fix)


def check_task(rows, task, root, revision, seen, remedies, label):
    require(isinstance(rows, list) and rows, f"{label}: no attempts")
    previous = None
    for number, row in enumerate(rows, 1):
        check_attempt(row, TASKS[task], root, seen, remedies, previous, f"{label} attempt {number}")
        previous = row["outcome"]
    require(previous == "pass", f"{label}: latest attempt is {previous}")
    require(rows[-1]["revision"] == revision, f"{label}: stale latest attempt")


def check(data, root, revision):
    object_with_keys(data, ("version", "revision", "references", "participants"),
                     "worksheet")
    require(type(data["version"]) is int and data["version"] == 1,
            "unsupported worksheet version")
    require(matches(r"[0-9a-f]{40}", revision) and data["revision"] == revision,
            "wrong joined revision")

    references = data["references"]
    object_with_keys(references, REFERENCES, "dependencies")
    seen = set()
    for name, reference in references.items():
        object_with_keys(reference, ("revision", "path", "sha256"), name)
        require(reference["revision"] == revision, f"{name}: stale dependency")
        fingerprint = check_artifact(reference, root, name)
        require(fingerprint not in seen, f"{name}: reused dependency evidence")
        seen.add(fingerprint)

    participants = data["participants"]
    object_with_keys(participants, PERSONAS, "participant coverage")
    codes = set()
    remedies = set()
    for persona, participant in participants.items():
        object_with_keys(participant, ("code", "tasks"), persona)
        code = participant["code"]
        require(matches(r"P[0-9]{2,6}", code) and code not in codes,
                f"{persona}: expected a distinct anonymous participant code (e.g. P01)")
        codes.add(code)
        tasks = participant["tasks"]
        object_with_keys(tasks, TASKS, f"{persona} tasks")
        for task, rows in tasks.items():
            check_task(rows, task, root, revision, seen, remedies, f"{persona} / {task}")


def unique_keys(pairs):
    value = dict(pairs)
    require(len(value) == len(pairs), "duplicate JSON key")
    return value


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    commands = parser.add_subparsers(dest="command", required=True)
    commands.add_parser("template", help="print an empty version 1 worksheet")
    verify = commands.add_parser("check", help="check a completed worksheet")
    verify.add_argument("worksheet", type=Path)
    verify.add_argument("--revision", required=True, help="full joined Git SHA")
    args = parser.parse_args()
    if args.command == "template":
        print(json.dumps(template(), indent=2))
        return 0

    try:
        worksheet = args.worksheet.resolve()
        data = json.loads(worksheet.read_text(encoding="utf-8-sig"),
                          object_pairs_hook=unique_keys)
        check(data, worksheet.parent, args.revision)
    except (OSError, ValueError, RuntimeError) as error:
        print(f"Incomplete or failed journey evidence / {error}", file=sys.stderr)
        return 1
    print("Both journeys have complete passing records. Independent review required.")
    return 0


if __name__ == "__main__":
    sys.exit(main())
