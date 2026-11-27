# Status

As of 2026-11-27, 12:00. "Measured" means a harness run named here shows it (the runs
lie under `artifacts/runs/<name>/`); a run in a headset has not happened yet - nothing
below is seen in one. Work stopped mid-step on that day; "Where the work stopped" says
what to pick up.

## Works (measured in the harness)

- The plugin loads through the Ultimate ASI Loader beside the Fusion Mod, finds its
  sites in `Blacklist_DX11_game.exe` and logs them (`first-light`).
- The harness starts the game headless beside the player's and reaches the mission
  without input in about 70 seconds (`first-light`).
- A VR session against the stand-in runtime: the renderer moved to the game's thread,
  the game held to the headset's 75 Hz, two eye textures submitted every tick.
- One render an eye with the queues flipped by hand (`stereo-flip`): each eye's frame
  holds one view, both pictures show the whole alley. Before it (`vr-first`) two views
  shared a frame and most buildings were missing.
- Both eyes rendered with one centred frustum, each eye submitted as its rectangle of
  the picture (`centred-1080`: a 1920x1080 frame, 128.44 degrees across, the eyes'
  rectangles 917x919 and 920x922 pixels; left eye 2.96 ms, right eye 2.70 ms).
- The head's yaw, pitch, roll and lean reach the camera (`angles`: five dumps, looked
  at by eye at a small size, made with the cut-out frustum of before - the picture
  turns, tilts and shifts the way the head does). Not looked at again with the
  centred frustum, and not measured in angles.
- The frame made for the headset: 2986x3020 for the stand-in Beyond, the eyes'
  rectangles 2563x2568 and 2572x2577 (the headset recommends 2568x2568), the world
  drawn into the whole frame, on a 3200x3200 and on a 1920x1080 virtual display
  (`headset-frame-big`, `headset-frame-1080`, `headset-options`). **Only at the start
  screen** - see below.

## Where the work stopped

The frame made for the headset does not reach the mission yet.

- Measured: with the frame in a window the game stays at "PRESS ANY KEY"
  (`headset-options`, `headset-borderless` - the second is misnamed, it ran in a
  window too). The game is asked for fullscreen every 105 ms.
- Read, the cause: the installed Fusion Mod (2024-10-27, `FullscreenAtStartup=1`, its
  source of 2024-10-28) presses Alt+Enter every 100 ms while the game's window has a
  border, and presses no Enter for the start screen as long as it does that. Alt+Enter
  is the game's own fullscreen toggle (0x01AF2420, from the key handler at 0x01AF5F57).
- Next step: `--ini Debug.FrameMode=2` sets the frame in borderless mode (no border;
  the window is the monitor's size whatever the frame's is). Wired in
  `vr/FrameHooks.cpp`, **never run**. If the mission is reached with it, make it the
  default. If not: the toggle itself is the place (0x01AF2420).
- Then: eye dumps in the mission at 2986x3020, the times of two 9-megapixel eyes, the
  `angles` script and AER again.

## On Windows (2026-11-27, evening)

The work moved to the Windows installation, where the headsets are.

- Measured: the plugin and the tests build with MSVC x86 (Visual Studio 2022 Build
  Tools, `build-msvc`, `build-msvc-tests`); 23 of 23 tests pass, the site table among
  them against both executables of the Windows installation.
- Measured: the plugin loads there beside the Fusion Mod and finds every site at the
  Linux run's addresses (`win-first-light`).
