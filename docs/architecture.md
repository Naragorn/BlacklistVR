# Architecture

What BlacklistVR does in a frame, and why it is built this way. The engine facts it
rests on are in [engine.md](engine.md); what works and what is open is in
[status.md](status.md).

## The shape

An ASI plugin (`BlacklistVR.asi`, 32-bit) that the Ultimate ASI Loader puts into the
game before the game's own code runs. It talks OpenVR through `openvr_api.dll` and
changes the game at a handful of code sites, found by byte pattern (`src/game/Sites.h`).
Without a VR runtime it changes nothing.

Decisions, each with its reason:

| Decision | Why |
| --- | --- |
| OpenVR, not OpenXR | The game is 32-bit. Proton builds its OpenVR bridge for 32-bit games and no 32-bit OpenXR one (ValveSoftware/Proton, `vrclient_x64` and the Makefile's wineopenxr rules, read through DeepWiki 2026-11-27); OBVR runs the same way on both systems. |
| DirectX 11 executable first | OpenVR takes Direct3D 11 textures as they are, on Windows and through DXVK under Proton. The DirectX 9 path would need DXVK on Windows too. The site table already finds the sites in both. |
| Stereo by rendering the frame once an eye | The engine renders a view with deferred steps, software occlusion and screen-sized buffers; a frame with one view in it is the case every part of it is made for. Two views in one frame is the split screen's path, with the faults the Fusion Fix lists (missing geometry, shadows, ambient occlusion bands) - measured here too, by accident (engine.md, "a frame late"). |
| The renderer on the game's thread while VR runs | One call then renders and presents a frame, so a tick can render twice with the pose it just read. The game's own option (`[l3d] Threading`), read as false at the place the game reads it. Measured cost in a light scene: 2.8 ms a view. |
| The eye's frustum through the engine's own sub-rectangle | The engine can cut a rectangle out of a camera's frustum (viewport +4F0h). Culling, lighting and everything else derive from that projection, so nothing has to be patched after the fact. |
| Single pass (each draw issued for both eyes) not built | It would need the renderer's shaders and screen-space steps reworked for a double-wide target - the faults the 3D Vision fix for this game could not all remove (helixmod.blogspot.com, 2014: shadows, lights). It would save part of the game thread's 2.8 ms a view and nothing on the graphics card. To be decided by measurement in a heavy scene, not before. |

## One tick

```
main loop
  Tick
    input update                <- tap: head-gaze aiming steers the game's camera to
                                   body + head with look input (vr/HeadAim.h)
    game logic                          aim, animation, camera: the game's own
    client tick -> Repaint -> Draw
      RenderViewport            <- hook: for the player's viewport, with a runtime
        WaitGetPoses                    the head pose for this tick, once
        for each render of the tick's plan (vr/StereoPlan.h: the two eyes, a flush
                                        after them where pictures come a view behind,
                                        or one eye in AER)
          [flip the queues]             before every render but the first
          RenderViewport (the game's)
            SubmitView          <- hook: the view's place and direction become the
                                   eye's, the viewport's projection the centred
                                   frustum; all put back when it returns
              FCameraSceneNode  <- hook: the field of view; the flush sees nothing
            interface, HUD
            RenderFrame         <- hook: run what was queued before (its present
                                   skipped), flip the queues, render
              RenderHUD         <- tap: the interface's viewport becomes the place of
                                   its plane in this eye's picture
              Present           <- hook: copy the back buffer into the texture of the
                                   eye whose view the picture shows; the left eye
                                   also goes to the monitor, sync 0
        Submit both eyes                a picture of an older pose goes with that pose
  end-of-tick function                  the game's own flip, unchanged
```

`src/vr/Director.cpp` is this diagram in code.

### Why the queues are flipped by hand

The engine renders a view one frame after it was submitted: the game side writes
commands, the end of the tick flips the queues, the next RenderFrame runs them. For
the flat game that is a frame of latency. For an eye it would mean the picture shows
the *previous* call's view - the other eye's, or last tick's. So the flip is brought
forward to just before the eye's render, after first running what was queued earlier.
Every command still runs once and in order. The flip before each eye but the first
puts that eye's view on the side the tick's game logic wrote to, so both eyes render
from the same tick's data, and the sides are the same at every tick's start.

### Which picture is which eye's

The picture a render presents is not always the view that render submits: with the
game's antialiasing at 4 or 5 it is the view of the render before (docs/engine.md, "A
view behind"). `vr/StereoPlan.h` decides from the antialiasing in force what a tick
is: the two eyes, each picture the eye's own - or the two eyes and a flush, a third
view that sees nothing and is submitted only to bring the right eye's picture out in
the same tick, each picture going to the eye of the render before. Either way both
eyes are of one tick's world and one head pose. The interface is drawn at once, so
its place is always that of the eye whose picture the render presents.

A VR session holds the game's antialiasing and ambient occlusion at values of its
own (`[VR] Antialiasing`, `AmbientOcclusion`; `vr/FrameOptions.h`): they cost by the
pixel, and a headset's frame has many. The player's own values stay in
videoSettings.ini.

## The head and the camera

`vr/VrMath.h`. The head's pose is taken relative to a reference (its heading and place
at the first valid pose; a recenter key will set it again). The game's camera supplies
the place and the heading that reference stands for; the head adds its turn, its tilt
and its lean, the eye its offset from the head's middle.

