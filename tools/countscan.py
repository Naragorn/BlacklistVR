#!/usr/bin/env python3
"""Looks through the object dumps of a run (the plugin's [Debug] ObjectDumpAtSecond,
src/probe/ObjectDump.h) for a count: which fields of an object go down by one for every
shot the run fired between its dumps - the ammunition in a gun - or change at all
between two dumps (after a reload: the magazine up, the reserve down by as much).

  countscan.py RUN_DIR --object weapon --dump 0=0 --dump 1=3 --dump 2=5
      fields whose value is the first dump's less the shots fired by each dump
  countscan.py RUN_DIR --object weapon --changed 3 4
      every small whole number that differs between dumps 3 and 4

A field is looked at as a 32-bit integer, a 16-bit one, a byte and a float (whole
numbers only), at the alignment of its size. A count that goes up is a negative number
of shots.
"""
import argparse
import struct
import sys
from pathlib import Path
from typing import List, Sequence, Tuple

# (name, struct format, size): the forms a count may be stored in.
FORMS = (("int32", "<i", 4), ("int16", "<h", 2), ("uint8", "<B", 1), ("float", "<f", 4))
# Larger than this a value is no count (a pointer, a hash, a time).
LARGEST = 1_000_000


def _values(dumps: Sequence[bytes], offset: int, form: str, size: int) -> List[float]:
    return [struct.unpack_from(form, data, offset)[0] for data in dumps]


def _whole(value: float) -> bool:
    return abs(value) < LARGEST and abs(value - round(value)) < 1e-3


def follows(dumps: Sequence[bytes], shots: Sequence[int]) -> List[Tuple[int, str, List]]:
    """(offset, form, values) of every field that is the first dump's value less the
    shots fired by each dump. Nothing when no shot is asked for: then every field that
    stays would follow."""
    if len(dumps) != len(shots):
        raise ValueError(f"{len(dumps)} dump(s) and {len(shots)} count(s) of shots")
    if all(s == shots[0] for s in shots):
        return []
    length = min(len(data) for data in dumps)
    found = []
    for name, form, size in FORMS:
        for offset in range(0, length - size + 1, size):
            values = _values(dumps, offset, form, size)
            if name == "float" and not all(_whole(v) for v in values):
                continue
            if any(abs(v) >= LARGEST for v in values):
                continue
            first = values[0] + shots[0]
            if all(abs(v - (first - s)) < 1e-3 for v, s in zip(values, shots)):
                found.append((offset, name, [round(v) if name == "float" else v for v in values]))
    return found


def changed(before: bytes, after: bytes, limit: int = 10_000) -> List[Tuple[int, int, int]]:
    """(offset, before, after) of every aligned 32-bit integer below `limit` either side
    that differs."""
    length = min(len(before), len(after))
    out = []
    for offset in range(0, length - 3, 4):
        a, b = struct.unpack_from("<i", before, offset)[0], struct.unpack_from("<i", after, offset)[0]
        if a != b and abs(a) < limit and abs(b) < limit:
            out.append((offset, a, b))
    return out


def _dump(run: Path, index: int, name: str) -> bytes:
    path = run / f"object-{index}-{name}.bin"
    if not path.is_file():
        raise SystemExit(f"no dump {path.name} in {run}")
    return path.read_bytes()


def report(run: Path, name: str, pairs: Sequence[Tuple[int, int]]) -> List[str]:
    dumps = [_dump(run, index, name) for index, _ in pairs]
    shots = [count for _, count in pairs]
    found = follows(dumps, shots)
    lines = [f"{name}: {len(found)} field(s) follow the shots {shots}"]
    for offset, form, values in found:
        lines.append(f"  +{offset:X}h {form}: " + " ".join(str(v) for v in values))
    return lines


def _pair(text: str) -> Tuple[int, int]:
    index, _, count = text.partition("=")
    return int(index), int(count)


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    parser.add_argument("run_dir")
    parser.add_argument("--object", default="weapon")
    parser.add_argument("--dump", action="append", type=_pair, default=[], metavar="INDEX=SHOTS")
    parser.add_argument("--changed", nargs=2, type=int, metavar=("A", "B"))
    args = parser.parse_args()
    run = Path(args.run_dir)
    if args.changed:
        a, b = args.changed
        for offset, before, after in changed(_dump(run, a, args.object), _dump(run, b, args.object)):
            print(f"  +{offset:X}h: {before} -> {after} ({after - before:+d})")
        return 0
    print("\n".join(report(run, args.object, args.dump)))
    return 0


if __name__ == "__main__":
    sys.exit(main())