- Built: `tools/blvr-run-win.py`, the harness for Windows (docs/harness.md, "On
  Windows"). Measured with it: the game started from the mirror on a desktop of its
  own, rendered there (10928 frames in `win-first-light`, the start screen), and
  Ubisoft Connect's edition question answered by the run.
- Ubisoft Connect asks for the account's password on the way to the game; the runs
  go around it with 5th-echelon's loader and a CD key in the mirror's `uplay.toml`
  (docs/harness.md, "The loader"; allowed by the player for the mirror).
- **Measured: the headset's frame reaches the game world in borderless mode**
  (`Debug.FrameMode=2`), which is where the work had stopped. `win-vr-mission`:
  2986x3020 for the stand-in Beyond, 75 ticks a second, left eye 2.1 ms, right eye
  1.65 ms, both eyes show the Paladin with the same lighting. `win-vr-dreamair`:
  4326x3368 for the stand-in Dream Air. The Windows save stands in the Paladin (the
  hub), not in the Benghazi alley of the Linux runs.
- **Measured against the real SteamVR** (`win-steamvr-first`, Pimax Dream Air,
  4036x3376 an eye recommended, 90 Hz): the session starts, the frame is 4326x3368,
  the compositor takes both eyes (Submit answers 0), left eye 2.9 ms, right eye 2.6 ms.
  Nobody wore the headset: SteamVR's log says "No base stations seen" and "entering
  standby", the runtime gave no valid head pose and paced the game at 30 ticks a
  second. **What it looks like in the headset is still not known.**
- Measured: a game window DXGI reports as occluded made the game present every frame
  as a test, which the eyes' capture skipped; fixed (`render/PresentPolicy.h`), the
  runs on the hidden desktop show eyes' pictures and the log line.
- Read for the interface (open point 2): `D3DRenderer::RenderHUD` is `0x016DAE60`
  (decompiled); it sets the interface's viewport last at `0x016DB3B7` (x at
  `[ebp-0ACh]`, y `edx`, width `ecx`, height `eax`; the Fusion Fix hooks the same
  instruction), and the renderer's float at `+6AA0h` scales that viewport about the
  frame's middle but blackens the rest of the frame when below 1. Built for it:
  `vr/HudPlacement.h`, where a plane in the room lies in an eye's picture, and a tap
  behind that instruction that gives the viewport the plane's place for the eye being
  rendered (`[VR] Hud`, `HudDistance`, `HudWidth`, `HudLower`). Unit-tested; **not yet
  seen in a run.**

## Built, not verified

- AER (`[VR] StereoMode=AER`): one eye a tick, the other submitted with its pose
  (`aer-pair`: 75 pictures an eye a second, 37-38 of them with a pose). Its pictures
  show a glare with spots all over that the Stereo runs do not show - not explained.
  Not run since the centred frustum.
- The player's video settings on disk keep the player's own window mode and
  resolutions (`vr/FrameOptions.h`, the settings writer hooked): unit-tested, the
  writer not seen called in a run.
- The texture bounds' vertical direction (v from the top row): read for overlays in
  Valve's wiki, taken to hold for `Submit`. A picture shifted up or down in the
  headset would mean the opposite.
- Head-gaze aiming (`[VR] HeadAim`, off): the camera's fields are read in one function
  only; the camera probe has not run.

## Open, in the order planned

1. The headset's frame into the mission (above).
2. The interface: the game draws it as a 16:9 picture in the middle of the frame (seen
   at the start screen). In the mission it lies at the same place of both eyes'
   frames, which is far away and one picture, but its edges fall outside an eye's
   rectangle (the left eye sees u 0..0.86, the right 0.13..1). It has to be drawn
   into the part both eyes see, smaller; films and loading screens likewise or on a
   screen in the room. The game's own markers on the world are placed with the game's
   camera, not the eye's.
3. Head-gaze aiming: run the camera probe (`[Debug] CameraProbeAtSecond`), then turn
   it on.
4. A run beside the current Fusion Fix (its source hooks SetRes, the size check and
   the letterbox itself; in borderless mode it sets the monitor's size).
5. A window or monitor smaller than the frame on Windows: nothing has run there. The
   mouse in the menus when the frame and the window differ in size.
6. A recenter by gamepad, the world scale, comfort.
7. Measure a heavy scene; decide on single pass from the numbers.
8. The DirectX 9 executable: sites found, nothing run.

## Not known

- Why the lighting differs between the eyes with a frustum that is off centre
  (`stereo-flip` against `light-symmetric`; the frame counter is not it:
  `light-noadvance`). Guessed: the lighting reckons positions from depth with a
  centred frustum. The centred frustum goes around it at the price of pixels (37 %
  more than the eyes' own for the Beyond, 7 % for the Dream Air).
- World units to the metre (100 assumed).
- Whether SteamVR under Proton takes `Submit_TextureWithPose` with a Direct3D 11
  texture from a 32-bit game (AER needs it).
