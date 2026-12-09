#pragma once

#include "core/Types.h"

namespace blvr {

// BlacklistVR.ini beside BlacklistVR.asi. Every key has a default; a missing
// file is a file of defaults.
struct Settings {
	// [VR]
	// 0: the plugin changes nothing and the game runs flat.
	bool vrEnabled = true;
	// "Stereo": both eyes rendered every tick. "AER": one eye a tick, the
	// eyes taking turns (vr/StereoPlan.h).
	char stereoMode[16] = "Stereo";
	// "OpenVR": SteamVR shows the pictures. "Chasm": the Chasms VR Framework's
	// runtime does (vr/RuntimeChasm.h) - unfinished.
	char runtime[16] = "OpenVR";
	// 1: the aim is where the head looks; the camera stays the mouse's or the
	// stick's, which turn it round the player and cannot look up or down
	// (vr/GazeAim.h). 0: the head only looks around, the aim is the camera's.
	bool headAim = true;
	// With head-gaze aiming: 1 - looking up and down with mouse or stick
	// carries the camera up and down round the player (the picture stays
	// level: its horizon is the room's). 0 - it does nothing, the camera
	// keeps its height.
	bool cameraUpDown = true;
	// The key that takes where the head looks now as "straight ahead" (a
	// letter, F1 to F24, a name like Home, a code like 0x78; None: no key).
	char recenterKey[16] = "F9";
	// The same for a gamepad: two buttons pressed together (core/KeyNames.h
	// has the names). Empty: none.
	char recenterPad[32] = "PadL3+PadR3";
	// 1: the game renders at the headset's eye size (times RenderScale) in a
	// window, whatever its own video settings say. 0: the game's own frame,
	// squeezed into the eye.
	bool eyeSizedFrame = true;
	// Each side of the eye's picture, as a factor of the size the headset
	// recommends: 1 is that size, 0.7 about half the pixels.
	float renderScale = 1.0f;
	// The game's own antialiasing and ambient occlusion while VR runs, in the
	// game's numbers (videoSettings.ini: AntialiasingStrategy,
	// AmbientOcclusionStyle); -1 leaves one as the player has set it. They
	// cost by the pixel (vr/FrameOptions.h has the measurements): antialiasing
	// 1 is the cheap one, 0 none; ambient occlusion 0 is off.
	SInt32 antialiasing = 1;
	SInt32 ambientOcclusion = 0;
	// World units to the metre. 100 is DERIVED, not measured: the game's near
	// plane is 2 units and its far plane 100000 (0x02998550, 0x029A2250),
	// which reads as centimetres.
	float worldUnitsPerMetre = 100.0f;
	// Where the picture is taken from against the game's camera, which follows
	// the figure from some metres behind (vr/ViewBase.h): CameraDistance is
	// the share of that distance the view keeps (1: the game's own; 0.5:
	// halfway to the figure), CameraHeight metres up or down.
	float cameraDistance = 1.0f;
	float cameraHeight = 0.0f;
	// The view from the figure's head while the game's camera follows the
	// figure (vr/ViewBase.h, HeadView): switched to in the menu or by
	// FirstPersonKey (which writes FirstPerson). FirstPersonHeight: metres
	// from the figure's place up to its eyes. FirstPersonAhead: metres ahead
	// of that along the camera's heading (negative: behind the head).
	// The key is not F10: that is Windows' key for a window's menu, and a
	// window takes the keyboard for it until the next key.
	bool firstPerson = false;
	// In first person: 0 - the figure is not drawn in the eyes' pictures
	// (vr/FigureHide.h); 1 - it is, and its head is in the way.
	bool firstPersonFigure = false;
	// In first person on the Chasm runtime, a trial: 1 - the figure is drawn
	// posed by the runtime's body (vr/FigureBonesGame.h): without its head,
	// its arms to the player's hands; the runtime draws no body of its own.
	bool figureBody = false;
	// With FigureBody: 1 - the torso is moved and turned to the player's
	// (vr/FigureArms.h, TorsoShift, TorsoTurn); 0 - the game's torso, the
	// arms alone posed. To tell the two apart in the headset.
	bool figureTorso = true;
	// With FigureBody, a trial: 1 - in a takedown the player's torso and arms
	// stay the player's, only the guard plays the game's animation; 0 - Sam's
	// body plays it too (vr/FigureArms.h, PlayerPoses).
	bool takedownOwnBody = false;
	// In first person on the Chasm runtime, a trial: 1 - the stick walks the
	// figure at once, at the stick's share of DirectWalkSpeed (metres a
	// second), while it walks (vr/DirectWalk.h); its animation's start, stop
	// and turn clips no longer hold it back.
	bool directWalk = false;
	float directWalkSpeed = 2.5f;
	// In first person on the Chasm runtime, a trial: 1 - the interface in
	// pieces, the ammunition at the gun, gadget and radar at the off hand's
	// wrist (vr/HudPieces.h).
	bool hudPieces = false;
	// In first person on the Chasm runtime, a trial: 1 - leaning on a wall
	// takes cover, leaning away leaves it (vr/LeanCover.h).
	bool leanCover = false;
	// In first person on the Chasm runtime, a trial: 1 - a strike at a guard
	// knocks it out without the game's takedown (vr/Punch.h).
	bool punchKnockOut = false;
	// In first person on the Chasm runtime, a trial: 1 - the off hand held
	// before the eyes and pulled down switches the goggles
	// (vr/GogglesGesture.h).
	bool gogglesGesture = false;
	// On the Chasm runtime: 1 - a duck that crouches Sam takes the view down
	// to his crouched eyes; 0 - the view keeps the real head's height, the
	// framework's way (vr/FigureCrouch.h, ViewHold).
	bool duckLowersView = true;
	// On the Chasm runtime, whose hands hold a gun the runtime does not draw:
	// 1 draws the weapon Sam has in his hand where that gun is, in the hand
	// or in its holster, in first person (vr/HandWeapon.h). 0: it is hidden
	// with him. Nothing with OpenVR.
	bool handWeapon = true;
	char firstPersonKey[16] = "F8";
	float firstPersonHeight = 0.5f;
	float firstPersonAhead = 0.15f;
	// 1: the game's interface - the HUD, the menus - is drawn on a plane in
	// the room, straight ahead of the head (vr/HudPlacement.h). 0: where the
	// game draws it, over the whole frame.
	bool hud = true;
	// The plane: how far away (metres), how wide the interface's stage is
	// (degrees), how far its middle lies below straight ahead (degrees).
	float hudDistance = 2.0f;
	float hudWidth = 70.0f;
	float hudLower = 0.0f;
	// 1: the HUD stands in the room, ahead of the recenter reference - a
	// layer the runtime draws itself, which stays where it is whatever the
	// head does (vr/HudLayer.h). The reticle and the game's marks are drawn
	// on it where the head sees them. 0: the HUD's plane goes with the head.
	bool hudInRoom = true;
	// With the HUD in the room: 1 - a mark on a person or an objective is
	// shown at that point's own depth, each eye its own place for it
	// (render/LayerStereo.h), so that it is not seen twice with the eyes on
	// the point. 0 - marks lie flat on the HUD, at its depth. Off by default:
	// in the headset the HUD and the marks read much worse with it
	// (docs/status.md, the session of 2026-11-29).
	bool hudMarkDepth = false;
	// What covers the game - a menu, a dialog, a loading screen:
	// 1: is shown on a screen in the room, as on a cinema's - it stands
	//    still whatever the head does, and the world's picture is taken away
	//    for as long (vr/FlatScreen.h);
	// 2: stays a part of the eyes' pictures, on a plane that keeps its place
	//    while the head turns a little (vr/HudPlacement.h) - the world shows
	//    around it; the plane tilts with the head;
	// 0: goes with the head as the HUD does.
	UInt32 menuScreen = 1;

