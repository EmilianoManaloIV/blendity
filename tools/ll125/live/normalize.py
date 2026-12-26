# SPDX-License-Identifier: GPL-2.0-or-later
"""Produce the 1130 verification inputs from independent native captures."""
import argparse
import json
import math
from pathlib import Path

from native import check
from verify import APPS, SCENES, STAGES, check_wire, digest, read, receiver, require, source, source_ids, driver_ids


def write(path, value):
    with path.open("x", encoding="utf8") as stream:
        json.dump(value, stream, allow_nan=False, indent=2)


def check_photometry(row):
    native = row["native"]
    require(native.get("inverse") == "unit peak candela = W * 683 / (4 pi)" and
            native.get("light_type") == "POINT" and
            all(math.isclose(c, t, abs_tol=1e-6) for c, t in
                zip(native["light_color"], (1, .957, .839), strict=True)) and
            math.isclose(row["measurements"]["intensity"], native["energy"] * 683 / (4 * math.pi)),
            "Blender warm point photometry missing or inconsistent")


def samples(folder, app):
    from readback.source import state
    rows, events = [], []
    for index, stage in enumerate(STAGES, 1):
        if app == "blender" and stage == "isolated":
            continue
        row = read(folder / f"{app}{index}.json")
        if app == "blender":
            check_photometry(row)
        if app == "unity":
            require(row["connected"] is True, "Unity disconnected")
        if app == "godot":
            require(row["native"]["synced"] and not row["native"]["staging"], "Godot staging")
        try:
            values = state(row["measurements"])
            identity = {key: row[key] for key in ("ms", "local", "seq", "session")}
        except (ValueError, KeyError, TypeError) as exc:
            raise ValueError(f"{app} {stage} measurement missing or invalid: {exc}") from exc
        rows.append(row)
        events.append(dict(identity, stage=stage, state=values))
    return rows, events


def export(root, scene, revision, dest):
    from readback.source import source_states

    folder = root / "run" / scene
    gallery = root / "gallery"
    wire = root / "wire" / scene
    meta = read(folder / "launch.json")
    trace = read(wire / "end.json")
    require(meta["revision"] == revision, "wrong launch revision")
    for app, result in check(root, scene, revision, strict=True).items():
        for field in ("environment_receipts", "gradient", "mesh", "groups", "camera", "light"):
            require(result[field] is True, f"{app} failed {field}")
    dest.mkdir(parents=True)
    ms = trace["ms"]
    identity = dict(scene=scene, mode="live", revision=revision,
                    sender=meta["sender"], hardware=meta["hardware"],
                    binding=trace["connections"]["unity"][0]["scene"])

    def provenance(app):
        return dict(identity, binary=meta["binary"][app],
                    command=json.dumps(read(folder / f"{app}.command.json")))

    inputs = {ext: digest(gallery / f"{scene}.{ext}") for ext in ("scene", "json")}
    write(dest / "source.json", dict(provenance("sender"), version=meta["version"],
          inputs=inputs, ms=ms, drop=trace["drop"], states=source_states(folder, ms)))
    src = source(dest, gallery, scene, revision)
    require(source_ids(src) == driver_ids(folder), "driver probe IDs disagree")
    errors = []
    for app in APPS:
        try:
            rows, events = samples(folder, app)
            header = {k: rows[0][k] for k in ("version", "bridgeVersion", "project", "profile")}
            for i, row in enumerate(rows):
                conn = trace["connections"][app][-1 if app == "blender" and i >= 2 else 0]
                require(all(row[k] == conn[k] for k in ("session", "peer")) and
                        row["binding"] == conn["scene"], "inspection binding mismatch")
                require(all(row[k] == v for k, v in header.items()), "receiver metadata changed")
            common = dict(provenance(app), **header, origin="receiver", app=app,
                          peer=rows[0]["peer"])
            # The engine log remains in run/. This trace indexes the original
            # receiver files, which the audit compares with the live driver export.
            log = dest / f"{app}.log"
            write(log, dict(common, events=events,
                    files={f"{app}{STAGES.index(e['stage'])+1}.json":
                           digest(folder / f"{app}{STAGES.index(e['stage'])+1}.json") for e in events},
                    disconnects=rows[-1]["disconnects"] if app == "blender" else [],
                    reconnects=rows[-1]["reconnects"] if app == "blender" else []))
            write(dest / f"{app}.json", dict(common, events=events, raw=digest(log)))
            record = receiver(dest, src, app, relayed=True)
            check_wire(wire, src, record, source_ids(src)[1])
        except (ValueError, KeyError, TypeError, OSError) as exc:
            errors.append(f"{app}: {exc}")
    require(not errors, " | ".join(errors))


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("root", type=Path)
    parser.add_argument("revision")
    parser.add_argument("output", type=Path)
    parser.add_argument("--scene", choices=SCENES)
    args = parser.parse_args()
    for name in [args.scene] if args.scene else SCENES:
        export(args.root, name, args.revision, args.output / name)
