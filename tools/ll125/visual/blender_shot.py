# SPDX-License-Identifier: GPL-2.0-or-later
"""Blender background script called by capture.py."""
import json
from pathlib import Path
import sys

import bpy

sys.path.insert(0, str(Path(__file__).resolve().parents[3] / "bridges/blender"))
from blendity_livelink import compare_capture

folder = Path(sys.argv[sys.argv.index("--") + 1])
sheet = json.loads((folder / "sheet.json").read_text(encoding="utf8"))
scene = bpy.context.scene
request = sheet["blender"]
for key in ("profile", "scene", "eye"):
    if request[key] != sheet[key]:
        raise ValueError(key)
compare_capture.capture(scene, scene.camera, request, folder / "native")
