# Status

As of 2026-11-28, 14:30. "Measured" means a harness run named here shows it (the runs
lie under `artifacts/runs/<name>/`).

**Seen in a headset three times** (the player, Pimax Dream Air). 2026-11-27, 20:21: a
picture, in stereo, the head moves the view - and the player's own figure seen double;
the eyes' pictures were each the other eye's. 21:14, with that fixed and the game at
the display's rate: "perfect" - the figure single, the picture smooth; F9 did nothing,
and head-gaze aiming is to move the aim, not the camera. 2026-11-28, 12:43, seven
minutes in a mission with a gamepad (`artifacts/runs/play-test/20261128-124303` in
the work tree): F9 works; the figure turns to where the player looks; mouse and
gamepad as expected; walking fits; the recenter by the two sticks works; cover,
gadgets and marking work; the picture is smooth. Three things said then, all rebuilt
and measured in the harness since (below) and **not yet seen in a headset**:

- the shot still went ahead, not where the laser and the reticle pointed;
- the menus stick to the headset - they are to stand before the player like a cinema
  screen;
- up and down on mouse or stick is to let the camera float up or down, as in Luke
  Ross's mods.

The work runs on the Windows installation now (docs/harness.md, "On Windows"); the runs
of the morning were made on Linux.

## Works (measured)

- The plugin loads through the Ultimate ASI Loader beside the Fusion Mod and finds its
  sites in `Blacklist_DX11_game.exe`, on Linux (`first-light`) and on Windows
  (`win-first-light`). Tests and plugin build with clang-cl on Linux and with MSVC x86
  on Windows; 28 of 28 tests pass there, the site table among them against both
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
- **Head-gaze aiming moves the aim, not the camera** (`win-gaze-aimrot-hub` of
  2026-11-28, a scripted head, the Paladin). The game is told where the head looks -
  its view rotation, the camera actor's rotation and the camera's aim rotation follow
  to a few units: 30 degrees left: yaw -5668; 20 degrees up: pitch 3641 - while the
  camera's own heading (-207) and place stay as they are: the player's figure is where
  the mouse put it, out of the middle of the picture when the head turns away. Until
  2026-11-27, 21:48 the camera itself was steered to the head and circled the player
  with it.
- **A shot goes where the head looks** (a mission, "Standort F"; the head 25 degrees
  left of the camera and 20 down; one shot from the hip with the left mouse button):

  | | The figure turns to | The pictures after the shot |
  | --- | --- | --- |
  | the aim left to the camera (`win-shot-noaim`, `[Debug] GazeSkipsAim=1`) | 17669 - the camera's own heading is 17667 | the figure aims out over the yard |
  | the default (`win-shot-aim`) | 13105 - the gaze is 13116 | the tracer ends and the bullet strikes in the picture's middle |

  What the game aims by is the camera's aim rotation (docs/engine.md, "The player's
  camera"); until 09:04 the gaze reached everything but that.
- **Aiming down the sights** (`win-shot-sights` of 09:34, the right mouse button held
  by the plugin, `[Debug] HoldKey`): the camera goes to its aiming place behind the
  figure's shoulder and stays there with the head turned (heading 17563); the figure
  turns to the gaze at once (13009 for 13012) and stays on it through a shot. Where
  that shot struck is not seen: with the head 25 degrees off the camera the figure
  stands in the picture's middle.
- **The player walks by the camera** (`win-gaze-walk-camera` of 22:01): one press of a
  key moves the figure 31 units along the camera's heading, with the head straight
  and with it turned 30 degrees. Before, the step went 31 degrees off with the head.
- **A shot goes where the head looks also with something before the camera**
  (2026-11-28, 13:26 to 14:11). The game sends a shot to what the camera's aim trace
  struck in the tick, and that trace ran along the camera's own aim (docs/engine.md);
  it now runs along the gaze. Where the place struck lies as seen from the camera:

  | | The gaze | Before (`[Debug] GazeSkipsTrace=1`) | Now |
  | --- | --- | --- | --- |
  | The Paladin, the head 30 degrees left (`win-trace-hub-skip1`, `-skip0`) | -5668 / 0 | -204 / 1348 | -5660 / 0 |
  | the head 20 degrees up | -207 / 3641 | -228 / 1324 | -208 / 3640 |
  | A mission, aiming with the left trigger, the head 25 degrees right and 20 down, one shot by the right trigger (`win-shot-near-skip1`, `-skip0`) | 22114 / -3641 | 17560 / 248 - a building 77 m ahead; nothing strikes where the head looks | 22112 / -3644 - the ground where the head looks; the shot's dust in the picture's middle |
