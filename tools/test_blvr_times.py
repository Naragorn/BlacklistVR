"""Unit tests for tools/blvr_times.py.

Run: python3 -m unittest discover -s tools -p 'test_*.py'
"""

import io
import os
import sys
import tempfile
import unittest
from contextlib import redirect_stdout

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import blvr_times  # noqa: E402

# Lines as the plugin writes them (play test of 2026-11-28, win-card-hub-dreamair).
MAIN = ("[   24.119] Times: 370 tick(s) in 5000 ms - mean / worst ms: wait 7.45 / 27.39, the tick's renders "
        "2.61 / 16.93, 1.82 / 8.28, 0.00 / 0.00, submit 0.29 / 0.63, tick's VR part 12.18 / 36.34")
CARD = ("[   24.119] Times: the graphics card - from its first to its last command of a tick's renders 4.47 / 18.30 ms "
        "(mean / worst of 359 ticks, a 4326x3368 frame each render; its work at most, the compositor's not in it)")
COMPOSITOR = ("[   24.119] Times: the compositor - the game's frame took the graphics card 8.11 ms (7.40 before the "
              "submit, 0.02 after), the compositor's own 0.70 ms; the frame was shown 1 time(s), 0 late, 2 dropped, "
              "reprojection flags C; 6.94 ms between the game's waits")
OLD = ("[   18.983] Times: 375 tick(s) in 5005 ms - mean / worst ms: wait 9.13 / 10.30, left eye 3.04 / 6.14 (188), "
       "right eye 2.59 / 4.54 (187), submit 0.00 / 0.00, tick's VR part 11.95 / 16.44")


def stretch(ticks=450, ms=5000, wait=1.0, renders=(3.0, 2.0), vr_part=7.0, card=None):
    return blvr_times.Stretch(0.0, ticks, ms, wait, list(renders), 0.0, vr_part, vr_part, card)


class ParseTest(unittest.TestCase):
    def test_a_stretch_with_its_card_and_compositor_lines(self):
        [s] = blvr_times.parse([MAIN, CARD, COMPOSITOR])
        self.assertEqual((s.at, s.ticks, s.ms), (24.119, 370, 5000))
        self.assertEqual(s.renders, [2.61, 1.82, 0.0])
        self.assertEqual((s.wait, s.submit, s.vr_part, s.vr_part_worst), (7.45, 0.29, 12.18, 36.34))
        self.assertEqual((s.card, s.frame_card, s.dropped), (4.47, 8.11, 2))
        self.assertAlmostEqual(s.rate, 74.0)
        self.assertAlmostEqual(s.period, 5000 / 370)

    def test_lines_of_another_report_are_not_taken(self):
        later = CARD.replace("[   24.119]", "[   29.119]")
        [s] = blvr_times.parse([MAIN, later])
        self.assertIsNone(s.card)

    def test_lines_before_any_stretch_and_the_old_format_are_left_out(self):
        self.assertEqual(blvr_times.parse([CARD, COMPOSITOR, OLD, "[    1.000] VR: on"]), [])

    def test_without_card_times_the_card_is_unknown(self):
        [s] = blvr_times.parse([MAIN])
        self.assertIsNone(s.card)
        self.assertIsNone(s.frame_card)


class SuspectTest(unittest.TestCase):
    def test_a_stretch_that_held_the_rate_points_at_nothing(self):
        self.assertIsNone(blvr_times.suspect(stretch(ticks=450), 90))
        self.assertIsNone(blvr_times.suspect(stretch(ticks=442), 90), "2 % below is spared")
        self.assertIsNone(blvr_times.suspect(stretch(ticks=0), 90), "no ticks, nothing to say")

    def test_the_card_busy_for_nearly_the_whole_tick(self):
        s = stretch(ticks=300, card=14.5)  # a tick of 16.7 ms
        self.assertEqual(blvr_times.suspect(s, 90), "the card")

    def test_the_compositor_when_the_game_waited_most_of_the_tick(self):
        s = stretch(ticks=300, wait=9.0, card=5.0)
        self.assertEqual(blvr_times.suspect(s, 90), "the compositor")

    def test_the_eye_renders_against_the_game_own_work(self):
        # A tick of 16.7 ms: the VR part 12 (renders 9), the game's own 4.7.
        self.assertEqual(blvr_times.suspect(stretch(ticks=300, renders=(5.0, 4.0), vr_part=12.0), 90), "the eye renders")
        # The VR part 7 (renders 5), the game's own 9.7.
        self.assertEqual(blvr_times.suspect(stretch(ticks=300, renders=(3.0, 2.0), vr_part=7.0), 90),
                         "the game's own work")

    def test_a_small_card_time_leaves_the_split_of_the_cpu(self):
        s = stretch(ticks=300, renders=(3.0, 2.0), vr_part=7.0, card=6.0)
        self.assertEqual(blvr_times.suspect(s, 90), "the game's own work")


class SummaryTest(unittest.TestCase):
    def test_all_held(self):
        out = blvr_times.summary([stretch(), stretch()], 90)
        self.assertEqual(out, ["2 stretch(es); 2 held 90 a second."])

    def test_the_slow_ones_are_listed_and_counted(self):
        out = blvr_times.summary([stretch(), stretch(ticks=300, card=14.5), stretch(ticks=300, renders=(3.0, 2.0))], 90)
        self.assertEqual(out[0], "3 stretch(es); 1 held 90 a second.")
        self.assertIn("the card", out[1])
        self.assertIn("the game's own work", out[2])
        self.assertEqual(out[3], "Below the rate: the card 1, the game's own work 1.")
        self.assertEqual(len(out), 4, "card times known for one of them: no hint")

    def test_a_hint_when_no_slow_stretch_has_card_times(self):
        out = blvr_times.summary([stretch(ticks=300)], 90)
        self.assertIn("CardTimes=1", out[-1])


class MainTest(unittest.TestCase):
    def run_main(self, text):
        with tempfile.NamedTemporaryFile("w", suffix=".log", delete=False, encoding="utf-8") as f:
            f.write(text)
        try:
            out = io.StringIO()
            with redirect_stdout(out):
                code = blvr_times.main([f.name, "--rate", "90"])
            return code, out.getvalue()
        finally:
            os.unlink(f.name)

    def test_a_log_with_stretches(self):
        code, out = self.run_main("\n".join([MAIN, CARD, COMPOSITOR]) + "\n")
        self.assertEqual(code, 0)
        self.assertIn("1 stretch(es); 0 held 90", out)

    def test_a_log_without_them(self):
        code, out = self.run_main("[    1.000] VR: on\n")
        self.assertEqual(code, 1)
        self.assertIn("FrameTimes=1", out)


if __name__ == "__main__":
    unittest.main()
