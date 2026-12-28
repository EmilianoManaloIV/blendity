# SPDX-License-Identifier: GPL-2.0-or-later
"""Hub only. blender -b --factory-startup --python-exit-code 1 -P tools/ll125/tests/1115/blender_probe.py"""
from pathlib import Path
import sys
from tempfile import TemporaryDirectory
from unittest.mock import Mock

import bpy

sys.path.insert(0, str(Path(__file__).resolve().parents[4] / "bridges/blender"))
import blendity_livelink as addon


def reconnect():
    link = addon.LINK
    link.disconnect()
    link.sock = Mock()
    link.sock.recv.side_effect = BlockingIOError
    link.destination = bpy.context.scene
    link.session = addon._stream.Session("test", {})
    link.stream.feed(b'{"t":"sync"}\n{"t":"object","id":7,"name":"Mirror","kind":"empty","position":[0,0,0],"rotation":[0,0,0,1],"scale":[1,1,1]}\n{"t":"sync_end"}\n')
    link.tick()
    return link


def exercise(folder):
    local = bpy.data.collections.new("Blendity Live Link")
    bpy.context.scene.collection.children.link(local)
    selected = bpy.context.active_object
    assert selected.type == "MESH" and selected.select_get()
    bpy.ops.object.mode_set(mode="EDIT")
    link = reconnect()
    assert link.applier is None
    link = reconnect()
    assert link.applier is None and bpy.context.mode == "EDIT_MESH"
    bpy.ops.object.mode_set(mode="OBJECT")
    link.tick()
    assert link.messages == 3 and link.applier.collection != local
    assert not local.objects and bpy.context.active_object == selected and selected.select_get()
    token = link.applier.collection["blendity_mirror"]
    path = str(folder / "mirror.blend")
    bpy.ops.wm.save_as_mainfile(filepath=path)
    bpy.ops.wm.read_factory_settings(use_empty=True)
    assert link.sock is None and link.applier is None
    other = reconnect().applier.collection["blendity_mirror"]
    assert other != token
    second = str(folder / "second.blend")
    bpy.ops.wm.save_as_mainfile(filepath=second)
    for name, expected in ((path, token), (second, other)):
        bpy.ops.wm.open_mainfile(filepath=name)
        assert link.sock is None and link.applier is None
        mirror = reconnect().applier.collection
        assert mirror["blendity_mirror"] == expected
        assert sum(o.get("blendity_id") == 7 for o in bpy.context.scene.objects) == 1
    print("PASS 1115 Edit Mode, selection, reconnect, two files and reopen")


if __name__ == "__main__":
    if not bpy.app.background or bpy.data.filepath:
        raise RuntimeError("Use isolated factory startup in background mode")
    bpy.app.handlers.load_pre.append(addon._on_load_pre)
    try:
        with TemporaryDirectory() as tmp:
            exercise(Path(tmp))
    finally:
        addon.LINK.disconnect()
        bpy.app.handlers.load_pre.remove(addon._on_load_pre)
