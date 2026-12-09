# The game's engine

What is known about Splinter Cell Blacklist's engine, as far as BlacklistVR needs it.
Every statement says how it is known:

- **read** - in the disassembly or Ghidra's decompile of the shipped executable;
- **measured** - seen in a run of the game (the run's folder under `artifacts/runs/` is named);
- **Fusion Fix** - in the source of ThirteenAG's fix (`ThirteenAG/WidescreenFixesPack`,
  `source/SplinterCellBlacklist.FusionFix`, commit 97af741 of 2026-11-27);
- **derived** - concluded from the above, not seen directly;
- **unverified** - assumed.

Addresses are `Blacklist_DX11_game.exe`, Steam build 11456152
(SHA-256 `c6b9f330fac1412f19f32a6fd86edb4c66291a6902611e9433b9b0ea659eb4bc`).
`src/game/Sites.h` holds the patterns that find the same sites in `Blacklist_game.exe`
(DirectX 9, SHA-256 `158efc5d0940...`).

## The executables

- Two 32-bit executables in `src/SYSTEM`: `Blacklist_DX11_game.exe` and
  `Blacklist_game.exe` (DirectX 9). `Blacklist_Launcher.exe -uplay_steam_mode` starts
  Ubisoft Connect, which starts one of them (read: Steam's appinfo; measured).
- Not packed: `.text` is 37 MB of plain code. MSVC RTTI is present (6630 class names),
  among them `UGameEngine`, `UViewport`, `UWindowsViewport`, `FCameraSceneNode`,
  `UD3DRenderDevice` - Unreal Engine 2.5 names (read).
- The DirectX 11 executable imports one function from `d3d11.dll`,
  `D3D11CreateDeviceAndSwapChain`, and gets its swap chain from it: 1920x1080 in the
  harness, `DXGI_FORMAT_R8G8B8A8_UNORM`, two buffers, `DXGI_SWAP_EFFECT_DISCARD`
  (measured: `first-light`).
- An ASI loader (`version.dll`, Ultimate ASI Loader) and the Fusion Fix are part of the
  player's installation; under Proton the loader needs `WINEDLLOVERRIDES=version=n,b`.

## One frame

The main loop is `0x0044E5F0` (read). Each pass:

1. `UGameEngine::Tick` (engine vtable +7Ch, `0x00651AB0`). Inside it:
   - the player controller's tick (`0x005BD5F0`) builds a camera scene with the field of
     view widened by 40 degrees and a far plane of 5000 and keeps it in the controller -
     not the picture's camera (read; measured: the `FovNearFar` caller `0x005BD8BE`);
   - the camera code builds a few more scenes for its own reckoning (callers
     `0x00D4CF6D`, `0x00DC6931`);
   - the client's tick (`0x01AF0670`) repaints every viewport: `UWindowsViewport::Repaint`
     (`0x01AF19E0`) calls the engine's Draw (vtable +80h, `0x005BBAB0`).
2. Draw builds the viewport's view (`0x00664A10`: the view actor, and through the
   controller's virtual +54Ch its place and direction) and calls **RenderViewport**
   (`0x00668D10`). Afterwards it builds one more camera scene from the same view only to
   copy three matrices into the viewport (+6D4h), which the game's own reckoning reads.
3. RenderViewport calls **SubmitView** (`0x006687D0`) once for each view: the split
   screen's second viewport (engine +25Ch), the player's own, a third viewport (engine
   +260h) and a list of render-target views (engine +264h). SubmitView builds the camera
   scene (the `Fov2NearFar` constructor, near plane 2, far plane 100000), walks the world
   and queues a "render this view" command (`0x00667990`). RenderViewport then draws the
   interface, and - when the renderer's threading is off - calls **RenderFrame**
   (`0x0161D210`) itself.
4. After the tick the main loop calls `0x0052E360`: it waits for the render job, asks
   the swap chain whether the window is occluded (a Present with `DXGI_PRESENT_TEST`,
   `0x016035A0`), **flips the command queues** (`0x0161CA80`) and, with threading on,
   starts the next render job.

All read in the decompile; the order measured with the probe's tape (`probe-tape`,
`threading-off`).

### The renderer's thread

- `[l3d] Threading` in `Blacklist.ini` (default true) becomes the renderer options' byte
  +1D3h (read: `0x0052B850` reads it, `0x0052B922` stores it; the options are
  `*(*(0x033E7D80) + 8)`).
- Threading on: RenderFrame runs as a job on a second thread (`0x0161D400`); the game
  thread only queues. Measured: `probe-tape` - every view step and the real Present on
  thread 572, the scenes on thread 412.
