"""Unit tests for the harness's pure part (tools/blvr_harness.py).

Run: python3 -m unittest discover -s tools -p 'test_*.py'
"""

import os
import sys
import unittest

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import blvr_harness as logic  # noqa: E402

MB = 1024 * 1024


class MirrorPlanTest(unittest.TestCase):
    def setUp(self):
        root = [("data", True, 0), ("src", True, 0), ("Support", True, 0), ("Blacklist_Launcher.exe", False, 117264),
                ("UbisoftConnectInstaller.exe", False, 263 * MB), ("crash.log", False, 10)]
        system = [("Blacklist_DX11_game.exe", False, 49 * MB), ("dynamicflash.umd", False, 175 * MB),
                  ("UMDs", True, 0), ("scripts", True, 0), ("Scripts2", True, 0), ("BlacklistVR.log", False, 100),
                  ("BlacklistVR.log.prev", False, 100), ("Blacklist.ini", False, 21471), ("game.DMP", False, 5)]
        self.plan = logic.mirror_plan(root, system)

    def test_root(self):
        self.assertEqual(self.plan["data"], "link")
        self.assertEqual(self.plan["Support"], "link")
        self.assertEqual(self.plan["src"], "dir")
        self.assertEqual(self.plan["Blacklist_Launcher.exe"], "copy")
        self.assertEqual(self.plan["UbisoftConnectInstaller.exe"], "link")
        self.assertEqual(self.plan["crash.log"], "skip")

    def test_system(self):
        self.assertEqual(self.plan["src/SYSTEM"], "dir")
        self.assertEqual(self.plan["src/SYSTEM/Blacklist_DX11_game.exe"], "copy")
        self.assertEqual(self.plan["src/SYSTEM/dynamicflash.umd"], "link")
        self.assertEqual(self.plan["src/SYSTEM/UMDs"], "link")
        self.assertEqual(self.plan["src/SYSTEM/scripts"], "dir")
        self.assertEqual(self.plan["src/SYSTEM/Scripts2"], "link")
        self.assertEqual(self.plan["src/SYSTEM/Blacklist.ini"], "copy")

    def test_written_files_are_left_out(self):
        self.assertEqual(self.plan["src/SYSTEM/BlacklistVR.log"], "skip")
        self.assertEqual(self.plan["src/SYSTEM/BlacklistVR.log.prev"], "skip")
        self.assertEqual(self.plan["src/SYSTEM/game.DMP"], "skip")

    def test_a_file_at_the_limit_is_copied(self):
        plan = logic.mirror_plan([], [("a.bin", False, logic.COPY_LIMIT), ("b.bin", False, logic.COPY_LIMIT + 1)])
        self.assertEqual(plan["src/SYSTEM/a.bin"], "copy")
        self.assertEqual(plan["src/SYSTEM/b.bin"], "link")


class DisableAudioTest(unittest.TestCase):
    SECTION = '[Software\\\\Wine\\\\Drivers]'

    def test_section_added_when_missing(self):
        out = logic.disable_audio('WINE REGISTRY Version 2\n\n[Software\\\\Wine\\\\Other] 123\n"A"="b"\n')
        self.assertTrue(out.endswith(self.SECTION + '\n"Audio"=""\n'))
        self.assertIn('[Software\\\\Wine\\\\Other] 123\n"A"="b"\n', out)

    def test_added_to_a_text_without_a_final_newline_and_to_an_empty_one(self):
        self.assertIn('"x"=1\n\n' + self.SECTION, logic.disable_audio('"x"=1'))
        self.assertEqual(logic.disable_audio(""), "\n" + self.SECTION + '\n"Audio"=""\n')

    def test_value_replaced_inside_the_section(self):
        text = self.SECTION + ' 1700000000\n#time=1da\n"Audio"="pulse"\n"Graphics"="x11"\n\n[Next]\n"Audio"="keep"\n'
        out = logic.disable_audio(text)
        self.assertIn(self.SECTION + ' 1700000000\n#time=1da\n"Audio"=""\n"Graphics"="x11"\n', out)
        self.assertIn('[Next]\n"Audio"="keep"\n', out)

    def test_value_added_to_a_section_without_it(self):
        text = self.SECTION + ' 17\n"Graphics"="x11"\n\n[Next]\n"B"="c"\n'
        out = logic.disable_audio(text)
        self.assertIn(self.SECTION + ' 17\n"Audio"=""\n"Graphics"="x11"\n', out)
        self.assertIn('[Next]\n"B"="c"\n', out)

    def test_section_at_the_end_of_the_file(self):
        out = logic.disable_audio(self.SECTION + ' 17\n"Audio"="alsa"\n')
        self.assertEqual(out, self.SECTION + ' 17\n"Audio"=""\n')

    def test_unchanged_when_already_off(self):
        text = self.SECTION + ' 17\n"Audio"=""\n\n[Next]\n'
        self.assertEqual(logic.disable_audio(text), text)
        self.assertEqual(logic.disable_audio(logic.disable_audio("x\n")), logic.disable_audio("x\n"))


