"""Tests for the harness's Windows calls that can be tested without a game
(tools/blvr_win.py): the mirror made of links, and its removal - which must
never reach through a link into the player's game.

Run: python -m unittest discover -s tools -p 'test_*.py'   (skipped off Windows)
"""

import os
import sys
import tempfile
import unittest

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import blvr_harness as logic  # noqa: E402
import blvr_win as win  # noqa: E402


def write(path: str, text: str) -> None:
    os.makedirs(os.path.dirname(path), exist_ok=True)
    with open(path, "w", encoding="utf-8") as handle:
        handle.write(text)


@unittest.skipUnless(os.name == "nt", "Windows only")
class MirrorTest(unittest.TestCase):
    def setUp(self):
        self.temp = tempfile.TemporaryDirectory()
        self.game = os.path.join(self.temp.name, "game")
        self.mirror = os.path.join(self.temp.name, "slot", "game")
        write(os.path.join(self.game, "data", "big.umd"), "twenty gigabytes")
        write(os.path.join(self.game, "data", "deep", "more.umd"), "more")
        write(os.path.join(self.game, "installer.exe"), "large")
        write(os.path.join(self.game, "src", "SYSTEM", "Blacklist.ini"), "[l3d]\n")
        write(os.path.join(self.game, "src", "SYSTEM", "UMDs", "a.umd"), "a")
        plan = {"data": "link", "installer.exe": "link", "src": "dir", "src/SYSTEM": "dir",
                "src/SYSTEM/Blacklist.ini": "copy", "src/SYSTEM/UMDs": "link", "src/SYSTEM/scripts": "dir"}
        self.steps = logic.windows_mirror_steps(plan, folders={"data", "src", "src/SYSTEM", "src/SYSTEM/UMDs",
                                                               "src/SYSTEM/scripts"})

    def tearDown(self):
        if os.path.lexists(self.mirror):
            win.remove_tree(self.mirror)
        self.temp.cleanup()

    def test_mirror_reads_through_links_and_owns_its_copies(self):
        win.build_mirror(self.steps, self.game, self.mirror)
        with open(os.path.join(self.mirror, "data", "deep", "more.umd"), encoding="utf-8") as handle:
            self.assertEqual(handle.read(), "more")
        self.assertTrue(os.path.isjunction(os.path.join(self.mirror, "data")))
        self.assertTrue(os.path.samefile(os.path.join(self.mirror, "installer.exe"), os.path.join(self.game, "installer.exe")))
        self.assertTrue(os.path.isdir(os.path.join(self.mirror, "src", "SYSTEM", "scripts")))
        # A copy is the mirror's own: writing it leaves the player's file.
        write(os.path.join(self.mirror, "src", "SYSTEM", "Blacklist.ini"), "changed")
        with open(os.path.join(self.game, "src", "SYSTEM", "Blacklist.ini"), encoding="utf-8") as handle:
            self.assertEqual(handle.read(), "[l3d]\n")

    def test_removal_leaves_everything_behind_the_links(self):
        win.build_mirror(self.steps, self.game, self.mirror)
        write(os.path.join(self.mirror, "src", "SYSTEM", "scripts", "BlacklistVR.log"), "a run's own file")
        win.remove_tree(self.mirror)
        self.assertFalse(os.path.lexists(self.mirror))
        for kept in (("data", "big.umd"), ("data", "deep", "more.umd"), ("installer.exe",),
                     ("src", "SYSTEM", "Blacklist.ini"), ("src", "SYSTEM", "UMDs", "a.umd")):
            self.assertTrue(os.path.isfile(os.path.join(self.game, *kept)), kept)

    def test_a_link_itself_is_not_removed_as_a_tree(self):
        win.build_mirror(self.steps, self.game, self.mirror)
        with self.assertRaises(OSError):
            win.remove_tree(os.path.join(self.mirror, "data"))
        self.assertTrue(os.path.isfile(os.path.join(self.game, "data", "big.umd")))

    def test_removing_what_is_not_there_does_nothing(self):
        win.remove_tree(os.path.join(self.temp.name, "nothing"))


@unittest.skipUnless(os.name == "nt", "Windows only")
class ProcessesTest(unittest.TestCase):
    def test_this_process_is_found_under_its_folder(self):
        folder = os.path.dirname(sys.executable)
        self.assertIn(os.getpid(), [pid for pid, _path in win.processes_under(folder)])
        self.assertEqual(win.processes_under(os.path.join(folder, "no-such-folder")), [])


if __name__ == "__main__":
    unittest.main()