- **The reticle is where the shot goes** (`win-reticle` against `win-sights-right`,
  the same mission, aiming, the left eye's picture at 1000 pixels): the game drew its
  reticle 34 pixels above the picture's middle, where its own aim lies above its
  view; told the viewport's middle instead, it stands in the picture's middle with
  the laser's dot - 4 pixels off - where the aim's trace strikes (22112 / -3644 for
  a gaze of 22114 / -3641).
- **Mouse and stick up and down carry the camera up and down, the picture stays
  level** (`win-updown-1`, the stand-in pad's right stick in the Paladin): the
  camera's pitch goes to 12742 and its place from (-319 199 195) to (-165 234 174),
  then to -15471 and (-147 280 391) - two metres higher - and the eye's pictures keep
  their horizon. With `[VR] CameraUpDown=0` (`win-updown-0`) pitch and place stay as
  they are; sideways the camera turns in both. For the mouse the same hold was
  measured before (`win-pitch-held`, `win-pitch-free`).
- **A menu stands in the room** (`win-menu-screen-1`, the Paladin's map open, the
  head 12 degrees left, 12 right, 10 up): the map's plane moves the other way in the
  eye's picture, with the room behind it, and is as large as before; with
  `[VR] MenuScreen=0` (`win-menu-screen-0`) it keeps its place in the picture
  whatever the head does. When a scene covers the game the interface's manager says
  (docs/engine.md); in the Paladin without the map nothing covers it and the HUD
  goes with the head.
- **The recenter key** (`win-recenter`, `win-gaze-final`): F9, posted to the game's
  window while the scripted head is turned 40 degrees right, makes that "straight
  ahead" (reference heading -40.0 degrees). It is taken from the key events the game
  itself gets. Before, it was read from the keyboard's state and did nothing in the
  headset session; why not there is not known - the next session's log says whether
  the game's window had the keyboard and which keys reached the game.
- **Films and loading screens stand on the interface's plane** (`win-mission-dreamair`
  of 2026-11-28, the stand-in Dream Air, the plane at its default width of 70
  degrees: the film before the mission and the mission's loading screen, each a whole
  16:9 picture in the middle of what an eye sees; the world, where there is one,
  shows around it. With `HudWidth=100` the plane's sides fall outside an eye's
  picture, `win-mission` of 2026-11-27).
- **A mission runs** (`win-shot-aim` and its fellows: from the Paladin through the map,
  the briefing, the loadout, the film and the loading screen into "Standort F", with
  keys alone; docs/harness.md, "Into a mission"). On the game's thread a tick's two
  renders take 6.0 to 6.7 and 3.3 ms there (the stand-ins, 2026-11-28).
- **90 pictures a second in a mission against SteamVR** (the play test of 12:43, the
  Dream Air, 4326x3368, a street mission of the player's own save): 51 of 59
  five-second stretches at 90 ticks a second; a tick's two renders 3.3 and 2.9 ms on
  the game's thread (the middle of the stretches; 5.5 and 4.8 at most) and 3.5 ms
  left waiting for the compositor. Eight stretches fell short (56 to 89 a second,
  the lowest at 228 s and at the game's end); what took the time there the log does
  not say. In the Paladin the same session's first render took 2.2 ms.
- A game window that DXGI reports as occluded no longer stops the eyes' frames
  (`render/PresentPolicy.h`; every run on the hidden desktop).

## Built, not verified

- AER (`[VR] StereoMode=AER`): one eye a tick, the other submitted with its pose
  (`aer-pair`). Its pictures showed a glare with spots that the Stereo runs do not
  show - not explained. Not run since the centred frustum, nor since the pictures
  were given to the right eyes.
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

1. **A fourth look in the headset**: a shot at something near with the head turned
   away from the camera; the reticle's place against where the shot strikes; the
   camera's rise and fall with stick and mouse; a menu as a screen in the room (the
   map, the pause menu, a loading screen). Needs the player.
2. The menu screen's limits: it stays upright when the head tilts, is not a trapezium
   from the side, and comes along once the head has turned some 20 degrees to a side
   (docs/architecture.md). Whether that is enough is the player's to say; a screen the
   runtime draws itself would lift them and needs the interface in a texture of its
   own.
3. **A gamepad** - the sticks, the buttons, the left trigger's aiming, the recenter:
   measured with the harness's stand-in pad and played by the player with a real one
   (docs/engine.md, docs/harness.md). The mark and execute and the cover moves pick
   what is nearest to the reticle on the game's own picture (`0x00DA9279`, read, not
   followed further): the player reports them working.
4. What the game draws over the whole stage on purpose (a fade, the damage overlay)
   now covers the plane only. The game's markers on the world are placed with the
   game's camera and field of view, not the eye's.
5. The mouse in the menus: the frame and the window differ in size.
6. A run beside the current Fusion Fix: it scales the interface's projection where the
   Fusion Mod of 2024 cuts the viewport; the plane's shape follows what stands at the
   site (`vr/HudPlacement.h`, `ShapeFor`) - read in its source, not run.
7. Comfort settings.
8. Single pass: no case for it now. Against SteamVR a mission's two renders take 6.2
   ms of the tick's 11.1 on the game's thread and the tick waits 3.5 ms for the
   compositor (above). What the stretches below 90 a second were short of is not
   known; `[Debug] CardTimes=1` in a play test would say whether it is the card.

## Not known

- What the game's logic reads the camera actor's and the controller's rotation for
  (some thirty times a tick). Both are given the gaze; a shot does not go by them.
- Why the first of a tick's two renders took 4 to 6 ms in the Paladin on 2026-11-28
  where it took 1.9 ms the evening before - in the render's own frame (`[Debug]
  FrameTimes` now says where a render's time goes), the second render unchanged at
  1.4 to 1.9 ms. Not the plugin: the evening's build gives the same 6 ms today
  (`win-times-old-7keys`). Not the game's video options, not the picture for the
  monitor (`win-times-sentinel`, `win-times-spans-0`). What differed: SteamVR ran the
  evening before and the headset was connected - and in the play test of 12:43, with
  SteamVR running again, the first render in the Paladin took 2.2 ms. Guessed: the
  graphics card idles at a lower clock without them, and the first render waits for
  it.
- Why head-gaze aiming stood still for one whole mission run (2026-11-28, 07:48: no
  camera of the player's own was found after the level change). The check that looks
  at the camera object now walks memory regions (`core/Readable.h`) and the log says
  why the gaze does not aim and which step of finding the camera failed; the mission
  runs looked at since have aimed. A camera object lying across two memory regions,
  which the old check would have refused, has not been met since (69 of 69 in one).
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
