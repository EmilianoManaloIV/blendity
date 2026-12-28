# SPDX-License-Identifier: GPL-2.0-or-later
"""Hub background Blender only. Pass -- path/to/1138/panel.glb from blender_receiver.py write."""
import json
from pathlib import Path
import struct
import sys
import zlib

import bpy

root = Path(__file__).resolve().parents[4]
sys.path[:0] = [str(root / "bridges/blender"), str(root / "tools/ll125/tests/1119")]
from blendity_livelink import apply, bulk, snapshot, stream
from test_decode import PAGE, BINDING

assert not bpy.data.filepath and bpy.app.background and "--factory-startup" in sys.argv
args = sys.argv[sys.argv.index("--") + 1:]
if args[0] == "reopen":
    bpy.ops.wm.open_mainfile(filepath=args[1])
    folder = bpy.data.collections["Blendity assets preview"]
    first, second = folder.objects
    assert first.data == second.data and snapshot._from_live_link(first)
    assert first.material_slots[0].material != second.material_slots[1].material
    preview = bpy.data.collections["Blendity atlas preview"].objects[0]
    tex = next(n.image for n in preview.data.materials[0].node_tree.nodes if n.type == "TEX_IMAGE")
    assert tex.packed_file and list(tex.pixels) == [2,0,0,1,0,1,0,1]
    assert snapshot._from_live_link(preview) and len(preview.data.uv_layers[1].uv) == 6
    receiver = apply.Applier(bpy.context.scene)
    receiver.atlas_items = {}
    receiver.atlas_pages = {5: b"stale"}
    receiver.on_sync({}, b"")
    assert not receiver.atlas_pages
    print("PASS bulk offline reopen and atlas-only sync")
    sys.exit(0)
panel = Path(args[0]).read_bytes()
a = apply.Applier(bpy.context.scene)
s = stream.Session("test", bulk.LL125_HANDLERS)
bound = dict(peer="test", scene="room", session="s1")
s.dispatch(a, dict(bound, t="ll125", v=1, ready=True), b"")
for oid in (7, 8):
    a.apply(dict(t="object", id=oid, kind="mesh", materials=[1, 2], position=[0]*3,
                 rotation=[0, 0, 0, 1], scale=[1]*3))
    a.apply(dict(t="mesh", id=oid, topology=1, verts=4), panel)
bpy.context.view_layer.update()
source = a._get(7)
original = source.data
original_uv = [tuple(point.vector) for point in original.uv_layers[1].uv]


def packet(feature, owner, revision, body, binary=b"", status="applied", partial=False):
    msg = dict(bound, t="ll125_" + feature, feature=feature, v=1, version=1,
               owner=str(owner), revision=str(revision), body=body)
    raw = json.dumps(msg).encode() + b"\n" + binary
    key = "assets/" + str(owner) if feature == "assets" else "atlas"
    wire = stream.Stream()
    for off in range(0, len(raw), 257):
        data = raw[off:off+257]
        frame = dict(bound, t="ll125_chunk", key=key, rev=str(revision), crc=zlib.crc32(raw),
                     offset=off, raw=len(data), codec="raw", total=len(raw), bin=len(data))
        wire.feed(json.dumps(frame).encode() + b"\n" + data)
        try:
            s.dispatch(a, *wire.next_message())
        except ValueError as exc:
            if status != "rejected":
                raise
            print("expected refusal", exc)
        if off + len(data) < len(raw):
            assert not s.outgoing
            if partial:
                return
    ack = json.loads(s.outgoing)
    assert ack["status"] == status and ack["revision"] == str(revision) and ack["owner"] == str(owner), ack
    s.outgoing.clear()


surface = dict(version=1, alpha=0, double_sided=True, cutoff=.5, opacity=1, base=[1]*3,
               emission=[0]*3, emission_strength=1, metallic=0, roughness=.5,
               normal_strength=1, maps=[dict(srgb=True)])
template = json.dumps(dict(ll125_surface=surface, channels=[0])).encode()
rows = [(1, "geometry", panel), (2, "material", template), (3, "texture", b"1 1 1\n\xff\0\0\xff"),
        (4, "texture", b"1 1 1\n\0\xff\0\xff")]
body = dict(remove=False, changed=1, invalidated=0, world=[int(i%5 == 0) for i in range(16)], triggers=False,
            material_keys=["2/3", "2/4"], ids=["1", "2", "3", "2", "4"], retire=[],
            create=[dict(id=str(i), kind=k, hex=data.hex()) for i, k, data in rows])
