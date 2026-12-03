"""The pure part of BlacklistVR's harness (tools/blvr-run.py); tools/test_blvr_harness.py.

A harness run does not use the player's game. It runs from a slot under
~/.local/share/blvr-harness:
  - a mirror of the game folder: links to what the game only reads (the 20 GB of
    data), copies of the small files beside the executables, and a scripts folder
    of its own that takes the plugin under test;
  - a Proton prefix of its own, copied once from the player's (with its Ubisoft
    Connect installation and login), with Wine's audio switched off so that a run
    is silent.
The game runs inside gamescope's headless backend: nothing on the desktop, no
keyboard or mouse taken.
"""

from __future__ import annotations

import fnmatch
import json
import os
import re
from typing import Dict, Iterable, List, Optional, Sequence, Tuple

INSTANCES_FOLDER = "blvr-harness"
APP_ID = "235600"
SYSTEM = "src/SYSTEM"

# Files of src/SYSTEM past this size are linked, not copied (the .umd archives).
COPY_LIMIT = 64 * 1024 * 1024

# What a game or a plugin writes beside the executables: never taken over.
_WRITTEN = ("*.log", "*.log.prev", "*.dmp", "*.mdmp")

EXECUTABLES = {
    "dx11": f"{SYSTEM}/Blacklist_DX11_game.exe",
    "dx9": f"{SYSTEM}/Blacklist_game.exe",
    "launcher": "Blacklist_Launcher.exe",
}
# The game's video settings in a prefix, relative to its user folder, and the
# section its values live in.
VIDEO_SETTINGS = "Documents/Ubisoft/Blacklist/videoSettings.ini"
VIDEO_SECTION = "WinDrv.WindowsClient"

# Steam starts the launcher with this (appinfo of app 235600, read 2026-11-27).
LAUNCHER_ARGUMENTS = ["-uplay_steam_mode"]


def _matches(name: str, patterns: Sequence[str]) -> bool:
    return any(fnmatch.fnmatchcase(name.lower(), pattern) for pattern in patterns)


def mirror_plan(root: Iterable[Tuple[str, bool, int]], system: Iterable[Tuple[str, bool, int]]) -> Dict[str, str]:
    """Relative path -> what the mirror holds there, from the entries of the game
    folder and of its src/SYSTEM ((name, is a folder, size in bytes)):
      'link'  a link to the player's file or folder (only read)
      'copy'  a copy of the file
      'dir'   a folder of the mirror's own
      'skip'  nothing (what a game writes)
    src and src/SYSTEM are the mirror's own folders, and so is scripts: the plugin
    under test goes there. The player's other plugins are copied into it by the
    runner."""
    plan: Dict[str, str] = {}
    for name, is_folder, _size in root:
        if is_folder:
            plan[name] = "dir" if name.lower() == "src" else "link"
        else:
            plan[name] = "skip" if _matches(name, _WRITTEN) else "copy" if _size <= COPY_LIMIT else "link"
    plan[SYSTEM] = "dir"
    for name, is_folder, size in system:
        path = f"{SYSTEM}/{name}"
        if is_folder:
            plan[path] = "dir" if name.lower() == "scripts" else "link"
        elif _matches(name, _WRITTEN):
            plan[path] = "skip"
        else:
            plan[path] = "copy" if size <= COPY_LIMIT else "link"
    return plan


def disable_audio(registry: str) -> str:
    """Wine's user.reg with the audio driver set to none
    ([Software\\\\Wine\\\\Drivers] "Audio"=""), so a run makes no sound. The text
    comes back unchanged when it already says so."""
    header = re.compile(r"^\[Software\\\\Wine\\\\Drivers\][^\n]*$", re.MULTILINE)
    match = header.search(registry)
    if match is None:
        tail = "" if registry.endswith("\n") or not registry else "\n"
        return registry + tail + '\n[Software\\\\Wine\\\\Drivers]\n"Audio"=""\n'
    end = registry.find("\n[", match.end())
    section = registry[match.end():end if end != -1 else len(registry)]
    value = re.compile(r'^"Audio"=.*$', re.MULTILINE)
    if value.search(section):
        updated = value.sub('"Audio"=""', section, count=1)
    else:
        updated = '\n"Audio"=""' + section
    return registry[:match.end()] + updated + (registry[end:] if end != -1 else "")


