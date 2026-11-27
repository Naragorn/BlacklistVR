#include "probe/SceneProbe.h"

#include <cstdio>
#include <intrin.h>

#define WIN32_LEAN_AND_MEAN
#include <windows.h>

#include "core/Hook.h"
#include "core/Log.h"
#include "core/StackWalk.h"
#include "game/EngineTypes.h"
#include "game/Rtti.h"
#include "probe/CallLedger.h"
#include "probe/FrameTape.h"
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

enum Kind : UInt32 {
	kFov, kFov2, kFov2NearFar, kFovNearFar,  // the four constructors, in the site table's order
	kPresent, kPresentTest, kRenderView, kPrepareView, kViewPoolReset, kCommands, kCommand,
	kKindCount
};
const char* const kKindNames[kKindCount] = {"Fov", "Fov2", "Fov2NearFar", "FovNearFar", "Present",
                                            "PresentTest", "RenderView", "PrepareView", "ViewPoolReset",
                                            "Commands", "Command"};
game::GameImage g_image;

// Viewport members read in the first constructor (0x005ACD17, 0x005ACD23).
constexpr UInt32 kViewportSizeX = 0x4A0;
constexpr UInt32 kViewportSizeY = 0x4A4;
constexpr UInt32 kViewportActor = 0x30;
// Renderer members named by the Fusion Fix (Splitscreen.ixx): the view being
// rendered and its index.
constexpr UInt32 kRendererViewParameters = 0x20FC;
constexpr UInt32 kViewParametersIndex = 0x26C;

constexpr DWORD kReportEveryMs = 5000;

CRITICAL_SECTION g_lock;
CallLedger g_ledger;
DWORD g_lastReport = 0;
UInt32 g_framesAtReport = 0;

FrameTape g_tape;
UInt32 g_tapeFrames = 0;
DWORD g_tapeAtTick = 0;
bool g_tapeTaken = false;
LARGE_INTEGER g_tapeStart = {};
LARGE_INTEGER g_frequency = {};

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

// What a constructor's caller passed last, by ledger row: the periodic
// report prints it, so the values in the mission are seen and not only those
// of the first call in the menu.
struct LastCall {
	Vector origin;
	Rotator rotation;
	float fov, fov2, nearPlane, farPlane;
	SInt32 width, height;
	void* viewport;
	void* controller;
	void* viewActor;
};
LastCall g_last[kLedgerRows];

// The return addresses up the stack from the game function that called a
// hook, as one text: who called it, who called that, up to the main loop.
void StackText(UInt32 callerFrame, char* out, UInt32 capacity) {
	const auto* tib = reinterpret_cast<const NT_TIB*>(NtCurrentTeb());
	UInt32 frames[16];
	const UInt32 count = mem::WalkFrames(callerFrame, reinterpret_cast<UInt32>(tib->StackLimit),
	                                     reinterpret_cast<UInt32>(tib->StackBase), frames, 16);
	UInt32 used = 0;
	out[0] = '\0';
	for (UInt32 i = 0; i < count && used + 12 < capacity; ++i) {
		const int written = _snprintf_s(out + used, capacity - used, _TRUNCATE, "%s%08X", i != 0 ? " < " : "", frames[i]);
		if (written < 0) {
			break;
		}
		used += static_cast<UInt32>(written);
	}
}

UInt32 TapeMicroseconds() {
	LARGE_INTEGER now;
	QueryPerformanceCounter(&now);
	return static_cast<UInt32>((now.QuadPart - g_tapeStart.QuadPart) * 1000000 / g_frequency.QuadPart);
}

void TapeAdd(UInt32 kind, UInt32 a, UInt32 b, UInt32 c, UInt32 d) {
	if (g_tape.GetState() != FrameTape::State::Recording) {
		return;
	}
	TapeEvent event;
	event.kind = kind;
	event.thread = GetCurrentThreadId();
	event.microseconds = TapeMicroseconds();
	event.a = a;
	event.b = b;
	event.c = c;
	event.d = d;
	g_tape.Add(event);
}

