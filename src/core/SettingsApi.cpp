#include "core/SettingsApi.h"

#include <cstring>

#define WIN32_LEAN_AND_MEAN
#include <windows.h>

#include "core/AsiSettings.h"
#include "core/Log.h"
#include "core/SettingsTable.h"
#include "platform/Paths.h"

namespace blvr::settings {
namespace {

// Calls may come from any thread (SPEC.md, "Rules"): one at a time.
CRITICAL_SECTION g_lock;
bool g_serving = false;
Settings g_now;          // the settings as they are
bool g_changed = false;  // since the game's thread last took them
LONG g_recenterAsked = 0;

struct Subscriber {
	AsiSettingsChanged callback = nullptr;
	void* context = nullptr;
	int token = 0;
};
constexpr int kSubscribers = 8;
Subscriber g_subscribers[kSubscribers];
int g_nextToken = 1;

struct Locked {
	Locked() { EnterCriticalSection(&g_lock); }
	~Locked() { LeaveCriticalSection(&g_lock); }
};

// Tells every subscriber, outside the lock: a callback may ask for values.
void Notify(const char* id) {
	Subscriber told[kSubscribers];
	{
		const Locked lock;
		std::memcpy(told, g_subscribers, sizeof(told));
	}
	for (const Subscriber& subscriber : told) {
		if (subscriber.callback != nullptr) {
			subscriber.callback(subscriber.context, id);
		}
	}
}

// The setting's line of BlacklistVR.ini gets the value; every other line
// stays (the specification's "updating in place").
bool Store(const Entry& entry, const char* value) {
	char path[MAX_PATH];
	const char* dot = std::strchr(entry.id, '.');
	if (dot == nullptr || !platform::PluginFilePath("BlacklistVR.ini", path, sizeof(path))) {
		return false;
	}
	char section[32];
	strncpy_s(section, entry.id, static_cast<size_t>(dot - entry.id));
	return WritePrivateProfileStringA(section, dot + 1, value, path) != 0;
}

int32_t __cdecl ApiGet(const char* id, char* value, uint32_t valueSize) {
	const Entry* entry = Find(id);
	if (entry == nullptr) {
		return kUnknownId;
	}
	const Locked lock;
	return Get(g_now, *entry, value, valueSize);
}

int32_t __cdecl ApiSet(const char* id, const char* value) {
	const Entry* entry = Find(id);
	if (entry == nullptr) {
		return kUnknownId;
	}
	char stored[160] = "";
	{
		const Locked lock;
		Settings next = g_now;
		const int answer = Set(next, *entry, value);
		if (answer != kOk) {
			return answer;
		}
		Get(next, *entry, stored, sizeof(stored));
		if (!Store(*entry, stored)) {
			BLVR_LOG("Settings: %s=%s could not be written to BlacklistVR.ini (error %lu) - not taken", entry->id, stored,
			         GetLastError());
			return kInternal;
		}
		g_now = next;
		g_changed = true;
	}
	BLVR_LOG("Settings: %s set to %s%s", entry->id, stored, entry->live ? "" : " - in effect at the game's next start");
	Notify(entry->id);
	return kOk;
}

int32_t __cdecl ApiInvoke(const char* id) {
	const Entry* entry = Find(id);
	if (entry == nullptr) {
		return kUnknownId;
	}
	if (entry->kind != Kind::Action) {
		return kUnsupported;
	}
	// The one action there is: recenter (taken by the game's thread).
	InterlockedExchange(&g_recenterAsked, 1);
	return kOk;
}

int32_t __cdecl ApiSubscribe(AsiSettingsChanged callback, void* context) {
	if (callback == nullptr) {
		return kInvalidValue;
	}
	const Locked lock;
	for (Subscriber& subscriber : g_subscribers) {
		if (subscriber.callback == nullptr) {
			subscriber.callback = callback;
			subscriber.context = context;
			subscriber.token = g_nextToken++;
			return subscriber.token;
		}
	}
	return kInternal;
}

int32_t __cdecl ApiUnsubscribe(int32_t token) {
	const Locked lock;
	for (Subscriber& subscriber : g_subscribers) {
		if (subscriber.callback != nullptr && subscriber.token == token) {
			subscriber = Subscriber{};
			return kOk;
		}
	}
	return kInvalidValue;
}

// The file read again, after an editor changed it: every setting whose value
// is another now is told to the subscribers.
int32_t __cdecl ApiReload() {
	Settings read;
	LoadSettings(read);
	bool differs[kEntryCount] = {};
	{
		const Locked lock;
		for (UInt32 i = 0; i < kEntryCount; ++i) {
			char before[160] = "", after[160] = "";
			if (kEntries[i].kind != Kind::Action) {
				Get(g_now, kEntries[i], before, sizeof(before));
				Get(read, kEntries[i], after, sizeof(after));
				differs[i] = std::strcmp(before, after) != 0;
			}
		}
		g_now = read;
		g_changed = true;
	}
	for (UInt32 i = 0; i < kEntryCount; ++i) {
		if (differs[i]) {
			Notify(kEntries[i].id);
		}
	}
	return kOk;
}

int32_t __cdecl ApiGetState(const char* id, char* reason, uint32_t reasonSize) {
	if (reason != nullptr && reasonSize != 0) {
		reason[0] = '\0';
	}
	return Find(id) != nullptr ? 0 : kUnknownId;
}

const AsiSettingsApi g_api = {
	sizeof(AsiSettingsApi), kInterfaceVersion, "BlacklistVR", &ApiGet,   &ApiSet, nullptr,
	&ApiInvoke,             &ApiSubscribe,     &ApiUnsubscribe, &ApiReload, &ApiGetState,
};

}  // namespace

void Serve(const Settings& loaded) {
	if (!g_serving) {
		InitializeCriticalSection(&g_lock);
	}
	const Locked lock;
	g_now = loaded;
	g_serving = true;
}

bool TakeChange(Settings& out) {
	if (!g_serving) {
		return false;
	}
	const Locked lock;
	if (!g_changed) {
		return false;
	}
	g_changed = false;
	CopyLive(g_now, out);
	return true;
}

bool TakeRecenterAsked() { return InterlockedExchange(&g_recenterAsked, 0) != 0; }

bool SetByPlugin(const char* id, const char* value) { return g_serving && ApiSet(id, value) == kOk; }

}  // namespace blvr::settings

// The export a menu host looks for in every loaded module. The same table
// whatever version the caller was built with (SPEC.md, "Versions of the
// table").
extern "C" __declspec(dllexport) const blvr::settings::AsiSettingsApi* __cdecl AsiSettings_GetApi(uint32_t) {
	return blvr::settings::g_serving ? &blvr::settings::g_api : nullptr;
}
