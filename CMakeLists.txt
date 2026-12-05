cmake_minimum_required(VERSION 3.20)

project(BlacklistVR VERSION 0.0.1 LANGUAGES CXX RC)

# BlacklistVR loads into Blacklist_DX11_game.exe / Blacklist_game.exe. Both are
# 32 bit, so the plugin is too.
if(NOT CMAKE_SIZEOF_VOID_P EQUAL 4)
	message(FATAL_ERROR
		"BlacklistVR must be built for x86 (32 bit), found: ${CMAKE_SIZEOF_VOID_P}*8 bit.\n"
		"MSVC:  cmake -A Win32 ...\n"
		"Linux: cmake --toolchain cmake/toolchain-linux-clang-cl.cmake ...")
endif()

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

add_library(BlacklistVR SHARED
	src/Plugin.cpp
	src/core/CodeWriter.cpp
	src/core/EntryDetour.cpp
	src/core/Hook.cpp
	src/core/Log.cpp
	src/core/Readable.cpp
	src/core/Settings.cpp
	src/core/SettingsApi.cpp
	src/core/TapStub.cpp
	src/game/GameImage.cpp
	src/game/TickTap.cpp
	src/platform/GameStart.cpp
	src/platform/ImportHook.cpp
	src/platform/Paths.cpp
	src/probe/AccessWatch.cpp
	src/probe/CameraProbe.cpp
	src/probe/ObjectDump.cpp
	src/probe/PadGate.cpp
	src/probe/SceneProbe.cpp
	src/render/BlendSwap.cpp
	src/render/DeviceHook.cpp
	src/render/EyeTargets.cpp
	src/render/GpuTimer.cpp
	src/render/OpaqueAlpha.cpp
	src/render/SharedByName.cpp
	src/render/TextureCopy.cpp
	src/vr/Director.cpp
	src/vr/EyeDumps.cpp
	src/vr/FrameHooks.cpp
	src/vr/GazeHooks.cpp
	src/vr/Runtime.cpp
	src/vr/RuntimeChasm.cpp
	src/vr/SceneFov.cpp
	src/vr/TickTimes.cpp
	src/vr/DirectWalkGame.cpp
	src/vr/FigureBonesGame.cpp
	src/vr/FigureHideGame.cpp
	src/vr/LeanCoverGame.cpp
	src/vr/PunchGame.cpp
	src/vr/FigureMoveGame.cpp
	src/vr/TrialKeysGame.cpp
	src/vr/FigureCrouchGame.cpp
	src/vr/GogglesGestureGame.cpp
	src/vr/HandInputGame.cpp
	src/vr/GameAmmoGame.cpp
	src/vr/HandWeaponGame.cpp
	src/vr/CameraBlend.cpp
	src/vr/ViewNotes.cpp
	assets/settings/BlacklistVR.rc
)

# The settings' description and its texts are built into the plugin as
# resources (assets/settings/BlacklistVR.rc): a change to one of them is a
# change to the plugin.
set_source_files_properties(assets/settings/BlacklistVR.rc PROPERTIES OBJECT_DEPENDS
	"${CMAKE_SOURCE_DIR}/assets/settings/settings.json;${CMAKE_SOURCE_DIR}/assets/settings/text/en.json;${CMAKE_SOURCE_DIR}/assets/settings/text/de.json")

target_include_directories(BlacklistVR PRIVATE src)

# The version the log opens with. Bump it here and nowhere else.
target_compile_definitions(BlacklistVR PRIVATE BLVR_VERSION_STRING="${PROJECT_VERSION}")

# An ASI plugin is a DLL with another extension: the Ultimate ASI Loader loads
# every .asi in the game's scripts folder.
set_target_properties(BlacklistVR PROPERTIES
	OUTPUT_NAME "BlacklistVR"
	PREFIX ""
	SUFFIX ".asi"
)

if(MSVC)
	# /Oy-: every function keeps its ebp frame. The hooks read the game's
	# frame pointer through their own (core/StackWalk.h), and a crash inside
	# the plugin can be walked.
	target_compile_options(BlacklistVR PRIVATE /W4 /permissive- /Oy-)
	# A linker map beside the plugin, so a crash address inside it can be read
	# back to a function.
	target_link_options(BlacklistVR PRIVATE "/MAP:$<TARGET_FILE_DIR:BlacklistVR>/BlacklistVR.map")
	# The static runtime: no redistributable to ask of a player.
	set_property(TARGET BlacklistVR PROPERTY
		MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")
else()
	target_compile_options(BlacklistVR PRIVATE -Wall -Wextra)
endif()

# xinput1_3.dll for the harness: a gamepad played from a script
# (tools/mock-xinput). In a folder of its own - beside the game's executable
# it stands in XInput's place, and that is where only a harness run puts it.
add_library(xinput_mock SHARED tools/mock-xinput/MockXInput.cpp tools/mock-xinput/xinput_mock.def)
target_include_directories(xinput_mock PRIVATE src tools/mock-xinput)
set_target_properties(xinput_mock PROPERTIES OUTPUT_NAME "xinput1_3" PREFIX "" SUFFIX ".dll"
	RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/mock-xinput"
	LIBRARY_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/mock-xinput")
if(MSVC)
	target_compile_options(xinput_mock PRIVATE /W4 /permissive-)
	set_property(TARGET xinput_mock PROPERTY
		MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")
endif()

# openvr_mock.dll: a stand-in OpenVR runtime for the harness, with no SteamVR
# and no headset behind it (tools/mock-openvr). BlacklistVR loads it only when
# [Debug] OpenVRLibrary names it. Built with the plugin's compiler and
# headers, so its function tables are the ones the plugin calls; never part
# of a release.
add_library(openvr_mock SHARED tools/mock-openvr/MockOpenVR.cpp)
target_include_directories(openvr_mock PRIVATE src tools/mock-openvr)
set_target_properties(openvr_mock PROPERTIES OUTPUT_NAME "openvr_mock" PREFIX "" SUFFIX ".dll")
if(MSVC)
	target_compile_options(openvr_mock PRIVATE /W4 /permissive-)
	set_property(TARGET openvr_mock PROPERTY
		MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")
endif()
