#include "platform/Paths.h"

#include <cstdio>

#define WIN32_LEAN_AND_MEAN
#include <windows.h>

namespace blvr::platform {
namespace {
HMODULE g_module = nullptr;
}

void SetPluginModule(void* module) { g_module = static_cast<HMODULE>(module); }

bool PluginFilePath(const char* fileName, char* out, UInt32 capacity) {
	char path[MAX_PATH];
	const DWORD length = GetModuleFileNameA(g_module, path, sizeof(path));
	if (length == 0 || length >= sizeof(path)) {
		return false;
	}
	char* slash = nullptr;
	for (char* p = path; *p != '\0'; ++p) {
		if (*p == '\\' || *p == '/') {
			slash = p;
		}
	}
	if (slash == nullptr) {
		return false;
	}
	slash[1] = '\0';
	return _snprintf_s(out, capacity, _TRUNCATE, "%s%s", path, fileName) > 0;
}

}  // namespace blvr::platform
