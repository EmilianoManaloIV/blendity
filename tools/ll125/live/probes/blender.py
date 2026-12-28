# SPDX-License-Identifier: GPL-2.0-or-later
import bpy
import json
import math
import os
from pathlib import Path
import sys
import time

root = Path(os.environ["LL_RUN"])
sys.path.insert(0, str(Path(__file__).parent / "bridges/blender"))
from blendity_livelink import _Link, bl_info
sys.path.insert(0, str(Path(__file__).parent))
from blender_readback import Observer, milliseconds, live_objects

observer = Observer(bpy, root)

link = _Link()
port = int(os.environ["LL_PORT"])
link.connect(port)
deadline = time.monotonic() + 1800
observed = set()
restarted = False
while not (root / "done").exists():
    if time.monotonic() > deadline:
        raise TimeoutError()
    link.tick()
    if (root / "done").exists():
        break
    if link.sock is None and link.pending is None:
        if restarted or not (root / "down").exists():
            raise RuntimeError(link.status)
        if not (root / "lost").exists():
            observer.disconnects.append(milliseconds())
            (root / "lost").write_text(str(observer.disconnects[-1]))
        if (root / "up").exists():
            restarted = True
            link.connect(port)
    if link.applier and link.applier.binding:
        if restarted and not observer.reconnects:
            observer.reconnects.append(milliseconds())
        for index in (1, 2, 4, 5):
            if index in observed or not (root / f"read{index}").exists():
                continue
            if not (root / "source1.json").exists():
                continue
            current = live_objects(link.applier, {})
            objects = [o for name, o in current.items() if name.startswith("LL1130")]
            box = next((o for o in objects if o.name == "LL1130Box"), None)
            if box is None:
                observer.capture(link, index, dict(session=link.applier.binding.get("session"),
                                                    version=bpy.app.version_string))
                observed.add(index)
                continue
            row = dict(session=link.applier.binding["session"], x=abs(box.location.x),
                       victim=any(o.name == "LL1130Delete" for o in objects),
                       objects=[dict(name=o.name, type=o.type, location=list(o.location),
                                     data=str(o.data), energy=getattr(o.data, "energy", None),
                                     lens=getattr(o.data, "lens", None)) for o in objects],
                       materials=[str(m) for m in getattr(box.data, "materials", [])],
                       version=bpy.app.version_string, ms=time.time_ns() // 1000000)
            camera = next((o for o in objects if o.name == "LL1130Camera" and o.type == "CAMERA"), None)
            row["fov"] = math.degrees(camera.data.angle_y) if camera else None
            row["vertices"] = len(box.data.vertices) if box.type == "MESH" else -1
            groups = {}
            for obj in current.values():
                if obj and "blendity_vg1" in obj:
                    try:
                        for group in json.loads(obj["blendity_vg1"])["groups"]:
                            groups[group["group"]] = group["enabled"]
                    except (ValueError, KeyError, TypeError):
                        row["group_error"] = obj.name
            row["groups"] = groups
            world = bpy.context.scene.world
            if world and world.node_tree:
                nodes = world.node_tree.nodes
                if "BL Ramp" in nodes:
                    stops = nodes["BL Ramp"].color_ramp.elements
                    row["gradient"] = [list(stop.color)[:3] for stop in stops]
                if "BL Background" in nodes:
                    row["strength"] = nodes["BL Background"].inputs["Strength"].default_value
            row["bridgeVersion"] = ".".join(map(str, bl_info["version"]))
            observer.capture(link, index, row)
            observed.add(index)
    time.sleep(.01)
link.disconnect()
