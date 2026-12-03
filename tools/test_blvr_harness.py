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


class TakenScriptsTest(unittest.TestCase):
    NAMES = ["SplinterCellBlacklist.FusionMod.asi", "SplinterCellBlacklist.FusionMod.ini", "BlacklistVR.asi",
             "BlacklistVR.ini", "blacklistvr.log", "openvr_api.dll", "Other.asi"]

    def test_everything_but_the_plugins_own(self):
        self.assertEqual(logic.taken_scripts(self.NAMES, []),
                         ["SplinterCellBlacklist.FusionMod.asi", "SplinterCellBlacklist.FusionMod.ini", "Other.asi"])

    def test_a_plugin_left_out_by_name_whatever_the_case(self):
        self.assertEqual(logic.taken_scripts(self.NAMES, ["splintercellblacklist.fusionmod.ASI"]),
                         ["SplinterCellBlacklist.FusionMod.ini", "Other.asi"])

    def test_left_out_by_pattern(self):
        self.assertEqual(logic.taken_scripts(self.NAMES, ["SplinterCellBlacklist.FusionMod.*"]), ["Other.asi"])
        self.assertEqual(logic.taken_scripts(self.NAMES, ["*.asi", "*.in?"]), [])

    def test_a_pattern_that_fits_nothing_leaves_nothing_out(self):
        self.assertEqual(len(logic.taken_scripts(self.NAMES, ["Nothing.asi"])), 3)
        self.assertEqual(logic.taken_scripts([], ["*"]), [])


class PluginIniTest(unittest.TestCase):
    def test_sections_in_first_seen_order(self):
        text = logic.plugin_ini(["Debug.SceneProbe=1", "VR.Enabled=0", "Debug.Other=a=b"])
        self.assertEqual(text, "[Debug]\nSceneProbe=1\nOther=a=b\n\n[VR]\nEnabled=0\n\n")

    def test_empty_and_malformed(self):
        self.assertEqual(logic.plugin_ini([]), "")
        for bad in ("SceneProbe=1", "Debug.=1", ".Key=1", "Debug.Key"):
            with self.assertRaises(ValueError):
                logic.plugin_ini([bad])


