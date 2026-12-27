# SPDX-License-Identifier: GPL-2.0-or-later
"""CPU staging and evidence tests. No native binaries or editor launches."""
import json
from pathlib import Path
import sys
import tempfile
import unittest
from unittest.mock import patch

import clock_stage as stage
import replay
from test_clock import packet
from ll125.visual.pilot import pilot


class Timing(unittest.TestCase):
    def setUp(self):
        temp = tempfile.TemporaryDirectory()
        self.addCleanup(temp.cleanup)
        self.base = Path(temp.name).resolve()

    @patch.object(stage, "check_revision", lambda revision: None)
    def test_overlay_creates_new_files_only_and_preserves_regular_path(self):
        dest = self.base / "overlay"
        stage.overlay(dest)
        for key in (stage.PATH, stage.VIEW, stage.HEADER):
            self.assertEqual((dest / key).read_bytes(), stage.sources()[key])
        with self.assertRaises(FileExistsError):
            stage.overlay(dest)
        for source in (b"no hook", b"hit hit"):
            with self.assertRaises(ValueError):
                stage.replace(source, b"hit", b"probe")
        self.assertIn(b"if (clock1409::active)", stage.sources()[stage.PATH])
        self.assertIn(b"j->play_time", stage.sources()[stage.VIEW])

    def test_dirty_checkout_cannot_generate_an_overlay(self):
        with patch.object(pilot, "git", return_value="changed"):
            with self.assertRaisesRegex(ValueError, "clean diagnostic"):
                stage.overlay(self.base / "overlay")
        self.assertFalse((self.base / "overlay").exists())

    def test_disposable_stage_keeps_ordinary_pilot_guards_and_rejects_shader_edits(self):
        root = self.base / "stage"
        original = pilot.stage
        revision = pilot.git("rev-parse", "HEAD")

        def fresh(path, gallery):
            (path / stage.UNITY).parent.mkdir(parents=True)
            (path / stage.SHADER).parent.mkdir(parents=True)
            (path / stage.UNITY).write_bytes(stage.normalized(stage.REPO / stage.PACKAGE))
            return ["a"*32, "b"*32]

        with patch.object(stage, "check_revision"), patch.object(pilot, "stage", fresh), \
                patch.object(pilot, "main", lambda: pilot.stage(root, None)):
            stage.launch()
            self.assertEqual(stage.verify(root, revision), stage.stamp(revision))
            code = (root / stage.UNITY).read_text()
            self.assertLess(code.index("beginCameraRendering -= AtRender"), code.index("ProbeClock1409(folder, id)"))
            self.assertIn("Shader.SetGlobalFloat(ClockName, original)", code)
            (root / stage.SHADER).write_bytes(b"stale")
            with self.assertRaises(ValueError):
                stage.verify(root, revision)
        self.assertIs(pilot.stage, original)

    def test_both_ticks_bound_to_pilot_and_original_receipts(self):
        root = self.base
        ids = ["a"*32, "b"*32]
        (root / "pilot.json").write_text(json.dumps(dict(capture_ids=ids)))
        originals = {}
        base = dict(identity=dict(originals=originals))
        for tick, nonce in zip((0, 66), ids):
            folder = root / "run" / str(tick)
            folder.mkdir(parents=True)
            for role in replay.ROLES:
                path = folder / (role + ".json")
                path.write_text(json.dumps(dict(tick=tick, shader_time_us=tick*1000000//60, capture_id=nonce)))
                originals[f"{tick}/{role}.json"] = replay.look_proof.frozen.digest(path)
                header, rows = packet(role, tick, nonce)
                (folder / (role + "-clock.bin")).write_bytes(header + b"".join(rows))
        frames, files = replay.observations(root, base)
        self.assertEqual([f["tick"] for f in frames], [0, 66])
        self.assertEqual(len(files), 4)
        path = folder / "receiver-clock.bin"
        good = path.read_bytes()
        path.unlink()
        with self.assertRaises(FileNotFoundError):
            replay.observations(root, base)
        path.write_bytes((root / "run/0/receiver-clock.bin").read_bytes())
        with self.assertRaises(ValueError):
            replay.observations(root, base)
        path.write_bytes(good)
        (folder / "sender.json").write_text("{}")
        with self.assertRaisesRegex(ValueError, "stale"):
            replay.observations(root, base)


if __name__ == "__main__":
    unittest.main()
