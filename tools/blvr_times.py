"""What held a session below the headset's rate: BlacklistVR.log's "Times:" lines, stretch by stretch.

Every five seconds the plugin logs how long a tick's steps took ([Debug] FrameTimes=1), with the graphics
card's time for a tick's renders when [Debug] CardTimes=1, and with SteamVR's timing of one frame against the
real runtime. This reads those lines and says, for each stretch below the rate, what its numbers point at:

  the card       - the graphics card worked for nearly the whole tick (CardTimes);
  the compositor - the game waited for the compositor for most of the tick;
  the eye renders - the renders on the game's thread took more of the tick than the game's own work;
  the game's own work - the game's logic, streaming and the like, outside the eye renders.

A pointer from the numbers, not a proof. Single pass would shorten the eye renders and the card's work, not
the game's own (docs/status.md, single pass).

Usage: python3 tools/blvr_times.py BlacklistVR.log [--rate 90]
"""

import argparse
import re
import sys
from dataclasses import dataclass, field
from typing import List, Optional

STRETCH = re.compile(
    r"\[\s*([\d.]+)\] Times: (\d+) tick\(s\) in (\d+) ms - mean / worst ms: wait ([\d.]+) / [\d.]+, "
    r"the tick's renders (.*?), submit ([\d.]+) / [\d.]+, tick's VR part ([\d.]+) / ([\d.]+)"
)
PAIR = re.compile(r"([\d.]+) / ([\d.]+)")
CARD = re.compile(r"\[\s*([\d.]+)\] Times: the graphics card - .*? renders ([\d.]+) / ([\d.]+) ms")
COMPOSITOR = re.compile(
    r"\[\s*([\d.]+)\] Times: the compositor - the game's frame took the graphics card ([\d.]+) ms.*?"
    r"the frame was shown (\d+) time\(s\), (\d+) late, (\d+) dropped"
)


@dataclass
class Stretch:
    """One five-second report. Times in ms, means unless named worst."""

    at: float
    ticks: int
    ms: int
    wait: float
    renders: List[float] = field(default_factory=list)
    submit: float = 0.0
    vr_part: float = 0.0
    vr_part_worst: float = 0.0
    card: Optional[float] = None  # the card's time for a tick's renders (CardTimes)
    frame_card: Optional[float] = None  # SteamVR: one frame's time on the card
    dropped: int = 0

    @property
    def rate(self) -> float:
        return self.ticks * 1000.0 / self.ms if self.ms > 0 else 0.0

    @property
    def period(self) -> float:
        return self.ms / self.ticks if self.ticks > 0 else 0.0


def parse(lines) -> List[Stretch]:
    """The stretches of a log, each with the card's and the compositor's lines that follow it."""
    stretches: List[Stretch] = []
    for line in lines:
        m = STRETCH.search(line)
        if m:
            renders = [float(mean) for mean, _ in PAIR.findall(m.group(5))]
            stretches.append(Stretch(float(m.group(1)), int(m.group(2)), int(m.group(3)), float(m.group(4)), renders,
                                     float(m.group(6)), float(m.group(7)), float(m.group(8))))
            continue
        if not stretches:
            continue
        m = CARD.search(line)
        if m and float(m.group(1)) == stretches[-1].at:
            stretches[-1].card = float(m.group(2))
            continue
        m = COMPOSITOR.search(line)
        if m and float(m.group(1)) == stretches[-1].at:
            stretches[-1].frame_card = float(m.group(2))
            stretches[-1].dropped = int(m.group(5))
    return stretches


def suspect(stretch: Stretch, rate: float) -> Optional[str]:
    """What a stretch below the rate points at; None when it held the rate (2 % spared)."""
    if stretch.ticks <= 0 or stretch.rate >= rate * 0.98:
        return None
    period = stretch.period
    if stretch.card is not None and stretch.card >= 0.85 * period:
        return "the card"
    if stretch.wait >= 0.5 * period:
        return "the compositor"
    renders = sum(stretch.renders)
    own = max(period - stretch.vr_part, 0.0)
    return "the eye renders" if renders >= own else "the game's own work"


def summary(stretches: List[Stretch], rate: float) -> List[str]:
    out = []
    slow = [(s, suspect(s, rate)) for s in stretches]
    slow = [(s, what) for s, what in slow if what is not None]
    out.append(f"{len(stretches)} stretch(es); {len(stretches) - len(slow)} held {rate:g} a second.")
    for s, what in slow:
        own = max(s.period - s.vr_part, 0.0)
        card = f"{s.card:.1f}" if s.card is not None else "-"
        frame = f", one frame on the card {s.frame_card:.1f} ms" if s.frame_card is not None else ""
        out.append(f"  at {s.at:7.1f} s: {s.rate:5.1f} a second - {what} (a tick {s.period:.1f} ms: renders "
                   f"{sum(s.renders):.1f}, the game's own {own:.1f}, wait {s.wait:.1f}, card {card}{frame})")
    if slow:
        counts = {}
        for _, what in slow:
            counts[what] = counts.get(what, 0) + 1
        out.append("Below the rate: " + ", ".join(f"{what} {n}" for what, n in sorted(counts.items())) + ".")
        if all(s.card is None for s, _ in slow):
            out.append("No card times in these stretches: run with [Debug] CardTimes=1 to tell the card apart.")
    return out


def main(argv=None) -> int:
    p = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    p.add_argument("log")
    p.add_argument("--rate", type=float, default=90.0, help="the headset's rate (default 90)")
    args = p.parse_args(argv)
    with open(args.log, encoding="utf-8", errors="replace") as f:
        stretches = parse(f)
    if not stretches:
        print("no Times lines of this plugin's format - was [Debug] FrameTimes=1 set?")
        return 1
    print("\n".join(summary(stretches, args.rate)))
    return 0


if __name__ == "__main__":
    sys.exit(main())
