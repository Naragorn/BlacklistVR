# The harness

`tools/blvr-run.py` runs Splinter Cell Blacklist with a BlacklistVR build under test,
beside the player's game and without a headset. `tools/blvr-run-win.py` is its
counterpart on Windows ("On Windows" below).

```
tools/blvr-run.py --name first-light --seconds 90 --ini Debug.SceneProbe=1
tools/blvr-run.py --name stereo --vr --seconds 100 --ini Debug.EyeDumpCount=1 --ini Debug.EyeDumpAtSecond=88
tools/blvr-run.py --name angles --vr --poses tools/poses/angles.txt --seconds 132 \
    --ini Debug.EyeDumpCount=5 --ini Debug.EyeDumpAtSecond=84 --ini Debug.EyeDumpEverySeconds=10
```

## What a run does

1. Takes a slot under `~/.local/share/blvr-harness/slot-<n>` (`--slot`, default 1):
   - `game/`: a mirror of the player's game folder, made anew every run. The 20 GB of
     data are links; the files beside the executables are copies; `src/SYSTEM/scripts`
     is the slot's own and gets the player's other plugins (the Fusion Fix), the build's
     `BlacklistVR.asi` and a `BlacklistVR.ini` written from `--ini Section.Key=Value`.
     `--game-ini Section.Key=Value` changes the mirror's `Blacklist.ini`.
   - `prefix/`: a copy of the player's Proton prefix (with its Ubisoft Connect and its
     sign-in), made once (`--fresh-prefix` copies it again). Wine's audio is off in it,
     so a run is silent.
2. Starts `Blacklist_Launcher.exe -uplay_steam_mode` through the Steam Linux Runtime and
   GE-Proton, inside gamescope's headless backend: nothing on the desktop, no keyboard
   or mouse taken. Steam has to run; Ubisoft Connect signs in with Steam's ticket.
