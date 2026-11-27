#include "probe/SceneProbe.h"

#include <intrin.h>

#define WIN32_LEAN_AND_MEAN
#include <windows.h>

#include "core/Hook.h"
#include "core/Log.h"
#include "game/EngineTypes.h"
#include "probe/CallLedger.h"
#include "render/DeviceHook.h"

namespace blvr::probe {
namespace {

using game::Rotator;
using game::Vector;

// The constructors are thiscall (the node in ecx). A replacement cannot be
// declared thiscall outside a class, so it is fastcall with edx unused: the
// same registers, the same callee clean-up.
using FovFn = void*(__thiscall*)(void*, void*, void*, const Vector*, const Rotator*, float);
using Fov2Fn = void*(__thiscall*)(void*, void*, void*, const Vector*, const Rotator*, float, float);
using Fov2NearFarFn = void*(__thiscall*)(void*, void*, void*, const Vector*, const Rotator*, float, float, float, float);
using FovNearFarFn = void*(__thiscall*)(void*, void*, void*, const Vector*, const Rotator*, float, float, float);

FovFn g_fov = nullptr;
Fov2Fn g_fov2 = nullptr;
Fov2NearFarFn g_fov2NearFar = nullptr;
FovNearFarFn g_fovNearFar = nullptr;

const char* const kKindNames[4] = {"Fov", "Fov2", "Fov2NearFar", "FovNearFar"};

// Viewport members read in the first constructor (0x005ACD17, 0x005ACD23).
constexpr UInt32 kViewportSizeX = 0x4A0;
constexpr UInt32 kViewportSizeY = 0x4A4;
constexpr UInt32 kViewportActor = 0x30;

constexpr DWORD kReportEveryMs = 5000;

CRITICAL_SECTION g_lock;
CallLedger g_ledger;
DWORD g_lastReport = 0;
UInt32 g_framesAtReport = 0;

struct Arguments {
	void* viewport;
	void* actor;
	const Vector* origin;
	const Rotator* rotation;
	float fov;
	float fov2;
	float nearPlane;
	float farPlane;
};

void Report(DWORD now) {
	const UInt32 frames = render::PresentedFrames();
	const UInt32 presented = frames - g_framesAtReport;
	BLVR_LOG("SceneProbe: %u frame(s) presented in %u ms, %u caller(s)%s", presented, now - g_lastReport,
	         g_ledger.Used(), g_ledger.Lost() != 0 ? ", some LOST (table full)" : "");
	for (UInt32 i = 0; i < g_ledger.Used(); ++i) {
		const LedgerRow& row = g_ledger.Row(i);
		if (row.calls == 0) {
			continue;
		}
		BLVR_LOG("SceneProbe:   %-11s from %08X  %6u call(s)  %.2f a frame  thread %u%s",
		         kKindNames[row.kind], row.caller, row.calls,
		         presented != 0 ? static_cast<double>(row.calls) / presented : 0.0, row.thread,
		         row.threadChanges != 0 ? " (several threads)" : "");
	}
	g_ledger.Reset();
	g_lastReport = now;
	g_framesAtReport = frames;
}

void Note(UInt32 kind, void* caller, const Arguments& a) {
	const DWORD thread = GetCurrentThreadId();
	const DWORD now = GetTickCount();
	EnterCriticalSection(&g_lock);
	const UInt32 before = g_ledger.Used();
	g_ledger.Record(kind, reinterpret_cast<UInt32>(caller), thread);
	if (g_ledger.Used() != before) {
		const auto* viewport = static_cast<const UInt8*>(a.viewport);
		BLVR_LOG("SceneProbe: new caller %08X of %s on thread %u: viewport=%p %dx%d controller=%p viewActor=%p "
		         "origin=(%.1f %.1f %.1f) rotation=(%d %d %d) fov=%.2f fov2=%.2f near=%.3f far=%.1f",
		         reinterpret_cast<UInt32>(caller), kKindNames[kind], thread, a.viewport,
		         viewport != nullptr ? *reinterpret_cast<const SInt32*>(viewport + kViewportSizeX) : 0,
		         viewport != nullptr ? *reinterpret_cast<const SInt32*>(viewport + kViewportSizeY) : 0,
		         viewport != nullptr ? *reinterpret_cast<void* const*>(viewport + kViewportActor) : nullptr,
		         a.actor, a.origin->x, a.origin->y, a.origin->z, a.rotation->pitch, a.rotation->yaw,
		         a.rotation->roll, a.fov, a.fov2, a.nearPlane, a.farPlane);
	}
	if (g_lastReport == 0) {
		g_lastReport = now;
		g_framesAtReport = render::PresentedFrames();
	} else if (now - g_lastReport >= kReportEveryMs) {
		Report(now);
	}
	LeaveCriticalSection(&g_lock);
}

void* __fastcall FovHook(void* node, void*, void* viewport, void* actor, const Vector* origin,
                         const Rotator* rotation, float fov) {
	Note(0, _ReturnAddress(), {viewport, actor, origin, rotation, fov, 0, 0, 0});
	return g_fov(node, viewport, actor, origin, rotation, fov);
}

void* __fastcall Fov2Hook(void* node, void*, void* viewport, void* actor, const Vector* origin,
                          const Rotator* rotation, float fov, float fov2) {
	Note(1, _ReturnAddress(), {viewport, actor, origin, rotation, fov, fov2, 0, 0});
	return g_fov2(node, viewport, actor, origin, rotation, fov, fov2);
}

void* __fastcall Fov2NearFarHook(void* node, void*, void* viewport, void* actor, const Vector* origin,
                                 const Rotator* rotation, float fov, float fov2, float nearPlane,
                                 float farPlane) {
	Note(2, _ReturnAddress(), {viewport, actor, origin, rotation, fov, fov2, nearPlane, farPlane});
	return g_fov2NearFar(node, viewport, actor, origin, rotation, fov, fov2, nearPlane, farPlane);
}

void* __fastcall FovNearFarHook(void* node, void*, void* viewport, void* actor, const Vector* origin,
                                const Rotator* rotation, float fov, float nearPlane, float farPlane) {
	Note(3, _ReturnAddress(), {viewport, actor, origin, rotation, fov, 0, nearPlane, farPlane});
	return g_fovNearFar(node, viewport, actor, origin, rotation, fov, nearPlane, farPlane);
}

template <typename Fn>
void Install(const game::SiteTable& sites, game::Site site, Fn& original, void* replacement) {
	const char* name = game::kSites[static_cast<UInt32>(site)].name;
	mem::InstallEntryDetour(name, sites.Get(site), game::kSceneNodeEntry, game::kSceneNodeEntryLength,
	                        replacement, reinterpret_cast<void**>(&original));
}

}  // namespace

void InstallSceneProbe(const game::SiteTable& sites) {
	InitializeCriticalSection(&g_lock);
	Install(sites, game::Site::SceneNodeFov, g_fov, reinterpret_cast<void*>(&FovHook));
	Install(sites, game::Site::SceneNodeFov2, g_fov2, reinterpret_cast<void*>(&Fov2Hook));
	Install(sites, game::Site::SceneNodeFov2NearFar, g_fov2NearFar, reinterpret_cast<void*>(&Fov2NearFarHook));
	Install(sites, game::Site::SceneNodeFovNearFar, g_fovNearFar, reinterpret_cast<void*>(&FovNearFarHook));
	BLVR_LOG("SceneProbe: on - camera scenes are counted, nothing is changed");
}

}  // namespace blvr::probe
