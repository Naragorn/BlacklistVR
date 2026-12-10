#!/usr/bin/env python3
"""Packs a release: the archive a player unpacks, and the source that goes with it.

Reads the version from the project() line of CMakeLists.txt, takes the plugin and
its map from the build directory (the clang-cl build by default) and writes into
dist/:

  BlacklistVR-<version><tag>.zip          unpacked into the game's folder:
      src/SYSTEM/scripts/BlacklistVR.asi
      src/SYSTEM/scripts/BlacklistVR.ini           (assets/BlacklistVR.ini, the player's defaults)
      src/SYSTEM/scripts/BlacklistVR-README.md     (README.md)
      src/SYSTEM/scripts/BlacklistVR-LICENSE.txt   (the GPL-3.0, which travels with every copy)
      src/SYSTEM/scripts/openvr_api.dll            (Valve's 32-bit OpenVR client, third_party/openvr)
      src/SYSTEM/scripts/openvr_api-LICENSE.txt    (its BSD-3-Clause, which binary copies carry)
  BlacklistVR-<version><tag>-source.zip   what the plugin is built from, at the commit packed
      (SOURCE_PATHS below): the GPL asks for it wherever the plugin is handed on, so it goes
      out beside the archive while the repository is private. Left out with --without-source.
  BlacklistVR-<version><tag>.map          the linker map, to read a BlacklistVR.asi+offset of a
      report back to a function
  BlacklistVR-<version><tag>.sha256       the archives' SHA-256

Never in the archive: blvr_chasm.dll (the framework's runtime is unfinished), the
harness's stand-ins (openvr_mock.dll, the mock xinput1_3.dll).

Refused, each with its reason:
  - a plugin older than a source file it is built from: build first;
  - tracked files changed since the commit (the source archive is the commit's, so the
    plugin has to be built from the same): commit first, or --allow-dirty for a trial;
  - a plugin or an openvr_api.dll that is not a 32-bit Windows DLL, or an openvr_api.dll
    other than the pinned one;
  - a settings file that is not the seated mod's (SEATED_DEFAULTS) or carries [Debug];
  - a source archive in which the committer's mail address stands.

  python3 tools/blvr_release.py                 # dist/BlacklistVR-0.1.0.zip
  python3 tools/blvr_release.py --tag=-beta1   # dist/BlacklistVR-0.1.0-beta1.zip
"""
import argparse
import hashlib
import io
import re
import shutil
import subprocess
import sys
import zipfile
from pathlib import Path

OPENVR_SHA256 = "ab696e4f218a95b3e396bc310f9fe6485df48c99c0969762083212b1e1f025a6"
SCRIPTS = "src/SYSTEM/scripts"

# What a release plays as with nothing changed: seated, SteamVR, both eyes every
# frame, the HUD and the menus on screens in the room, the game's third person -
# and no key that switches to the unfinished first person.
SEATED_DEFAULTS = (("Enabled", "1"), ("Runtime", "OpenVR"), ("StereoMode", "Stereo"), ("Hud", "1"),
                   ("HudInRoom", "1"), ("MenuScreen", "1"), ("FirstPerson", "0"),
                   ("FirstPersonKey", "None"))

# What the plugin and its tests are built from (CMakeLists.txt, tests/CMakeLists.txt).
# Not the working notes (docs/, AGENTS.md), the harness or the framework's link.
SOURCE_PATHS = (".gitignore", "CMakeLists.txt", "LICENSE", "README.md", "assets", "cmake", "src", "tests",
                "third_party", "tools/mock-openvr", "tools/mock-xinput", "tools/site-check.cpp")

# What a change to makes the plugin another one.
BUILT_FROM = ("src", "assets/settings")


def version_of(cmake_lists: str) -> str:
    for line in cmake_lists.splitlines():
        m = re.match(r"^\s*project\(BlacklistVR\s+VERSION\s+([0-9]+\.[0-9]+\.[0-9]+)", line)
        if m:
            return m.group(1)
    raise SystemExit("CMakeLists.txt has no project(BlacklistVR VERSION x.y.z) line to read the version from")


