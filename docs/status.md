# Status

As of 2026-12-03, 11:30. "Measured" means a harness run named here shows it (the runs
lie under `artifacts/runs/<name>/`).

**Seen in a headset seven times** (the player, Pimax Dream Air). 2026-11-27, 20:21: a
picture, in stereo, the head moves the view - and the player's own figure seen double;
the eyes' pictures were each the other eye's. 21:14, with that fixed and the game at
the display's rate: "perfect" - the figure single, the picture smooth; F9 did nothing,
and head-gaze aiming is to move the aim, not the camera. 2026-11-28, 12:43, seven
minutes in a mission with a gamepad (`artifacts/runs/play-test/20261128-124303` in
the work tree): F9 works; the figure turns to where the player looks; mouse and
gamepad as expected; walking fits; the recenter by the two sticks works; cover,
gadgets and marking work; the picture is smooth. Three things said then, all rebuilt
and measured in the harness since (below), and seen in the next session:

- the shot still went ahead, not where the laser and the reticle pointed;
- the menus stick to the headset - they are to stand before the player like a cinema
  screen;
- up and down on mouse or stick is to let the camera float up or down, as in Luke
  Ross's mods.

2026-11-28, 14:32, eleven minutes with those three changes
(`artifacts/runs/play-test/20261128-143234`): "everything seems to work". Three things
said then, rebuilt and measured in the harness since, and seen at 20:41 and 22:13 -
the screen for menus as expected, the marks on people double (Open, 1):

- the main menu and the screens tilt with the headset - they are to stand before the
  player like a cinema screen, without moving;
- higher antialiasing, if it can be had (below: what each mode costs);
- the marks on people marked stick to the headset and say nothing - they are to
  stand on the people.

Asked for the same afternoon, built and measured in the harness, and seen as expected
at 20:41 and 22:13 (Open, 1):

- the HUD itself is to come off the headset and stand in the world where it is
  expected after a recenter, the crosshair apart from it, with the head;
- the VR settings in the game's own menu, through the Fusion Fix's "Plugins" entry,
  tested beside a Fusion Fix built from its source.

