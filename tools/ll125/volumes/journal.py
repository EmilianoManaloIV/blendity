# SPDX-License-Identifier: GPL-2.0-or-later
"""Audit volume journals offline. --export creates new supplements only after joint validation."""
import argparse
from fractions import Fraction
import hashlib
from decimal import Decimal, InvalidOperation
import json
from pathlib import Path
import tempfile

import check
from probes.ue_volume import wall_data
from check import exact, require
from journal_inputs import artifact, Case, Evidence, ERRORS, PHASES, REJOIN, walks

HEADER = ("engine", "revision", "binary", "session", "mode", "source", "bridge")
SITES = ("trigger", "primitive", "mesh")
INDEX = "volume-evidence.json"


def unreal_wall(case, rows, map_digest):
    evidence = case.evidence
    plan = evidence.record(case.folder, "plan.json")
    for tick, row in enumerate(rows, 1):
        raw_path = f"unreal/{tick}.raw"
        key = f"unreal/wall/wall/{tick}"
        exact(evidence.fields[key][1], f"supplement/wall/{raw_path}", "wall sidecar")
        raw = evidence.record(case.folder, raw_path)
        exact(raw["tick"], tick, "wall tick")
        exact(raw["pid"], case.pids[tick == 4], "wall pid")
        exact(raw["plan"], plan, "wall plan")
        exact(raw["mapSha256"], map_digest if tick >= 3 else None, "native map digest")
        if tick == 4:
            exact(raw["session"], None, "offline session")
            exact(raw["state"], [], "offline state")
        native = raw["native"]
        require(isinstance(native, list) and native and all(
            isinstance(line, str) and line.splitlines() == [line] for line in native), "wall records")
        records = [line.split() for line in native]
        exact(records[0][:4], ["step", str(tick), "offline" if tick == 4 else "wall",
                               "0" if tick == 4 else "1"], "wall step")
        try:
            parsed = wall_data(records)
        except RuntimeError as exc:
            raise ValueError(str(exc)) from exc
        for key, value in parsed.items():
            exact(row[key], value, "native wall " + key)
        package = evidence.read(case.folder, parsed["meshPath"])
        digest = hashlib.sha256(package).hexdigest()
        exact(row["meshSha256"], digest, "mesh digest")
        exact(raw["meshSha256"], digest, "native mesh digest")
        require(digest != map_digest, "mesh cannot be the saved map")
        exact(row["savedIdentity"], rows[0]["savedIdentity"], "saved actor or component")
        if tick <= 3:
            exact(row["runtimeIds"], rows[0]["runtimeIds"], "live component replacement")
        if tick in (2, 4):
            for key in ("mesh", "stamp", "meshSha256"):
                exact(row[key], rows[tick-2][key], "mesh changed during reconnect or reopen")
    require(rows[0]["meshSha256"] != rows[2]["meshSha256"], "unchanged mesh package")
    require(rows[0]["stamp"].split(":")[-1] != rows[2]["stamp"].split(":")[-1],
            "unchanged mesh payload")


def wall_coordinates(lines):
    # Case.load already validates ticks, duplicate keys and native evidence.
    # Parse the original decimal tokens again only for the measured coordinate.
    values = []
    for line in lines:
        try:
            x = json.loads(line, parse_float=Decimal)["data"]["firstXmm"]
        except InvalidOperation as error:
            raise ValueError("first column") from error
        require(type(x) is int or (type(x) is Decimal and x.is_finite()
                and abs(x.as_tuple().exponent) <= 4096), "first column")
        values.append(Fraction(x))
    before, reconnect, refresh, offline = values
    require(before == reconnect, "reconnected column")
    require(refresh == before - 250, "refresh displacement")
    require(offline == refresh, "offline displacement")


