#pragma once

#include "game/SiteResolve.h"

namespace blvr::game {

// The code sites of the game BlacklistVR knows, and how each is found.
//
// This table is the address authority. Every entry names two sources that
// agree: where the address or pattern comes from, and what the disassembly of
// the shipped executables shows there. The addresses in the comments are
// Blacklist_DX11_game.exe (SHA-256 c6b9f330...) / Blacklist_game.exe
// (158efc5d...), Steam build 11456152, read with tools/pescan.py on
// 2026-11-27. "Fusion Fix" is ThirteenAG/WidescreenFixesPack,
// source/SplinterCellBlacklist.FusionFix at 97af741 (2026-11-27).
enum class Site : UInt32 {
	// uint8_t* GetEngine(): cdecl, returns the UGameEngine.
	// 0x00532210 / 0x007DB550. Fusion Fix Splitscreen.ixx `engine`; the
	// function reads two globals and returns one of them.
	GetEngine,

	// The four constructors of FCameraSceneNode (RTTI .?AVFCameraSceneNode@@,
	// vtable 0x029A0FF4 written at +0x42 of the first). thiscall, the node in
	// ecx. They start alike and follow each other in the code; told apart by
	// their order and by their own return instruction. Fusion Fix
	// CameraContracts.ixx lists the same four with the same returns.
	//   (viewport, viewActor, FVector* origin, FRotator* rotation, float fov)                      ret 14h
	SceneNodeFov,              // 0x005ACB60 / 0x00851160
	//   (..., float fov, float secondaryFov)                                                       ret 18h
	SceneNodeFov2,             // 0x005ACDA0 / 0x008513A0
	//   (..., float fov, float secondaryFov, float nearPlane, float farPlane)                      ret 20h
	SceneNodeFov2NearFar,      // 0x005ACFE0 / 0x008515E0
	//   (..., float fov, float nearPlane, float farPlane)                                          ret 1Ch
	SceneNodeFovNearFar,       // 0x005AD210 / 0x00851810

	// The renderer's per-view steps (Fusion Fix Splitscreen.ixx `renderView`,
	// `prepareView`, `viewPoolReset`; the patterns are unique in both
	// executables). Reconnaissance taps only so far.
	//   Renders one view: thiscall, the renderer in ecx, the view's
	//   parameters at ecx+20FCh, its index at parameters+26Ch.
	RenderView,                // 0x016DBA90 / 0x0195B6D0
	//   Inside the function that prepares a view, right after the new view's
	//   index (from [edi]) is stored: esi -> the render context pointer.
	PrepareViewIndexSet,       // 0x0174B486 / 0x019C4E46
	//   Resets the render context's view pool once a frame: ecx = context.
	ViewPoolReset,             // 0x0175D520 / 0x019D6A90

	// void RenderViewport(ViewInfo*): cdecl. Everything a viewport shows in
	// one frame: the views of the world (the split screen's, the player's,
	// the render targets'), the interface, and - with the renderer's
	// threading off - the rendering and the present itself. Called by the
	// engine's Draw (vtable +80h, 0x005BBAB0, at 0x005BBB29); read in Ghidra's
	// decompile 2026-11-27, and seen at run time: the present's call stack
	// with threading off is 0x01603614 < 0x016D83E7 < 0x006693CF (inside this
	// function) < 0x005BBB2E.
	RenderViewport,            // 0x00668D10 / 0x00907B30
	// void SubmitView(ViewInfo*, views*, renderTarget*): cdecl. Builds the
	// camera scene (the Fov2NearFar constructor, at 0x006688D2) for one view
	// and renders the world through it. RenderViewport calls it once for
	// each view; the player's own with a null render target (0x00668EB9).
	SubmitView,                // 0x006687D0 / 0x009075F0
	// Inside the function that reads the [l3d] settings (0x0052B850), where
	// the value read for "Threading" is about to become the renderer's
	// threading flag (options +1D3h, stored at 0x0052B922): [ebp-4] holds it.
	ThreadingRead,             // 0x0052B91B / 0x007D5B4B

	// The renderer's frame and its command queues (decompiled 2026-11-27;
	// docs/engine.md "The frame's command queues" has the whole picture).
	//   char RenderFrame(renderer*, scene*): cdecl. Runs what the game side
	//   queued (0x0161D0C0), renders the queued views and presents. Called by
	//   RenderViewport when the renderer's threading is off (0x006693CA), and
	//   by the render thread's job otherwise (0x0161D48C).
	RenderFrame,               // 0x0161D210 / 0x018AABB0
	//   void FlipQueues(): swaps the queues' two sides - what the game side
	//   wrote becomes what the renderer runs next. One caller, the main loop's
	//   end-of-tick function (0x0052E663).
	FlipQueues,                // 0x0161CA80 / 0x018AA420
	//   void AdvanceFrame(): the queue frame counter and the queues' upkeep;
	//   the main loop calls it right after the flip (0x0052E668).
	AdvanceFrame,              // 0x0161CAA0 / 0x018AA440
	//   void MarkFlipped(): third of the calls the main loop makes around its
	//   flip (0x0052E672): sets a flag (+34h, 04000000h) on every object of a
	//   pending list and empties the list. What the flag means is not known;
	//   BlacklistVR calls it where the main loop does, after a flip.
	MarkFlipped,               // 0x0161D5F0 / 0x018AAF80
	//   int RunCommands(queueSide*): cdecl. Runs every command object of one
	//   side of a queue - each one's first virtual, then its second with 0 -
	//   the side's data at +8, its size at +10h, a command's own size at +4
	//   (read: 0x0163A310). A reconnaissance tap only.
	RunCommands,               // 0x0163A310 / 0x018C6AF0

	// Inside UWindowsViewport's input update (vtable +68h, 0x01AF2880), once a
	// frame on the game's thread, after the mouse and before the keys: esi =
	// the viewport (Fusion Fix Mouse.ixx hooks the same instruction).
	InputUpdateKeys,           // 0x01AF39F9 / 0x01ACC369
	// void* GetActorCamera(actor): thiscall. The camera object of a player
	// controller (+6A4h), or null for one whose byte +4Dh is 2 (read; Fusion
	// Fix Camera.ixx `actorCamera`).
	GetActorCamera,            // 0x00E5C9A0 / 0x010F2220

