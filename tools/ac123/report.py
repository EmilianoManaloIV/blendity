# SPDX-License-Identifier: GPL-2.0-or-later
"""Check Hub evidence for one Auto Colliders candidate without publishing."""
import argparse
import hashlib
import json
from pathlib import Path
import re
import sys


ARTIFACTS = (
    "Blendity-Setup-1.2.3.exe", "Blendity-1.2.3-x86_64.AppImage",
    "Blendity-1.2.3-macos.dmg", "blendity-1.2.3-linux-x86_64.tar.gz",
    "blendity-libs-windows-1.2.3.zip", "blendity-libs-linux-1.2.3.tar.gz",
    "blendity-libs-macos-1.2.3.tar.gz", "Blendity-Architecture.pdf",
    "Blendity-User-Guide.pdf",
)
PAIRS = ["%04d" % n for n in range(932, 971)] + ["joined"]


def checklist(sha):
    checks = {}

    def add(name, *fields):
        checks[name] = dict(status="pending", revision=sha, evidence="", reason="",
                            **dict.fromkeys(fields, ""))

    for task in PAIRS:
        for role in ("test", "review"):
            add(task + "." + role, "actor", "candidate")
    for system in ("windows", "linux", "macos"):
        for step in ("clean-full", "clean-fallback", "package", "install", "upgrade", "rollback"):
            add(system + "." + step, "build", "device")
    for name in ("ci", "0967.geometry", "0967.editing", "0967.jolt", "0967.fallback",
                 "0968.stress", "0969.manual", "0969.first-use"):
        add(name, "build", "device")
    add("0968.comparison", "build", "device", "baseline", "disposition")
    for engine in ("unity2022", "unity6", "godot", "unreal", "blender-metadata"):
        add("0967." + engine, "build", "device", "bridge_version")
    for filename in ARTIFACTS:
        add(filename, "sha256")
    return {"revision": sha, "checks": checks}


def unique(pairs):
    result = {}
    for key, value in pairs:
        if key in result:
            raise ValueError("duplicate key " + key)
        result[key] = value
    return result


def commit(value):
    return isinstance(value, str) and re.fullmatch("[0-9a-f]{40}", value) and value != "0" * 40


def digest(path):
    h = hashlib.sha256()
    with path.open("rb") as stream:
        for block in iter(lambda: stream.read(1024 * 1024), b""):
            h.update(block)
        if not stream.tell():
            raise ValueError("empty artifact")
    return h.hexdigest()


def problems(name, row, template, folder):
    if not isinstance(row, dict):
        yield "missing or invalid check"
        return
    status = row.get("status")
    if status != "pass":
        yield f"{status!r} {row.get('reason', '')} [{row.get('evidence', '')}]"
    if row.keys() != template.keys() or not all(isinstance(v, str) for v in row.values()):
        yield "invalid fields"
        return
    if row["revision"] != template["revision"]:
        yield "stale revision"
    if status not in ("pass", "fail", "skipped", "pending"):
        yield "invalid status"
    if status in ("skipped", "fail") and not row["reason"].strip():
        yield "missing reason"
    if status == "fail" and not row["evidence"].strip():
        yield "missing failure evidence"
    if status != "pass":
        return
    for field, value in row.items():
        if field != "reason" and not value.strip():
            yield "missing " + field
    if "candidate" in row and not commit(row["candidate"]):
        yield "invalid reviewed commit"
    if name.startswith("joined.") and row["candidate"] != template["revision"]:
        yield "wrong joined candidate"
    if name in ARTIFACTS:
        try:
            if digest(folder / name) != row["sha256"]:
                yield "SHA256 mismatch"
        except (OSError, ValueError) as exc:
            yield str(exc)


def validate(data, sha, folder):
    expected = checklist(sha)
    if not isinstance(data, dict) or not isinstance(data.get("checks"), dict):
        raise ValueError("expected checks object")
    if data.keys() != expected.keys() or data.get("revision") != sha:
        yield "invalid report fields or candidate revision"
    rows = data["checks"]
    for name in sorted(rows.keys() - expected["checks"].keys()):
        yield f"unexpected check {name}: {rows[name]!r}"
    for name, template in expected["checks"].items():
        for error in problems(name, rows.get(name), template, folder):
            yield f"{name}: {error}"
    for task in PAIRS:
        pair = [rows.get(task + "." + role) for role in ("test", "review")]
        if all(isinstance(row, dict) and row.get("status") == "pass" for row in pair):
            test, review = pair
            if test.get("candidate") != review.get("candidate"):
                yield task + ": test and review cover different commits"
            if str(test.get("actor")).strip().casefold() == str(review.get("actor")).strip().casefold():
                yield task + ": independent reviewer required"


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("report", type=Path, nargs="?")
    parser.add_argument("--init", metavar="SHA")
    parser.add_argument("--revision", metavar="SHA")
    parser.add_argument("--artifacts", type=Path)
    args = parser.parse_args()
    if args.init is not None:
        if args.report or args.revision is not None or args.artifacts or not commit(args.init):
            parser.error("use --init FULL_SHA alone")
        print(json.dumps(checklist(args.init), indent=2))
        return 0
    if not args.report or not commit(args.revision):
        parser.error("supply REPORT --revision FULL_SHA")
    try:
        data = json.loads(args.report.read_text(encoding="utf-8-sig"), object_pairs_hook=unique)
        errors = list(validate(data, args.revision, args.artifacts or args.report.parent))
    except (OSError, ValueError, RecursionError) as exc:
        print("Invalid report:", exc, file=sys.stderr)
        return 2
    print(args.revision, "BLOCKED" if errors else "Evidence checklist complete")
    for error in errors:
        print(error)
    return int(bool(errors))


if __name__ == "__main__":
    sys.exit(main())
