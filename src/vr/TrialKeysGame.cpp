#include "vr/TrialKeysGame.h"

#define WIN32_LEAN_AND_MEAN
#include <windows.h>

#include "core/Log.h"
#include "core/SettingsApi.h"
#include "core/SettingsTable.h"
#include "game/EngineLayout.h"
#include "vr/TrialKeys.h"

namespace blvr::vr {
namespace {

TrialKey g_keys[kMostTrialKeys];
UInt32 g_count = 0;
// Presses heard, by the key's place in g_keys; the input's thread is the
// game's, but the latch costs nothing.
volatile LONG g_pressed[kMostTrialKeys] = {};

}  // namespace

void InstallTrialKeys(const Settings& settings) {
	UInt32 skipped = 0;
	g_count = ParseTrialKeys(settings.trialKeys, g_keys, kMostTrialKeys, &skipped);
	if (g_count == 0 && skipped == 0) {
		return;
	}
	for (UInt32 i = 0; i < g_count; ++i) {
		BLVR_LOG("Trial: the key %02Xh turns %s over ([Debug] TrialKeys)", g_keys[i].key, g_keys[i].id);
	}
	if (skipped != 0) {
		BLVR_LOG("Trial: %u pair(s) of [Debug] TrialKeys=%s left out - a key not known, or no live switch of the settings", skipped,
		         settings.trialKeys);
	}
}

void NoteTrialKey(int key, int action) {
	if (action != game::kInputActionPress) {
		return;
	}
	for (UInt32 i = 0; i < g_count; ++i) {
		if (key == static_cast<int>(g_keys[i].key)) {
			InterlockedExchange(&g_pressed[i], 1);
		}
	}
}

void UpdateTrialKeys(const Settings& settings) {
	for (UInt32 i = 0; i < g_count; ++i) {
		if (InterlockedExchange(&g_pressed[i], 0) == 0) {
			continue;
		}
		const settings::Entry* entry = settings::Find(g_keys[i].id);
		if (entry == nullptr) {
			continue;
		}
		const bool now = settings::FieldOf<bool>(settings, *entry);
		const bool set = settings::SetByPlugin(entry->id, now ? "0" : "1");
		BLVR_LOG(set ? "Trial: the key %02Xh turns %s %s" : "Trial: the key %02Xh was pressed, but %s could not be turned %s", g_keys[i].key,
		         entry->id, now ? "off" : "on");
	}
}

bool TrialKeyFor(const Settings& settings, const char* id) {
	TrialKey keys[kMostTrialKeys];
	const UInt32 count = ParseTrialKeys(settings.trialKeys, keys, kMostTrialKeys);
	return TrialKeyTurns(keys, count, id);
}

}  // namespace blvr::vr
