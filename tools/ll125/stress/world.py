"""Check each world observation before passing it to 1128 measure.py."""
import argparse
import json
import re
import subprocess
import sys

BASE = "439a18a37aaf1b1869e652c4be4fb89f9c56d363"
PEERS = ("unity", "unreal", "godot", "blender")
CASES = ("full", "scoped", "duplicate", "slow", "churn")


def require(ok, field):
    if not ok:
        raise ValueError(field)


def count(row, field):
    value = row[field]
    require(type(value) is int and value >= 0, field)
    return value


def unique(items):
    obj = dict(items)
    require(len(obj) == len(items), "duplicate field")
    return obj


def lifecycle(app, case, mode, slow):
    require(app["mode"] == mode, "mode")
    for field in ("overrides_preserved", "reconnected", "state_matches"):
        require(app[field] is True, field)
    if case == "duplicate":
        require(count(app, "distinct_props") == 1000, "distinct_props")
        require(count(app, "mesh_resources") == 1, "mesh_resources")
    if case == "slow":
        require(app["paused" if slow else "advanced_during_pause"] is True, "pause")
    samples = app["unloads"]
    require(isinstance(samples, list) and len(samples) == 100, "unloads")
    for index, row in enumerate(samples, 1):
        require(count(row, "cycle") == index, "cycle")
        require(count(row, "loaded_regions") == (10000 if mode == "full" else 4), "load scale")
        for key in ("pending", "queue_bytes", "stale_actors", "stale_triggers",
                    "duplicate_events", "holes", "orphan_props"):
            require(count(row, key) == 0, f"cycle {index} {key}")
        for key in ("resources", "retained_bytes"):
            require(count(row, key) <= count(app["clean"], key), f"cycle {index} {key}")


    for key in ("resources", "retained_bytes"):
        values = [row[key] for row in samples]
        require(values[-1] <= values[0] or values != sorted(values), "rising " + key)


def validate(sample, request, candidate):
    current = request["side"] == "candidate"
    require(re.fullmatch("[0-9a-f]{40}", candidate) and candidate != BASE, "candidate")
    require(sample["revision"] == (candidate if current else BASE), "revision")
    context = sample["context"]
    require(context["scene"] == "outdoor" and context["scenario"] == "custom", "context")
    require(re.fullmatch("[0-9a-f]{64}", context["input"]), "input digest")
    case = request["case"]
    require(context["path"] == case, "path")
    require(count(context, "regions") == 10000 and count(context, "props") == 1000, "scale")
    peers = PEERS[:request["clients"]]
    apps = sample["apps"]
    require(set(apps) == {"Blendity", *peers}, "peer set")
    for name, app in apps.items():
        try:
            if current:
                for field in ("queue_depth", "queue_bytes", "cpu_bytes", "gpu_bytes"):
                    limit = count(context["limits"][name], field)
                    require(limit > 0 and count(app, field) <= limit, field)
                for field in ("picture_preserved", "cancel_ok"):
                    require(app[field] is True, field)
                if name == "Blendity":
                    require(max(app["frames_ms"]) <= 50, "editor frame")
            if name != "Blendity":
                mode = "full" if case == "full" or not current else "cells"
                lifecycle(app, case, mode, name == peers[-1])
        except (KeyError, ValueError, TypeError) as error:
            raise ValueError(f"{name}: {error}") from error


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("case", choices=CASES)
    parser.add_argument("clients", type=int, choices=(1, 4))
    parser.add_argument("candidate")
    parser.add_argument("driver", nargs=argparse.REMAINDER)
    args = parser.parse_args()
    if not args.driver:
        parser.error("missing driver")
    request = json.load(sys.stdin, object_pairs_hook=unique)
    require(request["side"] in ("baseline", "candidate"), "side")
    request.update(case=args.case, clients=args.clients)
    run = subprocess.run(args.driver, input=json.dumps(request).encode(),
                         stdout=subprocess.PIPE, check=True)
    sample = json.loads(run.stdout, object_pairs_hook=unique)
    validate(sample, request, args.candidate)
    print(json.dumps(sample, allow_nan=False))


if __name__ == "__main__":
    try:
        main()
    except (KeyError, ValueError, TypeError, OSError, subprocess.CalledProcessError) as exc:
        sys.exit(f"world observation rejected: {exc}")
