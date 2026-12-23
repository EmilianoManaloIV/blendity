# SPDX-License-Identifier: GPL-2.0-or-later
"""Emit bound lights=1 bodies for an isolated replay and check optional linear lux readings."""
import argparse
import json
import math
from pathlib import Path


def cases():
    spot = dict(ordinal=0, position=[1, 2, 3], forward=[0, 0, 1], up=[0, 1, 0],
                kind=2, unit=2, assumed_unit=0, intensity=100, color=[1, 1, 1],
                kelvin=0, range_m=100, inner_deg=20, outer_deg=40, width_m=1,
                height_m=1, mode=0, shadows=2, shadow_strength=1,
                shadow_radius_m=0, shadow_angle_deg=0)
    yield 1, [spot]
    yield 2, [dict(spot, kind=4, unit=3)]  # unsupported disc keeps the spot
    yield 3, [dict(spot, kind=0, unit=1, forward=[1, 0, 0])]
    yield 1, [spot]  # stale, still a sun
    yield 4, []


def verify(measured):
    # Normal incidence white receiver, no other lights, GI, exposure or occlusion.
    for name, expected in (("lux_1m", 100), ("lux_2m", 25)):
        if not math.isclose(measured[name], expected, rel_tol=0.02):
            raise ValueError(name)
    if measured["sun_forward"] != [0, 1, 0] or measured["remaining"] != 0:
        raise ValueError("sun direction or retirement")


if __name__ == "__main__":
    parser = argparse.ArgumentParser()
    parser.add_argument("--measurements", type=Path)
    args = parser.parse_args()
    for rev, lights in cases():
        print(json.dumps(dict(t="ll125_lights", feature="lights", v=1, version=1,
                              peer="unreal-a", scene="room", session="s1", owner="42",
                              revision=str(rev), body=dict(type="lights", lights=lights))))
    if args.measurements:
        verify(json.loads(args.measurements.read_text(encoding="utf-8")))
