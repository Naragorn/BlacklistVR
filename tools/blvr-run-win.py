#!/usr/bin/env python3
"""Runs Splinter Cell Blacklist on Windows with a BlacklistVR build under test,
beside the player's game: from a slot of its own (a mirror of the game folder)
and on a desktop of its own - nothing on the player's desktop, no keyboard or
mouse taken, the game's sound off.

  python tools/blvr-run-win.py --name first-light --seconds 90 --ini Debug.SceneProbe=1
  python tools/blvr-run-win.py --name stereo --vr --seconds 100 --ini Debug.EyeDumpCount=1 --ini Debug.EyeDumpAtSecond=88

The run's folder (artifacts/runs/<name>/<time>/) gets BlacklistVR.log, the
plugin's eye dumps as PNGs, the launch line and what the run saw of the game's
window. The run fails (exit 1) when a --expect text is in no log line.

What Windows cannot keep apart: the game's settings and saves lie in the
player's Documents. The run keeps a copy of that folder and puts back whatever
it finds changed afterwards.

--steamvr runs against the real SteamVR in place of the stand-in runtime.
"""

from __future__ import annotations

import argparse
import os
import re
import shutil
import subprocess
import sys
import time
import winreg
from datetime import datetime
from pathlib import Path
from typing import Dict, List, Optional

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import blvr_eyes as eyes  # noqa: E402
import blvr_harness as logic  # noqa: E402
import blvr_held as held_store  # noqa: E402
import blvr_win as win  # noqa: E402

ROOT = Path(__file__).resolve().parent.parent
GAME_FOLDER = "steamapps/common/Tom Clancy's Splinter Cell Blacklist"
GAME_PROCESSES = ("Blacklist_DX11_game.exe", "Blacklist_game.exe")
GAME_WINDOW_CLASS = "BlacklistUnrealWWindowsViewportWindow"
# Ubisoft Connect: the game's loader starts it when it does not run, and the
# game then comes from it.
CONNECT_PROCESSES = ("upc.exe", "UbisoftGameLauncher.exe", "UbisoftGameLauncher64.exe", "UplayWebCore.exe",
                     "UbisoftConnect.exe")
DESKTOP = "blvr-harness"
CONVERTER = ROOT / "tools/win/dumps-to-png.ps1"


def say(text: str) -> None:
    print(f"[blvr-run] {text}", flush=True)


def find_game() -> Path:
    """The player's game folder: BLVR_GAME_DIR, or the Steam library that has it."""
    if os.environ.get("BLVR_GAME_DIR"):
        return Path(os.environ["BLVR_GAME_DIR"])
    with winreg.OpenKey(winreg.HKEY_CURRENT_USER, r"Software\Valve\Steam") as key:
        steam = Path(winreg.QueryValueEx(key, "SteamPath")[0])
    libraries = [steam]
    index = steam / "steamapps/libraryfolders.vdf"
    if index.is_file():
        for match in re.finditer(r'"path"\s+"([^"]+)"', index.read_text(encoding="utf-8", errors="replace")):
            libraries.append(Path(match.group(1).replace("\\\\", "\\")))
    for library in libraries:
        if (library / GAME_FOLDER / logic.SYSTEM).is_dir():
            return library / GAME_FOLDER
    raise SystemExit("the game was found in no Steam library - set BLVR_GAME_DIR")


def documents() -> Path:
    """The folder the game keeps its settings and saves in."""
    with winreg.OpenKey(winreg.HKEY_CURRENT_USER,
                        r"Software\Microsoft\Windows\CurrentVersion\Explorer\User Shell Folders") as key:
        personal = os.path.expandvars(winreg.QueryValueEx(key, "Personal")[0])
    return Path(personal) / "Ubisoft/Blacklist"


def player_folders(game_documents: Path) -> List[Path]:
    """Where a run of the game can write the player's own settings and saves on
    Windows, whichever folder the game is started from: its folder in Documents,
    the 5th-echelon loader's saves (its uplay.toml, SaveDir = "Roaming"; the
    folder's name is spelt as the loader spells it), and Ubisoft Connect's copies
    of the game's saves (its id there is 449)."""
    folders = [game_documents, Path(os.environ.get("APPDATA", "")) / "5th-Echolon/Saves"]
    try:
        with winreg.OpenKey(winreg.HKEY_LOCAL_MACHINE, r"SOFTWARE\WOW6432Node\Ubisoft\Launcher") as key:
            connect = Path(winreg.QueryValueEx(key, "InstallDir")[0])
        folders += sorted((connect / "savegames").glob("*/449"))
    except OSError:
        pass
    return [folder for folder in folders if folder.is_dir()]