class GameIniTest(unittest.TestCase):
    TEXT = "[Engine.Engine]\r\nRender=Render.Render\r\n\r\n[l3d]\r\nAllocateNames=false\r\nThreading=true\r\nShadows=true\r\n\r\n[Other]\r\nThreading=keep\r\n"

    def test_value_replaced_in_its_section_only(self):
        out = logic.set_ini_value(self.TEXT, "l3d", "Threading", "false")
        self.assertIn("[l3d]\r\nAllocateNames=false\r\nThreading=false\r\nShadows=true\r\n", out)
        self.assertIn("[Other]\r\nThreading=keep\r\n", out)
        self.assertEqual(out.count("\r\n"), self.TEXT.count("\r\n"))

    def test_names_compare_without_case(self):
        out = logic.set_ini_value(self.TEXT, "L3D", "threading", "false")
        self.assertIn("Threading=false\r\nShadows", out)

    def test_key_added_at_the_end_of_its_section(self):
        out = logic.set_ini_value(self.TEXT, "l3d", "LowMemory", "True")
        self.assertIn("Shadows=true\r\nLowMemory=True\r\n\r\n[Other]", out)

    def test_key_added_to_the_last_section(self):
        out = logic.set_ini_value("[a]\nx=1\n", "a", "y", "2")
        self.assertEqual(out, "[a]\nx=1\ny=2\n")

    def test_key_added_to_an_empty_section(self):
        out = logic.set_ini_value("[a]\n[b]\nx=1\n", "a", "y", "2")
        self.assertEqual(out, "[a]\ny=2\n[b]\nx=1\n")

    def test_section_added_at_the_end(self):
        out = logic.set_ini_value("[a]\nx=1\n", "new", "k", "v")
        self.assertEqual(out, "[a]\nx=1\n\n[new]\nk=v\n")
        self.assertEqual(logic.set_ini_value("", "new", "k", "v"), "[new]\nk=v\n")

    def test_only_the_first_of_a_repeated_key_is_replaced(self):
        out = logic.set_ini_value("[a]\nx=1\nx=2\n", "a", "x", "9")
        self.assertEqual(out, "[a]\nx=9\nx=2\n")

    def test_video_settings(self):
        text = "[Version]\nVersion=63\n[WinDrv.WindowsClient]\nWindowStyleFinal=1\nFullscreenViewportX=2560\n[SystemValidation]\nvalidationRequired=0\n"
        out = logic.video_settings(text, ["WindowStyleFinal=0", "FullscreenViewportX=1284", "New=1"])
        self.assertIn("[WinDrv.WindowsClient]\nWindowStyleFinal=0\nFullscreenViewportX=1284\nNew=1\n[SystemValidation]", out)
        self.assertEqual(logic.video_settings(text, []), text)
        for bad in ("NoValue", "=1"):
            with self.assertRaises(ValueError):
                logic.video_settings(text, [bad])

    def test_video_settings_in_another_section(self):
        text = ("[WinDrv.WindowsClient]\nGamma=0.6\n[ConfigSentinel]\nInitialMonitorX=2560\n"
                "PrimaryMonitorDisplayName=\\\\.\\DISPLAY2\n")
        # A key with the name of one of the file's sections before it goes there...
        out = logic.video_settings(text, ["ConfigSentinel.PrimaryMonitorDisplayName=\\\\.\\DISPLAY1"])
        self.assertEqual(out, "[WinDrv.WindowsClient]\nGamma=0.6\n[ConfigSentinel]\nInitialMonitorX=2560\n"
                              "PrimaryMonitorDisplayName=\\\\.\\DISPLAY1\n")
        # ...the settings' own section can be named too...
        self.assertIn("[WinDrv.WindowsClient]\nGamma=0.8\n", logic.video_settings(text, ["WinDrv.WindowsClient.Gamma=0.8"]))
        # ...and a dotted key that names no section of the file is a key of the settings.
        self.assertIn("[WinDrv.WindowsClient]\nGamma=0.6\nMy.Key=1\n", logic.video_settings(text, ["My.Key=1"]))

    def test_split_setting(self):
        self.assertEqual(logic.split_setting("l3d.Threading=false"), ("l3d", "Threading", "false"))
        self.assertEqual(logic.split_setting("D3DDrv.D3DRenderDevice.UseFullscreen=a=b"),
                         ("D3DDrv.D3DRenderDevice", "UseFullscreen", "a=b"))
        for bad in ("Threading=false", "l3d.=1", ".k=1", "l3d.k"):
            with self.assertRaises(ValueError):
                logic.split_setting(bad)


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


