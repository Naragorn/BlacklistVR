# BlacklistVR

VR for Tom Clancy's Splinter Cell Blacklist (2013).

You sit, wear the headset and play with mouse and keyboard or a gamepad. The game is
drawn once for each eye and your head moves the view. You aim where you look. Mouse
and stick turn the camera round Sam as before; up and down they carry the camera
higher or lower, and the picture stays level. Menus, films and loading screens are
shown on a cinema screen that stands still in front of you. Marks on people and
objectives sit on the things they mark. No motion controllers.

**State: early.** It runs in a headset (Pimax Dream Air, SteamVR) at the display's
rate, in the hub and in a mission. [docs/status.md](docs/status.md) says what works.

## What it needs

- The Steam version of the game, the DirectX 11 executable.
- The Ultimate ASI Loader in `src/SYSTEM` (it comes with ThirteenAG's Fusion Fix, which
  you want anyway: it fixes the crash after half an hour of play).
- SteamVR and a headset. Windows, or Linux with Proton.

## Install

1. Copy `BlacklistVR.asi`, `openvr_api.dll` and `BlacklistVR.ini` into
   `<game>/src/SYSTEM/scripts`.
2. On Linux, set the game's launch options in Steam to
   `WINEDLLOVERRIDES="version=n,b" %command%` (the Fusion Fix needs the same).
3. Start SteamVR, then the game.

To remove it, delete the three files. Without a headset the game runs as before.

## Settings

`BlacklistVR.ini`, beside the plugin:

| Setting | What it does |
| --- | --- |
| `Enabled` | 0 turns the mod off |
| `StereoMode` | `Stereo` draws both eyes every frame. `AER` draws one eye a frame, in turns: half the work, but moving things can look doubled |
| `HeadAim` | 1: you aim where you look; mouse and stick move the camera round Sam. 0: the mouse aims as in the flat game |
| `CameraUpDown` | 1: mouse or stick up and down carry the camera higher or lower; the picture stays level. 0: up and down do nothing |
| `Hud` | 1 puts the HUD and the menus on a screen floating in front of you |
| `HudDistance`, `HudWidth`, `HudLower` | that screen: metres away, degrees wide, degrees below straight ahead |
| `MenuScreen` | 1: menus, films and loading screens are shown on a cinema screen that stands still in front of you, where you last recentered; the world goes dark for as long. 2: they stay inside the 3D picture on a plane that keeps its place for small head turns but tilts with your head. 0: they follow your head like the HUD |
| `RecenterKey` | makes where you look "straight ahead" (default F9). The game's window has to have the keyboard |
| `RecenterPad` | the same on a gamepad: two buttons pressed together (default `PadL3+PadR3`, both sticks pressed in). The game still gets the one you press first. `None` turns it off |
| `EyeSizedFrame` | 1 draws the picture at your headset's own size |
| `RenderScale` | sharpness against speed: 1 is full size, 0.7 about half the work |
| `Antialiasing`, `AmbientOcclusion` | the game's own two settings while VR runs, in the game's numbers. The defaults (1 and 0) are the cheap ones: the game's best (5 and 23) took a Pimax Dream Air from 90 to 30 pictures a second. -1 keeps what you set in the game |
| `WorldUnitsPerMetre` | how large the world feels |

## For developers

- [docs/architecture.md](docs/architecture.md): what the plugin does in a frame.
- [docs/engine.md](docs/engine.md): what is known about the game's engine, with evidence.
- [docs/harness.md](docs/harness.md): running the game headless with a build under test.
- [AGENTS.md](AGENTS.md): rules for working on it, build and test commands.

Licence: GPL-3.0. `openvr_api.dll` is Valve's, BSD-3-Clause.
