#include "game/TickTap.h"

#include "core/Hook.h"
#include "core/Log.h"

namespace blvr::game {
namespace {

constexpr UInt32 kMaxCallbacks = 4;
TickCallback g_callbacks[kMaxCallbacks] = {};
UInt32 g_count = 0;
bool g_installed = false;

// esi is the viewport (Fusion Fix Mouse.ixx hooks the same instruction).
void __cdecl Tap(mem::TapContext* context) {
	void* viewport = reinterpret_cast<void*>(context->esi);
	for (UInt32 i = 0; i < g_count; ++i) {
		g_callbacks[i](viewport);
	}
}

}  // namespace

bool OnTickStart(const SiteTable& sites, TickCallback callback) {
	if (!g_installed) {
		if (!mem::InstallTap("InputUpdateKeys", sites.Get(Site::InputUpdateKeys), kInputUpdateKeysSite,
		                     sizeof(kInputUpdateKeysSite), &Tap)) {
			return false;
		}
		g_installed = true;
	}
	if (g_count == kMaxCallbacks) {
		BLVR_LOG("Tick: no room for another tick callback");
		return false;
	}
	g_callbacks[g_count++] = callback;
	return true;
}

}  // namespace blvr::game