def launch_command(runtime_entry: str, proton: str, executable: str, arguments: Sequence[str],
                   width: int, height: int, headless: bool) -> List[str]:
    """The game through the Steam Linux Runtime and Proton, past Steam's launch
    options; inside gamescope's headless backend when asked."""
    command = [runtime_entry, "--verb=waitforexitandrun", "--", proton, "waitforexitandrun", executable]
    command += list(arguments)
    if headless:
        command = ["gamescope", "--backend", "headless", "-W", str(width), "-H", str(height),
                   "-w", str(width), "-h", str(height), "-r", "120", "--"] + command
    return command


def launch_environment(base: Dict[str, str], prefix: str, steam: str, extra: Sequence[str]) -> Dict[str, str]:
    """The run's environment: the caller's, Proton's variables for the slot's
    prefix, the Ultimate ASI Loader's version.dll taken native (as the player's
    Steam launch options take it), and KEY=VALUE pairs on top."""
    env = dict(base)
    env.pop("PROTON_LOG", None)
    env.update({
        "STEAM_COMPAT_DATA_PATH": prefix,
        "STEAM_COMPAT_CLIENT_INSTALL_PATH": steam,
        "SteamAppId": APP_ID,
        "SteamGameId": APP_ID,
        "WINEDLLOVERRIDES": "version=n,b",
    })
    for pair in extra:
        key, separator, value = pair.partition("=")
        if not separator or not key:
            raise ValueError(f"not KEY=VALUE: {pair!r}")
        env[key] = value
    return env


def taken_scripts(names: Iterable[str], without: Sequence[str]) -> List[str]:
    """Which files of the player's scripts folder a run's mirror gets: all but
    BlacklistVR's own (the build's come in their place) and those the run leaves
    out (--without: another plugin, to run without it or beside another build
    of it). Names compare without case; a pattern may have * and ?."""
    own = ("blacklistvr", "openvr_")
    patterns = [pattern.lower() for pattern in without]
    return [name for name in names
            if not name.lower().startswith(own) and not any(fnmatch.fnmatchcase(name.lower(), p) for p in patterns)]


def plugin_ini(pairs: Sequence[str]) -> str:
    """BlacklistVR.ini from 'Section.Key=Value' pairs, sections in first-seen order."""
    sections: Dict[str, List[str]] = {}
    for pair in pairs:
        name, separator, value = pair.partition("=")
        section, dot, key = name.partition(".")
        if not separator or not dot or not section or not key:
            raise ValueError(f"not Section.Key=Value: {pair!r}")
        sections.setdefault(section, []).append(f"{key}={value}")
    return "".join(f"[{section}]\n" + "\n".join(lines) + "\n\n" for section, lines in sections.items())


def set_ini_value(text: str, section: str, key: str, value: str) -> str:
    """An INI text with [section] key set to value: the key's first line in the
    section replaced, or the key added at the section's end, or the section added
    at the file's end. Names compare without case; the line endings of the text
    are kept (the game's files use CRLF)."""
    newline = "\r\n" if "\r\n" in text else "\n"
    lines = text.split(newline)
    inside = False
    last_in_section = -1
    for index, line in enumerate(lines):
        stripped = line.strip()
        if stripped.startswith("[") and stripped.endswith("]"):
            if inside:
                break
            inside = stripped[1:-1].strip().lower() == section.lower()
            if inside:
                last_in_section = index
            continue
        if not inside:
            continue
        if stripped:
            last_in_section = index
        name, separator, _old = line.partition("=")
        if separator and name.strip().lower() == key.lower():
            lines[index] = f"{name.strip()}={value}"
            return newline.join(lines)
    if last_in_section != -1:
        lines.insert(last_in_section + 1, f"{key}={value}")
        return newline.join(lines)
    if lines and lines[-1] == "":
        lines.pop()
    lines += ([""] if lines else []) + [f"[{section}]", f"{key}={value}", ""]
    return newline.join(lines)