def openxr_layer_manifests() -> List[str]:
    """The manifests of the implicit OpenXR API layers this PC has registered
    (for logic.chasm_layer_switches)."""
    texts: List[str] = []
    for hive in (winreg.HKEY_LOCAL_MACHINE, winreg.HKEY_CURRENT_USER):
        try:
            with winreg.OpenKey(hive, r"SOFTWARE\Khronos\OpenXR\1\ApiLayers\Implicit") as key:
                for index in range(winreg.QueryInfoKey(key)[1]):
                    try:
                        texts.append(Path(winreg.EnumValue(key, index)[0]).read_text(encoding="utf-8-sig", errors="replace"))
                    except OSError:
                        pass
        except OSError:
            pass
    return texts


def entries(folder: Path):
    out = []
    for entry in sorted(os.scandir(folder), key=lambda e: e.name):
        is_folder = entry.is_dir()
        out.append((entry.name, is_folder, 0 if is_folder else entry.stat().st_size))
    return out


class Run:
    def __init__(self, args: argparse.Namespace):
        self.args = args
        self.game = find_game()
        base = Path(os.environ.get("BLVR_HARNESS_DIR") or f"{self.game.drive}\\{logic.INSTANCES_FOLDER}")
        self.slot = base / f"slot-{args.slot}"
        self.game_dir = self.slot / "game"
        self.system = self.game_dir / logic.SYSTEM
        self.scripts = self.system / "scripts"
        artifacts = Path(os.environ.get("BLVR_ARTIFACTS") or ROOT / "artifacts")
        self.run_dir = artifacts / "runs" / args.name / datetime.now().strftime("%Y%m%d-%H%M%S")
        self.build = Path(args.build) if args.build else ROOT / "build-msvc"
        self.documents = documents()
        self.guarded = player_folders(self.documents)
        # The player's files as they were, on disk for the length of the run
        # (tools/blvr_held.py).
        self.held = self.slot / "held-documents"
        self.guarded_before: Dict[Path, Dict[str, bytes]] = {}
        self.connect_before = bool(win.processes_named(CONNECT_PROCESSES))
        self.desktop: Optional[win.Desktop] = None
        self.process: Optional[int] = None
        self.launch_arguments: tuple = ()
        self.launched_at = 0.0
        self.dialog_answered_at = 0.0
        self.dialog_stuck = False
        self.loader = "player"
        self.hidden_boxes: set = set()
        self.notes: List[str] = []
        self.shot_index = 0
        self.keys = logic.key_script(args.key)
        # --chasm: the framework's runtime on its emulated headset.
        self.chasm_dir = self.run_dir / "chasm"
        self.chasm_process: Optional[int] = None
        self.chasm_captures: List[subprocess.Popen] = []
        self.chasm_shots = 0

    # --- before the start -----------------------------------------------------

    def mirror(self) -> None:
        """The slot's game folder, made anew at every run from the player's."""
        root, system = entries(self.game), entries(self.game / logic.SYSTEM)
        plan = logic.mirror_plan(root, system)
        folders = {name for name, is_folder, _ in root if is_folder}
        folders |= {f"{logic.SYSTEM}/{name}" for name, is_folder, _ in system if is_folder}
        folders |= {path for path, what in plan.items() if what == "dir"}
        win.remove_tree(str(self.game_dir))
        self.slot.mkdir(parents=True, exist_ok=True)
        win.build_mirror(logic.windows_mirror_steps(plan, folders), str(self.game), str(self.game_dir))
        # The game's link to Ubisoft Connect (blvr_harness.loader_mode).
        files = [name for name, is_folder, _ in system if not is_folder]
        self.loader = logic.loader_mode(files, self.args.loader)
        if self.loader == "ubisoft":
            source = logic.loader_source(files, keep_players=False)
            shutil.copy2(self.game / logic.SYSTEM / source, self.system / logic.LOADER)
        elif self.loader == "offline":
            config = self.system / logic.LOADER_CONFIG
            config.write_bytes(logic.with_cd_key(config.read_bytes().decode("utf-8")).encode("utf-8"))
        say(f"Loader: {self.loader}" + ("" if self.loader == self.args.loader else f" (asked: {self.args.loader})"))
        # The player's other plugins (the Fusion Mod) run in the mirror as they
        # do in the player's game; BlacklistVR's own files come from the build.
        scripts = self.game / logic.SYSTEM / "scripts"
        if scripts.is_dir():
            files = [entry.name for entry in os.scandir(scripts) if entry.is_file()]
            for name in logic.taken_scripts(files, self.args.without):
                shutil.copy2(scripts / name, self.scripts / name)
            left = sorted(set(logic.taken_scripts(files, [])) - set(logic.taken_scripts(files, self.args.without)))
            if left:
                say("Left out of the mirror's scripts folder: " + ", ".join(left))

    def deploy(self) -> None:
        plugin = Path(self.args.plugin) if self.args.plugin else self.build / "BlacklistVR.asi"
        if not plugin.is_file():
            raise SystemExit(f"no plugin at {plugin} - build it first (cmake --build build-msvc)")
        shutil.copy2(plugin, self.scripts / "BlacklistVR.asi")
        for extra in self.args.file:
            if Path(extra).is_dir():
                shutil.copytree(extra, self.scripts / Path(extra).name, dirs_exist_ok=True)
            else:
                shutil.copy2(extra, self.scripts / Path(extra).name)
        ini = list(self.args.ini)
        if self.args.chasm:
            # The framework's runtime in SteamVR's place (src/vr/RuntimeChasm.h).
            link = ROOT / logic.CHASM_LINK_LIBRARY
            if not link.is_file():
                raise SystemExit(f"no {link.name} at {link} - build it first (cargo build --release --target "
                                 "i686-pc-windows-msvc, in chasm/)")
            shutil.copy2(link, self.scripts / link.name)
            ini += logic.chasm_plugin_ini()
        elif self.args.steamvr:
            shutil.copy2(ROOT / "third_party/openvr/win32/openvr_api.dll", self.scripts / "openvr_api.dll")
        elif self.args.vr:
            # The stand-in runtime in place of SteamVR, with the run's head.
            stand_in = self.build / "openvr_mock.dll"
            if not stand_in.is_file():
                raise SystemExit(f"no stand-in runtime at {stand_in} - build it first")
            shutil.copy2(stand_in, self.scripts / "openvr_mock.dll")
            ini.append("Debug.OpenVRLibrary=openvr_mock.dll")
            if self.args.poses:
                shutil.copy2(self.args.poses, self.scripts / "openvr_mock_poses.txt")
        else:
            ini.append("VR.Enabled=0")
        if self.args.pad:
            # The game asks XInput only for a pad it found through DirectInput; the
            # plugin says so for the stand-in (src/probe/PadGate.h).
            ini.append("Debug.StandInPad=1")
        (self.scripts / "BlacklistVR.ini").write_text(logic.plugin_ini(ini), encoding="utf-8")
        if self.args.pad:
            # A gamepad that is not there, played from a script: XInput's place
            # beside the game's executable (tools/mock-xinput).
            pad = self.build / "mock-xinput" / "xinput1_3.dll"
            if not pad.is_file():
                raise SystemExit(f"no stand-in gamepad at {pad} - build it first")
            shutil.copy2(pad, self.system / "xinput1_3.dll")
            shutil.copy2(self.args.pad, self.system / "xinput_mock_pad.txt")
        # The mirror's own copies of the game's and the other plugins' settings
        # take the run's changes.
        game_ini = list(self.args.game_ini) + ([] if self.args.sound else ["Engine.GameEngine.UseSound=False"])
        self.change_ini(self.system / "Blacklist.ini", game_ini)
        for name in sorted({pair.partition(":")[0] for pair in self.args.plugin_ini}):
            pairs = [pair.partition(":")[2] for pair in self.args.plugin_ini if pair.partition(":")[0] == name]
            self.change_ini(self.scripts / name, pairs)

    @staticmethod
    def change_ini(path: Path, pairs: List[str]) -> None:
        if not pairs:
            return
        # (Another plugin's file may not be there yet: it then starts as these values.)
        text = path.read_bytes().decode("latin-1") if path.is_file() else ""
        for pair in pairs:
            text = logic.set_ini_value(text, *logic.split_setting(pair))
        path.write_bytes(text.encode("latin-1"))

    def settle_held(self) -> None:
        """A run that was ended from outside put nothing back; its copy of the
        player's files is still there."""
        found = held_store.held(self.held)
        differs = held_store.differences(found) if found is not None else {}
        what = held_store.decide(held_store.begun(self.held), found is not None, bool(differs), self.args.put_back,
                                 self.args.keep_as_is)
        said = "; ".join(f"{folder}: changed {changed}, added {added}, removed {removed}"
                         for folder, (changed, added, removed) in differs.items())
        if what == "refuse":
            raise SystemExit(f"a run that was interrupted left the player's files changed - {said}. The files as they "
                             f"were before it are in {self.held}. Run again with --put-back to make them what they "
                             "were (what was played since is lost), or with --keep-as-is to leave them as they are.")
        if what == "put back":
            for folder, before in found.items():
                held_store.put_back(folder, before)
            self.notes.append(f"put back after an interrupted run - {said}")
        if what != "nothing":
            held_store.drop(self.held)

    def hold_documents(self) -> None:
        self.guarded_before = held_store.hold(self.held, self.guarded)
        if self.args.video:
            video = self.documents / "videoSettings.ini"
            video.write_text(logic.video_settings(video.read_text(encoding="latin-1"), self.args.video),
                             encoding="latin-1")

    def restore_documents(self) -> None:
        """Whatever the run changed in the player's settings and saves is put
        back, and said."""
        for folder, before in self.guarded_before.items():
            changed, added, removed = held_store.put_back(folder, before)
            if changed or added or removed:
                self.notes.append(f"put back in {folder}: changed {changed}, added {added}, removed {removed}")
        held_store.drop(self.held)

    # --- the run --------------------------------------------------------------

    def start(self) -> None:
        executable = self.game_dir / logic.EXECUTABLES[self.args.exe]
        # Steam's argument goes to the game too, as the launcher hands it on:
        # with it Ubisoft Connect signs in with Steam's ticket.
        arguments = list(logic.LAUNCHER_ARGUMENTS) + list(self.args.arg)
        env = dict(os.environ)
        env.update({"SteamAppId": logic.APP_ID, "SteamGameId": logic.APP_ID})
        if self.args.vr and not self.args.steamvr:
            env["BLVR_MOCK_HEADSET"] = self.args.headset
            if self.args.hz:
                env["BLVR_MOCK_HZ"] = self.args.hz
            if self.args.ipd:
                env["BLVR_MOCK_IPD"] = self.args.ipd
        for pair in self.args.env:
            key, separator, value = pair.partition("=")
            if not separator or not key:
                raise SystemExit(f"not KEY=VALUE: {pair!r}")
            env[key] = value
        working = self.system if self.args.exe != "launcher" else self.game_dir
        self.run_dir.mkdir(parents=True, exist_ok=True)
        (self.run_dir / "launch.txt").write_text(
            f"{executable} {' '.join(arguments)}\ncwd={working}\ndesktop={'the player' + chr(39) + 's' if self.args.window else DESKTOP}\n" +
            "".join(f"{k}={env[k]}\n" for k in sorted(env) if k.startswith(("Steam", "BLVR_"))), encoding="utf-8")
        self.desktop = win.Desktop(None if self.args.window else DESKTOP)
        if self.args.chasm:
            env["RUSTVR_LINK"] = logic.chasm_link(self.args.slot)
            self.start_chasm()
        say(f"Starting {self.args.exe} " + ("on the player's desktop" if self.args.window else f"on the desktop '{DESKTOP}'"))
        self.launch_arguments = (str(executable), arguments, str(working), env, None if self.args.window else DESKTOP)
        self.launch()

    def start_chasm(self) -> None:
        """The framework's runtime before the game: the plugin looks for it once,
        at the game's start. On its emulated headset: on the run's own desktop,
        with its own folder for settings and logs. With --chasm-headset: on the
        PC's OpenXR runtime and the real headset, on the player's desktop, with
        the player's own settings and OpenXR layers."""
        release, headset = self.args.chasm, self.args.chasm_headset
        missing = logic.chasm_missing(os.listdir(release) if os.path.isdir(release) else [], headset)
        if missing:
            raise SystemExit(f"{release} lacks {', '.join(missing)} - build the framework first (cargo build --release "
                             "-p rustvr-runtime -p rustvr-xrsim)")
        self.chasm_dir.mkdir(parents=True, exist_ok=True)
        data = ""
        if not headset:
            data = str(self.chasm_dir / "runtime")
            os.makedirs(data, exist_ok=True)
            Path(data, "settings.toml").write_text(logic.chasm_runtime_settings(self.args.sound), encoding="utf-8")
        # (The emulated headset runs in its own folder: the script by its full path.)
        script = os.path.abspath(self.args.chasm_script) if self.args.chasm_script else ""
        program, arguments = logic.chasm_command(release, str(self.chasm_dir), script, headset)
        env = logic.chasm_environment(dict(os.environ), logic.chasm_link(self.args.slot), data,
                                      [] if headset else logic.chasm_layer_switches(openxr_layer_manifests()))
        _pid, self.chasm_process = win.launch(program, arguments, str(self.chasm_dir), env,
                                              None if self.args.window or headset else DESKTOP)
        say(f"The framework's runtime runs on {'the headset' if headset else 'its emulated headset'} "
            f"({logic.chasm_link(self.args.slot)})")
        time.sleep(self.args.chasm_lead)
        if win.exit_code(self.chasm_process) is not None:
            raise SystemExit(f"the framework's runtime ended at once (exit code {win.exit_code(self.chasm_process)}) - see " +
                             (r"%LOCALAPPDATA%\RustVR\rustvr.log; an OpenXR API layer made for other programs can end it "
                              "(docs/harness.md)" if headset else str(self.chasm_dir)))

    def stop_chasm(self) -> None:
        if self.chasm_process is None:
            return
        for capture in self.chasm_captures:
            try:
                capture.wait(timeout=20.0)
            except subprocess.TimeoutExpired:
                capture.kill()
        if not self.args.chasm_headset:
            # As a player closing the headset's session would; then whatever is left.
            subprocess.run(logic.chasm_quit_command(self.args.chasm, str(self.chasm_dir)), capture_output=True, timeout=30.0)
            deadline = time.time() + 15.0
            while time.time() < deadline and win.exit_code(self.chasm_process) is None:
                time.sleep(0.5)
        left = [(pid, path) for pid, path in win.processes_under(self.args.chasm)
                if os.path.basename(path) in ("rustvr-xrsim.exe", "rustvr-play.exe")]
        for pid, path in left:
            if not self.args.chasm_headset:
                self.notes.append(f"{os.path.basename(path)} did not end with its session - ended")
            win.terminate(pid)
        win.close_handle(self.chasm_process)
        self.chasm_process = None

    def launch(self) -> None:
        if self.process is not None:
            win.close_handle(self.process)
        _pid, self.process = win.launch(*self.launch_arguments)
        self.launched_at = time.time()

    def slot_processes(self):
        return win.processes_under(str(self.game_dir))

    def game_window(self) -> Optional[Dict[str, object]]:
        """The game's own window on the run's desktop. On the way, a message box
        of the player's loader is taken off the desktop: 5th-echelon's "PANIC"
        (its server not reached) ends the game when it is answered, and only
        then (read in its source, hooks/src/lib.rs: the message box, then
        std::process::exit; measured 2026-11-27, both ways)."""
        if self.desktop is None:
            return None
        pids = {pid for pid, _path in self.slot_processes()}
        own = [w for w in self.desktop.windows() if w["pid"] in pids and w["visible"]]
        for box in own:
            if (box["class"] == "#32770" and box["title"] == "PANIC" and box["window"] not in self.hidden_boxes
                    and not self.args.keep_boxes):
                self.hidden_boxes.add(box["window"])
                self.desktop.hide(box["window"])
                say("The loader's PANIC message taken off the desktop, unanswered")
        game = [w for w in own if w["class"] == GAME_WINDOW_CLASS]
        return game[0] if game else None

    def shot(self, name: str) -> None:
        """A picture of the largest visible window on the run's desktop, whoever
        owns it: the game's, or what stands in its way (a sign-in, a dialog).
        With --chasm also what the emulated headset shows in both eyes."""
        if self.desktop is None:
            return
        if self.chasm_process is not None and not self.args.chasm_headset and win.exit_code(self.chasm_process) is None:
            # Not waited for: saving takes about a second (chasm/captures/<name>.png).
            self.chasm_captures = [c for c in self.chasm_captures if c.poll() is None]
            self.chasm_shots += 1  # (a new name each time: the headset takes a name once)
            self.chasm_captures.append(subprocess.Popen(
                logic.chasm_capture_command(self.args.chasm, str(self.chasm_dir), f"{self.chasm_shots:02d}-{name}"),
                stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL, creationflags=subprocess.CREATE_NO_WINDOW))
        if self.args.window:
            # On the player's desktop only the game's own window is anyone's
            # business here.
            game = self.game_window()
            visible = [game] if game is not None else []
        else:
            visible = [w for w in self.desktop.windows() if w["visible"] and w["rect"][2] - w["rect"][0] >= 200]
        if not visible:
            return
        largest = max(visible, key=lambda w: (w["rect"][2] - w["rect"][0]) * (w["rect"][3] - w["rect"][1]))
        self.shot_index += 1
        if not self.desktop.capture(largest["window"], str(self.run_dir / f"shot-{self.shot_index:02d}-{name}.bmp")):
            self.notes.append(f"no picture of the window '{largest['title']}' for '{name}'")

    def answer_edition_dialog(self) -> bool:
        """Ubisoft Connect asking which edition to start (an account with the
        game and its Deluxe Edition): answered with --edition, on the run's
        desktop, where nobody else can."""
        if self.desktop is None or self.args.window or self.dialog_stuck:
            return False
        connect = {pid for pid, _path in win.processes_named(CONNECT_PROCESSES)}
        asked = [w for w in self.desktop.windows()
                 if w["visible"] and w["class"] == logic.EDITION_DIALOG_CLASS and w["pid"] in connect]
        if not asked:
            return False
        dialog = asked[0]
        if self.dialog_answered_at:
            # Answered once already. The same window also asks other things - the
            # account's password, measured 2026-11-27 - which a run must not
            # answer: a dialog still there ten seconds later ends the waiting.
            if time.time() - self.dialog_answered_at > 10.0:
                self.dialog_stuck = True
                self.shot("connect-dialog")
                self.notes.append("Ubisoft Connect still shows a dialog after the edition was chosen (the picture "
                                  "'connect-dialog' shows it) - it may be asking for the account's password, which only "
                                  "the player can enter")
            return False
        self.dialog_answered_at = time.time()
        width, height = dialog["rect"][2] - dialog["rect"][0], dialog["rect"][3] - dialog["rect"][1]
        for x, y in logic.edition_dialog_clicks(width, height, self.args.edition):
            self.desktop.click(dialog["window"], x, y)
            time.sleep(0.8)
        say(f"Ubisoft Connect asked which edition to start - answered with edition {self.args.edition}")
        return True

    def wait_and_watch(self) -> None:
        started = time.time()
        game_seen_at: Optional[float] = None
        game_gone_at: Optional[float] = None
        window_seen_at: Optional[float] = None
        last_keys = -1.0
        last_window = ""
        next_shot = started + self.args.shot_every
        while True:
            now = time.time()
            if now >= next_shot:
                self.shot(f"t{int(now - started):04d}")
                next_shot = now + self.args.shot_every
            running = [pid for pid, path in self.slot_processes() if os.path.basename(path) in GAME_PROCESSES]
            if running and (game_seen_at is None or game_gone_at is not None):
                # The first start, or the start Ubisoft Connect makes after the
                # game's loader handed over to it: the run's time counts from here.
                game_seen_at, game_gone_at, window_seen_at, last_keys = now, None, None, -1.0
                say(f"The game's process is there after {now - started:.0f} s")
            if game_seen_at is None and now - started > self.args.start_timeout:
                self.notes.append(f"no game process within {self.args.start_timeout:.0f} s")
                return
            if game_seen_at is not None and not running:
                if game_gone_at is None:
                    game_gone_at = now
                    code = win.exit_code(self.process) if self.process is not None else None
                    said = "?" if code is None else f"{code} ({code:#010x})"
                    say(f"The game's process ended {now - game_seen_at:.0f} s after its start - the process the run "
                        f"started answers exit code {said}")
                # Its loader starts Ubisoft Connect when that does not run, and
                # ends; Ubisoft Connect then starts the game again - or does not
                # (measured 2026-11-27: once after 50 s, once not within 120 s,
                # signed in and showing its home page). Once it runs and is
                # signed in, a start of the game goes straight on, so the game
                # is started again when Ubisoft Connect has not done it. The
                # offline loader hands nothing over.
                # Ubisoft Connect's starter shows up a moment after the game has gone.
                handed_over = (self.loader != "offline" and game_gone_at - game_seen_at < 30.0 and
                               (now - game_gone_at < 15.0 or bool(win.processes_named(CONNECT_PROCESSES))))
                if not handed_over or now - started > self.args.start_timeout:
                    self.notes.append(f"the game ended by itself {game_gone_at - game_seen_at:.0f} s after its start" +
                                      (" and did not come back" if handed_over else ""))
                    return
                if self.answer_edition_dialog():
                    self.launched_at = now  # the game now comes from Ubisoft Connect
                if self.dialog_stuck:
                    return
                if now - max(game_gone_at, self.launched_at) >= self.args.relaunch_after:
                    say(f"Ubisoft Connect has not started the game {now - game_gone_at:.0f} s after the handover - starting it again")
                    self.launch()
                time.sleep(0.5)
                continue
            if game_seen_at is not None and now - game_seen_at >= self.args.seconds:
                return
            window = self.game_window() if game_seen_at is not None else None
            if window is not None:
                if window_seen_at is None:
                    window_seen_at = now
                in_front = win.foreground_window() == window["window"] if self.args.window else None
                described = logic.describe_window(window["class"], window["title"], window["rect"], window["style"],
                                                  in_front)
                if described != last_window:
                    last_window = described
                    line = f"{now - game_seen_at:6.1f} s  {described}"
                    say(f"window: {line}")
                    with open(self.run_dir / "window.txt", "a", encoding="utf-8") as handle:
                        handle.write(line + "\n")
                since = now - window_seen_at
                for key, what in logic.due_keys(self.keys, last_keys, since):
                    self.desktop.press(window["window"], key, logic.key_messages, what)
                    say(f"key {key:#04x} {what} posted at {since:.1f} s")
                last_keys = since
            time.sleep(0.25)

    def stop(self) -> None:
        self.shot("end")
        self.stop_chasm()

        def running():
            # The slot's own processes, and Ubisoft Connect when this run
            # started it: it then sits on the run's desktop, where the player
            # cannot reach it.
            # What has exited and is still listed goes too: left behind, it keeps
            # the next start of the game from running.
            keep = self.connect_before or self.args.keep_connect
            return (win.processes_under(str(self.game_dir), include_exited=True) +
                    ([] if keep else win.processes_named(CONNECT_PROCESSES)))

        # Until nothing has been there for three seconds: Ubisoft Connect's
        # starter brings up the rest of it a while after it was started itself.
        deadline = time.time() + 30.0
        quiet_since = time.time()
        while time.time() < deadline and time.time() - quiet_since < 3.0:
            left = running()
            if left:
                quiet_since = time.time()
                for pid, _path in left:
                    win.terminate(pid)
            time.sleep(0.5)
        left = running()
        if left:
            self.notes.append("still running after the stop: " + ", ".join(f"{os.path.basename(p)} ({pid})" for pid, p in left))
        if self.process is not None:
            win.close_handle(self.process)
        if self.desktop is not None:
            self.desktop.close()

    # --- after the run --------------------------------------------------------

    def collect(self) -> int:
        lines: List[str] = []
        for folder in (self.system, self.scripts):
            source = folder / "BlacklistVR.log"
            if source.is_file():
                shutil.copy2(source, self.run_dir / "BlacklistVR.log")
                lines = source.read_text(encoding="utf-8", errors="replace").splitlines()
        if not lines:
            self.notes.append("BlacklistVR.log was not written - the plugin did not load")
        if (self.scripts / "openvr_mock.log").is_file():
            shutil.copy2(self.scripts / "openvr_mock.log", self.run_dir / "openvr_mock.log")
        if (self.system / "xinput_mock.log").is_file():
            shutil.copy2(self.system / "xinput_mock.log", self.run_dir / "xinput_mock.log")
        dumps = self.scripts / "BlacklistVR-dumps"
        # The plugin's eye dumps and the run's window pictures as PNGs, each pair
        # of eyes side by side; the camera probe's memory snapshots as they are
        # (tools/camdiff.py).
        for source in ([dumps] if dumps.is_dir() else []) + [self.run_dir]:
            done = subprocess.run(["powershell", "-NoProfile", "-ExecutionPolicy", "Bypass", "-File", str(CONVERTER),
                                   "-Source", str(source), "-Target", str(self.run_dir), "-Width", str(self.args.shot_width)],
                                  capture_output=True, text=True, timeout=300.0)
            if done.returncode != 0:
                self.notes.append(f"the pictures of {source.name} could not be converted: {(done.stderr or done.stdout)[:300]}")
        for bitmap in self.run_dir.glob("shot-*.bmp"):
            if bitmap.with_suffix(".png").is_file():
                bitmap.unlink()
        if dumps.is_dir():
            # The camera probe's snapshots and the object dumps (tools/objscan.py).
            for snapshot in sorted(dumps.glob("camera-*.bin")) + sorted(dumps.glob("object-*.bin")):
                shutil.copy2(snapshot, self.run_dir / snapshot.name)
        missing = logic.log_marks(lines, self.args.expect)
        if self.args.chasm:
            # What the emulated headset was shown: each eye's picture that eye's own.
            judged = eyes.judge_run(self.run_dir)
            (self.run_dir / "eye-order.txt").write_text(eyes.report(judged), encoding="utf-8")
            if eyes.exchanged(judged):
                missing.append(f"the eyes' own pictures: exchanged in {len(eyes.exchanged(judged))} of {len(judged)} "
                               "captures (eye-order.txt)")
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
        if self.game_dir.is_dir() and self.slot_processes():
            raise SystemExit("a game of this slot is still running - end it or take another --slot")
        if win.processes_named(GAME_PROCESSES):
            raise SystemExit("a game is running (the player's, or another slot's) - they share the player's Documents")
        left = [(pid, path) for pid, path in win.processes(include_exited=True)
                if os.path.basename(path) in GAME_PROCESSES]
        for pid, path in left:
            # Measured 2026-11-27: with such a rest listed, a new game ends at
            # once with exit code 1.
            say(f"what is left of an exited game is still listed ({path}, {pid}) - ending it")
            win.terminate(pid)
        self.settle_held()
        self.run_dir.mkdir(parents=True, exist_ok=True)
        self.mirror()
        self.deploy()
        self.hold_documents()
        try:
            self.start()
            self.wait_and_watch()
        finally:
            self.stop()
            self.restore_documents()
        return self.collect()


