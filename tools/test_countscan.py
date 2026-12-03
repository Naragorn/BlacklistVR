"""Unit tests for tools/countscan.py.

Run: python3 -m unittest discover -s tools -p 'test_*.py'
"""

import os
import struct
import sys
import tempfile
import unittest
from pathlib import Path

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import countscan  # noqa: E402


def memory(size: int, values) -> bytes:
    """`size` bytes of 0x77, with (offset, format, value) put in."""
    data = bytearray(b"\x77" * size)
    for offset, form, value in values:
        struct.pack_into(form, data, offset, value)
    return bytes(data)


class FollowsTest(unittest.TestCase):
    def test_a_counter_that_goes_down_by_the_shots(self):
        dumps = [memory(64, [(8, "<i", 19)]), memory(64, [(8, "<i", 16)]), memory(64, [(8, "<i", 14)])]
        found = countscan.follows(dumps, [0, 3, 5])
        self.assertIn((8, "int32", [19, 16, 14]), found)

    def test_the_same_in_other_forms(self):
        dumps = [memory(64, [(12, "<f", 19.0), (20, "<h", 7), (31, "<B", 40)]),
                 memory(64, [(12, "<f", 18.0), (20, "<h", 6), (31, "<B", 39)])]
        found = {(offset, form) for offset, form, _ in countscan.follows(dumps, [0, 1])}
        self.assertIn((12, "float"), found)
        self.assertIn((20, "int16"), found)
        self.assertIn((31, "uint8"), found)

    def test_going_up_is_asked_for_by_a_falling_count(self):
        dumps = [memory(32, [(4, "<i", 54)]), memory(32, [(4, "<i", 60)])]
        self.assertIn((4, "int32", [54, 60]), countscan.follows(dumps, [0, -6]))

    def test_what_does_not_follow_is_left_out(self):
        dumps = [memory(32, [(4, "<i", 19)]), memory(32, [(4, "<i", 18)]), memory(32, [(4, "<i", 18)])]
        self.assertEqual([f for f in countscan.follows(dumps, [0, 1, 2]) if f[0] == 4], [], "stopped after one")
        same = [memory(32, []), memory(32, [])]
        self.assertEqual(countscan.follows(same, [0, 0]), [], "no shots asked for: no field is told apart")

    def test_floats_that_are_not_whole_or_are_huge_are_no_counts(self):
        dumps = [memory(32, [(4, "<f", 19.5)]), memory(32, [(4, "<f", 18.5)])]
        self.assertNotIn(4, [o for o, form, _ in countscan.follows(dumps, [0, 1]) if form == "float"])
        dumps = [memory(32, [(4, "<f", 3e9)]), memory(32, [(4, "<f", 3e9 - 1)])]
        self.assertNotIn(4, [o for o, form, _ in countscan.follows(dumps, [0, 1]) if form == "float"])

    def test_dumps_of_different_lengths_are_compared_where_all_reach(self):
        dumps = [memory(16, [(8, "<i", 5)]), memory(64, [(8, "<i", 4), (40, "<i", 9)])]
        found = countscan.follows(dumps, [0, 1])
        self.assertIn((8, "int32", [5, 4]), found)
        self.assertNotIn(40, [o for o, _, _ in found])

    def test_the_shots_must_match_the_dumps(self):
        with self.assertRaises(ValueError):
            countscan.follows([memory(8, [])], [0, 1])


class ChangedTest(unittest.TestCase):
    def test_every_aligned_whole_number_that_changed(self):
        before = memory(32, [(4, "<i", 14), (8, "<i", 54), (12, "<i", 3)])
        after = memory(32, [(4, "<i", 20), (8, "<i", 48), (12, "<i", 3)])
        found = countscan.changed(before, after, limit=1000)
        self.assertIn((4, 14, 20), found)
        self.assertIn((8, 54, 48), found)
        self.assertNotIn(12, [o for o, _, _ in found])

    def test_big_numbers_are_left_out(self):
        before = memory(16, [(4, "<i", 0x1234567)])
        after = memory(16, [(4, "<i", 0x1234568)])
        self.assertEqual(countscan.changed(before, after, limit=1000), [], "pointers and such are not counts")


class MainTest(unittest.TestCase):
    def test_a_run_folder(self):
        with tempfile.TemporaryDirectory() as folder:
            for index, value in enumerate((19, 16)):
                Path(folder, f"object-{index}-weapon.bin").write_bytes(memory(32, [(8, "<i", value)]))
            out = countscan.report(Path(folder), "weapon", [(0, 0), (1, 3)])
            self.assertTrue(any("+8h" in line and "int32" in line and "19 16" in line for line in out), out)

    def test_a_missing_dump_is_said(self):
        with tempfile.TemporaryDirectory() as folder:
            with self.assertRaises(SystemExit):
                countscan.report(Path(folder), "weapon", [(0, 0), (1, 3)])


if __name__ == "__main__":
    unittest.main()