def video_settings(text: str, pairs: Sequence[str]) -> str:
    """The game's videoSettings.ini with 'Key=Value' pairs set in its section of
    settings - or, for 'Section.Key=Value' with the name of one of the file's
    sections, in that one ([ConfigSentinel] holds the display the settings were
    made for; the game drops the settings when it finds another)."""
    sections = {line.strip()[1:-1].strip().lower() for line in text.splitlines()
                if line.strip().startswith("[") and line.strip().endswith("]")}
    for pair in pairs:
        key, separator, value = pair.partition("=")
        if not separator or not key:
            raise ValueError(f"not Key=Value: {pair!r}")
        section = VIDEO_SECTION
        # The longest section name the key begins with, if any.
        for name in sorted(sections, key=len, reverse=True):
            if key.lower().startswith(name + ".") and len(key) > len(name) + 1:
                section, key = key[:len(name)], key[len(name) + 1:]
                break
        text = set_ini_value(text, section, key, value)
    return text


def split_setting(pair: str) -> Tuple[str, str, str]:
    """'Section.Key=Value' -> (section, key, value). The section may contain dots
    (the game's [D3DDrv.D3DRenderDevice]): the key is what follows the last dot
    before the '='."""
    name, separator, value = pair.partition("=")
    section, dot, key = name.rpartition(".")
    if not separator or not dot or not section or not key:
        raise ValueError(f"not Section.Key=Value: {pair!r}")
    return section, key, value


def newest_screenshot(files: Iterable[Tuple[str, float]], since: float) -> Optional[str]:
    """The newest of gamescope's screenshots written at or after `since`."""
    fresh = [(mtime, path) for path, mtime in files if mtime >= since]
    return max(fresh)[1] if fresh else None


def windows_mirror_steps(plan: Dict[str, str], folders: Iterable[str]) -> List[Tuple[str, str]]:
    """A mirror plan as the steps that build it on Windows, in order: the mirror's
    own folders first (parents before children), then for each other path
    'junction' (a linked folder), 'hardlink' (a linked file) or 'copy'. `folders`
    names the plan's paths that are folders. Neither link needs a privilege; a
    hard link asks for the mirror on the game's volume."""
    is_folder = set(folders)
    steps = [("mkdir", path) for path in sorted(p for p, what in plan.items() if what == "dir")]
    for path in sorted(p for p, what in plan.items() if what in ("link", "copy")):
        if plan[path] == "copy":
            steps.append(("copy", path))
        else:
            steps.append(("junction" if path in is_folder else "hardlink", path))
    return steps


# The game's link to Ubisoft Connect, and the name a replacement keeps the
# original under (5th-echelon's installer: uplay_r1_loader.orig.dll).
LOADER = "uplay_r1_loader.dll"
LOADER_ORIGINAL = "uplay_r1_loader.orig.dll"


def loader_source(system_files: Iterable[str], keep_players: bool) -> str:
    """Which file of the player's src/SYSTEM becomes the mirror's loader: Ubisoft's
    own when the player's game has another in its place and kept the original
    beside it, the player's otherwise or when asked for. A replacement loader
    can stop a run by itself - 5th-echelon's ends the game when its own server
    is not reached and its message is answered (measured 2026-11-27) - and is
    not what is under test. Names compare without case."""
    names = {name.lower(): name for name in system_files}
    if not keep_players and LOADER_ORIGINAL in names:
        return names[LOADER_ORIGINAL]
    return names.get(LOADER, LOADER)


# 5th-echelon's loader (github.com/unixoide/5th-echelon, hooks-config) hands
# the game's start on to Ubisoft Connect only while its uplay.toml names no CD
# key under [User]; it then uses this placeholder itself. With a key in the
# file it answers the start itself, and the game needs no Ubisoft Connect, no
# sign-in and no password (read in its source at b9cb74f, where line 527 is
# the "Passing startup to original dll" the player's trace shows).
LOADER_CONFIG = "uplay.toml"
CD_KEY_PLACEHOLDER = "ABCD-EFGH-IJKL-MNOP"

