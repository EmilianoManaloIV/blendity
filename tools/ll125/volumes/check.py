# SPDX-License-Identifier: GPL-2.0-or-later
"""Validate 1.2.5 receiver exports. See README.md for the capture procedure."""
import argparse
import hashlib
import json
from pathlib import Path
import re
import sys

ROOT = Path(__file__).resolve().parents[3]
FIXTURES = ROOT / "tests/fixtures/vg124"
sys.path.insert(0, str(ROOT / "tools/vg124/live"))
import verify as baseline
from verify import exact, read, require


def observations(physics):
    """Ordered samples for the isolated edits in README.md."""
    rows = {
        "labels": ["A", "B", "C", "D"],
        "profiles": [["100", "42"], ["101", "43"]],
        "parts": [str(i) for i in range(1, 67)],
        "manualCentersMm": [125, 125, 125],
        "toggles": [[True, True, True], [False, True, True],
                    [True, False, True], [True, True, False]],
        "disabledReconnect": dict(trigger=False, primitive=False, mesh=False, events=[]),
        "independentSolid": [True] * 6,
        "camera": ["local", "hall", "local", "local", "local"],
        "sensorRefs": [1, 2, 1, 0, 1, 0],
        "syncEvents": [],
        "untaggedEvents": [],
        "legacyActions": [],
    }
    if physics:
        rows.update(
            restoredEvents=["Enter", "Exit"],
            cellEvents=["Enter", "Exit"],
            water={key: [False, True, True, True, False, True, False, False]
                   for key in ("fog", "tint", "sound", "water")},
            weather=["local", "rain", "local", "local"],
            navigation=["open", "blocked", "open", "open"],
        )
    return rows


def supplement(data, mixed, physics):
    for field in ("session", "engine", "revision", "binary", "mode", "source", "bridge"):
        exact(data[field], mixed[field], field)
    session = data["reconnectedSession"]
    require(isinstance(session, str) and session.strip() and
            session.strip() != mixed["session"].strip(), "reconnectedSession")
    for field, expected in observations(physics).items():
        exact(data[field], expected, field)
    if not physics:
        gameplay = observations(True).keys() - observations(False).keys()
        gameplay.update({"support", "rays", "events", "weights", "doorClear", "wallBlocked", "winners"})
        require(not data.keys() & gameplay, "unexpected gameplay evidence")
    return check_walks(data["walks"], physics)


def check_walks(walks, physics):
    require(isinstance(walks, list), "walks")
    expected = [[i, direction] for i in range(1, 5) for direction in ("up", "down")]
    if not physics:
        exact(walks, [], "metadata only")
        return []
    exact([[w["stair"], w["direction"]] for w in walks], expected, "walk coverage")
    for walk in walks:
        exact(walk["method"], "controller", "walk method")
        exact(walk["reached"], True, "walk destination")
        require(type(walk["ticks"]) is int and walk["ticks"] > 0, "walk duration")
    return walks


def validate(run, sources, revision):
    require(re.fullmatch("[0-9a-f]{40}", revision), "revision")
    refs = baseline.references(sources, FIXTURES)
    path = FIXTURES / "mansion.json"
    mansion = read(path)
    digest = hashlib.sha256(path.read_bytes()).hexdigest()
    exact(digest, read(FIXTURES / "manifest.json")["files"][path.name], "mansion digest")
    errors, walks, sessions = {}, {}, {}
    binary = None
    for engine in baseline.ENGINES:
        mixed = None
        for case in (*baseline.CASES, "volumes"):
            key = f"{engine}.{case}"
            try:
                data = read(run / (key + ".json"))
                if case == "volumes":
                    require(mixed is not None, "missing valid Mixed observation")
                    walks[engine] = supplement(data, mixed, engine != "blender")
                    reconnect = data["reconnectedSession"]
                    exact(reconnect, sessions.setdefault("reconnect", reconnect), "reconnect session")
                    continue
                exact(data["bridge"], "1.2.5", "bridge")
                exact(data["mode"], "live", "mode")
                # Reuse the frozen 1.2.4 scene assertions after checking the
                # actual version above. Never change the receiver export.
                peer = baseline.check(dict(data, bridge="1.2.4"), engine, case,
                                      revision, refs, mansion, digest)
                if engine == "blender":
                    require(not data.keys() & {"support", "rays", "walks", "events", "weights"}
                            and not set(data.get("edited", {})) &
                            {"events", "doorClear", "wallBlocked", "winners"},
                            "unexpected Blender physics evidence")
                if binary is None:
                    binary = data["binary"]
                exact(data["binary"], binary, "sender binary")
                identity = (data["session"], peer)
                exact(identity, sessions.setdefault(case, identity), "session or Mixed ticks")
                if case == "mixed":
                    mixed = data
            except (OSError, ValueError, KeyError, TypeError, RecursionError) as exc:
                errors[key] = str(exc)
    return dict(revision=revision, binary=binary, errors=errors,
                controllerWalks=walks, complete=not errors)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("run", type=Path)
    parser.add_argument("--sources", type=Path, required=True)
    parser.add_argument("--revision", required=True)
    try:
        report = validate(**vars(parser.parse_args()))
    except (OSError, ValueError, KeyError, TypeError, RecursionError) as exc:
        report = dict(complete=False, error=str(exc))
    print(json.dumps(report, indent=2))
    return 0 if report["complete"] else 1


if __name__ == "__main__":
    raise SystemExit(main())