def pe_machine(data: bytes):
    """The machine of a Windows executable's header (0x14C: 32-bit x86), None for none."""
    if len(data) < 0x40 or data[:2] != b"MZ":
        return None
    at = int.from_bytes(data[0x3C:0x40], "little")
    if at + 6 > len(data) or data[at:at + 4] != b"PE\0\0":
        return None
    return int.from_bytes(data[at + 4:at + 6], "little")


def ini_sections(text: str) -> dict:
    """{section in lower case: {key in lower case: value}}, the first line for a key, ';' lines skipped."""
    sections, current = {}, None
    for raw in text.splitlines():
        line = raw.strip()
        if not line or line.startswith(";"):
            continue
        if line.startswith("[") and "]" in line:
            current = sections.setdefault(line[1:line.index("]")].strip().lower(), {})
            continue
        if current is not None and "=" in line:
            name, value = line.split("=", 1)
            current.setdefault(name.strip().lower(), value.split(";", 1)[0].strip())
    return sections


def ini_problems(text: str) -> list:
    """Why a settings file is not a release's: a seated default missing or other, or [Debug]."""
    sections = ini_sections(text)
    vr = sections.get("vr", {})
    problems = [f"[VR] {key}={vr.get(key.lower(), '(none)')}, not {want}" for key, want in SEATED_DEFAULTS
                if vr.get(key.lower(), "").lower() != want.lower()]
    if "debug" in sections:
        problems.append("it has a [Debug] section - a harness's settings, not a player's")
    return problems


def newer_sources(root: Path, plugin: Path) -> list:
    """The files the plugin is built from that are newer than it."""
    built = plugin.stat().st_mtime
    files = [root / "CMakeLists.txt"]
    for folder in BUILT_FROM:
        files += [p for p in sorted((root / folder).rglob("*")) if p.is_file()]
    return [p for p in files if p.is_file() and p.stat().st_mtime > built]


def binary_problems(plugin: bytes, openvr: bytes) -> list:
    problems = []
    if pe_machine(plugin) != 0x14C:
        problems.append("BlacklistVR.asi is not a 32-bit Windows DLL")
    if pe_machine(openvr) != 0x14C:
        problems.append("openvr_api.dll is not a 32-bit Windows DLL")
    else:
        found = hashlib.sha256(openvr).hexdigest()
        if found != OPENVR_SHA256:
            problems.append(f"openvr_api.dll has SHA-256 {found}, not the pinned {OPENVR_SHA256}")
    return problems


def player_files(root: Path, plugin: Path) -> list:
    """(file, its name in the archive), and SystemExit naming every file that is missing."""
    files = [(plugin, "BlacklistVR.asi"),
             (root / "assets/BlacklistVR.ini", "BlacklistVR.ini"),
             (root / "README.md", "BlacklistVR-README.md"),
             (root / "LICENSE", "BlacklistVR-LICENSE.txt"),
             (root / "third_party/openvr/win32/openvr_api.dll", "openvr_api.dll"),
             (root / "third_party/openvr/LICENSE", "openvr_api-LICENSE.txt")]
    missing = [str(path) for path, _ in files if not path.is_file()]
    if missing:
        raise SystemExit("Missing: " + ", ".join(missing) + " - build first (cmake --build build-linux-clangcl)")
    return [(path, f"{SCRIPTS}/{name}") for path, name in files]


