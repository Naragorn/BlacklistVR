# The harness

`tools/blvr-run.py` runs Splinter Cell Blacklist with a BlacklistVR build under test,
beside the player's game and without a headset. `tools/blvr-run-win.py` is its
counterpart on Windows ("On Windows" below).

```
tools/blvr-run.py --name first-light --seconds 90 --ini Debug.SceneProbe=1
tools/blvr-run.py --name stereo --vr --seconds 100 --ini Debug.EyeDumpCount=1 --ini Debug.EyeDumpAtSecond=88
tools/blvr-run.py --name angles --vr --poses tools/poses/angles.txt --seconds 132 \
    --ini Debug.EyeDumpCount=5 --ini Debug.EyeDumpAtSecond=84 --ini Debug.EyeDumpEverySeconds=10
```

## What a run does

1. Takes a slot under `~/.local/share/blvr-harness/slot-<n>` (`--slot`, default 1):
   - `game/`: a mirror of the player's game folder, made anew every run. The 20 GB of
     data are links; the files beside the executables are copies; `src/SYSTEM/scripts`
     is the slot's own and gets the player's other plugins (the Fusion Fix), the build's
     `BlacklistVR.asi` and a `BlacklistVR.ini` written from `--ini Section.Key=Value`.
     `--game-ini Section.Key=Value` changes the mirror's `Blacklist.ini`.
   - `prefix/`: a copy of the player's Proton prefix (with its Ubisoft Connect and its
     sign-in), made once (`--fresh-prefix` copies it again). Wine's audio is off in it,
     so a run is silent.
2. Starts `Blacklist_Launcher.exe -uplay_steam_mode` through the Steam Linux Runtime and
   GE-Proton, inside gamescope's headless backend: nothing on the desktop, no keyboard
   or mouse taken. Steam has to run; Ubisoft Connect signs in with Steam's ticket.
3. Waits for the game's process, lets it run `--seconds`, takes a picture of the game
   window every `--shot-every` seconds (gamescope's screenshot), then ends everything
   that runs in the slot's prefix.
4. Collects into `artifacts/runs/<name>/<time>/`: `BlacklistVR.log`, the pictures,
   `launch.txt`, `proton.log`, and with `--vr` `openvr_mock.log` and the plugin's eye
   dumps as PNGs (`eye-00-L.png`, `eye-00-R.png`, `eye-00-pair.png`).
5. Fails (exit 1) when the plugin's log is missing or lacks an `--expect TEXT`.

The game needs no input to reach the mission: the player's Fusion Fix skips the intro
and the start screen and loads the last checkpoint. That takes about 70 seconds.

## The stand-in headset (`--vr`)

`openvr_mock.dll` (built beside the plugin, `tools/mock-openvr`) is loaded in place of
`openvr_api.dll`. It stands in for the Bigscreen Beyond (`--headset beyond`, the
default: 2568x2568 an eye, 75 Hz, 62 mm) or the Pimax Dream Air (`--headset dreamair`:
4036x3376, 72 Hz, 63 mm), holds the game to the display's rate and counts the pictures
it is given. `--hz` and `--ipd` change the rate and the eye distance.

`--poses FILE` moves the head: lines of `seconds yaw pitch roll x y z`, degrees and
metres, the clock starting when the plugin starts the runtime (about 5 seconds after
the game's start). `tools/poses/` has scripts.

What a stand-in run does not show: anything SteamVR does itself - how the compositor
shows the pictures, reprojection, its timing. A headset run is the only test of those.

## The plugin's debug settings

`[Debug]` in `BlacklistVR.ini`; the harness writes them from `--ini`.

| Key | What |
| --- | --- |
| `SceneProbe=1` | counts who builds camera scenes, the renderer's view steps and presents, with call stacks; changes nothing |
| `TapeFrames=N`, `TapeAtSecond=S` | with the probe: N frames recorded event by event S seconds after the start |
| `EyeDumpCount=N`, `EyeDumpAtSecond=S`, `EyeDumpEverySeconds=E` | both eye textures written as bitmaps N times |
| `EyeCamera=0` | the eyes keep the game's camera (no head, no eye offset) |
| `EyeProjection=0` | the eyes keep the game's projection |
| `OpenVRLibrary=name.dll` | a stand-in runtime beside the plugin |

## On Windows

`tools/blvr-run-win.py` does the same on Windows (Python 3.12, the build in
`build-msvc`). The options are the Linux runner's where they mean the same.

```
python tools/blvr-run-win.py --name stereo --vr --keep-connect --seconds 100 --ini Debug.EyeDumpCount=1 --ini Debug.EyeDumpAtSecond=88
python tools/blvr-run-win.py --name headset --steamvr --window --sound --seconds 900
python tools/blvr-run-win.py --end-connect
```

What differs, each measured on 2026-11-27 unless it says otherwise:

- **A desktop of the run's own** stands in for gamescope: the game is started on the
  desktop `blvr-harness` (`CreateDesktop`), which is on no screen. Nothing shows on the
  player's desktop, no keyboard or mouse is taken, the game cannot put itself in front.
  `--window` runs on the player's desktop instead.
- **The mirror** lies in `<the game's drive>:\blvr-harness\slot-<n>\game`: junctions
  for folders, hard links for large files, copies for the rest. `remove_tree` never
  walks through a link (`tools/test_blvr_win.py`).
- **The player's settings and saves are not in the mirror** on Windows: the game
  writes `Documents\Ubisoft\Blacklist`, the 5th-echelon loader
  `%APPDATA%\5th-Echolon\Saves`, Ubisoft Connect its `savegames\<account>\449`. A run
  reads all three before the start and puts back what it finds changed afterwards (seen:
  `videoSettings.ini` after a `--video` run).
- **Ubisoft Connect is in the way of the start.** The game's loader starts it when it
  does not run, ends the game, and Ubisoft Connect starts the game again - on the
  desktop it was started on. It signs in with Steam's ticket (its log: "Login Type:
  ticket, platform: Steam"; Steam has to run, and the game gets `-uplay_steam_mode`),
  then asks which edition to start when the account has two (answered by the run,
  `--edition`), and may ask for the account's password ("Re-enter your password"):
  that only the player can type, and not on the run's desktop. A run that meets it
  ends with a note and a picture of the dialog. `--keep-connect` leaves a Ubisoft
  Connect the run started running for the next run; `--end-connect` ends it.
- **Keys:** input sent system-wide (the Fusion Mod's `keybd_event` for the start
  screen) does not reach a desktop that is not the input desktop (read: the Fusion
  Mod's source; not yet seen in a run). `--key SECONDS=KEY` posts a key to the game's
  window as messages.
- **Pictures:** a window's picture taken with `PrintWindow` shows Direct3D content as
  black on that desktop; dialogs come out. The eyes' pictures come from the plugin's
  dumps as on Linux.
- **Sound** is off through the mirror's `Blacklist.ini` (`[Engine.GameEngine]
  UseSound=False`; `--sound` leaves it on). Not yet confirmed by a run that reached
  the game.
- The game's window being on no screen makes DXGI answer "occluded"; the plugin keeps
  that from the game while a headset shows the frames (`render/PresentPolicy.h`).

## Other sessions

Other sessions measure frame times on this machine. A game run disturbs them. When one
has asked for a quiet machine, send it BUSY before a run and FREE after, and keep the
game closed while it measures.