void WriteTape() {
	BLVR_LOG("Tape: %u event(s) over %u frame(s)%s - time in ms since the start, thread, event", g_tape.Count(),
	         g_tapeFrames, g_tape.Dropped() != 0 ? ", some DROPPED (tape full)" : "");
	for (UInt32 i = 0; i < g_tape.Count(); ++i) {
		const TapeEvent& e = g_tape.Event(i);
		float value;
		static_assert(sizeof(value) == sizeof(e.c), "a float travels in one tape slot");
		memcpy(&value, &e.c, sizeof(value));
		if (e.kind <= kFovNearFar) {
			BLVR_LOG("Tape: %8.3f  %5u  %-13s from %08X viewport=%08X fov=%.2f far=%.0f", e.microseconds / 1000.0,
			         e.thread, kKindNames[e.kind], e.a, e.b, value, static_cast<double>(e.d));
		} else if (e.kind == kCommand) {
			// a: the command object's vtable, b: its size, c: how many of this class in a row.
			const char* name = game::ClassNameOf(&e.a, g_image.base, g_image.end);
			BLVR_LOG("Tape: %8.3f  %5u    command %s (%u bytes) x%u", e.microseconds / 1000.0, e.thread,
			         name != nullptr ? name : "(no class name)", e.b, e.c);
		} else if (e.kind == kCommands) {
			BLVR_LOG("Tape: %8.3f  %5u  %-13s queue side %08X: %u bytes, run from %08X", e.microseconds / 1000.0, e.thread,
			         kKindNames[e.kind], e.a, e.b, e.c);
		} else {
			BLVR_LOG("Tape: %8.3f  %5u  %-13s %08X %08X %08X %08X", e.microseconds / 1000.0, e.thread,
			         kKindNames[e.kind], e.a, e.b, e.c, e.d);
		}
	}
	g_tape.Clear();
}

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
		BLVR_LOG("SceneProbe:   %-13s from %08X  %6u call(s)  %.2f a frame  thread %u%s",
		         kKindNames[row.kind], row.caller, row.calls,
		         presented != 0 ? static_cast<double>(row.calls) / presented : 0.0, row.thread,
		         row.threadChanges != 0 ? " (several threads)" : "");
		if (row.kind <= kFovNearFar) {
			const LastCall& last = g_last[i];
			BLVR_LOG("SceneProbe:     last: viewport=%p %dx%d controller=%p viewActor=%p origin=(%.1f %.1f %.1f) "
			         "rotation=(%d %d %d) fov=%.2f fov2=%.2f near=%.3f far=%.1f",
			         last.viewport, last.width, last.height, last.controller, last.viewActor, last.origin.x,
			         last.origin.y, last.origin.z, last.rotation.pitch, last.rotation.yaw, last.rotation.roll,
			         last.fov, last.fov2, last.nearPlane, last.farPlane);
		}
	}
	g_ledger.Reset();
	g_lastReport = now;
	g_framesAtReport = frames;
}

// Counts a call in the ledger. Returns the row's index, or kLedgerRows when
// the table is full; *isNew says whether the caller was seen for the first
// time. The lock is held by the caller.
UInt32 Count(UInt32 kind, UInt32 caller, bool* isNew) {
	const UInt32 before = g_ledger.Used();
	g_ledger.Record(kind, caller, GetCurrentThreadId());
	*isNew = g_ledger.Used() != before;
	for (UInt32 i = 0; i < g_ledger.Used(); ++i) {
		if (g_ledger.Row(i).kind == kind && g_ledger.Row(i).caller == caller) {
			return i;
		}
	}
	return kLedgerRows;
}

void ReportIfDue() {
	const DWORD now = GetTickCount();
	if (g_lastReport == 0) {
		g_lastReport = now;
		g_framesAtReport = render::PresentedFrames();
	} else if (now - g_lastReport >= kReportEveryMs) {
		Report(now);
	}
}

void NoteScene(UInt32 kind, void* caller, UInt32 callerFrame, const Arguments& a) {
	const auto* viewport = static_cast<const UInt8*>(a.viewport);
	LastCall last;
	last.origin = *a.origin;
	last.rotation = *a.rotation;
	last.fov = a.fov;
	last.fov2 = a.fov2;
	last.nearPlane = a.nearPlane;
	last.farPlane = a.farPlane;
	last.viewport = a.viewport;
	last.width = viewport != nullptr ? *reinterpret_cast<const SInt32*>(viewport + kViewportSizeX) : 0;
	last.height = viewport != nullptr ? *reinterpret_cast<const SInt32*>(viewport + kViewportSizeY) : 0;
	last.controller = viewport != nullptr ? *reinterpret_cast<void* const*>(viewport + kViewportActor) : nullptr;
	last.viewActor = a.actor;

	EnterCriticalSection(&g_lock);
	bool isNew = false;
	const UInt32 row = Count(kind, reinterpret_cast<UInt32>(caller), &isNew);
	if (row != kLedgerRows) {
		g_last[row] = last;
	}
	if (isNew) {
		char stack[300];
		StackText(callerFrame, stack, sizeof(stack));
		BLVR_LOG("SceneProbe: new caller of %s on thread %u: %08X < %s", kKindNames[kind], GetCurrentThreadId(),
		         reinterpret_cast<UInt32>(caller), stack);
	}
	UInt32 fovBits;
	memcpy(&fovBits, &a.fov, sizeof(fovBits));
	TapeAdd(kind, reinterpret_cast<UInt32>(caller), reinterpret_cast<UInt32>(a.viewport), fovBits,
	        static_cast<UInt32>(a.farPlane));
	ReportIfDue();
	LeaveCriticalSection(&g_lock);
}