	// int UD3DRenderDevice::SetRes(viewport, width, height, mode, refresh,
	// adapter): thiscall. Sets the frame's size and the window mode (0
	// windowed, 1 exclusive fullscreen, 2 borderless); the device keeps them at
	// +B4h, +B8h and +B0h (read in the decompile; Fusion Fix Window.ixx hooks
	// the same function under this name, with one pattern an executable).
	SetRes,                    // 0x00A83640 / 0x00D1C070

	// void UD3DRenderDevice::ValidateResolution(viewport, int* width,
	// int* height, int* mode, int* refresh, +4 more): thiscall, ret 24h.
	// SetRes calls it (0x00A83745) before it uses the size; for a window it
	// may put a size derived from the desktop in place of the one asked for
	// (0x008E71A0: read; run: 2986x3020 asked, 2834x1594 made of a 3200x3200
	// desktop, 2026-11-27). Fusion Fix Window.ixx hooks the same function
	// under this name.
	ValidateResolution,        // 0x00A81C00 / 0x00D1B470

	// int UD3DRenderDevice::Letterbox(int* x, int* y, int* width, int* height):
	// thiscall, the device's virtual +98h, ret 10h. The rectangle of the frame
	// the world is drawn into: the whole frame at 16:9, a 16:9 part of it
	// otherwise; 1 when it is a part (read; run: a 2986x3020 frame gave a
	// 2986x1680 viewport, 2026-11-27). Fusion Fix WidescreenFix.ixx hooks the
	// same function under this name and makes it the whole frame.
	Letterbox,                 // 0x00A804E0 / 0x00D19750

	// char InitialRenderer(options*, arguments): cdecl. Creates the renderer
	// at the engine's start from a block of video options - the first SetRes
	// comes from inside it (run: asked from 0x00530DA8, 2026-11-27) and it
	// applies the block (calls ApplyOptions at 0x005310BB). Fusion Fix
	// Window.ixx hooks the same function under this name.
	InitialRenderer,           // 0x00530A10 / 0x007DA010

	// int ApplyOptions(options*): cdecl. Applies a block of video options:
	// SetRes with the block's mode and that mode's size (device virtual
	// +68h), then, on success, the block becomes the applied one (55h dwords
	// copied to 0x0310C320; read). The game's per-tick application of
	// requested options (0x0066FEC0) goes through it (run: SetRes asked from
	// 0x0066FE61, 2026-11-27).
	ApplyOptions,              // 0x0066FB10 / 0x0090E7B0

	// SaveOptions(options*, int): cdecl. Writes a block of video options to
	// videoSettings.ini; six callers, the options menu among them (read:
	// the call sites; Fusion Fix Window.ixx names it "the videoSettings.ini
	// writer (sub_66AF40)" and calls it itself).
	SaveOptions,               // 0x0066AF40 / 0x00909BE0

	// Inside D3DRenderer::RenderHUD (0x016DAE60, thiscall(renderer, char
	// clear); decompiled 2026-11-27), where the interface's viewport is set
	// for the last time before the interface is drawn: the arguments of
	// SetViewport(device, x, y, width, height, 0.0, 1.0) are being pushed.
	// The site is the instruction after `movss [esp], xmm0` (0x016DB3B7 /
	// 0x0195AFE4): Fusion Fix WidescreenFix.ixx plants its own hook on those
	// five bytes ("D3DRenderer__RenderHUD"), and names the same values:
	//   DirectX 11: push eax (height); mov eax, [ebp-0ACh] (x) - y in edx, width in ecx
	//   DirectX 9:  push edx (height); mov edx, [ebp-0B4h] (x) - y in ecx, width in eax
	// (the bytes of both executables read 2026-11-27).
	HudViewport,               // 0x016DB3BC / 0x0195AFE9