def wall(case):
    rows = [case.get("wall", tick) for tick in range(1, 5)]
    before, reconnect, refresh, offline = rows
    identity = before["manualId"]
    require(isinstance(identity, str) and identity.strip(), "manual identity")
    for row in rows:
        exact(row["parts"], [str(i) for i in range(1, 67)], "wall parts")
        exact(row["manualId"], identity, "manual replacement")
        exact(row["manualManaged"], False, "manual ownership")
        require(type(row["manualCenterMm"]) in (float, int) and row["manualCenterMm"] == 125,
                "manual center")
    wall_coordinates(case.evidence.text(case.folder, f"{case.engine}/wall.jsonl").splitlines())
    exact(offline["networkConnected"], False, "offline network")
    path = refresh["savedPath"]
    require(isinstance(path, str) and path.startswith(case.engine + "/"), "saved project path")
    exact(offline["savedPath"], path, "offline project")
    digest = hashlib.sha256(case.evidence.read(case.folder, path)).hexdigest()
    for row in (refresh, offline):
        exact(row["savedSha256"], digest, "saved project")
    if case.engine == "unreal":
        exact(path, "unreal/Probe_wall.umap", "saved wall map")
        unreal_wall(case, rows, digest)
    return dict(parts=reconnect["parts"],
                manualCentersMm=[int(row["manualCenterMm"]) for row in (before, refresh, offline)])


def observed(row, sync=False):
    exact(row["syncObserved" if sync else "observed"], True, "unobserved window")
    events = row["syncEvents" if sync else "events"]
    require(isinstance(events, list), "event list")
    return events


def controls(case, physics):
    rows = [[case.get("toggles", tick)[key] for key in SITES] for tick in range(2, 9)]
    exact(rows[4], [False]*3, "disabled before loss")
    exact(rows[6], [True]*3, "restored sites")
    disabled = dict(zip(SITES, rows[5]), events=observed(case.get("events", 7)))
    result = dict(toggles=rows[:4], disabledReconnect=disabled,
                  reconnectedSession=case.sessions[2])
    if physics:
        result["restoredEvents"] = observed(case.get("events", 8))
    return result


def effects(case, physics):
    first, changed = case.get("effects", 1), case.get("effects", 2)
    for row, count in ((first, 4), (changed, 1)):
        require(isinstance(row["camera"], list) and len(row["camera"]) == count, "camera phases")
    result = dict(camera=first["camera"] + changed["camera"])
    for key in ("water", "weather", "navigation"):
        if physics:
            result[key] = first[key]
        else:
            require(key not in first and key not in changed, "Blender gameplay")
    return result


def cells(case, physics):
    # Reserved for native scope receipts. Source-side counts cannot fill these.
    scopes = [["room1"], ["room1", "cell2"], ["cell2"], [], ["cell2"], []]
    counts, events = [], []
    rows = case.get("cells", 1)["installations"]
    require(isinstance(rows, list) and len(rows) == len(scopes), "cell transitions")
    for i, (row, expected) in enumerate(zip(rows, scopes)):
        exact(row["sensor"], "31", "cell sensor")
        exact(row["scopes"], expected, "installed scopes")
        exact(row["resident"], int(bool(expected)), "resident sensors")
        counts.append(len(row["scopes"]))
        if physics:
            exact(row["inside"], i < 3, "handoff occupancy")
            edges = observed(row)
            exact(edges, {0: ["Enter"], 3: ["Exit"]}.get(i, []), "cell transition")
            events.extend(edges)
        else:
            require(not row.keys() & {"events", "inside", "observed"}, "Blender cell gameplay")
    return dict(sensorRefs=counts, **({"cellEvents": events} if physics else {}))


def collect(errors, name, operation):
    try:
        return operation()
    except ERRORS as exc:
        errors[name] = str(exc) or type(exc).__name__


