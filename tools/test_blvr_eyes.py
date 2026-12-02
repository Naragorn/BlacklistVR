"""Checks tools/blvr_eyes.py: whether a capture's two pictures are each the eye's own."""
from __future__ import annotations

import os
import sys
import unittest

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))

import blvr_eyes as eyes  # noqa: E402

SIDE = """time = 418.202
head = { pos = [0.0, 1.7, 0.0], yaw = 0, pitch = 0 }
[eye0]
layer_fov = [-54.00, 43.00, 46.00, -52.00]
headset_fov = [-54.00, 43.00, 46.00, -52.00]
[eye1]
layer_fov = [-43.00, 54.00, 46.00, -52.00]
image = [2064, 2208]
"""


def patch(shift, fit=0.9, contrast=20.0):
    return eyes.Patch(100, 100, shift, fit, contrast)


class SideFile(unittest.TestCase):
    def test_the_fields_of_view_and_the_time(self):
        side = eyes.parse_side(SIDE)
        self.assertEqual(side.fov, ((-54.0, 43.0), (-43.0, 54.0)))
        self.assertAlmostEqual(side.time, 418.202)

    def test_without_both_eyes_there_is_none(self):
        self.assertIsNone(eyes.parse_side("time = 3\n[eye0]\nlayer_fov = [-54.00, 43.00, 46.00, -52.00]\n"))
        self.assertIsNone(eyes.parse_side(""))

    def test_a_far_point_lies_where_the_eyes_axes_are(self):
        # 960 pixels over tan 54 + tan 43: the left eye's axis at 572, the right eye's at 388.
        self.assertAlmostEqual(eyes.far_shift(960, ((-54.0, 43.0), (-43.0, 54.0))), 184.6, delta=0.1)
        self.assertAlmostEqual(eyes.far_shift(960, ((-45.0, 45.0), (-45.0, 45.0))), 0.0, delta=1e-6)


class Lines(unittest.TestCase):
    def test_the_measuring_script_lines(self):
        found = eyes.parse_patches("picture 1920x963\n96;96;180;0.912;14.5\nbad line\n192;96;-3;0.5;2\n")
        self.assertEqual(found, [eyes.Patch(96, 96, 180, 0.912, 14.5), eyes.Patch(192, 96, -3, 0.5, 2.0)])


class Verdict(unittest.TestCase):
    def test_near_things_nearer_than_far_ones_is_in_order(self):
        said = eyes.verdict([patch(184), patch(190), patch(200), patch(204), patch(186)], 184.6)
        self.assertEqual((said.order, said.nearer, said.behind), ("in order", 3, 0))

    def test_near_things_behind_the_far_ones_is_exchanged(self):
        said = eyes.verdict([patch(184), patch(178), patch(170), patch(165), patch(183)], 184.6)
        self.assertEqual((said.order, said.nearer, said.behind), ("exchanged", 0, 3))

    def test_the_runtimes_own_hands_do_not_hide_an_exchange(self):
        # The hands are drawn by the runtime, in order; the game's ground behind them is not.
        said = eyes.verdict([patch(240), patch(250), patch(170), patch(165), patch(172), patch(174)], 184.6)
        self.assertEqual(said.order, "exchanged")

    def test_a_stray_match_does_not_spoil_a_picture_in_order(self):
        said = eyes.verdict([patch(200), patch(204), patch(196), patch(160)], 184.6)
        self.assertEqual((said.order, said.nearer, said.behind), ("in order", 3, 1))

    def test_a_flat_picture_tells_nothing(self):
        said = eyes.verdict([patch(184), patch(185), patch(186), patch(183)], 184.6)
        self.assertEqual((said.order, said.nearer, said.behind), ("not told", 0, 0))

    def test_as_many_one_way_as_the_other_tells_nothing(self):
        said = eyes.verdict([patch(200), patch(204), patch(196), patch(196), patch(160), patch(165)], 184.6)
        self.assertEqual(said.order, "not told")

    def test_too_few_tell_nothing(self):
        self.assertEqual(eyes.verdict([patch(200), patch(204)], 184.6).order, "not told")
        self.assertEqual(eyes.verdict([patch(160), patch(165)], 184.6).order, "not told")
        self.assertEqual(eyes.verdict([], 184.6).order, "not told")

    def test_a_poor_match_or_a_plain_patch_is_left_out(self):
        said = eyes.verdict([patch(160, fit=0.5), patch(160, contrast=2.0), patch(165, fit=0.79), patch(200), patch(204),
                             patch(198)], 184.6)
        self.assertEqual((said.order, said.nearer, said.behind), ("in order", 3, 0))


class Summary(unittest.TestCase):
    def test_counts_by_what_was_said(self):
        said = [eyes.Said("in order", 5, 0), eyes.Said("exchanged", 0, 4), eyes.Said("not told", 0, 0),
                eyes.Said("in order", 3, 0)]
        self.assertEqual(eyes.summary(said), "2 in order, 1 exchanged, 1 not told")

    def test_no_captures(self):
        self.assertEqual(eyes.summary([]), "0 in order, 0 exchanged, 0 not told")

    def test_a_runs_report_and_its_exchanged_captures(self):
        judged = [("gun-drawn", 418.2, eyes.Said("exchanged", 1, 11)), ("after", 434.0, eyes.Said("in order", 11, 0))]
        self.assertEqual(eyes.exchanged(judged), ["gun-drawn"])
        self.assertEqual(eyes.report(judged).splitlines(), [
            "   418.2 s  gun-drawn                          exchanged (1 patches nearer than far, 11 behind it)",
            "   434.0 s  after                              in order  (11 patches nearer than far, 0 behind it)",
            "1 in order, 1 exchanged, 0 not told"])
        self.assertEqual(eyes.exchanged([]), [])


if __name__ == "__main__":
    unittest.main()
