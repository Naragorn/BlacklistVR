# Repository instructions

BlacklistVR is a VR mod for Tom Clancy's Splinter Cell Blacklist (2013): native stereo
rendering, head tracking, head-gaze aiming, played seated with mouse and keyboard or a
gamepad ("Luke Ross style" - no motion controllers). An ASI plugin, 32-bit, OpenVR.
Sister project and source of much of the method: `../OBVR` (Oblivion VR).

## Where things are

- `docs/architecture.md` - what the plugin does in a frame and why it is built that way.
- `docs/engine.md` - what is known about the game's engine, each fact with its evidence.
  **Read it before touching rendering, the camera or the frame flow.**
- `docs/harness.md` - running the game headless with a build under test.
- `docs/status.md` - what works, what is open, what comes next.
- `docs/spec-first-person.md` - a draft for a decision: whether the mod should go first
  person, with what was read about the game and about other mods.
- `docs/study-chasms-vr-framework.md` - a study: a full VR port (hands, physical guns)
  on the Chasms VR Framework, what an adapter needs and what is here already.
- `chasm/` - the link to that framework's runtime (`[VR] Runtime=Chasm`): a Rust
  library with a C interface, `src/vr/ChasmLink.h` its C++ side, `src/vr/ChasmSpace.h`
  the arithmetic, `src/vr/RuntimeChasm.cpp` the caller.
- `src/game/Sites.h` - the address authority: every code site of the game, its pattern
  and its two sources. `src/game/EngineLayout.h` - every object offset, with its source.

## Quality and scope rules

- Prefer root-cause fixes over workarounds. "It works now" is not a finding.
- Two sources for every address or offset before it is used: the disassembly of the
  shipped executables and one independent source (a run-time observation, the Fusion
  Fix's source, a second site that agrees). Write both into `Sites.h` / `EngineLayout.h`.
- Sites are found by byte pattern, never by a bare address, so one table serves
  `Blacklist_DX11_game.exe` and `Blacklist_game.exe`. A pattern for a function that is
  detoured starts after the entry's first bytes (another plugin's jump may stand there).
- Coexist with the Fusion Fix (ThirteenAG, `scripts/SplinterCellBlacklist.FusionFix.asi`):
  nearly every player has it. A site it also hooks is chained, not refused
  (`core/EntryPlan.h`).
- Mark every statement as measured / read, derived, or unverified. Never promote a guess.
- Test-driven: decisions live in pure headers (no Windows, no game) with a test in
  `tests/` that exercises every flow, refusals and fallbacks included. Windows and
  game code is a thin caller.
- No giant functions or files: a function at or under 100 lines, a file at or under
  1000.
- Code, comments, documentation and commit messages in English. No Co-Authored-By or
  session lines in commits.
- Without a headset or a runtime the game must run exactly as without the plugin.

## Build and test

```
cmake -S tests -B build-linux-tests -G Ninja -DCMAKE_CXX_COMPILER=clang++ -DCMAKE_CXX_FLAGS=-m32
cmake --build build-linux-tests && ctest --test-dir build-linux-tests --output-on-failure
python3 -m unittest discover -s tools -p 'test_*.py' && python3 -m unittest discover -s tools/pe -p 'test_*.py'
cmake -S . -B build-linux-clangcl -G Ninja -DCMAKE_BUILD_TYPE=Release --toolchain cmake/toolchain-linux-clang-cl.cmake
cmake --build build-linux-clangcl
```

The link to the Chasms VR Framework is built apart (Rust 1.99 with the target
`i686-pc-windows-msvc`; the framework comes as a cargo git dependency pinned to a
commit), in `chasm/`. On Windows:

```
cargo test
cargo build --release --target i686-pc-windows-msvc
```

On Linux through `chasm/cross-linux.sh` (its top has the one-time setup: a Rust of its
own under `~/tools/rust-win` and a 64-bit xwin sysroot; the tests run under Wine):

```
chasm/cross-linux.sh i686 test --target i686-pc-windows-msvc
chasm/cross-linux.sh i686 build --release --target i686-pc-windows-msvc
```

