#!/usr/bin/env python3
"""Runs Splinter Cell Blacklist with a BlacklistVR build under test, beside the
player's game: from a slot of its own (a mirror of the game folder, its own
Proton prefix), inside gamescope's headless backend - nothing on the desktop,
no input taken, no sound.

  tools/blvr-run.py --name first-light --seconds 90 --ini Debug.SceneProbe=1

The run's folder (artifacts/runs/<name>/<time>/) gets BlacklistVR.log, the
game window's pictures, the launch line and Proton's output. The run fails
(exit 1) when a --expect text is in no log line.

Steam has to run (Ubisoft Connect signs in with Steam's ticket). SteamVR does
not.
"""

from __future__ import annotations

import argparse
import os
import shutil
import signal
import subprocess
import sys
import time
from datetime import datetime
from pathlib import Path
from typing import List, Optional

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import blvr_harness as logic  # noqa: E402

ROOT = Path(__file__).resolve().parent.parent
STEAM = Path.home() / ".local/share/Steam"
GAME = STEAM / "steamapps/common/Tom Clancy's Splinter Cell Blacklist"
PLAYER_PREFIX = STEAM / f"steamapps/compatdata/{logic.APP_ID}"
# The compatibility tool Steam runs the game with (config.vdf, CompatToolMapping)
# and the runtime its toolmanifest.vdf asks for (require_tool_appid 4183110).
PROTON = STEAM / "compatibilitytools.d/GE-Proton11-5-x86_64/proton"
RUNTIME_ENTRY = STEAM / "steamapps/common/SteamLinuxRuntime_4/_v2-entry-point"
INSTANCES = Path.home() / ".local/share" / logic.INSTANCES_FOLDER
SCREENSHOT_DIR = Path("/tmp")
BUILD = ROOT / "build-linux-clangcl"
GAME_PROCESSES = ("Blacklist_DX11_game.exe", "Blacklist_game.exe")


def say(text: str) -> None:
    print(f"[blvr-run] {text}", flush=True)


def entries(folder: Path):
    out = []
    for entry in sorted(os.scandir(folder), key=lambda e: e.name):
        is_folder = entry.is_dir()
        out.append((entry.name, is_folder, 0 if is_folder else entry.stat().st_size))
    return out


def build_mirror(game_dir: Path) -> None:
    """The slot's game folder, made anew at every run from the player's."""
    plan = logic.mirror_plan(entries(GAME), entries(GAME / logic.SYSTEM))
    if game_dir.exists():
        shutil.rmtree(game_dir)
    game_dir.mkdir(parents=True)
    for relative, what in sorted(plan.items()):
        source, target = GAME / relative, game_dir / relative
        if what == "dir":
            target.mkdir(parents=True, exist_ok=True)
        elif what == "link":
            target.symlink_to(source)
        elif what == "copy":
            shutil.copy2(source, target)
    # The player's other plugins (the Fusion Fix) run in the mirror as they do
    # in the player's game; BlacklistVR's own files come from the build.
    scripts = GAME / logic.SYSTEM / "scripts"
    if scripts.is_dir():
        for entry in os.scandir(scripts):
            if entry.is_file() and not entry.name.lower().startswith("blacklistvr"):
                shutil.copy2(entry.path, game_dir / logic.SYSTEM / "scripts" / entry.name)


def prepare_prefix(prefix: Path, fresh: bool) -> None:
    if fresh and prefix.exists():
        shutil.rmtree(prefix)
    if not prefix.exists():
        say(f"Copying the player's prefix into the slot ({PLAYER_PREFIX})")
        shutil.copytree(PLAYER_PREFIX, prefix, symlinks=True)
    # The player's video settings again at every run: a run's own changes
    # (--video) do not stay in the slot.
    user = "pfx/drive_c/users/steamuser"
    source = PLAYER_PREFIX / user / logic.VIDEO_SETTINGS
    if source.is_file():
        shutil.copy2(source, prefix / user / logic.VIDEO_SETTINGS)
    registry = prefix / "pfx/user.reg"
    text = registry.read_text(encoding="utf-8", errors="surrogateescape")
    silent = logic.disable_audio(text)
    if silent != text:
        registry.write_text(silent, encoding="utf-8", errors="surrogateescape")


def processes():
    for entry in os.scandir("/proc"):
        if not entry.name.isdigit():
            continue
        try:
            with open(f"/proc/{entry.name}/cmdline", "rb") as handle:
                argv = handle.read().split(b"\0")
            cwd = os.readlink(f"/proc/{entry.name}/cwd")
        except OSError:
            continue
        yield int(entry.name), [a.decode("utf-8", "replace") for a in argv if a], cwd