void NotePresent(void* caller, UInt32 callerFrame, bool test) {
	const UInt32 kind = test ? kPresentTest : kPresent;
	EnterCriticalSection(&g_lock);
	bool isNew = false;
	Count(kind, reinterpret_cast<UInt32>(caller), &isNew);
	if (isNew) {
		char stack[300];
		StackText(callerFrame, stack, sizeof(stack));
		BLVR_LOG("SceneProbe: new caller of %s on thread %u: %08X < %s", kKindNames[kind], GetCurrentThreadId(),
		         reinterpret_cast<UInt32>(caller), stack);
	}
	TapeAdd(kind, reinterpret_cast<UInt32>(caller), 0, 0, 0);
	if (!test) {
		if (g_tape.EndFrame()) {
			WriteTape();
		} else if (g_tapeFrames != 0 && !g_tapeTaken && GetTickCount() - g_tapeAtTick < 0x80000000u) {
			g_tapeTaken = true;
			QueryPerformanceCounter(&g_tapeStart);
			g_tape.Start(g_tapeFrames);
			BLVR_LOG("Tape: recording %u frame(s) from frame %u on", g_tapeFrames, render::PresentedFrames());
		}
	}
	LeaveCriticalSection(&g_lock);
}

// A tap's note: counted by the function it was reached from (the return
// address at a function entry, the frame's at a site inside a function).
void NoteTap(UInt32 kind, UInt32 caller, UInt32 callerFrame, UInt32 a, UInt32 b, UInt32 c) {
	EnterCriticalSection(&g_lock);
	bool isNew = false;
	Count(kind, caller, &isNew);
	if (isNew) {
		char stack[300];
		StackText(callerFrame, stack, sizeof(stack));
		BLVR_LOG("SceneProbe: new caller of %s on thread %u: %08X < %s  (values %08X %08X %08X)", kKindNames[kind],
		         GetCurrentThreadId(), caller, stack, a, b, c);
	}
	TapeAdd(kind, caller, a, b, c);
	LeaveCriticalSection(&g_lock);
}

void __cdecl RenderViewTap(mem::TapContext* context) {
	const UInt32 renderer = context->ecx;
	const UInt32 parameters = *reinterpret_cast<UInt32*>(renderer + kRendererViewParameters);
	const UInt32 index = parameters != 0 ? *reinterpret_cast<UInt32*>(parameters + kViewParametersIndex) : 0xFFFFFFFF;
	NoteTap(kRenderView, context->Stack(0), context->ebp, renderer, parameters, index);
}

void __cdecl PrepareViewTap(mem::TapContext* context) {
	// Inside a function: its own frame is ebp, its caller's return address
	// lies in that frame.
	const UInt32 returnAddress = reinterpret_cast<UInt32*>(context->ebp)[1];
	const UInt32 view = context->edi;
	NoteTap(kPrepareView, returnAddress, *reinterpret_cast<UInt32*>(context->ebp), view,
	        *reinterpret_cast<UInt32*>(view), context->ebx);
}

// The commands one side of a queue holds, as the renderer is about to run
// them: one tape event for every run of the same class.
void __cdecl RunCommandsTap(mem::TapContext* context) {
	EnterCriticalSection(&g_lock);
	if (g_tape.GetState() == FrameTape::State::Recording) {
		const UInt32 side = context->Stack(1);
		const UInt32 data = *reinterpret_cast<UInt32*>(side + 8);
		const UInt32 size = *reinterpret_cast<UInt32*>(side + 0x10);
		TapeAdd(kCommands, side, size, context->Stack(0), 0);
		UInt32 lastClass = 0, lastSize = 0, run = 0;
		for (UInt32 at = data; at < data + size;) {
			const UInt32 commandClass = *reinterpret_cast<UInt32*>(at);
			const UInt32 commandSize = *reinterpret_cast<UInt32*>(at + 4);
			if (commandClass != lastClass || commandSize != lastSize) {
				if (run != 0) {
					TapeAdd(kCommand, lastClass, lastSize, run, 0);
				}
				lastClass = commandClass;
				lastSize = commandSize;
				run = 0;
			}
			++run;
			if (commandSize == 0) {
				break;  // not a command list as understood: stop rather than loop
			}
			at += commandSize;
		}
		if (run != 0) {
			TapeAdd(kCommand, lastClass, lastSize, run, 0);
		}
	}
	LeaveCriticalSection(&g_lock);
}

