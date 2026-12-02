# Study: a full VR port of Blacklist on the Chasms VR Framework

2026-12-02. The player's question: could Blacklist become a full VR game (first person,
motion controllers, hands, physical guns) on the Chasms VR Framework, and what would it
cost?

Every statement is marked: **read** (in the source named), **measured** (here, in a
run or by a tool), **derived**, or **guess**.

## Short answer

Technically yes, for walking, aiming and shooting. As a game, no: the framework is made
for games played in first person with your hands, and Blacklist is played in third
person through animations.

- **The cost is huge** (months, not weeks): a new adapter in Rust, a first-person camera
  the game does not have for Sam, the game's weapon models read out of its packages and
  rigged one by one, and mappings for cover, takedowns, climbing and gadgets.
- **The risk sits in the game, not in the framework.** Each Blacklist mechanic that
  matters is an animation the game plays with Sam seen from outside (docs/spec-first-person.md).
  Physical hands and guns do not change that.
- **It is a different mod.** This repository's goal is seated play with head-gaze
  aiming and no motion controllers (AGENTS.md). The framework is the opposite of that.

Recommendation: do not start a port. First play the rough first-person toggle from
docs/spec-first-person.md (option B, one to two days). Everything the framework offers
assumes first person works in this game. If it does not, the port is moot. If it does,
the cheapest next step is stage 1 below.

## Update, 2026-12-02, evening: the player chose to build it

The recommendation above was not taken: the player asked for the whole port. What
stands since then (docs/architecture.md, "The framework's runtime in SteamVR's place";
docs/status.md):

