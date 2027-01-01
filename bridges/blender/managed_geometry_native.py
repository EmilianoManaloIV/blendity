# SPDX-License-Identifier: GPL-2.0-or-later
"""Run only in a disposable Blender --background --factory-startup --python-exit-code 1."""
from pathlib import Path
import sys

import bpy

HERE = Path(__file__).resolve().parent
sys.path[:0] = [str(HERE), str(HERE.parents[1] / "tests/artist126/blender")]
from blendity_livelink import apply, stream, sync126
from scene_fixture import MESH, OBJECT, room_glb


def run():
    if not bpy.app.background or bpy.data.filepath or "--factory-startup" not in sys.argv:
        raise RuntimeError("A fresh, unsaved background Blender is required")
    target = apply.Applier(bpy.context.scene, "p/b/s")
    mirror = sync126.Mirror(target.pair)
    session = stream.Session("blender-a", {})
    peer = dict(peer="blender-a", session="test")
    scope = dict(project="p", branch="b", scene="s")

    def send(msg, data=b""):
        mirror.dispatch(session, target, msg, data)

    def update(oid, revision, x, mode="follow", uv2=True):
        header = dict(type="revision126", object=str(oid), component="mesh", asset="", op="final",
                      revision=str(revision), **scope)
        send(dict(MESH, id=oid, meshSource="mesh_17", instanceMode=mode, revision126=header, **peer),
             room_glb(x=x, uv2=uv2))

    send(dict(t="ll125", v=1, ready=True, scene="s", **peer))
    send(dict(t="sync126", mode="protect", **scope, **peer))
    send(dict(t="sync"))
    send(OBJECT)
    send(dict(OBJECT, id=18, name="Linked Room", position=[3, 0, 0]))
    send(dict(t="sync_end"))
    update(17, 1, 0)
    update(18, 2, 0)
    first, second = target._get(17), target._get(18)
    active = first.data
    assert active == second.data and active.users == 2
    placement = second.location.copy()
    bevel = second.modifiers.new("Artist bevel", "BEVEL")
    update(17, 3, .25)
    assert first.data == second.data == active and active.vertices[0].co.x == .25
    update(18, 4, .25, "frozen")
    assert second.data != active
    update(17, 5, .5)
    assert second.data.vertices[0].co.x == .25
    update(18, 6, .25)
    assert first.data == second.data == active and active.vertices[0].co.x == .5
    rig = second.modifiers.new("Artist rig", "ARMATURE")
    try:
        update(17, 7, .75)
    except ValueError:
        assert second.modifiers.get("Artist rig") == rig and active.vertices[0].co.x == .5
    else:
        raise AssertionError("A local armature must protect its mesh")
    second.modifiers.remove(rig)
    external = second.copy()
    bpy.context.scene.collection.objects.link(external)
    update(17, 8, .75, uv2=False)
    assert first.data == second.data and first.data != external.data
    assert external.data == active and active.vertices[0].co.x == .5
    assert second.modifiers.get("Artist bevel") == bevel and second.location == placement
    update(18, 9, .75, "unlinked")
    update(18, 10, .125)
    update(17, 11, .375)
    assert second.data.vertices[0].co.x == .75 and first.data.vertices[0].co.x == .375
    assert second.modifiers.get("Artist bevel") == bevel and second.location == placement
    print("PASS managed Blender geometry")


if __name__ == "__main__":
    run()
