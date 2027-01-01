# SPDX-License-Identifier: GPL-2.0-or-later
"""Check the ordinary recording and explicit SDK replays share a scene, offline."""
import json
from pathlib import Path
import unittest

ROOT = Path(__file__).resolve().parents[3]


def recording():
    with (ROOT / "tests/fixtures/livelink_stream.bin").open("rb") as stream:
        while line := stream.readline():
            frame = json.loads(line)
            stream.seek(frame.get("bin", 0), 1)
            yield frame


def explicit(kind):
    path = ROOT / "bridges/unity/SdkCheck" / ("Explicit" + kind + ".json")
    return json.loads(path.read_text(encoding="utf-8"))


class ExplicitComponents(unittest.TestCase):
    def test_ordinary_replay_exercises_inferred_setup_without_requesting_components(self):
        frames = list(recording())
        self.assertTrue(any(f["t"] == "avatar" for f in frames))
        self.assertTrue(any(f["t"] == "springs" and f["chains"] for f in frames))
        self.assertFalse(any(f["t"] == "vrccomponents" and f.get("components") for f in frames))

    def test_explicit_avatar_targets_recorded_rig_and_face(self):
        frames = list(recording())
        avatar = next(f for f in frames if f["t"] == "avatar")
        spring = next(f for f in frames if f["t"] == "springs")
        root, rig = explicit("Avatar")
        self.assertEqual((root["t"], rig["t"]), ("vrccomponents", "vrccomponents"))
        self.assertEqual((root["id"], rig["id"]), (avatar["root"], spring["id"]))
        descriptor, pipeline = root["components"]
        bone, = rig["components"]
        self.assertEqual([descriptor["kind"], pipeline["kind"], bone["kind"]],
                         ["descriptor", "pipeline", "physbone"])
        self.assertEqual(bone["root"], spring["chains"][0]["root"])
        self.assertEqual(descriptor["visemeMesh"], avatar["visemes"]["mesh"])
        self.assertEqual(descriptor["visemes"], avatar["visemes"]["shapes"])
        face = next(f for f in frames if f["t"] == "mesh" and f["id"] == avatar["blink"]["mesh"])
        self.assertEqual(descriptor["eyelidsMesh"], face["id"])
        self.assertEqual(descriptor["eyelidShapes"][0], face["shapes"].index(avatar["blink"]["shapes"][0]))

    def test_explicit_world_uses_recorded_box_as_spawn(self):
        box = next(f for f in recording() if f["t"] == "object" and f["name"] == "Box")
        world, = explicit("World")
        self.assertEqual((world["t"], world["id"]), ("vrccomponents", box["id"]))
        scene, pipeline = world["components"]
        self.assertEqual((scene["kind"], pipeline["kind"]), ("scenedescriptor", "pipeline"))
        self.assertEqual(scene["spawns"], [box["id"]])
