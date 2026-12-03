@echo off
rem Starts the game with the build under test on the Chasms VR Framework's runtime
rem instead of SteamVR's compositor, on your own desktop and with sound, for a look
rem in the headset. Unfinished: docs/status.md, "The port on the Chasms VR Framework".
rem It runs from the harness's copy of the game (docs/harness.md, "On Windows"), not
rem from your game folder, and ends when you quit the game or after two hours.
rem
rem   tools\win\play-test-chasm.cmd <the framework's target\release folder>
rem   tools\win\play-test-chasm.cmd D:\Modding\BlacklistVR-deps\chasms-vr-framework\target\release --ini VR.FirstPerson=1
rem
rem The framework's runtime (rustvr-play.exe) is started first, on the PC's OpenXR
rem runtime: SteamVR (or another) has to run and the headset has to be tracked, or
rem the game starts flat. It gets 25 seconds before the game. F9 recenters, F8
rem switches first person, where the runtime's own body and hands stand in for Sam.
rem Menus, films and loading screens are a panel in the runtime's own room, the HUD a
rem panel in front of you that follows the head; the laser on a menu moves nothing yet.
rem The controllers play the game as a gamepad: the left stick walks, the right turns,
rem its press crouches, the menu button pauses, B goes back. The right trigger shoots.
rem In first person a pistol hangs at your right hip: reach down, close the grip, and
rem the trigger fires the game's gun along the pistol's line. The pistol you see is
rem the game's own, drawn in your hand. An empty hand's trigger is "use". It holds the
rem game's rounds. A reload by hand: A throws the magazine out, the left hand takes a
rem fresh one from the pouch at the belt's left front and pushes it into the pistol
rem from below; the game reloads with it (run on Linux only so far).
rem (%* passes the options as typed: cmd splits %2, %3 ... at "=", so --ini A.B=1
rem came to the harness as "--ini A.B" and "1".)
setlocal
if "%~1"=="" (
	echo usage: %~nx0 ^<the framework's target\release folder^> [options of tools\blvr-run-win.py]
	exit /b 2
)
set "PY=%LOCALAPPDATA%\Programs\Python\Python312\python.exe"
if not exist "%PY%" set "PY=python"
"%PY%" "%~dp0..\blvr-run-win.py" --name play-test-chasm --chasm-headset --chasm-lead 25 --window --sound --seconds 7200 --ini Debug.FrameTimes=1 --ini Debug.KeyLog=3000 --ini Debug.AimLog=1 --chasm %*
