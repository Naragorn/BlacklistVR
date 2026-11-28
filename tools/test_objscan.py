"""Tests of tools/objscan.py: finding a heading in an object's memory."""
import math
import struct
import unittest

import objscan


class WrapTest(unittest.TestCase):
    def test_shortest_way_round(self):
        self.assertEqual(objscan.wrap(10), 10)
        self.assertEqual(objscan.wrap(-10), -10)
        self.assertEqual(objscan.wrap(65536 + 5), 5)
        self.assertEqual(objscan.wrap(40000), 40000 - 65536)
        self.assertEqual(objscan.wrap(-40000), 65536 - 40000)


class MatchesTest(unittest.TestCase):
    YAW = 17667

    def find(self, data, within=24):
        return objscan.matches(data, self.YAW, within)

    def test_units_near_and_whole_turns_away(self):
        data = struct.pack("<4i", 0, 17660, 17667 + 65536, 17700)
        self.assertEqual([offset for offset, _ in self.find(data)], [4, 8])

    def test_zero_and_huge_values_are_no_heading(self):
        data = struct.pack("<2i", 0, 17667 + 65536 * 200)
        self.assertEqual(self.find(data), [])
        self.assertEqual(objscan.matches(struct.pack("<2i", 0, 0), 0, 24), [])

    def test_radians_and_the_same_angle_a_turn_lower(self):
        radians = self.YAW * 2 * math.pi / 65536
        data = struct.pack("<3f", radians, radians - 2 * math.pi, radians + 0.5)
        found = self.find(data)
        self.assertEqual([offset for offset, _ in found], [0, 4])
        self.assertTrue(all(form.startswith("radians") for _, form in found))

    def test_degrees(self):
        data = struct.pack("<2f", 97.05, 12.0)
        self.assertEqual(self.find(data), [(0, "degrees 97.05")])

    def test_unit_vector(self):
        radians = self.YAW * 2 * math.pi / 65536
        data = struct.pack("<4f", 5.0, math.cos(radians), math.sin(radians), 0.0)
        found = self.find(data)
        self.assertEqual([offset for offset, _ in found], [4])
        self.assertTrue(found[0][1].startswith("vector"))

    def test_a_vector_of_another_length_is_none(self):
        radians = self.YAW * 2 * math.pi / 65536
        data = struct.pack("<2f", 3.0 * math.cos(radians), 3.0 * math.sin(radians))
        self.assertEqual(self.find(data), [])

    def test_within_is_the_tolerance(self):
        data = struct.pack("<1i", 17667 + 30)
        self.assertEqual(self.find(data), [])
        self.assertEqual([offset for offset, _ in self.find(data, within=40)], [0])

    def test_a_tail_that_is_no_whole_number_is_ignored(self):
        data = struct.pack("<1i", 17667) + b"\x01\x02"
        self.assertEqual([offset for offset, _ in self.find(data)], [0])


class ParseYawTest(unittest.TestCase):
    def test_name_and_units(self):
        self.assertEqual(objscan.parse_yaw("own=17667"), ("own", 17667))
        self.assertEqual(objscan.parse_yaw("gaze=0x333C"), ("gaze", 0x333C))

    def test_refusals(self):
        import argparse
        for bad in ("own", "=5", "own=x"):
            with self.assertRaises(argparse.ArgumentTypeError, msg=bad):
                objscan.parse_yaw(bad)


if __name__ == "__main__":
    unittest.main()
