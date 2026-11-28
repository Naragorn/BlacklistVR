#include "platform/GameStart.h"

#define WIN32_LEAN_AND_MEAN
#include <windows.h>

#include "core/Log.h"
#include "core/StartThunk.h"
#include "platform/ImportHook.h"

namespace blvr::platform {
namespace {

// What waits for the game's next step, and whether the thunks are in the
// slots for it.
constexpr UInt32 kWaiting = 4;
void (*g_waiting[kWaiting])() = {};
LONG g_waitingCount = 0;
LONG g_armed = 0;
bool g_started = false;
void (*g_start)() = nullptr;

// Functions of kernel32 the game calls from its first step on, and often.
// Several, in case the loader or another plugin has one of the slots for
// itself while the plugins are loaded.
struct Watched {
	const char* function;
	void** slot = nullptr;
	void* original = nullptr;
	UInt8* thunk = nullptr;
};
Watched g_watched[] = {{"EnterCriticalSection"}, {"HeapAlloc"}, {"TlsGetValue"}, {"GetCurrentThreadId"},
                       {"GetLastError"},         {"QueryPerformanceCounter"}, {"GetTickCount"}};
UInt8* g_page = nullptr;

bool WriteSlot(void** slot, void* value) {
	DWORD before = 0;
	if (!VirtualProtect(slot, sizeof(void*), PAGE_READWRITE, &before)) {
		return false;
	}
	*slot = value;
	VirtualProtect(slot, sizeof(void*), before, &before);
	return true;
}

void __cdecl Fire() {
	if (InterlockedCompareExchange(&g_armed, 0, 1) != 1) {
		return;
	}
	// One of the watched functions is GetLastError itself: what the game is
	// about to ask stays what it was.
	const DWORD lastError = GetLastError();
	// The slots get back what they held. One that somebody else has pointed
	// elsewhere since keeps that: the thunk it may go on to stays where it is.
	for (Watched& watched : g_watched) {
		if (watched.slot != nullptr && *watched.slot == watched.thunk) {
			WriteSlot(watched.slot, watched.original);
		}
		watched.slot = nullptr;
	}
	const LONG count = InterlockedExchange(&g_waitingCount, 0);
	for (LONG i = 0; i < count; ++i) {
		g_waiting[i]();
	}
	SetLastError(lastError);
}

// Points the watched slots at their thunks. The number of slots that have
// one now.
UInt32 Arm() {
	if (g_page == nullptr) {
		g_page = static_cast<UInt8*>(VirtualAlloc(nullptr, 4096, MEM_COMMIT | MEM_RESERVE, PAGE_EXECUTE_READWRITE));
	}
	UInt32 planted = 0;
	InterlockedExchange(&g_armed, 1);
	for (UInt32 i = 0; g_page != nullptr && i < sizeof(g_watched) / sizeof(g_watched[0]); ++i) {
		Watched& watched = g_watched[i];
		void** slot = FindImportSlot("kernel32.dll", watched.function);
		if (slot == nullptr) {
			continue;
		}
		UInt8* thunk = g_page + i * 16;
		if (*slot == thunk) {
			++planted;  // still there from the wait before
			continue;
		}
		watched.original = *slot;
		mem::BuildStartThunk(thunk, reinterpret_cast<UInt32>(thunk), reinterpret_cast<UInt32>(&Fire),
		                     reinterpret_cast<UInt32>(&watched.original));
		watched.thunk = thunk;
		watched.slot = slot;
		if (WriteSlot(slot, thunk)) {
			++planted;
		} else {
			watched.slot = nullptr;
		}
	}
	return planted;
}

void RunStart() {
	if (g_started) {
		return;
	}
	g_started = true;
	BLVR_LOG("Start: the game's own first step (thread %lu) - the hooks go in now", GetCurrentThreadId());
	if (g_start != nullptr) {
		g_start();
	}
}

}  // namespace

void AtNextGameStep(void (*step)()) {
	const LONG index = InterlockedIncrement(&g_waitingCount) - 1;
	if (index >= static_cast<LONG>(kWaiting)) {
		InterlockedDecrement(&g_waitingCount);
		step();
		return;
	}
	g_waiting[index] = step;
	if (Arm() == 0) {
		// No import of the game's to wait on: now.
		Fire();
	}
}

void AtGameStart(void (*start)()) {
	g_start = start;
	AtNextGameStep(&RunStart);
	if (g_started) {
		BLVR_LOG("Start: no import of the game's to wait on - the hooks went in while the plugin was loaded");
		return;
	}
	BLVR_LOG("Start: the hooks wait for the game's own first step - other plugins find the game's code as it is");
}

void EnsureGameStarted() {
	Fire();
	RunStart();
}

}  // namespace blvr::platform
