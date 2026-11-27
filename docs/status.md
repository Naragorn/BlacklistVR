# Status

As of 2026-11-27. "Measured" means a harness run named here shows it; a run in a
headset has not happened yet - nothing below is seen in one.

## Works (measured in the harness)

- The plugin loads through the Ultimate ASI Loader beside the Fusion Fix, finds its
  sites in `Blacklist_DX11_game.exe` and logs them (`first-light`).
- The harness starts the game headless beside the player's and reaches the mission
  without input in about 70 seconds (`first-light`).
- A VR session against the stand-in runtime: the renderer moved to the game's thread,
  the game held to the headset's 75 Hz, two eye textures submitted every tick
  (`vr-first`: 75 left and 75 right pictures a second).

## Built, not verified

- One render an eye with the queues flipped by hand (Director.cpp, RenderFrameHook).
  The first stereo run showed why it is needed (two views in one frame, most buildings
  missing); the fix has not run yet.
- AER (`[VR] StereoMode=AER`): unit-tested plan; in the first run the eyes were
  swapped by the same frame of latency.
- The head's pose into the camera: unit-tested arithmetic; the roll's sense is read in
  the rotation matrix builder (0x005355E0), the order of the three angles assumed.

## Open, in the order planned

1. Verify stereo and the head's angles in the harness (pose script `tools/poses/angles.txt`).
2. Eye-sized frames: the game's resolution set to the headset's eye size (its `SetRes`,
   0x00A83640), so the interface keeps its shape and the picture its sharpness. Until
   then an eye is the game's 16:9 frame, squeezed.
3. Head-gaze aiming: the game's aim follows the head. The camera probe
   (`[Debug] CameraProbeAtSecond`) is built to find the camera's direction fields.
4. The interface and the HUD at a depth instead of infinity; films and loading screens
   on a screen in the room.
5. A recenter key, settings for the eye distance scale and the world scale, comfort.
6. Measure a heavy scene; decide on single pass from the numbers.
7. Windows: build is the same file; nothing has run there. The DirectX 9 executable:
   sites found, nothing run.

## Not known

- World units to the metre (100 assumed).
- What the engine keeps per frame in the queues' two sides besides commands; the hand
  flip assumes both eyes should render from the side the tick's logic wrote.
- Whether SteamVR under Proton takes `Submit_TextureWithPose` with a Direct3D 11
  texture from a 32-bit game (AER needs it).
