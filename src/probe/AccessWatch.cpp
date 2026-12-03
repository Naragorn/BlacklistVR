#include "probe/AccessWatch.h"

#define WIN32_LEAN_AND_MEAN
#include <windows.h>

#include "core/Log.h"
#include "core/Readable.h"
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
DWORD g_endAtTick = 0;  // [Debug] WatchUntilSecond, where g_hasEnd
bool g_hasEnd = false;
bool g_armed = false;
bool g_done = false;
// The places found ([Debug] WatchFind, probe/ValueSearch.h): searched for
// once, as the watch arms, and kept where they hold the numbers of
// WatchFindThen at its second.
SInt32 g_findValues[kSearchValues] = {};
UInt32 g_findCount = 0;
SInt32 g_thenValues[kSearchValues] = {};
UInt32 g_thenCount = 0;
DWORD g_thenAtTick = 0;
SearchResult g_found;
bool g_searched = false;
bool g_narrowed = false;
UInt32 g_armedValue[kWatchSlots] = {};  // each field when the watch was armed
// The game's memory is read into this a piece at a time, each piece with the
// first numbers of the next one. In the plugin's image: the search does not
// find its own copy.
constexpr UInt32 kPiece = 1u << 20;
UInt8 g_piece[kPiece + 4 * kSearchValues];
// The watched thread's only: no other thread gets past the thread check.
// volatile: the handler is entered again from inside itself, by the
// processor - the compiler sees no reader between the two stores and would
// drop the first (it did: the handler then ran into itself until the stack
// was used up, run win-watch-yaw of 21:32).
volatile bool g_inHandler = false;
AccessLedger g_ledger;

using mem::Readable;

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

// Where the numbers of [Debug] WatchFind stand in the game's memory: every
// region that is committed, the process's own (no image, no mapped file),
// readable and writable, except the stack this runs on. Read through
// ReadProcessMemory: another thread may give a region back while it is read,
// and a copy then fails where a plain read would fault.
void Search() {
	const DWORD started = GetTickCount();
	const NT_TIB* stack = reinterpret_cast<const NT_TIB*>(NtCurrentTeb());
	const UInt64 stackLow = reinterpret_cast<UInt32>(stack->StackLimit);
	const UInt64 stackHigh = reinterpret_cast<UInt32>(stack->StackBase);
	SYSTEM_INFO system;
	GetSystemInfo(&system);
	const UInt64 top = reinterpret_cast<UInt32>(system.lpMaximumApplicationAddress);
	const UInt32 tail = 4 * (g_findCount - 1);
	UInt64 at = reinterpret_cast<UInt32>(system.lpMinimumApplicationAddress);
	UInt64 searched = 0;
	while (at < top) {
		MEMORY_BASIC_INFORMATION info;
		if (VirtualQuery(reinterpret_cast<void*>(static_cast<UInt32>(at)), &info, sizeof(info)) == 0) {
			break;
		}
		const UInt64 base = reinterpret_cast<UInt32>(info.BaseAddress);
		const UInt64 end = base + info.RegionSize;
		const bool own = info.State == MEM_COMMIT && info.Type == MEM_PRIVATE &&
		                 (info.Protect & (PAGE_READWRITE | PAGE_EXECUTE_READWRITE)) != 0 && (info.Protect & PAGE_GUARD) == 0;
		if (own && (end <= stackLow || base >= stackHigh)) {
			for (UInt64 piece = base; piece < end; piece += kPiece) {
				const UInt32 size = static_cast<UInt32>(end - piece < kPiece + tail ? end - piece : kPiece + tail);
				SIZE_T read = 0;
				if (ReadProcessMemory(GetCurrentProcess(), reinterpret_cast<const void*>(static_cast<UInt32>(piece)), g_piece, size,
				                      &read) != 0 &&
				    read == size) {
					FindRun(g_piece, size, static_cast<UInt32>(piece), g_findValues, g_findCount, g_found);
					searched += size;
				}
			}
		}
		if (end <= at) {
			break;
		}
		at = end;
	}
	BLVR_LOG("AccessWatch: %u place(s) hold %s, %u kept - %u MB searched in %lu ms", g_found.total, g_settings.watchFind,
	         g_found.kept, static_cast<UInt32>(searched >> 20), GetTickCount() - started);
	for (UInt32 i = 0; i < g_found.kept; ++i) {
		BLVR_LOG("AccessWatch: found%u at %08X", i, g_found.address[i]);
	}
}

