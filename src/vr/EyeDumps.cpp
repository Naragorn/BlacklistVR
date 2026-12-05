#include "vr/EyeDumps.h"

#include <cstdio>

#define WIN32_LEAN_AND_MEAN
#include <windows.h>

#include "core/Log.h"
#include "platform/Paths.h"
#include "render/EyeTargets.h"
#include "vr/FlatScreen.h"

namespace blvr::vr {
namespace {

UInt32 g_dumps = 0;       // dumps made
UInt32 g_timedDumps = 0;  // of them by the clock
UInt32 g_burstLeft = 0;   // dumps still to make after the dump key
UInt32 g_burstWait = 0;   // ticks until the next of them

void DumpPictures(const Settings& settings, const DumpView& view) {
	char folder[MAX_PATH];
	if (!platform::PluginFilePath("BlacklistVR-dumps", folder, sizeof(folder))) {
		return;
	}
	CreateDirectoryA(folder, nullptr);
	char path[MAX_PATH + 40];
	UInt32 width = 0, height = 0;
	if (view.screen && render::ScreenTextureSize(width, height)) {
		// The eyes get black: what there is to see is the screen's picture,
		// the part of it the screen shows.
		const HudRect part = StageRect(width, height, view.stageAspect);
		_snprintf_s(path, sizeof(path), _TRUNCATE, "%s\\screen-%02u.bmp", folder, g_dumps);
		const bool written = render::DumpScreen(path, static_cast<UInt32>(part.x), static_cast<UInt32>(part.y),
		                                        static_cast<UInt32>(part.width), static_cast<UInt32>(part.height));
		BLVR_LOG("VR: screen dump %u %s (tick %u) - %dx%d at (%d, %d) of the %ux%u picture", g_dumps,
		         written ? "written" : "NOT written", view.tick, part.width, part.height, part.x, part.y, width, height);
		++g_dumps;
		return;
	}
	render::EyeTextureSize(width, height);
	for (int eye = 0; eye < 2; ++eye) {
		// What the eye sees: its rectangle of the picture.
		const PixelRect own = ToPixels(view.bounds[eye], width, height);
		_snprintf_s(path, sizeof(path), _TRUNCATE, "%s\\eye-%02u-%s.bmp", folder, g_dumps, eye == 0 ? "L" : "R");
		const bool written = view.hasPicture[eye] && render::DumpEye(eye, path, own.x, own.y, own.width, own.height);
		BLVR_LOG("VR: eye dump %u %s %s (tick %u) - %ux%u at (%u, %u) of the %ux%u picture", g_dumps,
		         eye == 0 ? "left" : "right", written ? "written" : "NOT written", view.tick, own.width, own.height, own.x,
		         own.y, width, height);
		if (written && settings.eyeDumpWhole) {
			_snprintf_s(path, sizeof(path), _TRUNCATE, "%s\\eye-%02u-whole-%s.bmp", folder, g_dumps, eye == 0 ? "L" : "R");
			render::DumpEye(eye, path, 0, 0, width, height);
		}
	}
	if (view.layer && render::LayerTextureSize(width, height)) {
		// The interface is not in the eyes' pictures: the runtime draws it,
		// from this picture - its colours, and how opaque it is where.
		_snprintf_s(path, sizeof(path), _TRUNCATE, "%s\\hud-%02u.bmp", folder, g_dumps);
		const bool colours = render::DumpLayer(path, false);
		_snprintf_s(path, sizeof(path), _TRUNCATE, "%s\\hud-%02u-alpha.bmp", folder, g_dumps);
		const bool alpha = render::DumpLayer(path, true);
		BLVR_LOG("VR: layer dump %u %s (tick %u) - the interface's %ux%u picture and its alpha", g_dumps,
		         colours && alpha ? "written" : "NOT written", view.tick, width, height);
	}
	++g_dumps;
}

}  // namespace

void MakeDueDumps(const Settings& settings, UInt32 elapsedMs, bool dumpKey, const DumpView& view) {
	constexpr UInt32 kBurstDumps = 4, kBurstFirst = 2, kBurstEvery = 8;
	if (dumpKey) {
		// A mark in the log where a player in the headset saw something,
		// numbered: "the third time it looked wrong" is found by its number.
		static UInt32 s_marks = 0;
		g_burstLeft = kBurstDumps;
		g_burstWait = kBurstFirst;
		BLVR_LOG("Mark %u: the dump key (tick %u) - %u dumps of the eyes' pictures follow", ++s_marks, view.tick, kBurstDumps);
	}
	if (g_burstLeft != 0 && --g_burstWait == 0) {
		--g_burstLeft;
		g_burstWait = kBurstEvery;
		DumpPictures(settings, view);
		return;
	}
	if (settings.eyeDumpCount == 0 || g_timedDumps >= settings.eyeDumpCount) {
		return;
	}
	const UInt32 due = (settings.eyeDumpAtSecond + g_timedDumps * settings.eyeDumpEverySeconds) * 1000;
	if (elapsedMs < due) {
		return;
	}
	++g_timedDumps;
	DumpPictures(settings, view);
}

}  // namespace blvr::vr