- Threading off: RenderViewport calls RenderFrame on the game's thread. Measured:
  `threading-off` - Present's call stack is
  `0x01603614 < 0x016D83E7 < 0x006693CF < 0x005BBB2E < 0x01AF1A44 < 0x01AF0703 < 0x00652CF9 < 0x0044EA47`.
  The picture is the same as with threading on (the run's screenshot).

### The frame's command queues: a frame late

- What the game side wants rendered goes into command queues with two sides
  (`0x0161A0F0`, `0x0161A120`; fifteen queues a thread). RenderFrame runs the read side
  (`0x0161D0C0`); a run empties it. `0x0161CA80` flips the sides, `0x0161CAA0` counts
  the frame and trims the buffers (read).
- The flip has one caller, the main loop's end-of-tick function. So **a view is
  rendered one frame after it was submitted**, with threading on or off (derived from
  the code; measured through its consequence below).
- Measured (`vr-first`, `vr-tape`, 2026-11-27): calling RenderViewport twice in one tick
  does not render two frames. The next tick's first RenderFrame finds two views queued
  and prepares and renders both into one frame (view indices 0 and 4), the second finds
  none (no view step between `ViewPoolReset` and `Present`). The picture loses most of
  the level's buildings - the two views share the visibility jobs, which the Fusion Fix
  describes for the split screen (Splitscreen.ixx, "Software occlusion culling").

### A view behind: the picture and the game's antialiasing

With the game's antialiasing at 4 or 5 the picture a render presents shows the view
of the render BEFORE it; with 0, 1, 2, 3 (and 6, 7) it shows the view the render
submits. The interface is drawn at once either way.

- Measured 2026-11-27 with one eye's camera lifted half a metre (`[Debug] EyeMark`)
  and each picture taken as the view its render submitted: the lift shows in the left
  picture with antialiasing 0 to 3, 6, 7 and in the right picture with 4 and 5 (runs
  `win-behind-aa<n>-ao0`, the shift of a far wall between the pictures +37 or -52
  pixels, `tools/win/disparity.ps1 -Vertical`). The game's ambient occlusion changes
  nothing (`win-behind-aa1-ao23`).
- The tape of such a tick (`win-eye-tape`, antialiasing 5) shows the order within a
  render as it should be - the view's command (`Visibility`, 1088 bytes), then
  `PrepareView`, `RenderView`, `Present` - so the lag is not in the command queues.
  Guessed: those two settings work over several frames and show the frame before.
- A render with no view in it moves nothing along (the same tape: the render of what
  was queued before has no view step).
- The consequence before it was found: every eye's picture was the other eye's, and
  the left one a tick old. Nearer things lay further LEFT in the left eye's picture
  (`win-hud-plane`: a far wall 197 pixels apart, the player's figure 182, a near rack
  156, for a zero of 201); after the fix 208, 221 and 249 (`win-stereo-fixed`).
  `vr/StereoPlan.h` has what a tick is made of in each case.

What the two settings cost, measured against SteamVR for a 4326x3368 frame (Pimax
Dream Air, RTX 4090, the Paladin; the compositor's `GetFrameTiming`):

| Antialiasing | Ambient occlusion | Graphics card, a stereo frame | Ticks a second |
| --- | --- | --- | --- |
| 5 | 23 | 26 ms | 30 |
| 5 | 0 | 19.9 ms | 45 |
| 0 | 23 | 10.5 ms | 45 |
| 1 | 0 | 6.4 to 8.5 ms | 90 |
| 0 | 0 | 7.5 ms | 90 |

They lie in the video options block at +148h and +120h (`EngineLayout.h`).

### The view steps on the render side

- RenderFrame resets the render context's view pool (`0x0175D520`), then for each queued
  view prepares it (`0x016DF290`, index set at `0x0174B47E`) and renders it
  (`0x016DF020` -> `0x016DBA90`), then presents (`0x016D83C0` -> `0x016035E0`). One view
  a frame in the Benghazi alley (measured: `probe-tape`).
- The real Present is `swapChain->Present(syncInterval, occluded ? TEST : 0)` with the
  interval at device +12Ch (read: `0x016035E0`).

## The camera scene

`FCameraSceneNode` has four constructors that start alike (`Sites.h`). thiscall,
`(viewport, viewActor, FVector* origin, FRotator* rotation, float fov[, fov2][, near, far])`.
Read in the first (`0x005ACB60`):

| Offset | What |
| --- | --- |
| +0x10 | the viewport |
| +0x20, +0x60, +0xA0, +0xE0 | matrices: world to camera, the rotation, a product, the projection |
| +0x2A0 | the origin |
| +0x2AC | the view direction, `(cos p cos y, cos p sin y, sin p)` from the sine table at `0x0330C5BC` |
| +0x2DC | the view actor |
| +0x2E8 | the rotation: pitch, yaw, roll, 65536 to the turn |
| +0x2F4, +0x304 | the field of view and the second one, degrees, horizontal |
| +0x2F8, +0x2FC | the frame's width and height (viewport +4A0h, +4A4h) |
| +0x300 | the pixel aspect |

The constructors end in the matrix update `0x0058FD70(near, far)`, which builds the
projection with `0x0162B590`:

```
t  = tan(fov / 2)                     fov in degrees, horizontal
sx = 1 / t
sy = (1 / t) * (width * pixelAspect / height)
flag 4 (viewport +4F0h != 0): a rectangle [L, R] x [B, T] cut out of that frustum,
       in fractions of its half extents (viewport +4F4h L, +4F8h R, +4FCh T, +500h B,
       the frame the frustum belongs to at +504h, +508h):
  sx *= 2 / (R - L)      ox = (R + L) / (L - R)
  sy *= 2 / (T - B)      oy = (B + T) / (B - T)
projection (row vectors):  [ sx 0 0 0 ] [ 0 sy 0 0 ] [ ox oy q 1 ] [ 0 0 -near*q 0 ],  q = far / (far - near)
```

Camera space is x right, y up, z forward (read: the axis swap in `0x0058FD70`). The
engine uses the cut rectangle for a clipped third viewport (`0x00668F8E` and on). It is
what gives an eye its asymmetric frustum without touching a matrix: `vr/EyeProjection.h`.

`viewport +520h != 0` widens the field of view by the frame's aspect (`0x008C04A0`).

### An eye's frustum

Measured 2026-11-27: with the cut rectangle giving each eye its own off-centre frustum
the lighting differs between the eyes - a far house front sunlit in the left picture
and in shadow in the right (run `stereo-flip`). With the game's own centred frustum in
both eyes it is the same (`light-symmetric`). Leaving out the frame counter's advance
at the hand flip changes nothing (`light-noadvance`). Why is not known; guessed: the
lighting reckons positions from depth as if the frustum were centred. So the eyes are
rendered with one centred frustum and each eye is a rectangle of the picture
(`vr/EyeProjection.h`); the cut rectangle is not used.

## The frame's size and shape

All read in the decompile and seen in runs of 2026-11-27; the Fusion Fix's `Window.ixx`
and `WidescreenFix.ixx` name the same functions.

- **Video options** are one block of 154h bytes: the window mode at +74h (0 windowed,
  1 exclusive fullscreen, 2 borderless), a width for each mode at +84h and a height at
  +94h. A requested block (`0x0310C478`, set by `0x00669D70`) is applied in the next
  tick (`0x0066FEC0` -> ApplyOptions `0x0066FB10`) and then copied to the applied block
  (`0x0310C320`). The renderer's start (`0x00530A10`) applies the first block.
  `0x0066AF40` writes a block to videoSettings.ini; it has six callers.
- **SetRes** (`0x00A83640`) first lets `0x00A81C00` check the size: for a window it
  puts a size made from the desktop in its place (`0x008E71A0`: 2834x1594 on a
  3200x3200 desktop, 1645x926 on 1920x1080), for borderless the desktop's size
  (`0x008D80B0`). Then the device, then the viewport's resize (`0x01AF3C60`), which
  makes the window as large as the frame (windowed) or as the monitor (borderless).
- **The letterbox** (device virtual +98h, `0x00A804E0`): the world is drawn into a 16:9
  part of a frame of any other shape - 2986x1680 at (0, 670) of a 2986x3020 frame -
  and the viewport's size (+4A0h, +4A4h) is that part's.
- **Alt+Enter** (key handler at `0x01AF5F57`) toggles fullscreen (`0x01AF2420`): from
  a window to fullscreen or borderless, from those to a window, by requesting options.
- The interface is drawn as a 16:9 picture in the middle of the frame whatever the
  letterbox says (seen at the start screen in a 2986x3020 frame) - the Fusion Mod's
  doing, not the game's ("The interface" below).

## The interface

- `D3DRenderer::RenderHUD` is `0x016DAE60` (thiscall, the renderer and a "clear" flag;
  read in the decompile). It takes the frame's size from the renderer, scales it by
  the float at renderer +6AA0h about the frame's middle (below 1 it blackens the rest
  of the frame), sets the interface's viewport and draws the interface's buffers
  (`0x016D95E0`, `0x016D8CC0`).
- The viewport is set for the last time at `0x016DB3B7`..`0x016DB3CC`:
  `SetViewport(device, x, y, width, height, 0.0, 1.0)` (`0x0175DF20`). The Fusion Mod
  and the Fusion Fix hook the first instruction there; BlacklistVR taps the next
  (`Sites.h`, HudViewport).
- **The game stretches its stage (1280x720) over the whole viewport** (measured:
  `win-hud-plane` of 19:47, a viewport of 1816x1836 and the stage 1.75 times too
  high). The 16:9 picture in the middle of a frame of another shape is the Fusion
  Mod's doing: its hook cuts the viewport to 16:9 (read in its source, `ScaleHUD`;
  measured: the viewport arrives as 2986x1679 at (0, 670) of a 2986x3020 frame).
- A plugin that changes the bytes after `0x016DB3B7` before the Fusion Mod has looked
  for its pattern keeps it from its hook (measured: the same run).

- **The interface is drawn in both frames of a render.** With the queues flipped by
  hand a render runs the renderer twice - what was queued before, then the eye's view
  ("The frame's command queues" above) - and `RenderHUD` runs in each. Measured: the
  frame taken at the first of the two held the render before's whole picture, and this
  render's world was drawn after it (`win-hud-room-hub` of 19:09).
- **The renderer draws the frame into a texture of its own**, not into the swap
  chain's back buffer: at the interface's viewport the render target bound is a
  texture of the frame's size and format (2986x3020, R8G8B8A8, render target and shader
  resource), on the device's immediate context (measured: the same run and that of
  19:11; `0x01604460`, which `SetViewport` calls, takes the context from the thread's
  local block at +154h and calls its entry 44, RSSetViewports - read).
- **The interface's blend rules write no alpha.** Measured (`win-hud-room-hub` of
  19:15, `win-fusionfix-hub`): no blending with colours only; source alpha over
  inverse source alpha with colours only; source alpha plus one (added light) with
  colours only. On a frame emptied to transparent the alpha stays clear under the
  letters (`win-hud-room-hub` of 19:11).