LOADER_MODES = ("offline", "ubisoft", "player")


def loader_mode(system_files: Iterable[str], asked: str) -> str:
    """The loader a mirror gets: what was asked for where the player's game can
    give it, the player's own otherwise.
      'offline'  the player's 5th-echelon loader with a CD key in the mirror's
                 uplay.toml: no Ubisoft Connect (needs its uplay.toml)
      'ubisoft'  Ubisoft's own loader, kept beside a replacement (needs the
                 .orig file)
      'player'   whatever the player's game has, as it is"""
    if asked not in LOADER_MODES:
        raise ValueError(f"not a loader mode: {asked!r}")
    names = {name.lower() for name in system_files}
    if asked == "offline" and LOADER_CONFIG not in names:
        return "player"
    if asked == "ubisoft" and LOADER_ORIGINAL not in names:
        return "player"
    return asked


def with_cd_key(config: str) -> str:
    """5th-echelon's uplay.toml with a CD key under [User]: the placeholder
    where the file names none, the file as it is where it names one."""
    inside = False
    for line in config.replace("\r\n", "\n").split("\n"):
        stripped = line.strip()
        if stripped.startswith("[") and stripped.endswith("]"):
            inside = stripped[1:-1].strip().lower() == "user"
            continue
        name, separator, value = stripped.partition("=")
        if inside and separator and name.strip().lower() == "cdkeys" and '"' in value:
            return config
    return set_ini_value(config, "User", "CdKeys", f'["{CD_KEY_PLACEHOLDER}"]')


def describe_window(window_class: str, title: str, rect: Sequence[int], style: int, in_front: Optional[bool]) -> str:
    """One line about the game's window for window.txt. in_front: whether it
    is the window that gets the keyboard - on the player's desktop only; None
    on the run's own desktop, where nothing is typed."""
    line = (f"{window_class} '{title}' {rect[2] - rect[0]}x{rect[3] - rect[1]} at ({rect[0]}, {rect[1]}) "
            f"style {style:08X}")
    if in_front is None:
        return line
    return line + (", in front (it gets the keyboard)" if in_front
                   else ", NOT in front (another program gets the keyboard)")


def changed_files(before: Dict[str, bytes], after: Dict[str, bytes]) -> Tuple[List[str], List[str], List[str]]:
    """What a run did to a folder of the player's: (changed, added, removed)
    relative paths, each list sorted, from the files' contents before and after."""
    changed = sorted(path for path in before if path in after and before[path] != after[path])
    added = sorted(path for path in after if path not in before)
    removed = sorted(path for path in before if path not in after)
    return changed, added, removed


_NAMED_KEYS = {"enter": 0x0D, "return": 0x0D, "escape": 0x1B, "esc": 0x1B, "space": 0x20, "tab": 0x09,
               "backspace": 0x08, "left": 0x25, "up": 0x26, "right": 0x27, "down": 0x28, "shift": 0x10,
               "ctrl": 0x11, "alt": 0x12, "home": 0x24, "end": 0x23, "lmb": 0x01, "rmb": 0x02}


def virtual_key(name: str) -> int:
    """A key's Windows virtual-key code from its name: a letter, a digit, F1 to
    F12, a name like Enter or Left, or a code like 0x91."""
    text = name.strip().lower()
    if text in _NAMED_KEYS:
        return _NAMED_KEYS[text]
    if len(text) == 1 and (text.isdigit() or "a" <= text <= "z"):
        return ord(text.upper())
    if text.startswith("f") and text[1:].isdigit() and 1 <= int(text[1:]) <= 12:
        return 0x70 + int(text[1:]) - 1
    if text.startswith("0x"):
        try:
            code = int(text, 16)
        except ValueError:
            code = -1
        if 0 < code <= 0xFF:
            return code
    raise ValueError(f"not a key: {name!r}")