def game_pid(game_dir: Path) -> Optional[int]:
    """The slot's own game: a game executable whose path lies in the mirror."""
    marker = str(game_dir)
    for pid, argv, cwd in processes():
        if not argv:
            continue
        name = argv[0].replace("\\", "/").rsplit("/", 1)[-1]
        if name in GAME_PROCESSES and (marker in " ".join(argv) or cwd.startswith(marker)):
            return pid
    return None


class Run:
    def __init__(self, args: argparse.Namespace):
        self.args = args
        self.slot = INSTANCES / f"slot-{args.slot}"
        self.game_dir = self.slot / "game"
        self.prefix = self.slot / "prefix"
        self.run_dir = ROOT / "artifacts/runs" / args.name / datetime.now().strftime("%Y%m%d-%H%M%S")
        self.log = self.game_dir / logic.SYSTEM / "BlacklistVR.log"
        self.process: Optional[subprocess.Popen] = None
        self.shot_index = 0
        self.notes: List[str] = []

    def deploy(self) -> None:
        scripts = self.game_dir / logic.SYSTEM / "scripts"
        plugin = Path(self.args.plugin) if self.args.plugin else BUILD / "BlacklistVR.asi"
        if not plugin.is_file():
            raise SystemExit(f"no plugin at {plugin} - build it first (cmake --build build-linux-clangcl)")
        shutil.copy2(plugin, scripts / "BlacklistVR.asi")
        for extra in self.args.file:
            shutil.copy2(extra, scripts / Path(extra).name)
        ini = list(self.args.ini)
        if self.args.vr:
            # The stand-in runtime in place of SteamVR, with the run's head.
            stand_in = BUILD / "openvr_mock.dll"
            if not stand_in.is_file():
                raise SystemExit(f"no stand-in runtime at {stand_in} - build it first")
            shutil.copy2(stand_in, scripts / "openvr_mock.dll")
            ini.append("Debug.OpenVRLibrary=openvr_mock.dll")
            if self.args.poses:
                shutil.copy2(self.args.poses, scripts / "openvr_mock_poses.txt")
        else:
            ini.append("VR.Enabled=0")
        (scripts / "BlacklistVR.ini").write_text(logic.plugin_ini(ini), encoding="utf-8")
        # The mirror's own copy of the game's settings takes the run's changes.
        game_ini = self.game_dir / logic.SYSTEM / "Blacklist.ini"
        if self.args.game_ini:
            text = game_ini.read_bytes().decode("latin-1")
            for pair in self.args.game_ini:
                text = logic.set_ini_value(text, *logic.split_setting(pair))
            game_ini.write_bytes(text.encode("latin-1"))

    def start(self) -> None:
        executable = str(self.game_dir / logic.EXECUTABLES[self.args.exe])
        arguments = logic.LAUNCHER_ARGUMENTS if self.args.exe == "launcher" else []
        command = logic.launch_command(str(RUNTIME_ENTRY), str(PROTON), executable, arguments,
                                       self.args.width, self.args.height, not self.args.window)
        extra = list(self.args.env)
        if self.args.vr:
            extra += [f"BLVR_MOCK_HEADSET={self.args.headset}"]
            extra += [f"BLVR_MOCK_HZ={self.args.hz}"] if self.args.hz else []
            extra += [f"BLVR_MOCK_IPD={self.args.ipd}"] if self.args.ipd else []
        env = logic.launch_environment(dict(os.environ), str(self.prefix), str(STEAM), extra)
        self.run_dir.mkdir(parents=True, exist_ok=True)
        (self.run_dir / "launch.txt").write_text(
            " ".join(command) + "\n" + "\n".join(
                f"{k}={env[k]}" for k in sorted(env)
                if k.startswith(("STEAM_COMPAT", "Steam", "WINE", "DXVK", "BLVR_", "PROTON"))) + "\n",
            encoding="utf-8")
        output = open(self.run_dir / "proton.log", "wb")
        working = self.game_dir / logic.SYSTEM if self.args.exe != "launcher" else self.game_dir
        say(f"Starting {self.args.exe} " + ("in a window" if self.args.window else "headless (gamescope)"))
        self.process = subprocess.Popen(command, env=env, cwd=str(working), stdout=output,
                                        stderr=subprocess.STDOUT, start_new_session=True)

    def shot(self, name: str) -> None:
        """A picture of the headless game: gamescope writes /tmp/gamescope_<date>.avif
        on SIGUSR2; the newest one since the request is brought over as PNG."""
        if self.args.window or self.process is None or self.process.poll() is not None:
            return
        asked = time.time()
        try:
            os.kill(self.process.pid, signal.SIGUSR2)
        except ProcessLookupError:
            return
        chosen = None
        deadline = time.time() + 6.0
        while time.time() < deadline and chosen is None:
            time.sleep(0.3)
            files = []
            for path in SCREENSHOT_DIR.glob("gamescope_*.avif"):
                try:
                    files.append((str(path), path.stat().st_mtime))
                except OSError:
                    continue
            chosen = logic.newest_screenshot(files, asked - 1.0)
        if chosen is None:
            self.notes.append(f"no screenshot from gamescope for '{name}'")
            return
        self.shot_index += 1
        target = self.run_dir / f"{self.shot_index:02d}-{name}.png"
        time.sleep(0.5)  # the file is still being encoded when it first appears
        done = subprocess.run(["magick", chosen, "-resize", f"{self.args.shot_width}x>", str(target)],
                              capture_output=True, text=True, timeout=60.0)
        if done.returncode != 0:
            self.notes.append(f"screenshot '{name}' could not be converted: {done.stderr[:200]}")
        Path(chosen).unlink(missing_ok=True)

    def wait_and_watch(self) -> None:
        started = time.time()
        game_seen_at: Optional[float] = None
        next_shot = started + self.args.shot_every
        while True:
            now = time.time()
            if self.process.poll() is not None:
                self.notes.append(f"the launch ended by itself after {now - started:.0f} s (exit {self.process.returncode})")
                return
            if game_seen_at is None and game_pid(self.game_dir) is not None:
                game_seen_at = now
                say(f"The game's process is there after {now - started:.0f} s")
            if game_seen_at is None and now - started > self.args.start_timeout:
                self.notes.append(f"no game process within {self.args.start_timeout:.0f} s")
                return
            if game_seen_at is not None and now - game_seen_at >= self.args.seconds:
                return
            if now >= next_shot:
                self.shot(f"t{int(now - started):04d}")
                next_shot = now + self.args.shot_every
            time.sleep(0.5)

    def slot_processes(self) -> List[tuple]:
        """(pid, name) of everything that runs in the slot's prefix: every process
        Proton started carries the prefix in its environment."""
        marker = f"STEAM_COMPAT_DATA_PATH={self.prefix}".encode()
        found = []
        for entry in os.scandir("/proc"):
            if not entry.name.isdigit() or int(entry.name) == os.getpid():
                continue
            try:
                with open(f"/proc/{entry.name}/environ", "rb") as handle:
                    if marker not in handle.read().split(b"\0"):
                        continue
                with open(f"/proc/{entry.name}/comm", "r", encoding="utf-8", errors="replace") as handle:
                    found.append((int(entry.name), handle.read().strip()))
            except OSError:
                continue
        return found

    def stop(self) -> None:
        self.shot("end")
        # Wine's server ends its prefix when asked to terminate: the game,
        # Ubisoft Connect and its helpers go with it. What is left after that
        # (gamescope, the runtime's launcher) is ended directly.
        for wanted, sig, patience in (("wineserver", signal.SIGTERM, 20.0), ("", signal.SIGTERM, 10.0),
                                      ("", signal.SIGKILL, 5.0)):
            targets = [pid for pid, name in self.slot_processes() if wanted in name]
            for pid in targets:
                try:
                    os.kill(pid, sig)
                except ProcessLookupError:
                    pass
            deadline = time.time() + patience
            while time.time() < deadline and any(wanted in name for _, name in self.slot_processes()):
                time.sleep(0.5)
        left = self.slot_processes()
        if left:
            self.notes.append("still running after the stop: " + ", ".join(f"{name} ({pid})" for pid, name in left))
        if self.process is not None and self.process.poll() is None:
            try:
                self.process.wait(timeout=10.0)
            except subprocess.TimeoutExpired:
                self.process.kill()

    def collect(self) -> int:
        lines: List[str] = []
        system = self.game_dir / logic.SYSTEM
        for name in ("BlacklistVR.log",):
            source = system / name
            if source.is_file():
                shutil.copy2(source, self.run_dir / name)
                lines = source.read_text(encoding="utf-8", errors="replace").splitlines()
        if not lines:
            self.notes.append("BlacklistVR.log was not written - the plugin did not load")
        scripts = system / "scripts"
        if (scripts / "openvr_mock.log").is_file():
            shutil.copy2(scripts / "openvr_mock.log", self.run_dir / "openvr_mock.log")
        # The plugin's eye dumps, as PNGs, and each pair side by side.
        dumps = sorted((scripts / "BlacklistVR-dumps").glob("eye-*.bmp")) if (scripts / "BlacklistVR-dumps").is_dir() else []
        for dump in dumps:
            target = self.run_dir / (dump.stem + ".png")
            done = subprocess.run(["magick", str(dump), "-resize", f"{self.args.shot_width}x>", str(target)],
                                  capture_output=True, text=True, timeout=120.0)
            if done.returncode != 0:
                self.notes.append(f"eye dump {dump.name} could not be converted: {done.stderr[:200]}")
        # The camera probe's memory snapshots, for tools/camdiff.py.
        for snapshot in sorted((scripts / "BlacklistVR-dumps").glob("camera-*.bin")):
            shutil.copy2(snapshot, self.run_dir / snapshot.name)
        for left in sorted(self.run_dir.glob("eye-*-L.png")):
            right = left.with_name(left.name.replace("-L.png", "-R.png"))
            if right.is_file():
                pair = left.with_name(left.name.replace("-L.png", "-pair.png"))
                subprocess.run(["magick", str(left), str(right), "+append", str(pair)], capture_output=True, timeout=120.0)
        missing = logic.log_marks(lines, self.args.expect)
        for note in self.notes:
            say(f"note: {note}")
        for mark in missing:
            say(f"MISSING in the log: {mark}")
        verdict = "PASS" if lines and not missing else "FAIL"
        (self.run_dir / "result.txt").write_text(
            verdict + "\n" + "".join(f"note: {n}\n" for n in self.notes) + "".join(f"missing: {m}\n" for m in missing),
            encoding="utf-8")
        say(f"{verdict} - {self.run_dir}")
        return 0 if verdict == "PASS" else 1

    def main(self) -> int:
        if game_pid(self.game_dir) is not None:
            raise SystemExit("a game of this slot is still running - end it or take another --slot")
        INSTANCES.mkdir(parents=True, exist_ok=True)
        prepare_prefix(self.prefix, self.args.fresh_prefix)
        if self.args.video:
            video = self.prefix / "pfx/drive_c/users/steamuser" / logic.VIDEO_SETTINGS
            video.write_text(logic.video_settings(video.read_text(encoding="latin-1"), self.args.video),
                             encoding="latin-1")
        build_mirror(self.game_dir)
        self.deploy()
        self.start()
        try:
            self.wait_and_watch()
        finally:
            self.stop()
        return self.collect()


