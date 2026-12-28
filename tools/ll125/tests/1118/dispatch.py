# SPDX-License-Identifier: GPL-2.0-or-later
"""Joined CPU smoke. Optionally pass the path to 1115's blendity_livelink directory."""
import json
import math
import sys

from test_photometry import HDRI, PROBE, ROW, TestLight, message, p

if len(sys.argv) == 2:
    sys.path.insert(0, sys.argv[1])
from stream import Session

session = Session("blender-a", p.LL125_HANDLERS)
fixture = TestLight()
fixture.setUp()
link = fixture.link
link.scene.world = None
session.dispatch(link, dict(t="ll125", v=1, peer="blender-a", session="s1", scene="room", ready=True), b"")
for body, result in ((dict(type="lights", lights=[ROW]), "assumed candela"), (PROBE, "metadata only"),
                     (dict(HDRI, hdri_asset="0"), "unresolved asset")):
    session.dispatch(link, json.loads(json.dumps(message(body))), b"")
    assert result in link.status125, link.status125
    print(link.status125)
try:
    session.dispatch(link, dict(message(PROBE), session="stale"), b"")
except ValueError as exc:
    assert "session" in str(exc)
else:
    raise AssertionError("stale session was accepted")
assert math.isclose(fixture.obj.data.energy, 400*math.pi/683)
fixture.tearDown()
print("1118 joined dispatcher smoke passed")