packet("assets", 7, 1, body, partial=True)
assert not getattr(a, "instances", None)
packet("assets", 7, 2, body)
packet("assets", 8, 3, dict(body, create=[]))
first, second = a.instances[7][0], a.instances[8][0]
assert first.data == second.data and first.material_slots[0].material == second.material_slots[0].material
assert first.material_slots[0].material != first.material_slots[1].material
assert [p.material_index for p in first.data.polygons] == [0, 1]
packet("assets", 7, 4, dict(body, create=[], material_keys=["2/4", "2/3"]), status="rejected")
assert a.instances[7][0] == first
remove = dict(remove=True, create=[], ids=[], material_keys=[], retire=[])
packet("assets", 7, 5, dict(remove, retire=["1"]), status="rejected")
packet("assets", 7, 6, remove)
assert second.data.users == 1
second["blendity_override"] = True
packet("assets", 8, 7, dict(remove, retire=["1", "2", "3", "4"]), status="rejected")
del second["blendity_override"]
packet("assets", 8, 7, dict(remove, retire=["1", "2", "3", "4"]))
assert not a.instances and not a.assets and not a.asset_materials

page = str(struct.unpack_from("<Q", BINDING, 4)[0])
binding = BINDING[:20] + struct.pack("<Q", bulk.placement(body["world"])) + BINDING[28:]
points = [(0, 0, 0), (1, 0, 0), (1, 1, 0), (0, 1, 0)]
corners = b"".join(struct.pack("<II5f", i, i, *points[i], *points[i][:2]) for i in (0, 1, 2, 0, 2, 3))
header = dict(pages=[dict(id=page, size=len(PAGE))], bindings=[dict(owner="7", size=56)],
              corners=[dict(owner="7", size=len(corners))], clears=[], directLights=[])
packet("atlas", 0, 1, header, PAGE + binding + corners)
item, mesh, mat, image = a.atlas_items[7][-1]
assert image.packed_file and list(image.pixels) == [2,0,0,1,0,1,0,1]
if len(args) > 1:
    assert not Path(args[1]).exists()
    packet("assets", 7, 8, body)
    packet("assets", 8, 9, dict(body, create=[]))
    bpy.ops.wm.save_as_mainfile(filepath=args[1], copy=True)
    packet("assets", 7, 10, remove)
    packet("assets", 8, 11, dict(remove, retire=["1", "2", "3", "4"]))
assert [tuple(p.vector) for p in mesh.uv_layers[1].uv] == [points[i][:2] for i in (0,2,1,0,3,2)]
packet("atlas", 0, 1, header, PAGE + binding + corners, "rejected")
packet("atlas", 0, 2, header, PAGE + binding + corners[:-4] + struct.pack("<f", 2), "rejected")
assert a.atlas_items[7][-1][0] == item
delta = dict(header, pages=[], corners=[])
packet("atlas", 0, 3, delta, binding)
source.location.x = 3
bpy.context.view_layer.update()
packet("atlas", 0, 4, delta, binding, "rejected")
source.location.x = 0
bpy.context.view_layer.update()
packet("atlas", 0, 4, dict(header, pages=[], bindings=[dict(owner="8", size=56)],
                            corners=[dict(owner="8", size=len(corners))]), binding + corners)
a.lighting_epoch = 1
packet("atlas", 0, 5, dict(delta, bindings=[], clears=["8"]))
packet("atlas", 0, 6, delta, binding, "rejected")
# A refreshed light signature with unchanged geometry may reuse the corners.
updated = binding[:28] + struct.pack("<Q", 14) + binding[36:]
packet("atlas", 0, 7, delta, updated)
source.scale.x = -1
bpy.context.view_layer.update()
mirror = list(body["world"])
mirror[0] = -1
reflected = updated[:12] + struct.pack("<QQ", 12, bulk.placement(mirror)) + updated[28:]
reverse = b"".join(corners[i*28:(i+1)*28] for i in (0, 2, 1, 3, 5, 4))
packet("atlas", 0, 8, dict(header, pages=[]), reflected + reverse)
assert [tuple(p.vector) for p in a.atlas_items[7][-1][1].uv_layers[1].uv] == [
    points[i][:2] for i in (0, 2, 1, 0, 3, 2)]
# A later failure in a multi-owner transfer must roll the first owner's resources back.
counts = lambda: tuple(len(group) for group in (bpy.data.objects, bpy.data.meshes,
                                                bpy.data.materials, bpy.data.images))
before = counts()
bad = dict(delta, bindings=[dict(owner=str(i), size=56) for i in (7, 8)])
packet("atlas", 0, 9, bad, reflected * 2, "rejected")
assert counts() == before and a.atlas_revision == 8
bpy.ops.ed.undo_push(message="Before atlas clear")
packet("atlas", 0, 10, dict(delta, bindings=[], clears=["7"]))
assert not a.atlas_items and not a.atlas_pages
assert source.data == original and [tuple(point.vector) for point in original.uv_layers[1].uv] == original_uv
bpy.ops.ed.undo_push(message="After atlas clear")
assert bpy.ops.ed.undo() == {"FINISHED"}
assert len(bpy.data.collections["Blendity atlas preview"].objects) == 1
print("PASS bulk assets, texture instances, shared retirement, UV2, placement, cached delta, clear, undo")