def parse() -> argparse.Namespace:
    p = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    p.add_argument("--name", default="run")
    p.add_argument("--slot", type=int, default=1)
    p.add_argument("--exe", choices=sorted(logic.EXECUTABLES), default="launcher")
    # How long the game runs once its process is there, and how long to wait for it.
    p.add_argument("--seconds", type=float, default=60.0)
    p.add_argument("--start-timeout", type=float, default=240.0)
    p.add_argument("--plugin", default="", help="the BlacklistVR.asi under test (default: build-linux-clangcl)")
    p.add_argument("--file", action="append", default=[], metavar="FILE", help="another file for the scripts folder")
    p.add_argument("--ini", action="append", default=[], metavar="Section.Key=Value")
    p.add_argument("--game-ini", action="append", default=[], metavar="Section.Key=Value",
                   help="a value for the mirror's Blacklist.ini")
    p.add_argument("--video", action="append", default=[], metavar="Key=Value",
                   help="a value for the slot's videoSettings.ini (FullscreenViewportX=1284)")
    p.add_argument("--env", action="append", default=[], metavar="KEY=VALUE")
    p.add_argument("--expect", action="append", default=[], metavar="TEXT", help="a text the log must contain")
    # With the plugin's VR on, against the stand-in runtime (tools/mock-openvr):
    # no SteamVR, no headset. Without --vr the plugin's VR is off.
    p.add_argument("--vr", action="store_true")
    p.add_argument("--headset", choices=("beyond", "dreamair"), default="beyond")
    p.add_argument("--hz", default="", help="the stand-in's display rate over the headset's own")
    p.add_argument("--ipd", default="", help="the stand-in's eye distance in millimetres")
    p.add_argument("--poses", default="", metavar="FILE", help="the stand-in's head over time (tools/mock-openvr/MockRuntime.h)")
    p.add_argument("--width", type=int, default=1920)
    p.add_argument("--height", type=int, default=1080)
    p.add_argument("--shot-every", type=float, default=15.0)
    p.add_argument("--shot-width", type=int, default=1280)
    p.add_argument("--window", action="store_true", help="on the desktop instead of headless")
    p.add_argument("--fresh-prefix", action="store_true", help="copy the player's prefix into the slot again")
    return p.parse_args()


if __name__ == "__main__":
    raise SystemExit(Run(parse()).main())