// The places found that hold the numbers of WatchFindThen now: read through
// ReadProcessMemory, as the search reads.
void Narrow() {
	KeepPlaces(g_found, [](UInt32 address) {
		UInt8 bytes[4 * kSearchValues];
		SIZE_T read = 0;
		const SIZE_T size = 4 * g_thenCount;
		return ReadProcessMemory(GetCurrentProcess(), reinterpret_cast<const void*>(address), bytes, size, &read) != 0 &&
		       read == size && HoldsRun(bytes, g_thenValues, g_thenCount);
	});
	BLVR_LOG("AccessWatch: %u of the place(s) found hold %s at second %u", g_found.kept, g_settings.watchFindThen,
	         g_settings.watchFindThenSecond);
	for (UInt32 i = 0; i < g_found.kept; ++i) {
		BLVR_LOG("AccessWatch: found%u at %08X", i, g_found.address[i]);
	}
}

// Whether the places found are ready: searched for at the first tick that asks
// for them, and, with WatchFindThen, kept to those that hold its numbers at the
// first tick at or after its second.
bool FoundReady() {
	if (!g_searched) {
		g_searched = true;
		Search();
	}
	if (g_thenCount == 0 || g_narrowed) {
		return true;
	}
	if (GetTickCount() - g_thenAtTick >= 0x80000000u) {
		return false;  // not yet
	}
	g_narrowed = true;
	Narrow();
	return true;
}

// The addresses of the fields asked for, into g_address and g_value. False
// while a holder is not there yet, or the places found are not ready: the next
// tick asks again. A place the search did not keep is left out, as is one that
// cannot be read.
bool Resolve(void* viewport) {
	UInt32 address[kWatchSlots] = {};
	bool asksFound = false;
	for (UInt32 i = 0; i < g_count; ++i) {
		if (g_targets[i].holder == WatchHolder::Found) {
			asksFound = true;
			continue;
		}
		void* holder = HolderOf(g_targets[i].holder, viewport);
		if (holder == nullptr || !Readable(static_cast<UInt8*>(holder) + g_targets[i].offset, 4)) {
			return false;
		}
		address[i] = reinterpret_cast<UInt32>(holder) + g_targets[i].offset;
	}
	if (asksFound && !FoundReady()) {
		return false;
	}
	UInt32 kept = 0;
	for (UInt32 i = 0; i < g_count; ++i) {
		const WatchTarget target = g_targets[i];
		if (target.holder == WatchHolder::Found) {
			if (target.index >= g_found.kept || !Readable(reinterpret_cast<void*>(g_found.address[target.index] + target.offset), 4)) {
				BLVR_LOG("AccessWatch: found%u+%X is not there - left out", target.index, target.offset);
				continue;
			}
			address[i] = g_found.address[target.index] + target.offset;
		}
		g_targets[kept] = target;
		g_address[kept] = address[i];
		g_value[kept] = *reinterpret_cast<const UInt32*>(address[i]);
		++kept;
	}
	g_count = kept;
	return true;
}

