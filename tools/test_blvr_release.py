"""Unit tests for tools/blvr_release.py.

Run: python3 -m unittest discover -s tools -p 'test_*.py'
"""

import hashlib
import io
import os
import sys
import tempfile
import unittest
import zipfile
from pathlib import Path
from unittest import mock

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import blvr_release  # noqa: E402

SEATED_INI = ("; a comment\n[VR]\nEnabled=1\nStereoMode=Stereo\nRuntime=OpenVR\nHud=1\nHudInRoom=1\n"
              "MenuScreen=1\nFirstPerson=0\nFirstPersonKey=None\n")


def dll(machine=0x14C, body=b"") -> bytes:
    """The least a Windows DLL's header needs for pe_machine."""
    return b"MZ" + b"\0" * 0x3A + (0x40).to_bytes(4, "little") + b"PE\0\0" + machine.to_bytes(2, "little") + body


def tree(root: Path, plugin_age=0, ini=SEATED_INI, openvr=None) -> Path:
    """A repository's files as far as a pack reads them; the plugin's path."""
    for name, data in (("CMakeLists.txt", b"project(BlacklistVR VERSION 1.2.3 LANGUAGES CXX RC)\n"),
                       ("src/Plugin.cpp", b"// the plugin\n"),
                       ("assets/settings/settings.json", b"{}\n"),
                       ("assets/BlacklistVR.ini", ini.encode("utf-8")),
                       ("README.md", b"# BlacklistVR\n"),
                       ("LICENSE", b"GPL\n"),
                       ("third_party/openvr/win32/openvr_api.dll", dll() if openvr is None else openvr),
                       ("third_party/openvr/LICENSE", b"BSD\n"),
                       ("build/BlacklistVR.asi", dll())):
        path = root / name
        path.parent.mkdir(parents=True, exist_ok=True)
        path.write_bytes(data)
    plugin = root / "build/BlacklistVR.asi"
    newest = max(p.stat().st_mtime for p in root.rglob("*") if p.is_file())
    os.utime(plugin, (newest + 10 - plugin_age, newest + 10 - plugin_age))
    return plugin


def pinned(data: bytes):
    return mock.patch.object(blvr_release, "OPENVR_SHA256", hashlib.sha256(data).hexdigest())


class VersionTest(unittest.TestCase):
    def test_the_project_lines_version(self):
        self.assertEqual(blvr_release.version_of("cmake_minimum_required(VERSION 3.20)\n\n"
                                                 "project(BlacklistVR VERSION 0.1.0 LANGUAGES CXX RC)\n"), "0.1.0")

    def test_no_project_line_is_refused(self):
        with self.assertRaises(SystemExit):
            blvr_release.version_of("cmake_minimum_required(VERSION 3.20)\n")


class MachineTest(unittest.TestCase):
    def test_a_32_bit_dll(self):
        self.assertEqual(blvr_release.pe_machine(dll()), 0x14C)

    def test_a_64_bit_dll(self):
        self.assertEqual(blvr_release.pe_machine(dll(0x8664)), 0x8664)

    def test_what_is_no_dll(self):
        self.assertIsNone(blvr_release.pe_machine(b"PK\x03\x04"))
        self.assertIsNone(blvr_release.pe_machine(b"MZ" + b"\0" * 0x3E))
        self.assertIsNone(blvr_release.pe_machine(b"MZ" + b"\0" * 0x3A + (0x4000).to_bytes(4, "little")))


