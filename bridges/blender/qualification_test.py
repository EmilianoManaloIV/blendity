# SPDX-License-Identifier: GPL-2.0-or-later
"""Joined Blender qualification. Run --background --factory-startup --python-exit-code 1 --python this_file."""
import base64
import json
from pathlib import Path
import sys
from tempfile import TemporaryDirectory

import bpy

HERE = Path(__file__).resolve().parent
sys.path[:0] = [str(HERE), str(HERE.parents[1] / "tests/artist126/blender")]
from blendity_livelink import apply, snapshot, stream, sync126
from scene_fixture import MESH, OBJECT, room_glb


class Pair:
    scope = dict(project="p", branch="b", scene="s")

    def __init__(self, generation):
        self.target = apply.Applier(bpy.context.scene, "p/b/s")
        offer = sync126.hello("Blender " + bpy.app.version_string, "blender-a", self.target.pair, atlas=True)
        assert b",references127=1" in offer and b",history127=1" in offer and b",save1549=1" in offer
        self.mirror = sync126.Mirror(self.target.pair, references=True, history=True)
        self.session = stream.Session("blender-a", {})
        self.peer = dict(peer="blender-a", session=generation)
        self.send(dict(t="ll125", v=1, ready=True, scene="s", **self.peer))
        self.send(dict(t="sync126", mode="protect", **self.scope, **self.peer))

    def send(self, msg, data=b""):
        self.mirror.dispatch(self.session, self.target, msg, data)

    def revision(self, oid, revision, op="final", x=0):
        root = op != "final"
        header = dict(type="revision126", object=str(oid), component="root" if root else "mesh",
                      asset="", op=op, revision=str(revision), **self.scope)
        msg = dict(t="restore126" if op == "restore" else "delete") if root else dict(MESH, meshSource="mesh_17")
        self.send(dict(msg, id=oid, revision126=header, **self.peer), b"" if root else room_glb(x=x))


def drain(pair):
    lines = [json.loads(line) for line in pair.session.outgoing.splitlines()]
    pair.session.outgoing.clear()
    return lines


def poll(pair, ticket):
    data = bytearray()
    while True:
        pair.send(dict(t="referencePoll127", request=str(ticket), offset=len(data), **pair.scope, **pair.peer))
        lines = drain(pair)
        assert 1 <= len(lines) <= 16
        for chunk in lines:
            assert chunk["t"] == "referenceChunk127" and chunk["offset"] == len(data)
            assert chunk["request"] == str(ticket) and all(chunk[k] == v for k, v in pair.peer.items())
            data.extend(base64.b64decode(chunk["data"], validate=True))
        if len(data) == lines[-1]["total"]:
            return json.loads(data)


def check_saved(pair, cube, row):
    import blendity_livelink as addon
    from unittest.mock import patch
    link = addon._Link()
    link.session, link.mirror126, link.saved = pair.session, pair.mirror, pair.mirror.saved
    link.destination = bpy.context.scene
    empty = dict(complete=False, rows=[], deleted=[])
    pair.send(dict(t="save1549", autosaves=False, epoch="test"))
    with patch.object(addon, "LINK", link), patch.object(addon, "_pair", return_value="p/b/s"):
        bpy.app.handlers.save_pre.append(addon._save_pre)
        bpy.app.handlers.save_post.append(addon._save_post)
        try:
            bpy.ops.wm.save_mainfile()
            assert poll(pair, 1) == dict(empty, rows=[row])
            pair.send(dict(t="savedAck1549", request="1"))
            cube.location.x += 2
            bpy.context.view_layer.update()
            path = bpy.data.filepath
            copy = str(Path(path).with_name("recovery.blend"))
            bpy.ops.wm.save_as_mainfile(filepath=copy, check_existing=False, copy=True)
            assert bpy.data.filepath == path and not drain(pair)
            assert poll(pair, 2) == empty
            bpy.ops.wm.save_mainfile()
            assert drain(pair) == [dict(t="saved1549")]
            for _ in range(10):
                bpy.ops.wm.save_mainfile()
                assert not drain(pair)
            cube.location.x -= 2
            bpy.context.view_layer.update()
            delta = poll(pair, 3)
            assert len(delta["rows"]) == 1 and delta["rows"] != [row]
            pair.send(dict(t="savedAck1549", request="2"))
            assert poll(pair, 4) == delta
            pair.send(dict(t="savedAck1549", request="4"))
            assert poll(pair, 5) == empty
            bpy.ops.wm.save_mainfile()
            assert drain(pair) == [dict(t="saved1549")]
            assert poll(pair, 6) == dict(empty, rows=[row])
            pair.send(dict(t="savedAck1549", request="6"))
            other = bpy.data.scenes.new("Unpaired")
            bpy.context.window.scene = other
            try:
                bpy.ops.wm.save_mainfile()
                assert not drain(pair) and link.saved.origin[1] == link.destination.session_uid
            finally:
                bpy.context.window.scene = link.destination
                bpy.data.scenes.remove(other)
            bpy.ops.wm.save_mainfile()
            assert not drain(pair) and poll(pair, 7) == empty
            pair.send(dict(t="save1549", autosaves=True, epoch="fresh"))
            assert poll(pair, 8) == dict(empty, rows=[row])
            print("PASS Blender saved-only, copy exclusion, scene scope, ten unchanged saves, retry and epoch")
        finally:
            bpy.app.handlers.save_pre.remove(addon._save_pre)
            bpy.app.handlers.save_post.remove(addon._save_post)
            pair.mirror.save_mode = False


