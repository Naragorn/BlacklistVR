@echo off
rem As play-test.cmd, but beside a Fusion Fix built from its source in place of the
rem Fusion Mod in your game folder - for a look at BlacklistVR's settings in the game's
rem own menu (pause menu, Settings, Plugins, BlacklistVR). It runs from the harness's
rem copy of the game; your game folder is not touched.
rem
rem   tools\win\play-test-fusionfix.cmd <folder with the built SplinterCellBlacklist.FusionFix.asi>
rem   tools\win\play-test-fusionfix.cmd D:\...\data\SplinterCellBlacklist.FusionFix\src\SYSTEM\scripts --ini VR.HudWidth=60
rem
rem The Fusion Fix starts with its own defaults each time (it keeps its settings in a
rem file of the copy): a frame limit of 60, which BlacklistVR keeps from the headset,
rem and "pause on focus loss" - keep the game's window in front.
setlocal
set "FF=%~1"
if "%FF%"=="" (
	echo usage: %~nx0 ^<folder with the built SplinterCellBlacklist.FusionFix.asi^> [more options for play-test.cmd]
	exit /b 2
)
if not exist "%FF%\SplinterCellBlacklist.FusionFix.asi" (
	echo no SplinterCellBlacklist.FusionFix.asi in %FF%
	exit /b 2
)
rem The headset's frame as a window (the plugin's default): the Fusion Fix makes a
rem borderless frame the monitor's size, whatever is asked for.
set "PY=%LOCALAPPDATA%\Programs\Python\Python312\python.exe"
if not exist "%PY%" set "PY=python"
"%PY%" "%~dp0..\blvr-run-win.py" --name play-test --steamvr --window --sound --seconds 7200 --ini Debug.FrameTimes=1 --ini Debug.CardTimes=1 --ini Debug.KeyLog=3000 --ini Debug.AimLog=1 --without SplinterCellBlacklist.FusionMod.* --file "%FF%\SplinterCellBlacklist.FusionFix.asi" --file "%FF%\SplinterCellBlacklist.FusionFix" %2 %3 %4 %5 %6 %7 %8 %9
