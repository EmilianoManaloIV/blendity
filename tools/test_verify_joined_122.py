# SPDX-License-Identifier: GPL-2.0-or-later
import unittest

from verify_joined_122 import verify


class Joined(unittest.TestCase):
    def test_receipt(self):
        log = "0908 cycle 1 completed\n[ ok ] 0908: dense edit, paint\n23 checks, 0 failed\n"
        self.assertEqual(verify("editor", log), 23)
        for invalid in (log * 2, log.replace("23", "0"), log.replace("0 failed", "1 failed"),
                        log.replace("cycle 1", "cycle 2"), log.replace("dense edit,", "other")):
            with self.assertRaises(ValueError):
                verify("editor", invalid)
        with self.assertRaises(ValueError):
            verify("animation", log)
        self.assertEqual(verify("animation", "[ ok ] 0908: both Scene views follow\n12 checks, 0 failed"), 12)


if __name__ == "__main__":
    unittest.main()
