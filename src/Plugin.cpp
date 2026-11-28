// BlacklistVR: VR for Tom Clancy's Splinter Cell Blacklist.
//
// Loaded as an ASI plugin (Ultimate ASI Loader, the version.dll in the game's
// src/SYSTEM folder, loads every .asi in src/SYSTEM/scripts) before the game's
// own code runs.

#define WIN32_LEAN_AND_MEAN
#include <windows.h>

#include "core/Log.h"
#include "core/Settings.h"
#include "core/SettingsApi.h"
#include "game/GameImage.h"
#include "platform/GameStart.h"
#include "platform/Paths.h"
#include "probe/AccessWatch.h"
#include "probe/CameraProbe.h"
#include "probe/ObjectDump.h"
#include "probe/PadGate.h"
#include "probe/SceneProbe.h"
#include "render/DeviceHook.h"
#include "vr/Director.h"

namespace blvr {
namespace {

Settings g_settings;
game::GameImage g_image;
game::SiteTable g_sites;

void InstallHooks();

void Start() {
	log::Open("BlacklistVR.log");
	BLVR_LOG("BlacklistVR %s", BLVR_VERSION_STRING);

	if (!game::ReadGameImage(g_image)) {
		BLVR_LOG("Start: the game executable's code section was not found - nothing installed");
		return;
	}
	BLVR_LOG("Game: %s at %08X, code %08X + %X, %s", g_image.fileName, g_image.base, g_image.codeBase,
	         g_image.codeSize, g_image.directX11 ? "DirectX 11" : "DirectX 9");

	LoadSettings(g_settings);
	settings::Serve(g_settings);

	const UInt32 missing = game::ResolveSites(g_image, g_sites);
	if (missing != 0) {
		BLVR_LOG("Start: %u site(s) not found - another game version? Nothing installed", missing);
		return;
	}

	// An import of the game's, not its code: in place at once. Everything that
	// changes the game's code waits for the game's first step
	// (platform/GameStart.h).
	render::InstallDeviceHook();
	platform::AtGameStart(&InstallHooks);
}

void InstallHooks() {
	vr::InstallDirector(g_image, g_sites, g_settings);
	if (g_settings.cameraProbeAtSecond != 0) {
		probe::InstallCameraProbe(g_sites, g_settings);
	}
	if (g_settings.watchAtSecond != 0) {
		probe::InstallAccessWatch(g_sites, g_settings, &vr::PlayerFigure);
	}
	if (g_settings.objectDumpAtSecond != 0) {
		probe::InstallObjectDump(g_sites, g_settings, &vr::PlayerFigure);
	}
	if (g_settings.standInPad) {
		probe::InstallPadGate(g_sites);
	}
	if (g_settings.sceneProbe) {
		probe::InstallSceneProbe(g_image, g_sites, g_settings.tapeFrames, g_settings.tapeAtSecond);
	}
}

}  // namespace
}  // namespace blvr

BOOL APIENTRY DllMain(HMODULE module, DWORD reason, LPVOID) {
	if (reason == DLL_PROCESS_ATTACH) {
		DisableThreadLibraryCalls(module);
		blvr::platform::SetPluginModule(module);
		blvr::Start();
	}
	return TRUE;
}