class KeyScriptTest(unittest.TestCase):
    def test_pairs_sorted_by_time(self):
        self.assertEqual(logic.key_script(["30=Enter", "5.5=F9", "30=A"]),
                         [(5.5, 0x78, "tap"), (30.0, 0x0D, "tap"), (30.0, 0x41, "tap")])

    def test_a_held_key_goes_down_and_comes_up(self):
        self.assertEqual(logic.key_script(["10=W:2.5", "11=F9"]),
                         [(10.0, 0x57, "down"), (11.0, 0x78, "tap"), (12.5, 0x57, "up")])

    def test_names(self):
        self.assertEqual(logic.virtual_key("enter"), 0x0D)
        self.assertEqual(logic.virtual_key("Escape"), 0x1B)
        self.assertEqual(logic.virtual_key("Space"), 0x20)
        self.assertEqual(logic.virtual_key("z"), 0x5A)
        self.assertEqual(logic.virtual_key("7"), 0x37)
        self.assertEqual(logic.virtual_key("F1"), 0x70)
        self.assertEqual(logic.virtual_key("F12"), 0x7B)
        self.assertEqual(logic.virtual_key("Left"), 0x25)
        self.assertEqual(logic.virtual_key("0x91"), 0x91)

    def test_refusals(self):
        for bad in ("Enter", "=Enter", "x=Enter", "-1=Enter", "3=", "3=NoSuchKey", "3=F13", "3=0x100", "3=W:", "3=W:x", "3=W:0",
                    "3=W:-1"):
            with self.assertRaises(ValueError, msg=bad):
                logic.key_script([bad])

    def test_due_keys(self):
        script = [(1.0, 0x0D, "tap"), (2.0, 0x41, "down"), (2.0, 0x42, "tap"), (5.0, 0x41, "up")]
        self.assertEqual(logic.due_keys(script, -1.0, 0.5), [])
        self.assertEqual(logic.due_keys(script, 0.5, 2.0), [(0x0D, "tap"), (0x41, "down"), (0x42, "tap")])
        self.assertEqual(logic.due_keys(script, 2.0, 4.9), [])
        self.assertEqual(logic.due_keys(script, 4.9, 60.0), [(0x41, "up")])

    def test_mouse_buttons_have_names(self):
        self.assertEqual(logic.virtual_key("LMB"), 0x01)
        self.assertEqual(logic.virtual_key("rmb"), 0x02)

    def test_key_messages_of_a_key(self):
        scan = 0x1C
        down = (0x0100, 0x0D, 0x001C0001)
        up = (0x0101, 0x0D, 0xC01C0001)
        self.assertEqual(logic.key_messages(0x0D, "tap", scan), [down, up])
        self.assertEqual(logic.key_messages(0x0D, "down", scan), [down])
        self.assertEqual(logic.key_messages(0x0D, "up", scan), [up])

    def test_key_messages_of_a_mouse_button(self):
        # The mouse's own messages: the button's flag in wParam while it is down.
        self.assertEqual(logic.key_messages(0x01, "tap", 0), [(0x0201, 0x0001, 0), (0x0202, 0, 0)])
        self.assertEqual(logic.key_messages(0x02, "down", 0), [(0x0204, 0x0002, 0)])
        self.assertEqual(logic.key_messages(0x02, "up", 0), [(0x0205, 0, 0)])

    def test_key_message_parameter(self):
        # Repeat count 1, the scan code in bits 16-23; a release sets bits 30 and 31.
        self.assertEqual(logic.key_message_parameter(0x1C, False), 0x001C0001)
        self.assertEqual(logic.key_message_parameter(0x1C, True), 0xC01C0001)


class EditionDialogTest(unittest.TestCase):
    def test_measured_size(self):
        self.assertEqual(logic.edition_dialog_clicks(714, 454, 1), [(117, 237), (615, 404)])
        self.assertEqual(logic.edition_dialog_clicks(714, 454, 2), [(117, 270), (615, 404)])

    def test_scaled_with_the_dialog(self):
        self.assertEqual(logic.edition_dialog_clicks(1428, 908, 1), [(234, 474), (1230, 808)])

    def test_refusals(self):
        for width, height, edition in ((714, 454, 0), (714, 454, 3), (0, 454, 1), (714, -1, 1)):
            with self.assertRaises(ValueError):
                logic.edition_dialog_clicks(width, height, edition)


class LoaderSourceTest(unittest.TestCase):
    def test_the_original_when_the_player_has_a_replacement(self):
        files = ["Blacklist.ini", "uplay_r1_loader.dll", "Uplay_R1_Loader.orig.dll"]
        self.assertEqual(logic.loader_source(files, keep_players=False), "Uplay_R1_Loader.orig.dll")

    def test_the_players_when_asked_for(self):
        files = ["uplay_r1_loader.dll", "uplay_r1_loader.orig.dll"]
        self.assertEqual(logic.loader_source(files, keep_players=True), "uplay_r1_loader.dll")

    def test_an_untouched_game_keeps_its_loader(self):
        self.assertEqual(logic.loader_source(["Uplay_r1_loader.dll"], keep_players=False), "Uplay_r1_loader.dll")
        self.assertEqual(logic.loader_source([], keep_players=False), "uplay_r1_loader.dll")


class LoaderModeTest(unittest.TestCase):
    ECHELON = ["uplay_r1_loader.dll", "uplay_r1_loader.orig.dll", "Uplay.toml"]

    def test_what_was_asked_where_the_game_can_give_it(self):
        for mode in logic.LOADER_MODES:
            self.assertEqual(logic.loader_mode(self.ECHELON, mode), mode)

    def test_an_untouched_game_keeps_its_loader(self):
        for mode in logic.LOADER_MODES:
            self.assertEqual(logic.loader_mode(["uplay_r1_loader.dll"], mode), "player")

    def test_refusal(self):
        with self.assertRaises(ValueError):
            logic.loader_mode(self.ECHELON, "cracked")