	// Rotator* CameraRotation(cameraActor, Rotator* out): thiscall, ret 4.
	// Where the player's camera looks, for the game's logic: the rotation the
	// camera object (actor +61Ch) keeps at +1530h, or zeros without one.
	// Read in the decompile (55 bytes). MEASURED with the access watch (run
	// win-watch-1534): once a tick the player controller's tick asks through
	// it (0x00E7120F in the controller's own accessor 0x00E711D0, called at
	// 0x00E822C4) and writes the answer to the controller's view rotation
	// (+5D8h, 0x00E822D5); eight other callers (0x01416890 ... 0x014BB540).
	// The camera's own update and the renderer do not go through it.
	CameraRotation,            // 0x00D1BE90 / 0x00FB1B10
	// void MoveDirection(controller): thiscall, a virtual of the player's
	// controller (its one reference is a vtable's, 0x02AC59A0). Which way the
	// player walks: the direction of the keys or the stick, turned by the
	// camera's heading - it asks the controller's accessor for the camera's
	// rotation three times (0x00E71318, 0x00E715B5, 0x00E71797) and adds the
	// input's angle to the yaw (the result goes to controller +578h), and
	// does the same once more with the controller's view yaw (+5DCh, read at
	// 0x00E71861; the result goes to +5CCh). Read in the decompile. MEASURED
	// (runs win-gaze-walk, win-watch-walk, win-gaze-walk-camera of 22:01): one
	// press of a key moved the player 31 units along the camera's heading with
	// the head straight; with the head turned 30 degrees and the gaze told to
	// this function, 31 degrees off it; with the gaze kept from the function's
	// questions alone, still 31 degrees off; with the view yaw the camera's
	// own for the call as well, along the camera's heading again.
	MoveDirection,             // 0x00E71240 / 0x01106820
	// void CameraLook(camera): thiscall on the camera object. The step of the
	// camera's update that turns the camera by the player's look input: it
	// keeps the rotation it starts from (+78h = +6Ch) and calls the camera
	// mode's virtual +74h with the tick's look input (camera +470h, +474h) and
	// the rotation (+6Ch). Read in the decompile; MEASURED with the access
	// watch (run win-watch-camera-70): the writes to the working yaw between
	// 0x00DA4042 and 0x00DA480E, called from the update at 0x00DB1949.
	CameraLook,                // 0x00DA4030 / 0x01039A90
	// void JoyAxis(viewport, input, key, value, seconds): thiscall, ret 10h.
	// How a gamepad's sticks and triggers reach the input: the viewport's
	// input update reads XInput and calls this for the keys E0h, E1h (left
	// stick), E2h, E9h (right stick, E9h up and down, negated) and E3h, E8h
	// (triggers) - not CauseInputEvent (read: 0x01AF2B6E ff.). It only does so
	// for a pad DirectInput has listed as an XInput device (0x01AF24E0), so a
	// stand-in xinput1_3.dll alone is never asked (MEASURED: run win-shot of
	// 22:54, the stand-in's log). The camera probe calls it to play a stick;
	// with [Debug] AimLog it is detoured, to count what a real pad sends.
	JoyAxis,                   // 0x008BE2E0 / 0x00B590C0
	// void CameraTick(cameraActor): thiscall. The camera's tick: the camera
	// object's update (0x00DC4A90, called at 0x00DC68AD). The update works
	// out the camera's aim rotation (game/EngineLayout.h, kCameraAimRotation)
	// and puts the camera's place and rotation into the camera's ACTOR (+9Ch,
	// +A8h; the write at 0x005ED53E, called from 0x00D60CCC) and its rotation
	// into the player's controller as well (the same write, called from
	// 0x00D60D15). One caller, the controller's view function (0x00E5C460 at
	// 0x00E5C4C6), which then hands the actor's place and rotation to the
	// renderer. Read in the decompiles; MEASURED with the access watch (runs
	// win-shot-watch of 23:27 and win-watch-controller: who touches the
	// actor's and the controller's +ACh, in a tick's order). The game's logic
	// reads the actor's rotation some two dozen times a tick (0x004F0D18,
	// called from 0x00E70B3B) and the controller's some six times (called
	// from 0x008E25E7); what for is not known - a shot does NOT go by them
	// (run win-shot-controller: with the gaze in both, the figure still turned
	// to the camera's own heading).
	CameraTick,                // 0x00DC67C0 / 0x0105C220
	// void AimTrace(camera): thiscall on the camera OBJECT. Once in the
	// camera's tick (called at 0x00DC4CBB, after the step at 0x00DC4CA6 has
	// worked out the aim rotation), and from 0x00DA3F10. It traces a line
	// from the camera's place along its aim rotation (0x00D81180: +E0h,
	// +BD8h, the weapon's range) and keeps what the line struck in five
	// records of the camera's ACTOR (+624h, +66Ch, +6B4h, +6FCh, +744h;
	// game/EngineLayout.h, kCameraActorAimHit). A shot goes to the place of
	// the second one when it struck something (0x00D685A0: the actor's +670h
	// set -> the point at +674h; else the camera's place plus the aim
	// rotation's direction times the range). Read in the decompiles. MEASURED: the
	// access watch (run win-shot-watch2: the aim rotation read at 0x00D8120B
	// and 0x00D81457 once a tick, called from 0x00D8F02F < 0x00DC4CC0); a
	// shot in the open follows the aim rotation put there after the tick
	// (run win-shot-aim), one with a wall or a person before the camera went
	// where the camera looked (the play test of 2026-11-28, 12:43) - the
	// trace ran with the camera's own aim. Detoured: the aim rotation is the
	// gaze for the length of the call (vr/GazeHooks.cpp).
	AimTrace,                  // 0x00D8EF50 / 0x01024A50
	// FVector* WorldToViewport(cameraActor, out, worldPoint): thiscall, ret
	// 8. Where a point of the world lies in the viewport's pixels, as the
	// game's own camera sees it: the camera's kept scene (+7E8h) projects it
	// (0x00D4CCE0). One caller, the interface's own world-to-viewport
	// (0x01A5B0E0), whose answer goes through the viewport-to-stage step
	// (0x01A61D50; the Fusion Fix names it UI::HudScene::
	// GetViewport2MoviePosition: "a viewport position stretched over the
	// 1280x720 stage") to sixteen places that draw something on a point of
	// the world (from 0x018E1A6B on). Read in the decompiles. MEASURED: run
	// win-marks-camera0 (docs/status.md). Detoured: while the gaze aims, a
	// point the game's camera has in its picture is answered with where it
	// lies on the interface's plane as the head sees it (vr/HudPlacement.h,
	// PointOnStage, MarkByHead).
	WorldToViewport,           // 0x00D61700 / 0x00FF72C0
	// float* ReticlePlace(cameraActor, out): thiscall, ret 4. Where the
	// reticle is, in the viewport's pixels: the place the camera object keeps
	// at +BCCh (game/EngineLayout.h), or the viewport's middle in another
	// mode of the game's. The interface asks it to draw the reticle (seven
	// callers from 0x01A5EFB0 on), the camera to pick what is nearest to it
	// (0x00DA9587). Read in the decompile; the Fusion Fix hooks the same
	// function ("ReticlePosition" in its WidescreenFix.ixx: "the reticle is
	// at the camera's reticle position ... the shots go there"). MEASURED:
	// run win-reticle. Detoured: while the gaze aims the answer is the
	// viewport's middle (vr/GazeAim.h).
	ReticlePlace,              // 0x00D4CB80 / 0x00FE2750
	// The last step of the interface manager's update of covered scenes
	// (0x01877780): mov [esi+52Ch], bl - bl says whether a scene that covers
	// the screen is shown (a menu, a dialog, a loading screen: a shown scene
	// with +211h set), esi is the manager. Read in the decompile. Second
	// source: the Fusion Fix reads the same bl earlier in the function for
	// its black bars ("CoveringScene" in its WidescreenFix.ixx, the pattern
	// 84 DB 0F 84 ? ? ? ? 8D 86 20 01 00 00 at 0x018778C4 - 17Ch bytes before
	// this site, so the two do not meet). MEASURED: run win-menu-screen.
	// Tapped: while a scene covers the game the interface's plane stands in
	// the room (vr/HudPlacement.h).
	CoveredScenes,             // 0x01877A40 / 0x0045AA4C
	// Inside the viewport's input update (0x01AF2880), where the game decides
	// whether to ask XInput for a pad: cmp dword ptr [eax*4 + table], 0 - eax
	// the pad's number, the table the game's marks "this pad is an XInput
	// pad" (filled at 0x01AF24E0); a zero skips the pad, and XInputGetState
	// follows 39h bytes on. The pads' DirectInput devices stand 18h bytes
	// before the table, the pad the game plays with 40h bytes before it
	// (read: 0x01AF0E60, 0x01AF10C0, both executables' disassembly). Not
	// hooked: the harness's pad gate reads the table's address from the
	// instruction (probe/PadGate.h). MEASURED: run win-pad-sticks.
	PadGate,                   // 0x01AF28FD / 0x01ACB26D

