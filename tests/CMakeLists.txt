cmake_minimum_required(VERSION 3.20)

# A standalone project, not part of the plugin build: the plugin is compiled
# for 32-bit Windows, the tests run natively on the development machine.
#
# Natively, but 32-bit: the tests check byte sequences and layouts that hold
# for the pointer size the plugin is built for. clang, not GCC: mirrored
# Windows interfaces are declared with the __stdcall / __thiscall keywords,
# which GCC only knows as attributes.
#
#   cmake -S tests -B build-linux-tests -G Ninja -DCMAKE_CXX_COMPILER=clang++ -DCMAKE_CXX_FLAGS=-m32   (Linux)
#   cmake -S tests -B build-tests -A Win32                                                             (Windows)
#   cmake --build build-linux-tests && ctest --test-dir build-linux-tests --output-on-failure

project(BlacklistVRTests LANGUAGES CXX)

if(NOT CMAKE_SIZEOF_VOID_P EQUAL 4)
	message(FATAL_ERROR
		"The BlacklistVR tests must be built 32-bit, found: ${CMAKE_SIZEOF_VOID_P}*8 bit.\n"
		"Linux: cmake -S tests -B build-linux-tests -DCMAKE_CXX_COMPILER=clang++ -DCMAKE_CXX_FLAGS=-m32\n"
		"MSVC:  cmake -S tests -B build-tests -A Win32")
endif()
if(CMAKE_CXX_COMPILER_ID STREQUAL "GNU")
	message(FATAL_ERROR "GCC cannot build the BlacklistVR tests (calling-convention keywords); use clang.")
endif()

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

enable_testing()

# blvr_test(<name> <sources...>): one executable, one ctest entry.
function(blvr_test name)
	add_executable(${name}_test ${ARGN})
	target_include_directories(${name}_test PRIVATE ../src)
	if(MSVC)
		target_compile_options(${name}_test PRIVATE /W4 /permissive-)
	else()
		target_compile_options(${name}_test PRIVATE -Wall -Wextra -Werror)
	endif()
	add_test(NAME ${name} COMMAND ${name}_test)
endfunction()

blvr_test(pattern PatternTest.cpp)
blvr_test(site_resolve SiteResolveTest.cpp)
blvr_test(entry_plan EntryPlanTest.cpp)
blvr_test(entry_detour EntryDetourTest.cpp ../src/core/EntryDetour.cpp ../src/core/CodeWriter.cpp)
blvr_test(branch_decode BranchDecodeTest.cpp)
blvr_test(call_ledger CallLedgerTest.cpp)
blvr_test(tap_stub TapStubTest.cpp ../src/core/TapStub.cpp ../src/core/CodeWriter.cpp)
blvr_test(stack_walk StackWalkTest.cpp)
blvr_test(frame_tape FrameTapeTest.cpp)
blvr_test(vr_math VrMathTest.cpp)
blvr_test(mock_runtime MockRuntimeTest.cpp)
target_include_directories(mock_runtime_test PRIVATE ../tools/mock-openvr)
blvr_test(stereo_plan StereoPlanTest.cpp)
blvr_test(bmp BmpTest.cpp)
blvr_test(rtti RttiTest.cpp)
blvr_test(eye_frame EyeFrameTest.cpp)
blvr_test(eye_projection EyeProjectionTest.cpp)
blvr_test(frame_options FrameOptionsTest.cpp)
blvr_test(key_names KeyNamesTest.cpp)
blvr_test(gaze_aim GazeAimTest.cpp)

# site-check: the site table against the game's executables on disk
# (tools/site-check.cpp). A ctest entry only where the game is installed.
add_executable(site_check ../tools/site-check.cpp)
target_include_directories(site_check PRIVATE ../src)
set(BLVR_GAME_SYSTEM "$ENV{HOME}/.local/share/Steam/steamapps/common/Tom Clancy's Splinter Cell Blacklist/src/SYSTEM"
	CACHE PATH "the game's src/SYSTEM folder, for the site check")
if(EXISTS "${BLVR_GAME_SYSTEM}/Blacklist_DX11_game.exe")
	add_test(NAME sites_in_both_executables COMMAND site_check
		"${BLVR_GAME_SYSTEM}/Blacklist_DX11_game.exe" "${BLVR_GAME_SYSTEM}/Blacklist_game.exe")
endif()
blvr_test(span_stats SpanStatsTest.cpp)
blvr_test(present_policy PresentPolicyTest.cpp)
blvr_test(hud_placement HudPlacementTest.cpp)
blvr_test(flat_screen FlatScreenTest.cpp)
blvr_test(start_thunk StartThunkTest.cpp)
blvr_test(mirror_pace MirrorPaceTest.cpp)
blvr_test(settings_table SettingsTableTest.cpp)
target_compile_definitions(settings_table_test PRIVATE BLVR_ASSETS="${CMAKE_CURRENT_SOURCE_DIR}/../assets")
# The built plugin's settings interface as a menu host uses it: Windows only,
# and only where the tests are told where a built plugin is
# (-DBLVR_PLUGIN=<path to BlacklistVR.asi>).
if(WIN32 AND BLVR_PLUGIN)
	add_executable(plugin_api_test PluginApiTest.cpp)
	target_include_directories(plugin_api_test PRIVATE ../src)
	if(MSVC)
		target_compile_options(plugin_api_test PRIVATE /W4 /permissive-)
	endif()
	add_test(NAME plugin_api COMMAND plugin_api_test "${BLVR_PLUGIN}")
endif()
blvr_test(view_base ViewBaseTest.cpp)
blvr_test(figure_hide FigureHideTest.cpp)
blvr_test(chasm_space ChasmSpaceTest.cpp)
blvr_test(hand_input HandInputTest.cpp)
blvr_test(figure_move FigureMoveTest.cpp)
blvr_test(figure_bones FigureBonesTest.cpp)
blvr_test(figure_arms FigureArmsTest.cpp)
blvr_test(direct_walk DirectWalkTest.cpp)
blvr_test(figure_hands FigureHandsTest.cpp)
blvr_test(hud_pieces HudPiecesTest.cpp)
blvr_test(lean_cover LeanCoverTest.cpp)
blvr_test(punch PunchTest.cpp)
blvr_test(trial_keys TrialKeysTest.cpp)
blvr_test(figure_crouch FigureCrouchTest.cpp)
blvr_test(goggles_gesture GogglesGestureTest.cpp)
blvr_test(figure_near FigureNearTest.cpp)
blvr_test(site_order SiteOrderTest.cpp)
blvr_test(hand_gun HandGunTest.cpp)
blvr_test(menu_pointer MenuPointerTest.cpp)
blvr_test(turn_hold TurnHoldTest.cpp)
blvr_test(armoury ArmouryTest.cpp)
blvr_test(hand_weapon HandWeaponTest.cpp)
blvr_test(settings_turn SettingsTurnTest.cpp)
blvr_test(hud_layer HudLayerTest.cpp)
blvr_test(layer_blend LayerBlendTest.cpp)
blvr_test(layer_stereo LayerStereoTest.cpp)
blvr_test(access_ledger AccessLedgerTest.cpp)
blvr_test(value_search ValueSearchTest.cpp)
blvr_test(game_ammo GameAmmoTest.cpp)
blvr_test(readable ReadableTest.cpp)
blvr_test(gpu_span GpuSpanTest.cpp)
blvr_test(pad_script PadScriptTest.cpp)
blvr_test(shared_by_name SharedByNameTest.cpp)
target_include_directories(pad_script_test PRIVATE ../tools/mock-xinput)
