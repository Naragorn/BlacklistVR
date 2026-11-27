#include "core/Settings.h"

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

}  // namespace

void LoadSettings(Settings& out) {
	char path[MAX_PATH];
	if (!platform::PluginFilePath("BlacklistVR.ini", path, sizeof(path))) {
		BLVR_LOG("Settings: no path for BlacklistVR.ini - defaults");
		return;
	}
	const bool exists = GetFileAttributesA(path) != INVALID_FILE_ATTRIBUTES;
	BLVR_LOG("Settings: %s%s", path, exists ? "" : " (not there - defaults)");
	out.sceneProbe = ReadBool(path, "Debug", "SceneProbe", out.sceneProbe);
	out.tapeFrames = ReadNumber(path, "Debug", "TapeFrames", out.tapeFrames);
	out.tapeAtSecond = ReadNumber(path, "Debug", "TapeAtSecond", out.tapeAtSecond);
}

}  // namespace blvr