class IniTest(unittest.TestCase):
    def test_the_seated_defaults_pass(self):
        self.assertEqual(blvr_release.ini_problems(SEATED_INI), [])

    def test_keys_and_values_in_any_case_and_with_a_comment_behind(self):
        self.assertEqual(blvr_release.ini_problems(SEATED_INI.replace("Runtime=OpenVR", "runtime = openvr ; SteamVR")), [])

    def test_another_runtime_is_named(self):
        self.assertEqual(blvr_release.ini_problems(SEATED_INI.replace("Runtime=OpenVR", "Runtime=Chasm")),
                         ["[VR] Runtime=Chasm, not OpenVR"])

    def test_first_person_on_is_named(self):
        self.assertEqual(blvr_release.ini_problems(SEATED_INI.replace("FirstPerson=0", "FirstPerson=1")),
                         ["[VR] FirstPerson=1, not 0"])

    def test_a_key_for_first_person_is_named(self):
        self.assertEqual(blvr_release.ini_problems(SEATED_INI.replace("FirstPersonKey=None", "FirstPersonKey=F8")),
                         ["[VR] FirstPersonKey=F8, not None"])

    def test_a_missing_default_is_named(self):
        self.assertEqual(blvr_release.ini_problems(SEATED_INI.replace("HudInRoom=1\n", "")),
                         ["[VR] HudInRoom=(none), not 1"])

    def test_the_first_line_for_a_key_counts(self):
        self.assertEqual(blvr_release.ini_problems(SEATED_INI + "Runtime=Chasm\n"), [])

    def test_a_debug_section_is_refused(self):
        [problem] = blvr_release.ini_problems(SEATED_INI + "[Debug]\nFrameMode=2\n")
        self.assertIn("[Debug]", problem)

    def test_a_commented_debug_section_passes(self):
        self.assertEqual(blvr_release.ini_problems(SEATED_INI + "; [Debug]\n"), [])

    def test_a_key_before_any_section_is_no_setting(self):
        self.assertEqual(len(blvr_release.ini_problems("Runtime=OpenVR\n")), len(blvr_release.SEATED_DEFAULTS))


class PackPlayerTest(unittest.TestCase):
    def setUp(self):
        self.folder = tempfile.TemporaryDirectory()
        self.root = Path(self.folder.name)
        self.archive = self.root / "dist/BlacklistVR-1.2.3.zip"

    def tearDown(self):
        self.folder.cleanup()

    def refused(self, plugin) -> str:
        with pinned(dll()), self.assertRaises(SystemExit) as refusal:
            blvr_release.pack_player(self.root, plugin, self.archive)
        self.assertFalse(self.archive.exists())
        return str(refusal.exception)

    def test_the_archive_unpacks_into_the_games_scripts_folder(self):
        plugin = tree(self.root)
        with pinned(dll()):
            self.assertEqual(blvr_release.pack_player(self.root, plugin, self.archive), 6)
        with zipfile.ZipFile(self.archive) as z:
            self.assertEqual(sorted(z.namelist()), sorted(
                "src/SYSTEM/scripts/" + name for name in
                ("BlacklistVR.asi", "BlacklistVR.ini", "BlacklistVR-README.md", "BlacklistVR-LICENSE.txt",
                 "openvr_api.dll", "openvr_api-LICENSE.txt")))
            self.assertEqual(z.read("src/SYSTEM/scripts/BlacklistVR.ini").decode("utf-8"), SEATED_INI)

    def test_an_archive_of_before_is_replaced(self):
        plugin = tree(self.root)
        self.archive.parent.mkdir()
        self.archive.write_bytes(b"old")
        with pinned(dll()):
            blvr_release.pack_player(self.root, plugin, self.archive)
        self.assertTrue(zipfile.is_zipfile(self.archive))

    def test_a_plugin_older_than_a_source_is_refused(self):
        self.assertIn("src/Plugin.cpp", self.refused(tree(self.root, plugin_age=20)))

    def test_a_plugin_older_than_the_settings_texts_is_refused(self):
        plugin = tree(self.root)
        later = plugin.stat().st_mtime + 5
        os.utime(self.root / "assets/settings/settings.json", (later, later))
        self.assertIn("assets/settings/settings.json", self.refused(plugin))

    def test_a_newer_settings_file_alone_is_no_reason_to_build(self):
        plugin = tree(self.root)
        later = plugin.stat().st_mtime + 5
        os.utime(self.root / "assets/BlacklistVR.ini", (later, later))
        with pinned(dll()):
            blvr_release.pack_player(self.root, plugin, self.archive)

    def test_no_plugin_is_refused(self):
        plugin = tree(self.root)
        plugin.unlink()
        self.assertIn("BlacklistVR.asi", self.refused(plugin))

    def test_a_64_bit_plugin_is_refused(self):
        plugin = tree(self.root)
        stamp = plugin.stat().st_mtime
        plugin.write_bytes(dll(0x8664))
        os.utime(plugin, (stamp, stamp))
        self.assertIn("BlacklistVR.asi is not a 32-bit", self.refused(plugin))

    def test_another_openvr_than_the_pinned_one_is_refused(self):
        self.assertIn("not the pinned", self.refused(tree(self.root, openvr=dll(body=b"another"))))

    def test_an_openvr_that_is_no_dll_is_refused(self):
        self.assertIn("openvr_api.dll is not a 32-bit", self.refused(tree(self.root, openvr=b"text")))

    def test_a_settings_file_of_another_mode_is_refused_with_every_reason(self):
        message = self.refused(tree(self.root, plugin_age=20, ini=SEATED_INI.replace("OpenVR", "Chasm")))
        self.assertIn("Runtime=Chasm", message)
        self.assertIn("rebuild", message)


