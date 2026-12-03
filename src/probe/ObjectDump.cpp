#include "probe/ObjectDump.h"

#include <cstdio>

#define WIN32_LEAN_AND_MEAN
#include <windows.h>

#include "core/Log.h"
#include "core/Readable.h"
#include "game/EngineLayout.h"
#include "game/TickTap.h"
#include "platform/Paths.h"

namespace blvr::probe {
namespace {

using game::Field;
using GetActorCameraFn = void*(__thiscall*)(void* actor);

GetActorCameraFn g_getActorCamera = nullptr;
void* (*g_figure)() = nullptr;
DWORD g_dueTick = 0;
UInt32 g_everyMs = 0;
UInt32 g_left = 0;
UInt32 g_index = 0;

// As much of an object as can be read, up to `size`, page by page.
void Write(const char* folder, UInt32 index, const char* name, const void* object, UInt32 size) {
	UInt32 readable = 0;
	while (object != nullptr && readable < size && mem::Readable(static_cast<const UInt8*>(object) + readable, 1)) {
		const UInt32 address = reinterpret_cast<UInt32>(object) + readable;
		readable += 0x1000 - (address & 0xFFF);
	}
	if (readable > size) {
		readable = size;
	}
	char path[MAX_PATH + 64];
	_snprintf_s(path, sizeof(path), _TRUNCATE, "%s\\object-%u-%s.bin", folder, index, name);
	const HANDLE file = readable != 0 ? CreateFileA(path, GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, 0, nullptr)
	                                  : INVALID_HANDLE_VALUE;
	DWORD written = 0;
	if (file != INVALID_HANDLE_VALUE) {
		WriteFile(file, object, readable, &written, nullptr);
		CloseHandle(file);
	}
	BLVR_LOG("ObjectDump: %u %s at %p - %u of %u byte(s) written", index, name, object, written, size);
}

// At the start of a tick, on the game's thread (game/TickTap.h).
void OnTick(void* viewport) {
	if (g_left == 0 || GetTickCount() - g_dueTick >= 0x80000000u) {
		return;
	}
	void* controller = Field<void*>(viewport, game::kViewportActor);
	if (controller == nullptr) {
		return;
	}
	char folder[MAX_PATH];
	if (!platform::PluginFilePath("BlacklistVR-dumps", folder, sizeof(folder))) {
		g_left = 0;
		return;
	}
	CreateDirectoryA(folder, nullptr);
	void* actor = g_getActorCamera(controller);
	void* camera = actor != nullptr && mem::Readable(actor, game::kCameraActorObject + 4)
	                   ? Field<void*>(actor, game::kCameraActorObject)
	                   : nullptr;
	void* figure = g_figure != nullptr ? g_figure() : nullptr;
	// What the figure holds and carries (game/EngineLayout.h): where its
	// ammunition is counted is looked for in these.
	void* weapon = figure != nullptr && mem::Readable(figure, game::kPawnItemInHand + 4) ? Field<void*>(figure, game::kPawnItemInHand)
	                                                                                    : nullptr;
	void* inventory = figure != nullptr && mem::Readable(figure, game::kPawnInventory + 4)
	                      ? Field<void*>(figure, game::kPawnInventory)
	                      : nullptr;
	Write(folder, g_index, "controller", controller, 0x1000);
	Write(folder, g_index, "figure", figure, 0x3000);
	Write(folder, g_index, "weapon", weapon, 0x4000);
	Write(folder, g_index, "inventory", inventory, 0x800);
	Write(folder, g_index, "actor", actor, 0x1000);
	Write(folder, g_index, "camera", camera, 0x1A00);
	++g_index;
	--g_left;
	g_dueTick += g_everyMs;
}

}  // namespace

void InstallObjectDump(const game::SiteTable& sites, const Settings& settings, void* (*figure)()) {
	g_getActorCamera = reinterpret_cast<GetActorCameraFn>(sites.Get(game::Site::GetActorCamera));
	g_figure = figure;
	g_dueTick = GetTickCount() + settings.objectDumpAtSecond * 1000;
	g_everyMs = settings.objectDumpEverySeconds * 1000;
	g_left = settings.objectDumpCount;
	if (game::OnTickStart(sites, &OnTick)) {
		BLVR_LOG("ObjectDump: on - %u dump(s) from second %u, every %u s", g_left, settings.objectDumpAtSecond,
		         settings.objectDumpEverySeconds);
	}
}

}  // namespace blvr::probe
