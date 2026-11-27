# The harness

`tools/blvr-run.py` runs Splinter Cell Blacklist with a BlacklistVR build under test,
beside the player's game and without a headset. Linux only so far.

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

## Other sessions

Other sessions measure frame times on this machine. A game run disturbs them. When one
has asked for a quiet machine, send it BUSY before a run and FREE after, and keep the
game closed while it measures.