def check_wire(pair, cube, row):
    pair.send(dict(t="inventory126", revision="10", mode="protect", catalog126=1,
                   objects=["17", "18"], **pair.scope, **pair.peer))
    ready, = drain(pair)
    assert ready["action"] == "ready"
    check_saved(pair, cube, row)
    assert poll(pair, 11) == dict(complete=False, rows=[row], deleted=[])
    cube.hide_set(True)
    assert poll(pair, 12)["deleted"] == []
    bpy.data.objects.remove(cube, do_unlink=True)
    identity = {key: row[key] for key in ("object", "component", "asset")}
    assert poll(pair, 13) == dict(complete=False, rows=[], deleted=[identity])

    header = dict(type="revision126", object="17", component="mesh", asset="", op="final",
                  revision="14", **pair.scope)
    msg = dict(MESH, meshSource="mesh_17", instanceMode="follow", history127=True,
               revision126=header, **pair.peer)
    prior = pair.target.collection[sync126.PREFIX + "17"]
    active = pair.target._get(17).data
    for attempt in range(2):
        probe = dict(msg, prepare127=True, revision126=dict(header, op="preview"))
        pair.send(probe, room_glb(x=.5))
        assert drain(pair) == [dict(pair.session.binding, t="ll125_ack", feature="history127",
                                    owner="17", revision="14", status="prepared", v=1, version=1)]
        assert pair.target.collection[sync126.PREFIX + "17"] == prior
        assert pair.mirror.overlay.route is None and active.vertices[0].co.x == 0
        assert pair.target._get(17).data == pair.target._get(18).data == active
        if attempt == 0:
            # Lose the prepared receipt and reconnect without a final.
            pair.mirror.close()
            pair = Pair("retry")
            pair.send(dict(t="sync"))
            pair.send(OBJECT)
            pair.send(dict(OBJECT, id=18, name="Follower", position=[3, 0, 0]))
            pair.send(dict(t="sync_end"))
            msg = dict(msg, **pair.peer)
    try:
        pair.send(probe, room_glb(x=.5, failure="position"))
    except ValueError:
        assert not drain(pair) and active.vertices[0].co.x == 0
        assert pair.target.collection[sync126.PREFIX + "17"] == prior
    else:
        raise AssertionError("Corrupt preparation accepted")
    pair.send(msg, room_glb(x=.5))
    assert pair.target._get(17).data == pair.target._get(18).data
    assert pair.target._get(18).data.vertices[0].co.x == .5
    assert drain(pair) == [dict(pair.session.binding, t="ll125_ack", feature="history127",
                                owner="17", revision="14", status="applied", v=1, version=1)]
    try:
        pair.send(msg, room_glb(x=.75))
    except ValueError:
        assert not drain(pair) and pair.target._get(17).data.vertices[0].co.x == .5
    else:
        raise AssertionError("Stale history replacement accepted")
    pair.mirror.close()
    reopened = Pair("after-final")
    assert reopened.target._get(17).data == reopened.target._get(18).data
    assert reopened.target._get(17).data.vertices[0].co.x == .5
    record = json.loads(reopened.target.collection[sync126.PREFIX + "17"])
    assert record["stamps"]["mesh"] == [14, "final"]
    check_refusal(reopened)
    reopened.mirror.close()
    print("PASS interrupted prepare, corrupt preparation, retry and retained final after reconnect")
    print("PASS native paired reference chunks, confirmed deletion and history receipt")


