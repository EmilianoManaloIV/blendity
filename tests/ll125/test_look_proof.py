# SPDX-License-Identifier: GPL-2.0-or-later
"""Offline contract checks. These do not execute or attest the native helper."""
from pathlib import Path
import re
import subprocess
import unittest
from unittest.mock import patch

from test_1397 import frame, look_proof


class ProofBoundary(unittest.TestCase):
    def test_canonical_projection_matches_both_native_literals(self):
        # Static drift check only. The joined native round must run the helper.
        cpp = Path(__file__).resolve().parents[2] / "src/scene/ll125/ll125_look.cpp"
        policy = cpp.read_text(encoding="utf8").split("std::string_view look_sampling_policy(")[1]
        rows = [re.findall(r'R"json\((.*?)\)json"', part) for part in policy.split("return {};")[0].split(";")]
        self.assertEqual(["".join(row) for row in rows if row], list(look_proof.controls(frame(0))))

    def test_native_path_is_the_same_absolute_file_that_was_hashed(self):
        with patch.object(look_proof.frozen, "digest", return_value="a"*64) as digest, patch.object(subprocess, "run") as run:
            run.return_value.stdout = b"sampling-controls-only\nabc\n"
            look_proof.native_check(Path("probe"), "a"*64, b"abc\n")
            expected = Path.cwd() / "probe"
            self.assertEqual(run.call_args.args[0], [str(expected)])
            self.assertEqual([item.args[0] for item in digest.call_args_list], [expected, expected])

    def test_wrong_executable_and_stale_or_approval_replies_are_rejected(self):
        exe = Path(__file__).resolve()
        digest = look_proof.frozen.digest(exe)
        payload = b"challenge\n"
        with patch.object(subprocess, "run") as run:
            with self.assertRaises(ValueError):
                look_proof.native_check(exe, "0"*64, payload)
            run.assert_not_called()
            for response in (b"", b"approved\n" + payload, b"sampling-controls-only\nstale\n"):
                run.return_value.stdout = response
                with self.assertRaises(ValueError):
                    look_proof.native_check(exe, digest, payload)
            run.return_value.stdout = b"sampling-controls-only\r\nchallenge\r\n"
            look_proof.native_check(exe, digest, payload)


if __name__ == "__main__":
    unittest.main()