2026-11-29, 21:07, five minutes in a mission
(`artifacts/runs/play-test/20261129-210751` in the work tree), the first look at the
marks at their depth: "the last changes were a regression - the HUD is much harder
to read, and so are the marks in the world; it was better before". Against the
session of 2026-11-28, 22:13 ("everything as expected") one thing was drawn
otherwise: the HUD's layer, a picture for each eye side by side - 8652 pixels wide
where it was 4326 (the logs' `Layer: a shareable` lines). The frame (4326x3368), the
Fusion Fix built from its source and the settings were the same; nothing was changed
in the game's menu, and the view nearer to the figure is off at its default
(`CameraDistance=1`, `vr/ViewBase.h`). `[VR] HudMarkDepth` is off by default since
2026-11-30. Why the layer read worse is not checked; the likeliest reason, from a
second source, is in Open, 1.

2026-11-30, 14:44 (`artifacts/runs/play-test/20261130-144443`): "marks at their depth
had to be switched off, worse than before" - switched off in the menu at 173 s. That
session ran the build of 2026-11-29, 19:21 (566f889: the plugin in the slot and in
`build-msvc` both of 19:21:35), with the layer still told twice its width and the
marks on by default; the layer 8652 wide again. It repeats the report of 21:07 and
does not answer Open, 1: the build with the factor 1 (444a0b7) was not built until
14:58 the same day.

The work runs on the Windows installation now (docs/harness.md, "On Windows"); the runs
of the morning were made on Linux.

## The port on the Chasms VR Framework (started 2026-12-02)

The player asked for the full VR port (hands, a body, guns in the hand) on the Chasms
VR Framework, against the study's advice to play first person first
(docs/study-chasms-vr-framework.md). It is a second runtime beside SteamVR, chosen
with `[VR] Runtime=Chasm`; the default is unchanged and the seated mod stays as it is.
How it is built: docs/architecture.md, "The framework's runtime in SteamVR's place".

| Stage | What | State |
| --- | --- | --- |
| 0 | The framework's runtime shows the game's two pictures | built; measured on the emulated headset at the start screen (below) |
| 1 | First person with the runtime's body and hands, Sam hidden | measured on the emulated headset in the mission (below): Sam and what he carries are gone, the runtime's body and hands are drawn; menus, films and the HUD are the runtime's panels. Open: where the body stands against the ground, a real headset |
| 2 | Controllers reach the game, a gun in the hand, back to third person for what the game animates | the controllers reach the game as a gamepad, measured on the emulated headset in the mission (below): walking, turning, the menu in both views, shots in third person; a pistol in the hand in first person that fires the game's gun along its own line (below). The game aims with the sight at the eye, and a shot's trace starts at the pistol's sight. The game's own pistol is drawn in the hand and in the holster (below). Its rounds are the game's, and a magazine seated by the hand reloads both (below, on Linux). Open: the magazine's fit in the hand is judged from pictures only. Not started: back to third person for what the game animates |
| 3 | The game's own gun models, a rig a weapon, collision | not started |

**Measured** (run `win-chasm`, 2026-12-02, 17:50, Windows, the framework's runtime at
commit `ec7ea6f` on its emulated headset, 2064x2208 an eye at 120 Hz, no SteamVR):

| What | Value |
| --- | --- |
| The plugin finds the runtime and reads the headset from it | 4.7 s into the plugin's log |
| The runtime's textures, asked for in the pictures' size | 2460x2288 an eye, generation 1, at once |
| From the first picture to "the runtime takes the eyes' pictures" | 14 ms |
| The game's pictures the runtime counts | 117 to 120 a second |
| The runtime's own work a frame | 0.1 to 0.3 ms on the CPU |
| The start screen's plane in the headset's left eye: its middle, its width (shares of the eye's width) | 0.6031, 0.6062 |
| The same in the plugin's own dump of the eye's part of its picture | 0.6035, 0.6070 |
| Up and down: its middle, its height (shares of the eye's height), headset against dump | 0.4470, 0.3396 against 0.4474, 0.3403 |
| The right eye | the left's mirror in both: 0.3969 and 0.3965 |

So the pictures arrive, at the headset's rate. And the runtime cuts the headset's field
of view out of the whole picture just where the plugin's own arithmetic has the eye's
part of it: the two agree to a thousandth of the picture. The plane's middle in the left
eye is 0.016 right of straight ahead (tangent), which is what a plane 2 m ahead is for
an eye 32 mm left of the head's middle. The pictures: `chasm/captures/*.png` in the run's
folder (both eyes as a headset would show them) beside `eye-00-pair.png` (the plugin's
own dump).

**In the mission** (runs `win-chasm-mission`, 2026-12-02, 18:20 and 18:36, the same
runtime and emulated headset; keys into the last checkpoint, F8 at 392 s, the
headset's script `tools/chasm/mission-look.toml`; the pictures are
`chasm/captures/*.png` in the runs' folders):

| What | 18:20 (the pawn hidden) | 18:36 (the pawn and what it carries) |
| --- | --- | --- |
| Third person: the world in both eyes, Sam and his shadow | yes | yes |
| F8: "Figure: kept out of the eyes' pictures", after the setting changed | 2 ms, tick 44289 | 7 ms, tick 43232 |
| Two ticks on: the pawn's node hidden for one viewport, the player's | yes | yes |
| First person, looking ahead | Sam gone; a dark box along the lower edge (his rifle) | nothing in the way |
| Looking down 55 degrees | the runtime's arms and legs; the rifle and the pistol float | the runtime's arms and legs; two thin dark streaks on the ground |
| What was hidden with the pawn | nothing | 28 objects: 3 weapons, 15 weapon upgrades, 10 gadgets |
| The right hand raised by the script | the runtime's hand follows | the same |
| The head turned 45 degrees right | the world turns in both eyes | the same |
| F8 again: third person | not tried | Sam, his rifle and his shadow are back ("drawn again, with 28 thing(s)") |

The game's ticks in the run of 18:20 (two eyes each, 2460x2288 an eye; counted from
the log's tick numbers): 77 a second in third person, 89 in first person. The
runtime showed its own frames at 98 to 120 a second and filled in the rest by moving
the last picture to the head. The run of 18:36 gives no timing: another session's
game ran beside it from 18:39.

A control run on the stand-in OpenVR runtime (`win-chasm-control`, 18:28): the
headset is found, stereo is on, the eyes' dump is written - SteamVR's path runs as
before the second runtime came in.

**The game's interface in the runtime's HUD texture** (runs `win-chasm-hud`,
2026-12-02, 19:02, 19:11 and 19:18, the same runtime and emulated headset; the
pictures are `chasm/captures/*.png` in the runs' folders, taken every 7 or 30 s):

| What | 19:02 | 19:11 | 19:18 |
| --- | --- | --- | --- |
| The build | the interface handed over | and a screen's tick finishes its submit | and a screen's alpha written as one |
| The HUD texture | 2460x1384, beside eye textures of 2460x2288 | the same | the same; the runtime made its textures once (generation 1, format 27) |
| A menu, a film, a loading screen (four stretches: the start, 41 to 58 s, 254 to 266 s, 358 to 363 s) | never handed over: "MISSING in the log" - the run failed | handed over each time | handed over each time |
| How the runtime shows it | - | a panel in its own room, with its laser and its settings - seen through, the room's grid behind the menu (`07-t0050.png`) | the same panel, opaque (`12-t0360.png`) |
| The HUD over the world | on the runtime's panel in front of the player (`mission-third-person.png`) | the same (`03-t0021.png`) | the same; third person with Sam behind it (`13-t0390.png`) |
| The figure's hide (F8, F8 again) | 28 things, drawn again | not in the run (75 s) | 28 things, drawn again |

Why the first run failed: the tick's pictures go to the framework when the submit is
finished, and only a world's tick finished it. A screen's tick shows its picture where
the frame is presented and never came there.

Why the panel was seen through: the framework reads the HUD texture's alpha as the
picture's coverage (read: `session.rs` draws a whole menu "as the game drew it (its
alpha)"), and a screen is a copy of the game's frame, whose alpha means nothing.

In the run of 19:18 the capture named `mission-third-person` shows first person: the
harness's own captures every 30 s stop the script's clock for a second each, so the
scripted ones came 6 s later than in the runs before, after F8.

**The controllers reach the game** (runs `win-chasm-hands`, 2026-12-02, 19:42 and
19:53, the emulated headset's scripts `tools/chasm/mission-hands.toml` and
`mission-hands-head.toml`; no gamepad at the PC). What the runtime says the player's
hands ask for goes to the game as a gamepad's input (docs/architecture.md, "The
player's hands"). Before this commit nothing of the controllers reached the game: the
link did not carry it.

| What the emulated controllers did | What the game did | Read from |
| --- | --- | --- |
| The left stick forward, 3.0 s, third person | the figure came 693 units along the camera's heading | the log (the figure's place) |
| The same, 2.0 s, first person | 406 units | the log |
| The head a quarter turn to the right (the game is told yaw 34051, its camera stays at 17667), the stick forward, 2.0 s | 409 units, heading 33951: where the head looks | the log |
| The right stick to the right, then to the left | the camera's heading from 17667 to 25859 (8192 units, 45 degrees), later from 25866 to 17674 | the log |
| The right trigger six times, third person | six presses of the pad's right trigger; the magazine's count from 19 to 13 | the log; `before-the-shots.png`, `after-the-shots.png` of 19:53 |
| The right hand's A | the pad's right stick pressed (reload), 126 ms | the log; nothing of a reload was read |
| The right stick pressed | the pad's left stick pressed; the camera's mode from 10 to 2 (crouching, by the binding) | the log |
| The menu button, then B, third and first person | Start: the pause menu comes as a screen 0.09 s later (`pause-menu.png`); B: the world again | the log, the captures |
| The left stick forward while the menu is up | nothing: no walk begun | the log |
| The right trigger, first person | the pad's A for 133 ms, no shot: the framework's own hands are in the world, an empty hand's trigger is "use" | the log |

The table of keys is `vr/HandInput.h`, `KeyOf`. With the framework's bindings as they
are (READ: `mechanics.rs`; the right hand fires): the left stick walks and its press
sprints, the right stick turns, its press crouches, its flick up or down changes the
weapon; the right trigger shoots, the right A reloads, the right B is the game's A
(climb, sprint); the left A is "use", the left B the goggles, the left trigger the
gadget; the menu button pauses. Of the game's buttons none of these reaches: aim (the
left trigger), cover (B), mark (the right shoulder), execute (Y), the special weapon,
the whistle.

Not measured: a real headset and real controllers; the weapon's change, sprint, the
goggles, the gadget, hand to hand (read only); the directional keys and A in a menu;
a gamepad at the PC beside the controllers (its stick at rest may hold the figure, an
axis at rest is not sent against it); the stick with the head turned in first person;
a turn while aiming or in cover. A turn asked in a tick in which the camera takes no
look step is dropped, and the log says so (it did not happen in the runs; the line
that says it came after them). The test for
`vr/HandInput.h` was written before the header and never ran red - it could not be
built without it.

**The gun in the hand** (runs `win-chasm-gun`, 2026-12-02, 20:22 to 21:13, the emulated
headset's script `tools/chasm/mission-gun.toml`; no gamepad at the PC; the numbers are
the run of 21:13's where no other is named). In first person the runtime's right hand
takes a pistol from the holster at the right hip, and its shots are the game's
(docs/architecture.md, "The gun in the hand"). Before: the right trigger in first
person was the pad's A and no shot (the last row of the table above).

| What the emulated right hand did | What the runtime and the game did | Read from |
| --- | --- | --- |
| F8: first person | the pistol is registered 0.01 s after the figure is hidden: "in its holster (registration 1, 15 round(s))" | the log |
| To the right hip, the grip closed | "in the right hand"; from then the game is told the gun's line | the log |
| The trigger three times; once with the gun 30 degrees to the right; once with the sight at the eye | five shots counted, the runtime's magazine from 15 to 10; five presses of the pad's right trigger of 83 to 100 ms; the game's magazine from 19 to 14 | the log; `first-person-before-the-gun.png`, `after-the-gun.png` |
| The gun 30 degrees to the right, the head straight | the game is told yaw 23136 to 23150 between the shots, its camera stays at 17667: 5469 to 5483 units, 30.0 to 30.1 degrees | the log |
| At each shot | the game is told the line of before it, 0.00 to 0.32 degrees up; the runtime's own was up to 1.4 degrees above it in the same tick and 8.2 to 9.5 degrees up when the game's trigger was up again, 109 to 125 ms later | the log |
| The sight at the right eye for 4.8 s, a shot within | the pad's left trigger down for 4.77 s, as key D3h and axis E8h, through the shot (without the wait of 250 ms it came up for 51 ms at the shot, run of 20:22). The game did not aim: its camera stayed in mode 10. With the key kept down against the game's own release (below) it aims | the log |
| F8: third person | "the runtime's hands get no gun"; the game is told where the head looks again | the log |

No shot was counted when the pistol was registered or taken, and none without a pull.

Two things put right after that run (runs `win-chasm-gun-trace` of 21:26, before, and
21:35, after; the same script):

| | Before (21:26, and 21:13 for the aim) | After (21:35) |
| --- | --- | --- |
| The sight at the eye: the pad's left trigger held 4.7 s | the camera stays in mode 10: the game does not aim | mode 11 0.22 s after the key goes down, mode 10 again 0.32 s after it comes up: the game aims |
| A key the hands hold | let go by the game in the same tick (read; the log of 21:35 shows the game's release of D2h in every tick of a press) | kept down until the hands let go |
| Where the aim's trace starts at a shot | at the view's place, 44.5 units from the gun's sight (37.2 with the sight at the eye) | at the gun's sight |
| How far what it struck lies from the gun's line, four shots from the hip | 22.6, 23.2, 22.0, 16.9 units | 2.0, 0.0, 0.0, 0.0 units |
| The same with the sight at the eye | 5.3 units | 0.0 units |
| The game's magazine after the five shots | 14 | 14 |

Why the game did not aim: its input update ends with a loop that lets go of every key
that is down in its table and that neither a pad of its own nor the keyboard holds
(docs/engine.md). A press given by the plugin did its work - a shot, the menu - and
was up again within the tick; a hold never became one. The loop's release comes
through the plugin's hook on `CauseInputEvent` and is now kept from the game while
the hands hold the key. The pulses of a press are down for their whole time with it
(80 ms for a shot, 120 ms otherwise), as a pad's are.

**The game's pistol at the hand** (runs `win-chasm-weapon-probe` of 21:49 and
`win-chasm-weapon-hand` of 22:02, 22:14, 22:26 and 22:37, 2026-12-02; the emulated
headset, the script `tools/chasm/mission-gun.toml`, `[Debug] WeaponLog=1`; the numbers
are the run of 22:37's where no other is named). The runtime draws no gun, and the
game's was hidden with Sam: the hand closed round nothing. Now the weapon Sam holds is
drawn where the runtime's gun is (docs/architecture.md, "The weapon drawn";
`[VR] HandWeapon`).

| | Before (21:35, commit 3f0ce9a) | After (22:37) |
| --- | --- | --- |
| In first person, the pistol in the holster | nothing drawn | the game's pistol hangs at the right hip in both eyes, inside the box the runtime draws for its gun (`pistol-in-the-holster.png`) |
| The pistol in the hand | nothing drawn; the hand closed round the box alone | the pistol with its silencer, sight and laser stands upright in the runtime's fist, the barrel ahead (`gun-drawn.png`, `gun-turned.png`) |
| What the figure's hide leaves out | 28 objects | 22: the weapon in the hand and five things on it are drawn |
| The root the game is given for the weapon | the game's own, at Sam's hand | the gun's, in all five calls of a tick (each of the 31 seconds the log looked at in first person; none in the 69 with the figure drawn) |
| The weapon's actor with the gun held level ahead | - | pitch 0, yaw 17667, roll 0; the camera's yaw is 17667 |
| The same with the gun 30 degrees to the right | - | yaw 23137 to 23149: 5470 to 5482 units, 30.0 to 30.1 degrees |
| Five shots, the sight at the eye | five counted, the game aims (mode 11) | the same: five counted, mode 11 from 428.7 to 433.6 |

How it came there, run by run: with the weapon left out of the hide and its root lifted
40 units the pistol stood above the hand's place in both eyes (21:49) - the detour
moves what is drawn. The log of 22:02 gave the layout's second source, the quaternion's
convention and the threads (docs/engine.md, "The weapon in the figure's hand"), and
showed the first build's mistake: it asked for the gun's pose inside the detour and
refused any thread but the game's, and every call came from another - the root was put
in a handful of ticks. Since 22:14 the root is reckoned at the tick's start and handed
over.

One fault found on the way and put right (22:26 before, 22:37 after): at the switch
back to third person the log had "Figure: drawn again" (tick 45546) before "the one in
the hand is the game's to place" (the next tick's start) - Sam was drawn in a tick
whose start had put his pistol at the runtime's gun. The settings were taken at the
tick's renders; they are taken at its start now, and the log of 22:37 has both lines
in one tick (45640), the weapon's first. No picture of that tick was taken in either
run.

**The framework's runtime showed each eye the other eye's picture, in about one capture
of four** (found 2026-12-02, 22:50, on the pistol's pictures; the fault is older and not
the plugin's). Measured with `tools/blvr_eyes.py`: the game's ground lies BEHIND a far
point in such a capture, by as much as it lies before it in the others; the runtime's own
hands are in order in all of them.

| Run | Captures in the mission | The eyes' pictures exchanged |
| --- | --- | --- |
| `win-chasm-gun-trace` of 21:35 (commit 3f0ce9a, before the pistol was drawn) | 7 | 6 |
| `win-chasm-weapon-hand` of 22:26 and 22:37 | 8 and 8 | 1 and 3 |
| `win-chasm-eye-order` of 22:57, a capture every 7 s | 29 | 7 |
| the same run, the plugin's own eye dumps (`[Debug] EyeDumpCount`) | 21 told | 0 |
| `win-chasm-eye-order` of 23:09, the runtime built with the patch below (third person, first person from 400 s, the pistol drawn) | 29 | 0 |

The plugin hands the pictures over in order (its dumps); the runtime exchanges them when
it MOVES a picture - it does that when the picture is more than 2 ms late or the head
has gone 4 mm from where it was drawn (`crates/runtime/src/session.rs`, `warped`). Read
in `crates/runtime/src/warp.rs` at the framework's commit ec7ea6f: the eye's own picture
is drawn first, then the other eye's "where it has nothing real", a little farther along
each ray - but a picture without depth is drawn as far everywhere, both at the depth
0.99999, the test is less-or-equal, and the second draw takes every pixel. The link
gives no depth yet, so every moved picture was the other eye's. The change of one line
(the other eye's far points a little farther) is the first commit on the fork's
`blvr-patches` branch (until 2026-12-04 `chasm/patches/0001`); the runtime has to be
built with it (AGENTS.md). Not measured with it: a turning or walking head, a
real headset - in the run of 23:09 the head stood still but for one look down. Before
it 7 of 29 such captures were exchanged. Not reported to the framework's author yet: the player's to decide.

What it means for the pistol's pictures above: in an exchanged capture the pistol lies
6 to 7 cm beside the runtime's hand, to the left in the left picture and to the right
in the right one (`gun-drawn.png` of 22:37) - the exchange, not the pistol's place. In
the captures in order (the holster, 419.9 s, `gun-turned.png`) it lies in the hand in
both pictures.

Not measured, not there:

- **The pistol's fit in the hand** is judged from the captures on the emulated headset
  that are in order:
  the grip lies in the fist, the pistol stands in the upper part of the gun's box. The
  model's root is taken to be at the grip of the gun the link registers (derived, not
  measured); a real headset will say how far off that is.
- **The frames at the changes**: taking the gun, putting it back, first person on and
  off. The order of what the plugin does is in the log; no frame was looked at. The
  hide reaches the renderer some ticks after it is asked - how many is not measured
  (the hold of four ticks rests on the list seen two ticks on).
- **Walking with the pistol.** The root is reckoned on where the view stands at the
  tick's start; the eyes are rendered on where it stands at the tick's end. Walking,
  the pistol should trail the hand by a tick's way - about 3 cm at a run. Not run.
- **Which weapon.** The weapon drawn is whatever Sam holds; with the rifle chosen in
  the game the rifle stands at the pistol's place. With nothing in his hand nothing is
  drawn. A film that takes the weapon from his hand: not run.
- A bullet's path and the muzzle's flash: whether they start at the moved weapon is
  not looked at.
- The DirectX 9 executable: the site's pattern matches there, no run.
- `Director.cpp` stands at its 1000 lines and `GazeHooks.cpp` at 946: the next change
  to either has to split it.
- **Where a bullet goes** is read from the aim's trace only: the place it struck lies
  on the gun's line (the table above). That a shot goes to that place is read in the
  game's code and measured for the head's gaze (docs/engine.md), not for the gun; no
  run looked at a bullet's mark. The bullet's own path still begins at the game's
  hidden gun, so a thing between that gun and the place struck stops it.
- What aiming does to the picture and to the figure in first person: the view's place
  stays (the figure rises 5 units), more was not looked at. Whether the game should
  aim all the time a gun is in the hand - its shots from the hip scatter - is open.
- The other keys held: sprint, the gadget, and a press of 120 ms that the game may
  now take for a hold where it took it for a tap before. Not run.
- **The rounds were two counts** - the runtime's magazine held 15 and filled from its
  own pouches without end. Since 2026-12-03 they are the game's (below, "The game's
  rounds in the runtime's gun"); not run on Windows yet.
- A reload: a magazine seated is a press of the game's reload key in the unit test
  only; the Windows script seats none. On Linux one does (below, "Reloads by hand").
- Which of the game's weapons fires is whatever Sam holds - the pistol at this
  checkpoint. A change of weapon does not change the gun in the hand.
- What else the game picks by its camera's look (a thing to use, a mark) goes by the
  gun while it is held. Walking with the gun pointed aside. Both not run.
- The green line in the captures is the pistol's laser: it starts at the weapon and
  goes with it (`gun-turned.png` of 22:37).
- The tests: `tests/HandGunTest.cpp` was written before `vr/HandGun.h` and its first
  version never ran red (it could not be built without the header). The line kept
  through a shot ran red against a stub that kept nothing (4 checks), then green.

**Under Proton, on Linux** (2026-12-03, GE-Proton11-5: Wine 11.0, DXVK 3.0.2; the
framework's programs and `blvr_chasm.dll` as built on Windows on 2026-12-02, the plugin
built here; the emulated headset). Until this day the port had only run on Windows.

| Step | What was met | Run |
| --- | --- | --- |
| The runtime alone | Started through `rustvr-xrsim run` it found no headset: "the loader was unable to find or load a runtime". The OpenXR loader does not read `XR_RUNTIME_JSON` in a process of high integrity, and under Wine every process is one (derived: with the emulated headset as the prefix's active runtime in the registry it runs). Then 120 frames a second and a capture | the probe (`tools/blvr-run.py --chasm` does the same since) |
| The game beside it | The plugin finds the runtime, reads the headset and gets head poses; the runtime says "adapter connected". No picture: "opening shared texture ... by name on a helper device: Not implemented (0x80004001)" - DXVK's `OpenSharedResourceByName` is not implemented (the same text in DXVK 3.1.1's `d3d11.dll`) | `chasm-linux` |
| With the kernel asked for the name's handle (`render/SharedByName.h`) | "the kernel has no handle for 'Local\RustVR_blvr_slot1_g1_eyeL_0' (status C0000034)": the texture has no name. The runtime's DXVK log: "Naming shared resources not supported", nine times - its share call failed and it fell back to sharing without a name. READ in DXVK 3.0.2's `d3d11_resource.cpp`: `CreateSharedHandle` hands the caller's SECURITY_ATTRIBUTES to the kernel as if it were the security descriptor itself; the runtime shares with security attributes (`crates/protocol/src/link.rs`, `Security::for_this_user`). Derived, not measured in Wine's own words: Wine refuses that descriptor | `chasm-linux-shared` |
| The same, the runtime sharing without security attributes | "opened by the kernel's handle for its name - the device answers 00000000", "targets generation 1 (2460x2288 per eye)", "the runtime takes the eyes' pictures"; the runtime: "the game's picture is shown 8 ms after its frame". The start screen stands as the runtime's panel in both eyes (`chasm/captures/04-t0120.png`) | `chasm-linux-nosa` |
| Into the mission (`[Debug] FrameMode=2`; in a window the Fusion Mod's Alt+Enter loop holds the start screen, 1000 requests in the run before) | The world in both eyes of the emulated headset, third person, Sam in it (`chasm/captures/04-t0120.png`); the game's ticks 96 to 120 a second (two renders of 2.7 and 2.5 ms), the runtime counts the game's pictures at 106 to 119 a second | `chasm-linux-mission` |

In those two runs the runtime was an experiment: a copy of `rustvr-play.exe` with one
letter of its security descriptor's text changed, so that it went on without one. In
its place since 11:20 the same day: `chasm/patches/0002` - under Wine the framework
shares a texture without security attributes (it knows Wine by ntdll's
`wine_get_version`) - and a runtime built with both patches.

| | The experiment (`chasm-linux-mission`) | The patched runtime (`chasm-linux-built`, 11:19 and 11:23) |
| --- | --- | --- |
| The runtime and `blvr_chasm.dll` | built on Windows on 2026-12-02, the runtime's text changed by hand | built on Linux from the pinned commit with `chasm/patches/` (`chasm/cross-linux.sh`) |
| "opened by the kernel's handle for its name - the device answers 00000000" | yes | yes, in both runs |
| "the runtime takes the eyes' pictures" | 8.3 s into the plugin's log | 7.9 s and 8.7 s |
| The mission in both eyes of the emulated headset | yes | yes (`chasm/captures/`) |

The game's ticks in the runs of 11:19 and 11:23 (55 to 71 a second, other sessions'
builds ran beside them) say nothing against the 96 to 120 of the run before.

The fault itself is DXVK's (`CreateSharedHandle`, still in its master of 2026-12-02)
and is not reported: its issue form asks whoever reports to confirm that the text is
not a language model's, so the report is the player's to write. Opening by name
through the kernel is the plugin's own, for as long as DXVK does not do it, and only
where the device answers "not implemented" - never on Windows.

**First person on Linux** (`chasm-linux-first-person`, 11:37 and 11:42, `[VR]
FirstPerson=1` from the start, the emulated headset's script `tools/chasm/linux-look.toml`):
Sam and what he carries are kept out of the eyes' pictures 0.03 s before the world
comes; the runtime's arms, legs and hands are drawn, the game's pistol hangs at the
right hip, the right hand follows the script (`chasm/captures/first-person-*.png`).

One fault found there and put right - the pistol went out of the pictures for a tick:

| | Before (11:37) | After (11:42) |
| --- | --- | --- |
| "Weapon: the one in the hand is hidden again", then drawn again 8 to 20 ms later | 4 times in 95 s | 0 |
| "Gun: the runtime has no gun of the game's", back 8 and 10 ms later | 2 | 0 |
| What the link says | nothing | 3 times "the gun's state stands in from the tick before - its objects' states could not be read" |

Why: the runtime writes its objects' states under a sequence lock and a reader gives up
after 64 tries (READ: the protocol's `seq_read_into`); a runtime kept from its work in
the middle of a write left a tick without the gun's state, and the plugin took that for
"no gun". The link now gives the last state for up to 250 ms (`chasm/src/gun.rs`,
`GunMemory`). The Windows run looked at shows no such tick (`win-chasm-eye-order` of
23:09: none in its 32 s of first person); under Proton, with other sessions' work on the
machine, it came every few seconds. No single frame of such a tick was looked at, before or after.

**The gun in the hand on Linux** (`chasm-linux-gun`, 12:57, the script
`tools/chasm/linux-gun.toml` - mission-gun.toml's moves, 373 s earlier):

| What the emulated hands did | What the game did (the log) |
| --- | --- |
| The left stick forward, 2.5 s | the figure came 734 units |
| To the right hip, the grip closed | "Gun: in the right hand" |
| The trigger five times - three from the hip, one with the gun 30 degrees to the right, one with the sight at the eye | five shots counted, the runtime's magazine from 15 to 10; at each the aim's trace started 0.0 units from the gun's sight and struck 0.0 to 0.1 units off the gun's line |
| The sight at the eye for 5.2 s | the pad's left trigger (D3h) down for that long; the camera's mode went from 2 to 3, 0.22 s after the key, and back to 2 0.32 s after its release. The Windows runs had 10 to 11 with the same times: there the figure stood, at the Linux save's checkpoint it crouches (mode 2). Derived: 3 is aiming from the crouch, and the game aims |
| The pistol in the pictures | in the runtime's fist, the barrel ahead (`chasm/captures/gun-drawn.png`); out of the pictures for no tick (the link carried the gun's state twice) |

Not done on Linux: third person and back. A key tapped by the plugin (`[Debug] TapKeys=75:F8`)
does not switch to first person - it goes past the plugin's own listening (run of
11:23: the key goes down and up, no "Figure:" line). The eyes' order in the captures is
not checked here (`tools/blvr_eyes.py` measures with a PowerShell script).

**The game's rounds in the runtime's gun** (`chasm-linux-game-ammo`, 17:28 and 17:57;
the same script, and the game's reload key tapped at 60 s, `[Debug] TapKeys=60:PadR3`).
Each tick the plugin reads the ammunition of the weapon in Sam's hand (`vr/GameAmmo.h`;
docs/engine.md, "A weapon's ammunition") and tells the link. The runtime's pistol
arrives holding the game's rounds, and a magazine from its pouch holds what the game's
reload would leave in the magazine (`chasm/src/gun.rs`, `pouch_rounds`).

| | Before (`chasm-linux-ammo-watch`, 16:17) | 17:28, the link's interface 4 | 17:57, interface 5 |
| --- | --- | --- | --- |
| The game's pistol at the start | 12 in the magazine, 23 in reserve (object dumps of 15:41) | 12, one in the chamber, 23 | the same |
| The runtime's pistol arrives with | 15, its own | 12 and one in the chamber | the same |
| Five shots: the runtime's magazine / the game's | 15 to 10 / 12 to 7 (dumps of 15:41) | 11 to 7 / 11 to 7, both with one in the chamber | the same |
| A magazine from the pouch holds | 15, as many as the hand takes | 12 at the start, then 11 (derived from the link's sum once the chamber was read; not in the log) | 12 all through (the link logs a change: none) |
| After the game's own reload (the tapped key) | | the game 12, one in the chamber, 18; the runtime's gun still 7 | the same |

The 11 was one short: the game's reload fills the magazine and keeps the round in the
chamber, so a magazine seated beside the runtime's chambered round has to hold 12. The
link now gets the magazine and the chamber apart (interface 5) and no longer subtracts
the runtime's chamber; its test with the run's numbers failed with 11 before the change
and passes after it.

A reload the game makes by its own key, or by itself, does not reach the runtime's
gun: the framework gives a gun its rounds only as it arrives (its `rig/mod.rs`,
`load_game_magazine`). The game's rounds reach the hand through the pouch.

**Reloads by hand** (`chasm-linux-hand-reload`, the script
`tools/chasm/linux-reload.toml`: linux-gun.toml's moves, then the magazine out with A,
a fresh one from the pouch at the left of the belt and up into the pistol, four times
until the game's rounds are gone, and a last reach into the pouch). The plugin presses
the game's reload key in the tick a magazine is seated (`vr/HandGun.h`). Runs of 18:24
and 18:29 (the first two reloads), of 19:56 with the link before the fix below, and of
20:01 and 20:05 with it. The counts are the plugin's log: the runtime's as magazine +
chamber, the game's as magazine + chamber / reserve.

| What the hands did | The runtime's pistol | The game's pistol |
| --- | --- | --- |
| Five shots | 7 + 1 | 7 + 1 / 23 |
| A: the magazine out | 0 + 1 | 7 + 1 / 23; the game knows nothing of it |
| A magazine from the pouch seated | 12 + 1, the reload key in the same tick | 12 + 1 / 18, 1.5 s later |
| Thirteen shots | 0 + 0 | 0 + 0 / 18, and 1.7 s later, with no key, 12 + 0 / 6: the game reloads by itself |
| A magazine from the pouch (12) seated | 11 + 1, the key | 12 + 0 / 6 still: the key changes nothing on a full magazine |
| Two shots, then the third reload | 9 + 1, then 12 + 1 | 10 + 0 / 6, then 12 + 1 / 4: the reload put a round in the chamber |
| Thirteen shots | 0 + 0 | 0 + 0 / 4, then by itself 4 + 0 / 0 |
| The fourth reach into the pouch, 19:56 | the hand comes back empty: the pouch hands 0 | 4 + 0 / 0, out of the hand's reach |
| The same, 20:01 and 20:05 | 3 + 1, the key | 4 + 0 / 0 still; the game's HUD says "NO SPARE MAGS" |
| Four shots | 0 + 0 | 0 + 0 / 0 |
| The last reach | the hand comes back empty: nothing is left | |

Between a magazine thrown out and the game's reload the two counts differ, as they
should: the game knows nothing of the throw, and it reloads an emptied gun by itself
while the runtime's waits for the hand. Outside those spans they differed for no more
than the tick the game takes to fire, under 20 ms (the 37 shots of 20:05). The HUD
showed the game's counts: 11 and 18 after the first reload, 10 and 6 after the second
(pictures of 18:29).

The pouch was empty once the game's reserve was gone, though the game's magazine still
held rounds: the game had loaded the reserve's last 4 itself. `pouch_rounds` now gives
what the game's magazine and reserve hold together, at most a magazine; it is empty
only when the game has nothing left but a round in the chamber. Its test with the run's
numbers (4, none in the chamber, 0) failed with 0 before the change and passes after it.

Open: a shot while the game's reload runs (1.5 s). The magazine out, a shot from the
chamber, then a reload: the game's reload then puts a round in its chamber that the
runtime does not have, one round more for the game (derived from the third reload, not
run). Other weapons, the game modes the reload treats apart, Windows.

**The player's first game in a headset** (2026-12-03, 22:36, `play-test-chasm`, SteamVR,
the player's own words): grabbing the pistol, shots, hits and their marks, the head's
depth, the pistol in the fist, the body, crouching, the goggles, walking and smooth
pictures worked; snap turns only sometimes; no magazine found, so no reload; menus
only with the keyboard. What was found and done (runs `win-chasm-fixes` of 2026-12-04,
09:31 and 09:41, the script `tools/chasm/mission-fixes.toml`):

| | Before | After |
| --- | --- | --- |
| Snap turns while the camera blends (kind 4: the rest after the mission's entry, between walking and aiming) | lost: eight turns from 68.6 to 73.0 s all began at heading -28674 (the player's run) | the turn waits a tick, the blend is ended the game's way, and it holds: 17667 to 25859, on to 34050, back to 25858 (09:31) |
| The magazine from the pouch | drawn by nobody: the game draws its pistol at the gun, the runtime only models it has | a box in the hand (`magazine-in-the-hand.png`) |
| Where the pouches are | zones only, a faint tick in the controller | amber marks while the gun has no magazine (`pouches-shown.png`); at their whole reach they filled the view looking down, a third of it since (not seen yet) |
| The laser on a menu | moves nothing | puts the game's cursor where it points: the laser met the panel at 0.58, 0.57 and the cursor was written at the same point of the menu's part of the frame (09:31) |
| The laser's trigger on "Resume game" (09:41) | - | the button goes down and up, the game does not resume |

Why the turns were lost (READ, docs/engine.md, the camera's states): kind 4 is the game's
blend from one camera state to the next; its look gives the state it comes from, turned
by its share of the way, and at rest that share stays 0 until the figure moves. Why the
click does nothing is not known: the menus' hover asks whether the game's window is in
front (READ: 0x0191FDB0), and in the run of 09:56 the log said at the click: "the window
in front is another" - the harness's hidden desktop never gives it. So the click is not
judged until the game's window is in front: in the player's own play.

**The long gun in the hand** (run `win-chasm-weapons` of 2026-12-04, 09:56, the script
`tools/chasm/mission-weapons.toml`). The runtime's hands get a gun for each of the
game's weapons the inventory holds: the pistol at the right hip and the long gun over
the right shoulder, held with both hands (`chasm/src/gun.rs`, interface 6). The game
follows the hand (`vr/Armoury.h`): a gun drawn that the game does not hold is asked of
the game (game/Sites.h, RequestWeapon), and its shots wait for the swap.

| What the emulated hands did | What the runtime and the game did (the log) |
| --- | --- |
| F8: first person | both guns registered: "a pistol in the right hip holster with the game's 19 round(s)", "a long gun over the right shoulder with the game's 61 round(s), magazines of 60" |
| The right hand over the shoulder, closed | "the hand holds the long gun, the game the slot 2's - the game is asked for it"; the game's weapon is the first slot's 0.39 s later |
| The left hand on the foregrip, three shots | three shots counted; the game's long gun from 60 to 56 - four rounds: one press fired two |
| The long gun back over the shoulder, the pistol from the hip | the game is asked for the pistol; its slot in the hand 0.38 s later; a shot, the pistol from 18 to 17 |

The game's long gun is drawn at the runtime's long gun (`long-gun-in-both-hands.png`):
along the barrel, the right hand at its magazine rather than its grip - its fit is
the pistol's way of reckoning with the long gun's grip, not measured. The press for a
long gun's shot is 30 ms since (`vr/HandGun.h`, kLongGunShotDownMs): in the same run of
10:06 three shots took the game's long gun from 60 to 57 and the runtime's alike, the
swaps 0.38 and 0.42 s, the pistol's shot one round.

The game's fire mode and rate (game/EngineLayout.h, kAmmoFireMode; vr/GameAmmo.h,
FireOf): the long gun "fires on while its trigger is held, 12.5 rounds a second", and
the runtime's long gun fires so too (the link's interface 7, `blvr_chasm_gun_fire`).
Each of the runtime's shots is a press of the game's trigger of its own (30 ms down, 30
up). Runs `win-chasm-long-gun` of 2026-12-04, script `tools/chasm/mission-long-gun.toml`:

| | 10:56, the game's trigger held from shot to shot | 11:05, a press a shot |
| --- | --- | --- |
| Three pulls of 0.18 s | the runtime 3 shots a pull, the game 4 rounds a pull | the same counts in both |
| The trigger held a second | 12 shots, 12 rounds | the same |
| Up to the reload | the runtime 39 left, the game 36 | 21 shots, 21 rounds: 39 and 39 |
| The magazine out with A, one from the belt's pouch seated | the game reloads: 60 and one, 36 in reserve | 60 and one, 39 in reserve |
| Shots after it | | 4 shots, both at 56 |

Not done: the
special weapon, a burst (fire mode 3) and a change of mode, the
weapons drawn while holstered, a swap the game refuses (in cover, hanging).

### Cover and hand to hand (started 2026-12-04)

The player wants to try, in first person: leaning on a real wall for cover, and a
takedown three ways - the game's animation on both, on the guard alone, none (a punch).
All of them need to know what Sam is doing, so that comes first.

- **What Sam is doing** (vr/FigureMove.h with its test, vr/FigureMoveGame.cpp;
  game/EngineLayout.h, kPawnStateMachines): the pawn's three state machines and their
  current states, read from the disassembly and measured. The log names each machine's
  state whenever it changes ("Figure: state machine 0 is in .?AVUMovementState@@
  (moving)"); the states are sorted into moving, cover, hand to hand, climbing, mark and
  execute, other. Seen so far: moving, the interaction on the mission's way in, no state
  while loading. Not seen yet: cover, hand to hand, climbing - no wall and no guard stand
  where Sam starts.
- **Cover in first person**: a grip squeezed on top of the head is B (vr/HandInput.h).
  Runs `win-chasm-moves`, script `tools/chasm/mission-moves.toml`:

| What the hands did | 11:43 | 11:53 |
| --- | --- | --- |
| The left hand's grip at the chest, right side | no press | no press |
| The left hand's grip at the chest, left side | | no press, also in third person |
| The left hand's grip on top of the head | | the runtime's head-top gesture, in first and in third person |
| The right hand's grip at the chest | | the runtime's chest gesture; it went to the game as B |
| A punch, 5.5 m/s forward | X, in first and third person | the same |

  The chest was the first choice and is not used: the left hand's never comes, the
  right hand holds the gun. Sam's state stayed "moving" with each B and X: nothing to
  take cover at or to take down there.
- **A takedown by a punch** needs nothing new: the framework's strike is a press of X,
  the game's hand to hand. What the game shows in first person meanwhile is not known.

Next: the player's game in the headset, a cover and a takedown, the log read after it.
Then, by what it shows: the view held while the guard alone is animated, or third
person for the takedown, or leaning (which needs the game to say where a wall is: the
runtime does not know the game's walls).

### Sam's body (started 2026-12-04)

The aim: Sam's own body posed by the player's (the runtime's body pose), in place of
the runtime's stand-in body - the game's suit, light and shadow. The plan: the legs and
hips from the game's animation, the upper body and arms from the player's, the arms
reaching for the runtime's hands; the game's animation alone for takedowns and
climbing.

**Step 1, done: what is written into Sam's bones is what is drawn.** The game works an
animation model's bones out in the world in one function (game/Sites.h,
AnimWorldPose), and the draw of a skinned mesh copies them from there
(game/EngineLayout.h, kModelWorldBones). `[Debug] BoneProbe` (vr/FigureBonesGame.cpp,
vr/FigureBones.h with its test) writes a scale into a bone and every bone under it,
after that function, for a stretch of seconds. Run `win-chasm-bones` of 12:50, third
person, the head (slot 12 of the game's bones of common use) and its 75 bones below at
scale 0 from second 395 to 425 of the log:

| Capture (the harness's clock) | Sam's head |
| --- | --- |
| 383, 393 | there |
| 403, 413, 423 | gone, the goggles with it; nothing else changed, no tear in the mesh |
| 433, 443 | there again |

The bones were worked out about 150 times a second for the figure, half of them on the
game's thread; the scale was written each time while the probe acted. The skeleton (in
the log): 162 bones with human names - Hips, Spine to Spine2, Neck, Head, arms, five
fingers of three bones a hand, legs, and 75 bones under the head (the face, the eyes, the goggles). The
weapon in the hand hangs on bone 29, RightHand.

**Step 2, built, not working yet: the arms posed to the player's.** `[VR] FigureBody=1`
(a trial, off by default; vr/FigureBonesGame.cpp, vr/FigureArms.h with its test): in
first person the figure stays drawn, its head and the 75 bones under it at scale 0, its
arms posed to the runtime's body after AnimWorldPose, and the runtime is told the game
draws the body (kStateDrawsBody, the protocol's GS_DRAWS_BODY). The runtime's body comes
through the link's interface 8 (`blvr_chasm_body`: 22 joints in tracking space) and is
put into the engine's space as the runtime's gun is (vr/GazeHooks.h,
TrackingInEngineNow). The arm: the shoulder stays the game's; the upper arm turns so the
elbow lies where both bones reach the runtime's wrist, bent towards the runtime's elbow;
the forearm turns to the wrist; the hand turns so its frame (from the wrist to the
middle finger's knuckle, from the little finger's knuckle to the index finger's) is the
runtime's hand's (the protocol's canonical frames, world.rs "Body"); each turn takes the
bones under it along. Which fingers are 1, 2 and 4 is DERIVED from the names.

Runs `win-chasm-body`, script `tools/chasm/mission-body.toml` (four poses of the hands
held 6 s each, then the pistol drawn):

| | 13:15 | 13:26 (the same, with the places in the log) |
| --- | --- | --- |
| First person with FigureBody | posed: "the figure is posed by the runtime's body" | the game's thread stopped in the tick it went into first person; nothing more in the log, the runtime warned it stopped answering |
| Arms posed | about 290 a second, both arms; the wrists 0.0 units from the runtime's in every 5 s | - |
| The runtime's own body | gone, as asked | - |
| In the captures | no arms, no hands; a dark shape at the bottom of the view that moves when the hands' pose changes (`81-t0409` .. `90-t0454`) | - |
| The pistol drawn by the script | not drawn (still "in its holster") | - |

Not known: why no arm is seen while the log says each wrist is on the runtime's (the
targets may stand elsewhere than the view thinks; the dark shape may be the posed arm
right at the camera - GUESSED); why the second run hung. The one change since then: the
bones' hook and the game's thread never wait for each other any more (each takes the
lock only where it is free, and otherwise leaves things for that once) - one candidate
for the hang removed, the cause NOT found. The log now gives, every 5 s, the runtime's
head, the figure's head bone, and each arm's shoulder, elbow and wrist of the runtime
and of the figure, in the engine's space: the next run says where the arms stand.

**The player's first look, 2026-12-04 14:24** (play-test-chasm, a real headset, the
Paladin's hub, `[VR] FigureBody=1`, 66 s posed, no hang): the window's pictures show
Sam's own arms and hands following the player's - both hands spread out to the sides,
one raised with the watch on its wrist, his legs and boots below from the game's
animation (`shot-02-t0030`, `shot-03-t0045`, `shot-04-t0060`). The arms were posed 360
times a second; in the log's samples each of the figure's wrists stood 0 to 7 cm from
the runtime's, at most 13 to 62 cm off within a 5 s span (the runtime's wrist beyond
Sam's reach: his shoulders stood 20 to 45 cm from the runtime's). At the bottom of the
view the inside of his collar shows: the view stands 0.5 m over the figure's middle
(`FirstPersonHeight`), and Sam's head bone was 18 to 25 cm above the runtime's head in
the samples - the eyes are in his neck. Why the emulated headset's runs showed no arm in
the mission is not known (its hands may have stood out of view).

**Step 3, built, not seen yet: the view at Sam's own eyes.** While the figure is posed,
the view stands at the middle of its eye bones (LeftEye, RightEye; the head's bone where
they are not found), taken from its place and followed smoothly - a time constant of a
quarter second, so a step's bob is mostly left out and a crouch comes through within a
second (vr/ViewBase.h, EyesFollow and ViewPlace with their tests; vr/FigureBonesGame.cpp,
FollowEyes). `FirstPersonHeight` and `FirstPersonAhead` are not used then. The log gives
every 5 s the eyes from the figure's place as seen and as followed. Not run.

**The player on the feel (2026-12-04):** the arms are fine; starting, stopping and
turning are heavy, and the body lags when looking about - Sam's body as the game moves
it. Three answers, none run yet:

- The view takes only the eyes' height; across it keeps to the place and
  `FirstPersonAhead` (riding the body's lean of some 0.4 m would lurch it at each
  start).
- The torso turns with the player's (vr/FigureArms.h, TorsoTurn): the spine and all on
  it about the upright, so the shoulders' line is the runtime's, at most 70 degrees from
  the hips the game keeps; then the arms.
- `[VR] DirectWalk=1` (a trial, off by default; vr/DirectWalk.h with its test,
  vr/DirectWalkGame.cpp): Sam's walk is root motion (READ: 0x009B0980 sets the pawn's
  velocity from his animation root's move, then the physics sweeps him by it; the ramp is
  the walking state's start, plant, stop and turn clips). A tap between the two
  (game/Sites.h, RootVelocity) sets the velocity again in first person while he walks:
  along the direction the game took from the stick, at the stick's share of
  `DirectWalkSpeed` (2.5 m/s, DERIVED from 6.93 m in 3 s with the stick held, run of
  2026-12-02), at once; up and down stay the game's. Unknown until run: whether the
  controller's +578h is the world direction, whether the animation's root then pulls
  the pawn back next frame, how the legs look.

**The player's list of seven (2026-12-04), built:** all trials, off by default, the
switches in `[VR]`; each with a pure header and its test (C++ 57, the link's 27).

| # | What | Switch | Seen in a run |
| --- | --- | --- | --- |
| 1 | The game's animation in a takedown, a climb, cover: the player poses torso and arms only while Sam walks, glided over 0.25 s | FigureBody | the switch "the player poses the torso and the arms" in first person |
| 2 | Sam faces where the player's hips face as he walks | DirectWalk | walked: W held 4 s, 10 m at 2.4 m/s, started and stopped at once (run `win-chasm-near` of 2026-12-06) |
| 3 | Fingers 1 to 4 curl as the player's (the link's interface 9) | FigureBody | not seen |
| 4 | The torso moved (at most 0.3 m) and turned (at most 70 degrees) to the runtime's shoulders | FigureBody, FigureTorso | posed; see below |
| 5 | The interface in pieces at the gun and the wrist (the link's interface 10) | HudPieces | 5 pieces handed over; of the interface only the objective seen |
| 6 | Leaning on a wall takes cover through the game's own cover probe | LeanCover | not: no wall where Sam starts |
| 7 | A strike at a guard knocks it out the game's way, no takedown | PunchKnockOut | not: no guard where Sam starts; in the headset (2026-12-09) no guard fell - see below |

Runs `win-chasm-walk` of 15:41 and 21:35 (all on): in first person a large dark
surface with a stretched woven pattern covers the bottom of the view, in both - also
after the view was put at Sam's eyes and the whole figure drawn under it (21:35: the
eyes 15 and 14 units from his place, 28 over it - he crouches). GUESSED: the jacket's
lower part, weighted to bones that hang on the hips, stretched between the hips the game
keeps and the torso moved and turned (item 4); `FigureTorso=0` tells. (Wrong - found
2026-12-06, below: the view stood beside Sam's eyes.) The emulated
left stick reached the game in third person before (run of 09:31) but not in these
first-person runs; not known why. The player's own headset is the test for all of it.
(Found 2026-12-05: those keys were never played - the emulated headset's script clock
runs slow, tools/chasm/mission-crouch.toml has the numbers.)

**For the headset test (2026-12-05), built and run:** all in `win-chasm-crouch` of 20:41
(the new build) against `win-chasm-crouch-before` of 20:51 (the build of 1c37045), the
same script.

| What | How | Seen in the run |
| --- | --- | --- |
| A mark in the log | the dump key ([Debug] EyeDumpOnKey; F11 in play-test-chasm.cmd) writes "Mark n" beside its four pictures of the eyes | "Mark 1", eye-00 to eye-03 |
| A trial turned over in a run | [Debug] TrialKeys (vr/TrialKeys.h; F4 TakedownOwnBody, F5 FigureTorso, F6 FigureBody, F7 DirectWalk in play-test-chasm.cmd), through the plugin's settings | F5 off and on, F6 off and on (the model taken anew), F4 on - each in the log |
| A takedown with the player's own body | [VR] TakedownOwnBody: in hand to hand the player's torso and arms stay the player's | not: no guard where Sam starts |
| The runtime's crouch by the player's duck | Sam's stance (the pawn's +B24h, docs/engine.md "Sam's stance") and his eyes over his feet told to the runtime; its view compensation held up the eyes the view follows (vr/FigureCrouch.h) | the table below |
| The goggles by hand | [VR] GogglesGesture: the off hand held before the eyes a fifth of a second, pulled down 12 cm within half a second | the goggles' button 110 ms, the hand 13 cm before the eyes |

The duck, the script's head 45 cm down while Sam stands and up again; the runtime's head
in the engine's space (its height is the view's), world units:

| | standing | head down | head up again |
| --- | --- | --- | --- |
| before (1c37045) | 557 | 433 - down 1.23 m: the head's 0.45 and Sam's crouch's 0.78 on top | 479 - Sam stays crouched: the runtime pressed nothing, the game "standing" to it |
| after | 557 | 512 - down the head's 0.45 m; the runtime held the view up by 0.79 m | 557 - the runtime pressed crouch again, Sam stood (stance 0) |

Earlier the same day (run of 20:21) the duck came while Sam still crouched: the runtime
saw "crouched" and pressed nothing, as it should; the build before would have stood him
up (DERIVED from its mechanics.rs). Not shown by the pictures: the emulated headset's
captures of the two runs differ little to the eye (the horizon stays where the eyes
look); the numbers are the evidence.

On the way: the game's camera mode 2, taken for "crouched", is no crouch (docs/engine.md,
"The player's camera"); Sam's eyes stand 1.56 m over his toes at 100 units to the
metre, the first measure that fits the scale (docs/engine.md, "Units").

**The headset's session of 2026-12-09** (`play-test-chasm/20261209-221327`, the player,
all trials on) and what came of it the same night.

| What the player said | What the log and the captures show | Done | Checked |
| --- | --- | --- | --- |
| Ducking: Sam crouches, then the view goes back up to standing | MEASURED: the view stayed 163 to 168 units over Sam's place while that went 100 to 57 - the runtime's account held it up by all of Sam's crouch (0.86 m) | `[VR] DuckLowersView` (on): the view is held up by the head's real way down at most, so it stands at Sam's crouched eyes (`vr/FigureCrouch.h`, `ViewHold`; the link's interface 11 carries the duck's depth) | run `win-chasm-duck` of 22:54: a 12 cm duck and a 45 cm crouch each take the view 0.80 m down, both back up |
| Silencer and the rest float in the air | MEASURED in runs `win-chasm-parts`: the parts stood at the runtime's gun, the weapon's mesh hung in Sam's posed hand (docs/engine.md, "What is on a weapon") | a copy of the weapon's offset is known too (`vr/HandWeapon.h`, `IsWeaponOffset`) | run of 23:15: the pistol at the runtime's gun with its parts on it, level, pitched, moving |
| One aims above where the gun shoots | MEASURED: all 12 shots' aim traces lay on the runtime gun's line (0.0 to 0.8 units off). DERIVED: the mesh the player aimed with was the one in Sam's hand, not along that line | the same change | not: where a bullet lands against the barrel now, in the headset |
| (not said) a gun let go of away from its holster | MEASURED three times: the runtime's gun lies in its room, unseen; the game drew a pistol in Sam's hand that does not shoot | that weapon and what is on it are not drawn while the runtime gives no gun (`HandPartsHidden`) | run of 23:15: the hand empty after the let-go. The runtime's own "guns you let go of return to their holster" is off by default (READ, its settings.rs) |
| The goggles' gesture is not reliable | MEASURED: one press by the gesture; the other switches came by the left B button | the gesture's place and pull loosened, tries that come to nothing logged ("Goggles:") | tests only; by how much the tries missed is GUESSED |
| Space for cover to cover is missing | MEASURED: both cover-to-cover moves came 0.13 s after the game's A from the runtime's "use" - the mapping is there: the trigger of an empty hand, the left controller's lower button | the test script's help says so | - |
| The strike knocks no guard out | MEASURED: five strikes - two with no guard within 3 m, one at a guard, two with none at a fist. Which of the game's gates dropped the one at a guard: NOT KNOWN | the game's own death without an animation (+506h = 3, reaction 0; docs/engine.md, "A guard's death by damage"), reach 0.65 m (was 0.45), the guard's words logged before and after | tests only; no guard in the harness |
| Leaning takes cover: yes | MEASURED: the probe found a wall and the cover state followed in the next tick, four times; the stance word is 3 in cover | - | - |

Open from it: `TakedownOwnBody` untried; in cover and while dying the view is partly
inside the body (captures at 151 s, 272 s to 302 s); a dark stretched surface in one
eye at the picture's bottom while the head looks down at the body (runs
`win-chasm-parts`, both builds; whether it is the one found on 2026-12-06 again is not
known); the runtime leaves a crash dump when the harness ends it (seen 2026-12-05, -06,
-09; not looked into).

**The dark stretched surface in first person, found (2026-12-06).** The view stands over
Sam's place at his eyes' height (vr/ViewBase.h, ViewPlace), and the whole figure was
moved so his eyes stood there - and then his torso was moved and turned to the
runtime's shoulders, carrying the head along. So the view stood up to 18 units beside
his eyes, swaying with his idle animation (about every 4 s), and from there the inside of
his neck and the head's mesh, drawn together at its bone, crossed the picture. Now the
torso is posed first and the figure moved under the view after (vr/FigureBonesGame.cpp,
ChangeBones); the arms are posed last, so the hands still reach the player's.

Run `win-chasm-near` of 2026-12-06 (the head still, the hands at rest; [Debug] NearLog
twice a second says how far the view stood from the eyes; a capture every 2 s, the
share of near-black pixels in the lower half of the left eye's picture, 0.15 or more
with the surface, 0.03 to 0.08 without; the headset's clock 11.5 s ahead of the log's,
from where the surface went and came back):

| Log seconds | The figure | View from the eyes (units) | Captures with the surface | Wrists from the player's |
| --- | --- | --- | --- | --- |
| 410-440 | as built: under the view, then the torso | 10 to 18, back and forth | 7 of 13 | 0 |
| 441-471 | the torso first, then under the view (a trial switch then) | 0 | 0 of 13 | at most 0.5 |
| 472-496 | the torso the game's ([VR] FigureTorso=0) | 0 | 0 of 11 | 13.7 - the right hand out of reach |
| 497-530 | as built again; W held 500-504 | 10 to 23 (23 walking) | 10 of 15 | 0 to 4.5 |

As built, 17 of the 20 captures with the view 14 or more from the eyes show the surface,
none of the 8 under 14.

Confirmed with the build that has only the new order, run `win-chasm-near-after` of
2026-12-06 (the same script, W held at 465 of the log): the view 0 from the eyes in all
177 of its NearLog lines, walking too; none of the 43 captures in first person shows the
surface (dark share 0.03 to 0.08). Standing, the wrists stay within 0.5 of the player's;
walking they missed it by up to 8.8 (as built: up to 4.5) - DERIVED: the walk leans Sam
forward, and with his eyes held at the view his shoulders stand further from the
runtime's. The headset will tell whether that shows.

**Not measured, not seen:**

- A real headset, and SteamVR's or any other real OpenXR runtime.
- Whether the runtime's body stands where Sam stood. The pistol floated beside the
  runtime's right thigh in the run of 18:20, which fits; more is not known. The
  runtime's body stands upright while Sam crouched, and without the game's depth it
  is drawn over everything, so its feet cannot be told from the ground.
- Whether Sam is gone in the very first picture of first person, and back in the
  first of third person: the hide is queued before the tick's renders (read), and no
  run looked at single frames.
- What casts the two thin streaks on the ground in first person.
- Hiding while the game directs a shot, in cover, climbing, at a takedown, after a
  weapon is laid down or swapped, after a death and a reload.
- One eye a tick (AER), the runtime's own recenter, a change of the frame's size while
  it runs, a runtime that ends while the game runs (the plugin then stops waiting for
  its frames; read, and the log's last lines of `win-chasm` show the notice).
- The floor: the framework wants the eyes' height over the feet, the figure's place is
  its middle, and where its feet are is not known. Not sent.
- The single frames where a screen comes and goes. The state is written before the
  slot is published, so for one frame the runtime may read "menu" with a slot of the
  world or the other way round; the captures are seconds apart and show none of it.
- A HUD texture of another size while the game runs (the interface stayed 2460x1384;
  the plugin would ask anew and the runtime make its textures again).
- A device on which the alpha cannot be written (the log would say the panel is seen
  through), and unordered access views bound with the game's render targets, which
  the write does not put back - the pictures after four screens show no trace of it.

**What it does not do yet:**

- The laser on a menu's panel moves nothing: the game's cursor is not driven by it.
  Menus are worked with the keyboard and the mouse, or with the controllers' buttons
  as a gamepad's (Start and B measured).
- The runtime's settings open beside every screen, films and loading screens too: the
  plugin says "menu" for all that covers the game. The framework's way for those is a
  HUD texture without the menu state.
- The HUD is one panel that follows the head lazily, with the runtime's size and
  distance. What it marks in the world - the objective's mark with its distance, the
  crosshair - no longer stands on what it marks. The framework's way is the HUD in
  pieces (ammo at the gun, status at the wrist, the rest hidden); the link does not
  carry that layout yet.
- A film the game plays inside its interface while the world is drawn is that panel
  with the world behind it (`09-t0270.png` of 19:18).
- The plugin does not start the runtime. `rustvr-play.exe` has to run before the
  game, or the game runs flat (the log says why).
- The gun in the hand is a first step ("The gun in the hand" above): rounds of its
  own, one weapon. In third person the controllers play the game
  as a gamepad does, without a button for aiming, cover, marking and executing.
- Sam has no shadow in first person, and the runtime's body casts none: the game
  knows nothing of it.
- The view stands 0.5 m over the middle of Sam's body and 0.15 m ahead, by two
  numbers, not at a head. The runtime is not told how high the eyes are over the
  feet.

**For the first look in a headset** (the player's to start; it needs SteamVR or another
OpenXR runtime):

1. The framework's own test range, to judge its hands and guns:
   `D:\Modding\BlacklistVR-deps\chasms-vr-framework\target\release\rustvr-play.exe`.
2. If it ends at once: the OpenXR Toolkit's layer is installed on this PC and ends the
   runtime on the emulated headset (measured). Switch it off in its companion app and
   try again. Whether it also does so on SteamVR is not tried.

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
- **A menu is shown on a screen in the room, which does not move** (`win-screen`,
  `[VR] MenuScreen=1`, the Paladin's map open, the head 12 degrees left, 12 right, 10
  up): the stand-in runtime's log has the screen - an overlay - made once, 2.801 m
  wide, at (0, 1.2, -2) m with its right (1 0 0) and its up (0 1 0), showing v 0.2219
  to 0.7781 of its texture, and no second place for it while the head turned; 450
  pictures every six seconds. The pictures are the game's own flat view, 2986x1680,
  the same whatever the head does (`screen-02.png`, `screen-04.png`). The start
  screens and the loading thread's frames go to the same screen, and a run through
  the map, the briefing, the loadout and the loading screen into the mission passes
  it four times (`win-marks-camera1`). When a scene covers the game the interface's
  manager says (docs/engine.md). **Seen in a headset** as expected (the player,
  2026-11-28, 20:41 and 22:13; Open, 1).
  With `MenuScreen=2` the menu stays in the eyes' pictures on a plane that keeps its
  place for small turns of the head (`win-menu-screen-1` of 13:54); the headset look
  of 14:32 found it tilting with the head.
- **The game's marks stand on what they mark** (`win-marks-camera1`, `-camera0`, a
  mission, the objective's mark, the left eye's picture at 500 pixels): placed by the
  game's camera the mark keeps its place in the picture, (295, 200), with the head
  straight, 15 degrees left, 15 right and 10 down; placed by the head it lies at
  (295, 200), (360, 200), (225, 205) and (295, 160) - over the same far building each
  time. In the viewport's pixels the game's camera has the point at (1413, 1435)
  throughout; the head at (1379, 1392), (1944, 1390), (797, 1386), (1376, 712). A
  point is moved only while the game's camera has it in its picture, and then stays
  on the stage - with every point moved, the Paladin's map no longer opened
  (`win-marks-camera0` of 15:08: the prompt's point lay off the stage).
- **The HUD stands in the room** (`[VR] HudInRoom=1`; `win-hud-room`, a mission, the
  left trigger held, the head straight, 15 degrees left, 15 right, 10 down, 30 down).
  The eyes' pictures hold the world alone; the interface's own picture (2986x1680,
  with an alpha that is opaque under its letters and clear between them) goes to a
  second overlay, which the stand-in runtime's log has at (0, 1.2, -2) m, 2.801 m
  wide, one picture a tick, hidden while a menu's screen is shown and shown again
  after. On that picture the radar, the gadget and the ammunition keep their places
  in all five poses, and so does the objective's mark (the head only turns). The
  reticle lies where the head's line of sight meets the stage - as fractions of the
  stage across and down:

  | The head | Reckoned | Found in the picture |
  | --- | --- | --- |
  | 15 degrees left | 0.309, 0.500 | 0.308, 0.499 |
  | 15 degrees right | 0.691, 0.500 | 0.691, 0.499 |
  | 10 degrees down | 0.500, 0.724 | 0.500, 0.723 |
  | 30 degrees down | 0.500, 1.233 - past the lower edge | none; the plugin's dot is shown, fixed to the head 2 m ahead, for exactly that hold |

  **Seen in a headset** as expected, the HUD on its layer and the reticle (the player,
  2026-11-28, 20:41 and 22:13; Open, 1).
  Not measured: marks on people marked, only an objective's.
- **Marks at the depth of what they mark** (`[VR] HudMarkDepth=1`; `win-mark-depth` of
  22:49, the same mission and poses). The layer's picture is 5972x1680, a 2986 wide
  half for each eye. The game asks for nine places a tick there: four round the
  reticle - its arms, on what the aim's line strikes, some 8 m off - and five
  objectives far off. Between the two halves, in pixels:

  | What | Reckoned | Found |
  | --- | --- | --- |
  | An objective's mark 81 m off, the head straight | 64.5 | 64 |
  | The same, the head turned 15 degrees | 62.3 | 62 |
  | The reticle, at what the aim strikes | 57.3 | 58 |
  | The ammunition counter - no mark | 0 | 0 |

  A first build moved marks whose rectangles touch as one, by the mean of their moves:
  all nine came out at one depth (`win-mark-depth` of 22:40, 60 pixels for the
  objective). **Seen in a headset** on 2026-11-29: the HUD and the marks read much
  worse with it than without (above) - off by default since. Not known: how SteamVR
  sizes a picture for each eye - two sources disagree (`vr/OpenVRTypes.h`). The layer
  was told twice its width after the one, and since 2026-11-30 its own width after
  the other (`[Debug] StereoLayerWidth=1`). Not known either: marks on people, which
  no harness run has.
- **The view nearer to the figure** (`[VR] CameraDistance`, `CameraHeight`, option A of
  docs/spec-first-person.md, the player's choice; `win-closer` with 0.5 and -0.15 m
  against `win-closer-off`, the same mission, keys and pad script
  `tools/pads/walk-aim.txt`). The view stands ahead of the camera by half of how far
  the figure is ahead of it and 15 cm lower: 0.91 m at rest (camera 1.82 m from the
  figure), 1.07 m walking (2.18 m), 0.95 m standing (1.96 m), 0.57 m aiming (1.34 m,
  where 70 cm behind the figure is the nearest it goes). In the mission's entry, a
  shot the game directs, it stays the camera's; a second after it the view goes
  forward over 0.4 s. The aim's trace starts where the view stands: told yaw 17829,
  pitch -1820 while aiming, it struck at 17828, -1820 as seen from there. 71 to 75
  ticks a second in both runs, the same in each stretch. **Not seen in a headset.**
  Not looked at: tight places, cover, climbing, takedowns - which kinds of camera
  they are is not known, and a kind not met counts by the Fusion Fix's reading. With
  the camera high above the figure, nearer also means looking down more steeply.
- **First person, roughly - works as built, not good to play** (`[VR] FirstPerson`,
  the key F8; the rough option B of docs/spec-first-person.md; `win-fp` against
  `win-fp-off`, the same mission, keys, pad script and head). The key reaches the
  plugin and switches the setting as the menu would (the log: key 77h, then
  "VR.FirstPerson set to 1"); from the next tick the view stands on the figure's
  place, 0.5 m up and 0.15 m ahead along the camera's heading, at rest, walking,
  standing and aiming, and the aim's trace from there strikes where it is told
  (17700, -1820 for 17702, -1820). 71 to 72 ticks a second in both runs.
  **What the pictures show:** at rest in a crouch the view is clear but for the
  figure's shoulder along the lower edge; with the head turned 15 degrees the rifle
  on the figure's back crosses the picture; walking, standing and aiming the back of
  the figure's helmet fills up to half of it - the head is some 0.4 m ahead of the
  figure's place there (docs/engine.md). A number cannot put the view at the head
  in every stance. Not offered in the game's menu for that reason.
  Not measured: the key switching it off again (the run ended a second before the
  second press), a press in a directed shot, alternate-eye rendering, crouching by
  the player's own key. Not seen in a headset, and not worth seeing as it is.
- **The settings in the game's own menu** (`win-fusionfix-menu`, beside the Fusion Fix
  built from its source): the pause menu's Settings end with "Plugins", which lists
  the Fusion Fix and BlacklistVR; BlacklistVR has the pages View, Aiming, HUD and
  menus and "Restore defaults". "Screen distance" stepped twice from 2.00 m: the log
  has `VR.HudDistance set to 2.25` and `2.5`, each taken at the next tick; the HUD's
  overlay then stands at (0, 1.2, -2.5) m, 3.501 m wide; BlacklistVR.ini has
  `[VR] HudDistance=2.5` and its other lines as they were. The interface itself is
  tested with the built plugin loaded into a test program (`tests/PluginApiTest.cpp`,
  40 checks), and the specification's validator finds nothing in the description.
  **Seen in a headset** as expected (the player, 2026-11-28, 20:41 and 22:13; Open,
  1). A released Fusion Fix has no such entry yet.
- **Beside the Fusion Fix built from its source** (`win-fusionfix-hub`, the Paladin;
  docs/engine.md has what was met): with the hooks put in while the plugin was loaded
  the game ended after six seconds; put in at the game's first step it runs; with the
  tap of the tick's start in front of the Fusion Fix's hook at the same place the gaze
  aims; 15 ticks a second became 60 with Present hooked after the Fusion Fix has found
  the swap chain's own, and 75 of the stand-in's 75 with the monitor given every
  second picture. The eye's field of view is the eye's again with it set behind the
  Fusion Fix's hook, and the HUD's layer takes the whole frame there, where the Fusion
  Fix lays the HUD out. Beside the player's Fusion Mod nothing changed: 75 of 75,
  every hook in (`win-fusionmod-hub`).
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
- **What the game's antialiasing costs** (the Paladin, the stand-in Dream Air,
  4326x3368, the graphics card's time from its first to its last command of a tick -
  an upper bound, some 3 ms over what SteamVR's compositor reports for the same
  scene; `win-aa-hub-0` to `-5`, `win-ao-hub-13`, `-23`):

  | `[VR] Antialiasing` | The game's name for it (derived, docs/engine.md) | The card, ms a tick | Ticks a second (of 72) |
  | --- | --- | --- | --- |
  | 0 | off | 7.7 | 71 |
  | 1 (the session's default) | FXAA | 8.7 | 72 |
  | 2 | MSAA 2x | 13.7 | 71 |
  | 3 | MSAA 4x | 27.5 | 36 |
  | 4 | TXAA 2x | 29.1 | 34 |
  | 5 | TXAA 4x | 34.6 | 29 |

  Ambient occlusion 13 or 23 with antialiasing 1: 15.0 and 14.2 ms. In the player's
  sessions the compositor reports 6.1 ms a frame in the middle and 8.6 at most (the
  play test of 14:32), of 11.1 at 90 a second: MSAA 2x, some 5 ms more, does not fit
  where the mission is heaviest.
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
  (`aer-pair`). Its pictures of 2026-11-27 showed a glare with spots that the Stereo
  runs do not show; at the same place the flat game shows a few faint lens-flare
  spots (`first-light`), Stereo none (`centred-1080`). **Not seen again** on
  2026-11-30 (`aer-cover-before`, `aer-cover-after`, Linux, the stand-in Beyond, a
  1920x1080 frame, second 100 in the same alley): neither the eyes' pictures nor the
  HUD's layer have it. **The centred frustum took it away** (measured 2026-11-30
  with the harness of 2026-11-27, the same place and settings): the build before it
  (`94377cd`, each eye its own frustum, off centre) glares again (`aer-glare-94377cd`),
  the build with it (`e820176`) does not (`aer-glare-e820176`); between the two the
  plugin changed only by that commit (`3e399d6`; the headset's frame, also in it, was
  off in both runs). Derived, not checked further: the same cause as the lighting
  that differed between the eyes with that frustum - the game reckons its lights
  and their glare for a centred one. Not the HUD in the eyes' pictures either: with
  `[VR] HudInRoom=0` (`aer-hud-in-eyes`) there is no glare. 75 ticks a second, one
  render a tick of 2.9 ms.
- AER renders both eyes in the first world tick after a screen in the room, a film
  or a loading screen, and at the session's start (2026-11-30, `vr/StereoPlan.h`,
  PlanTick): before, the eye it did not render was handed a picture from before -
  the film's last frame, the world before a loading screen - or none (the
  state-change audit's first finding, docs/architecture.md). The log says what each
  eye gets in the first two world ticks after such a stretch (`the world came
  back`). **Measured** (Linux, the start screens shown on the screen in the room):

  | | The first world tick (0) | The first after the screen |
  | --- | --- | --- |
  | before (`aer-cover-before`) | left rendered, right no picture | tick 180: left rendered, right no picture |
  | after (`aer-cover-after`) | both rendered | tick 178: both rendered; tick 179 left an older picture of this stretch, right rendered - the turns go on |

  With the pause menu opened and closed in the mission by the plugin's own key taps
  (`[Debug] TapKeys=40:0x1B,46:0x1B`, `aer-menu-before` against `aer-menu-after`):

  | | After the start screens | After the pause menu |
  | --- | --- | --- |
  | before | tick 175: left a picture from before the world came back, right rendered | tick 2569: left a picture from before the world came back, right rendered |
  | after | tick 180: both rendered | tick 2476: both rendered |

  Before the fix the left eye was handed, for a tick, the world from before the menu
  while the right eye had the world after it. Not seen in a headset.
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

1. **Seen in the headset since** (the player, 20:41 and 22:13, beside the Fusion Fix
   built from its source): the screen for menus, the HUD on its layer, the reticle,
   the settings in the game's menu - "everything as expected", at the headset's own
   resolution in the second session. Left: the marks for takedowns looked double over
   people, which is what marks at the layer's depth do. Put at their points' depth
   (`HudMarkDepth=1`), the HUD and the marks read much worse in the headset
   (2026-11-29, above); off by default again, so those marks look double again. Why
   it reads worse is not checked. Two candidates:
   - SteamVR showed the layer twice as large as meant. The factor 2 (`[Debug]
     StereoLayerWidth`) came from one report, from SteamOS and a dashboard window.
     Desktop+, an overlay program for SteamVR on Windows, has it the other way
     (`vr/OpenVRTypes.h`): each eye's half is drawn across the whole width the
     overlay is told. By Desktop+ the layer was 5.6 m wide where 2.8 m were meant:
     the HUD's corners some 55 degrees out to the side instead of 35, every mark
     and the reticle twice as far from the middle as what they point at, and a
     mark's two pictures twice as far apart as its depth asks. That would make
     both hard to read. The factor is 1 since 2026-11-30.
   - A mark's rectangle (16 % of the stage across, 14 % down) carries whatever else
     lies in it to the mark's depth. In the harness's layer dumps (`win-mark-depth`
     of 22:49, five of them) the two halves differ only round the marks and the
     reticle - the radar, the gadget and the ammunition are the same in both - so this
     would not touch the HUD's corners.

   The cheapest test, with a build of 2026-11-30 or later: in the headset, the menu's
   "Marks at their depth" on and off while looking at the HUD. The HUD the same
   both ways and marks on people seen once: the option goes back on by default.
   The HUD half its size with it on: the report was right after all, the factor 2
   goes back, and the second candidate is left.

   The next headset session, after `cmake --build build-msvc`, in this order: that
   toggle; whether the reticle stays where the head looks with it on; AER once
   ("Augen pro Bild" in the menu), the pause menu opened and closed - no flash in
   one eye; afterwards `python tools/blvr_times.py` on the play test's log, for single
   pass (9) - the play tests log the card's times now.
2. **First person?** A draft for the decision is docs/spec-first-person.md: not as a
   port; perhaps as a view to switch to. The player chose its option A, the view
   nearer to the figure (above). The rough first-person toggle is built and does
   not answer the question (above): the view has to stand at the head's own place.
   Next for it: the head's bone (the executable names one, docs/engine.md) and the
   head's mesh out of the eyes' pictures - then the twenty minutes in the headset.
   A full VR port on the Chasms VR Framework (hands, physical guns): studied in
   docs/study-chasms-vr-framework.md - not before a first person that can be played.
3. **The settings menu for the player**: it needs the Fusion Fix built from its
   source in the player's game in place of the Fusion Mod of 2024 - the player's
   step to take - or a release of the Fusion Fix with the "Plugins" entry (none yet:
   the release's archive, last updated 2026-10-04 and looked into on 2026-11-28, has
   neither the export nor the resources in its `.asi`). Beside it the reticle and
   the marks on the HUD's layer are **not measured** in the harness (the player saw
   the reticle as expected): the Fusion Fix lays the HUD out
   over the whole frame and handles the reticle's place itself, the plugin follows
   what its source says, and the harness's runs beside it end in the paused film
   before the mission (docs/engine.md). `tools\win\play-test-fusionfix.cmd` starts a
   headset session beside it from the harness's copy of the game. The player's
   session of 20:41 that way: "everything works as expected", but at a low
   resolution - the Fusion Fix had put the player's saved fullscreen of 2560x1440 in
   place of the headset's frame. The frame is asked for again since, and on the
   player's desktop it is the headset's: 2560x1440 first, 4326x3368 a second later
   (the play tests of 22:13 and of 2026-11-29, "the game's frame is ...").
4. **A gamepad** - the sticks, the buttons, the left trigger's aiming, the recenter:
   measured with the harness's stand-in pad and played by the player with a real one
   (docs/engine.md, docs/harness.md). The mark and execute and the cover moves pick
   what is nearest to the reticle on the game's own picture (`0x00DA9279`, read, not
   followed further): the player reports them working.
5. What the game draws over the whole stage on purpose (a fade, the damage overlay)
   now covers the HUD's layer only, and the monitor's picture has no HUD while the
   layer is used. A mark at the layer's depth of 2 m lies before a far thing it
   marks: the two eyes see it a little beside it.
6. The mouse in the menus: the frame and the window differ in size.
7. The settings file's other places (the specification's fallback for a game folder
   that cannot be written) and a full write in its reference form: not done; values
   are written to their own lines of BlacklistVR.ini.
