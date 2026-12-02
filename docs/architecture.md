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
    input update                <- tap: whether the gaze aims this tick, and with
                                   which head (vr/GazeHooks.cpp)
    game logic                          asks where the camera looks <- hook: where the
                                   head looks (vr/GazeAim.h); walking: the camera's own
    camera tick (in the first render)   the game's own: mouse and stick, less the look
                                   input's up-and-down <- hook; after it the aim
                                   rotation, the actor and the controller get the gaze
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
at the first valid pose; the recenter key sets it again). The game's camera supplies
the place and the heading that reference stands for; the head adds its turn, its tilt
and its lean, the eye its offset from the head's middle.

The game's own camera pitch is left out of the picture: the horizon stays the room's.

### Nearer to the figure

The game's camera follows the figure from about two metres behind and beside it; in a
headset that reads as watching from afar. `[VR] CameraDistance` and `CameraHeight` move
where the picture is taken from (`vr/ViewBase.h`): forward along the camera's own
heading, by a share of how far ahead of it the figure stands, and up or down. The view
keeps its place beside the figure - it stays a view over the shoulder. The game's own
camera is not touched: it collides, swings and aims as before. What goes by the view's
place instead of the camera's: the eyes' pictures, the line a shot is traced along (the
camera's place is the view's for the length of the aim's trace) and the interface's
marks.

Two things it does not do, both after a measurement. It does not move towards the
figure's own place: that is the place of its actor, and in a move the game animates the
body is drawn away from it - halfway to it, the view stood in the figure's legs. And it
holds only while the game's camera is the one that follows the figure (the camera
object's kind, `EngineLayout.h`, kCameraState): in a shot the game directs, a step
forward from the shot's camera ends in whatever the shot looks at - in the mission's
entry, in the fence. When the camera becomes the figure's again the view goes forward
over 0.4 s; into a directed shot it is back at once, where the game cuts itself.

Nearer only, never nearer than 70 cm behind the figure unless the game's camera is, and
a camera more than 8 m from the figure is left alone.

### From the figure's head - built roughly, not good to play

`[VR] FirstPerson` (the key F8 switches it; `vr/ViewBase.h`, HeadView) puts the view
on the figure's place, raised by a number to where its eyes should be and a hand
ahead along the camera's heading. The heading stays the camera's. It holds while the
camera follows the figure, as the nearer view does, and is there and back at once:
two metres glided over in a moment would be a ride. The shot's line and the
interface's marks go by the same place.

It was built to find out whether first person is worth having
(docs/spec-first-person.md), and the pictures say this way does not show it: the
body leans, so the head is up to 0.4 m ahead of the figure's place walking and aiming
and not ahead at all at rest - the view stands behind the helmet or beside it, with
the rifle on the figure's back across the picture (docs/status.md). No number puts
that right. The view has to stand at the head's own place, from its bone, with the
head's mesh out of the eyes' pictures. Until then the setting is in the file and on
the key, not in the game's menu.

**The figure out of the eyes' pictures** (`vr/FigureHide.h`, `vr/FigureHideGame.cpp`,
`[VR] FirstPersonFigure`, 0 by default). In first person, while the camera follows
the figure, the player's pawn and what it carries - its weapons, what is on them,
the gadgets on its belt - are left out of the player's viewport with the game's own
function for that (docs/engine.md, "The game can leave an actor out of ONE viewport's
views"). Nothing of the actors themselves changes: where they are, what they strike,
how they move, what the game's people see. Once a tick, before the tick's renders:
the hide is asked for again every tick, since the game shows the figure itself now
and then; what the figure carried a tick ago and no longer does is shown again, or a
weapon laid down would lie there unseen; and when first person ends, or the game
directs a shot, all of it is shown again. A figure remembered from before a menu or
a new level is not touched - it may be gone. With the framework's runtime
(`[VR] Runtime=Chasm`) the runtime's own body and hands stand in the figure's place.

## Aiming where the head looks

`vr/GazeAim.h`, `vr/GazeHooks.cpp`, `[VR] HeadAim` (on). The aim is where the head
looks; the camera is not the head's. Mouse and stick turn the camera round the player
as in the flat game, the player's figure stays where they put it and walks by the
camera, and the head looks about freely from the camera's place - as in Luke Ross's
mods and OBVR's VR View.

The game's logic learns where the camera looks in several places, all filled from the
camera's own state (docs/engine.md, "The player's camera"): the camera's aim rotation,
which a shot in the open goes by; the camera's aim trace, once a tick along that
rotation, whose strike is where a shot goes when something stands in the way; the
rotations of the camera's actor and of the player's controller; and a function it
asks, from which the controller's view rotation comes. While the gaze aims, all of
them say the camera's heading plus the head's direction - the direction the middle of
the picture shows. What the camera's tick fills is given the gaze after the tick; the
aim rotation, which the tick reads, gets the camera's own back before the next one,
and is the gaze inside the tick only for the length of the trace. The camera's state
itself is never written, so the camera neither follows the head nor circles the
player with it, and there is nothing to steer and no lag.

The reticle goes with it: the game draws it where its own aim meets the picture, a
little above the middle; while the gaze aims the interface is told the viewport's
middle instead, which is the middle of the interface's plane - where the head looks
(with `[VR] HudLower` at 0).

The renderer is handed the actor's rotation as the picture's direction. The picture
is therefore built on the camera's own heading, kept aside - but only when what was
handed in is exactly the gaze that was put there, not another camera's or a new
level's rotation.

One asker gets the camera's own direction: the game's reckoning of which way the
player walks. The controller's view rotation, which that reckoning also reads, holds
the camera's own for the length of the call.

Looking up and down with mouse or stick does not tilt the view - the picture is built
on the camera's place and heading alone, its horizon is the room's. It carries the
camera up and down round the player, as the game's camera goes when it looks down or
up at them (`[VR] CameraUpDown`, on; as in Luke Ross's mods). With the setting off the
up-and-down part of the look input is taken out where the camera takes it, whichever
device it came from, and the camera keeps its height. During a film, without a head
pose, or where the player has no camera of their own, the game is told nothing and
nothing is taken out; the log says which.

The plugin's recenter key is taken from the same key events the game gets, not from
the keyboard's state: it works when the game has the keyboard, and a test presses it
the way it presses the game's keys. A gamepad's buttons come as key events too, so
the pad's recenter is two of them pressed together (`[VR] RecenterPad`, by default
the two sticks pressed in; `core/KeyNames.h`, KeyChord). The press that completes the
pair is kept from the game, the first one is not.

**Measured** (a mission, a scripted head; docs/status.md has the numbers): a shot from
the hip and one while aiming strike where the head looks, with nothing and with
something before the camera; the figure turns to the gaze; the camera stays where
mouse and stick put it. **In a headset** (2026-11-28): the figure turns to the gaze,
the recenter by key and by pad, walking, mouse and pad. **Not yet seen in a headset:**
the shot with something before the camera, the reticle's new place, the camera's
rise and fall.

## The interface, and pictures that are not the world

The game draws its interface - the HUD, the menus - flat over the frame. Drawn at the
same place of both eyes' pictures it would sit infinitely far away with its edges
outside what an eye sees. So it gets a place in the room: a plane straight ahead of
the head (`[VR] HudDistance`, `HudWidth`, `HudLower`). For each eye the renderer's
interface viewport becomes the plane's rectangle in that eye's picture
(`vr/HudPlacement.h`); the difference between the eyes puts it at its distance. The
tap is planted only once a runtime runs, so that without a headset the Fusion Mod
finds the site as the game left it.

The game's own interface over the world - the HUD - stands in the room
(`[VR] HudInRoom=1`, the default; `vr/HudLayer.h`), ahead of the recenter reference,
on a layer the runtime draws itself (an overlay, as the screen for menus below). A
rectangle of an eye's picture cannot do that: it goes with the head or tilts with it.
So the interface is taken out of the eyes' pictures:

- where the renderer is about to draw the interface (game/Sites.h, HudViewport), in
  the render's own frame, not the one of what was queued before (docs/engine.md), the
  frame so far - the world - is copied as the eye's picture and the frame is emptied
  to transparent (`render/EyeTargets.h`, KeepWorld);
- the interface is drawn alone, across the stage's part of the frame. Its blend rules
  write no alpha; each one the renderer sets is swapped for one with the same colours
  and an alpha that adds up to the cover (`render/LayerBlend.h`, `render/BlendSwap.h`:
  the device context's OMSetBlendState is replaced while the interface is drawn);
- where the render presents, that part of the frame is copied to a texture the
  compositor can open and handed to the layer. One picture a tick; the monitor gets
  the world without the interface.

What belongs to the head is told to the interface as a place ON that standing stage: a
mark on a person or an objective goes where the line from the head to its point meets
the stage (game/Sites.h, WorldToViewport), the reticle where the head's line of sight
does (ReticlePlace; `vr/HudPlacement.h`, PointOnStandingStage). Past the stage's edge
the interface cannot draw a reticle, and the plugin shows a dot of its own, fixed to
the head (`vr/ReticleDot.h`, a third overlay).

A mark drawn on a flat layer lies at the layer's depth, not at its point's: with the
eyes on a person twenty metres off, a mark on a layer two metres off is seen twice.
The game places a mark once a tick, for both eyes. So the layer can be handed over as
a picture for each eye, side by side in one texture (`[VR] HudMarkDepth=1`; off by
default since the HUD read worse with it in the headset, docs/status.md;
`render/LayerStereo.h`): the interface's picture as drawn, with the rectangle round
every mark copied to where that eye's line to the marked point meets the stage - at
most the eye's distance from the head's middle, some thirty pixels. The eyes then meet
on the mark at the point's own depth. Every mark has its own move, the nearest is put
last; nothing is drawn, only copied. The reticle's arms are marks of this kind too -
the game places them on what the aim's line strikes - and so the reticle stands at the
depth of what is aimed at.

A layer the runtime refuses, a frame
that cannot be taken three renders in a row, or `HudInRoom=0`: the interface is on a
plane inside the eyes' pictures that goes with the head, as before, with the reticle
in its middle and the marks where the head sees their points (PointOnStage).

A scene that covers the game - a menu, a dialog, a loading screen; the interface's
manager says when (game/Sites.h, CoveredScenes) - is shown on a screen in the room
(`[VR] MenuScreen=1`, the default; `vr/FlatScreen.h`): an overlay, which the runtime
draws itself into each eye from the head's pose of the moment, ahead of the recenter
reference, as wide as the interface's plane. It stands still whatever the head does -
no tilt with the head, no following. For as long, a tick is one render of the game's
own view of its frame, as on a monitor; the screen shows the stage's part of that
picture, the eyes get black, and the gaze does not aim (the camera's word stays the
camera's, or the picture on the screen would turn with the head). A frame presented
outside the eye render - a loading screen drawn by the loading thread, a film - goes
to the same screen (`FlatFrame` in Director.cpp). The picture is a copy of the back
buffer in a texture the compositor's process can open (a DXGI share handle); a runtime
without overlays, or one that refuses the picture five times in a row, gets the menus
in the eyes' pictures instead.

`MenuScreen=2` keeps what covers the game inside the eyes' pictures, with the world
around it: the interface's viewport is moved to where the plane stands in the room.
Only the rectangle's place follows the head; it stays upright in the picture - it
tilts with the head - and where the head has turned further than the picture reaches
(some 20 degrees to a side with the default width) it comes along. A viewport can be
neither tilted nor a trapezium.

## When the hooks go in

The loader loads every plugin of the scripts folder in one go, before the game's own
code runs on, and each plugin finds its places in the game's code as it is loaded.
"BlacklistVR.asi" is loaded before "SplinterCellBlacklist.FusionFix.asi", and the
Fusion Fix finds functions by their first bytes: with BlacklistVR's jumps already in
them the game ended six seconds after its start (`win-fusionfix-hub` of 19:27). So
BlacklistVR changes nothing of the game's code while it is loaded. It resolves its
sites, points a few slots of the game's import table at thunks (data, not code;
`platform/GameStart.h`), and installs everything at the first call the game's own code
makes through one of them. By then every plugin has looked.

What another plugin has put where BlacklistVR wants to be is kept:

- a jump at a function's entry: BlacklistVR's detour goes in front of it
  (`core/EntryPlan.h`);
- a jump in the middle of a function, at a tap's site: the tap goes in front of it
  (`core/TapStub.h`, BuildTapStubBefore) - the Fusion Fix has one exactly where the
  tick's start is tapped;
- the eye's field of view is put into the camera scene's constructor behind its first
  five bytes, so that it comes after a hook at the entry (`vr/SceneFov.h`): the Fusion
  Fix reworks the field of view there for the frame's shape, and the eye's must be the
  last word;
- Present is hooked at the game's next step after the device was made
  (`render/DeviceHook.cpp`), so that a plugin that wraps the device's making and hooks
  Present there finds the swap chain's own;
- a present that holds the game - another plugin's frame limiter, a forced monitor
  sync - costs the monitor pictures, not the headset (`render/MirrorPace.h`);
- a frame that comes out another than the headset's - the Fusion Fix replaces the
  session's first request with the player's saved window mode and size - is asked
  for again, and as a window where borderless does not come out as asked
  (`vr/EyeFrame.h`, AfterRequest).

## The framework's runtime in SteamVR's place

`[VR] Runtime=Chasm` (not in the game's menu; unfinished). The Chasms VR Framework's
runtime (`rustvr-play.exe`, 64-bit, OpenXR) then shows the pictures instead of SteamVR,
and can draw a body, hands and guns of its own over them
(docs/study-chasms-vr-framework.md). Everything else in the plugin stays as it is: the
seam is `vr/Runtime.h`, which both runtimes stand behind.

- **The link.** `chasm/` is a Rust library (`blvr_chasm.dll`, 32-bit, beside the
  plugin) with nine C functions over the framework's adapter SDK, which is pinned to
  one commit. `vr/ChasmLink.h` is the same interface in C++; both sides check the
  structures' sizes when they are compiled, and the plugin checks the interface's
  number when it loads the library. Shared memory carries the head and the game's
  state, shared Direct3D 11 textures the pictures.
- **Spaces.** The framework's tracking space is left-handed (z ahead), the plugin's is
  OpenVR's (z behind). `vr/ChasmSpace.h` converts at the border and nowhere else: a
  point's z and a quaternion's x and y change sign.
- **A tick.** `WaitPoses` waits for the runtime's next frame (at most 50 ms, so a
  runtime that stops does not hold the game) and takes its head pose. `SubmitEye` only
  notes the eye's picture. `FinishSubmit`, new, after both eyes: writes the game's
  state, copies both pictures into one slot of the runtime's textures and publishes it.
- **Whole pictures.** The plugin renders both eyes into one centred frustum wider than
  either eye's own. The runtime is handed the whole picture with the field of view it
  really has (`WholePictureFov`) and cuts the headset's out itself; it is asked for
  textures of the pictures' own size and format family, so nothing is scaled here.
- **Where the view stood.** With each picture goes the mapping from tracking space to
  the game's world it was drawn with - the view's base and heading, the recenter
  reference (`vr/ViewLedger.h`, `MapOf`). The runtime's body and hands need it to stand
  in the world, and with one eye a tick an eye's picture is older than the newest view.
- **What the runtime is told the game does:** loading (a picture shown flat), in the
  game, a shot the game directs, a menu (only while a screen is handed over, below),
  and - with `[VR] FirstPerson` while the camera follows the figure - that its own body
  is wanted.
- **The game's interface.** The framework has no overlays. It gives a game one HUD
  texture beside the eyes' pictures and reads its alpha as the picture's coverage. The
  plugin asks for it in the interface's own size (`HudSizeToAsk`) and copies into it
  what OpenVR gets as overlays (`NoteInterface`, `CopyInterface`):
  - *The layer* the HUD is drawn on over the world, with the eyes' pictures in the
    same slot. Its alpha is its coverage already (`render/LayerBlend.h`). The runtime
    shows it as one panel in front of the player that follows the head lazily (READ:
    the framework's `hud.rs`, `place`).
  - *A screen* - a menu, a film, a loading screen - alone in its slot, and the state
    says "menu". The runtime then drops the eyes' pictures and shows the screen as a
    panel in a room of its own, with a laser and its own settings beside it (READ: its
    `session.rs`). A screen is a copy of the game's frame, whose alpha is whatever the
    game's blending left; it covers all of its panel, so its alpha is written as one
    after the copy (`render/OpaqueAlpha.h` - one triangle with a blend state that
    writes alpha only, the context's state put back). OpenVR's screen says the same
    with "ignore the texture's alpha". MEASURED: without it the panel is seen through.
  A screen's tick finishes its submit as a world's tick does (`ShowOnScreen`); the
  eyes' pictures are not needed for it.
- **The player's hands.** The runtime reads the controllers and says with every frame
  what the player's hands ask for: actions held, presses counted, the walking stick's
  push by where the head looks, and how far its other stick has turned the player so
  far (READ: the protocol's `Intents` and `TrackingControl`). The library hands the
  newest frame's account on (`blvr_chasm_hands`; the link's ABI is 2). At the tick's
  start, after head-gaze aiming, the game gets it as a gamepad's input
  (`vr/HandInputGame.cpp`; the decisions and the table of keys in `vr/HandInput.h`):
  - *Buttons.* An action held is its pad key down as long as it is held; a press is
    the key down for 120 ms. Only what changes goes to the game, as key events
    through `CauseInputEvent`, past the plugin's own listening. The game's input
    update lets go, by itself, of every key that neither its own pad nor the
    keyboard holds; that release comes through the plugin's hook and is kept from
    the game while the hands hold the key (`KeepsDown`). Without that a key was up
    again within the tick: a press did its work, a hold - aiming - did not.
  - *Walking.* The stick goes in as the left stick's two axes (`JoyAxis`), turned by
    how far the head looks to the right of the camera: the framework's push is by
    the head, the game walks by its camera (`MoveDirection`). An axis is given while
    it is pushed and once at rest; at rest it is left alone, for the player's own pad.
  - *Turning.* The runtime gives a total; the change since the last one is added to
    the camera's working heading where its look step begins (`CameraLookHook`), and
    the total answered for goes back with the game's state.
  - *No hands* (no frame from the runtime, or OpenVR): every key comes up, nothing
    more is sent, and what was pressed meanwhile is not played later.
  With its own body in the world (first person) the framework keeps the trigger and
  the gun's buttons for its own hands and guns (READ: `mechanics.rs`, `rig_mode`).
  The game then gets walking, turning, crouching, the menu and - from an empty hand's
  trigger - "use". A shot comes from a gun the hand holds:
- **The gun in the hand.** While the runtime's own body is wanted, the link registers
  a pistol with the runtime as an object of the game's, in the holster at the right
  hip, and a magazine template with it (`chasm/src/gun.rs`; `blvr_chasm_gun`, the
  link's ABI is 3). The pistol is described by hand - no model and no rig of the
  game's is extracted - and the runtime draws none of it (READ: its
  `held_objects.rs`). The hand draws it with the grip; the runtime counts its shots
  and gives its state back (`blvr_chasm_gun_state`). The plugin makes the game's
  input of that (`vr/HandGun.h`, called from `vr/HandInputGame.cpp`):
  - *A shot.* Every shot the runtime counts is a press of the pad's right trigger,
    80 ms down and 80 ms up before the next; at most four wait. A count seen first,
    a gun registered anew and a count that fell fire nothing.
  - *A magazine seated* (the rounds in the gun rose) is a press of the pad's right
    stick, the game's reload.
  - *The aim.* While a gun is in the hand the game is told its camera looks along the
    gun's line, level across, in the head's place (`GazeTick.aim`). The eyes'
    pictures, the walking direction and the HUD's stage stay with the head. From a
    shot counted until the game's trigger is up again the game is told the line of
    the tick before the shot (`SteadyAim`): the runtime kicks the gun with the shot,
    and the game fires on the press it gets for it. The camera's aim trace, which
    decides what a shot strikes, starts at the gun's sight for the length of its
    call (`TraceStart`; without a gun at the view's place, as before).
  - *The sight at the eye* is the framework's "aim down sights", held: the pad's left
    trigger, as its key and its axis, kept down 250 ms over a gap - a shot's kick
    takes the sight off the eye for a moment. The game aims while it is down.
  - *The weapon drawn* (`vr/HandWeapon.h`, `vr/HandWeaponGame.cpp`, `[VR] HandWeapon`,
    1 by default, this runtime only). The runtime draws no gun, so the game draws its
    own there: the weapon Sam has in his hand, with what is on it, is left out of the
    figure's hide, and the root of its model is put where the runtime's gun is - in
    the hand or in the holster at the hip. The game works that root out in one
    function (docs/engine.md, "The weapon in the figure's hand"), which is detoured:
    for the model of the weapon in the hand its result is replaced. The game calls it
    from threads of its own, so the root is not reckoned there. At the tick's start
    the game's thread takes the gun's own pose from the runtime, puts it into the
    engine's space on the place the eyes' views stand on (as the aim's trace does),
    turns its axes into the game's quaternion and hands that over under a lock.
    The model's root is taken to be at the gun's grip (`[Debug] WeaponAhead`,
    `WeaponRight`, `WeaponUp`). When the runtime no longer gives a gun the weapon is
    hidden with the figure again at once and its root stays put four ticks more: the
    hide reaches the renderer later, and in between the weapon would show in Sam's
    hand (`WeaponAtHand`). With the figure drawn nothing is put anywhere.
  The gun goes with the runtime's body (third person): the table of objects is
  written empty.
- **One tick, one set of settings** (`vr/SettingsTurn.h`). Settings changed from a
  menu, an editor or the plugin's own key are taken at the tick's start, before
  anything of the tick is decided - the weapon's root is decided there, the figure's
  hide and the view's place at the renders, and they have to agree. Taken at the
  renders, as before, the switch back to third person drew Sam in a tick whose start
  had still put his pistol at the runtime's gun (measured, docs/status.md). Where no
  tick start comes the renders take them.

Not there yet, each named in docs/status.md: the laser moves nothing in the game; the
gun's rounds are the runtime's own count, and the weapon drawn is whatever Sam holds;
the HUD is one panel, not in pieces; the plugin does not start the runtime, which has
to run before the game.

## The settings from outside

`core/SettingsTable.h` is one table of the `[VR]` keys with what each may hold. From it
come the description built into the plugin (resource `ASISETTINGS`/`SETTINGS`;
`assets/settings/settings.json` is what the table describes, held together by a test),
its texts (`ASISETTINGS_TEXT`/`en`, `de`) and the two ways through the plugin's export
`AsiSettings_GetApi` (ASI Settings 1.0, github.com/ThirteenAG/FusionFixUtils;
`core/SettingsApi.h`): a value as text, and a text checked and taken as a value. A
value set is written to its own line of BlacklistVR.ini - the rest of the file stays,
its comments too (the specification's "updating in place", which it allows; a full
write in its reference form would replace the file's own comments) - and taken by the
game's thread at the start of its next tick (`vr/SettingsTurn.h`). A setting that needs a new start says so in the
description and keeps the session's value until then. Not done: the specification's
other places for the file when the game's folder cannot be written.

## Module map

| Folder | What |
| --- | --- |
| `src/core` | patterns, detours and taps (byte generation tested apart from installing), the frame-pointer stack walk, the log, the settings, their table and their interface for menus and editors |
| `src/game` | the site table, the engine's offsets and value types, the running executable's image |
| `src/platform` | the import-table hook, the wait for the game's first step, paths |
| `src/render` | the Direct3D 11 device and Present hook, the eye textures, the interface's layer and its blend rules, how many pictures the monitor gets, the bitmap dump |
| `chasm` | the link to the Chasms VR Framework's runtime: a Rust library with a C interface, built apart with cargo |
| `src/vr` | the OpenVR interface mirror and session, the framework's runtime behind the same functions, the pose and projection arithmetic, the tick plan, the director, head-gaze aiming and its hooks, the runtime's controllers as the game's gamepad, the interface's plane, the frame's size and the game's video options |
| `src/probe` | reconnaissance: who builds scenes, the view steps, a tape of a few frames, the camera probe, the access watch (who writes and reads a field, by the processor's debug registers) |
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

Status, 2026-11-30: 1 is fixed - AER renders both eyes in the first world tick after a screen, a film or a loading screen, and at the session's start (`vr/StereoPlan.h`, PlanTick; `tests/StereoPlanTest.cpp`); the log says what each eye gets in the first two world ticks after such a stretch; measured in `aer-cover-before` against `aer-cover-after`, and after the pause menu in a mission in `aer-menu-before` against `aer-menu-after` (docs/status.md). 3 is gone on Windows: beside the Fusion Mod the headset's frame reaches the world in a window and borderless (`win-frame-fusionmod-window`, `-borderless`; Linux not run again). 2 and 4 are open.

Not verified: no run, no headset. Finding 1 rests on the order of flat frames and eye ticks read in the code; an AER harness run that goes through a film with an eye dump on the first world tick would show it. Whether the options screen really shows the session's values (2) depends on the menu reading the applied block; not read. None of the rule file's mandatory checks were made: no stress run (low frame rate, reload, key spam, abort midway) and no per-frame state log or frame-by-frame test; until they are, every finding stays open.
