#include "vr/FrameHooks.h"

#include <cstdio>
#include <cstring>

#define WIN32_LEAN_AND_MEAN
#include <windows.h>

#include "core/Hook.h"
#include "core/Log.h"
#include "game/EngineLayout.h"
#include "vr/EyeFrame.h"
#include "vr/FrameOptions.h"
#include "vr/Runtime.h"

namespace blvr::vr {
namespace {

using game::Field;

using InitialRendererFn = UInt32(__cdecl*)(UInt8*, void*);
using ApplyOptionsFn = UInt32(__cdecl*)(UInt8*);
using SaveOptionsFn = UInt32(__cdecl*)(UInt8*, int);
// thiscall, the device in ecx; the replacements are fastcall with edx unused.
using SetResFn = int(__thiscall*)(void*, void*, int, int, int, int, int);
using ValidateFn = void(__thiscall*)(void*, void*, int*, int*, int*, int*, void*, void*, void*, void*);
using LetterboxFn = int(__thiscall*)(void*, int*, int*, int*, int*);

InitialRendererFn g_initialRenderer = nullptr;
ApplyOptionsFn g_applyOptions = nullptr;
SaveOptionsFn g_saveOptions = nullptr;
SetResFn g_setRes = nullptr;
ValidateFn g_validate = nullptr;
LetterboxFn g_letterbox = nullptr;
bool (*g_ensureRuntime)() = nullptr;
Settings g_settings;
FrameSession g_session;
// Inside a SetRes whose request is the headset's frame.
bool g_settingFrame = false;
// A borderless frame did not come out as asked: the session's frame is a
// window (vr/EyeFrame.h, AfterRequest).
bool g_windowOnly = false;

constexpr FrameChoiceLayout kLayout{game::kVideoOptionsMode, game::kVideoOptionsWidth, game::kVideoOptionsHeight};
constexpr QualityLayout kQuality{game::kVideoOptionsAntialiasing, game::kVideoOptionsAmbientOcclusion};
QualitySession g_quality;
SInt32 g_appliedAntialiasing = -1;

// Whether the game's frame is the headset's: VR runs and the player has not
// turned the frame off.
bool HeadsetFrameWanted() { return g_ensureRuntime != nullptr && g_ensureRuntime() && g_settings.eyeSizedFrame; }

// The window mode the headset's frame is set in: a window, the mode the runs
// so far were made in. [Debug] FrameMode=2 makes it borderless - UNTESTED,
// meant against the Fusion Mod's "fullscreen at startup" (docs/status.md).
SInt32 SessionMode() {
	return g_settings.frameMode == 2 && !g_windowOnly ? game::kModeBorderless : game::kModeWindowed;
}

FrameSize HeadsetFrame() {
	const HeadsetInfo& headset = Headset();
	return HeadsetFrameSize(headset.projection[0], headset.projection[1], headset.eyeWidth, g_settings.renderScale);
}

// A block of video options on its way to be applied: the headset's frame is
// put into it (vr/FrameOptions.h).
void TakeOver(UInt8* options, const char* where) {
	if (options == nullptr || !HeadsetFrameWanted()) {
		return;
	}
	if (g_settings.optionsDump) {
		// [Debug] OptionsDump: the whole block as it comes, sixteen dwords a
		// line - for finding a setting's place by comparing two runs.
		for (UInt32 offset = 0; offset < game::kVideoOptionsSize; offset += 0x40) {
			char line[16 * 9 + 1] = {};
			for (UInt32 i = 0; i < 16 && offset + 4 * i < game::kVideoOptionsSize; ++i) {
				_snprintf_s(line + 9 * i, 10, _TRUNCATE, "%08X ", *reinterpret_cast<const UInt32*>(options + offset + 4 * i));
			}
			BLVR_LOG("VR: video options (%s) +%03X: %s", where, offset, line);
		}
	}
	const FrameChoice asked = ReadChoice(options, kLayout);
	const bool first = !g_session.Known();
	const FrameChoice applied = g_session.OnApply(asked, HeadsetFrame(), SessionMode());
	if (first && g_session.Known()) {
		const FrameChoice& own = g_session.Players();
		BLVR_LOG("VR: the player's frame choice is mode %d (window %dx%d, fullscreen %dx%d, borderless %dx%d) - kept for "
		         "videoSettings.ini; the session's is the headset's",
		         own.mode, own.width[0], own.height[0], own.width[1], own.height[1], own.width[2], own.height[2]);
	}
	if (!SameChoice(asked, applied)) {
		const SInt32 mode = applied.mode >= 0 && applied.mode < 3 ? applied.mode : 0;
		BLVR_LOG("VR: video options asking for mode %d, %dx%d (%s) - applied as mode %d, %dx%d", asked.mode,
		         asked.mode >= 0 && asked.mode < 3 ? asked.width[asked.mode] : 0,
		         asked.mode >= 0 && asked.mode < 3 ? asked.height[asked.mode] : 0, where, applied.mode,
		         applied.width[mode], applied.height[mode]);
		WriteChoice(options, kLayout, applied);
	}
	// The game's antialiasing and ambient occlusion, held for the graphics
	// card's sake (vr/FrameOptions.h).
	const QualityChoice had = ReadQuality(options, kQuality);
	const QualityChoice held = g_quality.OnApply(had, QualityChoice{g_settings.antialiasing, g_settings.ambientOcclusion});
	if (!SameQuality(had, held)) {
		static QualityChoice s_said{-2, -2};
		if (!SameQuality(s_said, had)) {
			s_said = had;
			BLVR_LOG("VR: the game's antialiasing %d and ambient occlusion %d (%s) - applied as %d and %d for the session "
			         "([VR] Antialiasing, AmbientOcclusion); the player's own stay in videoSettings.ini",
			         had.antialiasing, had.ambientOcclusion, where, held.antialiasing, held.ambientOcclusion);
		}
		WriteQuality(options, kQuality, held);
	}
	g_appliedAntialiasing = held.antialiasing;
}

UInt32 __cdecl InitialRendererHook(UInt8* options, void* arguments) {
	TakeOver(options, "the renderer's start");
	return g_initialRenderer(options, arguments);
}

UInt32 __cdecl ApplyOptionsHook(UInt8* options) {
	TakeOver(options, "an options change");
	return g_applyOptions(options);
}

// The player's own frame choice goes to disk, never the session's.
UInt32 __cdecl SaveOptionsHook(UInt8* options, int flag) {
	if (options == nullptr || !g_session.Known()) {
		return g_saveOptions(options, flag);
	}
	UInt8 written[game::kVideoOptionsSize];
	std::memcpy(written, options, sizeof(written));
	const FrameChoice held = ReadChoice(written, kLayout);
	const FrameChoice own = g_session.OnSave(held);
	if (!SameChoice(held, own)) {
		BLVR_LOG("VR: video options saved with the player's own frame choice (mode %d), not the session's window of %dx%d",
		         own.mode, held.width[0], held.height[0]);
		WriteChoice(written, kLayout, own);
	}
	WriteQuality(written, kQuality, g_quality.OnSave(ReadQuality(written, kQuality)));
	return g_saveOptions(written, flag);
}

// A request that did not come through the options (the engine's own "as it
// is", -1) or that something else made: the headset's frame all the same.
int __fastcall SetResHook(void* device, void*, void* viewport, int width, int height, int mode, int refresh,
                          int adapter) {
	if (!HeadsetFrameWanted()) {
		return g_setRes(device, viewport, width, height, mode, refresh, adapter);
	}
	if (g_settingFrame) {
		// The window answering its new size from inside the call that gave it
		// one: the frame keeps the headset's size, whatever the window's is.
		BLVR_LOG("VR: the game asks for %dx%d while the headset's frame is being set - left as it is", width, height);
		return 1;
	}
	const ResolutionRequest wanted = ForHeadset({width, height, mode}, HeadsetFrame(), SessionMode());
	const bool sizeAsked = width > 0 && height > 0;
	if (sizeAsked && (wanted.width != width || wanted.height != height || wanted.mode != mode)) {
		static UInt32 s_noted = 0;
		if (++s_noted <= 8) {
			BLVR_LOG("VR: a request for %dx%d in mode %d that did not come from the options - the headset's frame, %dx%d "
			         "in a window",
			         width, height, mode, wanted.width, wanted.height);
		}
	}
	g_settingFrame = true;
	ResolutionRequest asking = wanted;
	int result = 0;
	for (UInt32 times = 1;; ++times) {
		result = g_setRes(device, viewport, asking.width, asking.height, asking.mode, refresh, adapter);
		// Another plugin may have had the last word on the request
		// (vr/EyeFrame.h, AfterRequest): the frame is asked for again.
		const ResolutionRequest got{Field<SInt32>(device, game::kDeviceWidth), Field<SInt32>(device, game::kDeviceHeight),
		                            Field<SInt32>(device, game::kDeviceMode)};
		const AskAgain again = AfterRequest(asking, got, times, game::kModeWindowed);
		if (again == AskAgain::No) {
			break;
		}
		if (again == AskAgain::AsWindow) {
			g_windowOnly = true;
			asking.mode = game::kModeWindowed;
		}
		BLVR_LOG("VR: the frame came out %dx%d in mode %d, asked was %dx%d in mode %d (SetRes answered %d) - asked again%s",
		         got.width, got.height, got.mode, wanted.width, wanted.height, wanted.mode, result,
		         again == AskAgain::AsWindow ? ", as a window; the session's frame is a window from now on" : "");
	}
	g_settingFrame = false;
	static SInt32 s_width = 0, s_height = 0;
	const SInt32 nowWidth = Field<SInt32>(device, game::kDeviceWidth);
	const SInt32 nowHeight = Field<SInt32>(device, game::kDeviceHeight);
	if (nowWidth != s_width || nowHeight != s_height) {
		s_width = nowWidth;
		s_height = nowHeight;
		BLVR_LOG("VR: the game's frame is %dx%d in mode %d (asked: %dx%d in a window, scale %.2f; SetRes answered %d)",
		         nowWidth, nowHeight, Field<SInt32>(device, game::kDeviceMode), wanted.width, wanted.height,
		         g_settings.renderScale, result);
	}
	return result;
}

void __fastcall ValidateHook(void* device, void*, void* viewport, int* width, int* height, int* mode, int* refresh,
                             void* a, void* b, void* c, void* d) {
	const int askedWidth = *width, askedHeight = *height;
	g_validate(device, viewport, width, height, mode, refresh, a, b, c, d);
	if (!g_settingFrame || !KeepAskedSize(askedWidth, askedHeight, *mode, SessionMode())) {
		return;
	}
	if (*width != askedWidth || *height != askedHeight) {
		static bool s_noted = false;
		if (!s_noted) {
			s_noted = true;
			BLVR_LOG("VR: the game's check made the window's frame %dx%d - put back to %dx%d", *width, *height, askedWidth,
			         askedHeight);
		}
		*width = askedWidth;
		*height = askedHeight;
	}
}

int __fastcall LetterboxHook(void* device, void*, int* x, int* y, int* width, int* height) {
	const int letterboxed = g_letterbox(device, x, y, width, height);
	if (!RuntimeActive()) {
		return letterboxed;
	}
	const SInt32 frameWidth = Field<SInt32>(device, game::kDeviceWidth);
	const SInt32 frameHeight = Field<SInt32>(device, game::kDeviceHeight);
	if (letterboxed != 0) {
		static SInt32 s_width = 0, s_height = 0;
		if (s_width != frameWidth || s_height != frameHeight) {
			s_width = frameWidth;
			s_height = frameHeight;
			BLVR_LOG("VR: the game would draw the world into %dx%d at (%d, %d) of its %dx%d frame - the whole frame instead",
			         *width, *height, *x, *y, frameWidth, frameHeight);
		}
	}
	*x = 0;
	*y = 0;
	*width = frameWidth;
	*height = frameHeight;
	return 0;
}

template <typename Fn>
bool Detour(const char* name, UInt32 address, const UInt8* entry, UInt32 length, void* hook, Fn* original) {
	return mem::InstallEntryDetour(name, address, entry, length, hook, reinterpret_cast<void**>(original));
}

}  // namespace

SInt32 AppliedAntialiasing() { return g_appliedAntialiasing; }

void InstallFrameHooks(const game::GameImage& image, const game::SiteTable& sites, const Settings& settings,
                       bool (*ensureRuntime)()) {
	g_settings = settings;
	g_ensureRuntime = ensureRuntime;
	// The letterbox first: without it an eye's rectangle would be reckoned
	// against the wrong picture, with or without a frame of the headset's.
	Detour("Letterbox", sites.Get(game::Site::Letterbox), game::kLetterboxEntry, sizeof(game::kLetterboxEntry),
	       reinterpret_cast<void*>(&LetterboxHook), &g_letterbox);
	// SetRes starts the runtime where the options hooks are missing, and
	// holds the frame against requests that do not come from the options.
	Detour("SetRes", sites.Get(game::Site::SetRes), game::kSetResEntry, sizeof(game::kSetResEntry),
	       reinterpret_cast<void*>(&SetResHook), &g_setRes);
	if (!settings.eyeSizedFrame) {
		return;
	}
	// The writer first: the headset's frame must not be taken into the
	// options while nothing keeps it from the player's settings on disk.
	if (!Detour("SaveOptions", sites.Get(game::Site::SaveOptions), game::kSceneNodeEntry, game::kSceneNodeEntryLength,
	            reinterpret_cast<void*>(&SaveOptionsHook), &g_saveOptions)) {
		BLVR_LOG("VR: the settings writer is not hooked - the options stay the player's and the frame is only held at SetRes");
		return;
	}
	Detour("InitialRenderer", sites.Get(game::Site::InitialRenderer), game::kSceneNodeEntry, game::kSceneNodeEntryLength,
	       reinterpret_cast<void*>(&InitialRendererHook), &g_initialRenderer);
	Detour("ApplyOptions", sites.Get(game::Site::ApplyOptions),
	       image.directX11 ? game::kApplyOptionsEntry : game::kApplyOptionsEntryDx9, sizeof(game::kApplyOptionsEntry),
	       reinterpret_cast<void*>(&ApplyOptionsHook), &g_applyOptions);
	if (!Detour("ValidateResolution", sites.Get(game::Site::ValidateResolution), game::kSceneNodeEntry,
	            game::kSceneNodeEntryLength, reinterpret_cast<void*>(&ValidateHook), &g_validate)) {
		BLVR_LOG("VR: the check of a requested size is not hooked - a window's frame may come out as the game derives it");
	}
}

}  // namespace blvr::vr