class CdKeyTest(unittest.TestCase):
    def test_added_under_user(self):
        config = 'ForwardAllCalls = false\r\n\r\n[User]\r\nUsername = "A"\r\nPassword = "b"\r\n\r\n[Save]\r\nSaveDir = "Roaming"\r\n'
        self.assertEqual(logic.with_cd_key(config),
                         'ForwardAllCalls = false\r\n\r\n[User]\r\nUsername = "A"\r\nPassword = "b"\r\n'
                         'CdKeys=["ABCD-EFGH-IJKL-MNOP"]\r\n\r\n[Save]\r\nSaveDir = "Roaming"\r\n')

    def test_a_key_of_the_players_stays(self):
        config = '[User]\nUsername = "A"\nCdKeys = ["1111-2222"]\n'
        self.assertEqual(logic.with_cd_key(config), config)

    def test_an_empty_list_gets_the_placeholder(self):
        self.assertEqual(logic.with_cd_key('[User]\nCdKeys = []\n'), '[User]\nCdKeys=["ABCD-EFGH-IJKL-MNOP"]\n')

    def test_a_key_elsewhere_does_not_count(self):
        config = '[Other]\nCdKeys = ["x"]\n'
        self.assertIn('[User]\nCdKeys=["ABCD-EFGH-IJKL-MNOP"]', logic.with_cd_key(config))

    def test_no_user_section(self):
        self.assertEqual(logic.with_cd_key('A = 1\n'), 'A = 1\n\n[User]\nCdKeys=["ABCD-EFGH-IJKL-MNOP"]\n')


class DescribeWindowTest(unittest.TestCase):
    RECT = (0, 0, 2560, 1440)

    def test_hidden_desktop_says_nothing_about_the_front(self):
        self.assertEqual(logic.describe_window("Viewport", "Blacklist", self.RECT, 0x94080000, None),
                         "Viewport 'Blacklist' 2560x1440 at (0, 0) style 94080000")

    def test_in_front(self):
        self.assertTrue(logic.describe_window("Viewport", "Blacklist", self.RECT, 0x94080000, True)
                        .endswith("style 94080000, in front (it gets the keyboard)"))

    def test_behind(self):
        self.assertTrue(logic.describe_window("Viewport", "Blacklist", (10, 20, 110, 70), 1, False)
                        .endswith("100x50 at (10, 20) style 00000001, NOT in front (another program gets the keyboard)"))


class ChangedFilesTest(unittest.TestCase):
    def test_nothing_changed(self):
        same = {"videoSettings.ini": b"a", "Save/x": b"b"}
        self.assertEqual(logic.changed_files(same, dict(same)), ([], [], []))

    def test_changed_added_removed(self):
        before = {"videoSettings.ini": b"a", "Save/x": b"b", "gone.ini": b"c"}
        after = {"videoSettings.ini": b"A", "Save/x": b"b", "new.ini": b"d"}
        self.assertEqual(logic.changed_files(before, after), (["videoSettings.ini"], ["new.ini"], ["gone.ini"]))


class MirrorStepsTest(unittest.TestCase):
    def test_order_and_kinds(self):
        plan = {"src/SYSTEM/a.ini": "copy", "src": "dir", "data": "link", "big.exe": "link", "src/SYSTEM": "dir",
                "x.log": "skip"}
        steps = logic.windows_mirror_steps(plan, folders={"data", "src", "src/SYSTEM"})
        # Folders of the mirror's own first, parents before children; then links
        # and copies; nothing for what is skipped. A linked folder is a junction,
        # a linked file a hard link.
        self.assertEqual(steps, [("mkdir", "src"), ("mkdir", "src/SYSTEM"), ("hardlink", "big.exe"),
                                 ("junction", "data"), ("copy", "src/SYSTEM/a.ini")])