def pack_player(root: Path, plugin: Path, archive_path: Path) -> int:
    """Writes the player's archive; the number of its files. Every refusal at once."""
    files = player_files(root, plugin)
    problems = binary_problems(plugin.read_bytes(), (root / "third_party/openvr/win32/openvr_api.dll").read_bytes())
    problems += [f"assets/BlacklistVR.ini: {p}" for p in
                 ini_problems((root / "assets/BlacklistVR.ini").read_text(encoding="utf-8"))]
    stale = newer_sources(root, plugin)
    if stale:
        names = ", ".join(str(p.relative_to(root)) for p in stale[:5])
        problems.append(f"the plugin is older than {len(stale)} file(s) it is built from, e.g. {names} - "
                        "rebuild before packing")
    if problems:
        raise SystemExit("Not packed:\n  " + "\n  ".join(problems))
    archive_path.parent.mkdir(parents=True, exist_ok=True)
    if archive_path.exists():
        archive_path.unlink()
    with zipfile.ZipFile(archive_path, "w", zipfile.ZIP_DEFLATED) as archive:
        for path, name in files:
            archive.write(path, name)
        return len(archive.namelist())


def mail_hits(archive: bytes, mail: str) -> list:
    """The archive's files in which the mail address stands, in any case."""
    if not mail:
        return []
    needle = mail.lower().encode("utf-8")
    with zipfile.ZipFile(io.BytesIO(archive)) as z:
        return [name for name in z.namelist() if needle in z.read(name).lower()]


def git(root: Path, *args: str) -> bytes:
    return subprocess.run(["git", "-C", str(root), *args], check=True, stdout=subprocess.PIPE).stdout


def pack_source(root: Path, archive_path: Path, prefix: str) -> int:
    """Writes the commit's source archive; the number of its files."""
    data = git(root, "archive", "--format=zip", f"--prefix={prefix}/", "HEAD", "--", *SOURCE_PATHS)
    mail = git(root, "config", "user.email").decode("utf-8").strip()
    hits = mail_hits(data, mail)
    if hits:
        raise SystemExit("Not packed: the committer's mail address stands in " + ", ".join(hits))
    archive_path.write_bytes(data)
    with zipfile.ZipFile(io.BytesIO(data)) as z:
        return len([name for name in z.namelist() if not name.endswith("/")])


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("--build-dir", default="build-linux-clangcl", help="where BlacklistVR.asi and its map are")
    parser.add_argument("--out-dir", default="dist")
    parser.add_argument("--tag", default="", help="appended to the version in the file names, e.g. -beta1")
    parser.add_argument("--without-source", action="store_true", help="no source archive (the repository is public)")
    parser.add_argument("--allow-dirty", action="store_true",
                        help="pack though tracked files differ from the commit - a trial, never a release")
    args = parser.parse_args()
    root = Path(__file__).resolve().parents[1]
    if not args.allow_dirty:
        changed = git(root, "status", "--porcelain", "--untracked-files=no").decode("utf-8").splitlines()
        if changed:
            raise SystemExit(f"Not packed: {len(changed)} tracked file(s) differ from the commit, e.g. "
                             f"{changed[0].strip()} - commit first, or --allow-dirty for a trial")
    name = f"BlacklistVR-{version_of((root / 'CMakeLists.txt').read_text(encoding='utf-8'))}{args.tag}"
    build, out = root / args.build_dir, root / args.out_dir
    archive_path = out / f"{name}.zip"
    count = pack_player(root, build / "BlacklistVR.asi", archive_path)
    made = [archive_path]
    print(f"{archive_path} ({archive_path.stat().st_size} bytes, {count} files)")
    if not args.without_source:
        source_path = out / f"{name}-source.zip"
        count = pack_source(root, source_path, f"{name}-source")
        made.append(source_path)
        commit = git(root, "rev-parse", "--short", "HEAD").decode("utf-8").strip()
        print(f"{source_path} ({source_path.stat().st_size} bytes, {count} files, commit {commit})")
    if (build / "BlacklistVR.map").is_file():
        shutil.copyfile(build / "BlacklistVR.map", out / f"{name}.map")
    sums = "".join(f"{hashlib.sha256(p.read_bytes()).hexdigest()}  {p.name}\n" for p in made)
    (out / f"{name}.sha256").write_text(sums, encoding="utf-8")
    print(sums, end="")
    return 0


if __name__ == "__main__":
    sys.exit(main())
