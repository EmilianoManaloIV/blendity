# SPDX-License-Identifier: GPL-2.0-or-later
"""Run with py -3 -B or Blender --background --factory-startup --python-exit-code 1 -P."""
import json
from pathlib import Path
import sys
import tempfile

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE))
from ac123_test import BOX, SET, discovery, rejected, stream
import vg124

AC = dict(SET, id=10, motion="static", parts=[dict(BOX, trigger=True), dict(BOX, part="2")])
PART = dict(id="31", owner="10", part="1", source=AC["source"], enabled=True, shape="part")
ROOM = dict(id="32", owner="11", part="0", source="0", enabled=False, shape="box",
            local=[1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1], half=[1, 2, 3])
AUDIO = dict(id="42", label="Echo", purpose="audio", version=1, key="hall",
             fields={"gain": dict(type="number", value=0.5)})
GROUP = dict(t="vg1", group="100", seq="1", op="set", index=0, count=1, name="Lobby",
             enabled=True, priority=0, weight=1, distance=0, transition=0, mask=4294967295,
             actors=True, cameras=True, listeners=True, color=[1, 0, 0, 1], profiles=["42", "99"],
             effects=[AUDIO], members=[PART, ROOM])
KEY = vg124.KEY


def groups(owner):
    record = json.loads(owner[KEY])
    assert record["version"] == 1
    return record["groups"]


def replay():
    hello = discovery.hello("Blender 5.2")
    assert len(hello) <= 512 and json.loads(hello)["vg"] == 1
    for bad in (b'{"t":"vg1","bin":1}', b'{"t":"vg1","op":1,"op":2}', b'{"t":"vg1"' + b' ' * (1 << 20)):
        reader = stream.Stream()
        reader.feed(bad + b"\n")
        rejected(reader.next_message)
    objects = {10: {"blendity_collider": json.dumps(AC)}, 11: {}}
    link = vg124.Receiver(objects.get)
    first = dict(GROUP, members=[PART], count=2)
    last = dict(first, index=1, members=[ROOM])
    link.accept(first)
    assert KEY not in objects[10]
    rejected(lambda: link.accept(dict(first, members=[ROOM])))
    link.accept(last)  # stale sequence ignored after interruption
    assert KEY not in objects[11]
    link.accept(dict(first, seq="2"))
    link.accept(dict(last, seq="2"))
    link.accept(dict(GROUP, group="101", enabled=False, members=[ROOM]))
    assert groups(objects[10])[0]["members"] == [PART]
    assert [g["group"] for g in groups(objects[11])] == ["100", "101"]
    link.accept(dict(t="vg1", op="unavailable", group="100", seq="3"))
    link.accept(GROUP)
    assert KEY not in objects[10] and not groups(objects[11])[0]["enabled"]
    link.accept(dict(t="vg1", op="remove", group="101", seq="2"))
    for bad in ([PART, PART], [dict(PART, part="2")], [dict(PART, source="1")],
                [ROOM, dict(PART, owner="12")], [dict(ROOM, half=[1, -1, 1])]):
        link.reset()
        rejected(lambda: link.accept(dict(GROUP, members=bad)))
        assert all(KEY not in obj for obj in objects.values())
    objects.update({i: {} for i in range(20, 40)})
    many = [dict(ROOM, owner=str(i), id=str(i)) for i in range(20, 40)]
    rejected(lambda: link.accept(dict(GROUP, group="201", name="x"*900000, members=many)))
    assert all(KEY not in obj for obj in objects.values())
    link.reset()
    link.accept(first)
    link.invalidate(10, collider_only=True)
    link.accept(last)
    assert KEY not in objects[10] and KEY not in objects[11]
    link.accept(dict(first, seq="2", members=[ROOM]))
    link.invalidate(11)
    objects[11] = {}
    link.accept(dict(last, seq="2", members=[PART]))
    assert KEY not in objects[10] and KEY not in objects[11]
    link.accept(dict(first, seq="3", members=[ROOM]))
    link.invalidate(11, collider_only=True)
    link.accept(dict(last, seq="3", members=[PART]))
    assert groups(objects[11])[0]["members"] == [ROOM]
    print("VG124 Python replay passed")


def blender_replay(bpy):
    from blendity_livelink import BLENDITY_PT_volume_groups as panel
    from blendity_livelink.apply import Applier

    bpy.utils.register_class(panel)
    link = Applier(bpy.context.scene)
    for oid in (10, 11):
        link.apply(dict(t="object", id=oid, position=[0]*3, rotation=[0, 0, 0, 1], scale=[1]*3))
    link.objects[10]["manual"] = "keep"
    reader = stream.Stream()
    for msg in (AC, GROUP, dict(GROUP, group="101", members=[ROOM])):
        reader.feed(json.dumps(msg).encode() + b"\n")
        link.apply(*reader.next_message())
    with tempfile.TemporaryDirectory() as folder:
        path = str(Path(folder) / "groups.blend")
        bpy.ops.wm.save_as_mainfile(filepath=path, check_existing=False)
        bpy.ops.wm.open_mainfile(filepath=path)
        link = Applier(bpy.context.scene)
        obj = link.objects[10]
        bpy.context.view_layer.objects.active = obj
        assert panel.poll(bpy.context)
        assert groups(obj)[0]["effects"] == [AUDIO] and groups(obj)[0]["members"] == [PART]
        assert len(groups(link.objects[11])) == 2
        link.apply(dict(t="sync"))
        assert KEY not in obj and obj["manual"] == "keep"
        link.apply(AC)
        link.apply(GROUP)
        bpy.data.objects.remove(link.objects[11], do_unlink=True)
        link.apply(dict(t="object", id=11, position=[0]*3, rotation=[0, 0, 0, 1], scale=[1]*3))
        assert KEY not in obj and KEY not in link.objects[11]
        link.apply(dict(GROUP, seq="2"))
        assert KEY in obj
        link.apply(dict(t="delete", id=11))
        assert KEY not in obj and json.loads(obj["blendity_collider"]) == AC
        link.apply(dict(GROUP, members=[PART], seq="3"))
        assert KEY in obj
        link.apply(dict(t="colliderSet", v=2, id=10, seq="9", op="remove"))
        assert KEY not in obj and obj["manual"] == "keep"
        link.apply(dict(t="object", id=11, position=[0]*3, rotation=[0, 0, 0, 1], scale=[1]*3))
        chunk = dict(GROUP, count=2, seq="4", members=[ROOM])
        link.apply(chunk)
        link.apply(dict(t="delete", id=11))
        link.apply(dict(t="object", id=11, position=[0]*3, rotation=[0, 0, 0, 1], scale=[1]*3))
        link.apply(dict(chunk, index=1, members=[dict(ROOM, id="33")]))
        assert KEY not in link.objects[11]
        link.apply(dict(GROUP, seq="5", members=[ROOM]))
        assert groups(link.objects[11])[0]["members"] == [ROOM]
    bpy.utils.unregister_class(panel)
    print("VG124 Blender replay passed")


if __name__ == "__main__":
    replay()
    if "bpy" in sys.modules:
        blender_replay(sys.modules["bpy"])