	// void HideActorForViewport(AActor*, UViewport*) and its counterpart that
	// shows the actor again: cdecl, called, not hooked. Each takes the actor's
	// render node (actor+30Ch) and the viewport's specifics (viewport+538h)
	// and queues a command for the renderer (queue 0, through 0x00A2ECA0)
	// whose function (0x00A2F870 / 0x00CDB850: specifics, node, bool) adds
	// the viewport's key (specifics+4) to a list in the node (data +104h,
	// count +108h; no duplicates) or takes it out. A null node or viewport:
	// nothing. The renderer's gather of a view's nodes (0x01745620) skips a
	// node whose list holds the view's key (0x01745796: the view's options
	// +2D0h, which SubmitView's options builder copies from the viewport's
	// specifics, 0x00666366 / 0x00666C84).
	// READ: the disassembly of both executables (the patterns below hold the
	// offsets as their own bytes and match once in each), Ghidra's decompile
	// of 0x00A2F870 and of 0x01745620, 2026-12-02. Second source: the game's
	// own use - 0x00DA6B10(pawn, bool), its switch to a first-person actor,
	// calls these two for the pawn, its weapons and their attachments with
	// the pawn's viewport (decompile, artifacts/decompile/0x00da6b10.c); and
	// the two functions differ in the one byte of the flag they queue.
	// MEASURED (run win-chasm-mission, 2026-12-02): the pawn hidden for the
	// player's viewport is gone from both eyes' pictures, and two ticks on its
	// node's list holds one entry, the viewport's key.
	HideActorForViewport,      // 0x00A2F930 / 0x00CDB910
	ShowActorForViewport,      // 0x00A2F970 / 0x00CDB950

	// void AttachedRoot(float out[10], parentBoneInTheWorld*, float
	// rootTurn[4], float offset[3], float scale): cdecl, the caller cleans.
	// Works out where the root bone of a model stands that hangs on a bone of
	// another model: a quaternion, a place and a scale, from the parent's
	// bone in the world and the attach's offset. A weapon in the figure's
	// hand is such a model; its evaluation (0x00967B60) then writes the
	// weapon actor's place from that root. READ: the disassembly (the
	// arguments at [ebx+8] .. [ebx+18h], the result copied to [ebx+8]) and
	// the decompiles of 0x01CE0390, 0x01CE04A0 (the lazy update of a bone,
	// which calls it for bone 0 of an attached model) and 0x00967B60,
	// 2026-12-02; the pattern matches once in each executable.
	// MEASURED (runs win-chasm-weapon-hand, 2026-12-02, the DirectX 11
	// executable): for the weapon in the player's hand it is called five
	// times a tick in the mission, from 0x01D7FD6B (twice), 0x01D8228E and
	// 0x009785D9 (twice), all of them between the tick's start and its
	// renders and none on the game's thread; the place it gives is the place
	// the weapon's actor then has, to a tenth of a unit, and its quaternion
	// the actor's rotation (vr/HandWeapon.h, QuatOfAxes: 99 pairs). A root
	// written into its result is the actor's place and rotation in the same
	// tick, and the weapon is drawn there. The call from 0x009785D9 already
	// gets from the game the root the earlier ones were given - it works from
	// what they left; not read how. In a film or at a level's start the
	// weapon hangs on bone 0 and one call comes from 0x01CE054D on the
	// game's thread. Detoured on the Chasm runtime with [VR] HandWeapon, and
	// with [Debug] WeaponLog or WeaponLift (vr/HandWeaponGame.cpp). The
	// DirectX 9 executable: its pattern only, no run.
	AttachedRoot,              // 0x01CE0390 / 0x01CB8EA0

	// int ClipSize(): thiscall on a weapon's ammunition holder
	// (game/EngineLayout.h, kWeaponAmmo) - the rounds a full magazine holds:
	// the weapon's base, from the holder's +2Ch at +C8h, scaled and raised by
	// each of the weapon's upgrades that is on (+764h/+768h; the upgrade's
	// +700h at +68h and +6Ch). Changes nothing. READ in the disassembly,
	// 2026-12-03; second sites that agree: the setter of the rounds in the
	// gun clamps to it (0x00E00640), and the scripted job's "AmmoInClip"
	// (0x00E111D0) too; 0x00E097A0 fills the gun to it. The pattern starts
	// after its first two instructions and matches once in each executable.
	// MEASURED (runs chasm-linux-game-ammo of 17:28 and 17:57, called by
	// vr/GameAmmoGame.cpp): 12 for the pistol, the rounds its magazine held
	// at the mission's start and after the game's reload. The DirectX 9
	// executable: its pattern only, no run.
	ClipSize,                  // 0x00DFF1F0 / 0x01094B30

	// void RequestWeapon(APawn* pawn, int category): cdecl - asks the pawn to
	// take the weapon of an inventory category (1 the two-handed, 2 the
	// pistol, 3 the special; vr/Armoury.h). It checks the weapon can be taken
	// (0x00E760E0: an empty slot, or the two-handed one while hanging from a
	// ledge, refuse), returns if that weapon is in the hand already, writes
	// the request ([pawn+93Ch]+1A9h) and sets the pending bit the swap state
	// takes it from ([pawn+93Ch]+4Ch, bit 3) - or, hanging or climbing, posts
	// "Equip" at once. The swap ends with the slot (+32h/+33h) and the item in
	// the hand (+4B8h) changed in one call. READ in Ghidra's decompile,
	// 2026-12-04; second source: the inventory's own request 0x00D15A50
	// (thiscall on the inventory, the category its argument) calls it with
	// the inventory's owner (+28h) - the directional pad's way, without its
	// toggle (a second press of the long gun's key cycles its fire mode).
	// The pattern is its whole entry and matches once in each executable.
	// Not yet measured.
	RequestWeapon,             // 0x00E93B50 / 0x01128EB0

