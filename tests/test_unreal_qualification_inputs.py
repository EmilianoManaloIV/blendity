# SPDX-License-Identifier: GPL-2.0-or-later
"""Check the actual pre-launch scratch contents without starting Unreal."""
from pathlib import Path
import sys
import tempfile
import unittest
from unittest.mock import patch

sys.path.insert(0, str(Path.cwd() / "bridges/unreal"))
import qualify_unreal as runner


class LaunchReached(Exception):
    pass


class UnrealInputs(unittest.TestCase):
    def setUp(self):
        temp = tempfile.TemporaryDirectory()
        self.addCleanup(temp.cleanup)
        root = Path(temp.name)
        built = root / "built"
        (built / "Binaries").mkdir(parents=True)
        (built / "BlendityLiveLink.uplugin").touch()
        self.stream = Path("tests/fixtures/livelink_stream.bin").read_bytes()
        (built / "Resources").mkdir()
        (built / "Resources/livelink_stream.bin").write_bytes(self.stream)
        editor = root / "unused.exe"
        editor.touch()
        self.project = root / "scratch"
        self.project.mkdir()
        with patch.object(sys, "argv", ["qualify_unreal.py", str(editor), str(built)]), \
                patch.object(runner.tempfile, "mkdtemp", return_value=str(self.project)), \
                patch.object(runner, "run", side_effect=LaunchReached) as launch, \
                self.assertRaises(LaunchReached):
            runner.main()
        self.assertTrue({"Replay", "Bulk", "SharedPreview"} <= set(launch.call_args.args[3]))

    def test_replay_can_read_the_recorded_session_in_the_disposable_plugin(self):
        stream = self.project / "Plugins/BlendityLiveLink/Resources/livelink_stream.bin"
        self.assertTrue(stream.is_file(), "Replay cannot read Resources/livelink_stream.bin")
        self.assertEqual(stream.read_bytes(), self.stream)

    def test_bulk_has_all_packets_before_the_first_automation_run(self):
        folder = self.project / "Saved/JoinedBulk"
        names = ("init foreign unknown partial cancel resume resync badcrc create shared early "
                 "release atlas replacement baduv stale update move rebake clear retire").split()
        missing = [name for name in names if not (folder / (name + ".bin")).is_file()]
        self.assertEqual([], missing)


if __name__ == "__main__":
    unittest.main()
