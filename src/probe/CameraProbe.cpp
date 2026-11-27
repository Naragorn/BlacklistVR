#include "probe/CameraProbe.h"

#include <cstdio>

#define WIN32_LEAN_AND_MEAN
#include <windows.h>

#include "core/Hook.h"
#include "core/Log.h"
#include "game/EngineLayout.h"
#include "platform/Paths.h"

namespace blvr::probe {
namespace {

using game::Field;

// The engine's key numbers and input action for mouse look (Fusion Fix
// Mouse.ixx; the WM_MOUSEMOVE handler 0x01AF55C0 sends the same).
constexpr int kKeyMouseX = 0xE4;
constexpr int kKeyMouseY = 0xE5;
constexpr int kActionAxis = 6;
constexpr UInt32 kCauseInputEventSlot = 0x78 / 4;
constexpr UInt32 kViewportInput = 0x58;

constexpr UInt32 kInjectFrames = 30;
constexpr UInt32 kRestFrames = 30;
constexpr UInt32 kDumpBytes = 0x1000;

using CauseInputEventFn = int(__thiscall*)(void* viewport, void* input, int key, int action, float delta,
                                           int controller, int unknown);
using GetActorCameraFn = void*(__thiscall*)(void* actor);

GetActorCameraFn g_getActorCamera = nullptr;
DWORD g_startAtTick = 0;
float g_injectX = 0.0f;
float g_injectY = 0.0f;
UInt32 g_frame = 0;  // frames since the probe began; 0: not begun
bool g_done = false;

// How much of [address, address + size) can be read.
UInt32 ReadableBytes(const void* address, UInt32 size) {
	MEMORY_BASIC_INFORMATION info;
	if (address == nullptr || VirtualQuery(address, &info, sizeof(info)) == 0 || info.State != MEM_COMMIT ||
	    (info.Protect & (PAGE_NOACCESS | PAGE_GUARD)) != 0) {
		return 0;
	}
	const UInt32 end = reinterpret_cast<UInt32>(info.BaseAddress) + static_cast<UInt32>(info.RegionSize);
	const UInt32 left = end - reinterpret_cast<UInt32>(address);
	return left < size ? left : size;
}

void Snapshot(UInt32 index, void* viewport) {
	void* controller = Field<void*>(viewport, game::kViewportActor);
	void* camera = controller != nullptr ? g_getActorCamera(controller) : nullptr;
	if (controller != nullptr) {
		const game::Vector& location = Field<game::Vector>(controller, game::kActorLocation);
		const game::Rotator& rotation = Field<game::Rotator>(controller, game::kActorRotation);
		BLVR_LOG("CameraProbe: snapshot %u - controller %p at (%.1f %.1f %.1f) rotation (%d %d %d), camera %p", index,
		         controller, location.x, location.y, location.z, rotation.pitch, rotation.yaw, rotation.roll, camera);
	}
	char folder[MAX_PATH], path[MAX_PATH + 32];
	if (!platform::PluginFilePath("BlacklistVR-dumps", folder, sizeof(folder))) {
		return;
	}
	CreateDirectoryA(folder, nullptr);
	_snprintf_s(path, sizeof(path), _TRUNCATE, "%s\\camera-%u.bin", folder, index);
	const HANDLE file = CreateFileA(path, GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
	if (file == INVALID_HANDLE_VALUE) {
		return;
	}
	// Two blocks, each: the object's address, the bytes that follow, the bytes.
	const void* objects[2] = {controller, camera};
	for (const void* object : objects) {
		const UInt32 readable = ReadableBytes(object, kDumpBytes);
		const UInt32 header[2] = {reinterpret_cast<UInt32>(object), readable};
		DWORD written = 0;
		WriteFile(file, header, sizeof(header), &written, nullptr);
		if (readable != 0) {
			WriteFile(file, object, readable, &written, nullptr);
		}
	}
	CloseHandle(file);
}

void Inject(void* viewport, int key, float delta) {
	void* input = Field<void*>(viewport, kViewportInput);
	if (input == nullptr || delta == 0.0f) {
		return;
	}
	const auto causeInputEvent = reinterpret_cast<CauseInputEventFn>((*static_cast<void***>(viewport))[kCauseInputEventSlot]);
	causeInputEvent(viewport, input, key, kActionAxis, delta, 0, 0);
}

// In the viewport's input update, once a frame, on the game's thread: esi is
// the viewport (Fusion Fix Mouse.ixx hooks the same place for its raw input).
void __cdecl InputUpdateTap(mem::TapContext* context) {
	if (g_done) {
		return;
	}
	if (g_frame == 0 && GetTickCount() - g_startAtTick >= 0x80000000u) {
		return;
	}
	void* viewport = reinterpret_cast<void*>(context->esi);
	const UInt32 frame = g_frame++;
	const UInt32 xEnd = kInjectFrames;
	const UInt32 yBegin = xEnd + kRestFrames;
	const UInt32 yEnd = yBegin + kInjectFrames;
	if (frame == 0) {
		Snapshot(0, viewport);
		BLVR_LOG("CameraProbe: look X %.1f a frame for %u frames", g_injectX, kInjectFrames);
	}
	if (frame < xEnd) {
		Inject(viewport, kKeyMouseX, g_injectX);
	} else if (frame == yBegin) {
		Snapshot(1, viewport);
		BLVR_LOG("CameraProbe: look Y %.1f a frame for %u frames", g_injectY, kInjectFrames);
	}
	if (frame >= yBegin && frame < yEnd) {
		Inject(viewport, kKeyMouseY, g_injectY);
	} else if (frame == yEnd + kRestFrames) {
		Snapshot(2, viewport);
		g_done = true;
		BLVR_LOG("CameraProbe: done");
	}
}

}  // namespace

void InstallCameraProbe(const game::SiteTable& sites, const Settings& settings) {
	g_getActorCamera = reinterpret_cast<GetActorCameraFn>(sites.Get(game::Site::GetActorCamera));
	g_startAtTick = GetTickCount() + settings.cameraProbeAtSecond * 1000;
	g_injectX = settings.lookInjectX;
	g_injectY = settings.lookInjectY;
	if (mem::InstallTap("InputUpdateKeys", sites.Get(game::Site::InputUpdateKeys), game::kInputUpdateKeysSite,
	                    sizeof(game::kInputUpdateKeysSite), &InputUpdateTap)) {
		BLVR_LOG("CameraProbe: on - look input X %.1f, Y %.1f from second %u", g_injectX, g_injectY,
		         settings.cameraProbeAtSecond);
	}
}

}  // namespace blvr::probe
