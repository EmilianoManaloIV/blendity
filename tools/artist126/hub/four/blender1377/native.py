# SPDX-License-Identifier: GPL-2.0-or-later
"""Run only via the four1374 launcher in factory-startup background Blender."""

import json
import os
from pathlib import Path
import sys
import time

import bpy

sys.dont_write_bytecode = True
sys.path.insert(0, str(Path(__file__).resolve().parent))
import adapter as lane

sys.path.insert(0, str(lane.P4))
import probe as p4

ROOT = p4.ROOT
MODE, = p4.TRIAL_ARGS[1:]
RUN = (ROOT / "run").read_text()
LINK = p4.LINK
require = lane.require
DEADLINE = time.monotonic() + 2700


def publish(name, data):
    require(not (ROOT / name).exists(), f"repeated {name}")
    p4.publish(name, json.dumps(data, allow_nan=False))


def guard(phase):
    require(time.monotonic() < DEADLINE and not (ROOT / "abort").exists(), f"abort or timeout at {phase}")


def wait(phase, connected=False):
    while True:
        guard(phase)
        if connected:
            LINK.tick()
            require(LINK.sock is not None, LINK.status)
        if (ROOT / f"{phase}.request.json").exists():
            return lane.request(ROOT, phase, RUN)
        time.sleep(.01)


def view():
    return {str(obj["blendity_id"]): dict(visible=obj.visible_get(), hide_render=obj.hide_render,
                                        matrix=[round(v, 6) for row in obj.matrix_world for v in row],
                                        type=obj.type)
            for obj in bpy.data.objects if "blendity_id" in obj}


def settle(phase, req, wire, family):
    stage = 2 if phase in ("deleted", "saved", "clean") else 1
    manifest = lane.read(ROOT.parent / ("source/room.json" if phase == "initial" else "changed.json"))
    previous = reason = None
    quiet = time.monotonic()
    while True:
        guard(phase)
        time.sleep(.01)
        LINK.tick()
        if LINK.pending:
            continue
        require(LINK.sock is not None, LINK.status)
        receiver = LINK.applier
        if receiver is None:
            continue
        stair = receiver.objects.get(12)
        if stair:
            family.update(o.session_uid for o in [stair, *stair.children_recursive])
        if previous != LINK.messages:
            previous = LINK.messages
            quiet = time.monotonic()
            continue
        if (time.monotonic() - quiet < .15 or LINK.stream.pending_bytes() or LINK.session.jobs
                or receiver.seen is not None or not LINK.session.binding):
            continue
        require(phase in ("deleted", "saved") or not receiver.counts.get("delete"), "early delete")
        try:
            report = p4.capture(stage, req, wire, family)
            lane.observe_check(report, phase, manifest)
            report.update(durable=p4.durable(receiver), view=view())
            return report
        except (ValueError, KeyError, AttributeError, IndexError) as error:
            if reason != repr(error):
                reason = repr(error)
                print(phase, reason, {i: p4.active_slots(receiver, i) for i in (10, 20, 30)}, flush=True)


def result(phase, req, report):
    guard(phase)
    report.update(run=RUN, phase=phase, request=req)
    publish(f"{phase}.result.json", report)


def live():
    wire, family = {}, set()
    original = p4.apply.Applier.on_mesh

    def observe(self, msg, att):
        original(self, msg, att)
        md = p4.apply.MeshData(att, msg["verts"])
        layers = {"UVMap": md.uv} if md.has_uv else {}
        if md.uv2 is not None:
            layers[p4.mesh_assets.UV2_NAME] = md.uv2
        wire[int(msg["id"])] = {k: [[float(u), 1 - float(v)] for u, v in pairs]
                                 for k, pairs in layers.items()}

    p4.apply.Applier.on_mesh = observe
    endpoint = None
    try:
        for phase in lane.PHASES[MODE]:
            req = wait(phase, endpoint is not None)
            current = req["sender"], req["port"]
            require(endpoint is None or current == endpoint, "endpoint changed")
            endpoint = current
            if phase in ("initial", "reconnect", "clean"):
                wire.clear()
                require(LINK.connect(req["port"]), LINK.status)
            report = settle(phase, req, wire, family)
            if phase == "saved":
                path = ROOT / "room.blend"
                require(not path.exists(), "existing save")
                saved = bpy.ops.wm.save_as_mainfile(filepath=str(path), check_existing=True)
                require(saved == {"FINISHED"} and Path(bpy.data.filepath).samefile(path), "save failed")
                report.update(sha256=lane.digest(path))
            result(phase, req, report)
    finally:
        p4.apply.Applier.on_mesh = original
        LINK.disconnect()


def main():
    require(bpy.app.background and bpy.app.version[:2] == (5, 2) and not bpy.data.filepath
            and ROOT.is_absolute() and MODE in lane.PHASES, "expected factory Blender 5.2")
    bpy.ops.wm.read_factory_settings(use_empty=True)
    publish(f"{MODE}.ready", dict(run=RUN, pid=os.getpid()))
    if MODE != "offline":
        live()
        return
    req = wait("reopened")
    require(not (ROOT / "offline.json").exists(), "stale reopen")
    p4.reopen()
    report = p4.read("offline.json")
    report.update(view=view(), sha256=lane.digest(ROOT / "room.blend"))
    result("reopened", req, report)


if __name__ == "__main__":
    main()