def archive_of(files: dict) -> bytes:
    data = io.BytesIO()
    with zipfile.ZipFile(data, "w") as z:
        for name, content in files.items():
            z.writestr(name, content)
    return data.getvalue()


class SourceTest(unittest.TestCase):
    def test_the_files_the_mail_stands_in(self):
        archive = archive_of({"a/README.md": "write to Someone@Example.org", "a/src/Plugin.cpp": "// nothing"})
        self.assertEqual(blvr_release.mail_hits(archive, "someone@example.org"), ["a/README.md"])

    def test_no_mail_configured_finds_nothing(self):
        self.assertEqual(blvr_release.mail_hits(archive_of({"a": "x"}), ""), [])

    def answers(self, archive: bytes, mail: str):
        def git(root, *args):
            return archive if args[0] == "archive" else mail.encode("utf-8") + b"\n"
        return mock.patch.object(blvr_release, "git", side_effect=git)

    def test_the_commits_archive_is_written_and_its_files_counted(self):
        archive = archive_of({"p/": "", "p/src/": "", "p/src/Plugin.cpp": "//", "p/LICENSE": "GPL"})
        with tempfile.TemporaryDirectory() as folder, self.answers(archive, "someone@example.org") as git:
            out = Path(folder) / "source.zip"
            self.assertEqual(blvr_release.pack_source(Path(folder), out, "p"), 2)
            self.assertEqual(out.read_bytes(), archive)
            asked = git.call_args_list[0].args
            self.assertEqual(asked[1:6], ("archive", "--format=zip", "--prefix=p/", "HEAD", "--"))
            self.assertEqual(asked[6:], blvr_release.SOURCE_PATHS)

    def test_an_archive_with_the_committers_mail_is_refused(self):
        archive = archive_of({"p/README.md": "someone@example.org"})
        with tempfile.TemporaryDirectory() as folder, self.answers(archive, "someone@example.org"):
            out = Path(folder) / "source.zip"
            with self.assertRaises(SystemExit) as refusal:
                blvr_release.pack_source(Path(folder), out, "p")
            self.assertIn("p/README.md", str(refusal.exception))
            self.assertFalse(out.exists())

    def test_the_working_notes_are_not_source(self):
        for path in ("docs", "AGENTS.md", "CLAUDE.md", "chasm", "tools"):
            self.assertNotIn(path, blvr_release.SOURCE_PATHS)


if __name__ == "__main__":
    unittest.main()
