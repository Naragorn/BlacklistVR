#include "probe/CameraProbe.h"

#include <cstdio>

#define WIN32_LEAN_AND_MEAN
#include <windows.h>

#include "core/Log.h"
#include "game/EngineLayout.h"
#include "game/TickTap.h"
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

// thiscall on the viewport, ret 10h (game/Sites.h, JoyAxis).
using JoyAxisFn = void(__thiscall*)(void* viewport, void* input, int key, float value, float seconds);
constexpr int kKeyRightStickY = 0xE9;
constexpr UInt32 kStickFrames = 90;

GetActorCameraFn g_getActorCamera = nullptr;
JoyAxisFn g_joyAxis = nullptr;
float g_stickY = 0.0f;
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

// The camera object whose owner (+1Ch) the camera's actor is (Fusion Fix
// Camera.ixx: CameraImpl), looked for among the pointers the actor and the
// controller hold: every one whose target points back to the actor at +1Ch is
// logged with where it lies and the heading and pitch its target keeps at
// +6Ch and +70h (read in 0x00D8E300: compared there with the camera mode's
// limits).
void LogCameraObjects(UInt32 index, const char* holderName, void* holder, void* cameraActor) {
	const UInt32 readable = ReadableBytes(holder, kDumpBytes);
	for (UInt32 offset = 0; offset + 4 <= readable; offset += 4) {
		void* candidate = Field<void*>(holder, offset);
		if (candidate == nullptr || candidate == holder || ReadableBytes(candidate, 0x74) < 0x74 ||
		    Field<void*>(candidate, 0x1C) != cameraActor) {
			continue;
		}
		BLVR_LOG("CameraProbe: snapshot %u - %s +%03Xh holds %p, whose +1Ch is the camera's actor: its +6Ch is %d, its "
		         "+70h %d",
		         index, holderName, offset, candidate, Field<SInt32>(candidate, 0x6C), Field<SInt32>(candidate, 0x70));
	}
}

