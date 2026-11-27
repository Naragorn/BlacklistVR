# Status

As of 2026-11-27, 20:20. "Measured" means a harness run named here shows it (the runs
lie under `artifacts/runs/<name>/`). **Nobody has looked at it in a headset yet** - the
session against SteamVR below ran with the headset untracked and in standby.

The work runs on the Windows installation now (docs/harness.md, "On Windows"); the runs
of the morning were made on Linux.

## Works (measured)

- The plugin loads through the Ultimate ASI Loader beside the Fusion Mod and finds its
  sites in `Blacklist_DX11_game.exe`, on Linux (`first-light`) and on Windows
  (`win-first-light`). Tests and plugin build with clang-cl on Linux and with MSVC x86
  on Windows; 23 of 23 tests pass there, the site table among them against both
  executables.
- A VR session against the stand-in runtime: the renderer on the game's thread, the
  game held to the headset's rate, two eye textures submitted every tick, one render
  an eye with the queues flipped by hand, both eyes with one centred frustum and each
  eye submitted as its rectangle of the picture (`stereo-flip`, `centred-1080`).
- **The headset's frame reaches the game world**, in borderless mode
  (`win-vr-mission`: 2986x3020 for the stand-in Beyond, 75 ticks a second, left eye
  2.1 ms, right eye 1.65 ms, the same lighting in both eyes; `win-vr-dreamair`:
  4326x3368 for the stand-in Dream Air). The Windows save stands in the Paladin (the
  hub); a mission has not been run there.
- **Against the real SteamVR** (`win-steamvr-first`, Pimax Dream Air, 4036x3376 an eye
  recommended, 90 Hz): the session starts, the frame is 4326x3368, the compositor
  takes both eyes (Submit answers 0), left eye 2.9 ms, right eye 2.6 ms. SteamVR's log:
  "No base stations seen", "entering standby" - no valid head pose, the runtime paced
  the game at 30 ticks a second.
- The head's yaw, pitch, roll and lean reach the camera (`angles`, the morning's run,
  looked at by eye; with head-gaze aiming the turn and the pitch are measured in
  units, below).
- **The interface on a plane in the room** (`win-hud-plane` of 19:52): the loading
  screen and the Paladin's hint come out as a 16:9 plane in both eyes, whole,
  undistorted, 40 pixels apart between the eyes for 2 m. The Fusion Mod's own hook at
  the same site stays in place and runs first.
- **Head-gaze aiming** (`win-head-aim` of 20:14, a scripted head, the Paladin): the
  game's camera follows the head - 30 degrees left: yaw -5659 for a target of -5669;
  20 degrees up: pitch 3636 for 3641; 40 degrees right and 15 down: 7063..7068 and
  -2725 for 7074 and -2731 - and the body's heading stays (-208 throughout).
- **The mouse turns the body and cannot look up or down** (`win-aim-mouse`): 150 units
  of horizontal look input turned the body from -208 to 3254 and the camera with it;
  150 units of vertical look input left the pitch at 0 (without head-gaze aiming the
  same input took it to -15320, `win-camera-probe`).
- A game window that DXGI reports as occluded no longer stops the eyes' frames
  (`render/PresentPolicy.h`; every run on the hidden desktop).

## Built, not verified

- AER (`[VR] StereoMode=AER`): one eye a tick, the other submitted with its pose
  (`aer-pair`). Its pictures showed a glare with spots that the Stereo runs do not
  show - not explained. Not run since the centred frustum.
- The player's video settings on disk keep the player's own window mode and
  resolutions (`vr/FrameOptions.h`): unit-tested, the writer not seen called in a run.
- The texture bounds' vertical direction (v from the top row): read for overlays in
  Valve's wiki, taken to hold for `Submit`. A picture shifted up or down in the
  headset would mean the opposite.
- A film or a cinematic leaves the camera and the mouse to the game (the
  controller's camera flag, Fusion Fix): not met in a run.
- The DirectX 9 executable: every site found (the interface's among them), nothing
  run.

## Open, in the order planned

1. **A look in the headset**: whether the picture sits right (the bounds' direction),
   the world's scale, comfort, the interface's distance and size. Needs the player and
   a tracked headset.
2. Head-gaze aiming in a mission: aiming a weapon, cover, the scripted cameras. The
   gamepad's stick: a turn it makes with the head still goes into the body, its
   vertical axis is pulled back to the head's pitch by the steering - neither seen
   with a real pad.
3. Pictures that are not the world - loading screens, films: still shown flat over
   the whole frame (`FlatFrame`), larger than an eye sees. They belong on the
   interface's plane.
4. What the game draws over the whole stage on purpose (a fade, the damage overlay)
   now covers the plane only. The game's markers on the world are placed with the
   game's camera and field of view, not the eye's.
5. The mouse in the menus: the frame and the window differ in size.
6. A run beside the current Fusion Fix: it scales the interface's projection where the
   Fusion Mod of 2024 cuts the viewport; the plane's shape follows what stands at the
   site (`vr/HudPlacement.h`, `ShapeFor`) - read in its source, not run.
7. A recenter by gamepad, comfort settings.
8. Measure a heavy scene; decide on single pass from the numbers.

## Not known

- Where the game keeps the camera's direction. Every field found that carries it is
  written anew each tick (`win-camera-sweep`); head-gaze aiming therefore steers
  through look input.
- Why the lighting differs between the eyes with a frustum that is off centre
  (`stereo-flip` against `light-symmetric`). The centred frustum goes around it at
  the price of pixels (37 % more than the eyes' own for the Beyond, 7 % for the Dream
  Air).
- World units to the metre (100 assumed).
- Why a new start of the game ends at once while what is left of an exited one is
  still listed (docs/harness.md).
- Whether SteamVR under Proton takes `Submit_TextureWithPose` with a Direct3D 11
  texture from a 32-bit game (AER needs it).
