// Checks the table of the player's settings (core/SettingsTable.h): a value
// as text and back, what is refused, and that the description and the
// translations built into the plugin (assets/settings) are what the table
// says.
//
//   settings_table_test --write    writes assets/settings/settings.json anew

#include <cmath>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <sstream>
#include <string>

#include "core/SettingsTable.h"

namespace {

using namespace blvr;
using namespace blvr::settings;

int g_failures = 0;

void Check(bool condition, const char* what) {
	if (condition) {
		std::printf("  ok    %s\n", what);
	} else {
		std::printf("  FAIL  %s\n", what);
		++g_failures;
	}
}

std::string Text(const Settings& all, const char* id) {
	char text[64] = "?";
	const Entry* entry = Find(id);
	return entry != nullptr && Get(all, *entry, text, sizeof(text)) >= 0 ? text : "(none)";
}

int Put(Settings& all, const char* id, const char* text) {
	const Entry* entry = Find(id);
	return entry != nullptr ? Set(all, *entry, text) : kUnknownId;
}

void TestFind() {
	std::printf("A setting by its id\n");
	Check(Find("VR.HudDistance") != nullptr && Find("VR.HudDistance")->kind == Kind::Number, "by its id");
	Check(Find("vr.huddistance") == Find("VR.HudDistance"), "whatever the case");
	Check(Find("VR.HudDistanc") == nullptr && Find("VR.HudDistance2") == nullptr, "not by a part of it");
	Check(Find("Debug.AimLog") == nullptr, "the debug keys are not offered");
	Check(Find(nullptr) == nullptr && Find("") == nullptr, "no id: none");
	for (UInt32 i = 0; i < kEntryCount; ++i) {
		for (UInt32 j = i + 1; j < kEntryCount; ++j) {
			if (SameWord(kEntries[i].id, kEntries[j].id)) {
				Check(false, "every id is there once");
			}
		}
		bool onPage = false;
		for (const Page& page : kPages) {
			onPage = onPage || std::strcmp(page.id, kEntries[i].page) == 0;
		}
		if (!onPage || std::strncmp(kEntries[i].id, "VR.", 3) != 0) {
			Check(false, "every setting is a [VR] key on a page that exists");
		}
	}
}

void TestGet() {
	std::printf("A value as text\n");
	Settings all;
	Check(Text(all, "VR.Enabled") == "1" && Text(all, "VR.HudInRoom") == "1", "a switch: 1 or 0");
	all.vrEnabled = false;
	Check(Text(all, "VR.Enabled") == "0", "off: 0");
	Check(Text(all, "VR.HudDistance") == "2.0" && Text(all, "VR.HudWidth") == "70.0" && Text(all, "VR.HudLower") == "0.0",
	      "a number with a fraction always has its point");
	all.renderScale = 0.75f;
	all.hudLower = -12.5f;
	Check(Text(all, "VR.RenderScale") == "0.75" && Text(all, "VR.HudLower") == "-12.5", "and no needless digits");
	all.renderScale = 0.55f;
	Check(Text(all, "VR.RenderScale") == "0.55", "a step of a twentieth comes out as written");
	Check(Text(all, "VR.Antialiasing") == "1" && Text(all, "VR.MenuScreen") == "1", "whole numbers plain");
	all.antialiasing = -1;
	Check(Text(all, "VR.Antialiasing") == "-1", "a negative one with its sign");
	Check(Text(all, "VR.StereoMode") == "Stereo" && Text(all, "VR.RecenterPad") == "PadL3+PadR3", "a text as it is");

	const Entry* distance = Find("VR.HudDistance");
	char small[3] = "zz";
	Check(Get(all, *distance, small, sizeof(small)) == 3 && std::strcmp(small, "2.") == 0,
	      "a buffer too small: what fits, ended, and the whole length as the answer");
	Check(Get(all, *distance, nullptr, 0) == 3, "no buffer: the length alone");
	char one[1] = {'z'};
	Check(Get(all, *distance, one, 1) == 3 && one[0] == '\0', "a buffer of one: ended, nothing else");
	Check(Get(all, *Find("VR.Recenter"), small, sizeof(small)) == kUnsupported, "an action has no value");
}

void TestSet() {
	std::printf("A text taken as a value\n");
	Settings all;
	Check(Put(all, "VR.Enabled", "0") == kOk && !all.vrEnabled, "a switch from 0");
	Check(Put(all, "VR.Enabled", "true") == kOk && all.vrEnabled, "from the file's other words: true");
	Check(Put(all, "VR.Enabled", "OFF") == kOk && !all.vrEnabled && Put(all, "VR.Enabled", " yes ") == kOk && all.vrEnabled,
	      "off, yes, in any case, with blanks round them");
	Check(Put(all, "VR.Enabled", "2") == kInvalidValue && Put(all, "VR.Enabled", "") == kInvalidValue && all.vrEnabled,
	      "anything else is refused and nothing changes");

	Check(Put(all, "VR.HudDistance", "3.25") == kOk && all.hudDistance == 3.25f, "a number");
	Check(Put(all, "VR.HudDistance", "4") == kOk && all.hudDistance == 4.0f, "one written without a point");
	Check(Put(all, "VR.HudDistance", "\"1.5\"") == kOk && all.hudDistance == 1.5f, "one in quotes");
	Check(Put(all, "VR.HudDistance", "0.5") == kOk && Put(all, "VR.HudDistance", "5.0") == kOk, "the range's ends are inside it");
	Check(Put(all, "VR.HudDistance", "0.49") == kInvalidValue && Put(all, "VR.HudDistance", "5.01") == kInvalidValue &&
	          all.hudDistance == 5.0f,
	      "outside the range: refused, the value kept");
	Check(Put(all, "VR.HudDistance", "2m") == kInvalidValue && Put(all, "VR.HudDistance", "nan") == kInvalidValue &&
	          Put(all, "VR.HudDistance", "abc") == kInvalidValue && Put(all, "VR.HudDistance", nullptr) == kInvalidValue,
	      "no number, a number with something behind it, no text at all: refused");
	Check(Put(all, "VR.HudLower", "-30") == kOk && all.hudLower == -30.0f, "a negative number");

	Check(Put(all, "VR.Antialiasing", "5") == kOk && all.antialiasing == 5 && Put(all, "VR.Antialiasing", "-1") == kOk &&
	          all.antialiasing == -1,
	      "a number that has only certain values: one of them");
	Check(Put(all, "VR.Antialiasing", "6") == kInvalidValue && Put(all, "VR.Antialiasing", "1.5") == kInvalidValue &&
	          all.antialiasing == -1,
	      "another, or a fraction: refused");
	Check(Put(all, "VR.Antialiasing", "2.0") == kOk && all.antialiasing == 2 && Put(all, "VR.Antialiasing", "0x3") == kOk &&
	          all.antialiasing == 3,
	      "a whole number written with a point, or in hexadecimal");
	Check(Put(all, "VR.MenuScreen", "2") == kOk && all.menuScreen == 2 && Put(all, "VR.MenuScreen", "0") == kOk &&
	          all.menuScreen == 0,
	      "a count that has only certain values");
	Check(Put(all, "VR.MenuScreen", "3") == kInvalidValue && Put(all, "VR.MenuScreen", "-1") == kInvalidValue &&
	          all.menuScreen == 0,
	      "another, or a negative one: refused");
	Check(Put(all, "VR.AmbientOcclusion", "23") == kOk && all.ambientOcclusion == 23 &&
	          Put(all, "VR.AmbientOcclusion", "-1") == kOk && all.ambientOcclusion == -1,
	      "a range with named values beside it: both the range and the names");
	Check(Put(all, "VR.AmbientOcclusion", "100") == kInvalidValue && Put(all, "VR.AmbientOcclusion", "-2") == kInvalidValue,
	      "outside both: refused");

	Check(Put(all, "VR.StereoMode", "aer") == kOk && std::strcmp(all.stereoMode, "AER") == 0,
	      "a text that has only certain values: taken in the table's spelling");
	Check(Put(all, "VR.StereoMode", "Mono") == kInvalidValue && std::strcmp(all.stereoMode, "AER") == 0, "another: refused");
	Check(Put(all, "VR.RecenterKey", "Home") == kOk && std::strcmp(all.recenterKey, "Home") == 0, "a free text");
	Check(Put(all, "VR.RecenterKey", "ThisIsFarTooLongAKeyName") == kInvalidValue && std::strcmp(all.recenterKey, "Home") == 0,
	      "one longer than its field: refused");
	Check(Put(all, "VR.RecenterPad", "") == kOk && all.recenterPad[0] == '\0', "an empty one is a text too");
	Check(Put(all, "VR.Recenter", "1") == kUnsupported, "an action takes no value");
	Check(Put(all, "VR.Nothing", "1") == kUnknownId, "an unknown id");

	// Round trip: whatever a setting gives as text it takes back unchanged.
	Settings first;
	first.hudDistance = 1.75f;
	first.renderScale = 0.85f;
	first.menuScreen = 2;
	bool same = true;
	for (const Entry& entry : kEntries) {
		char text[64];
		if (entry.kind == Kind::Action) {
			continue;
		}
		Get(first, entry, text, sizeof(text));
		Settings second;
		same = same && Set(second, entry, text) == kOk;
		char again[64];
		Get(second, entry, again, sizeof(again));
		same = same && std::strcmp(text, again) == 0;
	}
	Check(same, "what every setting gives as text it takes back as the same value");

	bool inside = true;
	const Settings defaults;
	for (const Entry& entry : kEntries) {
		char text[64];
		Settings scratch;
		if (entry.kind != Kind::Action) {
			Get(defaults, entry, text, sizeof(text));
			inside = inside && Set(scratch, entry, text) == kOk;
		}
	}
	Check(inside, "every default is a value its own setting allows");
}

void TestLive() {
	std::printf("What a change at run time reaches\n");
	Settings changed;
	changed.hudDistance = 3.5f;
	changed.hudInRoom = false;
	changed.menuScreen = 2;
	changed.cameraUpDown = false;
	changed.worldUnitsPerMetre = 120.0f;
	changed.vrEnabled = false;
	changed.headAim = false;
	changed.renderScale = 0.7f;
	changed.antialiasing = 3;
	std::snprintf(changed.stereoMode, sizeof(changed.stereoMode), "AER");
	Settings session;
	CopyLive(changed, session);
	Check(session.hudDistance == 3.5f && !session.hudInRoom && session.menuScreen == 2 && !session.cameraUpDown &&
	          session.worldUnitsPerMetre == 120.0f,
	      "the settings that take effect at once are taken");
	Check(session.vrEnabled && session.headAim && session.renderScale == 1.0f && session.antialiasing == 1 &&
	          std::strcmp(session.stereoMode, "Stereo") == 0,
	      "those that need a new start keep what the session began with");
}

std::string ReadFile(const std::string& path) {
	std::ifstream file(path, std::ios::binary);
	std::stringstream all;
	all << file.rdbuf();
	std::string text = all.str();
	std::string plain;
	for (const char c : text) {
		if (c != '\r') {
			plain += c;  // a checkout may have turned the line ends
		}
	}
	return plain;
}

void TestDescription(bool write) {
	std::printf("The description and the translations built into the plugin\n");
	const std::string folder = std::string(BLVR_ASSETS) + "/settings/";
	const std::string described = Describe();
	if (write) {
		std::ofstream(folder + "settings.json", std::ios::binary) << described;
		std::printf("  wrote %ssettings.json\n", folder.c_str());
	}
	Check(ReadFile(folder + "settings.json") == described,
	      "assets/settings/settings.json is what the table describes (settings_table_test --write makes it so)");
	Check(described.find("\"default\": 2.0,") != std::string::npos && described.find("\"default\": \"Stereo\",") != std::string::npos,
	      "defaults are those of untouched settings: a number plain, a text quoted");
	Check(described.find("\"type\": \"action\"") != std::string::npos && described.find("\"special\": [") != std::string::npos &&
	          described.find("\"choices\": [") != std::string::npos,
	      "it has an action, a list of choices and named values beside a range");
	for (const char* language : {"en", "de"}) {
		const std::string texts = ReadFile(folder + "text/" + language + ".json");
		bool all = !texts.empty();
		for (const std::string& key : TextKeys()) {
			if (texts.find("\"" + key + "\":") == std::string::npos) {
				std::printf("        %s.json lacks \"%s\"\n", language, key.c_str());
				all = false;
			}
		}
		Check(all, language[0] == 'e' ? "every text the description names is in en.json" : "and in de.json");
	}
}

}  // namespace

int main(int argc, char** argv) {
	TestFind();
	TestGet();
	TestSet();
	TestLive();
	TestDescription(argc > 1 && std::strcmp(argv[1], "--write") == 0);
	if (g_failures != 0) {
		std::printf("%d check(s) failed\n", g_failures);
		return 1;
	}
	std::printf("all checks passed\n");
	return 0;
}