	// [Debug]
	// A file beside BlacklistVR.asi loaded in place of openvr_api.dll: the
	// harness's stand-in runtime (tools/mock-openvr).
	char openVRLibrary[64] = "";
	// For finding out what a wrong picture comes from. EyeCamera=0: the eyes
	// keep the game's own camera (no head, no eye offset). EyeProjection=0:
	// they keep the game's own projection (no eye frustum).
	bool eyeCamera = true;
	bool eyeProjection = true;
	// 0 or 1: whether a render presents the view it submits (0) or the view of
	// the render before (1), whatever the game's antialiasing says
	// (vr/StereoPlan.h). -1: as the antialiasing says. For measuring it.
	SInt32 viewsBehind = -1;
	// 0: the flush (vr/StereoPlan.h) is a full view of the world like an eye's
	// - for telling what its near-nothing view changes.
	bool cheapFlush = true;
	// 0 or 1: that eye's camera (0 the left, 1 the right) is lifted half a
	// metre, so that the dumps show which picture holds which eye's view.
	// -1: neither.
	SInt32 eyeMark = -1;
	// 0: the hand flip before an eye's render swaps the queues' sides only and
	// leaves out the main loop's two other calls (the frame counter, the mark).
	bool flipAdvance = true;
	// The window mode the headset's frame is set in: 0 a window (the
	// default), 2 borderless (untested). For comparing the two.
	UInt32 frameMode = 0;
	// 1: every block of the game's video options on its way to be applied is
	// written to the log.
	bool optionsDump = false;
	// The width the runtime is told for the HUD's layer when its texture holds
	// a picture for each eye side by side, as a factor of the layer's own
	// width (vr/OpenVRTypes.h, kOverlayFlagSideBySideParallel). 1: a runtime
	// that draws each eye's half across the whole width it is told - Desktop+'s
	// reading of SteamVR on Windows. 2: one that sizes the sheet by the whole
	// texture and draws each eye's half across half of it - a report from
	// SteamOS; with 2 the player found the HUD much harder to read
	// (2026-11-29), as a layer twice its size would be. For a layer that comes
	// out twice too large or small in a headset.
	float stereoLayerWidth = 1.0f;
	// 1: each eye dump comes with the whole rendered frame as a second file.
	bool eyeDumpWhole = false;
	// Every five seconds a log line with how long the tick's steps took: the
	// wait for the poses, each eye's render, the submit - mean and worst.
	bool frameTimes = false;
	// Writes both eye textures as bitmaps into BlacklistVR-dumps beside the
	// plugin: EyeDumpCount times, the first EyeDumpAtSecond seconds after the
	// start, then every EyeDumpEverySeconds.
	UInt32 eyeDumpCount = 0;
	UInt32 eyeDumpAtSecond = 90;
	UInt32 eyeDumpEverySeconds = 5;
	// With head-gaze aiming: once a second a log line with what the game's
	// camera held, where the head looks and what was written.
	bool aimLog = false;
	// With FigureBody: twice a second a log line with what of the figure
	// came nearest the view (vr/FigureNear.h).
	bool nearLog = false;
	// 1: with head-gaze aiming the game is told the gaze also where it asks
	// which way the player walks - the keys then move the player where the
	// head looks. For measuring; the player walks by the camera.
	bool gazeWalks = false;
	// 1: with head-gaze aiming the rotations of the camera's actor and of the
	// player's controller are left the camera's. For measuring what that part
	// does.
	bool gazeSkipsActor = false;
	// 1: the camera's aim rotation is left the camera's - a shot then goes
	// where the camera looks. For measuring what that part does.
	bool gazeSkipsAim = false;
	// 1: the camera's aim trace of a tick is left to the camera's own aim -
	// what stands before the camera is then what a shot strikes. For
	// measuring what that part does.
	bool gazeSkipsTrace = false;
	// 1: the reticle stays where the game draws it. For measuring what
	// moving it to the stage's middle does.
	bool gazeSkipsReticle = false;
	// 1: what the interface draws on a point of the world stays where the
	// game's camera sees the point. For measuring what placing it by the
	// head does.
	bool marksByCamera = false;
	// How many of the game's key events (its viewport's CauseInputEvent, the
	// axes left out) are written to the log: which keys reach the game, and
	// as what. 0: none.
	UInt32 keyLog = 0;
	// A reconnaissance for the game's weapon at the player's hand
	// (vr/HandWeaponGame.h). WeaponLog: once a second what the game holds
	// about the weapon in the figure's hand and how often its place was
	// worked out. WeaponLift: that weapon is drawn in first person, this many
	// of the engine's units above where the game puts it. 0: not.
	bool weaponLog = false;
	float weaponLift = 0.0f;
	// A probe of the figure's bones (vr/FigureBonesGame.h): the bone of this
	// name and every bone under it get this scale in the world, from second
	// BoneProbeFrom of the log's clock and before BoneProbeUntil (0: on and
	// on). The figure's skeleton is written to the log once. "": none.
	char boneProbe[32] = "";
	float boneProbeScale = 0.0f;
	float boneProbeFrom = 0.0f;
	float boneProbeUntil = 0.0f;
	// For [VR] HandWeapon: where the weapon model's root stands from the
	// runtime's gun's own origin, metres along the gun's axes. The defaults
	// are the grip of the gun the link registers (chasm/src/gun.rs): the game
	// hangs the weapon's root into the figure's hand, so it is taken to be
	// at the grip. DERIVED; in the pictures of run win-chasm-weapon-hand the
	// grip lies in the runtime's fist.
	float weaponAhead = -0.0275f;
	float weaponRight = 0.0f;
	float weaponUp = -0.04f;
	// With FrameTimes: the graphics card's time for a tick's renders too
	// (render/GpuSpan.h). A switch of its own: it hands the command buffer to
	// the card twice a tick, which the game otherwise does not.
	bool cardTimes = false;
	// A key (as RecenterKey; "0x01" is the left mouse button) after whose
	// press four eye dumps are made within a third of a second: what a shot
	// looks like. Empty: none.
	char eyeDumpOnKey[16] = "";
	// Keys that turn a trial's switch over in a run, "F5:VR.FigureTorso,
	// F6:VR.FigureBody" without the space: a live switch of the settings
	// table each (vr/TrialKeys.h). Empty: none.
	char trialKeys[128] = "";
	// A key held down for a test, from HoldKeyAtSecond for HoldKeySeconds
	// ("0x02" is the right mouse button): the harness can only tap a key.
	char holdKey[16] = "";
	UInt32 holdKeyAtSecond = 0;
	UInt32 holdKeySeconds = 0;
	// Keys tapped for a test, "60:0x1B,63:0x1B" - seconds since the start and
	// a key, each pressed and let go (core/KeyNames.h, KeyTaps). Empty: none.
	char tapKeys[96] = "";
	// The camera probe (probe/CameraProbe.h): 0 seconds is off.
	UInt32 cameraProbeAtSecond = 0;
	// The access watch (probe/AccessWatch.h): who writes and reads four bytes
	// of the player's camera. 0: off.
	UInt32 watchAtSecond = 0;
	char watch[96] = "camera+1534";
	UInt32 watchTicks = 3;
	// The second the watch ends at even with ticks left. 0: its ticks alone.
	UInt32 watchUntilSecond = 0;
	// The numbers the watch's "found" places are searched for, "12,23"
	// (probe/ValueSearch.h). Empty: none. And what they are to hold at a later
	// second for a place to stay ("9,23"; empty: every place found stays).
	char watchFind[96] = "";
	char watchFindThen[96] = "";
	UInt32 watchFindThenSecond = 0;
	// The object dump (probe/ObjectDump.h): the memory of the player's
	// controller, figure, camera actor and camera object at given times.
	// 0: off.
	UInt32 objectDumpAtSecond = 0;
	UInt32 objectDumpCount = 1;
	UInt32 objectDumpEverySeconds = 1;
	// 1: the game is told that pad 0 is there and is an XInput pad
	// (probe/PadGate.h) - for the harness's stand-in gamepad.
	bool standInPad = false;
	// After the probe: the sweep that finds where the game keeps the camera's
	// heading (probe/CameraProbe.cpp).
	bool cameraSweep = false;
	float lookInjectX = 20.0f;
	float lookInjectY = 20.0f;
	// The camera probe's stick: the right stick's up-and-down axis at this
	// value (-1 to 1) for a second after the mouse's two parts. 0: no stick.
	float stickInjectY = 0.0f;
	// Counts who builds camera scenes and logs it (probe/SceneProbe.h).
	bool sceneProbe = false;
	// With the probe: record this many frames in order (probe/FrameTape.h)
	// once the plugin has run for TapeAtSecond seconds. 0 frames: no tape.
	UInt32 tapeFrames = 0;
	UInt32 tapeAtSecond = 90;
};

// Reads the file once. Logs the path and every value that differs from its
// default.
void LoadSettings(Settings& out);

}  // namespace blvr
