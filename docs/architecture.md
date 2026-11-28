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
    game logic                          aim, animation, camera: the game's own
    client tick -> Repaint -> Draw
      RenderViewport            <- hook: for the player's viewport, with a runtime
        WaitGetPoses                    the head pose for this tick, once
        for each eye of the tick's plan (vr/StereoPlan.h: both, or one in AER)
          [flip the queues]             before every eye but the first
          RenderViewport (the game's)
            SubmitView          <- hook: the view's place and direction become the
                                   eye's, the viewport's projection the eye's frustum;
                                   all put back when it returns
              FCameraSceneNode  <- hook: the field of view the frustum is cut from
            interface, HUD
            RenderFrame         <- hook: run what was queued before (its present
                                   skipped), flip the queues, render this eye
              Present           <- hook: copy the back buffer into the eye's texture;
                                   the left eye also goes to the monitor, sync 0
        Submit both eyes                AER: the eye not rendered goes again, with the
                                        pose it was rendered with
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

## The head and the camera

`vr/VrMath.h`. The head's pose is taken relative to a reference (its heading and place
at the first valid pose; a recenter key will set it again). The game's camera supplies
the place and the heading that reference stands for; the head adds its turn, its tilt
and its lean, the eye its offset from the head's middle.

The game's own camera pitch is left out: the horizon stays the room's. Until head-gaze
aiming is built, the game's aim (its camera's own pitch and yaw, moved by mouse or
stick) and the head's direction are two things.

## Pictures that are not the world

A frame presented outside the eye render - a loading screen drawn by the loading
thread, a film - is shown to both eyes as it is, flat, and paced by the compositor
(`FlatFrame` in Director.cpp). The interface and the HUD are drawn into each eye's
frame by the game as on the monitor, so they sit at infinity; giving them a place in
the room is open.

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

## State-change audit (2026-11-28)

A code read against the rule set "State changes without glitches or side effects" (claude-md-state-changes.md): every visible state change happens as specified, nothing visible, empty or in a wrong state for even a frame, both eyes always agree, side effects set and fully reset, robust input. Nothing was built or run; each finding says whether it was read, derived or guessed.

| # | Transition | Rule | What happens | Evidence | Label | Suggested fix |
|---|---|---|---|---|---|---|
| 1 | A film or loading screen ends and the world is rendered again, in AER | Both eyes; old state stays until new is ready | A flat frame writes both eye textures. AER then renders one eye a tick and submits the other eye's texture "with its pose". In the first world tick after a film one eye shows the world, the other the film's last frame. | `src/vr/Director.cpp:469-481`, `:252-264`; `src/vr/StereoPlan.h:28-35`, `:51-55` | derived | After a flat frame, render both eyes on the next tick (or drop `hasPicture` for both), whatever the mode. |
| 2 | The player changes window mode or resolution in the game's options during VR | Menu shows the true state | The applied block is rewritten to the headset's frame in a window, and the saved block gets the first choice back. The options screen then shows values the player did not pick, and the pick itself is dropped without a word. Intended ("neither changed nor changeable in one"), but the menu shows a wrong state. | `src/vr/FrameHooks.cpp:58-77`, `:90-104`; `src/vr/FrameOptions.h:14-25`, `:79-97` | derived | Grey out or hide the window and resolution rows while VR runs, or show a notice that VR holds them. |
| 3 | The game's start screen with the headset's frame | No flip-flop between states | The Fusion Mod asks for fullscreen every 100 ms while the window has a border; the game stays at "PRESS ANY KEY". Known blocker. | `docs/status.md`, "Where the work stopped" | read (measured there) | As status.md plans: `Debug.FrameMode=2` (borderless) or the toggle at 0x01AF2420. |
| 4 | Recenter key (F9) | Clean transition | The reference is taken from the next valid pose: the view snaps in one tick, with no fade. Input is edge-triggered and foreground-checked, so no double trigger. | `src/vr/Director.cpp:185-215` | read | A short fade around the snap, if a snap turns out to be uncomfortable in a headset. |

Mapped to the rule file's principles: 1 P4 and the Games/VR note "the same checks for both eyes"; 2 P8 (the menu shows a state the player did not set); 3 P3 (two parties toggle the window mode with no single owner); 4 P5 and the VR note on head-locked snaps; P7 fine for the recenter key.

Not verified: no run, no headset. Finding 1 rests on the order of flat frames and eye ticks read in the code; an AER harness run that goes through a film with an eye dump on the first world tick would show it. Whether the options screen really shows the session's values (2) depends on the menu reading the applied block; not read. None of the rule file's mandatory checks were made: no stress run (low frame rate, reload, key spam, abort midway) and no per-frame state log or frame-by-frame test; until they are, every finding stays open.