void __cdecl ViewPoolResetTap(mem::TapContext* context) {
	NoteTap(kViewPoolReset, context->Stack(0), context->ebp, context->ecx, 0, 0);
}

void* __fastcall FovHook(void* node, void*, void* viewport, void* actor, const Vector* origin,
                         const Rotator* rotation, float fov) {
	NoteScene(kFov, _ReturnAddress(), BLVR_CALLER_FRAME(), {viewport, actor, origin, rotation, fov, 0, 0, 0});
	return g_fov(node, viewport, actor, origin, rotation, fov);
}

void* __fastcall Fov2Hook(void* node, void*, void* viewport, void* actor, const Vector* origin,
                          const Rotator* rotation, float fov, float fov2) {
	NoteScene(kFov2, _ReturnAddress(), BLVR_CALLER_FRAME(), {viewport, actor, origin, rotation, fov, fov2, 0, 0});
	return g_fov2(node, viewport, actor, origin, rotation, fov, fov2);
}

void* __fastcall Fov2NearFarHook(void* node, void*, void* viewport, void* actor, const Vector* origin,
                                 const Rotator* rotation, float fov, float fov2, float nearPlane,
                                 float farPlane) {
	NoteScene(kFov2NearFar, _ReturnAddress(), BLVR_CALLER_FRAME(),
	          {viewport, actor, origin, rotation, fov, fov2, nearPlane, farPlane});
	return g_fov2NearFar(node, viewport, actor, origin, rotation, fov, fov2, nearPlane, farPlane);
}

void* __fastcall FovNearFarHook(void* node, void*, void* viewport, void* actor, const Vector* origin,
                                const Rotator* rotation, float fov, float nearPlane, float farPlane) {
	NoteScene(kFovNearFar, _ReturnAddress(), BLVR_CALLER_FRAME(),
	          {viewport, actor, origin, rotation, fov, 0, nearPlane, farPlane});
	return g_fovNearFar(node, viewport, actor, origin, rotation, fov, nearPlane, farPlane);
}

template <typename Fn>
void Install(const game::SiteTable& sites, game::Site site, Fn& original, void* replacement) {
	const char* name = game::kSites[static_cast<UInt32>(site)].name;
	mem::InstallEntryDetour(name, sites.Get(site), game::kSceneNodeEntry, game::kSceneNodeEntryLength,
	                        replacement, reinterpret_cast<void**>(&original));
}

}  // namespace

void InstallSceneProbe(const game::GameImage& image, const game::SiteTable& sites, UInt32 tapeFrames,
                       UInt32 tapeAtSecond) {
	InitializeCriticalSection(&g_lock);
	g_image = image;
	QueryPerformanceFrequency(&g_frequency);
	g_tapeFrames = tapeFrames;
	g_tapeAtTick = GetTickCount() + tapeAtSecond * 1000;
	Install(sites, game::Site::SceneNodeFov, g_fov, reinterpret_cast<void*>(&FovHook));
	Install(sites, game::Site::SceneNodeFov2, g_fov2, reinterpret_cast<void*>(&Fov2Hook));
	Install(sites, game::Site::SceneNodeFov2NearFar, g_fov2NearFar, reinterpret_cast<void*>(&Fov2NearFarHook));
	Install(sites, game::Site::SceneNodeFovNearFar, g_fovNearFar, reinterpret_cast<void*>(&FovNearFarHook));
	mem::InstallTap("RenderView", sites.Get(game::Site::RenderView), game::kRenderViewEntry,
	                sizeof(game::kRenderViewEntry), &RenderViewTap);
	mem::InstallTap("PrepareViewIndexSet", sites.Get(game::Site::PrepareViewIndexSet), game::kPrepareViewSite,
	                sizeof(game::kPrepareViewSite), &PrepareViewTap);
	mem::InstallTap("ViewPoolReset", sites.Get(game::Site::ViewPoolReset), nullptr, game::kViewPoolResetLength,
	                &ViewPoolResetTap);
	mem::InstallTap("RunCommands", sites.Get(game::Site::RunCommands), game::kRunCommandsEntry,
	                sizeof(game::kRunCommandsEntry), &RunCommandsTap);
	render::SetPresentObserver(&NotePresent);
	BLVR_LOG("SceneProbe: on - camera scenes, view steps and presents are counted, nothing is changed");
}

}  // namespace blvr::probe
