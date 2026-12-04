#include "core/Log.h"

#include <cstdarg>
#include <cstdio>

#define WIN32_LEAN_AND_MEAN
#include <windows.h>

#include "core/Types.h"

namespace blvr::log {
namespace {

HANDLE g_file = INVALID_HANDLE_VALUE;
CRITICAL_SECTION g_lock;
bool g_lockReady = false;
LARGE_INTEGER g_start = {};
LARGE_INTEGER g_frequency = {};

constexpr UInt32 kLineBufferSize = 1024;

// The folder of the game's executable, with a trailing backslash.
bool GameFolder(char* out, UInt32 capacity) {
	const DWORD length = GetModuleFileNameA(nullptr, out, capacity);
	if (length == 0 || length >= capacity) {
		return false;
	}
	char* slash = nullptr;
	for (char* p = out; *p != '\0'; ++p) {
		if (*p == '\\' || *p == '/') {
			slash = p;
		}
	}
	if (slash == nullptr) {
		return false;
	}
	slash[1] = '\0';
	return true;
}

}  // namespace

void Open(const char* fileName) {
	if (!g_lockReady) {
		InitializeCriticalSection(&g_lock);
		g_lockReady = true;
	}
	QueryPerformanceFrequency(&g_frequency);
	QueryPerformanceCounter(&g_start);

	char path[MAX_PATH * 2];
	if (!GameFolder(path, MAX_PATH)) {
		return;
	}
	strncat_s(path, sizeof(path), fileName, _TRUNCATE);

	char previous[MAX_PATH * 2 + 8];
	_snprintf_s(previous, sizeof(previous), _TRUNCATE, "%s.prev", path);
	MoveFileExA(path, previous, MOVEFILE_REPLACE_EXISTING);

	g_file = CreateFileA(path, GENERIC_WRITE, FILE_SHARE_READ, nullptr, CREATE_ALWAYS,
	                     FILE_ATTRIBUTE_NORMAL, nullptr);
}

void Close() {
	if (g_file != INVALID_HANDLE_VALUE) {
		CloseHandle(g_file);
		g_file = INVALID_HANDLE_VALUE;
	}
}

double Seconds() {
	LARGE_INTEGER now = {};
	QueryPerformanceCounter(&now);
	return g_frequency.QuadPart != 0
		? static_cast<double>(now.QuadPart - g_start.QuadPart) / static_cast<double>(g_frequency.QuadPart)
		: 0.0;
}

void Write(const char* format, ...) {
	char line[kLineBufferSize];

	const double seconds = Seconds();
	int prefix = _snprintf_s(line, 32, _TRUNCATE, "[%9.3f] ", seconds);
	if (prefix < 0) {
		prefix = 0;
	}

	va_list args;
	va_start(args, format);
	int length = _vsnprintf_s(line + prefix, kLineBufferSize - 2 - prefix, _TRUNCATE, format, args);
	va_end(args);
	if (length < 0) {
		length = static_cast<int>(kLineBufferSize) - 3 - prefix;
	}
	length += prefix;
	line[length] = '\r';
	line[length + 1] = '\n';
	line[length + 2] = '\0';

	if (g_lockReady) {
		EnterCriticalSection(&g_lock);
	}
	OutputDebugStringA(line);
	if (g_file != INVALID_HANDLE_VALUE) {
		DWORD written = 0;
		WriteFile(g_file, line, static_cast<DWORD>(length) + 2, &written, nullptr);
	}
	if (g_lockReady) {
		LeaveCriticalSection(&g_lock);
	}
}

}  // namespace blvr::log
