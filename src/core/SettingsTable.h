#pragma once

#include <cmath>
#include <cstddef>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>

#include "core/Settings.h"
#include "core/Types.h"

namespace blvr::settings {

// The player's settings as other programs see them: a table of the [VR] keys
// of BlacklistVR.ini with what each may hold, so that a menu in the game or an
// editor outside it can show and change them (ASI Settings 1.0,
// github.com/ThirteenAG/FusionFixUtils, asi_settings/SPEC.md).
//
// From this one table come
//   - the description built into the plugin (assets/settings/settings.json is
//     exactly what Describe() gives - tests/SettingsTableTest.cpp holds the
//     two together, and writes the file anew when asked);
//   - a value as text, and a text checked and taken as a value: the two ways
//     through the plugin's interface (core/SettingsApi.h) and the form the
//     value has in the file.
// The defaults are those of a Settings nobody has touched.
//
// The [Debug] keys are not in it: they are for the harness and the file.
//
// Pure; tests/SettingsTableTest.cpp.

// The interface's answers (SPEC.md, "The runtime interface").
constexpr int kOk = 0;
constexpr int kUnknownId = -1;
constexpr int kInvalidValue = -2;
constexpr int kNotNow = -3;
constexpr int kUnsupported = -4;
constexpr int kInternal = -5;

enum class Kind : UInt8 {
	Bool,    // bool
	Whole,   // SInt32
	Count,   // UInt32
	Number,  // float
	Text,    // char[capacity]
	Action,  // no value: something the plugin does
};

// One value a setting may have. `word`: the value itself where the setting
// is a text; null where it is a number.
struct Choice {
	SInt32 value;
	const char* word;
};

struct Entry {
	const char* id;       // SECTION.Key, as in the file
	Kind kind;
	UInt32 offset;        // of its field in Settings
	UInt32 capacity;      // Text: the field's size
	float min, max, step; // numbers; min == max: any
	const char* unit;     // or null
	bool live;            // a change shows at once; else at the game's next start
	bool menu;            // offered in a menu in the game; else in editors and the file only
	const char* page;
	const Choice* choices;  // the only values it may have (Whole, Count, Text) ...
	UInt32 choiceCount;
	bool special;           // ... or values with a name of their own beside a range (Whole)
};

struct Page {
	const char* id;
	const char* section;  // one of the specification's common sections
};

inline const Page kPages[] = {
	{"view", "display"},
	{"aim", "controls"},
	{"hud", "other"},
};

inline const Choice kStereoModes[] = {{0, "Stereo"}, {0, "AER"}};
inline const Choice kRuntimes[] = {{0, "OpenVR"}, {0, "Chasm"}};
inline const Choice kMenuScreens[] = {{1, nullptr}, {2, nullptr}, {0, nullptr}};
// The game's antialiasing in its own numbers (docs/engine.md, "The game's
// antialiasing modes"); -1: what the player set in the game.
inline const Choice kAntialiasings[] = {{-1, nullptr}, {0, nullptr}, {1, nullptr}, {2, nullptr},
                                        {3, nullptr},  {4, nullptr}, {5, nullptr}};
inline const Choice kOcclusions[] = {{-1, nullptr}, {0, nullptr}};

#define BLVR_SETTING(field) static_cast<UInt32>(offsetof(Settings, field)), static_cast<UInt32>(sizeof(Settings::field))

inline const Entry kEntries[] = {
	// The view.
	{"VR.Enabled", Kind::Bool, BLVR_SETTING(vrEnabled), 0, 0, 0, nullptr, false, true, "view", nullptr, 0, false},
	{"VR.Recenter", Kind::Action, 0, 0, 0, 0, 0, nullptr, true, true, "view", nullptr, 0, false},
	{"VR.StereoMode", Kind::Text, BLVR_SETTING(stereoMode), 0, 0, 0, nullptr, false, true, "view", kStereoModes, 2, false},
	// Not in the game's menu: unfinished (vr/RuntimeChasm.h).
	{"VR.Runtime", Kind::Text, BLVR_SETTING(runtime), 0, 0, 0, nullptr, false, false, "view", kRuntimes, 2, false},
	{"VR.RenderScale", Kind::Number, BLVR_SETTING(renderScale), 0.5f, 1.5f, 0.05f, nullptr, false, true, "view", nullptr, 0, false},
	{"VR.Antialiasing", Kind::Whole, BLVR_SETTING(antialiasing), 0, 0, 0, nullptr, false, true, "view", kAntialiasings, 7, false},
	{"VR.AmbientOcclusion", Kind::Whole, BLVR_SETTING(ambientOcclusion), -1.0f, 99.0f, 0, nullptr, false, false, "view", kOcclusions, 2, true},
	{"VR.WorldUnitsPerMetre", Kind::Number, BLVR_SETTING(worldUnitsPerMetre), 50.0f, 200.0f, 5.0f, nullptr, true, true, "view", nullptr, 0, false},
	{"VR.CameraDistance", Kind::Number, BLVR_SETTING(cameraDistance), 0.3f, 1.0f, 0.05f, nullptr, true, true, "view", nullptr, 0, false},
	{"VR.CameraHeight", Kind::Number, BLVR_SETTING(cameraHeight), -0.5f, 0.5f, 0.05f, "m", true, true, "view", nullptr, 0, false},
	// Not in the game's menu: the view does not stand at the head yet (vr/ViewBase.h, HeadView).
	{"VR.FirstPerson", Kind::Bool, BLVR_SETTING(firstPerson), 0, 0, 0, nullptr, true, false, "view", nullptr, 0, false},
	{"VR.FirstPersonFigure", Kind::Bool, BLVR_SETTING(firstPersonFigure), 0, 0, 0, nullptr, true, false, "view", nullptr, 0, false},
	{"VR.FirstPersonHeight", Kind::Number, BLVR_SETTING(firstPersonHeight), 0.0f, 1.2f, 0.05f, "m", true, false, "view", nullptr, 0, false},
	{"VR.FirstPersonAhead", Kind::Number, BLVR_SETTING(firstPersonAhead), -1.0f, 1.0f, 0.05f, "m", true, false, "view", nullptr, 0, false},
	{"VR.FirstPersonKey", Kind::Text, BLVR_SETTING(firstPersonKey), 0, 0, 0, nullptr, false, false, "view", nullptr, 0, false},
	{"VR.EyeSizedFrame", Kind::Bool, BLVR_SETTING(eyeSizedFrame), 0, 0, 0, nullptr, false, false, "view", nullptr, 0, false},
	// Trials of first person on the Chasm runtime, live so that a key can
	// turn them over in a run (vr/TrialKeys.h).
	{"VR.FigureBody", Kind::Bool, BLVR_SETTING(figureBody), 0, 0, 0, nullptr, true, false, "view", nullptr, 0, false},
	{"VR.FigureTorso", Kind::Bool, BLVR_SETTING(figureTorso), 0, 0, 0, nullptr, true, false, "view", nullptr, 0, false},
	{"VR.TakedownOwnBody", Kind::Bool, BLVR_SETTING(takedownOwnBody), 0, 0, 0, nullptr, true, false, "view", nullptr, 0, false},
	{"VR.DirectWalk", Kind::Bool, BLVR_SETTING(directWalk), 0, 0, 0, nullptr, true, false, "view", nullptr, 0, false},
	// Aiming.
	{"VR.HeadAim", Kind::Bool, BLVR_SETTING(headAim), 0, 0, 0, nullptr, false, true, "aim", nullptr, 0, false},
	{"VR.CameraUpDown", Kind::Bool, BLVR_SETTING(cameraUpDown), 0, 0, 0, nullptr, true, true, "aim", nullptr, 0, false},
	{"VR.RecenterKey", Kind::Text, BLVR_SETTING(recenterKey), 0, 0, 0, nullptr, false, false, "aim", nullptr, 0, false},
	{"VR.RecenterPad", Kind::Text, BLVR_SETTING(recenterPad), 0, 0, 0, nullptr, false, false, "aim", nullptr, 0, false},
	// The HUD and the menus.
	{"VR.Hud", Kind::Bool, BLVR_SETTING(hud), 0, 0, 0, nullptr, false, true, "hud", nullptr, 0, false},
	{"VR.HudInRoom", Kind::Bool, BLVR_SETTING(hudInRoom), 0, 0, 0, nullptr, true, true, "hud", nullptr, 0, false},
	{"VR.HudMarkDepth", Kind::Bool, BLVR_SETTING(hudMarkDepth), 0, 0, 0, nullptr, true, true, "hud", nullptr, 0, false},
	{"VR.HudDistance", Kind::Number, BLVR_SETTING(hudDistance), 0.5f, 5.0f, 0.25f, "m", true, true, "hud", nullptr, 0, false},
	{"VR.HudWidth", Kind::Number, BLVR_SETTING(hudWidth), 30.0f, 120.0f, 5.0f, "\xC2\xB0", true, true, "hud", nullptr, 0, false},
	{"VR.HudLower", Kind::Number, BLVR_SETTING(hudLower), -30.0f, 30.0f, 1.0f, "\xC2\xB0", true, true, "hud", nullptr, 0, false},
	{"VR.MenuScreen", Kind::Count, BLVR_SETTING(menuScreen), 0, 0, 0, nullptr, true, true, "hud", kMenuScreens, 3, false},
};

#undef BLVR_SETTING

constexpr UInt32 kEntryCount = sizeof(kEntries) / sizeof(kEntries[0]);

inline bool SameWord(const char* a, const char* b) {
	for (; *a != '\0' && *b != '\0'; ++a, ++b) {
		const char x = *a >= 'A' && *a <= 'Z' ? static_cast<char>(*a + 32) : *a;
		const char y = *b >= 'A' && *b <= 'Z' ? static_cast<char>(*b + 32) : *b;
		if (x != y) {
			return false;
		}
	}
	return *a == *b;
}

// The setting of an id; ids are compared without regard to case. Null: none.
inline const Entry* Find(const char* id) {
	for (UInt32 i = 0; id != nullptr && i < kEntryCount; ++i) {
		if (SameWord(kEntries[i].id, id)) {
			return &kEntries[i];
		}
	}
	return nullptr;
}

template <typename T>
T& FieldOf(Settings& all, const Entry& entry) {
	return *reinterpret_cast<T*>(reinterpret_cast<char*>(&all) + entry.offset);
}

template <typename T>
const T& FieldOf(const Settings& all, const Entry& entry) {
	return *reinterpret_cast<const T*>(reinterpret_cast<const char*>(&all) + entry.offset);
}

// A number as the file has it: no needless digits, and always a point
// (1.0, 0.75, 70.0).
inline void NumberText(float value, char* out, UInt32 size) {
	std::snprintf(out, size, "%.6g", static_cast<double>(value));
	if (std::strpbrk(out, ".en") == nullptr) {
		const size_t length = std::strlen(out);
		if (length + 2 < size) {
			out[length] = '.';
			out[length + 1] = '0';
			out[length + 2] = '\0';
		}
	}
}

// A setting's value as text, into a buffer the way snprintf does: the answer
// is the whole text's length, whatever fitted (a null buffer asks for the
// length alone). An action has no value.
inline int Get(const Settings& all, const Entry& entry, char* out, UInt32 size) {
	char text[160] = "";
	switch (entry.kind) {
	case Kind::Bool: std::snprintf(text, sizeof(text), "%d", FieldOf<bool>(all, entry) ? 1 : 0); break;
	case Kind::Whole: std::snprintf(text, sizeof(text), "%d", FieldOf<SInt32>(all, entry)); break;
	case Kind::Count: std::snprintf(text, sizeof(text), "%u", FieldOf<UInt32>(all, entry)); break;
	case Kind::Number: NumberText(FieldOf<float>(all, entry), text, sizeof(text)); break;
	case Kind::Text: std::snprintf(text, sizeof(text), "%s", &FieldOf<char>(all, entry)); break;
	case Kind::Action: return kUnsupported;
	}
	const UInt32 length = static_cast<UInt32>(std::strlen(text));
	if (out != nullptr && size != 0) {
		const UInt32 copied = length < size - 1 ? length : size - 1;
		std::memcpy(out, text, copied);
		out[copied] = '\0';
	}
	return static_cast<int>(length);
}

// A value's text without the blanks round it and without quotes round it.
// False when it is too long to be any setting's value.
inline bool Trimmed(const char* text, char* out, UInt32 size) {
	while (*text == ' ' || *text == '\t') {
		++text;
	}
	size_t length = std::strlen(text);
	while (length != 0 && (text[length - 1] == ' ' || text[length - 1] == '\t' || text[length - 1] == '\r' || text[length - 1] == '\n')) {
		--length;
	}
	if (length >= 2 && text[0] == '"' && text[length - 1] == '"') {
		++text;
		length -= 2;
	}
	if (length >= size) {
		return false;
	}
	std::memcpy(out, text, length);
	out[length] = '\0';
	return true;
}

// 0 or 1 from the words the file may have for it; -1: none of them.
inline int ReadBool(const char* text) {
	for (const char* yes : {"1", "true", "on", "yes"}) {
		if (SameWord(text, yes)) {
			return 1;
		}
	}
	for (const char* no : {"0", "false", "off", "no"}) {
		if (SameWord(text, no)) {
			return 0;
		}
	}
	return -1;
}

// A number that is all of the text. `whole`: decimal or 0x hexadecimal, or a
// decimal fraction that is a whole number ("1.0").
inline bool ReadNumber(const char* text, bool whole, double& out) {
	if (text[0] == '\0') {
		return false;
	}
	char* end = nullptr;
	const bool hex = whole && text[0] == '0' && (text[1] == 'x' || text[1] == 'X');
	out = hex ? static_cast<double>(std::strtoul(text, &end, 16)) : std::strtod(text, &end);
	if (end == text || *end != '\0' || !std::isfinite(out)) {
		return false;
	}
	return !whole || out == std::floor(out);
}

inline bool AmongChoices(const Entry& entry, double value) {
	for (UInt32 i = 0; i < entry.choiceCount; ++i) {
		if (static_cast<double>(entry.choices[i].value) == value) {
			return true;
		}
	}
	return false;
}

// Whether a number may be the setting's value: one of its choices where it
// has only those, else inside its range (a named value beside the range
// counts too).
inline bool Allowed(const Entry& entry, double value) {
	if (entry.choiceCount != 0 && (!entry.special || AmongChoices(entry, value))) {
		return AmongChoices(entry, value);
	}
	return entry.min == entry.max || (value >= static_cast<double>(entry.min) && value <= static_cast<double>(entry.max));
}

// Checks a text and takes it as the setting's value. kOk, or kInvalidValue
// with nothing changed (kUnsupported for an action).
inline int Set(Settings& all, const Entry& entry, const char* given) {
	char text[160];
	if (entry.kind == Kind::Action) {
		return kUnsupported;
	}
	if (given == nullptr || !Trimmed(given, text, sizeof(text))) {
		return kInvalidValue;
	}
	double number = 0.0;
	switch (entry.kind) {
	case Kind::Bool: {
		const int flag = ReadBool(text);
		if (flag < 0) {
			return kInvalidValue;
		}
		FieldOf<bool>(all, entry) = flag != 0;
		return kOk;
	}
	case Kind::Whole:
	case Kind::Count:
		if (!ReadNumber(text, true, number) || !Allowed(entry, number) || std::fabs(number) > 2147483647.0 ||
		    (entry.kind == Kind::Count && number < 0.0)) {
			return kInvalidValue;
		}
		if (entry.kind == Kind::Whole) {
			FieldOf<SInt32>(all, entry) = static_cast<SInt32>(number);
		} else {
			FieldOf<UInt32>(all, entry) = static_cast<UInt32>(number);
		}
		return kOk;
	case Kind::Number:
		if (!ReadNumber(text, false, number) || !Allowed(entry, number)) {
			return kInvalidValue;
		}
		FieldOf<float>(all, entry) = static_cast<float>(number);
		return kOk;
	case Kind::Text: {
		const char* taken = text;
		for (UInt32 i = 0; i < entry.choiceCount; ++i) {
			if (SameWord(entry.choices[i].word, text)) {
				taken = entry.choices[i].word;  // in the table's own spelling
			}
		}
		if ((entry.choiceCount != 0 && taken == text) || std::strlen(taken) >= entry.capacity) {
			return kInvalidValue;
		}
		std::snprintf(&FieldOf<char>(all, entry), entry.capacity, "%s", taken);
		return kOk;
	}
	case Kind::Action: break;
	}
	return kUnsupported;
}

// Every setting that takes effect at once, copied from one set to another;
// those that need a new start keep what `to` has.
inline void CopyLive(const Settings& from, Settings& to) {
	char text[160];
	for (const Entry& entry : kEntries) {
		if (entry.live && entry.kind != Kind::Action) {
			Get(from, entry, text, sizeof(text));
			Set(to, entry, text);
		}
	}
}

// ----------------------------------------------------------- description

inline const char* TypeName(const Entry& entry) {
	if (entry.kind == Kind::Action) {
		return "action";
	}
	if (entry.choiceCount != 0 && !entry.special) {
		return "choice";
	}
	switch (entry.kind) {
	case Kind::Bool: return "bool";
	case Kind::Number: return "float";
	case Kind::Text: return "string";
	default: return "int";
	}
}

// A choice's value as the description and the file have it, and the key of
// its name among the texts: "<id>.<value>".
inline std::string ChoiceValue(const Choice& choice) {
	return choice.word != nullptr ? std::string(choice.word) : std::to_string(choice.value);
}

// Every key the description's texts are looked up by: the translations
// (assets/settings/text) have to hold each of them.
inline std::vector<std::string> TextKeys() {
	std::vector<std::string> keys = {"plugin.name"};
	for (const Page& page : kPages) {
		keys.push_back(std::string("page.") + page.id);
	}
	for (const Entry& entry : kEntries) {
		keys.push_back(entry.id);
		keys.push_back(std::string(entry.id) + ".description");
		for (UInt32 i = 0; i < entry.choiceCount; ++i) {
			keys.push_back(std::string(entry.id) + "." + ChoiceValue(entry.choices[i]));
		}
	}
	return keys;
}

// The description of the plugin's settings (SPEC.md, "The settings
// description"): UTF-8 JSON, lines ended by a line feed.
inline std::string Describe() {
	const Settings defaults;
	std::string out =
		"{\n"
		"  \"format\": \"asi-settings\",\n"
		"  \"version\": \"1.0\",\n"
		"  \"plugin\": {\n"
		"    \"id\": \"BlacklistVR\",\n"
		"    \"name\": \"@plugin.name\",\n"
		"    \"games\": [\n"
		"      { \"name\": \"Splinter Cell: Blacklist\", \"exe\": [ \"Blacklist_DX11_game.exe\", \"Blacklist_game.exe\" ] }\n"
		"    ]\n"
		"  },\n"
		"  \"storage\": { \"file\": \"BlacklistVR.ini\" },\n"
		"  \"pages\": [\n";
	const UInt32 pageCount = sizeof(kPages) / sizeof(kPages[0]);
	for (UInt32 i = 0; i < pageCount; ++i) {
		out += std::string("    { \"id\": \"") + kPages[i].id + "\", \"title\": \"@page." + kPages[i].id + "\", \"section\": \"" +
		       kPages[i].section + "\" }" + (i + 1 < pageCount ? ",\n" : "\n");
	}
	out += "  ],\n  \"settings\": [\n";
	char text[160];
	for (UInt32 i = 0; i < kEntryCount; ++i) {
		const Entry& entry = kEntries[i];
		const bool quoted = entry.kind == Kind::Text;
		const auto value = [quoted](const std::string& plain) { return quoted ? "\"" + plain + "\"" : plain; };
		out += std::string("    {\n      \"id\": \"") + entry.id + "\",\n      \"type\": \"" + TypeName(entry) + "\",\n";
		if (entry.kind != Kind::Action) {
			Get(defaults, entry, text, sizeof(text));
			out += "      \"default\": " + value(text) + ",\n";
		}
		if (entry.min != entry.max) {
			const bool fraction = entry.kind == Kind::Number;
			const auto number = [fraction](float of) {
				char digits[48];
				if (fraction) {
					NumberText(of, digits, sizeof(digits));
				} else {
					std::snprintf(digits, sizeof(digits), "%d", static_cast<int>(of));
				}
				return std::string(digits);
			};
			out += "      \"min\": " + number(entry.min) + ",\n      \"max\": " + number(entry.max) + ",\n";
			if (entry.step != 0.0f) {
				out += "      \"step\": " + number(entry.step) + ",\n";
			}
		}
		if (entry.unit != nullptr) {
			out += std::string("      \"unit\": \"") + entry.unit + "\",\n";
		}
		if (entry.choiceCount != 0) {
			out += entry.special ? "      \"special\": [\n" : "      \"choices\": [\n";
			for (UInt32 c = 0; c < entry.choiceCount; ++c) {
				const std::string plain = ChoiceValue(entry.choices[c]);
				out += "        { \"value\": " + value(plain) + ", \"label\": \"@" + entry.id + "." + plain + "\" }" +
				       (c + 1 < entry.choiceCount ? ",\n" : "\n");
			}
			out += "      ],\n";
		}
		if (entry.kind == Kind::Text && entry.choiceCount == 0) {
			out += "      \"maxLength\": " + std::to_string(entry.capacity - 1) + ",\n";
		}
		out += std::string("      \"label\": \"@") + entry.id + "\",\n      \"description\": \"@" + entry.id +
		       ".description\",\n      \"page\": \"" + entry.page + "\",\n";
		if (entry.kind != Kind::Action) {
			out += std::string("      \"apply\": \"") + (entry.live ? "live" : "restart") + "\",\n";
		}
		out += std::string("      \"visibility\": \"") + (entry.menu ? "menu" : "editor") + "\"\n    }" +
		       (i + 1 < kEntryCount ? ",\n" : "\n");
	}
	out += "  ]\n}\n";
	return out;
}

}  // namespace blvr::settings
