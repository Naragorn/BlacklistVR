@echo off
rem Starts the game with the build under test against SteamVR, on your own desktop
rem and with sound, for a look in the headset. It runs from the harness's copy of
rem the game (docs/harness.md, "On Windows"), not from your game folder, and ends
rem when you quit the game or after two hours.
rem
rem   tools\win\play-test.cmd
rem   tools\win\play-test.cmd --ini VR.HudDistance=1.5 --ini VR.HudWidth=60
rem
rem SteamVR has to run and the headset has to be tracked. F9 recenters; the game's
rem window has to be the one in front for it, as for every key (window.txt in the
rem run's folder says whether it was). The log keeps the first keys the game got and,
rem twice a second, where the camera and the gaze look.
setlocal
set "PY=%LOCALAPPDATA%\Programs\Python\Python312\python.exe"
if not exist "%PY%" set "PY=python"
"%PY%" "%~dp0..\blvr-run-win.py" --name play-test --steamvr --window --sound --seconds 7200 --ini Debug.FrameMode=2 --ini Debug.FrameTimes=1 --ini Debug.CardTimes=1 --ini Debug.KeyLog=3000 --ini Debug.AimLog=1 %*