def check_refusal(pair):
    pair.send(dict(t="sync"))
    pair.send(OBJECT)
    pair.send(dict(OBJECT, id=18, name="Follower", position=[3, 0, 0]))
    pair.send(dict(t="sync_end"))
    first, second = pair.target._get(17), pair.target._get(18)
    active = first.data
    header = dict(type="revision126", object="17", component="mesh", asset="", op="final",
                  revision="15", **pair.scope)
    final = dict(MESH, meshSource="mesh_17", instanceMode="follow", history127=True, guard127=True,
                 revision126=header, **pair.peer)
    receipt = dict(pair.session.binding, t="ll125_ack", feature="history127",
                   owner="17", revision="15", v=1, version=1)
    data = room_glb(x=.75)
    pair.send(dict(final, prepare127=True, revision126=dict(header, op="preview")), data)
    assert drain(pair) == [dict(receipt, status="prepared", phase="prepare")]
    assert first.data == second.data == active and active.vertices[0].co.x == .5
    # A local rig on the follower invalidates the shared write after preparation.
    rig = second.modifiers.new("Local rig", "ARMATURE")
    for attempt in range(2):
        pair.send(final, data)
        assert drain(pair) == [dict(receipt, status="rejected", phase="final")]
        assert first.data == second.data == active and active.vertices[0].co.x == .5
        record = json.loads(pair.target.collection[sync126.PREFIX + "17"])
        assert record["stamps"]["mesh"] == [15, "rejected"]
        if attempt == 0:
            second.modifiers.remove(rig)
    # Only a new decision may update the now-compatible target.
    next_header = dict(header, revision="16")
    pair.send(dict(final, prepare127=True, revision126=dict(next_header, op="preview")), data)
    assert drain(pair) == [dict(receipt, revision="16", status="prepared", phase="prepare")]
    pair.send(dict(final, revision126=next_header), data)
    assert drain(pair) == [dict(receipt, revision="16", status="applied")]
    assert first.data == second.data == active and active.vertices[0].co.x == .75
    print("PASS guarded prepare, local rig refusal, terminal replay rejection and fresh final")


def check_pixels(pair, folder):
    scene = bpy.context.scene
    settings = scene.render.image_settings
    settings.file_format = "OPEN_EXR"
    settings.color_depth = "32"
    settings.exr_codec = "ZIP"
    source = bpy.data.images.new("HDR test", width=1, height=1, float_buffer=True)
    source.pixels[:] = [4, .25, .5, 1]
    path = folder / "test.exr"
    source.save_render(str(path), scene=scene)
    bpy.data.images.remove(source)
    before = set(bpy.data.images.keys())
    overlay = pair.mirror.overlay
    msg = dict(width=1, height=1, format="exr", non_color=False, key=1)
    try:
        overlay.show(pair.target, 17, "map", msg, path.read_bytes())
        assert abs(float(overlay.data[1][0]) - 4) < .001
        assert set(bpy.data.images.keys()) == before and not pair.target.textures
    finally:
        overlay.clear()


def check_references():
    rows = list(snapshot.reference_rows(bpy.context))
    assert len(rows) == 1, rows
    row = rows[0]
    assert len(row["positions"]) == 16 * 3 and len(row["triangles"]) == 24 * 3
    assert row["world"][12:15] == [3, 5, -4]
    assert not set(row).intersection(("materials", "scripts", "modifiers", "textures"))
    return row


def check_export_only(folder):
    pair = Pair("images")
    pair.send(dict(t="sync"))
    pair.send(dict(OBJECT, id=19, materials=[701, 702]))
    pair.send(dict(t="material", key=701, material126="oak",
                   maps={"Base Map": dict(texture=7, non_color=False)}))
    pair.send(dict(MESH, id=19, meshSource="mesh_19", instanceMode="follow"), room_glb())
    pair.send(dict(t="sync_end"))
    obj = pair.target._get(19)
    component = "map_3_oak_Base_Map"

    def deliver(revision, mode, width, data):
        header = dict(type="revision126", object="19", component=component, asset="material_oak",
                      op="final", revision=str(revision), **pair.scope)
        pair.send(dict(t="texture", key=7, width=width, height=1, format="exr", non_color=False,
                       import_mode=mode, revision126=header, **pair.peer), data)
        record = json.loads(pair.target.collection[sync126.PREFIX + "19"])
        assert record["stamps"][component] == [revision, "final"]

    original = (folder / "test.exr").read_bytes()
    path = folder / "replacement.exr"
    source = bpy.data.images.new("Replacement", width=2, height=1, float_buffer=True)
    source.pixels[:] = [.125, .5, .25, 1] * 2
    source.save_render(str(path), scene=bpy.context.scene)
    bpy.data.images.remove(source)
    replacement = path.read_bytes()
    before = set(bpy.data.images.keys())
    empty = obj.data.materials[0]
    deliver(21, "export_only", 2, replacement)
    assert obj.data.materials[0] == empty and 7 not in pair.target.textures
    assert set(bpy.data.images.keys()) == before
    deliver(22, "automatic", 1, original)
    image = pair.target.textures[7]
    material = obj.data.materials[0]
    assert any(getattr(node, "image", None) == image for node in material.node_tree.nodes)
    before = set(bpy.data.images.keys())
    deliver(23, "export_only", 2, replacement)
    assert obj.data.materials[0] == material and pair.target.textures[7] == image
    assert tuple(image.size) == (1, 1) and abs(image.pixels[0] - 4) < .001
    assert set(bpy.data.images.keys()) == before and not pair.session.outgoing
    pair.mirror.close()
    print("PASS native export_only leaves empty and managed bindings intact and releases staged EXRs")