- **The framework builds and runs on this PC** (measured): commit `ec7ea6f`, Rust
  1.99. 38 of its 39 own scenarios pass on its simulated headset.
  `mag_reload` fails on unchanged code, twice ("the shoulder pouch handed over a
  magazine for this gun: spawned 0 held false") - the manual reload of a magazine, not
  looked into.
- **Stage 0 is built** (measured, run `win-chasm`): with `[VR] Runtime=Chasm` the
  plugin hands both eyes' pictures to the framework's runtime instead of SteamVR, and
  its emulated headset shows the game in both eyes.
- **A correction:** the C header exists, at `crates/protocol/include/rustvr_protocol.h`
  (read in the clone). The first version of this study looked for `include/` at the
  repository's root and said there is none.
- **A finding for the headset test:** the OpenXR Toolkit's API layer, installed on
  this PC, ends `rustvr-play` on the emulated headset with an access violation in its
  first frame (measured; without the layer it runs). Whether it also does on SteamVR is
  not tried. If the runtime dies at its start in the headset, switch the layer off
  first.

## What the framework is

Read in its README and docs/DESIGN.md (github.com/chasmlol/chasms-vr-framework,
DESIGN v0.3 of 2026-10-31) and in its adapter SDK (`crates/adapter`):

- **Two processes.** A 64-bit runtime (`rustvr.exe`, OpenXR) owns the headset, the
  hands, the body, the guns, the menus and the compositor. An adapter inside the game
  (32- or 64-bit) "only translates": tracking space to the game's world, the two eyes
  rendered, what the game is doing, the player's intents turned into the game's input.
- **The link.** One shared-memory mapping (`Local\RustVR_v17`, protocol version 17,
  5.3 MiB) and D3D11 shared textures, opened by name, with keyed mutexes.
- **What the runtime brings:** physics hands (Rapier), full-body IK, guns with
  magazines, chambers and slides, two-handed aiming, scopes, recoil, manual reload,
  physical melee, holsters, gravity gloves, physical crouch, snap and smooth turning,
  roomscale, menus as panels with a laser, reprojection of a late picture (`warp.rs`),
  a desktop view for recording.
- **What a game has to bring** for the full set: its objects (guns, magazines), its
  static collision streamed to the runtime, its creatures as capsules, its models and
  sounds extracted into `local_assets/`, its lighting, a gun rig per weapon
  (`docs/RIGGING.md`).
- **Without objects** the runtime falls back to simpler mechanics: the gun follows the
  aim ray, manual reload ends in one Reload press to the game, a fast forward strike is
  a melee press.

State of the project (measured through the GitHub API, 2026-12-02):

| | |
| --- | --- |
| Author | one (chasmlol), 455 commits |
| Created / last push | 2026-11-01 / 2026-11-02: a public snapshot, nothing pushed since |
| Stars, issues | 11, 5 open |
| License | MIT |
| Games | one: Oblivion (`chasms-vr-oblivion`, a 32-bit `dinput8.dll` in Rust, 70 source files) |
| Guns rigged | none in any game yet (read, DESIGN.md) |
| Adapter SDK | Rust (`crates/adapter`), and a C header for the protocol alone (`crates/protocol/include/rustvr_protocol.h`, read). This mod uses the Rust SDK through a small library of its own (`chasm/`). |

Not to be confused with `chasmlol/chasm`, the same author's AI backend for talking NPCs.

## What this mod already has that an adapter needs

| Adapter's job | Here | Marked |
| --- | --- | --- |
| Render each eye at the headset's field of view | Two eye pictures every tick in DX11, each eye its own view (`SubmitViewHook`) | measured |
| Put the view where the runtime says | The view's base is already ours to place (`ViewBaseFor`, option A) | measured |
| Shots along a given ray | The aim's trace is redirected to any direction (`AimTraceHook`); a barrel's ray instead of the gaze is the same step | measured for the gaze; the barrel derived |
| Know when the game drives the camera | The camera object's kind and mode (EngineLayout.h, kCameraState) | measured for entry, stand, walk, aim, menu |
| The HUD and menus as their own picture | The interface's own render target, captured each tick | measured |
| Game input from intents | Keys tapped through the game's own input; a stand-in pad | measured |

So the rendering half of an adapter is mostly built. What is missing is everything on
the body's side.

## What a port would need

| Piece | What it takes | Risk | Cost |
| --- | --- | --- | --- |
| Adapter in Rust | The SDK is Rust. Either the plugin moves to Rust (i686, as Oblivion's), or a small Rust static library with a C interface is linked into this C++ plugin. | The tests and tools here are C++; two languages in one DLL. | medium |
| Eyes into the runtime's textures | Render into the shared D3D11 textures instead of OpenVR. Open them on the game's device or copy across. | Low: DX11 on both sides. | small to medium |
| First person for Sam | Option B of the spec: the view at Sam's head, the head mesh hidden, shots from there, third person handed back for animations. | The unknown of the spec: where Sam's state lives, how the switches feel. | medium to large |
| Hands and guns drawn | The runtime draws the game's models: an extractor for Blacklist's packages, a rig per weapon, recoil tables. Sam has no first-person arms (only Briggs has, `Briggs_FPArms`). | Blacklist's package format is not read yet. No gun is rigged in any game yet. | large |
| Hands hidden behind the world | Each eye's depth into the runtime's depth texture | Where the Lead renderer keeps its depth: not looked at. | small to medium |
| Hands lit like the game | `GameLighting` knows a deferred renderer and Gamebryo. Ubisoft's Lead renderer is neither. | Unlit hands look pasted on. | medium |
| Physics hands that stop at walls | The level's static collision streamed to the runtime | Where Blacklist keeps its collision: not known. | large |
| Fire, reload, ammo | Trigger to the game's fire, the rack to one Reload press, the round count back for recoil | Low with the fallback mechanics. | small to medium |
| Moving | Stick to the game's movement, crouch to its crouch, roomscale absorbed into the view | Roomscale walking needs the pawn moved. Sam's moves are animations with momentum. | medium |
| Cover, takedowns, climbing, mark and execute | Buttons or gestures. The game plays its animations with the camera outside. | The game's design, not code. A takedown is a canned animation of two bodies, not a hit (spec). | large, and the result unsure |

## Stages, if it were done anyway

| Stage | What you get | Cost | Model |
| --- | --- | --- | --- |
| 0. Runtime as display only | The game as now (third person, seated), shown through the framework's runtime: OpenXR, its reprojection, its desktop view. No hands. | medium | Opus 5.5, high |
| 1. First person with a gun in hand | Option B plus the fallback mechanics: one hand holds the current gun (a stand-in model), the shot follows the barrel, reload by gesture. Third person for everything the game animates. | large | Opus 5.5, high |
| 2. Full | Stage 1 plus extracted models, a rig per weapon, collision for the hands, Sam's body by IK, lighting. | huge | Fable 5.2, high |

Stage 0 gains little against what runs now. The tick rate is already at the headset's
in the harness (71 to 75 a second, docs/status.md). Stage 1 is the only one that says
whether hands make Blacklist better. Stage 2 is only worth it after stage 1 has been
played and liked.

## Where the framework fits better

Oblivion is the framework's own first game and has a full adapter there. The sister
project `../OBVR` is Oblivion VR. If the aim is to try the framework, the place to judge
it is Oblivion (guess, from the fit: first person, swords, bows, spells), or its own
test range (`rustvr-play`, about an hour to build and try, with the headset).

## The cheapest steps that decide

1. **Rough first-person toggle** (spec option B): one to two days, Opus 5.5 at medium.
   Answers whether first person is fun in Blacklist at all.
2. **The framework's test range in the headset**: about an hour, your build and your
   headset. Answers whether its hands and guns feel worth the port.
3. **Ask the author** whether the framework is still worked on: the public repository
   has not changed since 2026-11-02.

Only with yes, yes and yes does stage 1 make sense.

## Sources

- github.com/chasmlol/chasms-vr-framework: README, docs/DESIGN.md,
  crates/adapter/src/lib.rs and tracking.rs, Cargo.toml (read 2026-12-02); the
  repository's tree and dates through the GitHub API (measured).
- github.com/chasmlol/chasms-vr-oblivion: README (read 2026-12-02).
- docs/spec-first-person.md, docs/status.md, docs/architecture.md in this repository.
- The clone at commit `ec7ea6f10e0bb7a49f3e83e21c9dfe97dfa2d19c`, built and run on
  2026-12-02: `crates/runtime/src/session.rs` (what the runtime does with a game's
  state and pictures), `crates/adapter`, `crates/protocol`, `crates/xrsim`,
  `docs/XRSIM.md` (read); its scenarios and the run `win-chasm` (measured).
