# SPDX-License-Identifier: GPL-2.0-or-later
import bpy
import json
import os
from pathlib import Path
import sys
import time

root = Path(os.environ["LL_RUN"])
sys.path.insert(0, str(Path(__file__).parent / "bridges/blender"))
from blendity_livelink import _Link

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
            (root / "lost").write_text(str(time.time_ns() // 1000000))
        if (root / "up").exists():
            restarted = True
            link.connect(port)
    if link.applier and link.applier.binding:
        for index in (1, 2, 4, 5):
            if index in observed or not (root / f"read{index}").exists():
                continue
            objects = [o for o in link.applier.objects.values() if o and o.name.startswith("LL1130")]
            box = next((o for o in objects if o.name == "LL1130Box"), None)
            if box is None:
                continue
            row = dict(session=link.applier.binding["session"], x=abs(box.location.x),
                       victim=any(o.name == "LL1130Delete" for o in objects),
                       objects=[dict(name=o.name, type=o.type, location=list(o.location),
                                     data=str(o.data), energy=getattr(o.data, "energy", None),
                                     lens=getattr(o.data, "lens", None)) for o in objects],
                       materials=[str(m) for m in getattr(box.data, "materials", [])],
                       version=bpy.app.version_string, ms=time.time_ns() // 1000000)
            (root / f"blender{index}.json").write_text(json.dumps(row))
            observed.add(index)
    time.sleep(.01)
link.disconnect()