class ChasmTest(unittest.TestCase):
    def test_link_is_the_slots_own(self):
        self.assertEqual(logic.chasm_link(1), "Local\\RustVR_blvr_slot1")
        self.assertNotEqual(logic.chasm_link(1), logic.chasm_link(2))

    def test_runtime_settings_keep_the_desktop_and_the_speakers_free(self):
        text = logic.chasm_runtime_settings(sound=False)
        self.assertIn("[spectator]\nenabled = false\n", text)
        self.assertIn("[sound]\nenabled = false\n", text)

    def test_runtime_settings_with_sound(self):
        text = logic.chasm_runtime_settings(sound=True)
        self.assertIn("[spectator]\nenabled = false\n", text)
        self.assertNotIn("[sound]", text)

    def test_command_without_a_script_holds_the_head_still(self):
        self.assertEqual(logic.chasm_command("C:/fw/release", "C:/run/chasm", ""),
                         (os.path.join("C:/fw/release", "rustvr-xrsim.exe"),
                          ["run", "--dir", '"C:/run/chasm"', "--", '"' + os.path.join("C:/fw/release", "rustvr-play.exe") + '"',
                           "--no-range"]))

    def test_command_with_a_script(self):
        _program, arguments = logic.chasm_command("C:/fw/release", "C:/run/chasm", "C:/my scripts/turn.toml")
        self.assertEqual(arguments[:5], ["run", "--dir", '"C:/run/chasm"', "--script", '"C:/my scripts/turn.toml"'])
        self.assertEqual(arguments[5], "--")

    def test_command_on_the_real_headset_is_the_runtime_alone(self):
        self.assertEqual(logic.chasm_command("C:/fw/release", "C:/run/chasm", "C:/ignored.toml", headset=True),
                         (os.path.join("C:/fw/release", "rustvr-play.exe"), ["--no-range"]))

    def test_environment_on_the_real_headset_keeps_the_players_folder(self):
        env = logic.chasm_environment({"RUSTVR_DIR": "old"}, "L", "", [])
        self.assertEqual(env["RUSTVR_LINK"], "L")
        self.assertNotIn("RUSTVR_DIR", env)

    def test_missing_programs_on_the_real_headset(self):
        self.assertEqual(logic.chasm_missing(["rustvr-play.exe"], headset=True), [])
        self.assertEqual(logic.chasm_missing(["rustvr-xrsim.exe"], headset=True), ["rustvr-play.exe"])

    def test_capture_command(self):
        self.assertEqual(logic.chasm_capture_command("C:/fw/release", "C:/run/chasm", "t0045"),
                         [os.path.join("C:/fw/release", "rustvr-xrsim.exe"), "capture", "t0045", "--dir", "C:/run/chasm"])

    def test_quit_command(self):
        self.assertEqual(logic.chasm_quit_command("C:/fw/release", "C:/run/chasm"),
                         [os.path.join("C:/fw/release", "rustvr-xrsim.exe"), "ctl", "quit = true", "--dir", "C:/run/chasm"])

    def test_environment_of_the_runtime(self):
        env = logic.chasm_environment({"PATH": "x", "RUSTVR_LINK": "old"}, "Local\\RustVR_blvr_slot1", "C:/run/chasm/runtime", [])
        self.assertEqual(env["RUSTVR_LINK"], "Local\\RustVR_blvr_slot1")
        self.assertEqual(env["RUSTVR_DIR"], "C:/run/chasm/runtime")
        self.assertEqual(env["PATH"], "x")

    def test_environment_keeps_the_pcs_openxr_layers_out(self):
        env = logic.chasm_environment({}, "L", "D", ["DISABLE_XR_APILAYER_MBUCCHIA_toolkit", "DISABLE_OTHER"])
        self.assertEqual(env["DISABLE_XR_APILAYER_MBUCCHIA_toolkit"], "1")
        self.assertEqual(env["DISABLE_OTHER"], "1")

    def test_layer_switches_from_their_manifests(self):
        toolkit = ('{"file_format_version": "1.0.0", "api_layer": {"name": "XR_APILAYER_MBUCCHIA_toolkit", '
                   '"disable_environment": "DISABLE_XR_APILAYER_MBUCCHIA_toolkit"}}')
        without = '{"api_layer": {"name": "explicit_only"}}'
        self.assertEqual(logic.chasm_layer_switches([toolkit, without, "not json", "[1, 2]", '{"api_layer": 3}']),
                         ["DISABLE_XR_APILAYER_MBUCCHIA_toolkit"])
        self.assertEqual(logic.chasm_layer_switches([]), [])

    def test_what_the_plugin_needs(self):
        self.assertEqual(logic.chasm_plugin_ini(), ["VR.Runtime=Chasm"])
        self.assertEqual(logic.CHASM_LINK_LIBRARY, "chasm/target/i686-pc-windows-msvc/release/blvr_chasm.dll")

    def test_missing_programs(self):
        self.assertEqual(logic.chasm_missing(["rustvr-xrsim.exe", "rustvr-play.exe", "rustvr_xrsim.dll", "other.exe"]), [])
        self.assertEqual(logic.chasm_missing(["rustvr-play.exe"]), ["rustvr-xrsim.exe", "rustvr_xrsim.dll"])


