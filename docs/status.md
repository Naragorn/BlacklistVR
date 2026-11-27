# Status

As of 2026-11-27, 22:10. "Measured" means a harness run named here shows it (the runs
lie under `artifacts/runs/<name>/`).

**Seen in a headset twice** (the player, Pimax Dream Air). 20:21: a picture, in
stereo, the head moves the view - and the player's own figure seen double; the eyes'
pictures were each the other eye's. 21:14, with that fixed and the game at the
display's rate: "perfect" - the figure single, the picture smooth. Two things said
then, both acted on since and neither seen in a headset yet: F9 did nothing, and
head-gaze aiming is to move the aim, not the camera (below).

The work runs on the Windows installation now (docs/harness.md, "On Windows"); the runs
of the morning were made on Linux.

## Works (measured)

- The plugin loads through the Ultimate ASI Loader beside the Fusion Mod and finds its
  sites in `Blacklist_DX11_game.exe`, on Linux (`first-light`) and on Windows
  (`win-first-light`). Tests and plugin build with clang-cl on Linux and with MSVC x86
  on Windows; 25 of 25 tests pass there, the site table among them against both
  executables.
- A VR session against the stand-in runtime: the renderer on the game's thread, the
  game held to the headset's rate, two eye textures submitted every tick, the queues
  flipped by hand, both eyes with one centred frustum and each eye submitted as its
  rectangle of the picture (`stereo-flip`, `centred-1080`).
- **Each eye gets its own view** (`win-stereo-aa1`, `win-stereo-aa5`,
  `win-steamvr-defaults`): nearer things lie further right in the left eye's picture -
  a far wall 208 pixels apart, the player's figure 223, a near rack 246, for a zero of
  201. Until 20:37 every picture was the other eye's (197, 182, 156): with the game's
  antialiasing at 4 or 5 a picture shows the view of the render before
  (docs/engine.md, "A view behind"). A tick is now two renders, or three with those
  settings, and each picture goes to the eye whose view it shows.
- **90 pictures a second on the Dream Air** (`win-steamvr-defaults` of 21:11: 450
  ticks in 5 s, the graphics card 6.4 ms a stereo frame, every frame shown once). The
  session holds the game's antialiasing at 1 and its ambient occlusion at 0; with the
  player's own 5 and 23 the card needed 26 ms and the compositor showed every frame
  three times - the 30 a second of the headset session.
- **The headset's frame reaches the game world**, in borderless mode
  (`win-vr-mission`: 2986x3020 for the stand-in Beyond, 75 ticks a second, left eye
  2.1 ms, right eye 1.65 ms, the same lighting in both eyes; `win-vr-dreamair`:
  4326x3368 for the stand-in Dream Air). The Windows save stands in the Paladin (the
  hub); a mission has not been run there.
- **Against the real SteamVR** (`win-steamvr-first`, Pimax Dream Air, 4036x3376 an eye
  recommended, 90 Hz): the session starts, the frame is 4326x3368, the compositor
  takes both eyes (Submit answers 0). In the player's session the head's pose reached
  the game and head-gaze aiming followed the real head (`win-steamvr-play`: the camera
  at -1740 for a target of -1741).
- The head's yaw, pitch, roll and lean reach the camera (`angles`, the morning's run,
  looked at by eye; with head-gaze aiming the turn and the pitch are measured in
  units, below).
- **The interface on a plane in the room** (`win-hud-plane` of 19:52): the loading
  screen and the Paladin's hint come out as a 16:9 plane in both eyes, whole,
  undistorted, 40 pixels apart between the eyes for 2 m. The Fusion Mod's own hook at
  the same site stays in place and runs first.
- **Head-gaze aiming moves the aim, not the camera** (`win-gaze-final` of 22:04, a
  scripted head, the Paladin). The game's logic is told where the head looks, and its
  view rotation follows to the unit - 30 degrees left: yaw -5668; 20 degrees up: pitch
  3641; 40 degrees right and 15 down: 7075 and -2731 - while the camera's own heading
  (-207) and place stay as they are: the player's figure is where the mouse put it,
  out of the middle of the picture when the head turns away. Until 21:48 the camera
  itself was steered to the head and circled the player with it.
- **The player walks by the camera** (`win-gaze-walk-camera` of 22:01): one press of a
  key moves the figure 31 units along the camera's heading, with the head straight
  and with it turned 30 degrees. Before, the step went 31 degrees off with the head.
- **The mouse turns the camera and cannot look up or down** (`win-gaze-mouse`): 150
  units of horizontal look input turned the camera from -207 to 3216 and moved it
  round the player; 150 units of vertical look input left the pitch at 0.
- **The recenter key** (`win-recenter`, `win-gaze-final`): F9, posted to the game's
  window while the scripted head is turned 40 degrees right, makes that "straight
  ahead" (reference heading -40.0 degrees). It is taken from the key events the game
  itself gets. Before, it was read from the keyboard's state and did nothing in the
  headset session; why not there is not known - the next session's log says whether
  the game's window had the keyboard and which keys reached the game.
- A game window that DXGI reports as occluded no longer stops the eyes' frames
  (`render/PresentPolicy.h`; every run on the hidden desktop).

## Built, not verified

- AER (`[VR] StereoMode=AER`): one eye a tick, the other submitted with its pose
  (`aer-pair`). Its pictures showed a glare with spots that the Stereo runs do not
  show - not explained. Not run since the centred frustum, nor since the pictures
  were given to the right eyes.
- Loading screens on the interface's plane (`PlaceFlatInterface`): it acts (`win-keys`:
  "the interface's viewport outside an eye's render ... the plane as the head's middle
  sees it"); the picture it gives has not been looked at.
- The window mode of the headset's frame: a window (the default) and borderless both
  reach the world on Windows (`win-frame-window`, `win-vr-mission`); the headset
  sessions ran borderless.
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

1. **A second look in the headset**, now that each eye has its own view and the game
   runs at the display's rate: whether the player's figure is one again, the world's
   scale (the figure's disparity fits 2 m at 100 units to the metre - derived), the
   interface's distance and size, aiming by head. Needs the player.
2. Head-gaze aiming in a mission: **whether the shot goes where the head looks** has
   not been measured - no weapon has been fired in a run. Cover, the scripted cameras.
   The gamepad's stick: its vertical axis is not known to come through the viewport's
   input, where the mouse's is dropped - not seen with a real pad.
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
8. Measure a heavy scene - a mission, not the hub; decide on single pass from the
   numbers. In the hub the game's thread needs 3.5 ms for both eyes and the card
   6.4 ms at the Dream Air's size.

## Not known

- Which of the game's code aims a weapon, and whether it takes the camera's direction
  from what head-gaze aiming answers (docs/engine.md, "The player's camera").
- Why a new start of the game ended once 26 s in with a jump to nowhere (21:31,
  access violation executing 0x39, called from ntdll) right after a run that had
  crashed in the access watch. It did not come again in the fifteen runs since.
- Why the lighting differs between the eyes with a frustum that is off centre
  (`stereo-flip` against `light-symmetric`). The centred frustum goes around it at
  the price of pixels (37 % more than the eyes' own for the Beyond, 7 % for the Dream
  Air).
- World units to the metre (100 assumed).
- Why a new start of the game ends at once while what is left of an exited one is
  still listed (docs/harness.md).
- Whether SteamVR under Proton takes `Submit_TextureWithPose` with a Direct3D 11
  texture from a 32-bit game (AER needs it).
