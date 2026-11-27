// xinput1_3.dll for the harness: a gamepad that is not there, played from a
// script. The game imports XInput by ordinal (2 GetState, 3 SetState, 4
// GetCapabilities - read in the import table of both executables); put
// beside the game's executable, this file is the one Windows loads.
//
// Pad 0 is connected and does what xinput_mock_pad.txt (beside this file,
// PadScript.h) says; the other pads are not connected. What the game asks
// goes to xinput_mock.log, beside this file too.
//
// Never part of a release, never in the player's game: the harness copies it
// into its own copy of the game for a run with --pad.

#include <cstdarg>
#include <cstdio>

#define WIN32_LEAN_AND_MEAN
#include <windows.h>

#include "PadScript.h"

namespace {

using namespace blvr;
using namespace blvr::mock;

// XInput's own structures (XInput.h), written out so that no SDK header
// decides which XInput version this file is.
#pragma pack(push, 1)
struct Gamepad {
	WORD buttons;
	BYTE leftTrigger, rightTrigger;
	SHORT leftX, leftY, rightX, rightY;
};
#pragma pack(pop)
struct State {
	DWORD packet;
	Gamepad pad;
};
struct Vibration {
	WORD left, right;
};
struct Capabilities {
	BYTE type, subType;
	WORD flags;
	Gamepad pad;
	Vibration vibration;
};
static_assert(sizeof(Gamepad) == 12 && sizeof(State) == 16 && sizeof(Capabilities) == 20, "XInput's structures");

constexpr DWORD kNotConnected = 1167;  // ERROR_DEVICE_NOT_CONNECTED

HMODULE g_module = nullptr;
PadScript g_script;
DWORD g_start = 0;
DWORD g_packet = 0;
PadReport g_last;
LONG g_asked = 0;
CRITICAL_SECTION g_lock;

bool BesideMe(const char* name, char* out, DWORD capacity) {
	const DWORD length = GetModuleFileNameA(g_module, out, capacity);
	if (length == 0 || length >= capacity) {
		return false;
	}
	char* slash = out + length;
	while (slash > out && slash[-1] != '\\' && slash[-1] != '/') --slash;
	return static_cast<DWORD>(slash - out) + lstrlenA(name) + 1 <= capacity && lstrcpyA(slash, name) != nullptr;
}

void Log(const char* format, ...) {
	char path[MAX_PATH];
	if (!BesideMe("xinput_mock.log", path, sizeof(path))) {
		return;
	}
	FILE* file = nullptr;
	if (fopen_s(&file, path, "a") != 0 || file == nullptr) {
		return;
	}
	std::fprintf(file, "[%9.3f] ", (GetTickCount() - g_start) / 1000.0);
	va_list arguments;
	va_start(arguments, format);
	std::vfprintf(file, format, arguments);
	va_end(arguments);
	std::fputc('\n', file);
	std::fclose(file);
}

void LoadScript() {
	char path[MAX_PATH];
	static char text[16384];
	DWORD read = 0;
	if (BesideMe("xinput_mock_pad.txt", path, sizeof(path))) {
		const HANDLE file = CreateFileA(path, GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING, 0, nullptr);
		if (file != INVALID_HANDLE_VALUE) {
			ReadFile(file, text, sizeof(text) - 1, &read, nullptr);
			CloseHandle(file);
		}
	}
	text[read] = 0;
	g_script = ParsePadScript(text);
	Log("the stand-in gamepad: %u key(s) in the script, %u line(s) malformed, %u dropped", g_script.count,
	    g_script.malformed, g_script.dropped);
}

}  // namespace

extern "C" {

DWORD WINAPI MockGetState(DWORD user, State* state) {
	if (user != 0 || state == nullptr) {
		return kNotConnected;
	}
	EnterCriticalSection(&g_lock);
	const float seconds = (GetTickCount() - g_start) / 1000.0f;
	const PadReport report = ToReport(PadKeyAt(g_script, seconds));
	if (!SameReport(report, g_last)) {
		g_last = report;
		++g_packet;
		Log("the pad is now: sticks (%d %d) (%d %d), triggers %u %u, buttons %04X", report.leftX, report.leftY, report.rightX,
		    report.rightY, report.leftTrigger, report.rightTrigger, report.buttons);
	}
	if (++g_asked == 1) {
		Log("the game asks for the pad's state (thread %lu)", GetCurrentThreadId());
	}
	state->packet = g_packet;
	state->pad = {report.buttons, report.leftTrigger, report.rightTrigger, report.leftX, report.leftY, report.rightX,
	              report.rightY};
	LeaveCriticalSection(&g_lock);
	return 0;
}

DWORD WINAPI MockSetState(DWORD user, Vibration*) { return user == 0 ? 0 : kNotConnected; }

DWORD WINAPI MockGetCapabilities(DWORD user, DWORD, Capabilities* capabilities) {
	if (user != 0 || capabilities == nullptr) {
		return kNotConnected;
	}
	*capabilities = {};
	capabilities->type = 1;     // XINPUT_DEVTYPE_GAMEPAD
	capabilities->subType = 1;  // XINPUT_DEVSUBTYPE_GAMEPAD
	capabilities->pad = {0xF3FF, 255, 255, 32767, 32767, 32767, 32767};
	capabilities->vibration = {65535, 65535};
	return 0;
}

void WINAPI MockEnable(BOOL) {}

}  // extern "C"

BOOL APIENTRY DllMain(HMODULE module, DWORD reason, LPVOID) {
	if (reason == DLL_PROCESS_ATTACH) {
		DisableThreadLibraryCalls(module);
		g_module = module;
		g_start = GetTickCount();
		InitializeCriticalSection(&g_lock);
		LoadScript();
	}
	return TRUE;
}