class ChasmUnderProtonTest(unittest.TestCase):
    """The framework's runtime in the Linux harness: Windows programs in the slot's prefix."""

    def test_a_linux_path_as_wine_sees_it(self):
        self.assertEqual(logic.wine_path("/home/n/chasm bin/rustvr-play.exe"), "Z:\\home\\n\\chasm bin\\rustvr-play.exe")
        self.assertEqual(logic.wine_path("/tmp/run/"), "Z:\\tmp\\run")
        with self.assertRaises(ValueError):
            logic.wine_path("relative/path")

    def test_the_batch_starts_the_runtime_then_the_game(self):
        text = logic.chasm_batch("Z:\\fw", "Z:\\run\\chasm", "Z:\\s\\look.toml", 6.0, "Z:\\slot\\game",
                                 "Z:\\slot\\game\\Blacklist_Launcher.exe", ["-a", "b c"])
        self.assertEqual(text.split("\r\n"), [
            "@echo off",
            'reg add "HKLM\\SOFTWARE\\Khronos\\OpenXR\\1" /v ActiveRuntime /t REG_SZ /d "Z:\\fw\\rustvr_xrsim.json" /f',
            'start "" /b "Z:\\fw\\rustvr-xrsim.exe" run --dir "Z:\\run\\chasm" --script "Z:\\s\\look.toml" -- '
            '"Z:\\fw\\rustvr-play.exe" --no-range',
            "ping -n 7 127.0.0.1 >nul",
            'cd /d "Z:\\slot\\game"',
            '"Z:\\slot\\game\\Blacklist_Launcher.exe" -a "b c"',
            "",
        ])

    def test_the_batch_without_a_script_and_with_a_short_lead(self):
        lines = logic.chasm_batch("Z:\\fw", "Z:\\run", "", 0.2, "Z:\\g", "Z:\\g\\x.exe", []).split("\r\n")
        self.assertEqual(lines[2], 'start "" /b "Z:\\fw\\rustvr-xrsim.exe" run --dir "Z:\\run" -- "Z:\\fw\\rustvr-play.exe" --no-range')
        self.assertEqual(lines[3], "ping -n 2 127.0.0.1 >nul")  # a second at least: the runtime has to be there first
        self.assertEqual(lines[5], '"Z:\\g\\x.exe"')

    def test_a_quote_in_the_batch_is_refused(self):
        with self.assertRaises(ValueError):
            logic.chasm_batch('Z:\\f"w', "Z:\\run", "", 6.0, "Z:\\g", "Z:\\g\\x.exe", [])
        with self.assertRaises(ValueError):
            logic.chasm_batch("Z:\\fw", "Z:\\run", "", 6.0, "Z:\\g", "Z:\\g\\x.exe", ['a"b'])

    def test_the_headsets_control_file(self):
        self.assertEqual(logic.chasm_capture_control("03-t0045"), 'capture = "03-t0045"\n')
        self.assertEqual(logic.chasm_quit_control(), "quit = true\n")
        with self.assertRaises(ValueError):
            logic.chasm_capture_control('a"b')

    def test_where_the_link_library_comes_from(self):
        built = "chasm/target/i686-pc-windows-msvc/release/blvr_chasm.dll"
        self.assertEqual(logic.chasm_link_library("/repo", "/fw", "", [f"/repo/{built}", "/fw/blvr_chasm.dll"]), f"/repo/{built}")
        self.assertEqual(logic.chasm_link_library("/repo", "/fw", "", ["/fw/blvr_chasm.dll"]), "/fw/blvr_chasm.dll")
        self.assertEqual(logic.chasm_link_library("/repo", "/fw", "/x/blvr_chasm.dll", [f"/repo/{built}"]), "/x/blvr_chasm.dll")
        self.assertEqual(logic.chasm_link_library("/repo", "/fw", "", []), "")


if __name__ == "__main__":
    unittest.main()