`blvr_chasm.dll` goes beside `BlacklistVR.asi`. The plugin builds and runs without it;
it is only loaded with `[VR] Runtime=Chasm`. The framework's own programs
(`rustvr-play.exe`, `rustvr-xrsim.exe`) are built from the player's public fork of it,
github.com/Naragorn/chasms-vr-framework, branch `blvr-patches` (the upstream commit
ec7ea6f and our changes as commits on it; `chasm/Cargo.toml` pins the same fork at a
commit of that branch): `cargo build --release -p rustvr-runtime -p rustvr-xrsim` in a
clone of it (on Linux: `chasm/cross-linux.sh x86_64 build --release --target
x86_64-pc-windows-msvc -p rustvr-runtime -p rustvr-xrsim`). A change to the framework is
a commit on `blvr-patches`, pushed to the fork, and the pin in `chasm/Cargo.toml` moved
to it. Commits there are public: author them with the GitHub noreply address
(`2621756+Naragorn@users.noreply.github.com`), never the player's mail. Without the
branch's first change the runtime shows each eye the other eye's picture whenever it
moves a picture; without the second its textures cannot be opened under Proton
(docs/status.md). Until 2026-12-04 the changes were patch files in `chasm/patches/`.
`tools/blvr_eyes.py RUN_DIR` says for every capture of a run whether the eyes' pictures
are in order; the Windows harness runs it at the end of a `--chasm` run and fails the run
on an exchanged one.

The plugin is built with clang-cl against the xwin sysroot under `~/tools/xwin`
(`cmake/toolchain-linux-clang-cl.cmake` says how it is set up); the same file loads on
Windows and under Proton.

## Packing a release

`python3 tools/blvr_release.py [--tag=-beta1]` after the clang-cl build, from a clean
commit: `dist/BlacklistVR-<version><tag>.zip` unpacks into the game's folder
(`src/SYSTEM/scripts`: the plugin, `assets/BlacklistVR.ini`, the README, `openvr_api.dll`,
the two licences), `...-source.zip` is what the plugin is built from at that commit (the
GPL asks for it wherever the plugin is handed on; it goes out beside the archive while the
repository is private - no working notes, no harness, and refused if the committer's
mail address stands in it), beside them the linker map and the SHA-256. The script
refuses a plugin older than its sources, changed tracked files, a settings file that is
not the seated mod's defaults or has `[Debug]`, and another `openvr_api.dll` than the
pinned one. `blvr_chasm.dll` and the harness's stand-ins are never in it. The version is
the `project()` line of `CMakeLists.txt`.

## Running the game (Linux)

`tools/blvr-run.py` runs the game headless beside the player's own: a slot under
`~/.local/share/blvr-harness` with a mirror of the game folder and its own Proton
prefix, inside gamescope's headless backend, silent. `--vr` puts the stand-in OpenVR
runtime (`tools/mock-openvr`) in SteamVR's place. Steam has to run; SteamVR does not.
The game reaches the mission (the last checkpoint) about 70 seconds after the start,
with no input - the player's Fusion Fix skips the intro and the start screen.

- Other sessions measure on this machine (OBVR, OBNG). **Send BUSY to them before a
  game run and FREE after it** when they have asked for a quiet machine, and keep the
  game closed while one of them measures.
- One slot at a time unless you checked that two start together: a second Ubisoft
  Connect start beside a first one failed once (2026-11-27).
- The player's game folder and prefix are never written by a harness run. Deploying
  into the player's game is a separate, deliberate step.

## Reading the executables

- `tools/pescan.py` - patterns, RTTI vtables, call sites, strings, disassembly, without a
  disassembler database.
- `tools/decompile.sh 0x<entry> ...` - Ghidra's pseudo-code for single functions in
  seconds (no full analysis), into `artifacts/decompile/`.
- Engine lineage: Unreal Engine 2.5 with Ubisoft's renderer ("Lead", `l3d`). The
  executables carry MSVC RTTI (class names) and are not packed.

## Two working copies (since 2026-12-02)

- Linux works in `~/Projects/BlacklistVR` (btrfs), Windows in `D:\Modding\BlacklistVR` (NTFS, the Games drive). They are separate clones; GitHub (`origin`, private) is the only link between them. Linux no longer builds, runs or commits in the Windows copy: heavy writes through the Linux ntfs3 driver corrupted the drive's MFT (chkdsk 2026-12-02).
- Start of work on either side: `git pull`. End: commit and `git push`. A branch that the other side should see must be pushed.
- Commits are authored as Naragorn <NYonis@gmx.de>.