The game's own camera pitch is left out of the picture: the horizon stays the room's.

## Aiming where the head looks

`vr/HeadAim.h`, `[VR] HeadAim` (on). The game's camera - and with it the aim, the
crosshair and the way the third-person camera circles the player - is steered to the
body's heading plus the head's direction, each tick before the game's logic.

Steered, not set: where the game keeps the camera's direction has not been found -
every field that carries it is rewritten each tick (docs/engine.md, "The player's
camera"). What turns the camera is look input, so the difference between where the
camera looks and where it should goes in as look input, sized by the gain the game
has shown so far. The picture is rendered from the body's heading plus the head's
full pose and does not wait for that; the aim trails the head by a few ticks.

The player's own look input is caught on its way into the game (`CauseInputEvent`):
the mouse's horizontal axis turns the body, its vertical axis is dropped. Looking up
and down is the head's alone - the comfort rule of this kind of mod. A turn the game
makes with the head still and nothing sent (a stick, a scripted turn) goes into the
body. During a film, without a head pose, or where the player has no camera of their
own, nothing is steered and nothing is caught.

## The interface, and pictures that are not the world

The game draws its interface - the HUD, the menus - flat over the frame. Drawn at the
same place of both eyes' pictures it would sit infinitely far away with its edges
outside what an eye sees. So it gets a place in the room: a plane straight ahead of
the head (`[VR] HudDistance`, `HudWidth`, `HudLower`). For each eye the renderer's
interface viewport becomes the plane's rectangle in that eye's picture
(`vr/HudPlacement.h`); the difference between the eyes puts it at its distance. The
tap is planted only once a runtime runs, so that without a headset the Fusion Mod
finds the site as the game left it.

A frame presented outside the eye render - a loading screen drawn by the loading
thread, a film - is shown to both eyes as it is, flat, and paced by the compositor
(`FlatFrame` in Director.cpp). It is larger than an eye sees; putting it on the
interface's plane is open.

## Module map

| Folder | What |
| --- | --- |
| `src/core` | patterns, detours and taps (byte generation tested apart from installing), the frame-pointer stack walk, the log, the settings |
| `src/game` | the site table, the engine's offsets and value types, the running executable's image |
| `src/platform` | the import-table hook, paths |
| `src/render` | the Direct3D 11 device and Present hook, the eye textures, the bitmap dump |
| `src/vr` | the OpenVR interface mirror and session, the pose and projection arithmetic, the tick plan, the director |
| `src/probe` | reconnaissance: who builds scenes, the view steps, a tape of a few frames |
| `tools` | the harness and its stand-in runtime, the executable readers |
| `tests` | one test program a pure header |
