# BlacklistVR

VR for Tom Clancy's Splinter Cell Blacklist (2013).

You sit, wear your VR headset and play in full stereo VR with mouse and keyboard or a gamepad as before, just now in VR. The game is drawn once for each eye and your head moves the view. Aiming is meant to follow where you look;. No motion controllers, yet.

**State: early.**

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
| `RecenterKey` | makes where you look "straight ahead" (default F9) |
| `EyeSizedFrame` | 1 draws the picture at your headset's own size |
| `RenderScale` | sharpness against speed: 1 is full size, 0.7 about half the work |
| `WorldUnitsPerMetre` | how large the world feels |

## For developers

- [docs/architecture.md](docs/architecture.md): what the plugin does in a frame.
- [docs/engine.md](docs/engine.md): what is known about the game's engine, with evidence.
- [docs/harness.md](docs/harness.md): running the game headless with a build under test.
- [AGENTS.md](AGENTS.md): rules for working on it, build and test commands.

Licence: GPL-3.0. `openvr_api.dll` is Valve's, BSD-3-Clause.