def key_script(pairs: Sequence[str]) -> List[Tuple[float, int, str]]:
    """'SECONDS=KEY' and 'SECONDS=KEY:HELD' pairs as (seconds, virtual-key code,
    what) by time, what being "tap" (down and up at once), or "down" and, HELD
    seconds later, "up"; entries of the same second keep their order. The clock
    starts when the game's window is there."""
    script: List[Tuple[float, int, str]] = []
    for pair in pairs:
        when, separator, name = pair.partition("=")
        name, holds, held = name.partition(":")
        try:
            seconds = float(when)
            hold = float(held) if holds else 0.0
        except ValueError:
            seconds, hold = -1.0, 0.0
        if not separator or seconds < 0.0 or (holds and hold <= 0.0):
            raise ValueError(f"not SECONDS=KEY or SECONDS=KEY:HELD: {pair!r}")
        key = virtual_key(name)
        if holds:
            script.extend([(seconds, key, "down"), (seconds + hold, key, "up")])
        else:
            script.append((seconds, key, "tap"))
    return sorted(script, key=lambda entry: entry[0])


def due_keys(script: Sequence[Tuple[float, int, str]], last: float, now: float) -> List[Tuple[int, str]]:
    """The (key, what) entries of a script whose time lies after `last` and at or
    before `now`."""
    return [(key, what) for seconds, key, what in script if last < seconds <= now]


# The mouse's buttons among the keys: their messages going down and up, and
# the flag wParam carries while the button is down.
_MOUSE_BUTTONS = {0x01: (0x0201, 0x0202, 0x0001), 0x02: (0x0204, 0x0205, 0x0002)}


def key_messages(key: int, what: str, scan_code: int) -> List[Tuple[int, int, int]]:
    """The window messages of one script entry as (message, wParam, lParam):
    WM_KEYDOWN / WM_KEYUP for a key, the button's own messages for a mouse
    button (at the window's corner); "tap" is both halves, "down" and "up" one."""
    halves = [released for released, wanted in ((False, ("tap", "down")), (True, ("tap", "up"))) if what in wanted]
    if key in _MOUSE_BUTTONS:
        down, up, flag = _MOUSE_BUTTONS[key]
        return [(up, 0, 0) if released else (down, flag, 0) for released in halves]
    return [(0x0101 if released else 0x0100, key, key_message_parameter(scan_code, released)) for released in halves]


def key_message_parameter(scan_code: int, released: bool) -> int:
    """The lParam of WM_KEYDOWN / WM_KEYUP for one press: repeat count 1, the scan
    code, and for a release the "was down" and "is going up" bits."""
    return 1 | ((scan_code & 0xFF) << 16) | (0xC0000000 if released else 0)


# Ubisoft Connect's "Starting game" dialog (window class uplay_start): it asks
# which edition to run when the account has more than one, and waits. Measured
# 2026-11-27 on a 714x454 dialog: the editions' radio buttons at x 117, y 237
# and 270; "Continue" at (615, 404).
EDITION_DIALOG_CLASS = "uplay_start"
_DIALOG_SIZE = (714.0, 454.0)
_DIALOG_EDITIONS = ((117.0, 237.0), (117.0, 270.0))
_DIALOG_CONTINUE = (615.0, 404.0)


def edition_dialog_clicks(width: int, height: int, edition: int) -> List[Tuple[int, int]]:
    """Where to click in the dialog, in its own pixels, to choose an edition
    (1 or 2) and go on: the choice, then "Continue". The points scale with the
    dialog's size."""
    if edition not in (1, 2):
        raise ValueError(f"not an edition: {edition!r}")
    if width <= 0 or height <= 0:
        raise ValueError(f"not a dialog's size: {width}x{height}")

    def scaled(point: Tuple[float, float]) -> Tuple[int, int]:
        return round(point[0] * width / _DIALOG_SIZE[0]), round(point[1] * height / _DIALOG_SIZE[1])

    return [scaled(_DIALOG_EDITIONS[edition - 1]), scaled(_DIALOG_CONTINUE)]