void Report() {
	BLVR_LOG("AccessWatch: %u hit(s) in %u tick(s) on the game's thread, %u place(s), %u not kept - an address is the one "
	         "AFTER the instruction; 'changed' counts the hits that left the field with another value",
	         g_ledger.Hits(), g_tick, g_ledger.Used(), g_ledger.Lost());
	for (UInt32 i = 0; i < g_ledger.Used(); ++i) {
		const AccessRow& row = g_ledger.Row(i);
		const WatchTarget& target = g_targets[row.slot];
		char name[16];
		BLVR_LOG("AccessWatch: %s+%X before %08X: %u time(s), changed %u, ticks %u..%u, first as hit %u; the field after it "
		         "%08X (first) %08X (last); called from %08X < %08X < %08X < %08X",
		         TargetName(target, name, sizeof(name)), target.offset, row.where, row.count, row.changes, row.firstTick,
		         row.lastTick, row.order, row.firstValue, row.lastValue, row.callers[0], row.callers[1], row.callers[2],
		         row.callers[3]);
	}
	// What each field was when armed and is now: one that changed without a
	// hit was written where the watch does not see.
	for (UInt32 i = 0; i < g_count; ++i) {
		char name[16];
		const bool readable = Readable(reinterpret_cast<void*>(g_address[i]), 4);
		BLVR_LOG("AccessWatch: %s+%X at %08X: %08X when armed, %s %08X", TargetName(g_targets[i], name, sizeof(name)),
		         g_targets[i].offset, g_address[i], g_armedValue[i], readable ? "now" : "not readable now, last seen",
		         readable ? *reinterpret_cast<const UInt32*>(g_address[i]) : g_value[i]);
	}
}

// At the start of a tick, on the game's thread (game/TickTap.h).
void OnTick(void* viewport) {
	if (g_done || GetTickCount() - g_startAtTick >= 0x80000000u) {
		return;
	}
	if (!g_armed) {
		if (!Resolve(viewport)) {
			return;
		}
		if (g_count == 0) {
			g_done = true;
			BLVR_LOG("AccessWatch: NOT armed - no field to watch");
			return;
		}
		g_thread = GetCurrentThreadId();
		g_ticksLeft = g_settings.watchTicks;
		g_tick = 0;
		for (UInt32 i = 0; i < g_count; ++i) {
			char name[16];
			g_armedValue[i] = g_value[i];
			BLVR_LOG("AccessWatch: arming %s+%X at %08X, value %08X", TargetName(g_targets[i], name, sizeof(name)),
			         g_targets[i].offset, g_address[i], g_value[i]);
		}
		g_armed = true;  // before the registers: a stop must find its handler
		if (!Arm(true)) {
			g_armed = false;
			g_done = true;
			BLVR_LOG("AccessWatch: NOT armed - the thread's debug registers could not be set (error %lu)", GetLastError());
			return;
		}
		BLVR_LOG("AccessWatch: armed for %u tick(s)%s", g_ticksLeft, g_hasEnd ? " or until its last second" : "");
		return;
	}
	++g_tick;
	if (!WatchEndsNow(g_ticksLeft, GetTickCount(), g_endAtTick, g_hasEnd)) {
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
	g_hasEnd = settings.watchUntilSecond != 0;
	g_endAtTick = GetTickCount() + settings.watchUntilSecond * 1000;
	g_findCount = ParseValues(settings.watchFind, g_findValues);
	g_thenCount = ParseValues(settings.watchFindThen, g_thenValues);
	g_thenAtTick = GetTickCount() + settings.watchFindThenSecond * 1000;
	if (g_thenCount != 0 && g_thenCount != g_findCount) {
		BLVR_LOG("AccessWatch: [Debug] WatchFindThen=%s has not as many numbers as WatchFind=%s - every place found stays",
		         settings.watchFindThen, settings.watchFind);
		g_thenCount = 0;
	}
	if (g_count == 0) {
		BLVR_LOG("AccessWatch: [Debug] Watch=%s names no field - off", settings.watch);
		return;
	}
	for (UInt32 i = 0; i < g_count; ++i) {
		if (g_targets[i].holder == WatchHolder::Found && g_findCount == 0) {
			BLVR_LOG("AccessWatch: [Debug] Watch=%s asks for places found, but WatchFind=%s gives no numbers - off", settings.watch,
			         settings.watchFind);
			return;
		}
	}
	if (AddVectoredExceptionHandler(1, &OnException) != nullptr && game::OnTickStart(sites, &OnTick)) {
		BLVR_LOG("AccessWatch: on - %u field(s) (%s) from second %u", g_count, settings.watch, settings.watchAtSecond);
	}
}

}  // namespace blvr::probe