	// void AnimWorldPose(float seconds, UInt32* mask): thiscall on an
	// animation model, ret 8. Works out the model's bones in the world
	// (game/EngineLayout.h, kModelWorldBones) from its pose, then applies
	// cloth and inverse kinematics to them, and marks them worked out (the
	// model's +16h bit 7); with that bit set it returns at once. The game's
	// copy of the bones into a skinned mesh's draw (0x00A358F0) asks for them
	// through the model's vtable +6Ch (0x00967B60), which calls this one -
	// so what is written into the bones after it returns is what is drawn.
	// READ, 2026-12-04, the decompiles of 0x01CE5120, 0x00967B60, 0x00A358F0,
	// 0x01CE4040; the second source: it is the +64h of the vtables of
	// CAnimModel, CSCAnimModel (0x029F7ED4, checked), CAttachementAnimModel
	// and CIKSocketAnimModel, and the pattern matches once in each executable
	// (0x01CE5126 / 0x01CBDC36, the entry 6 bytes before; the DirectX 9 one
	// is its CSCAnimModel's +64h). Detoured with [Debug] BoneProbe
	// (vr/FigureBonesGame.cpp).
	AnimWorldPose,             // 0x01CE5120 / 0x01CBDC30

	// The point in the root-motion step of a figure's animation model
	// (0x009B0980, CSCAnimModel's vtable +4Ch) after it has set the pawn's
	// velocity from the animation root's move (+19Ch, +1A0h, +1A4h: the move
	// over the frame's time) and before it hands the pawn to its physics
	// (its vtable +1C0h, which for walking sweeps the pawn by that velocity,
	// physWalking 0x006268F0). esi is the animation model there, its +BC8h
	// the pawn. A branch for another kind of move (0x009B29F2) comes to the
	// same point without the velocity written. READ, 2026-12-04, the
	// disassembly and Ghidra's decompile of 0x009B0980 and 0x00596170; the
	// pattern - the three writes and the call - matches once in each
	// executable (0x009B2A60 / 0x00C4C340, the site 18h on). Tapped with
	// [VR] DirectWalk (vr/DirectWalkGame.cpp). Not yet measured.
	RootVelocity,              // 0x009B2A78 / 0x00C4C358

	// void CoverSearch(void* coverObject, int mode, const FVector* way, int
	// immediate): thiscall on the pawn, ret 10h. The probe the cover button
	// runs: a box swept from the pawn's place along `way` as far as the
	// pawn's reach (+E4Ch); a wall found (an actor whose +74h has 800h, its
	// normal no steeper than 0.2 up) is written to the cover object (pawn+93Ch:
	// +C0h the point, +CCh the normal) and the pawn's +944h bit 7 is set - the
	// cover button's state then takes cover there without a probe of its own
	// (its CanEnter 0x01565AE0 asks CanTakeCover 0x0151B230 first). READ,
	// 2026-12-04, the decompiles of 0x00D2DC60, 0x00EAC380 (the sweep),
	// 0x01565AE0, 0x01565DA0; the second source: 0x01565AE0 calls it so, and
	// the pattern matches once in each executable (0x00D2DC63 / 0x00FC38E3,
	// the entry 3 bytes before). Called with [VR] LeanCover
	// (vr/LeanCoverGame.cpp). Not yet measured.
	CoverSearch,               // 0x00D2DC60 / 0x00FC38E0