3. Waits for the game's process, lets it run `--seconds`, takes a picture of the game
   window every `--shot-every` seconds (gamescope's screenshot), then ends everything
   that runs in the slot's prefix.
4. Collects into `artifacts/runs/<name>/<time>/`: `BlacklistVR.log`, the pictures,
   `launch.txt`, `proton.log`, and with `--vr` `openvr_mock.log` and the plugin's eye
   dumps as PNGs (`eye-00-L.png`, `eye-00-R.png`, `eye-00-pair.png`).
5. Fails (exit 1) when the plugin's log is missing or lacks an `--expect TEXT`.

The game needs no input to reach the mission: the player's Fusion Fix skips the intro
and the start screen and loads the last checkpoint. That takes about 70 seconds.

## The stand-in headset (`--vr`)

`openvr_mock.dll` (built beside the plugin, `tools/mock-openvr`) is loaded in place of
`openvr_api.dll`. It stands in for the Bigscreen Beyond (`--headset beyond`, the
default: 2568x2568 an eye, 75 Hz, 62 mm) or the Pimax Dream Air (`--headset dreamair`:
4036x3376, 72 Hz, 63 mm), holds the game to the display's rate and counts the pictures
it is given. `--hz` and `--ipd` change the rate and the eye distance.

`--poses FILE` moves the head: lines of `seconds yaw pitch roll x y z`, degrees and
metres, the clock starting when the plugin starts the runtime (about 5 seconds after
the game's start). `tools/poses/` has scripts.

What a stand-in run does not show: anything SteamVR does itself - how the compositor
shows the pictures, reprojection, its timing. A headset run is the only test of those.

## The Chasms VR Framework's runtime (`--chasm`)

`--chasm DIR` runs the plugin on the framework's runtime (`[VR] Runtime=Chasm`) on its
emulated headset: `DIR` holds `rustvr-play.exe`, `rustvr-xrsim.exe` and
`rustvr_xrsim.dll`, Windows programs, built here or on Windows (AGENTS.md). `blvr_chasm.dll` is taken from
`chasm/target/...` when it was built here, else from `DIR`, else from `--chasm-link`.
`--chasm-script FILE` is the emulated headset's script (`tools/chasm/`),
`--chasm-lead` the seconds the runtime gets before the game (6).

  tools/blvr-run.py --name chasm-mission --chasm ~/Projects/BlacklistVR-deps/chasms-vr-framework/target/x86_64-pc-windows-msvc/release --seconds 120 --ini Debug.FrameMode=2

The run's folder gets `chasm/`: the batch file that was run, the runtime's own folder
(`runtime/rustvr.log`), the emulated headset's log (`xrsim.log`) and, beside every
picture of the game's window, a capture of both eyes as a headset would show them
(`chasm/captures/`). How it is started and why (measured 2026-12-03, docs/status.md):

- One batch file in the game's place starts the runtime and then the game, so that
  both share the prefix's Wine server - the shared memory and the shared textures need
  it.
- The batch makes the emulated headset the prefix's active OpenXR runtime in the
  registry: the OpenXR loader does not read `XR_RUNTIME_JSON` under Wine.
- Captures and the session's end are asked for by writing the emulated headset's
  control file, as `rustvr-xrsim capture` and `ctl` do.
- `[Debug] FrameMode=2` (borderless) is needed to leave the start screen: with the
  headset's frame in a window the Fusion Mod asks for fullscreen without end.
- The runtime has to be built from the fork's `blvr-patches` branch (AGENTS.md): without
  its second change the shared textures have no name under DXVK and the plugin cannot
  open them.

## The plugin's debug settings

`[Debug]` in `BlacklistVR.ini`; the harness writes them from `--ini`.

| Key | What |
| --- | --- |
| `SceneProbe=1` | counts who builds camera scenes, the renderer's view steps and presents, with call stacks; changes nothing |
| `TapeFrames=N`, `TapeAtSecond=S` | with the probe: N frames recorded event by event S seconds after the start |
| `EyeDumpCount=N`, `EyeDumpAtSecond=S`, `EyeDumpEverySeconds=E` | both eye textures written as bitmaps N times |
| `EyeCamera=0` | the eyes keep the game's camera (no head, no eye offset) |
| `EyeProjection=0` | the eyes keep the game's projection |
| `OpenVRLibrary=name.dll` | a stand-in runtime beside the plugin |
| `ObjectDumpAtSecond=S`, `ObjectDumpCount=N`, `ObjectDumpEverySeconds=E` | the memory of the player's controller, figure, the weapon in its hand, its inventory, the camera's actor and the camera written N times (`object-<n>-<name>.bin`, `probe/ObjectDump.h`); `tools/countscan.py` finds in them the fields that count the run's shots or change between two dumps |
| `WatchAtSecond=S`, `Watch=...`, `WatchTicks=N`, `WatchUntilSecond=U` | who reads and writes up to four fields, with the return addresses (`probe/AccessWatch.h`) |
| `WatchFind=12,23` | the watch's `found`, `found1` ... places: where those 32-bit numbers stand one after the other in the game's memory - a count the game shows whose owner is not known yet |

## On Windows

`tools/blvr-run-win.py` does the same on Windows (Python 3.12, the build in
`build-msvc`). The options are the Linux runner's where they mean the same.

```
python tools/blvr-run-win.py --name stereo --vr --keep-connect --seconds 100 --ini Debug.EyeDumpCount=1 --ini Debug.EyeDumpAtSecond=88
python tools/blvr-run-win.py --name headset --steamvr --window --sound --seconds 900
python tools/blvr-run-win.py --end-connect
```

`--chasm FOLDER` runs the game against the Chasms VR Framework's runtime instead
(`[VR] Runtime=Chasm`), with no hardware and no SteamVR. FOLDER is the framework's
`target\release`:

```
python tools/blvr-run-win.py --name win-chasm --chasm D:\Modding\BlacklistVR-deps\chasms-vr-framework\target\release --seconds 110 --expect "Chasm: the runtime takes the eyes' pictures"
```

- The runtime (`rustvr-play.exe --no-range`) runs on the framework's emulated headset
  (`rustvr-xrsim.exe`, its `docs/XRSIM.md`), on the run's own desktop, started six
  seconds before the game. It gets its own shared-memory name and its own folder for
  settings and logs (`chasm/runtime` in the run's folder), with its desktop view and
  its sound off.
- With every picture of the window the emulated headset is asked for one too:
  `chasm/captures/NN-name.png` is what both eyes of a headset would show, `_raw.png`
  what the runtime submitted, `.toml` the numbers.
- `--chasm-script FILE` moves the head and the hands (the framework's script format).
  Without it the head stands still at 1.7 m. `tools/chasm/` has four for a run into
  the mission: `mission-look.toml` (the head and a hand, for the pictures),
  `mission-hands.toml` and `mission-hands-head.toml` (sticks, triggers and buttons,
  for what reaches the game) and `mission-gun.toml` (a look down at the pistol in
  its holster, then the pistol drawn from the hip and fired; its head says which keys
  the run needs). Three more are for the Linux save, which is in the mission sooner
  and in first person from the start: `linux-look.toml`, `linux-gun.toml`
  (mission-gun.toml's moves) and `linux-reload.toml` (those, then five reloads by hand
  until the game's rounds are gone). Each one's head says how it is run.
- The runtime gets the environment of the shell the run is started from. With
  `RUSTVR_DEBUG_COMBAT=1` set there it draws its colliders over the picture - the
  runtime's own gun as a box, beside which the game's weapon drawn there
  (`[VR] HandWeapon`) can be judged.
- At the end of a `--chasm` run every capture is judged: is each eye's picture that
  eye's own (`tools/blvr_eyes.py`, `tools/win/eye-shifts.ps1`; `eye-order.txt` in the
  run's folder)? A capture with the two exchanged fails the run. It tells by the
  world's things lying nearer than a far point, so a capture of nothing but sky says
  "not told".
- `--ini Debug.WeaponLog=1` writes once a second, while a weapon is in the figure's
  hand, what the game holds about it, who asked for its root and where the plugin
  put it. `Debug.WeaponLift=40` draws the weapon in first person that many units
  above the game's own place - the first trial of the detour, kept for a check.
- The PC's implicit OpenXR API layers are switched off for the runtime's process, by
  the switch each layer's manifest names. Measured 2026-12-02: with the OpenXR
  Toolkit's layer in, `rustvr-play` ends with an access violation at address 0 in its
  first frame on the emulated headset.
- `blvr_chasm.dll` comes from `chasm/target/i686-pc-windows-msvc/release` (AGENTS.md,
  "Build and test").
- `--chasm-headset` puts the runtime on the PC's own OpenXR runtime and the real
  headset instead: `rustvr-play.exe --no-range` alone, on the player's desktop, with
  the player's own settings (`%LOCALAPPDATA%\RustVR`) and OpenXR layers, no pictures
  taken. `tools\win\play-test-chasm.cmd <the framework's target\release>` is the look
  in the headset with it (SteamVR or another OpenXR runtime has to run). Not tried
  with a headset yet.

For a look in the headset, on the player's desktop against SteamVR, from the same
mirror: `tools\win\play-test.cmd` (options of the runner can follow), and
`tools\win\play-test-fusionfix.cmd <folder>` for the same beside a Fusion Fix built from
its source in place of the player's Fusion Mod. Both log the tick's times and the
graphics card's; `python tools/blvr_times.py <the run's folder>/BlacklistVR.log` then
says what each stretch below the headset's rate points at.

What differs, each measured on 2026-11-27 unless it says otherwise:

- **A desktop of the run's own** stands in for gamescope: the game is started on the
  desktop `blvr-harness` (`CreateDesktop`), which is on no screen. Nothing shows on the
  player's desktop, no keyboard or mouse is taken, the game cannot put itself in front.
  `--window` runs on the player's desktop instead.
- **The mirror** lies in `<the game's drive>:\blvr-harness\slot-<n>\game`: junctions
  for folders, hard links for large files, copies for the rest. `remove_tree` never
  walks through a link (`tools/test_blvr_win.py`).
- **The player's settings and saves are not in the mirror** on Windows: the game
  writes `Documents\Ubisoft\Blacklist`, the 5th-echelon loader
  `%APPDATA%\5th-Echolon\Saves`, Ubisoft Connect its `savegames\<account>\449`. A run
  reads all three before the start and puts back what it finds changed afterwards (seen:
  `videoSettings.ini` after a `--video` run).
- **The loader** (`--loader`). The player's game here has 5th-echelon's
  `uplay_r1_loader.dll` in Ubisoft's place (github.com/unixoide/5th-echelon).
  - `offline`, the default: that loader, with a CD key written into the mirror's
    `uplay.toml` (`[User] CdKeys`, the placeholder the loader itself uses). It then
    answers the game's start itself: no Ubisoft Connect, no sign-in (read in its
    source; runs `win-vr-borderless`, `win-vr-mission`). The player allowed this for the
    mirror on 2026-11-27; the player's own `uplay.toml` is not touched.
  - `ubisoft`: Ubisoft's own loader (`uplay_r1_loader.orig.dll`). `player`: the game's
    as it is. Both go through Ubisoft Connect: the loader starts it when it does not
    run, ends the game, and Ubisoft Connect starts the game again - on the desktop
    Ubisoft Connect is on. It signs in with Steam's ticket (its log: "Login Type:
    ticket, platform: Steam"; Steam has to run, the game gets `-uplay_steam_mode`),
    asks which edition to start when the account has two (answered by the run,
    `--edition`), and may ask for the account's password, which only the player can
    type and not on the run's desktop: such a run ends with a note and a picture of the
    dialog. `--keep-connect` leaves a Ubisoft Connect the run started running;
    `--end-connect` ends it.
- **5th-echelon's "PANIC" message.** Its login thread cannot reach its server here and
  shows a message box. Answered, it ends the game (its source: the message box, then
  `std::process::exit(1)`); left alone, the game runs. A run takes the box off the
  desktop unanswered (`--keep-boxes` leaves it).
- **What is left of an exited game.** After that exit - from another thread, while the
  game changed its resolution - the process stayed listed with one thread, and every
  new start of the game ended at once with exit code 1 until its last thread was
  ended (measured; why the game does that is not read - a single-instance check is
  the guess). A run ends such a rest before it starts and when it stops.
- **Keys:** the Fusion Mod presses Enter for the start screen with `keybd_event`,
  which does not reach a desktop that is not the input desktop (measured:
  `win-vr-borderless` stays at "press a key"). `--key SECONDS=KEY` posts a key to the
  game's window as messages; Enter every three seconds from second 6 to 39 brings the
  game from the start screen into the last save (`win-vr-mission`: the Paladin).
  `--key SECONDS=KEY:HELD` holds a key down for HELD seconds. The game takes such keys
  as its own (`win-keys`: Enter and F9 arrive at its input as a press and a release),
  the plugin's recenter key among them (`win-recenter`). A key that is only posted is
  released by the game within a tick, held or not: a held key is one step, not a walk.
  For a key that has to stay down - the right mouse button, to aim - the plugin holds
  it itself: `--ini Debug.HoldKey=0x02 --ini Debug.HoldKeyAtSecond=396 --ini
  Debug.HoldKeySeconds=8` gives the game the press, swallows the game's own release
  while the hold lasts and gives the release at its end (`win-shot-sights`).
  The Linux harness posts no keys; there the plugin taps them itself:
  `--ini Debug.TapKeys=40:0x1B,46:0x1B` presses Escape at second 40 and 46, each let
  go at the next tick, through the same input as the held key.
  The mouse's buttons are keys of the script too (`LMB`, `RMB`), posted as the mouse's
  own messages (`win-shot`: the game takes key 01h).
- **Into a mission** from the Windows save, which stands in the Paladin (measured
  2026-11-27, runs `win-smi`, `win-mission`, `win-shot`; the times are the key
  script's):
  `--key 32=Space` (the map table), `--key 40=Enter` (the mission the map offers,
  "Standort F"), `--key 48=Enter` ("Mission starten" - a briefing of two and a half
  minutes follows, which Escape only pauses), `--key 205=Enter` ("Mission starten"
  again, after it), `--key 215=Enter --key 225=Enter`, `--key 258=Escape` (out of the
  loadout: "Beenden und Mission starten"), `--key 268=Enter` (yes). A film, a loading
  screen, and the player stands in the mission about 375 seconds after the game's
  start. The run changes the player's two save files and puts them back.
- **The game drops the player's video settings when the display has another name**
  than the one the settings file keeps (`[ConfigSentinel] PrimaryMonitorDisplayName`):
  it then starts with settings of its own finding and writes those at its end (which
  a run puts back). Measured 2026-11-28: the file names `\\.\DISPLAY2`, the display
  that day was `\\.\DISPLAY1`, and every run began with antialiasing 1 and ambient
  occlusion 13 for the file's 5 and 23; with `--video
  ConfigSentinel.PrimaryMonitorDisplayName=\\.\DISPLAY1` it began with 5 and 23
  (`win-times-sentinel`). `--video` takes `Section.Key=Value` for the file's other
  sections for this.
- **Times:** `--ini Debug.FrameTimes=1` logs a tick's parts every five seconds and
  where each render's time goes; `--ini Debug.CardTimes=1` adds the graphics card's
  time for the tick's renders by the card's own timestamps (`render/GpuSpan.h` says
  what that number is and is not: an upper bound for the card's work, and measuring
  it hands the command buffer to the card twice a tick).
- **A gamepad:** `--pad FILE` puts a stand-in `xinput1_3.dll` (`tools/mock-xinput`)
  beside the mirror's executable - the game imports XInput by ordinal from the file of
  that name - and plays pad 0 from the script (`tools/mock-xinput/PadScript.h`:
  sticks, triggers and buttons by time, counted from the game's start;
  `tools/pads/sticks.txt` is an example). `xinput_mock.log` in the run's folder says
  what the pad did and whether the game asked. The game reads XInput only for a pad
  that DirectInput has listed as an XInput device, and no device stands behind the
  stand-in; so with `--pad` the run sets `[Debug] StandInPad=1`, and the plugin says
  for pad 0 what the game's device search would have said (`src/probe/PadGate.h`).
  That changes the game's own state and is for tests only. What it brought:
  - `tools/pads/sticks.txt`: the sticks, with and without the hold on the camera's
    height (`--ini VR.CameraUpDown=0`); `tools/pads/buttons.txt`: each button in turn,
    for its key number (`--ini Debug.KeyLog=120`); `tools/pads/recenter.txt`: the two
    sticks pressed in together, with `tools/poses/aim.txt`.
  - **With a pad there the way into a mission changes:** the Paladin's map takes the
    pad's A where it took Space. `tools/pads/aim-and-fire.txt` presses it; leave
    `--key 32=Space` out.
  - **In the mission the game asks for the controller to be connected again** (seen:
    `win-pad-shot` of 2026-11-28, a dialog on the interface's plane; the triggers
    reach the game all the same, and the figure turns to the gaze while aiming).
    Read: the dialog (text `LocID_CONF_Controller_Reconnect`) is shown by the
    interface's tick at `0x01A004B0` when its flag at +344h is set, and the flag is
    set by `0x01996250`, the handler bound to the event `OnControllerDisconnected`.
    The stand-in XInput answers "connected" for pad 0 at every call, so the event
    does not come from XInput's answer. Derived: it comes from the game's own
    bookkeeping of devices, which `PadGate` only overwrites once a tick. Guessed: the
    game looks for its devices again at a level change and finds none behind the
    stand-in; `PadGate` logs when the game changes what it was told, which the next
    mission run with a pad will show. A shot by the right trigger has not been shown
    for this reason; `tools/pads/aim-and-fire.txt` presses A for the dialog, untried.
- **A real gamepad connected to the PC changes the way into a mission too**: the game
  is in its gamepad mode, the Paladin's map does not take Space (`win-sights-right`
  of 13:01 stayed in the Paladin; the log showed a real pad's stick noise on the axes
  E0h to E2h). Run with `--pad`: the stand-in takes XInput's place for the game, and
  its script presses A (`tools/pads/map.txt`, `aim-shot.txt`,
  `aim-shot-camera-down.txt`, `aim-shots-sweep.txt`). With a real device behind pad 0
  the game did not ask for the controller to be connected again in the mission.
- **The screen in the room** (`[VR] MenuScreen=1`): the stand-in runtime has the
  overlay table and its log (`openvr_mock.log`) says what the screen was told - made,
  shown, hidden, every new place, width and part of its texture, and how many
  pictures it was given. The eyes get black while it is shown, so the plugin's dumps
  are then the screen's picture, the part the screen shows (`screen-NN.png`).
  `tools/pads/map.txt` with `tools/poses/menu.txt` opens the Paladin's map and looks
  over it (`win-screen`).
- **The interface's layer** (`[VR] HudInRoom`): the plugin's dumps then come with the
  layer's picture and its alpha as a grey picture (`hud-NN.png`, `hud-NN-alpha.png`;
  white is opaque) beside the eyes' pictures, which hold the world alone. The stand-in
  runtime's log names each overlay by its key (`blacklistvr.screen`, `.hud`,
  `.reticle`). With `[VR] HudMarkDepth=1` the layer's picture is twice as wide: the
  left eye's in its left half. `tools/pads/aim-hold.txt` with `tools/poses/hud-room.txt` aims in the
  mission while the head looks about (`win-hud-room`). What an eye sees with the layer
  over the world is not made in the harness: the runtime puts the two together.
- **Beside another build of a plugin:** `--without NAME` leaves a file of the player's
  scripts folder out of the mirror (`*` and `?` allowed), `--file` brings a file or a
  whole folder. Beside the Fusion Fix built from its source:
  `--without SplinterCellBlacklist.FusionMod.* --file <its .asi> --file <its folder>
  --plugin-ini SplinterCellBlacklist.FusionFix.cfg:MAIN.PauseOnFocusLoss=0` - without
  the last the game's world stays paused on a desktop where its window is never in
  front. Into BlacklistVR's settings in the game's menu, from the Paladin (the keys'
  seconds are four behind the log's): Escape, Down, Enter (Settings), Up (Plugins, the
  last entry), Enter, Down, Enter (BlacklistVR) - `win-fusionfix-menu`.
- **The plugin's settings interface** is tested with the built plugin itself: the
  tests configured with `-DBLVR_PLUGIN=<path to BlacklistVR.asi>` load it into a test
  program from a folder of its own and use it as a menu host does
  (`tests/PluginApiTest.cpp`). The specification's own validator
  (FusionFixUtils, `asi-settings-validate`) finds nothing in
  `assets/settings/settings.json` and its texts (run by hand, 2026-11-28).
- **A run ended from outside** (its process killed) cannot put the player's files
  back: the game writes `videoSettings.ini` in the player's Documents as it starts.
  The files as they were are on disk for the length of a run
  (`<slot>/held-documents`, `tools/blvr_held.py`). The next run finds them, says
  what differs, and does not start: `--put-back` makes the files what they were,
  `--keep-as-is` leaves them (the player may have played since - that is why it
  asks). Measured: `win-interrupted`, `win-after-interrupted` of 2026-11-28.
- **Pictures:** a window's picture taken with `PrintWindow` shows Direct3D content as
  black on that desktop; dialogs come out. The eyes' pictures come from the plugin's
  dumps as on Linux.
- **Sound** is off through the mirror's `Blacklist.ini` (`[Engine.GameEngine]
  UseSound=False`; `--sound` leaves it on). The game runs with it; that it is silent
  nobody has listened for.
- The game's window being on no screen makes DXGI answer "occluded"; the plugin keeps
  that from the game while a headset shows the frames (`render/PresentPolicy.h`; the
  log line "the game's window is occluded" in every run on that desktop).
- **Frame times on that desktop are not the player's.** Showing the left eye's frame
  in the window costs 0.45 ms at 2986x3020 and 13.6 ms at 4326x3368 there
  (`win-vr-mission`, `win-vr-dreamair`: left eye 15.5 ms, right eye 1.9 ms), and
  0.3 ms at 4326x3368 on the player's desktop (`win-steamvr-first`).

## Other sessions

Other sessions measure frame times on this machine. A game run disturbs them. When one
has asked for a quiet machine, send it BUSY before a run and FREE after, and keep the
game closed while it measures.
