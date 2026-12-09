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
rem panel in front of you that follows the head. The laser on a menu is the game's
rem mouse, its trigger the click (judged only with the game's window in front).
rem The controllers play the game as a gamepad: the left stick walks, the right turns,
rem its press crouches, the menu button pauses, B goes back. The right trigger shoots.
rem In first person a pistol hangs at your right hip and the long gun over your right
rem shoulder: reach there, close the grip; the long gun takes the left hand on its
rem foregrip too. The game takes the weapon you draw (its own animation, under half a
rem second) and the trigger fires it along the gun's line. The gun you see is the
rem game's own, drawn in your hand. An empty hand's trigger is "use". Each gun holds
rem the game's rounds. A reload by hand: A throws the magazine out; with no magazine
rem in the gun the pouches show as amber marks, at the chest and the belt's left
rem front; the left hand takes a fresh one there and pushes it into the gun from
rem below; the game reloads with it. A grip squeezed on top of your head is B: cover
rem (in and out); a fast punch forward is X: hand to hand, a takedown by a guard. The
rem game's A (Space on the keyboard: from cover to the next cover, climb, use) is the
rem trigger of a hand that holds nothing, and the left controller's lower button. The
rem log says what Sam is doing ("Figure: state machine 0 is in ...").
rem Keys for the test: F11 marks the log ("Mark 1", "Mark 2" ...) and keeps four
rem pictures of the eyes; F4, F5, F6, F7 turn a trial over at once - the takedown with
rem your own body, Sam's torso, Sam's body, the direct walk (each change is in the log,
rem "Trial:"). Ducking crouches Sam and standing up stands him up again (the runtime's
rem own; it knows Sam's stance now), and the view goes down to his crouched eyes
rem (--ini VR.DuckLowersView=0: it keeps your head's real height). With
rem --ini VR.GogglesGesture=1 the left hand held before the eyes a moment and pulled
rem down switches the goggles; a try that comes to nothing is in the log ("Goggles:").
rem (%* passes the options as typed: cmd splits %2, %3 ... at "=", so --ini A.B=1
rem came to the harness as "--ini A.B" and "1".)
setlocal
if "%~1"=="" (
	echo usage: %~nx0 ^<the framework's target\release folder^> [options of tools\blvr-run-win.py]
	exit /b 2
)
set "PY=%LOCALAPPDATA%\Programs\Python\Python312\python.exe"
if not exist "%PY%" set "PY=python"
"%PY%" "%~dp0..\blvr-run-win.py" --name play-test-chasm --chasm-headset --chasm-lead 25 --window --sound --seconds 7200 --ini Debug.FrameTimes=1 --ini Debug.KeyLog=3000 --ini Debug.AimLog=1 --ini Debug.EyeDumpOnKey=F11 --ini "Debug.TrialKeys=F4:VR.TakedownOwnBody,F5:VR.FigureTorso,F6:VR.FigureBody,F7:VR.DirectWalk" --chasm %*
