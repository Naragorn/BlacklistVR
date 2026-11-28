#!/usr/bin/env python3
"""Looks through the object dumps of a run (the plugin's [Debug] ObjectDumpAtSecond,
src/probe/ObjectDump.h) for a direction: where in the player's controller, figure,
camera actor and camera object does a given heading stand - as engine units
(65536 to the turn), as radians, as degrees, or as the unit vector of that
heading.

  objscan.py RUN_DIR --yaw NAME=UNITS [--yaw NAME=UNITS ...] [--dump N] [--within UNITS]

  objscan.py artifacts/runs/win-shot-dump/2026... --yaw own=17667 --yaw gaze=13116

Prints, for each object, the offsets whose value matches one of the headings, with
the form it has there. A field that holds the camera's own heading where head-gaze
aiming wants the gaze is a place the game still learns the camera's direction from.
"""
import argparse
import math
import struct
import sys
from pathlib import Path
from typing import Dict, List, Tuple

UNITS_PER_TURN = 65536
OBJECTS = ("controller", "figure", "actor", "camera")


def wrap(units: int) -> int:
    """An angle difference in engine units as the shortest way round."""
    return (units + UNITS_PER_TURN // 2) % UNITS_PER_TURN - UNITS_PER_TURN // 2


def forms(units: int) -> Dict[str, float]:
    """The forms a heading may be stored in besides engine units."""
    radians = units * 2.0 * math.pi / UNITS_PER_TURN
    return {"radians": radians, "degrees": math.degrees(radians), "cos": math.cos(radians), "sin": math.sin(radians)}


def matches(data: bytes, units: int, within: int) -> List[Tuple[int, str]]:
    """(offset, form) for every aligned place of `data` that holds the heading:
    an integer within `within` units of it (any number of whole turns away), a
    float equal to it in radians or degrees, or two floats in a row that are its
    cosine and sine."""
    found: List[Tuple[int, str]] = []
    tolerance = within * 2.0 * math.pi / UNITS_PER_TURN
    wanted = forms(units)
    count = len(data) // 4
    ints = struct.unpack_from(f"<{count}i", data)
    floats = struct.unpack_from(f"<{count}f", data)
    for index in range(count):
        offset = index * 4
        value = ints[index]
        if value != 0 and abs(value) < 64 * UNITS_PER_TURN and abs(wrap(value - units)) <= within:
            found.append((offset, f"units {value}"))
            continue
        real = floats[index]
        if not math.isfinite(real) or real == 0.0:
            continue
        if abs(real - wanted["radians"]) <= tolerance or abs(real - (wanted["radians"] - 2.0 * math.pi)) <= tolerance:
            found.append((offset, f"radians {real:.4f}"))
        elif abs(real - wanted["degrees"]) <= math.degrees(tolerance):
            found.append((offset, f"degrees {real:.2f}"))
        elif index + 1 < count and math.isfinite(floats[index + 1]):
            other = floats[index + 1]
            length = math.hypot(real, other)
            # A direction, whatever its length: the angle of the pair.
            if length > 0.2 and abs(wrap(round(math.atan2(other, real) * UNITS_PER_TURN / (2.0 * math.pi)) - units)) <= within \
                    and abs(length - 1.0) < 0.02:
                found.append((offset, f"vector ({real:.3f}, {other:.3f})"))
    return found


def parse_yaw(text: str) -> Tuple[str, int]:
    name, separator, value = text.partition("=")
    if not separator or not name:
        raise argparse.ArgumentTypeError(f"not NAME=UNITS: {text!r}")
    try:
        return name, int(value, 0)
    except ValueError:
        raise argparse.ArgumentTypeError(f"not NAME=UNITS: {text!r}") from None


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("run_dir")
    parser.add_argument("--yaw", action="append", type=parse_yaw, required=True, metavar="NAME=UNITS")
    parser.add_argument("--dump", type=int, default=0, help="which dump of the run (0 is the first)")
    parser.add_argument("--within", type=int, default=24, help="how many engine units off still counts (24)")
    args = parser.parse_args()
    for name in OBJECTS:
        path = Path(args.run_dir) / f"object-{args.dump}-{name}.bin"
        if not path.is_file():
            print(f"{name}: no dump at {path}")
            continue
        data = path.read_bytes()
        print(f"{name} ({len(data):#x} bytes)")
        for label, units in args.yaw:
            for offset, form in matches(data, units, args.within):
                print(f"  +{offset:04X}  {label:<6} {form}")
    return 0


if __name__ == "__main__":
    sys.exit(main())