def peer(evidence, engine, errors):
    run = evidence.run
    physics = engine != "blender"
    mixed = evidence.record(run, engine + ".mixed.json")
    result = {key: mixed[key] for key in HEADER}
    cases = {}
    for name in PHASES:
        folder = run / name if name in ("mixed", "freight") else run / "supplement" / name
        gaps = folder / engine / "gaps.jsonl"
        if gaps.exists():
            errors[name + ".gaps"] = evidence.text(folder, engine + "/gaps.jsonl").splitlines()
        case = collect(errors, name, lambda: Case(evidence, engine, name, mixed))
        if not case:
            continue
        cases[name] = case
        collect(errors, name + ".transport", case.transport)
        for tick in sorted({1, REJOIN.get(name, 1)}):
            events = collect(errors, f"{name}.sync.{tick}",
                             lambda: observed(case.get("events", tick), sync=True))
            if events is not None:
                result.setdefault("syncEvents", []).extend(events)

    def add(case, label, operation):
        if case in cases:
            result.update(collect(errors, label, lambda: operation(cases[case])) or {})

    def mixed_samples(case):
        ticks = [state["tick"] for state in mixed["states"]]
        exact(ticks, list(range(1, 7)), "Mixed ticks")
        return dict(independentSolid=[case.get("mixed", i)["independentSolid"] for i in ticks])

    def legacy(case):
        data = case.get("legacy", 1)
        exact(data["traffic"], True, "legacy positive control")
        return dict(legacyActions=data["actions"])

    add("mixed", "independentSolid", mixed_samples)
    add("freight", "untaggedEvents", lambda c: dict(untaggedEvents=observed(c.get("events", 2))))
    add("legacy", "legacyActions", legacy)
    add("controls", "mansion", lambda c: {k: c.get("mansion", 1)[k] for k in ("labels", "profiles")})
    add("controls", "toggles", lambda c: controls(c, physics))
    add("wall", "inventory", wall)
    add("effects", "effects measurements", lambda c: effects(c, physics))
    add("effects", "installed scopes", lambda c: cells(c, physics))
    result["walks"] = collect(errors, "walks", lambda: walks(evidence, engine))
    if not errors:
        check.supplement(result, mixed, physics)
    else:
        # Report contradictory measurements even when another topic blocks assembly.
        for key, expected in check.observations(physics).items():
            if key in result:
                collect(errors, "value." + key, lambda: exact(result[key], expected, key))
    return result


def emit(run, outputs):
    created = []
    try:
        for name, content in outputs.items():
            with (run / name).open("xb") as stream:
                created.append(run / name)
                stream.write(content)
    except OSError:
        for path in created:
            path.unlink()
        raise


def audit(run, sources, revision, export=False):
    evidence = Evidence(run)
    run = evidence.run
    errors, outputs, counts = {}, {}, {}
    report = dict(complete=False, revision=revision, errors=errors, walkCounts=counts)
    with tempfile.TemporaryDirectory(dir=Path(__file__).parent) as tmp:
        stage = Path(tmp)
        for engine in check.baseline.ENGINES:
            issues = {}
            for case in check.baseline.CASES:
                name = f"{engine}.{case}.json"
                content = collect(issues, name, lambda: evidence.read(run, name))
                if content:
                    (stage / name).write_bytes(content)
            row = collect(issues, "supplement", lambda: peer(evidence, engine, issues))
            if row:
                counts[engine] = len(row["walks"] or [])
            name = engine + ".volumes.json"
            if not issues:
                outputs[name] = (json.dumps(row, indent=2) + "\n").encode()
                (stage / name).write_bytes(outputs[name])
                if (run / name).exists():
                    collect(issues, "existing", lambda: exact(
                        check.read(artifact(run, name)), row, "conflicting supplement"))
            if issues:
                errors[engine] = issues
        gate = check.validate(stage, sources, revision)
        if not gate["complete"]:
            errors["checker"] = gate["errors"]
        if errors:
            return report
    index = dict(revision=revision, sha256=evidence.hashes, records=evidence.fields,
                 topics={"labels": "mansion", "profiles": "mansion", "parts": "wall",
                         "manualCentersMm": "wall", "independentSolid": "mixed",
                         "toggles": "toggles", "disabledReconnect": ["toggles", "events"],
                         "camera": "effects", "water": "effects", "weather": "effects",
                         "navigation": "effects", "sensorRefs": "cells", "cellEvents": "cells",
                         "legacyActions": "legacy", "syncEvents": "events", "untaggedEvents": "events",
                         "restoredEvents": "events", "reconnectedSession": "sessions"},
                 outputs={k: hashlib.sha256(v).hexdigest() for k, v in outputs.items()})
    if (run / INDEX).exists():
        exact(check.read(artifact(run, INDEX)), index, "changed evidence index")
    outputs[INDEX] = (json.dumps(index, indent=2, sort_keys=True) + "\n").encode()
    if export:
        emit(run, outputs)
    report.update(complete=True, exported=export)
    return report


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("run", type=Path)
    parser.add_argument("--sources", required=True, type=Path)
    parser.add_argument("--revision", required=True)
    parser.add_argument("--export", action="store_true")
    try:
        report = audit(**vars(parser.parse_args()))
    except ERRORS as exc:
        report = dict(complete=False, error=str(exc))
    print(json.dumps(report, indent=2))
    return 0 if report["complete"] else 1


if __name__ == "__main__":
    raise SystemExit(main())