	Count
};

constexpr UInt32 kSiteCount = static_cast<UInt32>(Site::Count);

// The entry the four scene constructors share, and the game's own bytes of
// it: push ebp; mov ebp, esp; push -1. Five bytes, nothing relative.
constexpr UInt32 kSceneNodeEntryLength = 5;
inline constexpr UInt8 kSceneNodeEntry[kSceneNodeEntryLength] = {0x55, 0x8B, 0xEC, 0x6A, 0xFF};

#define BLVR_SCENE_NODE_PATTERN \
	"68 ? ? ? ? 64 A1 00 00 00 00 50 83 EC 10 56 57 A1 ? ? ? ? 33 C5 50 8D 45 F4 64 A3 00 00 00 00 " \
	"8B F1 89 75 F0 8B 45 08 50 E8 ? ? ? ? C7 45 FC 00 00 00 00 8B 45 10"

inline constexpr SiteSpec kSites[kSiteCount] = {
	{"GetEngine", "83 3D ? ? ? ? 00 75 09 A1 ? ? ? ? 85 C0 75 05 A1 ? ? ? ? C3", 0, 1, 0, nullptr, 0},
	{"SceneNodeFov", BLVR_SCENE_NODE_PATTERN, -5, 4, 0, "C2 14 00", 568},
	{"SceneNodeFov2", BLVR_SCENE_NODE_PATTERN, -5, 4, 1, "C2 18 00", 560},
	{"SceneNodeFov2NearFar", BLVR_SCENE_NODE_PATTERN, -5, 4, 2, "C2 20 00", 554},
	{"SceneNodeFovNearFar", BLVR_SCENE_NODE_PATTERN, -5, 4, 3, "C2 1C 00", 562},
	{"RenderView",
	 "55 8B EC 83 EC 08 A1 ? ? ? ? 33 C5 89 45 FC 57 8B F9 8B 87 FC 20 00 00 83 B8 6C 02 00 00 FF 0F 84", 0, 1, 0,
	 nullptr, 0},
	{"PrepareViewIndexSet", "8B 07 89 82 6C 02 00 00 8B 0E 8B 41 14 8A 90 E9 01 00 00", 8, 1, 0, nullptr, 0},
	{"ViewPoolReset", "33 C0 89 81 ? ? 00 00 89 41 1C 89 81 ? ? 00 00", 0, 1, 0, nullptr, 0},
	{"RenderViewport",
	 "68 ? ? ? ? 64 A1 00 00 00 00 50 81 EC A0 00 00 00 53 56 57 A1 ? ? ? ? 33 C5 50 8D 45 F4 64 A3 00 00 00 00 "
	 "E8 ? ? ? ? 50 E8 ? ? ? ? 33 DB 83 C4 04",
	 -5, 1, 0, nullptr, 0},
	{"SubmitView",
	 "83 E4 F0 83 C4 04 55 8B 6B 04 89 6C 24 04 8B EC 6A FF 68 ? ? ? ? 64 A1 00 00 00 00 50 53 81 EC ? ? 00 00 "
	 "A1 ? ? ? ? 33 C5 89 45 EC 56 57 50 8D 45 F4 64 A3 00 00 00 00 8B 7B 08 8B 07 83 B8 BC 06 00 00 00 8B 73 0C",
	 -6, 1, 0, nullptr, 0},
	{"ThreadingRead", "83 7D FC 00 0F 95 C1 88 8E D3 01 00 00", 0, 1, 0, nullptr, 0},
	{"RenderFrame",
	 "E8 ? ? ? ? E8 ? ? ? ? 8B F8 8B CF E8 ? ? ? ? 8B F0 8B 06 8B 90 C4 00 00 00 8B CE FF D2 80 3D ? ? ? ? 00 0F 85",
	 -5, 1, 0, nullptr, 0},
	{"FlipQueues", "B8 01 00 00 00 31 05 ? ? ? ? 31 05 ? ? ? ? C3", 0, 1, 0, nullptr, 0},
	{"AdvanceFrame", "FF 05 ? ? ? ? 53 33 DB E8 ? ? ? ? 85 C0 7E 33 56 57 33 F6 6A 00 53 56 E8", 0, 1, 0, nullptr, 0},
	{"MarkFlipped", "33 C9 39 0D ? ? ? ? 7E 21 BA 00 00 00 04 56 A1 ? ? ? ? 8B 04 88 8B 70 38 09 50 34 41 89 70 38", 0, 1, 0,
	 nullptr, 0},
	{"RunCommands", "55 8B EC 8B 45 08 53 8B 58 10 56 8B 70 08 03 DE 33 C0 89 45 08 3B F3 73 2A 57", 0, 1, 0, nullptr, 0},
	{"InputUpdateKeys", "83 BE 4C 08 00 00 00 74 10 66 C7 85 FD FE FF FF", 0, 1, 0, nullptr, 0},
	{"GetActorCamera", "80 79 4D 02 75 03 33 C0 C3 8B 81 A4 06 00 00 C3", 0, 1, 0, nullptr, 0},
	{"SetRes", "83 7D 0C 00 53 56 57 8B F1 7F 09 8B 86 B4 00 00 00 89 45 0C", -6, 1, 0, nullptr, 0,
	 "A1 ? ? ? ? 33 C5 89 45 FC 83 7D 0C 00 8B 45 08 53 56 57 8B F1"},
	{"ValidateResolution",
	 "68 ? ? ? ? 64 A1 00 00 00 00 50 83 EC 10 53 56 57 A1 ? ? ? ? 33 C5 50 8D 45 F4 64 A3 00 00 00 00 8B D9 89 5D F0 33 F6 39 35",
	 -5, 1, 0, nullptr, 0},
	{"Letterbox", "8B 81 B4 00 00 00 53 56 8B 75 10 89 06 8B 91 B8 00 00 00 8D 99 B4 00 00 00", -6, 1, 0, nullptr, 0},
	{"InitialRenderer",
	 "68 ? ? ? ? 64 A1 00 00 00 00 50 81 EC ? 01 00 00 A1 ? ? ? ? 33 C5 89 45 F0 53 56 57 50 8D 45 F4 64 A3 00 00 00 00 8B 45 0C 8B 75 08 33 DB 68 ? ? ? ? 89 75 B4 89 45 C8",
	 -5, 1, 0, nullptr, 0},
	{"ApplyOptions", "56 E8 ? ? ? ? 8B F0 89 75 F0 85 F6 75 05 5E 8B E5 5D C3 53 57 E8", -6, 1, 0, nullptr, 0,
	 "56 E8 ? ? ? ? 8B F0 85 F6 75 05 5E 8B E5 5D C3 E8 ? ? ? ? 85 C0 74"},
	{"SaveOptions",
	 "68 ? ? ? ? 64 A1 00 00 00 00 50 83 EC 24 53 56 A1 ? ? ? ? 33 C5 50 8D 45 F4 64 A3 00 00 00 00 8D 45 E8 50 E8 ? ? ? ? 83 C4 04 33 DB 89 5D FC 68",
	 -5, 1, 0, nullptr, 0},
	{"HudViewport", "50 8B 85 ? ? ? ? 51 52 50 57 E8 ? ? ? ? 83 C4 1C 8B CB E8", 0, 1, 0, nullptr, 0,
	 "52 8B 95 ? ? ? ? 50 51 52 56 E8 ? ? ? ? 8B 8D ? ? ? ? 83 C4 1C E8"},
	{"CameraRotation", "1C 06 00 00 8B 45 08 33 D2 3B CA 74 19 F3 0F 7E 81 30 15 00 00 8B 89 38 15 00 00 66 0F D6 00", -5, 1, 0,
	 nullptr, 0},
	{"MoveDirection",
	 "56 8B F1 F7 86 60 05 00 00 00 00 00 10 57 0F 85 ? ? 00 00 A1 ? ? ? ? 8B 8E 80 05 00 00 F3 0F 7E 86 78 05 00 00 66 0F D6 86 88 05 00 00",
	 -6, 1, 0, nullptr, 0},
	{"CameraLook", "53 56 8B F1 8B 46 74 F3 0F 7E 46 6C 8B 4E 24 8D 5E 6C 66 0F D6 46 78 89 86 80 00 00 00 8B 11 8B 82 F4 04 00 00 57 FF D0",
	 -6, 1, 0, nullptr, 0},
	{"JoyAxis",
	 "56 57 8B 7D 0C 83 EC 08 F3 0F 11 44 24 04 F3 0F 10 45 10 8B F1 8B 4D 08 F3 0F 11 04 24 57 E8 ? ? ? ? 8B 06 8B 90 A8 00 00 00",
	 -8, 1, 0, nullptr, 0},
	{"CameraTick",
	 "68 ? ? ? ? 64 A1 00 00 00 00 50 83 EC 08 53 56 57 A1 ? ? ? ? 33 C5 50 8D 45 F4 64 A3 00 00 00 00 8B F1 83 BE 20 06 00 00 00 0F 84 ? ? 00 00 8B 9E 1C 06 00 00 89 5D F0 85 DB 0F 84",
	 -5, 1, 0, nullptr, 0},
	{"AimTrace",
	 "83 E4 F0 83 C4 04 55 8B 6B 04 89 6C 24 04 8B EC 6A FF 68 ? ? ? ? 64 A1 00 00 00 00 50 53 81 EC ? ? 00 00 A1 ? ? ? ? 33 C5 89 45 EC 56 57 50 8D 45 F4 64 A3 00 00 00 00 8B F1 8B 46 1C 8D 90 B4 06 00 00 8D 88 6C 06 00 00 8D B8 24 06 00 00",
	 -6, 1, 0, nullptr, 0},
	{"WorldToViewport", "8B 88 1C 06 00 00 85 C9 74 ? 8B 80 E8 07 00 00 85 C0 74 ? 8B 55 0C 56 8B 75 08 52 50 56 E8", -5, 1, 0,
	 nullptr, 0},
	{"ReticlePlace",
	 "83 BE 1C 06 00 00 00 74 ? E8 ? ? ? ? F6 80 EC 00 00 00 10 74 ? 8B 86 1C 06 00 00 8B 48 20 8B 89 54 03 00 00 66 0F 6E 81 A0 04 00 00",
	 -6, 1, 0, nullptr, 0},
	{"CoveredScenes", "88 9E 2C 05 00 00 8B 4D F4 64 89 0D 00 00 00 00 59 5F 5E 5B 8B E5 5D", 0, 1, 0, nullptr, 0},
	{"PadGate", "83 3C 85 ? ? ? ? 00 0F 84 ? ? 00 00 83 3D ? ? ? ? 00 0F 84 ? ? 00 00 8D 8D ? ? ? ? 51 8B D0 66 0F EF C0 52", 0, 1,
	 0, nullptr, 0},
	{"HideActorForViewport",
	 "55 8B EC 51 8B 45 08 8B 80 0C 03 00 00 89 45 FC 85 C0 74 28 8B 45 0C 85 C0 74 21 8D 4D 0B 51 8D 55 FC 52 05 38 05 00 00 50 68 ? ? ? ? 6A 00 C6 45 0B 01 E8",
	 0, 1, 0, nullptr, 0},
	{"ShowActorForViewport",
	 "55 8B EC 51 8B 45 08 8B 80 0C 03 00 00 89 45 FC 85 C0 74 28 8B 45 0C 85 C0 74 21 8D 4D 0B 51 8D 55 FC 52 05 38 05 00 00 50 68 ? ? ? ? 6A 00 C6 45 0B 00 E8",
	 0, 1, 0, nullptr, 0},
	{"AttachedRoot",
	 "83 E4 F0 83 C4 04 55 8B 6B 04 89 6C 24 04 8B EC 83 EC 7C A1 ? ? ? ? 33 C5 89 45 FC 8B 43 10 D9 00 8B 4B 0C D9 5D C0 56 D9 40 04 8B 73 08 D9 5D C4 8D 55 90 D9 40 08 D9 5D C8 D9 40 0C 8B 43 14",
	 -6, 1, 0, nullptr, 0},
	{"ClipSize", "8B 43 2C 56 8B B0 C8 00 00 00 51 E8 ? ? ? ? 83 C4 04 85 C0 74 ? 8B 4B 28 85 C9 74 ? 8B 81 68 07 00 00", -6, 1, 0,
	 nullptr, 0},
	{"RequestWeapon",
	 "55 8B EC 53 8B 5D 0C 56 8B 75 08 53 56 E8 ? ? ? ? 83 C4 08 84 C0 74 ? 8B 8E B8 04 00 00 85 C9 74 ? E8 ? ? ? ? 3B C3 74 ? 8B 8E 3C 09 00 00",
	 0, 1, 0, nullptr, 0},
	{"AnimWorldPose",
	 "83 E4 F0 83 C4 04 55 8B 6B 04 89 6C 24 04 8B EC 81 EC 58 04 00 00 A1 ? ? ? ? 33 C5 89 45 FC 56 57 8B F1 E8 ? ? ? ? F6 46 16 80 0F 85 ? ? ? ? 0F BE 46 14 0F BE 4E 15",
	 -6, 1, 0, nullptr, 0},
	{"RootVelocity",
	 "F3 0F 11 80 9C 01 00 00 F3 0F 11 88 A0 01 00 00 F3 0F 11 90 A4 01 00 00 8B 8E C8 0B 00 00 51 F3 0F 11 1C 24 8B 01 8B 90 C0 01 00 00 FF D2",
	 0x18, 1, 0, nullptr, 0},
	{"CoverSearch",
	 "8B 45 10 F3 0F 10 40 04 F3 0F 10 18 F3 0F 10 50 08 0F 5A C8 F2 0F 59 C9 0F 57 C0 0F 5A C3 83 EC 4C F2 0F 59 C0 F2 0F 58",
	 -3, 1, 0, nullptr, 0},
};

// The instructions the reconnaissance taps displace at these sites: whole
// instructions, nothing relative (disassembly of both executables).
//   RenderView:          push ebp; mov ebp, esp; sub esp, 8
inline constexpr UInt8 kRenderViewEntry[6] = {0x55, 0x8B, 0xEC, 0x83, 0xEC, 0x08};
//   PrepareViewIndexSet: mov ecx, [esi]; mov eax, [ecx+14h]
inline constexpr UInt8 kPrepareViewSite[5] = {0x8B, 0x0E, 0x8B, 0x41, 0x14};
//   ViewPoolReset:       xor eax, eax; mov [ecx+20D0h], eax   (the offset differs per executable)
constexpr UInt32 kViewPoolResetLength = 8;

// The entries BlacklistVR detours, and the game's own bytes of them.
//   RenderViewport: push ebp; mov ebp, esp; push -1          (as the scene constructors)
//   SubmitView:     push ebx; mov ebx, esp; sub esp, 8
inline constexpr UInt8 kSubmitViewEntry[6] = {0x53, 0x8B, 0xDC, 0x83, 0xEC, 0x08};
//   RenderFrame:    push ebp; mov ebp, esp; push esi; push edi
inline constexpr UInt8 kRenderFrameEntry[5] = {0x55, 0x8B, 0xEC, 0x56, 0x57};
//   RunCommands:    push ebp; mov ebp, esp; mov eax, [ebp+8]
inline constexpr UInt8 kRunCommandsEntry[6] = {0x55, 0x8B, 0xEC, 0x8B, 0x45, 0x08};
//   SetRes:         push ebp; mov ebp, esp; sub esp, 2Ch
inline constexpr UInt8 kSetResEntry[6] = {0x55, 0x8B, 0xEC, 0x83, 0xEC, 0x2C};
//   ValidateResolution: the scene constructors' entry (kSceneNodeEntry)
//   InitialRenderer, SaveOptions: the scene constructors' entry too
//   ApplyOptions:   push ebp; mov ebp, esp; sub esp, 10h (DirectX 11) / 8 (DirectX 9)
inline constexpr UInt8 kApplyOptionsEntry[6] = {0x55, 0x8B, 0xEC, 0x83, 0xEC, 0x10};
inline constexpr UInt8 kApplyOptionsEntryDx9[6] = {0x55, 0x8B, 0xEC, 0x83, 0xEC, 0x08};
//   Letterbox:      push ebp; mov ebp, esp; sub esp, 8
inline constexpr UInt8 kLetterboxEntry[6] = {0x55, 0x8B, 0xEC, 0x83, 0xEC, 0x08};
//   CameraRotation: push ebp; mov ebp, esp; mov ecx, [ecx+61Ch]
inline constexpr UInt8 kCameraRotationEntry[9] = {0x55, 0x8B, 0xEC, 0x8B, 0x89, 0x1C, 0x06, 0x00, 0x00};
//   CameraTick:     the scene constructors' entry (kSceneNodeEntry)
//   JoyAxis:        push ebp; mov ebp, esp; movss xmm0, [ebp+14h]
inline constexpr UInt8 kJoyAxisEntry[8] = {0x55, 0x8B, 0xEC, 0xF3, 0x0F, 0x10, 0x45, 0x14};
//   CameraLook:     push ebp; mov ebp, esp; sub esp, 10h
inline constexpr UInt8 kCameraLookEntry[6] = {0x55, 0x8B, 0xEC, 0x83, 0xEC, 0x10};
//   MoveDirection:  push ebp; mov ebp, esp; sub esp, 44h
inline constexpr UInt8 kMoveDirectionEntry[6] = {0x55, 0x8B, 0xEC, 0x83, 0xEC, 0x44};
//   AimTrace:       push ebx; mov ebx, esp; sub esp, 8 (as SubmitView)
inline constexpr UInt8 kAimTraceEntry[6] = {0x53, 0x8B, 0xDC, 0x83, 0xEC, 0x08};
//   WorldToViewport: push ebp; mov ebp, esp; mov eax, ecx
inline constexpr UInt8 kWorldToViewportEntry[5] = {0x55, 0x8B, 0xEC, 0x8B, 0xC1};
//   ReticlePlace:   push ebp; mov ebp, esp; push esi; mov esi, ecx
inline constexpr UInt8 kReticlePlaceEntry[6] = {0x55, 0x8B, 0xEC, 0x56, 0x8B, 0xF1};
//   CoveredScenes:  mov [esi+52Ch], bl
inline constexpr UInt8 kCoveredScenesSite[6] = {0x88, 0x9E, 0x2C, 0x05, 0x00, 0x00};
//   AttachedRoot:   push ebx; mov ebx, esp; sub esp, 8 (as SubmitView)
inline constexpr UInt8 kAttachedRootEntry[6] = {0x53, 0x8B, 0xDC, 0x83, 0xEC, 0x08};
//   RootVelocity:   mov ecx, [esi+0BC8h]
inline constexpr UInt8 kRootVelocitySite[6] = {0x8B, 0x8E, 0xC8, 0x0B, 0x00, 0x00};
//   AnimWorldPose:  push ebx; mov ebx, esp; sub esp, 8 (as SubmitView)
inline constexpr UInt8 kAnimWorldPoseEntry[6] = {0x53, 0x8B, 0xDC, 0x83, 0xEC, 0x08};
//   InputUpdateKeys: cmp dword ptr [esi+84Ch], 0
inline constexpr UInt8 kInputUpdateKeysSite[7] = {0x83, 0xBE, 0x4C, 0x08, 0x00, 0x00, 0x00};
//   ThreadingRead:  cmp dword ptr [ebp-4], 0; setne cl
inline constexpr UInt8 kThreadingReadSite[7] = {0x83, 0x7D, 0xFC, 0x00, 0x0F, 0x95, 0xC1};
//   HudViewport:    push eax; mov eax, [ebp-0ACh]   (DirectX 11)
//                   push edx; mov edx, [ebp-0B4h]   (DirectX 9)
inline constexpr UInt8 kHudViewportSite[7] = {0x50, 0x8B, 0x85, 0x54, 0xFF, 0xFF, 0xFF};
inline constexpr UInt8 kHudViewportSiteDx9[7] = {0x52, 0x8B, 0x95, 0x4C, 0xFF, 0xFF, 0xFF};
// The instruction before the site, movss [esp], xmm0: five bytes, where the
// Fusion Mod's and the Fusion Fix's hook stands when they are there.
constexpr UInt32 kHudViewportBefore = 5;
// Where the viewport's x lies under ebp at that site.
constexpr UInt32 kHudViewportXBelowEbp = 0xAC;
constexpr UInt32 kHudViewportXBelowEbpDx9 = 0xB4;

#undef BLVR_SCENE_NODE_PATTERN

struct SiteTable {
	UInt32 address[kSiteCount] = {};
	UInt32 Get(Site site) const { return address[static_cast<UInt32>(site)]; }
	bool Has(Site site) const { return Get(site) != 0; }
};

}  // namespace blvr::game
