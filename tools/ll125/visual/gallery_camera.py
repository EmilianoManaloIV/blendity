# SPDX-License-Identifier: GPL-2.0-or-later
"""Shared gallery camera requests for staging and independent observation checks."""
import math

import visual
from visual import require


def camera(shot, defaults):
    for key in ("xyz", "target"):
        require(len(shot[key]) == 3 and all(map(visual.number, shot[key])), "invalid " + key)
    for v in (defaults["verticalFov"], shot.get("horizontal_fov_deg", 60)):
        require(visual.number(v) and 1 <= v <= 179, "invalid field of view")
    for v in (shot.get("near_m", .1), shot.get("lens_mm", 50)):
        require(visual.number(v) and v > 0, "invalid near or focal length")
    require(.001 <= shot.get("near_m", .1) <= 100, "near outside camera range")
    require(visual.number(shot.get("eye_offset_local_x_m", 0)), "invalid offset")
    dx, dy, dz = (t-p for t, p in zip(shot["target"], shot["xyz"]))
    require(math.hypot(dx, dz) > 1e-8, "undefined yaw")
    yaw = math.atan2(dx, dz)
    pitch = -math.atan2(dy, math.hypot(dx, dz))
    # Blendity local +Z, Y up. Shift parallel eyes along camera-local X.
    offset = shot.get("eye_offset_local_x_m", 0)
    x, y, z = shot["xyz"]
    position = [x + offset*math.cos(yaw), y, z - offset*math.sin(yaw)]
    sx, cx = math.sin(pitch/2), math.cos(pitch/2)
    sy, cy = math.sin(yaw/2), math.cos(yaw/2)
    quat = [cy*sx, sy*cx, -sy*sx, cy*cx]
    span = 36*1080/1920
    lens = span / (2*math.tan(math.radians(defaults["verticalFov"])/2))
    if "horizontal_fov_deg" in shot:
        lens = 18/math.tan(math.radians(shot["horizontal_fov_deg"])/2)
    lens = shot.get("lens_mm", lens)
    require(1 <= math.degrees(2*math.atan(span/(2*lens))) <= 179, "unsupported camera lens")
    return dict(position=position, quaternion=quat, euler=[math.degrees(pitch), math.degrees(yaw), 0],
                vertical_fov_deg=math.degrees(2*math.atan(span/(2*lens))),
                sensor_mm=36, lens=lens, near_m=shot.get("near_m", .1), far_m=1000,
                exposure_ev=shot.get("exposure_ev", defaults["exposureEV"]))
