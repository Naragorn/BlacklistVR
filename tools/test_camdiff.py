"""Unit tests for tools/camdiff.py.

Run: python3 -m unittest discover -s tools -p 'test_*.py'
"""

import os
import struct
import sys
import unittest

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import camdiff  # noqa: E402


def block(address: int, words) -> bytes:
    body = b"".join(struct.pack("<i", w) if isinstance(w, int) else struct.pack("<f", w) for w in words)
    return struct.pack("<II", address, len(body)) + body


class ParseTest(unittest.TestCase):
    def test_blocks(self):
        data = block(0x1000, [1, 2]) + block(0x2000, [3])
        blocks = camdiff.parse_dump(data)
        self.assertEqual([(a, len(b)) for a, b in blocks], [(0x1000, 8), (0x2000, 4)])

    def test_an_empty_block_and_an_empty_file(self):
        self.assertEqual(camdiff.parse_dump(struct.pack("<II", 0, 0)), [(0, b"")])
        self.assertEqual(camdiff.parse_dump(b""), [])

    def test_a_cut_file_is_refused(self):
        with self.assertRaises(ValueError):
            camdiff.parse_dump(struct.pack("<II", 0x1000, 8) + b"abcd")


class DiffTest(unittest.TestCase):
    def test_changed_fields(self):
        before = struct.pack("<iii", 1, 2, 3)
        after = struct.pack("<iii", 1, 5, 3)
        self.assertEqual(camdiff.changed_fields(before, after), {4: (struct.pack("<i", 2), struct.pack("<i", 5))})
        self.assertEqual(camdiff.changed_fields(before, before), {})

    def test_the_shorter_snapshot_bounds_the_comparison(self):
        self.assertEqual(camdiff.changed_fields(struct.pack("<ii", 1, 2), struct.pack("<i", 9)), {0: (struct.pack("<i", 1), struct.pack("<i", 9))})
        self.assertEqual(camdiff.changed_fields(b"abc", b"abd"), {})

    def test_classify(self):
        self.assertEqual(camdiff.classify({0: 1, 8: 1}, {4: 1, 8: 1}), {0: "X", 4: "Y", 8: "XY"})
        self.assertEqual(camdiff.classify({}, {}), {})

    def test_describe_shows_a_float_only_when_it_reads_as_one(self):
        self.assertIn("1.50000", camdiff.describe(struct.pack("<f", 1.5)))
        self.assertNotIn(".", camdiff.describe(struct.pack("<i", 7)))  # a denormal as a float
        self.assertIn("0.00000", camdiff.describe(struct.pack("<i", 0)))
        self.assertNotIn("nan", camdiff.describe(struct.pack("<I", 0x7FC00000)))


class ReportTest(unittest.TestCase):
    def test_report_marks_what_each_input_changed(self):
        snapshots = [
            [block(0x1000, [0, 100, 7]), block(0x2000, [1.0, 2.0])],
            [block(0x1000, [0, 200, 7]), block(0x2000, [1.0, 2.0])],
            [block(0x1000, [5, 200, 7]), block(0x2000, [1.0, 3.0])],
        ]
        text = "\n".join(camdiff.report([camdiff.parse_dump(b"".join(s)) for s in snapshots]))
        self.assertIn("controller at 0x00001000: 2 field(s) changed (1 with X only, 1 with Y only)", text)
        self.assertRegex(text, r"\+0x0004\s+X\s+100")
        self.assertRegex(text, r"\+0x0000\s+Y\s+0")
        self.assertIn("camera at 0x00002000: 1 field(s) changed (0 with X only, 1 with Y only)", text)

    def test_an_object_that_moved_is_not_compared(self):
        snapshots = [[block(0x1000, [0]), block(0x2000, [0])], [block(0x1000, [0]), block(0x3000, [0])],
                     [block(0x1000, [0]), block(0x3000, [0])]]
        text = "\n".join(camdiff.report([camdiff.parse_dump(b"".join(s)) for s in snapshots]))
        self.assertIn("camera: the object moved", text)
        self.assertIn("controller at 0x00001000: 0 field(s) changed", text)


if __name__ == "__main__":
    unittest.main()
