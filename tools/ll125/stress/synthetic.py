"""Protocol example only. Never use as a measurement driver."""
import json
import sys

from world import BASE, PEERS


def sample(request, candidate):
    current = request["side"] == "candidate"
    case = request["case"]
    peers = PEERS[:request["clients"]]
    mode = "full" if case == "full" or not current else "cells"
    apps = {}
    limits = {}
    for name in ("Blendity", *peers):
        limits[name] = dict(cpu_bytes=500, gpu_bytes=300, queue_depth=2, queue_bytes=100)
        app = dict(profile="synthetic", cpu_bytes=250, gpu_bytes=150, queue_depth=1,
                   queue_bytes=80, cpu_pct=2, frames_ms=[12, 50], input_ns=100, visible_ns=200,
                   captures=0, pages=[], bake_ms=0, picture_preserved=True, cancel_ok=True,
                   streams=dict(geometry=80, image=0, lightmap=0))
        apps[name] = app
        if name == "Blendity":
            continue
        app.update(mode=mode, overrides_preserved=True, reconnected=True, state_matches=True,
                   distinct_props=1000, mesh_resources=1, paused=name == peers[-1],
                   advanced_during_pause=name != peers[-1], clean=dict(resources=2, retained_bytes=4))
        app["unloads"] = [
            dict(cycle=i, loaded_regions=10000 if mode == "full" else 4, pending=0,
                 queue_bytes=0, stale_actors=0, stale_triggers=0, duplicate_events=0,
                 holes=0, orphan_props=0, resources=2, retained_bytes=4)
            for i in range(1, 101)]
    context = dict(scene="outdoor", scenario="custom", input="a"*64, path=case,
                   regions=10000, props=1000, limits=limits, cache="warm", hardware="synthetic")
    return dict(synthetic=True, revision=candidate if current else BASE, apps=apps, context=context)


if __name__ == "__main__":
    print(json.dumps(sample(json.load(sys.stdin), "b"*40)))