- **The pause menu** (Escape in the Paladin): SMI Map, Settings, Extras, Customize
  Gear, Quit to Desktop, Resume Game; Settings lists Difficulty to Restart Story, and
  the Fusion Fix adds Plugins at its end (seen: `win-fusionfix-menu`).

## The interface: marks on the world

What the interface draws on a point of the world - a mark on a person, an objective -
it places through one chain: its world-to-stage step (`0x01A621A0`, sixteen callers)
asks its world-to-viewport step (`0x01A5B0E0`), which asks the camera's actor
(`0x00D61700`, `WorldToViewport`: the camera's kept scene at +7E8h projects the point,
`0x00D4CCE0`), and the answer in the viewport's pixels goes through the
viewport-to-stage step (`0x01A61D50`; the Fusion Fix's `Viewport2Movie`), which
stretches the viewport over the 1280x720 stage where the game's letterbox is off.
Read in the decompiles. The game also decides by that answer whether a thing is on the
screen: with the Paladin's map prompt answered with a place off the stage, the pad's A
no longer opened the map (`win-marks-camera0` of 15:08).

## The game's antialiasing modes

`AntialiasingStrategy` in videoSettings.ini, 0 to 7. The names, derived from the order
of the option's texts in the executable (`0x02C4889C` to `0x02C48924`, last to first)
and fitting what was measured - 4 and 5 are the two modes whose picture shows the view
of the render before, as a temporal mode's would: 0 off, 1 FXAA, 2 MSAA 2x, 3 MSAA 4x,
4 TXAA 2x, 5 TXAA 4x, 6 SSAA 2x2 grid, 7 SSAA 2x2 rotated grid. Not checked against
the game's options menu. What each costs: docs/status.md.

## The interface: what covers the game

The interface's manager works out, when its scenes change, whether a scene that covers
the screen is shown - a menu, a dialog, a loading screen (a shown scene with +211h
set) - and keeps the answer at its +52Ch (`0x01877780`; the store `mov [esi+52Ch], bl`
at `0x01877A40`; one reader, `0x018AC60D`, takes the manager from the global
`0x0344D674`). Read in the decompile; the Fusion Fix reads the same flag in the same
function for its black bars (`WidescreenFix.ixx`, "CoveringScene"). Measured
(`win-menu-screen-1`): set 8 s into the game's start, cleared in the Paladin at 19 s,
set again a second after the map was opened.

## The player's camera

- `GetActorCamera` (`0x00E5C9A0`: controller +6A4h, or null when the controller's byte
  +4Dh is 2) returns the camera's **actor**: it has an actor's place and direction at
  +9Ch and +A8h, the same as the controller's (measured: the camera probe).
- The actor holds the camera object at **+61Ch**; the object names the actor as its
  owner at +1Ch (measured: the probe's search, `win-camera-probe` of 20:01; the Fusion
  Fix calls the object CameraImpl and reads its owner at +1Ch).
- **The camera object keeps its direction at +1530h** - pitch, yaw, roll, engine
  units. Each tick's update (`0x00DC4A90`, from the camera's tick `0x00DC67C0`) starts
  from it: `0x00DAE270` copies it to the rotation it works on (+6Ch), the look input is
  added there, and `0x00D6D810` writes the result back to +1530h before the camera's
  sway is added to +6Ch. +84h holds last tick's +1530h, for the camera's turning speed
  (`0x00D2B520`); the camera's place is at +E0h, three floats. Read in those
  decompiles; measured with the access watch, which lists who writes and reads a
  field in a tick's order (`win-watch-yaw`, `win-watch-1534`, `win-watch-camera-70`,
  `win-watch-E0`).
- An earlier reading took +84h / +88h for the direction and found "no field keeps it":
  they, +6Ch / +70h and the controller's +5D8h / +5DCh are copies, overwritten each
  tick (`win-camera-sweep`, `win-head-aim` of 19:57). +1530h lay beyond what was dumped.
