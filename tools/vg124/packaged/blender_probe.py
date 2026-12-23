# SPDX-License-Identifier: GPL-2.0-or-later
"""Run both phases with blender -b --factory-startup --disable-autoexec --python-exit-code 1 -P <this file>."""
import json
import os
from pathlib import Path
import sys


def snapshot(objects):
    owners = [obj for obj in objects if str(obj.get("blendity_id")) == "10"]
    if len(owners) != 1 or sum("blendity_vg1" in obj for obj in objects) != 1:
        raise ValueError("expected exactly one lobby owner and one metadata record")
    data = json.loads(owners[0]["blendity_vg1"])
    if data["version"] != 1 or len(data["groups"]) != 1:
        raise ValueError("expected a single version 1 lobby group")
    # Only the single-chunk transport envelope is absent from owner metadata.
    return {"groups": [dict(t="vg1", op="set", index=0, count=1, **data["groups"][0])]}


def main():
    import bpy

    phase = os.environ["VG_PHASE"]
    artifact = Path(os.environ["VG_ARTIFACT"])
    if phase == "bake":
        if artifact.exists() or artifact.suffix != ".blend":
            raise ValueError("expected a new scratch .blend file")
        sys.path.insert(0, str(Path(__file__).resolve().parents[3] / "bridges" / "blender"))
        from blendity_livelink.apply import Applier

        first, second = json.loads(Path(os.environ["VG_INPUT"]).read_text(encoding="utf-8"))["updates"]
        link = Applier(bpy.context.scene)
        link.apply(dict(t="object", id=10, position=[0]*3, rotation=[0, 0, 0, 1], scale=[1]*3))
        for update in (first, second):
            link.apply(update)
            if snapshot(bpy.context.scene.objects) != {"groups": [update]}:
                raise ValueError("Blender metadata differs from the applied lobby update")
        status = bpy.ops.wm.save_as_mainfile(filepath=str(artifact), check_existing=False)
    elif phase == "reopen":
        # No receiver import or message replay in the offline process.
        status = bpy.ops.wm.open_mainfile(filepath=str(artifact), use_scripts=False)
    else:
        raise ValueError("unknown Blender phase")
    if "FINISHED" not in status:
        raise RuntimeError(f"Blender {phase} failed")
    result = snapshot(bpy.context.scene.objects)
    with Path(os.environ["VG_RESULT"]).open("x", encoding="utf-8") as out:
        json.dump(result, out, allow_nan=False)


if __name__ == "__main__":
    main()
