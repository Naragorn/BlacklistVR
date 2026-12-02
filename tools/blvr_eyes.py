"""Whether the two pictures of a runtime's capture are each the eye's own.

A capture of the emulated headset (chasm/captures/<name>.png, the eyes side by side, with
<name>.toml beside it) shows what a headset would get. A thing nearer than the far distance
lies further right in the left eye's picture than in the right eye's: by more than a far
point does. Where the game's ground lies by LESS than a far point, the left picture is the
right eye's and the other way round. MEASURED 2026-12-02 (runs win-chasm-gun-trace of 21:35
to win-chasm-eye-order of 22:57): the framework's runtime showed it so in about four
captures of ten, whenever it moved a picture without depth (docs/status.md).

tools/win/eye-shifts.ps1 measures; what its numbers say is decided here.

    python tools/blvr_eyes.py RUN_DIR [RUN_DIR ...]
"""
from __future__ import annotations

import math
import re
import subprocess
import sys
from pathlib import Path
from typing import List, NamedTuple, Optional, Sequence, Tuple

MEASURE = Path(__file__).resolve().parent / "win" / "eye-shifts.ps1"

# A patch counts when its match is this good and it is not plain.
FIT_NEEDED = 0.8
CONTRAST_NEEDED = 6.0
# Pixels beside a far point's shift from which a patch is nearer, or behind.
BESIDE = 4.0
# So many patches one way before anything is said.
PATCHES_NEEDED = 3

Fov = Tuple[Tuple[float, float], Tuple[float, float]]  # each eye's left and right, degrees


class Patch(NamedTuple):
    x: int
    y: int
    shift: float     # how much further right it lies in the left picture
    fit: float       # the match, 1 the best
    contrast: float  # the patch's own spread of grey values


class Side(NamedTuple):
    time: float
    fov: Fov


class Said(NamedTuple):
    order: str  # "in order", "exchanged", "not told"
    nearer: int
    behind: int


def parse_side(text: str) -> Optional[Side]:
    """A capture's side file: its time and the eyes' fields of view. None without both eyes."""
    time = 0.0
    eye = -1
    fov: List[Optional[Tuple[float, float]]] = [None, None]
    for line in text.splitlines():
        line = line.strip()
        section = re.fullmatch(r"\[eye([01])\]", line)
        if section:
            eye = int(section.group(1))
        elif line.startswith("["):
            eye = -1
        elif eye < 0 and line.startswith("time"):
            time = float(line.split("=", 1)[1])
        elif eye >= 0 and line.startswith("layer_fov"):
            numbers = re.findall(r"-?\d+(?:\.\d+)?", line.split("=", 1)[1])
            if len(numbers) >= 2:
                fov[eye] = (float(numbers[0]), float(numbers[1]))
    if fov[0] is None or fov[1] is None:
        return None
    return Side(time, (fov[0], fov[1]))


def _axis(eye_width: int, left: float, right: float) -> float:
    """Where an eye's axis meets its picture, in pixels from the picture's left edge."""
    to_left = math.tan(math.radians(-left))
    return eye_width * to_left / (to_left + math.tan(math.radians(right)))


def far_shift(eye_width: int, fov: Fov) -> float:
    """How much further right a far point lies in the left picture: the eyes' axes apart."""
    return _axis(eye_width, *fov[0]) - _axis(eye_width, *fov[1])


def parse_patches(text: str) -> List[Patch]:
    """The measuring script's lines: x;y;shift;fit;contrast."""
    found = []
    for line in text.splitlines():
        parts = line.strip().split(";")
        if len(parts) != 5:
            continue
        try:
            found.append(Patch(int(parts[0]), int(parts[1]), float(parts[2]), float(parts[3]), float(parts[4])))
        except ValueError:
            continue
    return found


def verdict(patches: Sequence[Patch], far: float) -> Said:
    """What the patches say of the pictures' order."""
    told = [p.shift - far for p in patches if p.fit >= FIT_NEEDED and p.contrast >= CONTRAST_NEEDED]
    nearer = sum(1 for beside in told if beside >= BESIDE)
    behind = sum(1 for beside in told if beside <= -BESIDE)
    # Nothing of the world lies behind the far distance. What is drawn in order over an
    # exchanged picture - the runtime's own hands - is nearer, and fewer than the ground.
    if behind >= PATCHES_NEEDED and behind >= nearer:
        return Said("exchanged", nearer, behind)
    # (One match in three astray is a match astray, not a picture exchanged.)
    if nearer >= PATCHES_NEEDED and behind * 3 <= nearer:
        return Said("in order", nearer, behind)
    return Said("not told", nearer, behind)


def summary(said: Sequence[Said]) -> str:
    return ", ".join(f"{sum(1 for s in said if s.order == order)} {order}" for order in ("in order", "exchanged", "not told"))


def measure(picture: Path) -> List[Patch]:
    done = subprocess.run(["powershell", "-NoProfile", "-ExecutionPolicy", "Bypass", "-File", str(MEASURE), "-Picture", str(picture)],
                          capture_output=True, text=True, timeout=120.0)
    return parse_patches(done.stdout) if done.returncode == 0 else []


def judge_run(run: Path) -> List[Tuple[str, float, Said]]:
    """Every capture of a run with what it says, by time. Captures without a side file are left out."""
    captures = run / "chasm" / "captures" if (run / "chasm" / "captures").is_dir() else run
    found = []
    for picture in sorted(captures.glob("*.png")):
        side_file = picture.with_suffix(".toml")
        if picture.stem.endswith("_raw") or not side_file.is_file():
            continue
        side = parse_side(side_file.read_text(encoding="utf-8", errors="replace"))
        patches = measure(picture)
        if side is None or not patches:
            continue
        # (The script measures at 960 pixels an eye, whatever the picture's size.)
        found.append((picture.stem, side.time, verdict(patches, far_shift(960, side.fov))))
    return sorted(found, key=lambda entry: entry[1])


def report(judged: Sequence[Tuple[str, float, Said]]) -> str:
    """A run's captures, one a line, and the count."""
    lines = [f"{time:8.1f} s  {name:34s} {said.order:9s} ({said.nearer} patches nearer than far, {said.behind} behind it)"
             for name, time, said in judged]
    return "\n".join(lines + [summary([said for _, _, said in judged])]) + "\n"


def exchanged(judged: Sequence[Tuple[str, float, Said]]) -> List[str]:
    return [name for name, _, said in judged if said.order == "exchanged"]


def main(arguments: Sequence[str]) -> int:
    if not arguments:
        print(__doc__)
        return 2
    bad = 0
    for run in arguments:
        judged = judge_run(Path(run))
        print(f"{run}:")
        print(report(judged), end="")
        bad += len(exchanged(judged))
    return 1 if bad else 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
