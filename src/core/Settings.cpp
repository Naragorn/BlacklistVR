#include "core/Settings.h"

#include <cstdlib>
#include <cstring>

#define WIN32_LEAN_AND_MEAN
#include <windows.h>

#include "core/Log.h"
#include "platform/Paths.h"

namespace blvr {
namespace {

bool ReadBool(const char* path, const char* section, const char* key, bool fallback) {
	const bool value = GetPrivateProfileIntA(section, key, fallback ? 1 : 0, path) != 0;
	if (value != fallback) {
		BLVR_LOG("Settings: [%s] %s=%d", section, key, value ? 1 : 0);
	}
	return value;
}

UInt32 ReadNumber(const char* path, const char* section, const char* key, UInt32 fallback) {
	const UInt32 value = GetPrivateProfileIntA(section, key, static_cast<int>(fallback), path);
	if (value != fallback) {
		BLVR_LOG("Settings: [%s] %s=%u", section, key, value);
	}
	return value;
}

// A whole number that may be negative.
SInt32 ReadSigned(const char* path, const char* section, const char* key, SInt32 fallback) {
	const SInt32 value = static_cast<SInt32>(GetPrivateProfileIntA(section, key, fallback, path));
	if (value != fallback) {
		BLVR_LOG("Settings: [%s] %s=%d", section, key, value);
	}
	return value;
}

void ReadText(const char* path, const char* section, const char* key, char* out, UInt32 capacity) {
	char value[128];
	GetPrivateProfileStringA(section, key, out, value, sizeof(value), path);
	if (std::strcmp(value, out) != 0) {
		BLVR_LOG("Settings: [%s] %s=%s", section, key, value);
		strncpy_s(out, capacity, value, _TRUNCATE);
	}
}

// Any number with a fraction; a value that is not a number keeps the default.
float ReadFloat(const char* path, const char* section, const char* key, float fallback) {
	char value[64];
	GetPrivateProfileStringA(section, key, "", value, sizeof(value), path);
	char* end = nullptr;
	const double read = std::strtod(value, &end);
	if (value[0] == '\0' || end == value) {
		return fallback;
	}
	if (static_cast<float>(read) != fallback) {
		BLVR_LOG("Settings: [%s] %s=%.3f", section, key, read);
	}
	return static_cast<float>(read);
}

// A number with a fraction; a value that is not a positive number keeps the
// default.
float ReadPositive(const char* path, const char* section, const char* key, float fallback) {
	char value[64];
	GetPrivateProfileStringA(section, key, "", value, sizeof(value), path);
	if (value[0] == '\0') {
		return fallback;
	}
	char* end = nullptr;
	const double read = std::strtod(value, &end);
	if (end == value || !(read > 0.0)) {
		BLVR_LOG("Settings: [%s] %s=%s is not a positive number - %.3f kept", section, key, value, fallback);
		return fallback;
	}
	if (static_cast<float>(read) != fallback) {
		BLVR_LOG("Settings: [%s] %s=%.3f", section, key, read);
	}
	return static_cast<float>(read);
}

}  // namespace

void LoadSettings(Settings& out) {
	char path[MAX_PATH];
	if (!platform::PluginFilePath("BlacklistVR.ini", path, sizeof(path))) {
		BLVR_LOG("Settings: no path for BlacklistVR.ini - defaults");
		return;
	}
	const bool exists = GetFileAttributesA(path) != INVALID_FILE_ATTRIBUTES;
	BLVR_LOG("Settings: %s%s", path, exists ? "" : " (not there - defaults)");

	out.vrEnabled = ReadBool(path, "VR", "Enabled", out.vrEnabled);
	ReadText(path, "VR", "StereoMode", out.stereoMode, sizeof(out.stereoMode));
	ReadText(path, "VR", "Runtime", out.runtime, sizeof(out.runtime));
	out.headAim = ReadBool(path, "VR", "HeadAim", out.headAim);
	out.cameraUpDown = ReadBool(path, "VR", "CameraUpDown", out.cameraUpDown);
	ReadText(path, "VR", "RecenterKey", out.recenterKey, sizeof(out.recenterKey));
	ReadText(path, "VR", "RecenterPad", out.recenterPad, sizeof(out.recenterPad));
	out.eyeSizedFrame = ReadBool(path, "VR", "EyeSizedFrame", out.eyeSizedFrame);
	out.renderScale = ReadPositive(path, "VR", "RenderScale", out.renderScale);
	out.antialiasing = ReadSigned(path, "VR", "Antialiasing", out.antialiasing);
	out.ambientOcclusion = ReadSigned(path, "VR", "AmbientOcclusion", out.ambientOcclusion);
	out.worldUnitsPerMetre = ReadPositive(path, "VR", "WorldUnitsPerMetre", out.worldUnitsPerMetre);
	out.cameraDistance = ReadPositive(path, "VR", "CameraDistance", out.cameraDistance);
	out.cameraHeight = ReadFloat(path, "VR", "CameraHeight", out.cameraHeight);
	out.firstPerson = ReadBool(path, "VR", "FirstPerson", out.firstPerson);
	out.firstPersonFigure = ReadBool(path, "VR", "FirstPersonFigure", out.firstPersonFigure);
	out.figureBody = ReadBool(path, "VR", "FigureBody", out.figureBody);
	out.figureTorso = ReadBool(path, "VR", "FigureTorso", out.figureTorso);
	out.takedownOwnBody = ReadBool(path, "VR", "TakedownOwnBody", out.takedownOwnBody);
	out.gogglesGesture = ReadBool(path, "VR", "GogglesGesture", out.gogglesGesture);
	out.duckLowersView = ReadBool(path, "VR", "DuckLowersView", out.duckLowersView);
	out.directWalk = ReadBool(path, "VR", "DirectWalk", out.directWalk);
	out.hudPieces = ReadBool(path, "VR", "HudPieces", out.hudPieces);
	out.leanCover = ReadBool(path, "VR", "LeanCover", out.leanCover);
	out.punchKnockOut = ReadBool(path, "VR", "PunchKnockOut", out.punchKnockOut);
	out.directWalkSpeed = ReadFloat(path, "VR", "DirectWalkSpeed", out.directWalkSpeed);
	out.handWeapon = ReadBool(path, "VR", "HandWeapon", out.handWeapon);
	ReadText(path, "VR", "FirstPersonKey", out.firstPersonKey, sizeof(out.firstPersonKey));
	out.firstPersonHeight = ReadFloat(path, "VR", "FirstPersonHeight", out.firstPersonHeight);
	out.firstPersonAhead = ReadFloat(path, "VR", "FirstPersonAhead", out.firstPersonAhead);
	out.hud = ReadBool(path, "VR", "Hud", out.hud);
	out.hudDistance = ReadPositive(path, "VR", "HudDistance", out.hudDistance);
	out.hudWidth = ReadPositive(path, "VR", "HudWidth", out.hudWidth);
	out.hudLower = ReadFloat(path, "VR", "HudLower", out.hudLower);
	out.hudInRoom = ReadBool(path, "VR", "HudInRoom", out.hudInRoom);
	out.hudMarkDepth = ReadBool(path, "VR", "HudMarkDepth", out.hudMarkDepth);
	out.menuScreen = ReadNumber(path, "VR", "MenuScreen", out.menuScreen);

	ReadText(path, "Debug", "OpenVRLibrary", out.openVRLibrary, sizeof(out.openVRLibrary));
	out.eyeCamera = ReadBool(path, "Debug", "EyeCamera", out.eyeCamera);
	out.eyeProjection = ReadBool(path, "Debug", "EyeProjection", out.eyeProjection);
	out.viewsBehind = ReadSigned(path, "Debug", "ViewsBehind", out.viewsBehind);
	out.cheapFlush = ReadBool(path, "Debug", "CheapFlush", out.cheapFlush);
	out.eyeMark = ReadSigned(path, "Debug", "EyeMark", out.eyeMark);
	out.flipAdvance = ReadBool(path, "Debug", "FlipAdvance", out.flipAdvance);
	out.optionsDump = ReadBool(path, "Debug", "OptionsDump", out.optionsDump);
	out.eyeDumpWhole = ReadBool(path, "Debug", "EyeDumpWhole", out.eyeDumpWhole);
	out.stereoLayerWidth = ReadPositive(path, "Debug", "StereoLayerWidth", out.stereoLayerWidth);
	out.frameMode = ReadNumber(path, "Debug", "FrameMode", out.frameMode);
	out.frameTimes = ReadBool(path, "Debug", "FrameTimes", out.frameTimes);
	out.eyeDumpCount = ReadNumber(path, "Debug", "EyeDumpCount", out.eyeDumpCount);
	out.eyeDumpAtSecond = ReadNumber(path, "Debug", "EyeDumpAtSecond", out.eyeDumpAtSecond);
	out.eyeDumpEverySeconds = ReadNumber(path, "Debug", "EyeDumpEverySeconds", out.eyeDumpEverySeconds);
	out.aimLog = ReadBool(path, "Debug", "AimLog", out.aimLog);
	out.nearLog = ReadBool(path, "Debug", "NearLog", out.nearLog);
	out.keyLog = ReadNumber(path, "Debug", "KeyLog", out.keyLog);
	out.weaponLog = ReadBool(path, "Debug", "WeaponLog", out.weaponLog);
	out.weaponLift = ReadFloat(path, "Debug", "WeaponLift", out.weaponLift);
	ReadText(path, "Debug", "BoneProbe", out.boneProbe, sizeof(out.boneProbe));
	out.boneProbeScale = ReadFloat(path, "Debug", "BoneProbeScale", out.boneProbeScale);
	out.boneProbeFrom = ReadFloat(path, "Debug", "BoneProbeFrom", out.boneProbeFrom);
	out.boneProbeUntil = ReadFloat(path, "Debug", "BoneProbeUntil", out.boneProbeUntil);
	out.weaponAhead = ReadFloat(path, "Debug", "WeaponAhead", out.weaponAhead);
	out.weaponRight = ReadFloat(path, "Debug", "WeaponRight", out.weaponRight);
	out.weaponUp = ReadFloat(path, "Debug", "WeaponUp", out.weaponUp);
	out.cardTimes = ReadBool(path, "Debug", "CardTimes", out.cardTimes);
	ReadText(path, "Debug", "EyeDumpOnKey", out.eyeDumpOnKey, sizeof(out.eyeDumpOnKey));
	ReadText(path, "Debug", "TrialKeys", out.trialKeys, sizeof(out.trialKeys));
	ReadText(path, "Debug", "HoldKey", out.holdKey, sizeof(out.holdKey));
	out.holdKeyAtSecond = ReadNumber(path, "Debug", "HoldKeyAtSecond", out.holdKeyAtSecond);
	out.holdKeySeconds = ReadNumber(path, "Debug", "HoldKeySeconds", out.holdKeySeconds);
	ReadText(path, "Debug", "TapKeys", out.tapKeys, sizeof(out.tapKeys));
	out.gazeWalks = ReadBool(path, "Debug", "GazeWalks", out.gazeWalks);
	out.gazeSkipsActor = ReadBool(path, "Debug", "GazeSkipsActor", out.gazeSkipsActor);
	out.gazeSkipsAim = ReadBool(path, "Debug", "GazeSkipsAim", out.gazeSkipsAim);
	out.gazeSkipsTrace = ReadBool(path, "Debug", "GazeSkipsTrace", out.gazeSkipsTrace);
	out.gazeSkipsReticle = ReadBool(path, "Debug", "GazeSkipsReticle", out.gazeSkipsReticle);
	out.marksByCamera = ReadBool(path, "Debug", "MarksByCamera", out.marksByCamera);
	out.cameraProbeAtSecond = ReadNumber(path, "Debug", "CameraProbeAtSecond", out.cameraProbeAtSecond);
	out.watchAtSecond = ReadNumber(path, "Debug", "WatchAtSecond", out.watchAtSecond);
	ReadText(path, "Debug", "Watch", out.watch, sizeof(out.watch));
	out.watchTicks = ReadNumber(path, "Debug", "WatchTicks", out.watchTicks);
	out.watchUntilSecond = ReadNumber(path, "Debug", "WatchUntilSecond", out.watchUntilSecond);
	ReadText(path, "Debug", "WatchFind", out.watchFind, sizeof(out.watchFind));
	ReadText(path, "Debug", "WatchFindThen", out.watchFindThen, sizeof(out.watchFindThen));
	out.watchFindThenSecond = ReadNumber(path, "Debug", "WatchFindThenSecond", out.watchFindThenSecond);
	out.objectDumpAtSecond = ReadNumber(path, "Debug", "ObjectDumpAtSecond", out.objectDumpAtSecond);
	out.objectDumpCount = ReadNumber(path, "Debug", "ObjectDumpCount", out.objectDumpCount);
	out.objectDumpEverySeconds = ReadNumber(path, "Debug", "ObjectDumpEverySeconds", out.objectDumpEverySeconds);
	out.standInPad = ReadBool(path, "Debug", "StandInPad", out.standInPad);
	out.cameraSweep = ReadBool(path, "Debug", "CameraSweep", out.cameraSweep);
	out.lookInjectX = ReadFloat(path, "Debug", "LookInjectX", out.lookInjectX);
	out.lookInjectY = ReadFloat(path, "Debug", "LookInjectY", out.lookInjectY);
	out.stickInjectY = ReadFloat(path, "Debug", "StickInjectY", out.stickInjectY);
	out.sceneProbe = ReadBool(path, "Debug", "SceneProbe", out.sceneProbe);
	out.tapeFrames = ReadNumber(path, "Debug", "TapeFrames", out.tapeFrames);
	out.tapeAtSecond = ReadNumber(path, "Debug", "TapeAtSecond", out.tapeAtSecond);
}

}  // namespace blvr
