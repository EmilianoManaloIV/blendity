# SPDX-License-Identifier: GPL-2.0-or-later
"""Run with py -3 -B or Blender --background --factory-startup --python-exit-code 1 -P."""
import copy
import json
from pathlib import Path
import sys
import tempfile

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE / "blendity_livelink"))
import ac123
import discovery
import stream

OWNER = 2**53 - 1
BOX = dict(part="1", shape="box", center=[-1, 2, 3], rotation=[0, 0, 0, 1],
           size=[1, 2, 3], layer=31, mask=4294967295, material="stone", trigger=False)
CAP = dict(BOX, part="2", shape="capsule", trigger=True, radius=.25, height=2,
           rotation=[.5, .5, .5, .5], material="glass", mask=0)
del CAP["size"]
HULL = dict(BOX, part=str(2**64 - 1), shape="hull", vertices=[[0, 0, 0], [0, 0, 1], [0, 1, 0], [-1, 0, 0]],
            triangles=[[0, 2, 1], [0, 3, 2], [0, 1, 3], [1, 2, 3]])
del HULL["size"]
SET = dict(t="colliderSet", v=2, id=OWNER, seq="8", op="set", motion="moving",
           source=str(2**64 - 1), parts=[BOX, CAP, HULL])
REMOVE = dict(t="colliderSet", v=2, id=OWNER, seq="9", op="remove")


def rejected(action):
    try:
        action()
    except ValueError:
        return
    raise AssertionError("expected rejection")


def replay():
    hello = discovery.hello("Blender 5.2")
    assert len(hello) <= 512 and json.loads(hello)["ac"]["mode"] == "metadata"
    assert json.loads(hello)["ac"]["parts"] == 65535
    large = dict(SET, parts=[dict(BOX, part=str(i + 1)) for i in range(156)])
    assert json.loads(ac123.snapshot(large, None, b"")[1]) == large
    large["parts"][-1]["part"] = "1"
    rejected(lambda: ac123.snapshot(large, None, b""))
    reader = stream.Stream()
    reader.feed(json.dumps(SET).encode() + b'\n{"t":"colliderSet","id":1,"id":2}\n')
    msg, att = reader.next_message()
    rejected(reader.next_message)
    for prefix in (b'{"t":"colliderSet"', b' { "t" : "colliderSet"'):
        reader = stream.Stream()
        reader.feed(prefix + b' ' * (1 << 20))
        rejected(reader.next_message)
    assert ac123.snapshot(dict(msg, motion="static", parts=[CAP]), None, att)
    event = ac123.snapshot(msg, None, att)
    assert json.loads(event[1]) == SET
    assert ac123.snapshot(msg, event, att) is None
    rejected(lambda: ac123.snapshot(dict(msg, source="1"), event, att))
    rejected(lambda: ac123.snapshot(dict(msg, source="0"), None, att))
    rejected(lambda: ac123.snapshot(dict(msg, parts=[CAP]), None, att))
    bad = copy.deepcopy(HULL)
    bad["triangles"][0].reverse()
    for part in (bad, dict(HULL, triangles=[[0, 1, 4]]*4), dict(CAP, height=.5),
                 dict(CAP, mask=True), dict(CAP, layer=32), dict(CAP, radius=float("nan")),
                 dict(CAP, part="1"), dict(CAP, size=[]), dict(CAP, rotation=[0]*4)):
        rejected(lambda: ac123.snapshot(dict(msg, parts=[BOX, part]), None, att))
    print("AC123 Python replay passed")


def blender_replay(bpy):
    sys.path.insert(0, str(HERE))
    from blendity_livelink import LINK, _on_load_pre
    from blendity_livelink.apply import Applier

    link = Applier(bpy.context.scene)
    obj = dict(t="object", id=OWNER, position=[-1, 2, 3], rotation=[.5]*4, scale=[-2, 3, 4])
    link.apply(obj)
    link.apply(dict(obj, id=2))
    link.apply(dict(SET, id=2))
    owner = link.objects[OWNER]
    manual = bpy.data.objects.new("Manual", None)
    link.collection.objects.link(manual)
    manual.parent = owner
    link.apply(dict(t="collider", id=OWNER, shape="sphere", radius=.5, center=[0]*3))
    link.apply(SET)
    link.apply(SET)
    assert list(owner.children) == [manual]
    with tempfile.TemporaryDirectory() as folder:
        path = str(Path(folder) / "linked.blend")
        bpy.ops.wm.save_as_mainfile(filepath=path, check_existing=False)
        # Exercise the persistent client's file change without enabling discovery.
        LINK.applier = link
        bpy.app.handlers.load_pre.append(_on_load_pre)
        try:
            bpy.ops.wm.open_mainfile(filepath=path)
        finally:
            bpy.app.handlers.load_pre.remove(_on_load_pre)
        LINK.disconnect()  # Connect first disconnects, after Blender invalidated the old scene.
        assert LINK.applier is None
        link = Applier(bpy.context.scene)
        owner = link.objects[OWNER]
        prop = "blendity_collider"
        assert json.loads(owner[prop]) == SET and owner.rigid_body is None
        assert tuple(owner.location) == (-1, -3, 2) and tuple(owner.scale) == (-2, 4, 3)
        assert tuple(owner.rotation_quaternion) == (.5, .5, -.5, .5)
        link.apply(dict(SET, seq="1", parts=[BOX]))
        assert json.loads(owner[prop])["parts"] == [BOX]
        link.apply(dict(REMOVE, seq="2", op="unavailable", reason="stale"))
        assert prop not in owner
        link.apply(SET)
        link.apply(REMOVE)
        link.apply(SET)
        assert prop not in owner and owner.children[0].name == "Manual"
        assert json.loads(link.objects[2][prop]) == dict(SET, id=2)
        # A fresh sync may come from an older sender without hasCollider.
        # Its retained owner must lose the last connection's collision.
        link.apply(dict(t="sync"))
        link.apply(obj)
        solid = dict(SET, seq="1", motion="static", parts=[BOX])
        sensor = dict(solid, seq="2", parts=[CAP])
        link.apply(solid)
        assert json.loads(owner[prop]) == solid
        link.apply(sensor)
        link.apply(solid)  # delayed replacement cannot re-enable solids
        assert json.loads(owner[prop]) == sensor
        link.apply(dict(t="sync"))
        link.apply(obj)
        assert prop not in owner and list(owner.children) == [bpy.data.objects["Manual"]]
        link.apply(solid)
        link.apply(dict(obj, name="Updated", hasCollider=True))
        assert json.loads(owner[prop]) == solid
        link.apply(dict(obj, hasCollider=False))
        assert prop not in owner
        link.apply(dict(t="collider", id=OWNER, shape="sphere", radius=.5, center=[0]*3))
        assert len(owner.children) == 2
        link.apply(dict(t="sync"))
        link.apply(dict(obj, hasCollider=True))
        assert prop not in owner and list(owner.children) == [bpy.data.objects["Manual"]]
        link.apply(dict(t="delete", id=OWNER))
        assert OWNER not in link.objects and bpy.data.objects["Manual"].parent is None
        assert prop in link.objects[2]
    print("AC123 Blender replay passed")


if __name__ == "__main__":
    replay()
    if "bpy" in sys.modules:
        blender_replay(sys.modules["bpy"])