class LaunchTest(unittest.TestCase):
    def test_direct_command(self):
        command = logic.launch_command("/slr/entry", "/proton", "/game/a.exe", ["-x"], 1280, 720, False)
        self.assertEqual(command, ["/slr/entry", "--verb=waitforexitandrun", "--", "/proton", "waitforexitandrun",
                                   "/game/a.exe", "-x"])

    def test_headless_command_wraps_in_gamescope(self):
        command = logic.launch_command("/slr/entry", "/proton", "/game/a.exe", [], 1920, 1080, True)
        self.assertEqual(command[:3], ["gamescope", "--backend", "headless"])
        self.assertEqual(command[command.index("-W") + 1], "1920")
        self.assertEqual(command[command.index("-H") + 1], "1080")
        self.assertEqual(command[command.index("--") + 1], "/slr/entry")
        self.assertEqual(command[-1], "/game/a.exe")

    def test_environment(self):
        env = logic.launch_environment({"HOME": "/h", "PROTON_LOG": "1"}, "/slot/prefix", "/steam",
                                       ["DXVK_HUD=fps", "EMPTY="])
        self.assertEqual(env["HOME"], "/h")
        self.assertNotIn("PROTON_LOG", env)
        self.assertEqual(env["STEAM_COMPAT_DATA_PATH"], "/slot/prefix")
        self.assertEqual(env["STEAM_COMPAT_CLIENT_INSTALL_PATH"], "/steam")
        self.assertEqual(env["SteamAppId"], "235600")
        self.assertEqual(env["SteamGameId"], "235600")
        self.assertEqual(env["WINEDLLOVERRIDES"], "version=n,b")
        self.assertEqual(env["DXVK_HUD"], "fps")
        self.assertEqual(env["EMPTY"], "")

    def test_environment_pairs_can_override_and_bad_ones_are_refused(self):
        env = logic.launch_environment({}, "/p", "/s", ["WINEDLLOVERRIDES=version=n,b;dinput8=n,b", "PROTON_LOG=1"])
        self.assertEqual(env["WINEDLLOVERRIDES"], "version=n,b;dinput8=n,b")
        self.assertEqual(env["PROTON_LOG"], "1")
        with self.assertRaises(ValueError):
            logic.launch_environment({}, "/p", "/s", ["NOVALUE"])
        with self.assertRaises(ValueError):
            logic.launch_environment({}, "/p", "/s", ["=x"])


class PluginIniTest(unittest.TestCase):
    def test_sections_in_first_seen_order(self):
        text = logic.plugin_ini(["Debug.SceneProbe=1", "VR.Enabled=0", "Debug.Other=a=b"])
        self.assertEqual(text, "[Debug]\nSceneProbe=1\nOther=a=b\n\n[VR]\nEnabled=0\n\n")

    def test_empty_and_malformed(self):
        self.assertEqual(logic.plugin_ini([]), "")
        for bad in ("SceneProbe=1", "Debug.=1", ".Key=1", "Debug.Key"):
            with self.assertRaises(ValueError):
                logic.plugin_ini([bad])


class SmallHelpersTest(unittest.TestCase):
    def test_newest_screenshot(self):
        files = [("/tmp/a.avif", 100.0), ("/tmp/b.avif", 105.0), ("/tmp/c.avif", 90.0)]
        self.assertEqual(logic.newest_screenshot(files, 95.0), "/tmp/b.avif")
        self.assertEqual(logic.newest_screenshot(files, 105.0), "/tmp/b.avif")
        self.assertIsNone(logic.newest_screenshot(files, 106.0))
        self.assertIsNone(logic.newest_screenshot([], 0.0))

    def test_log_marks(self):
        lines = ["[ 0.001] BlacklistVR 0.0.1", "[ 0.100] Site GetEngine 00532210"]
        self.assertEqual(logic.log_marks(lines, ["BlacklistVR", "Site GetEngine"]), [])
        self.assertEqual(logic.log_marks(lines, ["BlacklistVR", "Present"]), ["Present"])
        self.assertEqual(logic.log_marks([], ["x"]), ["x"])
        self.assertEqual(logic.log_marks(lines, []), [])


if __name__ == "__main__":
    unittest.main()
