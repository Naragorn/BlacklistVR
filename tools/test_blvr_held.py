"""Tests of tools/blvr_held.py: the player's files held on disk for a run."""

import os
import sys
import tempfile
import unittest
from pathlib import Path

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import blvr_held as held  # noqa: E402


def write(folder: Path, files: dict) -> None:
    for name, data in files.items():
        path = folder / name
        path.parent.mkdir(parents=True, exist_ok=True)
        path.write_bytes(data)


class HeldTest(unittest.TestCase):
    def setUp(self):
        self.temporary = tempfile.TemporaryDirectory()
        self.root = Path(self.temporary.name)
        self.documents = self.root / "Documents" / "Blacklist"
        self.saves = self.root / "Saves"
        write(self.documents, {"videoSettings.ini": b"mine", "sub/keys.ini": b"keys"})
        write(self.saves, {"1.save": b"progress"})
        self.store = self.root / "slot" / "held-documents"

    def tearDown(self):
        self.temporary.cleanup()

    def test_contents(self):
        self.assertEqual(held.folder_contents(self.documents), {"videoSettings.ini": b"mine", "sub/keys.ini": b"keys"})
        self.assertEqual(held.folder_contents(self.root / "nowhere"), {})

    def test_hold_and_read(self):
        before = held.hold(self.store, [self.documents, self.saves])
        self.assertEqual(before, {self.documents: {"videoSettings.ini": b"mine", "sub/keys.ini": b"keys"},
                                  self.saves: {"1.save": b"progress"}})
        # What is on disk says the same to a process that knows nothing of the run.
        self.assertEqual(held.held(self.store), before)

    def test_an_empty_folder_is_held_too(self):
        empty = self.root / "Empty"
        empty.mkdir()
        held.hold(self.store, [empty])
        self.assertEqual(held.held(self.store), {empty: {}})

    def test_no_store(self):
        self.assertIsNone(held.held(self.store))
        held.drop(self.store)  # nothing to drop is no error

    def test_a_store_not_finished_holds_nothing(self):
        held.hold(self.store, [self.documents])
        (self.store / held.MARK).unlink()
        self.assertTrue(held.begun(self.store))
        self.assertIsNone(held.held(self.store))

    def test_a_new_hold_replaces_an_old_store(self):
        held.hold(self.store, [self.saves])
        held.hold(self.store, [self.documents])
        self.assertEqual(list(held.held(self.store)), [self.documents])

    def test_put_back(self):
        before = held.hold(self.store, [self.documents, self.saves])
        # A run: the game writes its settings, adds a file, and one is gone.
        write(self.documents, {"videoSettings.ini": b"the game's", "new.ini": b"new"})
        (self.documents / "sub" / "keys.ini").unlink()
        (self.documents / "sub").rmdir()
        self.assertEqual(held.put_back(self.documents, before[self.documents]),
                         (["videoSettings.ini"], ["new.ini"], ["sub/keys.ini"]))
        self.assertEqual(held.folder_contents(self.documents), {"videoSettings.ini": b"mine", "sub/keys.ini": b"keys"})
        self.assertEqual(held.put_back(self.saves, before[self.saves]), ([], [], []))
        self.assertEqual(held.put_back(self.documents, before[self.documents]), ([], [], []))

    def test_put_back_from_disk_after_an_interrupted_run(self):
        held.hold(self.store, [self.documents, self.saves])
        write(self.documents, {"videoSettings.ini": b"the game's"})
        # The run's process is gone; another one finds the store.
        found = held.held(self.store)
        self.assertEqual(held.differences(found), {self.documents: (["videoSettings.ini"], [], [])})
        for folder, before in found.items():
            held.put_back(folder, before)
        self.assertEqual((self.documents / "videoSettings.ini").read_bytes(), b"mine")
        self.assertEqual(held.differences(found), {})
        held.drop(self.store)
        self.assertFalse(held.begun(self.store))

    def test_differences_of_nothing(self):
        found = held.hold(self.store, [self.documents, self.saves])
        self.assertEqual(held.differences(found), {})


class DecideTest(unittest.TestCase):
    """What a run does with a store it finds at its start."""

    def test_no_store(self):
        self.assertEqual(held.decide(begun=False, finished=False, differs=False, put_back=False, keep=False), "nothing")
        self.assertEqual(held.decide(begun=False, finished=False, differs=False, put_back=True, keep=False), "nothing")

    def test_a_store_not_finished(self):
        # The run that began it never came to start the game: the player's
        # files are as they were.
        self.assertEqual(held.decide(begun=True, finished=False, differs=False, put_back=False, keep=False), "drop")
        self.assertEqual(held.decide(begun=True, finished=False, differs=False, put_back=True, keep=False), "drop")

    def test_nothing_differs(self):
        self.assertEqual(held.decide(begun=True, finished=True, differs=False, put_back=False, keep=False), "drop")

    def test_differs_and_nothing_said(self):
        # The player may have played since: whether the files go back is not
        # the harness's to decide.
        self.assertEqual(held.decide(begun=True, finished=True, differs=True, put_back=False, keep=False), "refuse")

    def test_differs_and_put_back(self):
        self.assertEqual(held.decide(begun=True, finished=True, differs=True, put_back=True, keep=False), "put back")

    def test_differs_and_keep(self):
        self.assertEqual(held.decide(begun=True, finished=True, differs=True, put_back=False, keep=True), "drop")

    def test_both_said_is_refused(self):
        self.assertEqual(held.decide(begun=True, finished=True, differs=True, put_back=True, keep=True), "refuse")


if __name__ == "__main__":
    unittest.main()
