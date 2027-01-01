# SPDX-License-Identifier: GPL-2.0-or-later
"""Exercise the artist runner without executing a native binary."""
from pathlib import Path
import sys
import unittest
from unittest.mock import patch

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "tools/verification"))
import artist_flow127 as flow


class ArtistWorkflow(unittest.TestCase):
    lines = [f"[ ok ] {name} (0 ms)\n" for name in flow.CASES]
    summary = "45 checks, 0 failed\n"

    def test_each_artist_case_must_pass_once_in_one_run(self):
        complete = "".join(self.lines) + self.summary
        flow.verify(complete)
        for text in (self.summary, self.lines[0] + complete, complete.replace("0 failed", "1 failed"),
                     complete + complete, "[FAIL] " + flow.CASES[0] + " (1 ms)\n" + complete,
                     "1 checks, 1 failed\n" + complete):
            with self.subTest(transcript=text), self.assertRaises(ValueError):
                flow.verify(text)

    def test_nonzero_exit_is_fatal_and_recovery_runs_offline_in_scratch(self):
        with patch.dict(flow.os.environ, GIT_DIR="owner", BLENDITY_PROJECT="owner"), \
                patch.object(sys, "argv", ["flow", __file__]), \
                patch.object(flow.subprocess, "run") as run:
            run.return_value.stdout = "".join(self.lines) + self.summary
            run.return_value.returncode = 1
            with self.assertRaises(SystemExit):
                flow.main()
        args = run.call_args.kwargs
        env = args["env"]
        self.assertNotIn("GIT_DIR", env)
        self.assertEqual(env["GIT_ALLOW_PROTOCOL"], "")
        for key in ("PROJECT", "TRASH", "TEST_DIR", "PREFS_DIR", "CACHE_DIR"):
            self.assertTrue(Path(env["BLENDITY_" + key]).is_relative_to(args["cwd"]))


if __name__ == "__main__":
    unittest.main()
