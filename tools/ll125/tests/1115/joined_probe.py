# SPDX-License-Identifier: GPL-2.0-or-later
"""Hub CPU slot only. Run with -b --factory-startup --python-exit-code 1."""
import json
import math
from pathlib import Path
import socket
import sys
from tempfile import TemporaryDirectory
import time

import bpy

root = Path(__file__).resolve().parents[4]
sys.path.insert(0, str(root / "bridges/blender"))
import blendity_livelink as addon
from blendity_livelink import compare_capture, lightmaps

for task in (1116, 1118, 1119, 1122):
    sys.path.insert(0, str(root / "tools/ll125/tests" / str(task)))
from test_mesh_assets import fixture
from test_photometry import PROBE, ROW
from test_decode import PAGE, BINDING
from preview_test import AC, SNAP, TRUST


def joined_packet(trs):
    # Both capture routes replace slot zero on the same static mesh.
    obj = dict(t="object", id=3, kind="mesh", materials=[9], **trs)
    return obj, dict(t="mesh", id=3, verts=4, topology=1), fixture("joined")


def connect(server):
    link = addon.LINK
    assert link.connect(server.getsockname()[1])
    conn, _ = server.accept()
    conn.settimeout(5)
    while link.pending:
        link.tick()
    with conn.makefile("rb") as reader:
        hello = json.loads(reader.readline())
    _, peer, ready, features = hello["ll125"].split("|")
    assert ready == "ready" and {"ack=1", "atlas=1", "assets=1", "lights=1", "environment=1", "probes=1", "materials=1", "edits=1"} <= set(features.split(","))
    return conn, dict(peer=peer, scene="room", session="s1")