- **The game's logic asks one function where the camera looks**: `CameraRotation`
  (`0x00D1BE90`, on the camera's actor; 55 bytes: the object's +1530h, or zeros). Once a
  tick the player controller asks through its own accessor (`0x00E711D0`, which answers
  with the controller's +5F0h instead while its flag 80h at +560h is set) and writes
  the answer to its view rotation, +5D8h (`0x00E822D5`). Eight other callers
  (`0x01416890` ... `0x014BB540`) have not been read. The camera's own update and the
  renderer do not go through it - they use +6Ch and +E0h.
- **What the game aims by is the camera's aim rotation, +BD8h** (pitch, yaw, roll). The
  camera's update writes it (`0x00D4D585`, in the step called at `0x00DB19D5`); the
  game's logic reads it some four times a tick (`0x00D139F6`, called from `0x0143DB22`)
  and, when the player fires, for as long as the figure turns (`0x00D68627`,
  `0x00D689A7`: 23 ticks). Measured in a mission, the head 25 degrees left of the
  camera and 20 down, one shot from the hip (`win-shot-*` of 2026-11-28):

  | The gaze put into | The figure turns to | |
  | --- | --- | --- |
  | the view rotation (`CameraRotation`'s answer) | 17661 | the camera's own heading is 17667, the gaze 13116 |
  | and the camera actor's rotation | 17661 | `win-shot-gaze` |
  | and the controller's rotation | 17661 | `win-shot-controller` |
  | and the camera's +6Ch, +78h, +84h, +1530h between its ticks | 17665 | `win-shot-incamera` |
  | and the camera's +BD8h between its ticks | **13105** | `win-shot-aimrot`, `win-shot-aim`: the tracer ends and the bullet strikes in the picture's middle |

  How it was found: the object dumps (`tools/objscan.py`, `win-shot-dump`) showed the
  camera's own heading still standing at +BDCh when everything else held the gaze, and
  the access watch (`win-shot-watch2`) showed two readers of it that run only while
  the figure turns.
- **The camera object says what it is doing**: a state at +2Ch with a kind at +8 and a
  mode at +Ch (read in the Fusion Fix's Camera.ixx; measured, `win-closer-state`, the
  log's "Camera:" lines against the pad's script). Kind 8, mode 249: the mission's
  entry over the fence, a shot the game directs - the controller's camera flag
  (+3A4h, bit 2) is not set in it. Kind 2, mode 10: standing and walking. Kind 2,
  mode 11: aiming, from the left trigger's pull to its release. Kind 2, mode 2, and
  mode 3 aiming from it - the same step up by one, 0.22 s after the left trigger's key
  and back 0.32 s after its release, as 10 to 11 (measured, `chasm-linux-gun`, where
  the Linux save's checkpoint has the figure crouched). Mode 2 is NOT the crouch:
  MEASURED (`win-chasm-crouch` of 2026-12-05 16:01) the left stick's press stood the
  crouching Sam up - his eyes from 25 to 66 units over his place - and the camera went
  from its rest to kind 2, mode 2. GUESSED: 2 is at rest, 10 moving, whatever the
  stance. The stance is the pawn's +B24h ("Sam's stance" below). Kind 3, mode 384:
  behind a menu. Kind 4, mode 0 stands between any two others for 0.02 to 0.3 s,
  and after the entry it stays - the camera at rest behind the figure - until the
  stick is pushed (21 s in the run).
- **The player's figure** (the view's actor) has its place at +9Ch as every actor
  has. Measured in the same runs, over the ground: the camera stands 1.82 m from it
  at rest after the entry, 2.2 m walking, 1.96 m standing, 1.34 m aiming. In the
  entry the figure's place does not move while the body climbs the fence 3 to 4 m
  from the camera: the actor's place is not where an animated body is drawn.
- **The figure's body is not drawn on its place's axis, and it leans.** Measured
  (`win-fp-cal`, the view a metre behind the place and 0.6 m above it, the head's
  middle read off the left eye's picture against the picture's own horizon): the
  head's middle is 0.51 m above the place and 0.05 m beside it standing after a
  walk, 0.43 m and 0.08 m aiming, 0.39 m and 0.22 m at rest in a crouch after the
  entry. Ahead of the place (`win-fp`, the view 0.15 m ahead of it, the helmet's
  width in the picture): some 0.4 m walking, standing and aiming, not ahead at rest.
- **The aim's trace does not strike the player's figure.** Measured (`win-fp`,
  aiming, the view behind the figure's head): the trace from there went through the
  head and struck the ground 5.5 m on, at the yaw and pitch it was told (17700,
  -1820 for 17702, -1820).
- **The executable names a head bone, but not where a bone is looked up** (read,
  2026-12-02; corrected the same day): `HeadBone` and `HeadBone_Local` at
  `0x009668D0` belong to a function that describes a structure's properties
  (`sBoneRotationComponent`: HeadBone, NeckBone, UBackBone, LBackBone), not to a
  lookup. A lookup by name exists elsewhere: `0x00B35930` fills fifteen bone indices
  (at its object's +430h) from the mesh instance at +1F0h, with names from a table
  that holds "Head", "Neck", "REye" and "LEye" (through `0x0095AAD0`, `0x0094E080`).
  Where the bones' matrices go to the renderer is not read. No function or string
  for scaling a bone was found.
- **The game can leave an actor out of ONE viewport's views** (read, 2026-12-02;
  `game/Sites.h`, HideActorForViewport; measured the same day, runs
  `win-chasm-mission`: the pawn hidden for the player's viewport is gone from both
  eyes' pictures, two ticks on its node's list holds one entry, the viewport's key,
  and shown again it is back with its shadow).
  - `0x00A2F930(actor, viewport)` hides, `0x00A2F970` shows again (cdecl). Each queues
    a command for the renderer; its function `0x00A2F870` adds the viewport's key to
    a list in the actor's render node, or takes it out (`game/EngineLayout.h`:
    kActorRenderNode, kNodeHiddenFor, kViewportSpecifics, kSpecificsKey).
  - The renderer's gather of a view's nodes (`0x01745620`, the test at `0x01745796`)
    skips a node whose list holds the view's key - before the main lists, the four
    shadow cascades' lists and the list of skeletal shadow casters. So the figure's
    shadow goes with it in that viewport (seen: the broad shadow of third person is
    not there in first person; two thin dark streaks stay on the ground at the
    figure's place, and what casts them is not known).
  - The state lives in the render node and stays until it is taken out. It is not
    read from the actor each frame. A node built anew starts with an empty list
    (derived).
  - The game uses it itself: `0x00DA6B10(pawn, bool)` hides the pawn, its three
    inventory weapons (`0x00D9FEE0`) and their attachments for the pawn's viewport and
    shows a first-person actor in their place (the pawn's +1510h, else +1508h) - its
    own switch to first person, for which part of the game is not read. Three more
    functions call the show function (`0x00E1D290`, `0x01473DF0`, `0x00F00EA0`), and
    the camera's fade of a near figure (`0x00D3A470`) uses the pair when split screen
    is on and the actor's hidden flag otherwise.
  - Views into render targets have viewports of their own (`0x00664A10`) and keep the
    figure (derived).
  - What a pawn carries are actors of their own (measured: with only the pawn hidden
    its rifle and pistol float). The game's switch finds them through the pawn's
    inventory (`game/EngineLayout.h`, kPawnInventory): three weapons, each weapon's
    attachments, and the actors of the equipment of sixteen kinds. In the mission's
    first checkpoint that is 28 objects: three `ABasicWeapon`, fifteen
    `AWeaponUpgrade`, and gadgets (`AGI_Proximity_Shocker_Mine`,
    `AGI_Grenade_Flashbang`, `AGI_Proximity_Mine`, `AGI_Grenade_Frag` ...), two of
    each.
- **Other ways to hide, read and not used.** The actor's hidden flags (actor +68h:
  400h bHidden, 200000h bHideSam; `AActor::SetHidden` `0x008BA530`, the console's
  `HIDE_SAM` at `0x00D01A2A`) hide in every view, and the pawn's own SetHidden
  (`0x00C726C0`) also tells a manager and flips a pawn flag - game logic of unknown
  reach. A mesh's sections can be hidden one by one (`0x00A69350(actor, material
  index, hide)`, node +F4h a bit a section; the game's `UESEQJobShowSection` and
  `UESEQJobShowSectionByMaterial` use it), in every view; whether Sam's head or
  helmet is a section of its own is not known - a run that logs the mesh's material
  names would say.
- **A shot goes to what the camera's aim trace struck, when it struck something.**
  Once in the camera's tick, after the aim rotation is worked out, `0x00D8EF50`
  (`AimTrace`, on the camera object) traces a line from the camera's place along the
  aim rotation as far as the weapon reaches (`0x00D81180`) and keeps what it struck in
  five records of 48h bytes in the camera's actor (+624h, +66Ch, +6B4h, +6FCh, +744h;
  a record's +4 is the actor struck, +8 the place, or the line's end with nothing
  struck). The game's aim point (`0x00D685A0`, asked when the player fires:
  `0x014FE160` -> `0x00D6F3F0`) is the place in the second record when its actor is
  set, and only otherwise the camera's place plus the aim rotation's direction times
  the range. Read in the decompiles. So the gaze in the aim rotation between the
  ticks moved a shot in the open, and one with a wall or a person before the camera
  went where the camera looked - what the play test of 2026-11-28 showed. Measured
  (where the place struck lies as seen from the camera, heading / pitch in units):

  | | The gaze | The trace by the camera's own aim | The trace by the gaze |
  | --- | --- | --- | --- |
  | The Paladin, the head straight | -207 / 0 | -200 / 1324 | -232 / 0 |
  | the head 30 degrees left | -5668 / 0 | -204 / 1348 | -5660 / 0 |
  | the head 20 degrees up | -207 / 3641 | -228 / 1324 | -208 / 3640 |
  | A mission, aiming, the head 25 degrees right and 20 down | 22114 / -3641 | 17560 / 248: a building 77 m ahead; no mark where the head looks | 22112 / -3644: the ground there; the shot's dust in the picture's middle |

  (`win-trace-hub-skip1`, `-skip0`; `win-shot-near-skip1`, `-skip0`.) The camera's own
  aim lies above its level view - 1324 units in the Paladin, 870 while aiming: the
  reticle's place.
- **The reticle and the aim rotation.** The camera mode gives the reticle's place as a
  fraction of the viewport (camera +BC0h, from the mode's virtual +58h), the camera
  keeps it in pixels at +BCCh (`0x00D4D3B0`), and the aim rotation is the working
  rotation (+6Ch) turned to where that point of the picture lies (`0x00D4D540` ->
  `0x00D4CE90`). `0x00D4CB80` (`ReticlePlace`) hands the place to the interface,
  which draws the reticle there, and to the camera's choice of what is nearest to it
  (`0x00DA9587`). Read; the Fusion Fix hooks the same function ("the shots go
  there"). Measured: answered with the viewport's middle, the reticle is drawn in
  the middle of the interface's plane (`win-reticle`; 34 pixels higher of 1000
  without, `win-sights-right`).
- **The camera's tick** (`0x00DC67C0`, on the camera's actor; one caller, the
  controller's view function `0x00E5C460`, which then hands the actor's place and
  rotation to the renderer) runs the update and with it fills, from the camera's own
  rotation: the aim rotation; the actor's rotation (`0x005ED53E`, called from
  `0x00D60CCC`); the controller's rotation (the same write, called from `0x00D60D15`).
  The game's logic reads the actor's rotation some two dozen times a tick
  (`0x004F0D18`, called from `0x00E70B3B`) and the controller's some six times (called
  from `0x008E25E7`); what for is not known.
- **The player's look input reaches the camera at +470h / +474h** (sideways, up and
  down): the camera's look update fills the two floats from the input's axes and
  shapes them (`0x00D8E190`), and `CameraLook` (`0x00DA4030`) hands them to the camera
  mode, which turns the rotation at +6Ch by them. Measured for the mouse: with +474h
  set to zero where `CameraLook` begins, 150 units of vertical look input leave the
  pitch at 0; without, they take it to -4313 (`win-pitch-held`, `win-pitch-free`).
- **A gamepad** is read in the viewport's input update (`0x01AF2880`): `XInputGetState`
  (imported by ordinal 2 from `XINPUT1_3.dll`), then `JoyAxis` (`0x008BE2E0`: viewport,
  input, key, value, seconds) for the keys E0h, E1h (left stick), E2h, E9h (right
  stick; E9h up and down, negated) and E3h, E8h (triggers) - not `CauseInputEvent`.
  The left trigger is E8h (measured: the stand-in pad's left trigger pulled through,
  the game got E8h with 1.0 a tick, `win-closer-state`), which leaves E3h for the
  right (derived).
  Only for a pad that DirectInput has listed as an XInput device (`0x01AF24E0`); read
  in the decompiles. Measured: a stand-in `xinput1_3.dll` alone is never asked
  (`win-shot` of 22:54); it is asked once three things of the game's say that pad 0
  is there - its DirectInput device (any object that answers as one), its mark "an
  XInput pad", and the pad the game plays with (`game/Sites.h`, PadGate;
  `probe/PadGate.h`; run `win-pad-sticks` of 2026-11-28).
- **A stick's look input comes through +474h as the mouse's does.** Measured with the
  stand-in pad: the right stick up and then down takes the camera's pitch to 12741
  and -15471 with the input let through (`win-pad-sticks-pitch1`), and leaves it at
  0 with +474h set to zero (`win-pad-sticks-pitch0`); sideways it turns the camera,
  and the left stick walks the player, in both.
- **A pad's buttons and triggers reach the game as key events**, through
  `CauseInputEvent` like the keyboard's, with numbers of their own: A C8h, B C9h, X
  CAh, Y CBh, left and right shoulder CCh, CDh, Back CEh, Start CFh, the sticks
  pressed in D0h (left), D1h (right), the right trigger D2h, the left D3h, the
  directional pad up D4h, right D5h, down D6h, left D7h (measured: each pressed in
  turn, 16 presses for 16 buttons, `win-pad-buttons`; `core/KeyNames.h` has them as
  names).
- **What the pad's buttons do.** Read in two guides that agree (GameFAQs' walkthrough,
  "taken directly from in-game materials",
  https://gamefaqs.gamespot.com/xbox360/614208-tom-clancys-splinter-cell-blacklist/faqs/67712,
  and Eurogamer.pl's table of the controls): the left trigger aims, the right shoots;
  the left shoulder uses the gadget, the right marks; the left stick pressed crouches,
  the right reloads; A uses, climbs and - held - sprints; B takes cover; X is hand to
  hand; Y executes; the directional pad: up the goggles, right the pistol, down the
  other weapon, left the special weapon; Back whistles, Start pauses. Measured of
  these, with key events given through `CauseInputEvent` and no pad there
  (`win-chasm-hands`, 2026-12-02, 19:42 and 19:53): the right trigger pressed six
  times took the magazine's count from 19 to 13; Start opened the pause menu and B
  closed it; the left stick's press took the camera's mode from 10 to 2 (the figure's
  pose was not read then; mode 2 is no crouch, above); the right stick's press (reload)
  showed nothing a run could read. The left stick's press over the stance: measured in
  `win-chasm-crouch` of 2026-12-05 (Sam's eyes and the pawn's +B24h). The others are
  read only.
- **The input update lets go of keys nobody holds.** The viewport's input update
  (`0x01AF2880`) keeps a table of 256 marks on its stack, "this key is a pad's or the
  mouse's": the pad's dispatcher (`0x01AF2790`, which sends C8h..D7h as presses and
  releases by the pad's buttons against the input's key-down bytes at +3434h) sets
  them, and only runs with a pad there. The update ends with a loop over the keys 0
  to FEh (`0x01AF3A20` to `0x01AF3A99`): a key without a mark whose byte at +3434h is
  set and that `GetKeyState` says is up gets a release through the viewport's virtual
  +78h, `CauseInputEvent`. Read in the decompiles of both functions. So a pad key
  given through `CauseInputEvent` without a pad is up again within the tick.
  Measured (`win-chasm-gun-trace`, 2026-12-02, 21:35): with the right trigger's key
  given for a shot the game's own release of D2h comes through the hook in every tick
  (16 ms apart) until the plugin's own release. Measured with the left trigger's key
  D3h and its axis E8h held 4.7 s: the camera stays at rest (kind 4, mode 0;
  `win-chasm-gun` of 20:32 and 20:42) or in its walking state (kind 2, mode 10; 21:00
  and 21:13), where a stand-in pad's left trigger takes it to mode 11 within 0.1 s
  (`win-closer-state`); with the game's release kept from it the camera goes to mode
  11 0.22 s after the key and back to mode 10 0.32 s after its release (21:35). A
  press alone does its work without that - a shot, the pause menu, the stick's press.
  Whether the axis E8h is needed for the aim beside the key is not measured.
- **The camera leaves its rest about 1.4 s after the stick is pushed** (kind 4, mode 0
  to kind 2, mode 10: 1.40 s and 1.43 s in `win-chasm-hands`, 1.39 s in
  `win-chasm-gun` of 21:00). A push of 1.0 s walked the figure 154 units and left the
  camera at rest (`win-chasm-gun` of 20:51).
- **The stick's axes are taken without a pad there.** `JoyAxis` called at the tick's
  start for E1h with 1.0 walked the figure 693 units in 3.0 s along the camera's
  heading, and 409 units in 2.0 s; in those runs the game's own input update sent no
  pad axis at all (the hook on `JoyAxis` counted only the values given). Whether 1.0
  is the stick's whole push is not measured (the game's own scaling is read, its
  constants are not). Not measured: a pad there whose own value at rest goes in the
  same tick.
- **The camera's working heading takes a turn from outside.** 8192 added to the yaw at
  +6Ch where `CameraLook` begins took the camera's heading from 17667 to 25859, and it
  stood at 25866 half a minute later; -8192 took it back to 17674. Following the
  figure in the mission, with the figure drawn and with it hidden (`win-chasm-hands`,
  19:42). Not tried: aiming, cover, a shot the game directs.
- **In a blend the camera takes no turn from outside.** The camera's state at +2Ch is a
  `CameraEntity` (RTTI); its kind at +8 is 2 for the figure's own camera (`_Mode`,
  `_FollowCam`), 3 `_NewFixed`, 4 **`_Blender`**, 8 `_NewCinematic` and others. The
  update (`0x00DC2090`) makes a blend for every change of state and swaps it for the
  state it blends to (+2C8h) once it says it is done: progress +2D0h at 0.999 or more
  (`0x00D0ED50`). The blend's look (`0x00D42010`) gives the state it comes from, turned
  towards the next by its share +2D4h; at rest that share grows only with the figure's
  movement or the look input (`0x00D40C90`), so at rest the heading of the state before
  stands, and a turn added to +6Ch is written over in the next tick. READ in Ghidra's
  decompiles, 2026-12-04. MEASURED: run play-test-chasm of 2026-12-03, eight turns lost
  at rest; run win-chasm-fixes of 2026-12-04, 09:31, with the blend ended by setting
  +2D0h and +2D4h to 1 (what the blend's constructor `0x00D71910` does for one of no
  length) the next tick's state was kind 2, mode 10, and the turn held.
- **The menu's cursor** is two floats on the viewport, +3Ch and +40h, in its pixels: the
  window procedure (`0x01AF55C0`) writes the system's cursor there on WM_MOUSEMOVE while
  the menus have the mouse, and the interface turns it into its 1280x720 stage by the
  viewport's size (`0x018F2040`); the button is the key 01h through CauseInputEvent.
  READ; the Fusion Fix's IsMenuCursor reads the same fields. MEASURED (win-chasm-fixes,
  09:41): written there from the runtime's laser, with the button pressed on "Resume
  game", the game did not resume - not yet known why.
- **The weapons by category**: the inventory's slots +50h, +54h, +58h hold the weapons
  of the categories 1 (two-handed, the engine's "Alternate"), 2 (the pistol, "Primary")
  and 3 (the special weapon), as EquipAlternate, EquipPrimary and EquipSpecial name them
  (READ: `0x014EAC20`, the getter `0x00D157E0`); `0x00E93B50` (cdecl: pawn, category)
  asks for one - the directional pad's way without its toggle (a second press of the
  long gun's key cycles its fire mode, `0x00EEA2D0`). MEASURED (win-chasm-fixes, 09:41,
  `[Debug] WeaponLog`): three ABasicWeapon in the slots, the second in the hand.
- **The game presses a key anew at every input update while it has not seen it go
  down**, and sends no release for it: with a press kept from the game, the same
  press came 37 times in the half second the button was held, and nothing when it
  was let go (`win-pad-recenter`). Whoever swallows a press has to tell the key's
  release from the presses stopping (`core/KeyNames.h`, KeyChord).
- **With a pad there the game asks for the pad's buttons** where it asks for keys
  without one: "SMI benutzen" at the Paladin's map shows the pad's A and does not
  take Space (seen: `win-pad-way`). The menus still take Enter and Escape.
- **Which way the player walks** is reckoned in `MoveDirection` (`0x00E71240`, a
  virtual of the controller): the keys' or the stick's direction turned by the
  camera's heading, once from `CameraRotation`'s answer (to +578h) and once from the
  view yaw +5DCh (to +5CCh). Measured: one press of a key moved the player 31 units
  along the camera's heading; with the head turned 30 degrees and the gaze told to
  this function, 31 degrees off it (`win-gaze-walk`); with both of its sources the
  camera's own again, along the camera's heading (`win-gaze-walk-camera` of 22:01).
- **Look input turns the camera**: an axis event on `IK_MouseX` (0xE4) or `IK_MouseY`
  (0xE5) through `UWindowsViewport::CauseInputEvent` (the viewport's virtual +78h,
  action 6, with the viewport's input object at +58h). Measured: 150 units of X turned
  the yaw by 3423 units and moved the camera's place round the player
  (`win-gaze-mouse`); a positive Y looks down, to a limit of -15321
  (`win-camera-probe`).
- **Keys** come the same way: a press is action 1, a release action 5, the key's number
  Windows' virtual-key code (measured for Enter, F9 and S posted to the window as
  `WM_KEYDOWN` / `WM_KEYUP`, `win-keys`). A key that is only posted is released by the
  game itself within a tick (`win-gaze-walk`: action 5 a millisecond after action 1,
  and again at the posted release) - guessed: the input update compares its keys with
  the keyboard's real state, as Unreal Engine 2 does.

The rotation's sense is **read for pitch and yaw** (the direction above) and
**unverified for roll**: `vr/VrMath.h` assumes Unreal's rotation matrix (a positive roll
is clockwise as the viewer sees it). To be settled with a tilted head in the harness.

## The weapon in the figure's hand

A weapon the figure carries is an actor (`ABasicWeapon`) with an animation model of
its own (`CSCAnimModel`), and that model hangs on a bone of the figure's model: the
model's attach record (model +AF8h) holds the mode (1: attached), the parent's model,
the bone's index in it and an offset. The pawn's +4B8h is the item in the hand; its
inventory (+1410h) holds the three weapons (+50h) and the chosen slot (+32h, from 1).
What is on a weapon - silencer, sight, laser - are actors too (`AWeaponUpgrade`),
placed from the weapon. Offsets in `game/EngineLayout.h`.

- **Where its root comes from.** The root bone of an attached model is worked out by
  one function (`AttachedRoot`, `game/Sites.h`, 0x01CE0390): from the parent's bone in
  the world and the attach's offset to a quaternion, a place and a scale. The model's
  evaluation (0x00967B60) then writes the weapon actor's place and rotation from that
  root, and the skinned mesh is drawn from the bones under it. Read in the
  disassembly and the decompiles.
- **Measured** (runs `win-chasm-weapon-hand`, 2026-12-02, the mission, DirectX 11): the
  pistol in the hand is the inventory's slot 2 and hangs on the figure's model at bone
  29, offset (6.07 -2.87 -0.10); the other two weapons at bones 55 and 60. The place
  `AttachedRoot` gives for it is the place the weapon's actor has, to a tenth of a
  unit. Its quaternion is x, y, z, w of the matrix whose columns are the actor's
  forward, right and up: 99 pairs of root and actor rotation agree, a standing weapon
  to four places (pitch -2600 yaw 26884 roll 773 with -0.1296 -0.0007 0.9537 0.2715).
  With the figure aiming the actor's yaw is the camera's (17555 against 17667) and its
  pitch near none: the barrel lies along the model's x.
- **Who asks, and when.** Five calls a tick for the weapon in the hand, from three
  places (0x01D7FD6B twice, 0x01D8228E, 0x009785D9 twice), all after the tick's start
  and before its renders, **none on the game's thread** - the models are worked out by
  other threads. The first two places get the place at the figure's hand; the last
  gets what the earlier ones were given (a root written into their result comes back
  as the game's own answer there). Not read how. While a film plays or a level starts
  the weapon hangs on bone 0 with no offset, and one call comes from 0x01CE054D on
  the game's thread.
- **A root written into the result is taken**: the weapon's actor has that place and
  that rotation in the same tick, the weapon is drawn there, and what is on it comes
  with it - the laser's line starts at the weapon (the captures of the same runs).
- Not known: the DirectX 9 executable beyond its pattern; whether a shot's bullet and
  its flash start at the weapon's actor (they would then start at the moved weapon);
  what else reads the hand's bone for the weapon.

### What is on a weapon, and the mesh of a weapon in a drawn body's hand

Read in the DirectX 11 executable and measured in runs `win-chasm-parts` (2026-12-09).

- A sight, a laser or a silencer is an actor of its own (`AWeaponUpgrade`) with a model
  (`CAttachementAnimModel`, vtable 0x029F7DEC, at `[actor+1F8h]+60h`) that hangs on the
  weapon's model with an offset `ABasicWeapon::AttachUpgrades` (0x00E08470) bakes. **Read.**
- Its place is worked out twice a tick. The upgrade model's update (0x009783E0, an
  animation job) rebuilds the chain root - hand from the figure's local pose
  (0x01CDF020), asks `AttachedRoot` for the weapon (the caller 0x009785D4 - the third
  caller of the table above) and for itself (0x009786BD), and moves the actor. The
  weapon model's evaluation (0x00967B60) goes through the weapon's virtual +D4h
  (0x00DE60D0) to +748h (0x00DFD120) for each upgrade. The upgrade's own tick
  (0x00E40E90) places nothing. **Read.**
- So the parts follow the root the plugin hands `AttachedRoot` for the weapon. **Measured**
  (run of 23:05, `[VR] FigureBody=1`): the weapon's actor and its first upgrade stood at
  the runtime's gun, level.
- The weapon's own mesh, once Sam's body is drawn, does not: the model's update
  (`CSCAnimModel`, 0x00996B20) hands `AttachedRoot` a copy of the attach record's
  offset, not the record's floats, and the plugin knew the weapon by the record's
  address. **Measured**: in the run of 23:05 the pistol's mesh hung barrel down in Sam's
  posed hand while sight and silencer stood level a hand's width away
  (`pistol-level.png`, `pistol-pitched.png`); with a copy known by its numbers
  (`vr/HandWeapon.h`, `IsWeaponOffset`; 4 such calls a tick) the run of 23:15 has the
  pistol at the runtime's gun with its parts on it, level, pitched and rolled, and moving.
- With the hidden figure (no `FigureBody`) the address alone was enough (runs of
  2026-12-02). Why the copy only matters with the body drawn: **not known**.

### A weapon's ammunition

A weapon keeps its rounds in an object of its own, its ammunition holder (weapon
+748h). The holder has an entry of three words for each kind of ammunition the weapon
takes - the kind's key, the rounds in the magazine, the rounds in reserve - and a
pointer to the kind that is loaded; the game finds the loaded kind's entry by its key.
Offsets in `game/EngineLayout.h`, the clip size's function in `game/Sites.h`
(`ClipSize`).

- **Read** in the disassembly (DirectX 11, 2026-12-03). The getters: the rounds in the
  gun are the entry's +4 and one more while the holder's flag bit 5 is set
  (0x00E005F0); the reserve is the entry's +8 (0x00E07F80, on the weapon). The setters
  clamp to the clip size (0x00E00640) and to the clip size times a count of magazines
  (0x00E0B930). The scripted job that sets a weapon's ammunition
  (`UEPLSEQJobWeaponSetAmmo`) names its two numbers `AmmoInClip` and
  `AmmoInInventory` and hands them to those two setters. The console's `INFAMMO` sets
  a bit of the controller that the holder reads as infinite ammunition (0x00DFF580).
- **The round in the chamber** (read). A shot takes a round from the magazine while
  it has one, else the one more (0x00E0ABE0 clears the bit when the magazine was
  already empty). The reload (0x00E374F0) sets the bit when rounds are left in the gun
  - except for three kinds of weapon, a flag of the weapon's, and game modes 6 to 10
  (0x008B5E60) - and tops the magazine up from the reserve (0x00E15030). A reload with
  rounds left then holds a full magazine and one more: the round in the chamber. A
  reload of an empty gun fills the magazine alone.
- **Measured** (run `chasm-linux-ammo` of 15:41, 2026-12-03, object dumps): memory
  that lay after the weapon held `{0x128BE, 12, 23}` and went 12, 9, 7 over five shots
  and 12, 18 with the reload.
- **Measured through the path** (run `chasm-linux-game-ammo` of 17:28, the plugin
  reading it each tick): the weapon in the hand is an `ABasicWeapon`, its holder a
  `UWeaponFiringComponent` that points back at it. At the mission's start the pistol
  has 12 in the magazine, the bit set, 23 in reserve, and the game's `ClipSize` gives
  12. Five shots take the magazine to 7 with the bit kept. The game's reload (the
  right stick's press, tapped) makes it 12 with the bit and 18 in reserve. So the
  pistol holds 13 when full: 12 in the magazine and one in the chamber.
- **Measured: the reload of an empty gun, and the game's own** (runs
  `chasm-linux-hand-reload` of 18:24, 18:29, 19:56 and 20:05, the plugin pressing the
  reload key for a magazine seated by the runtime's hand). With rounds left the key makes 7,
  the bit and 23 into 12, the bit and 18, 1.5 s after it. Shot empty - the 13th shot
  leaves 0, no bit, 18 in reserve - **the game reloads by itself**, with no key: 1.7 s
  later 12, no bit, 6 in reserve. The gun fires from that magazine without the bit (11,
  then 10, no bit). The key pressed on that full magazine changed nothing. **A reload
  with rounds left sets the bit even where it was clear**: 10, no bit, 6 became 12, the
  bit, 4 (19:56) - one round more than the gun and the reserve held before. With the
  reserve's last 4 the game's own reload made 0, no bit, 4 into 4, no bit, 0 (19:56).
  The key on those 4 with nothing in reserve changed nothing - 4, no bit, 0 until the
  next shot (run of 20:05, the key in the log) - and the game's HUD showed "NO SPARE
  MAGS" (the capture `fourth-magazine-seated`; the string's place in the game's files
  was not found). Not measured: the three kinds of weapon and the game modes the
  reload treats apart.

## What the figure is doing: its state machines

Read in the DirectX 11 executable (2026-12-04), measured in runs `win-chasm-moves`.

- The player's actions are objects of classes derived from `UEPLPlayerState` (315 of
  them in the RTTI: `UMovementState`, `UCoverNavState`, `UCoverToCoverMkIIState`,
  `UHandToHandBaseState`, `UStealthKillState`, `UGeoLedgeNavState`, `UMarkExecutionState`
  ...). They are C++ objects, not UnrealScript states.
- The pawn holds three state machines (`UStateMachine`) at +16E0h, +16E4h, +16E8h, made
  in 0x00D9F100. A machine's current state is its +28h, valid while bit 0 of its +58h
  is set; the change of state (0x00E9F8F0) also copies the state's name to the
  machine's +34h. Read so by GetLayerState 0x00D311A0, the event dispatch 0x00D873F0,
  and 0x01542572 (layer 0 against CoverNavStartState). The game's own cover checks ask
  layer 0 (0x015385E3: Movement, CoverNav, CoverShoot).
- Measured: layer 0 is `UMovementState` in the mission, `UCustomInteractionState` on the
  way in; layer 1 `UIdleLayerState` or `UInstantAttachState`; layer 2 none; all none
  while loading. The plugin reads the class from the RTTI (game/Rtti.h), not the name,
  so no table of names is needed (game/EngineLayout.h, kPawnStateMachines).

## A guard's death by damage

Read in the DirectX 11 executable (2026-12-09) for `[VR] PunchKnockOut`; no part of it
measured - no guard stands where the harness's mission starts.

- The chain: Kill 0x00CAAF10 - AEAIPawn's TakeDamage 0x00C1F450 - 0x00CD22B0 -
  0x00BE5DA0 - 0x00CBE950 - the health's 0x00EA05A0 - 0x00BFD230 - Died 0x00BFD3F0.
- What can drop it: the pawn's controller (+910h) or +4DCh null; the damage's kind
  (113h for a takedown) in the pawn's immunity list (+598h/+59Ch); +8FCh without bit 8;
  +4E0h with 20h or with 4 (invincible). Not preconditions: +4A4h, +506h, +1A0h.
- The last argument is the reaction: 1 asks for an animated reaction (0x00C52D20), 0
  goes to the ragdoll (0x00C843D0). The game's own death without an animation
  (0x015D3F80) writes 3 into the pawn's +506h and then kills with reaction 0;
  0x0153BE10 writes that byte too and 0x00C1F810 reads it.

## Sam's stance

Read in the DirectX 11 executable (2026-12-05), measured in runs `win-chasm-crouch`.

- The pawn's word at +B24h is its stance: 1 crouched, 0 standing, 3 in cover (measured
  in the headset's session of 2026-12-09: 3 in the tick after the figure's state machine
  went to UCoverNavStartState, four times, Sam's eyes 0.82 to 1.01 m over his feet). Read: the
  pawn's virtual +53Ch (AEPlayerPawn's vtable 0x02AD1BCC, entry 0x00BA3E20) is
  "+B24h == 1", and the scripts' sequence job PlayerIsInCrouch (its update 0x015EC4F0)
  asks exactly that of its player's pawn. Its sibling PlayerSetInCrouch (0x015F02A0)
  crouches through 0x00D87680, which sends the pawn's state machines an event.
- Measured (runs of 20:21 and 20:41, the log's "Crouch:" lines): 1 from the mission's
  entry, where Sam crouches; 0 in the same tick as the left stick's press that stands him
  up; 1 again with the press that crouches him. The word turns at the press; his eyes
  follow over the animation's half second.
- Measured in the same runs, at 100 units to the metre: Sam's eyes stand 1.56 m over his
  toes' bones standing and 0.77 m crouched; his place (+9Ch) is 42 units lower crouched
  (the collision's cylinder made smaller with its foot kept, as in Unreal Engine 2) - his
  eyes 67 units over it standing, 30 crouched.

## The bones of a figure

Read in the DirectX 11 executable (2026-12-04), measured in run `win-chasm-bones`.

- An animation model keeps its bones in the world in an array at +AC8h, 30h a bone: a
  quaternion, a place, a scale of three floats. One function works them out (0x01CE5120,
  the vtable's +64h of the model classes; game/Sites.h, AnimWorldPose): from the local
  pose (the current pose +AF4h, its array +4Ch) through the skeleton to the world, then
  cloth and inverse kinematics; then it sets bit 7 of +16h. The draw's copy for a
  skinned mesh (0x00A358F0) asks through +6Ch (0x00967B60), which calls it, and takes
  the scale, quaternion and place; the render thread makes the skinning matrices from
  them, scale included. A child's scale is not its parent's: a bone shrunk alone
  shrinks only what hangs on it.
- The skeleton (+28h): a byte count, an array of bones, a table of bones of common use
  (12: the head, 7 and 10 the hands). A bone carries its name in plain text (+94h) and
  its parent (+D6h).
- Measured: Sam's skeleton has 162 bones (the list in the run's log); Head is bone 6 and
  the table's slot 12; the head and its 75 bones at scale 0 after 0x01CE5120 are drawn
  so - Sam without his head, nothing else changed. The function runs about twice a
  frame for him, once on the game's thread.

## Units

Not measured directly: 100 world units to the metre. Derived from the near plane (2)
and the far plane (100000) reading as centimetres; it fits Sam: at 100 his eyes stand
1.56 m over his toes standing, his upper arm is 0.27 m and his forearm 0.25 m long (run
`win-chasm-crouch` of 2026-12-05, his bones; "Sam's stance" above). `[VR]
WorldUnitsPerMetre` sets it.

## Timings (measured, RTX 4090, 1920x1080, the Benghazi alley after the first checkpoint)

| What | Value | Run |
| --- | --- | --- |
| Menu, threading on | about 240 frames a second | `first-light` |
| Mission, vsync | 60 frames a second | `probe-stacks` |
| Render thread, one frame: view pool reset to Present | 2.3 ms | `probe-tape` |
| Threading off: scene built to Present returned | 2.8 ms | `threading-off` |
| Threading off: tick's start to the scene | 1.3 ms | `threading-off` |

One run each; the scene is light.

## Fusion Fix findings used here

From its Splitscreen.ixx, Camera.ixx and Mouse.ixx, each checked against the executable
where BlacklistVR relies on it:

- `GetEngine` (`0x00532210`); engine +44h the client, client +2Ch / +30h the viewports;
  viewport +30h the player controller, +4A0h / +4A4h the size (checked: used the same way
  at `0x005BBCB8`, `0x005ACD17`).
- The four scene constructors and their argument lists (checked: `Sites.h`).
- The split screen's problems with two views in one frame: shared visibility jobs,
  cascade slots, flare queries, ambient occlusion on a view smaller than the buffers,
  reflections that do not fit the view pool. BlacklistVR renders one view a frame and
  does not meet them.
- Mouse look arrives as `IK_MouseX` / `IK_MouseY` axis events through
  `UWindowsViewport::CauseInputEvent` (vtable +78h): the player's vertical look input
  is dropped there, and the plugin's own key is read there.

## Beside the Fusion Fix built from its source

WidescreenFixesPack master `f10753b` of 2026-11-28 (FusionFixUtils `8e9051c`), built
here with Visual Studio 2022 (upstream builds with 2026), run in the harness in place
of the player's Fusion Mod. Read in its source and met in runs:

- It finds functions by patterns that begin at their first bytes and takes the first
  match without a check: a function whose entry already holds a jump it does not find,
  and the game ends (measured, `win-fusionfix-hub` of 19:27).
- Places both plugins are at: the four scene constructors' entries (it reworks the
  field of view for the frame's shape; with BlacklistVR's in front of it the eye's
  came out narrower, `win-fusionfix-hub` of 19:39), Letterbox, SetRes, InitialRenderer
  and ValidateResolution's entries, the reticle's place (`0x00D4CB80`), the viewport's
  input update at `0x01AF39F9` (its hook stands exactly where BlacklistVR taps the
  tick's start), `CauseInputEvent`'s vtable slot, and Present.
- Present: it wraps `D3D11CreateDeviceAndSwapChain` and puts an inline hook into
  whatever function the swap chain's Present entry holds when that returns; its hook
  holds every present to its frame limit (`MAIN.FPSLimit`, 60 by default). Measured:
  15 ticks a second with BlacklistVR's own function hooked that way, 60 with the swap
  chain's hooked and one present a tick, 75 of the stand-in's 75 with the monitor
  given every second picture (`win-fusionfix-hub` of 19:34, 19:36, 19:39).
- The frame: its hook of SetRes puts the player's saved window mode and size
  (videoSettings.ini) in place of whatever the session's first request says, and
  makes a borderless frame the monitor's size whenever one is asked for (read in its
  Window.ixx). Measured: the headset session of 20:41 beside it ran in exclusive
  fullscreen at 2560x1440 - each eye 1725x1440 of that, where the headset asks
  4036x3376 - with the headset's frame asked for once. Asked again, the request goes
  through (`vr/EyeFrame.h`, AfterRequest; on the harness's desktop, where exclusive
  fullscreen cannot be had, the frame ends as the headset's either way:
  `win-frame-fusionfix-borderless`, `-window`. **Not seen on a real desktop yet.**)
- `MAIN.PauseOnFocusLoss` (on by default) pauses the world while the game's window is
  not in front: on the harness's desktop the Paladin's loading screen never ended
  (`win-fusionfix-hub` of 19:32).
- The HUD: in the game its viewport stays the whole frame, the stage is the frame's
  middle and the HUD's panels are moved out towards the frame's edges (the Paladin's
  prompt at 84 hundredths of a 2986x3020 frame's height); in menus and loading screens
  it cuts the viewport to the stage as the Fusion Mod does (measured:
  `win-fusionfix-hub`, `win-fusionfix-plane`).
- The reticle: its hook of the interface's viewport-to-stage step turns the
  reticle's place back into a place of the whole frame, and leaves the places of
  marks on the world the stage's ("drawn stretched"; read in its WidescreenFix.ixx).
  BlacklistVR tells the reticle's place accordingly where the HUD's layer is the
  whole frame (`vr/HudLayer.h`, StageShare). **Not measured:** on the harness's
  desktop the film before the mission stays paused beside the Fusion Fix ("PAUSED",
  with the picture dimmed by half - which the layer's alpha shows as 127 all over),
  whatever keys follow; why is not known (`win-fusionfix-mission` of 19:52, 20:01).
- Its settings are in `SplinterCellBlacklist.FusionFix.cfg`, which it writes itself;
  the Fusion Mod's `.ini` is not read.
- Its "Plugins" entry finds a plugin by the export `AsiSettings_GetApi` among all
  loaded modules each time it is opened, and shows what the description in the
  module's resources offers for a menu: switches, choices, numbers with a step,
  actions (read; seen: `win-fusionfix-menu`).