void Snapshot(UInt32 index, void* viewport) {
	void* controller = Field<void*>(viewport, game::kViewportActor);
	void* camera = controller != nullptr ? g_getActorCamera(controller) : nullptr;
	if (controller != nullptr) {
		const game::Vector& location = Field<game::Vector>(controller, game::kActorLocation);
		const game::Rotator& rotation = Field<game::Rotator>(controller, game::kActorRotation);
		BLVR_LOG("CameraProbe: snapshot %u - controller %p at (%.1f %.1f %.1f) rotation (%d %d %d), camera %p", index,
		         controller, location.x, location.y, location.z, rotation.pitch, rotation.yaw, rotation.roll, camera);
		if (camera != nullptr) {
			LogCameraObjects(index, "the camera's actor", camera, camera);
			LogCameraObjects(index, "the controller", controller, camera);
		}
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
	// Three blocks, each: the object's address, the bytes that follow, the bytes.
	// The camera's own object, where the actor holds it (found by
	// LogCameraObjects, 2026-11-27: +61Ch) and it points back.
	void* cameraObject = camera != nullptr && ReadableBytes(camera, 0x620) >= 0x620 ? Field<void*>(camera, 0x61C) : nullptr;
	if (cameraObject != nullptr && (ReadableBytes(cameraObject, 0x20) < 0x20 || Field<void*>(cameraObject, 0x1C) != camera)) {
		cameraObject = nullptr;
	}
	const void* objects[3] = {controller, camera, cameraObject};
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

// The sweep: which of the camera object's fields is where the game KEEPS the
// heading. Each field the look input moved (the X-only fields of a probe run,
// tools/camdiff.py) gets a turn added at a tick's start, alone and in groups;
// six ticks later the log says what the field holds and where the controller
// looks. A field the game merely writes is back at its old value and nothing
// has turned; the one it keeps has turned the camera.
struct SweepStep {
	const char* name;
	UInt32 intOffsets[4];    // engine units added to each, 0 ends the list
	UInt32 floatOffsets[3];  // radians added to each, 0 ends the list
};
constexpr SweepStep kSweep[] = {
	{"+70h", {0x70}, {}},
	{"+7Ch", {0x7C}, {}},
	{"+88h", {0x88}, {}},
	{"+BCh", {0xBC}, {}},
	{"+98h", {}, {0x98}},
	{"+9Ch", {}, {0x9C}},
	{"+A0h", {}, {0xA0}},
	{"+98h +9Ch +A0h", {}, {0x98, 0x9C, 0xA0}},
	{"+88h +BCh", {0x88, 0xBC}, {}},
	{"all seven", {0x70, 0x7C, 0x88, 0xBC}, {0x98, 0x9C, 0xA0}},
};
constexpr SInt32 kSweepUnits = 3000;       // 16.5 degrees
constexpr float kSweepRadians = 0.2876f;   // the same turn
constexpr UInt32 kSweepTicks = 6;
bool g_sweepWanted = false;
bool g_sweep = false;
UInt32 g_sweepTick = 0;

void* CameraObject(void* viewport) {
	void* controller = Field<void*>(viewport, game::kViewportActor);
	void* actor = controller != nullptr ? g_getActorCamera(controller) : nullptr;
	if (actor == nullptr || ReadableBytes(actor, game::kCameraActorObject + 4) < game::kCameraActorObject + 4) {
		return nullptr;
	}
	void* camera = Field<void*>(actor, game::kCameraActorObject);
	return camera != nullptr && ReadableBytes(camera, 0xC0) >= 0xC0 && Field<void*>(camera, game::kCameraOwner) == actor
	           ? camera
	           : nullptr;
}

void Sweep(void* viewport) {
	void* controller = Field<void*>(viewport, game::kViewportActor);
	void* camera = CameraObject(viewport);
	const UInt32 step = g_sweepTick / kSweepTicks;
	if (camera == nullptr || controller == nullptr || step >= sizeof(kSweep) / sizeof(kSweep[0])) {
		g_sweep = false;
		BLVR_LOG("CameraProbe: sweep done");
		return;
	}
	const SweepStep& current = kSweep[step];
	const SInt32 yaw = Field<game::Rotator>(controller, game::kActorRotation).yaw;
	if (g_sweepTick % kSweepTicks == 0) {
		for (const UInt32 offset : current.intOffsets) {
			if (offset != 0) {
				Field<SInt32>(camera, offset) += kSweepUnits;
			}
		}
		for (const UInt32 offset : current.floatOffsets) {
			if (offset != 0) {
				Field<float>(camera, offset) += kSweepRadians;
			}
		}
		BLVR_LOG("CameraProbe: sweep %s - a turn of %d units added; the controller's yaw is %d", current.name, kSweepUnits, yaw);
	} else if (g_sweepTick % kSweepTicks == 1 || g_sweepTick % kSweepTicks == kSweepTicks - 1) {
		BLVR_LOG("CameraProbe: sweep %s - %u tick(s) later the controller's yaw is %d; +70h %d, +7Ch %d, +88h %d, +BCh %d, "
		         "+98h %.4f, +9Ch %.4f, +A0h %.4f",
		         current.name, g_sweepTick % kSweepTicks, yaw, Field<SInt32>(camera, 0x70), Field<SInt32>(camera, 0x7C),
		         Field<SInt32>(camera, 0x88), Field<SInt32>(camera, 0xBC), Field<float>(camera, 0x98),
		         Field<float>(camera, 0x9C), Field<float>(camera, 0xA0));
	}
	++g_sweepTick;
}

// At the start of a tick, on the game's thread (game/TickTap.h).
void OnTick(void* viewport) {
	if (g_sweep) {
		Sweep(viewport);
		return;
	}
	if (g_done) {
		return;
	}
	if (g_frame == 0 && GetTickCount() - g_startAtTick >= 0x80000000u) {
		return;
	}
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
	// The stick, where one is asked for: the right stick up or down for a
	// second, the way the game's own input update hands a gamepad's axes on
	// (game/Sites.h, JoyAxis).
	const UInt32 stickBegin = yEnd + kRestFrames;
	const UInt32 stickEnd = stickBegin + (g_stickY != 0.0f ? kStickFrames : 0);
	if (frame >= yBegin && frame < yEnd) {
		Inject(viewport, kKeyMouseY, g_injectY);
	} else if (frame == stickBegin) {
		Snapshot(2, viewport);
		if (g_stickY != 0.0f) {
			BLVR_LOG("CameraProbe: the right stick's up-and-down axis at %.2f for %u frames", g_stickY, kStickFrames);
		}
	}
	if (frame >= stickBegin && frame < stickEnd) {
		void* input = Field<void*>(viewport, kViewportInput);
		if (input != nullptr && g_joyAxis != nullptr) {
			g_joyAxis(viewport, input, kKeyRightStickY, g_stickY, 1.0f / 90.0f);
		}
	}
	if (frame == stickEnd) {
		g_done = true;
		g_sweep = g_sweepWanted;
		BLVR_LOG("CameraProbe: done");
	}
}

}  // namespace

void InstallCameraProbe(const game::SiteTable& sites, const Settings& settings) {
	g_getActorCamera = reinterpret_cast<GetActorCameraFn>(sites.Get(game::Site::GetActorCamera));
	g_startAtTick = GetTickCount() + settings.cameraProbeAtSecond * 1000;
	g_injectX = settings.lookInjectX;
	g_injectY = settings.lookInjectY;
	g_sweepWanted = settings.cameraSweep;
	g_stickY = settings.stickInjectY;
	g_joyAxis = reinterpret_cast<JoyAxisFn>(sites.Get(game::Site::JoyAxis));
	if (game::OnTickStart(sites, &OnTick)) {
		BLVR_LOG("CameraProbe: on - look input X %.1f, Y %.1f from second %u", g_injectX, g_injectY,
		         settings.cameraProbeAtSecond);
	}
}

}  // namespace blvr::probe
