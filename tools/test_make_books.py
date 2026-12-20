# SPDX-License-Identifier: GPL-2.0-or-later
"""Run with python tools/test_make_books.py."""
import unittest
from unittest.mock import patch

import make_books


class BookLessons(unittest.TestCase):
    def test_topic_ids_leave_references_in_their_own_lesson(self):
        first = '{"First", "Tip", R"(\n> Reference A\n@ source-a\n)", "first-topic"},\n'
        second = '{"Second", "Tip", R"(\n@ source-b\n> Reference B\n)", "second-topic"},\n'
        with patch.object(make_books, "read", return_value=(first + second) * 20):
            rows = make_books.lessons()
        self.assertEqual(rows, [("First", ["Reference A"], ["source-a"]),
                                ("Second", ["Reference B"], ["source-b"])] * 20)

    def test_partial_table_drift_cannot_silently_drop_a_lesson(self):
        row = '{"Title", "Tip", R"(\n> Book\n)", "topic"},\n'
        changed = row.replace('"topic"', 'new_field, "topic"')
        with patch.object(make_books, "read", return_value=row * 40 + changed + row):
            with self.assertRaisesRegex(SystemExit, "of 42 lessons"):
                make_books.lessons()


if __name__ == "__main__":
    unittest.main()
