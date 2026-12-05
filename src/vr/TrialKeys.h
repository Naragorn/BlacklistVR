#pragma once

#include <cstring>

#include "core/KeyNames.h"
#include "core/SettingsTable.h"
#include "core/Types.h"

namespace blvr::vr {

// Keys that turn a trial's switch over in a run, to see the same spot with it
// and without it ([Debug] TrialKeys, "F5:VR.FigureTorso,F6:VR.FigureBody").
// The caller (vr/TrialKeysGame.cpp) sets the switch the way the key for first
// person does: through the plugin's settings, so the value is one and the
// same everywhere and is kept in BlacklistVR.ini. Only a switch the settings
// table has as one that shows at once (a live Bool) can be a trial's.
//
// Pure; tests/TrialKeysTest.cpp.

constexpr UInt32 kMostTrialKeys = 8;
constexpr UInt32 kTrialIdLength = 32;

struct TrialKey {
	UInt32 key = 0;
	char id[kTrialIdLength] = "";
};

// Whether a setting can be turned over by a key: a live Bool of the table.
inline bool TrialSwitchUsable(const char* id) {
	const settings::Entry* entry = settings::Find(id);
	return entry != nullptr && entry->kind == settings::Kind::Bool && entry->live;
}

// The "key:id" pairs of the text, split by commas; a pair whose key is not
// known or whose id is no usable switch is left out and counted in `skipped`.
// Spaces around a part are not allowed for: the file has none.
inline UInt32 ParseTrialKeys(const char* text, TrialKey* out, UInt32 most, UInt32* skipped = nullptr) {
	UInt32 count = 0, left = 0;
	const char* part = text;
	while (part != nullptr && *part != '\0') {
		const char* end = std::strchr(part, ',');
		const size_t length = end != nullptr ? static_cast<size_t>(end - part) : std::strlen(part);
		const char* colon = static_cast<const char*>(std::memchr(part, ':', length));
		char key[16] = "";
		TrialKey parsed;
		const size_t keyLength = colon != nullptr ? static_cast<size_t>(colon - part) : 0;
		const size_t idLength = colon != nullptr ? length - keyLength - 1 : 0;
		if (colon != nullptr && keyLength < sizeof(key) && idLength > 0 && idLength < kTrialIdLength) {
			std::memcpy(key, part, keyLength);
			key[keyLength] = '\0';
			std::memcpy(parsed.id, colon + 1, idLength);
			parsed.id[idLength] = '\0';
			parsed.key = KeyByName(key);
		}
		if (parsed.key != 0 && TrialSwitchUsable(parsed.id) && count < most) {
			out[count++] = parsed;
		} else if (length > 0) {
			++left;
		}
		part = end != nullptr ? end + 1 : nullptr;
	}
	if (skipped != nullptr) {
		*skipped = left;
	}
	return count;
}

// Whether one of the keys turns the setting `id` over.
inline bool TrialKeyTurns(const TrialKey* keys, UInt32 count, const char* id) {
	for (UInt32 i = 0; i < count; ++i) {
		if (settings::SameWord(keys[i].id, id)) {
			return true;
		}
	}
	return false;
}

}  // namespace blvr::vr
