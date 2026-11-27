#!/usr/bin/env python3
"""What the camera probe's look input changed ([Debug] CameraProbeAtSecond,
src/probe/CameraProbe.h): compares the three memory snapshots of a run.

  tools/camdiff.py artifacts/runs/<name>/<time>/

Prints, for the player controller and for the camera object, every 4-byte field
that changed between the snapshots - as an integer and as a float - and marks the
ones that changed with the X input only, with the Y input only, or with both.
A direction the game keeps is among the first two kinds.
"""

from __future__ import annotations

import struct
import sys
from pathlib import Path
from typing import Dict, List, Tuple

BLOCK_NAMES = ("controller", "camera", "camera object")


def parse_dump(data: bytes) -> List[Tuple[int, bytes]]:
    """[(object address, its bytes)] of a snapshot: blocks of address, size, bytes."""
    blocks = []
    position = 0
    while position + 8 <= len(data):
        address, size = struct.unpack_from("<II", data, position)
        position += 8
        if position + size > len(data):
            raise ValueError("a block runs past the end of the file")
        blocks.append((address, data[position:position + size]))
        position += size
    return blocks


def changed_fields(before: bytes, after: bytes) -> Dict[int, Tuple[bytes, bytes]]:
    """offset -> (the 4 bytes before, after) for every field that differs."""
    out = {}
    for offset in range(0, min(len(before), len(after)) - 3, 4):
        a, b = before[offset:offset + 4], after[offset:offset + 4]
        if a != b:
            out[offset] = (a, b)
    return out


def classify(x_changes: Dict[int, object], y_changes: Dict[int, object]) -> Dict[int, str]:
    """offset -> 'X', 'Y' or 'XY': which input a field changed with."""
    kinds = {}
    for offset in sorted(set(x_changes) | set(y_changes)):
        kinds[offset] = ("X" if offset in x_changes else "") + ("Y" if offset in y_changes else "")
    return kinds


def describe(raw: bytes) -> str:
    integer = struct.unpack("<i", raw)[0]
    number = struct.unpack("<f", raw)[0]
    plausible = number == number and (number == 0.0 or 1e-6 < abs(number) < 1e9)
    return f"{integer:>12d} {number:>14.5f}" if plausible else f"{integer:>12d} {'':>14}"


def report(snapshots: List[List[Tuple[int, bytes]]]) -> List[str]:
    lines = []
    for index, name in enumerate(BLOCK_NAMES):
        blocks = [snapshot[index] if index < len(snapshot) else (0, b"") for snapshot in snapshots]
        if len({address for address, _ in blocks}) != 1:
            lines.append(f"{name}: the object moved between the snapshots ({[hex(a) for a, _ in blocks]}) - not compared")
            continue
        x_changes = changed_fields(blocks[0][1], blocks[1][1])
        y_changes = changed_fields(blocks[1][1], blocks[2][1])
        kinds = classify(x_changes, y_changes)
        lines.append(f"{name} at {blocks[0][0]:#010x}: {len(kinds)} field(s) changed "
                     f"({sum(k == 'X' for k in kinds.values())} with X only, {sum(k == 'Y' for k in kinds.values())} with Y only)")
        lines.append(f"  {'offset':>7} {'with':>4}  {'before X':>27}  {'after X':>27}  {'after Y':>27}")
        for offset, kind in kinds.items():
            values = [block[1][offset:offset + 4] for block in blocks]
            lines.append(f"  +{offset:#06x} {kind:>4}  " + "  ".join(describe(v) for v in values))
    return lines


def main() -> int:
    if len(sys.argv) != 2:
        print(__doc__)
        return 2
    folder = Path(sys.argv[1])
    paths = [folder / f"camera-{i}.bin" for i in range(3)]
    missing = [str(p) for p in paths if not p.is_file()]
    if missing:
        print("missing: " + ", ".join(missing))
        return 1
    print("\n".join(report([parse_dump(p.read_bytes()) for p in paths])))
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
