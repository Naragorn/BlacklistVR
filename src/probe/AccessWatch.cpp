#include "probe/AccessWatch.h"

#define WIN32_LEAN_AND_MEAN
#include <windows.h>

#include "core/Log.h"
#include "core/StackWalk.h"
#include "game/EngineLayout.h"
#include "game/TickTap.h"
#include "probe/AccessLedger.h"

namespace blvr::probe {
namespace {

using game::Field;
using GetActorCameraFn = void*(__thiscall*)(void* actor);

// What a 32-bit process sees for a stop of the debug registers, and what
// the 64-bit side calls the same stop.
constexpr DWORD kSingleStep = 0x80000004u;
constexpr DWORD kWow64SingleStep = 0x4000001Eu;

GetActorCameraFn g_getActorCamera = nullptr;
void* (*g_figure)() = nullptr;
Settings g_settings;
DWORD g_startAtTick = 0;
DWORD g_thread = 0;
WatchTarget g_targets[kWatchSlots];
UInt32 g_count = 0;
UInt32 g_address[kWatchSlots] = {};
UInt32 g_value[kWatchSlots] = {};  // each field at its slot's last stop
UInt32 g_tick = 0;                 // ticks since the watch was armed
UInt32 g_ticksLeft = 0;
bool g_armed = false;
bool g_done = false;
// The watched thread's only: no other thread gets past the thread check.
// volatile: the handler is entered again from inside itself, by the
// processor - the compiler sees no reader between the two stores and would
// drop the first (it did: the handler then ran into itself until the stack
// was used up, run win-watch-yaw of 21:32).
volatile bool g_inHandler = false;
AccessLedger g_ledger;

bool Readable(const void* address, UInt32 size) {
	MEMORY_BASIC_INFORMATION info;
	if (address == nullptr || VirtualQuery(address, &info, sizeof(info)) == 0 || info.State != MEM_COMMIT ||
	    (info.Protect & (PAGE_NOACCESS | PAGE_GUARD)) != 0) {
		return false;
	}
	const UInt32 end = reinterpret_cast<UInt32>(info.BaseAddress) + static_cast<UInt32>(info.RegionSize);
	return end - reinterpret_cast<UInt32>(address) >= size;
}

// A stop of the watch, on the watched thread: who it was goes into the
// table, and the thread runs on. Nothing here may allocate or log.
LONG CALLBACK OnException(EXCEPTION_POINTERS* info) {
	const DWORD code = info->ExceptionRecord->ExceptionCode;
	if ((code != kSingleStep && code != kWow64SingleStep) || !g_armed || GetCurrentThreadId() != g_thread) {
		return EXCEPTION_CONTINUE_SEARCH;
	}
	CONTEXT* context = info->ContextRecord;
	if (g_inHandler) {
		// The handler's own look at the field (below) stops the thread too.
		context->Dr6 = 0;
		return EXCEPTION_CONTINUE_EXECUTION;
	}
	g_inHandler = true;
	// A stop while the watch is armed is the watch's, whatever the status
	// register says - the game would end on a stop nobody takes. One that
	// names no slot is not kept.
	const SInt32 slot = SlotOfHit(context->Dr6);
	if (slot >= 0 && static_cast<UInt32>(slot) < g_count) {
		const NT_TIB* stack = reinterpret_cast<const NT_TIB*>(NtCurrentTeb());
		UInt32 callers[kAccessCallers] = {};
		mem::WalkFrames(context->Ebp, reinterpret_cast<UInt32>(stack->StackLimit),
		                reinterpret_cast<UInt32>(stack->StackBase), callers, kAccessCallers);
		const UInt32 value = *reinterpret_cast<const UInt32*>(g_address[slot]);
		g_ledger.Record(static_cast<UInt32>(slot), context->Eip, value != g_value[slot], value, g_tick, callers);
		g_value[slot] = value;
	}
	g_inHandler = false;
	context->Dr6 = 0;
	return EXCEPTION_CONTINUE_EXECUTION;
}

struct ArmRequest {
	HANDLE thread;
	bool arm;
	bool ok;
};

// A thread's debug registers are set from another thread, with the thread
// stopped: this one, for the game's.
DWORD WINAPI ArmFromBeside(void* parameter) {
	auto* request = static_cast<ArmRequest*>(parameter);
	if (SuspendThread(request->thread) == static_cast<DWORD>(-1)) {
		return 0;
	}
	CONTEXT context = {};
	context.ContextFlags = CONTEXT_DEBUG_REGISTERS;
	if (GetThreadContext(request->thread, &context)) {
		context.Dr0 = request->arm ? g_address[0] : 0;
		context.Dr1 = request->arm ? g_address[1] : 0;
		context.Dr2 = request->arm ? g_address[2] : 0;
		context.Dr3 = request->arm ? g_address[3] : 0;
		context.Dr6 = 0;
		context.Dr7 = request->arm ? WatchControl(g_count) : 0;
		request->ok = SetThreadContext(request->thread, &context) != 0;
	}
	ResumeThread(request->thread);
	return 0;
}

bool Arm(bool arm) {
	ArmRequest request = {};
	request.arm = arm;
	if (!DuplicateHandle(GetCurrentProcess(), GetCurrentThread(), GetCurrentProcess(), &request.thread, 0, FALSE,
	                     DUPLICATE_SAME_ACCESS)) {
		return false;
	}
	HANDLE helper = CreateThread(nullptr, 0, &ArmFromBeside, &request, 0, nullptr);
	if (helper != nullptr) {
		WaitForSingleObject(helper, INFINITE);
		CloseHandle(helper);
	}
	CloseHandle(request.thread);
	return request.ok;
}

void* HolderOf(WatchHolder which, void* viewport) {
	void* controller = Field<void*>(viewport, game::kViewportActor);
	if (which == WatchHolder::Figure) {
		return g_figure != nullptr ? g_figure() : nullptr;
	}
	if (controller == nullptr || which == WatchHolder::Controller) {
		return controller;
	}
	void* actor = g_getActorCamera(controller);
	if (actor == nullptr || which == WatchHolder::Actor) {
		return actor;
	}
	if (!Readable(actor, game::kCameraActorObject + 4)) {
		return nullptr;
	}
	void* camera = Field<void*>(actor, game::kCameraActorObject);
	return camera != nullptr && Readable(camera, game::kCameraObjectSize) && Field<void*>(camera, game::kCameraOwner) == actor
	           ? camera
	           : nullptr;
}

void Report() {
	BLVR_LOG("AccessWatch: %u hit(s) in %u tick(s) on the game's thread, %u place(s), %u not kept - an address is the one "
	         "AFTER the instruction; 'changed' counts the hits that left the field with another value",
	         g_ledger.Hits(), g_tick, g_ledger.Used(), g_ledger.Lost());
	for (UInt32 i = 0; i < g_ledger.Used(); ++i) {
		const AccessRow& row = g_ledger.Row(i);
		const WatchTarget& target = g_targets[row.slot];
		BLVR_LOG("AccessWatch: %s+%X before %08X: %u time(s), changed %u, ticks %u..%u, first as hit %u; the field after it "
		         "%08X (first) %08X (last); called from %08X < %08X < %08X < %08X",
		         HolderName(target.holder), target.offset, row.where, row.count, row.changes, row.firstTick, row.lastTick,
		         row.order, row.firstValue, row.lastValue, row.callers[0], row.callers[1], row.callers[2], row.callers[3]);
	}
}

// At the start of a tick, on the game's thread (game/TickTap.h).
void OnTick(void* viewport) {
	if (g_done || GetTickCount() - g_startAtTick >= 0x80000000u) {
		return;
	}
	if (!g_armed) {
		for (UInt32 i = 0; i < g_count; ++i) {
			void* holder = HolderOf(g_targets[i].holder, viewport);
			if (holder == nullptr || !Readable(static_cast<UInt8*>(holder) + g_targets[i].offset, 4)) {
				return;  // not all there yet: the next tick asks again
			}
			g_address[i] = reinterpret_cast<UInt32>(holder) + g_targets[i].offset;
			g_value[i] = *reinterpret_cast<const UInt32*>(g_address[i]);
		}
		g_thread = GetCurrentThreadId();
		g_ticksLeft = g_settings.watchTicks;
		g_tick = 0;
		for (UInt32 i = 0; i < g_count; ++i) {
			BLVR_LOG("AccessWatch: arming %s+%X at %08X, value %08X", HolderName(g_targets[i].holder), g_targets[i].offset,
			         g_address[i], g_value[i]);
		}
		g_armed = true;  // before the registers: a stop must find its handler
		if (!Arm(true)) {
			g_armed = false;
			g_done = true;
			BLVR_LOG("AccessWatch: NOT armed - the thread's debug registers could not be set (error %lu)", GetLastError());
			return;
		}
		BLVR_LOG("AccessWatch: armed for %u tick(s)", g_ticksLeft);
		return;
	}
	++g_tick;
	if (g_ticksLeft != 0 && --g_ticksLeft != 0) {
		return;
	}
	Arm(false);
	g_armed = false;
	g_done = true;
	Report();
}

}  // namespace

void InstallAccessWatch(const game::SiteTable& sites, const Settings& settings, void* (*figure)()) {
	g_settings = settings;
	g_figure = figure;
	g_count = ParseWatch(settings.watch, g_targets);
	g_getActorCamera = reinterpret_cast<GetActorCameraFn>(sites.Get(game::Site::GetActorCamera));
	g_startAtTick = GetTickCount() + settings.watchAtSecond * 1000;
	if (g_count == 0) {
		BLVR_LOG("AccessWatch: [Debug] Watch=%s names no field - off", settings.watch);
		return;
	}
	if (AddVectoredExceptionHandler(1, &OnException) != nullptr && game::OnTickStart(sites, &OnTick)) {
		BLVR_LOG("AccessWatch: on - %u field(s) (%s) from second %u", g_count, settings.watch, settings.watchAtSecond);
	}
}

}  // namespace blvr::probe