def run(server):
    link = addon.LINK
    scene = bpy.context.scene
    scene.render.engine = "CYCLES"
    scene.cycles.device = "CPU"
    local = bpy.context.active_object
    local.hide_render = True  # keep the factory cube from occluding the test mesh
    bpy.ops.object.mode_set(mode="EDIT")
    first, old = connect(server)
    first.close()
    conn, binding = connect(server)
    assert binding != old

    def send(msg, att=b""):
        if att:
            msg = dict(msg, bin=len(att))
        conn.sendall(json.dumps(msg).encode() + b"\n" + att)

    def pump(count):
        stop = time.monotonic() + 5
        while link.messages < count and time.monotonic() < stop:
            link.tick()
            time.sleep(.005)
        assert link.messages == count, (link.messages, link.status)

    def feature(name, body, rev=1):
        return dict(binding, t="ll125_" + name, feature=name, v=1, version=1, owner="3" if name == "materials" else "7", revision=str(rev), body=body)

    send(dict(t="sync"))
    trs = dict(position=[0, 0, 0], rotation=[0, 0, 0, 1], scale=[1, 1, 1])
    send(dict(t="object", id=7, kind="light", **trs))
    send(dict(t="material", key=9, name="Receiver"))
    obj, header, attachment = joined_packet(trs)
    send(obj)
    send(header, attachment)
    send(dict(t="sync_end"))
    send(dict(binding, t="ll125", v=1, ready=True))
    send(feature("lights", dict(type="lights", lights=[ROW])))
    send(feature("lights", dict(PROBE, revision="2"), 2))
    send(feature("materials", dict(key=9, surface=dict(version=1, model="unlit")), 3))
    link.tick()
    assert link.messages == 0 and link.applier is None
    bpy.ops.object.mode_set(mode="OBJECT")
    pump(10)
    a = link.applier
    lamp = a._get(7)
    assert math.isclose(lamp.data.energy, 400*math.pi/683, rel_tol=1e-5), a.status125
    assert "blendity_probe_irradiance" in lamp
    send(feature("lights", dict(type="probe", owner="7", kind=0, revision="4", retire=True), 4))
    pump(11)
    assert "blendity_probe_irradiance" not in lamp
    replies = conn.makefile("rb")
    for i, name in enumerate(("lights", "lights", "materials", "lights"), 1):
        ack = json.loads(replies.readline())
        assert ack == dict(binding, t="ll125_ack", feature=name, revision=str(i), v=1, version=1,
                           owner="3" if name == "materials" else "7", status="applied"), ack
    mesh = a._get(3)
    assert bpy.context.active_object == local and local.select_get()
    send(dict(binding, t="ll125_edit_base", feature="edits", v=1, version=1, field="transform",
              project="room", origin=binding["peer"], target="v1/room/object/3/root",
              id="3", base="7", sequence="9", value="[0,0,0,0,0,0,1,1,1,1]"))
    pump(12)
    assert 3 in a.transform_bases, a.status125
    mesh.location = (1, 2, 3)
    addon._snapshot.propose_transform(a, link.session, mesh)
    link.tick()
    proposal = json.loads(replies.readline())
    replies.close()
    assert proposal["t"] == "ll125_proposal" and proposal["sequence"] == "9"
    assert json.loads(proposal["changes"][0]["value"])[:3] == [1, 3, -2]
    mesh.location = (0, 0, 0)
    q = dict(profile="BlenderCycles", hardware="CPU", scene="room", revision="r1", camera="door",
             pose="factory", frame=scene.frame_current, time_us=0, seed=0, width=64, height=48,
             crop=[4, 3, 56, 42], eye="Mono", projection="Perspective", near_m=0.1,
             far_m=1000, lens=50, sensor_mm=36, pixel_aspect=1, shift_x=0, shift_y=0,
             exposure_ev=0, view="standard", samples=2)
    for oid in (10, 11):
        send(dict(t="object", id=oid, **trs))
    send(AC)
    send(SNAP)
    pump(16)
    bpy.context.view_layer.update()
    original = mesh.material_slots[0].material
    page = lightmaps.decode(PAGE, BINDING, BINDING)
    with TemporaryDirectory() as tmp:
        routes = (("surface", dict(surfaces=[(3, 0)], volume=("100", TRUST))),
                  ("atlas", dict(atlases=[(3, 0, page)])))
        # Even a late validation failure after staging the atlas must release its image and material.
        counts = (len(bpy.data.materials), len(bpy.data.images))
        try:
            compare_capture.capture_receiver(a, scene.camera, dict(q, frame=scene.frame_current + 1),
                                             Path(tmp) / "invalid", atlases=[(3, 0, page)])
        except ValueError as exc:
            assert "frame" in str(exc), exc
        else:
            raise AssertionError("wrong frame accepted")
        assert mesh.material_slots[0].material == original
        assert counts == (len(bpy.data.materials), len(bpy.data.images))
        hashes = set()
        for route, args in routes:
            count = len(bpy.data.materials)
            pair, notes = compare_capture.capture_receiver(a, scene.camera, q, Path(tmp) / route, **args)
            settings = json.loads((Path(tmp) / route / "settings.json").read_text())
            assert settings["request"]["exposure_ev"] == (.5 if route == "surface" else 0)
            assert scene.view_settings.exposure == 0 and q["exposure_ev"] == 0
            assert pair["Linear"]["image"] and not notes, notes
            hashes.add(pair["Linear"]["image"])
            assert mesh.material_slots[0].material == original and len(bpy.data.materials) == count
        assert len(hashes) == 2, "atlas and staged material produced identical images"
    addon.register()
    try:
        bpy.ops.ed.undo_push(message="Receiver before")
        local.location.x += 1
        bpy.ops.ed.undo_push(message="Receiver after")
        assert bpy.ops.ed.undo() == {"FINISHED"}
        assert link.applier is None and link.resume
        assert bpy.context.active_object.location.x == 0
        assert addon.try_auto_connect() is False and link.pending
        with server.accept()[0] as resumed:
            resumed.settimeout(5)
            while link.pending:
                link.tick()
            with resumed.makefile("rb") as reader:
                assert binding["peer"] not in json.loads(reader.readline())["ll125"]
            resumed.sendall(b'{"t":"play","playing":true}\n')
            pump(1)
            assert link.applier.playing and not link.applier.binding
            assert link.applier._get(3) and link.applier._get(7)
    finally:
        addon.unregister()
        conn.close()
    print("Joined receiver loopback, capture, proposal and undo passed")


if __name__ == "__main__":
    assert bpy.app.background and "--factory-startup" in sys.argv and not bpy.data.filepath
    with socket.socket() as server:
        server.bind(("127.0.0.1", 0))
        server.listen()
        server.settimeout(5)
        run(server)