def parse() -> argparse.Namespace:
    p = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    p.add_argument("--name", default="run")
    # A run ended from outside leaves the player's files as the game wrote
    # them, and a copy of what they were (tools/blvr_held.py).
    after = p.add_mutually_exclusive_group()
    after.add_argument("--put-back", action="store_true",
                       help="after an interrupted run: make the player's settings and saves what they were before it")
    after.add_argument("--keep-as-is", action="store_true",
                       help="after an interrupted run: leave the player's settings and saves as they are now")
    p.add_argument("--slot", type=int, default=1)
    p.add_argument("--exe", choices=sorted(logic.EXECUTABLES), default="dx11")
    # How long the game runs once its process is there, and how long to wait for it.
    p.add_argument("--seconds", type=float, default=60.0)
    p.add_argument("--start-timeout", type=float, default=240.0)
    p.add_argument("--arg", action="append", default=[], metavar="ARGUMENT", help="another argument for the game")
    p.add_argument("--relaunch-after", type=float, default=60.0,
                   help="seconds after the game handed over to Ubisoft Connect until the run starts the game itself again")
    p.add_argument("--edition", type=int, choices=(1, 2), default=1,
                   help="the answer to Ubisoft Connect's question which edition to start: 1 the game, 2 its Deluxe Edition")
    p.add_argument("--keep-connect", action="store_true",
                   help="leave a Ubisoft Connect this run started running on the run's desktop, for the next run "
                        "(tools/blvr-run-win.py --end-connect ends it)")
    p.add_argument("--end-connect", action="store_true", help="end Ubisoft Connect and leave")
    p.add_argument("--build", default="", help="the build folder (default: build-msvc)")
    p.add_argument("--plugin", default="", help="the BlacklistVR.asi under test (default: the build folder's)")
    p.add_argument("--file", action="append", default=[], metavar="FILE",
                   help="another file for the scripts folder, or a folder with all that is in it")
    p.add_argument("--without", action="append", default=[], metavar="NAME",
                   help="a file of the player's scripts folder the mirror does not get (* and ? allowed): "
                        "another plugin to run without, or beside another build of")
    p.add_argument("--ini", action="append", default=[], metavar="Section.Key=Value")
    p.add_argument("--game-ini", action="append", default=[], metavar="Section.Key=Value",
                   help="a value for the mirror's Blacklist.ini")
    p.add_argument("--plugin-ini", action="append", default=[], metavar="FILE:Section.Key=Value",
                   help="a value for another plugin's settings in the mirror (SplinterCellBlacklist.FusionMod.ini:MAIN.FullscreenAtStartup=0)")
    p.add_argument("--video", action="append", default=[], metavar="Key=Value",
                   help="a value for videoSettings.ini during the run (put back afterwards)")
    p.add_argument("--env", action="append", default=[], metavar="KEY=VALUE")
    p.add_argument("--expect", action="append", default=[], metavar="TEXT", help="a text the log must contain")
    p.add_argument("--key", action="append", default=[], metavar="SECONDS=KEY[:HELD]",
                   help="a key posted to the game's window, the clock starting when the window is there; "
                        "with :HELD it stays down for that many seconds")
    # With the plugin's VR on, against the stand-in runtime (tools/mock-openvr):
    # no SteamVR, no headset. Without --vr the plugin's VR is off.
    p.add_argument("--vr", action="store_true")
    p.add_argument("--chasm", default="", metavar="FOLDER",
                   help="instead of --vr: the Chasms VR Framework's runtime on its emulated headset, from this folder "
                        "(the framework's target\\release)")
    p.add_argument("--chasm-script", default="", metavar="FILE",
                   help="with --chasm: the emulated headset's script (head and hands over time; the framework's docs/XRSIM.md)")
    p.add_argument("--chasm-lead", type=float, default=6.0, help="with --chasm: seconds the runtime gets before the game starts")
    p.add_argument("--chasm-headset", action="store_true",
                   help="with --chasm: the runtime on the PC's OpenXR runtime and the real headset, not the emulated one")
    p.add_argument("--steamvr", action="store_true", help="with --vr: the real SteamVR, not the stand-in")
    p.add_argument("--headset", choices=("beyond", "dreamair"), default="beyond")
    p.add_argument("--hz", default="", help="the stand-in's display rate over the headset's own")
    p.add_argument("--ipd", default="", help="the stand-in's eye distance in millimetres")
    p.add_argument("--poses", default="", metavar="FILE", help="the stand-in's head over time (tools/mock-openvr/MockRuntime.h)")
    p.add_argument("--pad", default="", metavar="FILE",
                   help="a gamepad played from a script, in XInput's place (tools/mock-xinput/PadScript.h)")
    p.add_argument("--shot-every", type=float, default=15.0)
    p.add_argument("--shot-width", type=int, default=1280)
    p.add_argument("--window", action="store_true", help="on the player's desktop instead of the run's own")
    p.add_argument("--sound", action="store_true", help="leave the game's sound on")
    p.add_argument("--keep-boxes", action="store_true", help="leave the loader's PANIC message on the desktop")
    p.add_argument("--loader", choices=logic.LOADER_MODES, default="offline",
                   help="the mirror's link to Ubisoft Connect: offline (5th-echelon's loader with a CD key in the mirror's "
                        "uplay.toml - no Ubisoft Connect), ubisoft (Ubisoft's own loader), player (as the player's game has it)")
    args = p.parse_args()
    if args.steamvr:
        args.vr = True
    if args.chasm and args.vr:
        p.error("--chasm is a runtime of its own: not with --vr or --steamvr")
    if args.chasm_headset and not args.chasm:
        p.error("--chasm-headset goes with --chasm FOLDER")
    return args


if __name__ == "__main__":
    if os.name != "nt":
        raise SystemExit("Windows only - on Linux: tools/blvr-run.py")
    arguments = parse()
    if arguments.end_connect:
        for _attempt in range(10):
            found = win.processes_named(CONNECT_PROCESSES)
            if not found:
                break
            for pid, _path in found:
                win.terminate(pid)
            time.sleep(1.0)
        raise SystemExit(0)
    raise SystemExit(Run(arguments).main())