def log_marks(lines: Iterable[str], wanted: Sequence[str]) -> List[str]:
    """Which of the wanted texts no log line contains."""
    text = list(lines)
    return [mark for mark in wanted if not any(mark in line for line in text)]


# --- The Chasms VR Framework's runtime beside the game (--chasm) ---------------
#
# Its runtime (rustvr-play.exe) on its emulated headset (rustvr-xrsim.exe, the
# framework's docs/XRSIM.md): no hardware, no SteamVR. The plugin connects to it
# through blvr_chasm.dll ([VR] Runtime=Chasm).

CHASM_LINK_LIBRARY = "chasm/target/i686-pc-windows-msvc/release/blvr_chasm.dll"
_CHASM_PROGRAMS = ("rustvr-xrsim.exe", "rustvr-play.exe", "rustvr_xrsim.dll")


def chasm_link(slot: int) -> str:
    """The shared memory's name for a slot's run: its own, so that a run does not
    meet the player's runtime or another slot's."""
    return f"Local\\RustVR_blvr_slot{slot}"


def chasm_runtime_settings(sound: bool) -> str:
    """The runtime's settings.toml for a run: no view of its own on a desktop,
    and silent unless the run leaves the sound on."""
    return "[spectator]\nenabled = false\n" + ("" if sound else "\n[sound]\nenabled = false\n")


def chasm_command(release: str, folder: str, script: str, headset: bool = False) -> Tuple[str, List[str]]:
    """The emulated headset with the runtime on it: the program and its
    arguments. Without a script the head holds still and the session never ends
    by itself. `headset`: the runtime alone, on the PC's own OpenXR runtime and
    the real headset - no folder, no script."""
    if headset:
        return (os.path.join(release, "rustvr-play.exe"), ["--no-range"])
    arguments = ["run", "--dir", f'"{folder}"'] + (["--script", f'"{script}"'] if script else [])
    return (os.path.join(release, "rustvr-xrsim.exe"),
            arguments + ["--", '"' + os.path.join(release, "rustvr-play.exe") + '"', "--no-range"])


def chasm_capture_command(release: str, folder: str, name: str) -> List[str]:
    """Asks the emulated headset for a picture of both eyes as it shows them now."""
    return [os.path.join(release, "rustvr-xrsim.exe"), "capture", name, "--dir", folder]


def chasm_quit_command(release: str, folder: str) -> List[str]:
    """Ends the emulated headset's session, as a player closing it would."""
    return [os.path.join(release, "rustvr-xrsim.exe"), "ctl", "quit = true", "--dir", folder]


def chasm_environment(base: Dict[str, str], link: str, data: str, layers_off: Sequence[str]) -> Dict[str, str]:
    """The runtime's environment: the run's shared memory, its own folder for
    settings and logs instead of the player's, and the PC's OpenXR API layers
    switched off for this process (chasm_layer_switches)."""
    env = dict(base)
    env["RUSTVR_LINK"] = link
    if data:
        env["RUSTVR_DIR"] = data
    else:
        env.pop("RUSTVR_DIR", None)  # the player's own (%LOCALAPPDATA%\\RustVR): on the real headset
    for switch in layers_off:
        env[switch] = "1"
    return env


def chasm_layer_switches(manifests: Iterable[str]) -> List[str]:
    """The environment variables that switch the PC's implicit OpenXR API layers
    off, from the layers' manifests (JSON texts). The OpenXR loader puts every
    such layer into every OpenXR program, the runtime on its emulated headset
    too, and a layer made for real headsets can bring it down: measured
    2026-12-02, the OpenXR Toolkit's layer ends rustvr-play with an access
    violation at address 0 in its first frame there, and not with its switch
    set. A manifest that is not one, or names no switch, gives nothing."""
    switches: List[str] = []
    for text in manifests:
        try:
            layer = json.loads(text).get("api_layer")
        except (ValueError, AttributeError):
            continue
        switch = layer.get("disable_environment") if isinstance(layer, dict) else None
        if isinstance(switch, str) and switch:
            switches.append(switch)
    return switches


