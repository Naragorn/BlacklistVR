"""The player's settings and saves, held on disk for the length of a harness run; tools/test_blvr_held.py.

On Windows a harness run shares the player's Documents folder and save folders
with the player's own game (tools/blvr-run-win.py): the game writes its video
settings there when it starts, and its saves as it goes. A run puts back
whatever it changed. It used to keep the files' contents in its own memory
only, so a run whose process was ended from outside put nothing back
(2026-11-28: an interrupted run left the game's own video settings in the
player's file).

So the copy is on disk before the game is started, and the next run finds it:

  <store>/<n>/where.txt   the folder the copy is of
  <store>/<n>/files/...   its files
  <store>/complete        written last: a store without it was never finished,
                          and the run that began it never started the game

What the next run does with a store it finds is in decide(): a difference
between the copy and the folders today is not put back unasked - the player
may have played in between.
"""

from __future__ import annotations

import shutil
from pathlib import Path
from typing import Dict, List, Optional, Sequence, Tuple

import blvr_harness as logic

MARK = "complete"


def folder_contents(folder: Path) -> Dict[str, bytes]:
    """Every file of a folder, by its relative path."""
    found: Dict[str, bytes] = {}
    if folder.is_dir():
        for path in folder.rglob("*"):
            if path.is_file():
                found[path.relative_to(folder).as_posix()] = path.read_bytes()
    return found


def drop(store: Path) -> None:
    if store.exists():
        shutil.rmtree(store)


def begun(store: Path) -> bool:
    return store.is_dir()


def hold(store: Path, folders: Sequence[Path]) -> Dict[Path, Dict[str, bytes]]:
    """Copies the folders' files into the store and answers with their
    contents. An older store is replaced."""
    drop(store)
    before: Dict[Path, Dict[str, bytes]] = {}
    for index, folder in enumerate(folders):
        before[folder] = folder_contents(folder)
        target = store / str(index)
        (target / "files").mkdir(parents=True)
        (target / "where.txt").write_text(str(folder), encoding="utf-8")
        for relative, data in before[folder].items():
            copy = target / "files" / relative
            copy.parent.mkdir(parents=True, exist_ok=True)
            copy.write_bytes(data)
    (store / MARK).write_text("", encoding="utf-8")
    return before


def held(store: Path) -> Optional[Dict[Path, Dict[str, bytes]]]:
    """What a finished store holds, by folder; None without one."""
    if not (store / MARK).is_file():
        return None
    found: Dict[Path, Dict[str, bytes]] = {}
    numbered = sorted((entry for entry in store.iterdir() if entry.is_dir()), key=lambda entry: int(entry.name))
    for entry in numbered:
        found[Path((entry / "where.txt").read_text(encoding="utf-8"))] = folder_contents(entry / "files")
    return found


def put_back(folder: Path, before: Dict[str, bytes]) -> Tuple[List[str], List[str], List[str]]:
    """Makes a folder's files what they were, and says what that took:
    (changed, added, removed) as tools/blvr_harness.py changed_files has them."""
    changed, added, removed = logic.changed_files(before, folder_contents(folder))
    for relative in changed + removed:
        target = folder / relative
        target.parent.mkdir(parents=True, exist_ok=True)
        target.write_bytes(before[relative])
    for relative in added:
        (folder / relative).unlink()
    return changed, added, removed


def differences(found: Dict[Path, Dict[str, bytes]]) -> Dict[Path, Tuple[List[str], List[str], List[str]]]:
    """The folders that are not what the store holds, each with what differs."""
    out = {}
    for folder, before in found.items():
        difference = logic.changed_files(before, folder_contents(folder))
        if any(difference):
            out[folder] = difference
    return out


def decide(begun: bool, finished: bool, differs: bool, put_back: bool, keep: bool) -> str:  # noqa: A002
    """What a run does with a store found at its start: "nothing", "drop",
    "put back" or "refuse" (the run does not start, and says what differs)."""
    if not begun:
        return "nothing"
    if not finished or not differs:
        return "drop"
    if put_back and not keep:
        return "put back"
    if keep and not put_back:
        return "drop"
    return "refuse"