8. Comfort settings.
9. Single pass: measured first, built only if the numbers ask for it (the player's
   decision, 2026-11-30). Against SteamVR a mission's two renders take 6.2 ms of the
   tick's 11.1 on the game's thread and the tick waits 3.5 ms for the compositor
   (above). The four play tests' slow stretches, read by `tools/blvr_times.py`:

   | Play test (the whole log) | Stretches at 90 (2 % spared) | Below: the eye renders / the game's own work / the compositor |
   | --- | --- | --- |
   | 2026-11-28, 12:43 | 69 of 82 | 9 / 2 / 2 |
   | 2026-11-28, 14:32 | 123 of 128 | 1 / 2 / 2 |
   | 2026-11-28, 22:13 | 60 of 71 | 8 / 2 / 1 |
   | 2026-11-29, 21:07 | 44 of 59 | 11 / 3 / 1 |

   In the mission the slow stretches are mostly the eye renders: 6 to 10 ms of a
   tick of 11.4 to 18 ms on the game's thread, the game's own work 1 to 4 ms, and
   SteamVR's one frame on the card 5 to 10 ms. The game's own work is the loading at
   the start and the level changes. Whether the renders' time is the processor's
   own or a wait for the card, the numbers do not say: the play tests log the card's
   time per tick (`[Debug] CardTimes=1`) since 2026-11-30, and the tool sorts it.
   The card busy for nearly a tick: single pass or a smaller frame; the processor:
   single pass, which submits each draw once.

## Not known

- Whether the headset's own frame (`[VR] EyeSizedFrame=1`, the default) comes out on Linux
  with a real display. In the Linux harness it does not (run `release-0.1.0-beta1` of
  2026-12-10, 13:23, the packed 0.1.0-beta1 with its own settings file, the stand-in
  Dream Air, gamescope headless at 1920x1080): the frame is 4326x3368, and from second 8
  to the run's end the game asks for mode 1, 1920x1080 every 0.1 s and is given the
  headset's frame again (883 times) - the start screen is never left, the window black.
  With `EyeSizedFrame=0` and all else the archive's (13:25) the mission is there at
  second 14 and the gaze aims. Guessed: the game's check refuses a frame larger than
  gamescope's display; on Windows the same frame is taken on a 2560x1440 desktop
  (the play tests). The Linux runs before all had `EyeSizedFrame=0`.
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
