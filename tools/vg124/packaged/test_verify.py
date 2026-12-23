# SPDX-License-Identifier: GPL-2.0-or-later
import copy
import os
from pathlib import Path
import tempfile
import unittest

import verify


class PackagedTests(unittest.TestCase):
    def setUp(self):
        fixture = Path(__file__).resolve().parents[3] / "tests/fixtures/vg124/lobby.json"
        self.scene = verify.read(Path(os.environ.get("VG_FIXTURE", fixture)))
        self.expected = self.scene["expected"]
        self.data = verify.sample(self.scene)
        self.last = self.data["updates"][-1]
        self.trace = dict(group="100", handlers=["lobby.bound"],
                          profiles=[["42", "trigger", 1, "lobby.bound"],
                                    ["43", "trigger", 1, "lobby.unbound"],
                                    ["44", "audio", 1, "lobby.audio"]],
                          events=[[1, "200", "100", "Enter"], [7, "200", "100", "Exit"]],
                          weights=[["200", "100", [0, .5, 1, 1, 1, 1, .5, 0]]])
        self.trace["actions"] = [row + ["lobby.bound"] for row in self.trace["events"]]

    def test_players(self):
        for engine in ("unity", "unreal", "godot"):
            for phase in ("offline", "restart"):
                verify.check(self.trace, phase, engine, self.last, self.expected)
                for key, value in (("handlers", []), ("group", 100), ("profiles", []),
                                   ("actions", self.trace["actions"] * 2),
                                   ("events", self.trace["events"][1:]),
                                   ("actions", [[1, "200", "100", "Enter", "lobby.unbound"]])):
                    with self.assertRaises(ValueError):
                        verify.check({**self.trace, key: value}, phase, engine, self.last, self.expected)
            with self.assertRaises(ValueError):
                verify.check(self.trace, "bake", engine, self.last, self.expected)

    def test_seam(self):
        for bad in (0, True, float("nan"), 0.99):
            trace = copy.deepcopy(self.trace)
            trace["weights"][0][2][4] = bad
            with self.assertRaises(ValueError):
                verify.check(trace, "restart", "unity", self.last, self.expected)

    def test_blender(self):
        verify.check({"groups": [self.last]}, "reopen", "blender", self.last, self.expected)
        for groups in ([], [self.data["updates"][0]], [self.last] * 2):
            with self.assertRaises(ValueError):
                verify.check({"groups": groups}, "reopen", "blender", self.last, self.expected)

    def test_sidecar_mutation(self):
        with tempfile.TemporaryDirectory() as folder:
            root = Path(folder)
            for name in ("player_Data/level0", "Lobby/Content/Paks/main.ucas"):
                path = root / name
                path.parent.mkdir(parents=True)
                path.write_bytes(b"before")
                hashes = verify.sidecars(root)
                path.write_bytes(b"after")
                self.assertNotEqual(verify.sidecars(root), hashes)


if __name__ == "__main__":
    unittest.main()