def run(folder):
    cube = bpy.context.scene.objects["Cube"]
    cube.location = (3, 4, 5)
    array = cube.modifiers.new("Two cubes", "ARRAY")
    array.count = 2
    array.relative_offset_displace = (2, 0, 0)
    pair = Pair("first")
    pair.send(dict(t="sync"))
    pair.send(OBJECT)
    pair.send(dict(OBJECT, id=18, name="Follower", position=[3, 0, 0]))
    pair.send(dict(t="sync_end"))
    pair.revision(17, 1)
    pair.revision(18, 2)
    assert pair.target._get(17).data == pair.target._get(18).data
    check_pixels(pair, folder)
    row = check_references()
    assert len(cube.data.vertices) == 8 and not pair.session.outgoing
    path = str(folder / "paired.blend")
    bpy.ops.wm.save_as_mainfile(filepath=path, check_existing=False)
    check_wire(pair, cube, row)
    pair.mirror.close()
    bpy.ops.wm.open_mainfile(filepath=path, load_ui=False)
    pair = Pair("second")
    a, b = pair.target._get(17), pair.target._get(18)
    assert a.data == b.data and a.data.users == 2 and row == check_references()
    pair.revision(18, 3, "delete")
    assert b.hide_viewport and b.data != a.data
    pair.revision(17, 4, x=.25)
    assert a.data.vertices[0].co.x == .25 and b.data.vertices[0].co.x == 0
    pair.revision(18, 5, "restore")
    try:
        pair.revision(18, 3, "delete")
    except ValueError:
        assert not b.hide_viewport
    else:
        raise AssertionError("Stale archive accepted")
    pair.revision(18, 6, x=.25)
    assert a.data == b.data and a.data.users == 2
    assert row == check_references() and not pair.session.outgoing
    pair.mirror.close()
    tracked = {}
    assert list(snapshot.reference_rows(bpy.context, tracked=tracked)) == [row]
    local = bpy.context.scene.objects["Cube"]
    local.hide_set(True)
    assert sync126._destroyed_references(tracked, bpy.data.objects) == []
    bpy.data.objects.remove(local, do_unlink=True)
    assert sync126._destroyed_references(tracked, bpy.data.objects) == [
        {key: row[key] for key in ("object", "component", "asset")}]
    collection = bpy.data.collections.new("Chair")
    for i in range(2):
        mesh = bpy.data.meshes.new("Part")
        mesh.from_pydata([(0,0,0),(1,0,0),(0,1,0)], [], [(0,1,2)])
        part = bpy.data.objects.new("Piece", mesh)
        part.location.x = i
        collection.objects.link(part)
    for i in range(2):
        chair = bpy.data.objects.new("Chair", None)
        chair.instance_type = "COLLECTION"
        chair.instance_collection = collection
        chair.location.x = i * 4
        bpy.context.scene.collection.objects.link(chair)
    bpy.context.view_layer.update()
    rows = [r for r in snapshot.reference_rows(bpy.context) if "group" in r]
    assert len(rows) == 4 and len({r["group"] for r in rows}) == 2
    assert all(r["groupCount"] == 2 and r["name"].startswith("Chair") for r in rows)
    assert sorted(r["world"][12] - r["groupWorld"][12] for r in rows) == [0,0,1,1]
    print("PASS placed collection names and child transforms")
    print("PASS Blender reload, evaluated references, shared archive, float preview and local exclusion")


if __name__ == "__main__":
    if not bpy.app.background or bpy.data.filepath or "--factory-startup" not in sys.argv:
        raise RuntimeError("A fresh, unsaved background Blender is required")
    with TemporaryDirectory(prefix="blendity-qualification-") as directory:
        run(Path(directory))
        check_export_only(Path(directory))
