#pragma once

#include <cstddef>
#include <cstdint>

namespace blvr::settings {

// The interface of ASI Settings 1.0, as its specification declares it
// (github.com/ThirteenAG/FusionFixUtils, asi_settings/SPEC.md, "The runtime
// interface", and asi_settings.h beside it; read 2026-11-28 at the
// submodule's 8e9051c). A plugin with settings exports
//     const AsiSettingsApi* __cdecl AsiSettings_GetApi(uint32_t hostVersion)
// and a menu host - the Fusion Fix's "Plugins" entry in the game's options -
// finds it in every loaded module, with the description in the module's
// resources (type ASISETTINGS, name SETTINGS; the texts: type
// ASISETTINGS_TEXT, named by language).

// major * 1000 + minor.
constexpr uint32_t kInterfaceVersion = 1000;

// Called after a setting changed; `id` is valid during the call.
using AsiSettingsChanged = void(__cdecl*)(void* context, const char* id);

// Fields are only ever added at the end. A caller uses a function only when
// `size` covers it and it is not null; Get and Set are never null.
struct AsiSettingsApi {
	uint32_t size;         // of this table as the plugin was built
	uint32_t version;      // kInterfaceVersion
	const char* pluginId;  // plugin.id of the description
	// The value as text in the settings file's form; as snprintf: the answer
	// is the whole length.
	int32_t(__cdecl* Get)(const char* id, char* value, uint32_t valueSize);
	// Checks, applies and stores a value given as text.
	int32_t(__cdecl* Set)(const char* id, const char* value);
	// The values usable now, as a JSON array. Null here: every value of the
	// description is.
	int32_t(__cdecl* GetChoices)(const char* id, char* json, uint32_t jsonSize);
	// Runs an action.
	int32_t(__cdecl* Invoke)(const char* id);
	// Change notifications; Subscribe answers a token above 0.
	int32_t(__cdecl* Subscribe)(AsiSettingsChanged callback, void* context);
	int32_t(__cdecl* Unsubscribe)(int32_t token);
	// Reads the settings file again.
	int32_t(__cdecl* Reload)();
	// 0, or flags (1: no value is usable now); a reason as text.
	int32_t(__cdecl* GetState)(const char* id, char* reason, uint32_t reasonSize);
};

// The table of 1.0 is eleven fields of four bytes in the 32-bit game.
static_assert(sizeof(void*) != 4 || sizeof(AsiSettingsApi) == 44, "the 1.0 table's layout");
static_assert(sizeof(void*) != 4 || offsetof(AsiSettingsApi, Set) == 16, "Set is the fifth field");

}  // namespace blvr::settings
