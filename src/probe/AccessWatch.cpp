#include "probe/AccessWatch.h"

#include <cstring>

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
Settings g_settings;
DWORD g_startAtTick = 0;
DWORD g_thread = 0;
UInt32 g_address = 0;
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
	// register says: one without a slot in it is kept as "neither", with the
	// register as its value - the game would end on a stop nobody takes.
	const AccessKind kind = KindOfHit(context->Dr6);
	const NT_TIB* stack = reinterpret_cast<const NT_TIB*>(NtCurrentTeb());
	UInt32 callers[kAccessCallers] = {};
	mem::WalkFrames(context->Ebp, reinterpret_cast<UInt32>(stack->StackLimit), reinterpret_cast<UInt32>(stack->StackBase),
	                callers, kAccessCallers);
	g_ledger.Record(context->Eip, kind, kind == AccessKind::None ? context->Dr6 : *reinterpret_cast<const UInt32*>(g_address),
	                callers);
	g_inHandler = false;
	context->Dr6 = 0;
	return EXCEPTION_CONTINUE_EXECUTION;
}

struct ArmRequest {
	HANDLE thread;
	UInt32 address;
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
		context.Dr0 = request->arm ? request->address : 0;
		context.Dr1 = request->arm ? request->address : 0;
		context.Dr6 = 0;
		context.Dr7 = request->arm ? kWatchControl : 0;
		request->ok = SetThreadContext(request->thread, &context) != 0;
	}
	ResumeThread(request->thread);
	return 0;
}

bool Arm(UInt32 address, bool arm) {
	ArmRequest request = {};
	request.address = address;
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

void* Holder(void* viewport) {
	void* controller = Field<void*>(viewport, game::kViewportActor);
	if (controller == nullptr || std::strcmp(g_settings.watchHolder, "controller") == 0) {
		return controller;
	}
	void* actor = g_getActorCamera(controller);
	if (actor == nullptr || std::strcmp(g_settings.watchHolder, "actor") == 0) {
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
	BLVR_LOG("AccessWatch: %u hit(s) at %08X (%s+%s) on the game's thread, %u place(s), %u not kept - the address is the one "
	         "AFTER the instruction",
	         g_ledger.Hits(), g_address, g_settings.watchHolder, g_settings.watchOffset, g_ledger.Used(), g_ledger.Lost());
	for (UInt32 i = 0; i < g_ledger.Used(); ++i) {
		const AccessRow& row = g_ledger.Row(i);
		BLVR_LOG("AccessWatch: %s before %08X, %u time(s), first as hit %u; the field after it %08X (first) %08X (last); "
		         "called from %08X < %08X < %08X < %08X",
		         row.kind == AccessKind::Write ? "WRITE" : row.kind == AccessKind::Read ? "read " : "neither (the value is the status register)",
		         row.where, row.count, row.order, row.firstValue,
		         row.lastValue, row.callers[0], row.callers[1], row.callers[2], row.callers[3]);
	}
}

// At the start of a tick, on the game's thread (game/TickTap.h).
void OnTick(void* viewport) {
	if (g_done || GetTickCount() - g_startAtTick >= 0x80000000u) {
		return;
	}
	if (!g_armed) {
		void* holder = Holder(viewport);
		const UInt32 offset = HexValue(g_settings.watchOffset);
		if (holder == nullptr || !Readable(static_cast<UInt8*>(holder) + offset, 4)) {
			return;  // no player's camera yet: the next tick asks again
		}
		g_address = reinterpret_cast<UInt32>(holder) + offset;
		g_thread = GetCurrentThreadId();
		g_ticksLeft = g_settings.watchTicks;
		BLVR_LOG("AccessWatch: arming at %08X (%s %p + %s), value %08X, for %u tick(s)", g_address, g_settings.watchHolder,
		         holder, g_settings.watchOffset, *reinterpret_cast<const UInt32*>(g_address), g_ticksLeft);
		g_armed = true;  // before the registers: a stop must find its handler
		if (!Arm(g_address, true)) {
			g_armed = false;
			g_done = true;
			BLVR_LOG("AccessWatch: NOT armed - the thread's debug registers could not be set (error %lu)", GetLastError());
			return;
		}
		BLVR_LOG("AccessWatch: armed");
		return;
	}
	if (g_ticksLeft != 0 && --g_ticksLeft != 0) {
		return;
	}
	Arm(0, false);
	g_armed = false;
	g_done = true;
	Report();
}

}  // namespace

void InstallAccessWatch(const game::SiteTable& sites, const Settings& settings) {
	g_settings = settings;
	g_getActorCamera = reinterpret_cast<GetActorCameraFn>(sites.Get(game::Site::GetActorCamera));
	g_startAtTick = GetTickCount() + settings.watchAtSecond * 1000;
	if (AddVectoredExceptionHandler(1, &OnException) != nullptr && game::OnTickStart(sites, &OnTick)) {
		BLVR_LOG("AccessWatch: on - %s+%s from second %u", settings.watchHolder, settings.watchOffset, settings.watchAtSecond);
	}
}

}  // namespace blvr::probe
