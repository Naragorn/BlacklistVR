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
| `Runtime` | `OpenVR`: SteamVR shows the picture. `Chasm`: the [Chasms VR Framework](https://github.com/chasmlol/chasms-vr-framework) does, with a body and hands of your own. Unfinished and for testing: its `rustvr-play.exe` has to run before the game, `blvr_chasm.dll` has to lie beside `BlacklistVR.asi`, and menus and the HUD go with your head |
| `HeadAim` | 1: you aim where you look; mouse and stick move the camera round Sam. 0: the mouse aims as in the flat game |
| `CameraUpDown` | 1: mouse or stick up and down carry the camera higher or lower; the picture stays level. 0: up and down do nothing |
| `Hud` | 1 puts the HUD and the menus on a screen floating in front of you |
| `HudInRoom` | 1: the HUD stands still where you last recentered, like a screen in the room; the crosshair and the marks on people are drawn on it where you look. Where you look past its edge, a small dot shows where a shot goes. 0: the HUD follows your head |
| `HudMarkDepth` | with the HUD standing in the room: 1 shows a mark on a person at that person's distance, so you do not see it twice when you look at them. 0, the default: marks lie flat on the HUD. 1 is still being tested: in the headset it made the HUD harder to read |
| `HudDistance`, `HudWidth`, `HudLower` | that screen: metres away, degrees wide, degrees below straight ahead |
| `MenuScreen` | 1: menus, films and loading screens are shown on a cinema screen that stands still in front of you, where you last recentered; the world goes dark for as long. 2: they stay inside the 3D picture on a plane that keeps its place for small head turns but tilts with your head. 0: they follow your head like the HUD |
| `RecenterKey` | makes where you look "straight ahead" (default F9). The game's window has to have the keyboard |
| `RecenterPad` | the same on a gamepad: two buttons pressed together (default `PadL3+PadR3`, both sticks pressed in). The game still gets the one you press first. `None` turns it off |
| `EyeSizedFrame` | 1 draws the picture at your headset's own size |
| `RenderScale` | sharpness against speed: 1 is full size, 0.7 about half the work |
| `Antialiasing`, `AmbientOcclusion` | the game's own two settings while VR runs, in the game's numbers. The defaults (1 and 0) are the cheap ones: the game's best (5 and 23) took a Pimax Dream Air from 90 to 30 pictures a second. -1 keeps what you set in the game |
| `WorldUnitsPerMetre` | how large the world feels |
| `CameraDistance`, `CameraHeight` | where the picture is taken from: the share of the game camera's distance behind Sam that you keep (1.0 the game's own, 0.5 halfway to him, 0.3 the nearest), and metres up or down |
| `FirstPerson`, `FirstPersonKey` | unfinished, not good to play yet: a view from near Sam's head while you walk and aim (default off; F8 switches it in the game). Sam is not drawn. The view stands at a fixed height over the middle of his body, not at his head. Scenes the game directs keep the game's camera |
| `FirstPersonFigure` | `0`: Sam, his weapons and his gear are not drawn in first person. `1`: they are, and his head is in the way |
| `HandWeapon` | with `Runtime=Chasm` in first person: `1` draws the weapon Sam holds in your hand, and in the holster at your right hip while you hold none. `0`: it is not drawn. Nothing with OpenVR |
| `FirstPersonHeight`, `FirstPersonAhead` | where that view stands: metres from the middle of Sam's body up, and metres ahead of there |

### In the game's own menu

BlacklistVR describes its settings the way ThirteenAG's ASI Settings asks for. A Fusion
Fix that has the "Plugins" entry shows them in the game: pause menu, Settings, Plugins,
BlacklistVR. Most take effect at once; the menu says which need a restart. "Recenter"
is there too.

That entry is in the Fusion Fix's source, not yet in the version you can download
(looked at on 2026-11-28). Until it is released the settings are changed in the file.

With that Fusion Fix, two of its own settings matter in VR:

- Its frame limit (60 by default) would hold the headset to 60 pictures a second.
  BlacklistVR notices and sends fewer pictures to the monitor instead; the headset
  keeps its rate. Setting the limit to 0 gives the monitor every picture back.
- "Pause on focus loss" stops the game when its window is not the one in front.

## For developers

- [docs/architecture.md](docs/architecture.md): what the plugin does in a frame.
- [docs/engine.md](docs/engine.md): what is known about the game's engine, with evidence.
- [docs/harness.md](docs/harness.md): running the game headless with a build under test.
- [AGENTS.md](AGENTS.md): rules for working on it, build and test commands.

Licence: GPL-3.0. `openvr_api.dll` is Valve's, BSD-3-Clause.
