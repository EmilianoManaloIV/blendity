"""Synthetic two-peer driver for protocol checks only."""
import json
import sys

from capture import Capture

request = json.load(sys.stdin)
apps = {}
for name in ("Unity", "Unreal"):
    trace = Capture("fixture", ["transform"])
    trace.mark("input", 0)
    trace.peak(200, 100, 1)
    trace.sent("transform", 44)
    trace.data["frames_ms"].extend([12, 15])
    trace.mark("visible", 27000000)
    trace.peak(150, 120, 0)
    apps[name] = trace.finish(540000, 27000000)
print(json.dumps(dict(synthetic=True, revision=request["side"], apps=apps,
                      context=dict(hardware="fixture", scene="room", cache="warm",
                                   path="move", input="sample", scenario="room_transform"))))