def chasm_plugin_ini() -> List[str]:
    return ["VR.Runtime=Chasm"]


def chasm_missing(release_files: Iterable[str], headset: bool = False) -> List[str]:
    """Which of the framework's programs a release folder lacks; on the real
    headset only the runtime is needed."""
    there = set(release_files)
    return [name for name in (("rustvr-play.exe",) if headset else _CHASM_PROGRAMS) if name not in there]


# --- The same under Proton (tools/blvr-run.py --chasm) -------------------------
#
# The framework's programs are Windows programs: they run in the slot's prefix
# beside the game, started by one batch file, so that they share the game's Wine
# server (the shared memory and the shared textures need it). MEASURED
# 2026-12-03: started with XR_RUNTIME_JSON alone the runtime finds no headset
# ("the loader was unable to find or load a runtime") - the OpenXR loader does
# not read that variable in a process of high integrity, and every process under
# Wine is one. With the emulated headset as the prefix's active runtime in the
# registry it runs (120 frames a second, a capture written). The batch sets that
# value itself, after Proton's own start has written its own.

_OPENXR_KEY = "HKLM\\SOFTWARE\\Khronos\\OpenXR\\1"


def wine_path(path: str) -> str:
    """An absolute Linux path as a program under Wine names it (drive Z:)."""
    if not path.startswith("/"):
        raise ValueError(f"not an absolute path: {path!r}")
    return "Z:" + path.rstrip("/").replace("/", "\\")


def _batch_word(text: str) -> str:
    if '"' in text or "\n" in text or "\r" in text:
        raise ValueError(f"cannot stand in a batch file: {text!r}")
    return f'"{text}"'


def chasm_batch(release: str, folder: str, script: str, lead: float, game_folder: str, executable: str,
                arguments: Sequence[str]) -> str:
    """The batch file of a --chasm run under Proton, all paths as Wine names
    them: the emulated headset made the prefix's OpenXR runtime, the runtime
    started on it in the background, `lead` seconds for it to be there (a
    second at least - the plugin does not start it and runs flat without it),
    then the game from its folder."""
    simulator = [_batch_word(release + "\\rustvr-xrsim.exe"), "run", "--dir", _batch_word(folder)]
    if script:
        simulator += ["--script", _batch_word(script)]
    simulator += ["--", _batch_word(release + "\\rustvr-play.exe"), "--no-range"]
    game = [_batch_word(executable)] + [a if a and " " not in a and '"' not in a else _batch_word(a) for a in arguments]
    lines = [
        "@echo off",
        f"reg add {_batch_word(_OPENXR_KEY)} /v ActiveRuntime /t REG_SZ /d {_batch_word(release + chr(92) + 'rustvr_xrsim.json')} /f",
        'start "" /b ' + " ".join(simulator),
        f"ping -n {max(int(round(lead)), 1) + 1} 127.0.0.1 >nul",
        f"cd /d {_batch_word(game_folder)}",
        " ".join(game),
    ]
    return "\r\n".join(lines) + "\r\n"


def chasm_capture_control(name: str) -> str:
    """The emulated headset's control file for a picture of both eyes now (what
    `rustvr-xrsim capture` writes; READ in the framework's crates/xrsim/src/main.rs)."""
    if '"' in name or "\n" in name:
        raise ValueError(f"not a capture's name: {name!r}")
    return f'capture = "{name}"\n'


def chasm_quit_control() -> str:
    """The control file that ends the emulated headset's session (`rustvr-xrsim ctl "quit = true"`)."""
    return "quit = true\n"


def chasm_link_library(root: str, release: str, given: str, files: Iterable[str]) -> str:
    """Which blvr_chasm.dll a run takes: the one named, else the repository's
    own build, else one beside the framework's programs (a build brought over
    from Windows); "" when there is none. `files`: the paths that exist."""
    if given:
        return given
    there = set(files)
    for candidate in (f"{root}/{CHASM_LINK_LIBRARY}", f"{release}/blvr_chasm.dll"):
        if candidate in there:
            return candidate
    return ""
