"""Generate and check operator observations for the joined Live Link editor."""
import argparse
import hashlib
import itertools
import json
from pathlib import Path
import re
import sys

THEMES = ("Dark", "Light", "Emiliano Light", "Emiliano Dark", "High Contrast")
# Expected observations are independent of the wording of translated controls.
STEPS = {
    "connect": "legacy connected without extension",
    "diagnose": "reason and remedy visible",
    "repair": "ready after reconnect",
    "compare": "reference and four labeled destinations",
    "rebake": "explicit start and progress",
    "cancel": "cancelled with previous picture retained",
    "reject": "same-field conflict kept local",
    "accept": "selected edits applied together",
    "undo": "one step restored original",
    "redo": "one step restored batch",
    "restore": "one step restored original",
    "reopen": "offline data preserved",
}
AUDIT = ("decisions_visible", "focus_visible", "focus_can_leave",
         "grayscale_readable", "status_in_words", "overrides_intact",
         "unrelated_unchanged", "no_echo")


def cases():
    for theme, dpi, width, device in itertools.product(
            THEMES, (100, 150, 200), (320, 800), ("keyboard", "pointer")):
        yield f"{theme.replace(' ', '-')}-{dpi}-{width}-{device}"


def plan():
    return {
        "revision": "", "fixture_sha256": "", "operator": "", "host": "",
        "cases": {key: {
            "recording": "", "recording_sha256": "",
            "selection": "", "original": "", "previous_picture": "",
            "events": [
                dict(step=name, input="", time_ms=None, status="", result="",
                     selection="", state="", picture="", **dict.fromkeys(AUDIT))
                for name in STEPS]
        } for key in cases()}
    }


def require(ok, reason):
    if not ok:
        raise ValueError(reason)


def filled(obj, *fields):
    for field in fields:
        value = obj.get(field)
        require(isinstance(value, str) and value.strip(), f"missing {field}")


def digest(path):
    value = hashlib.sha256()
    with path.open("rb") as stream:
        for chunk in iter(lambda: stream.read(1024 * 1024), b""):
            value.update(chunk)
    return value.hexdigest()


def check_case(row, root, seen, device):
    require(isinstance(row, dict), "expected case object")
    filled(row, "selection", "original", "previous_picture", "recording", "recording_sha256")
    path = (root / row["recording"]).resolve()
    require(root in path.parents and path.is_file() and path.stat().st_size,
            "missing, empty or external recording")
    fingerprint = digest(path)
    require(fingerprint == row["recording_sha256"], "recording changed")
    require(fingerprint not in seen, "reused recording")
    seen.add(fingerprint)
    events = row.get("events")
    require(isinstance(events, list) and len(events) == len(STEPS), "wrong event count")
    last = -1
    accepted = None
    for name, event in zip(STEPS, events):
        try:
            require(isinstance(event, dict) and event.get("step") == name, "wrong step")
            filled(event, "input", "status", "state", "picture")
            prefix = device + " "
            require(event["input"].strip().startswith(prefix), "wrong input device")
            time = event.get("time_ms")
            require(type(time) is int and time > last, "invalid recording offset")
            last = time
            require(event.get("result") == STEPS[name], "outcome unconfirmed")
            for field in AUDIT:
                require(event.get(field) is True, field)
            require(event.get("selection") == row["selection"], "selection changed")
            require(event["picture"] == row["previous_picture"], "lost previous picture")
            if name == "accept":
                accepted = event["state"]
                require(accepted != row["original"], "no accepted change")
            expected = accepted if name in ("accept", "redo") else row["original"]
            require(event["state"] == expected, "unexpected authored state")
        except ValueError as error:
            raise ValueError(f"{name} / {error}") from error


def check(data, root, revision):
    require(isinstance(data, dict), "expected report object")
    require(re.fullmatch("[0-9a-f]{40}", revision) and data.get("revision") == revision,
            "wrong joined revision")
    filled(data, "operator", "host", "fixture_sha256")
    require(re.fullmatch("[0-9a-f]{64}", data["fixture_sha256"]), "invalid fixture hash")
    manifest = (root / "fixture.json").resolve()
    require(root in manifest.parents and manifest.is_file() and manifest.stat().st_size
            and digest(manifest) == data["fixture_sha256"], "missing or changed fixture.json")
    rows = data.get("cases")
    require(isinstance(rows, dict) and set(rows) == set(cases()), "wrong journey matrix")
    seen = {data["fixture_sha256"]}
    failures = []
    for key in cases():
        try:
            check_case(rows[key], root, seen, key.split("-")[-1])
        except (ValueError, OSError) as error:
            failures.append(f"{key} / {error}")
    require(not failures, "\n".join(failures))


def unique(pairs):
    result = dict(pairs)
    require(len(result) == len(pairs), "duplicate JSON key")
    return result


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    commands = parser.add_subparsers(required=True, dest="action")
    commands.add_parser("plan")
    commands.add_parser("outcomes")
    verify = commands.add_parser("check")
    verify.add_argument("report", type=Path)
    verify.add_argument("--revision", required=True)
    args = parser.parse_args()
    if args.action != "check":
        print(json.dumps(plan() if args.action == "plan" else STEPS, indent=2))
        return 0
    try:
        report = args.report.resolve()
        data = json.loads(report.read_text(encoding="utf-8-sig"), object_pairs_hook=unique)
        check(data, report.parent, args.revision)
    except (OSError, ValueError, RecursionError) as error:
        print(f"Incomplete or failed observations / {error}", file=sys.stderr)
        return 1
    print("60 observation records consistent. Independent recording review required.")
    return 0


if __name__ == "__main__":
    sys.exit(main())
