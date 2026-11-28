// Checks the built plugin's settings interface the way a menu host uses it
// (core/SettingsApi.h, core/AsiSettings.h): the plugin is loaded from a folder
// of its own with a settings file beside it, found by its export, read, set,
// subscribed to and reloaded, and its file and resources are looked at.
//
// Windows only, and only where the tests are told where a built plugin is:
//   cmake -S tests -B build-tests -A Win32 -DBLVR_PLUGIN=<path to BlacklistVR.asi>
// Loaded into this program the plugin finds none of the game's code and
// installs nothing; its settings it serves all the same.

#include <cstdio>
#include <cstring>
#include <string>

#define WIN32_LEAN_AND_MEAN
#include <windows.h>

#include "core/AsiSettings.h"

namespace {

using blvr::settings::AsiSettingsApi;

int g_failures = 0;

void Check(bool condition, const char* what) {
	if (condition) {
		std::printf("  ok    %s\n", what);
	} else {
		std::printf("  FAIL  %s\n", what);
		++g_failures;
	}
}

std::string g_folder;
char g_changed[8][64];
int g_changes = 0;
void* g_context = nullptr;

void __cdecl OnChange(void* context, const char* id) {
	g_context = context;
	if (g_changes < 8) {
		strncpy_s(g_changed[g_changes], id, _TRUNCATE);
	}
	++g_changes;
}

std::string ReadAll(const std::string& path) {
	std::string text;
	const HANDLE file = CreateFileA(path.c_str(), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE, nullptr, OPEN_EXISTING, 0, nullptr);
	if (file == INVALID_HANDLE_VALUE) {
		return text;
	}
	char buffer[4096];
	DWORD read = 0;
	while (ReadFile(file, buffer, sizeof(buffer), &read, nullptr) && read != 0) {
		text.append(buffer, read);
	}
	CloseHandle(file);
	return text;
}

void WriteAll(const std::string& path, const std::string& text) {
	const HANDLE file = CreateFileA(path.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, 0, nullptr);
	DWORD written = 0;
	WriteFile(file, text.data(), static_cast<DWORD>(text.size()), &written, nullptr);
	CloseHandle(file);
}

bool Has(const std::string& text, const char* part) { return text.find(part) != std::string::npos; }

std::string Value(const AsiSettingsApi* api, const char* id) {
	char value[64] = "?";
	return api->Get(id, value, sizeof(value)) >= 0 ? value : "(error)";
}

std::string Resource(HMODULE module, const wchar_t* type, const wchar_t* name) {
	const HRSRC found = FindResourceW(module, name, type);
	const HGLOBAL loaded = found != nullptr ? LoadResource(module, found) : nullptr;
	const void* bytes = loaded != nullptr ? LockResource(loaded) : nullptr;
	return bytes != nullptr ? std::string(static_cast<const char*>(bytes), SizeofResource(module, found)) : std::string();
}

const char* kFile =
	"; BlacklistVR settings. Delete a line to get its default back.\r\n"
	"\r\n"
	"[VR]\r\n"
	"; That screen: how far away it is in metres.\r\n"
	"HudDistance=3.0\r\n"
	"; Menus, films and loading screens.\r\n"
	"MenuScreen = 2\r\n"
	"StereoMode=AER\r\n"
	"\r\n"
	"[Debug]\r\n"
	"AimLog=1\r\n";

void TestTable(const AsiSettingsApi* api) {
	std::printf("The table\n");
	Check(api->size == sizeof(AsiSettingsApi) && api->size == 44, "its size is the 1.0 table's");
	Check(api->version == 1000, "its version is 1.0");
	Check(api->pluginId != nullptr && std::strcmp(api->pluginId, "BlacklistVR") == 0, "it names the plugin");
	Check(api->Get != nullptr && api->Set != nullptr && api->Invoke != nullptr && api->Subscribe != nullptr &&
	          api->Unsubscribe != nullptr && api->Reload != nullptr && api->GetState != nullptr,
	      "Get, Set, Invoke, Subscribe, Unsubscribe, Reload and GetState are there");
	Check(api->GetChoices == nullptr, "GetChoices is left out: every value of the description is usable");
}

void TestValues(const AsiSettingsApi* api, const std::string& file) {
	std::printf("Values\n");
	Check(Value(api, "VR.HudDistance") == "3.0" && Value(api, "VR.MenuScreen") == "2" && Value(api, "VR.StereoMode") == "AER",
	      "what the file says is what Get gives");
	Check(Value(api, "VR.HudWidth") == "70.0" && Value(api, "VR.Enabled") == "1", "a key the file lacks has its default");
	Check(api->Get("VR.Nothing", nullptr, 0) == -1 && api->Get("Debug.AimLog", nullptr, 0) == -1, "an unknown id: -1");
	Check(api->Get("VR.HudDistance", nullptr, 0) == 3, "a null buffer asks for the length");

	const int token = api->Subscribe(&OnChange, &g_failures);
	Check(token > 0, "a subscriber gets a token above 0");
	Check(api->Set("VR.HudDistance", "1.5") == 0 && Value(api, "VR.HudDistance") == "1.5", "a value set is the value got");
	std::string text = ReadAll(file);
	Check(Has(text, "HudDistance=1.5\r\n") && !Has(text, "HudDistance=3.0"), "its line of the file has it");
	Check(Has(text, "; That screen: how far away it is in metres.\r\n") && Has(text, "MenuScreen = 2\r\n") &&
	          Has(text, "[Debug]\r\nAimLog=1\r\n") && Has(text, "; BlacklistVR settings."),
	      "every other line is as it was: comments, other keys, the debug section");
	Check(g_changes == 1 && std::strcmp(g_changed[0], "VR.HudDistance") == 0 && g_context == &g_failures,
	      "the subscriber is told the id, with its own context");

	Check(api->Set("VR.HudWidth", "90") == 0 && Has(ReadAll(file), "HudWidth=90.0"), "a key the file lacked is added, in the file's form");
	text = ReadAll(file);
	Check(text.find("HudWidth=90.0") < text.find("[Debug]"), "in its own section");
	Check(api->Set("VR.StereoMode", "stereo") == 0 && Has(ReadAll(file), "StereoMode=Stereo"), "a text is stored in the table's spelling");

	const std::string before = ReadAll(file);
	g_changes = 0;
	Check(api->Set("VR.HudDistance", "99") == -2 && api->Set("VR.HudDistance", "far") == -2 && api->Set("VR.MenuScreen", "7") == -2,
	      "a value out of range or unreadable: -2");
	Check(api->Set("VR.Nothing", "1") == -1, "an unknown id: -1");
	Check(api->Set("VR.Recenter", "1") == -4, "an action takes no value: -4");
	Check(ReadAll(file) == before && Value(api, "VR.HudDistance") == "1.5" && g_changes == 0,
	      "nothing refused changes the value, the file, or is told to anybody");

	Check(api->Invoke("VR.Recenter") == 0, "the recenter action runs");
	Check(api->Invoke("VR.Hud") == -4 && api->Invoke("VR.Nothing") == -1, "a setting that is no action: -4; an unknown id: -1");
	char reason[32] = "zz";
	Check(api->GetState("VR.Hud", nullptr, 0) == 0 && api->GetState("VR.Hud", reason, sizeof(reason)) == 0 && reason[0] == '\0',
	      "every setting is usable: state 0, no reason, a null buffer taken");
	Check(api->GetState("VR.Nothing", nullptr, 0) == -1, "an unknown id has no state");

	// An editor changes the file while the game runs.
	std::string edited = ReadAll(file);
	edited.replace(edited.find("MenuScreen = 2"), 14, "MenuScreen = 0");
	WriteAll(file, edited);
	g_changes = 0;
	Check(api->Reload() == 0 && Value(api, "VR.MenuScreen") == "0", "the file read again: its new value");
	Check(g_changes == 1 && std::strcmp(g_changed[0], "VR.MenuScreen") == 0, "the subscriber is told what changed, and only that");
	Check(Value(api, "VR.HudDistance") == "1.5", "what the file still says stays");

	Check(api->Unsubscribe(token) == 0 && api->Unsubscribe(token) == -2, "a token is given back once");
	g_changes = 0;
	Check(api->Set("VR.HudLower", "5") == 0 && g_changes == 0, "nobody is told after that");
	int tokens[8];
	bool all = true;
	for (int& one : tokens) {
		one = api->Subscribe(&OnChange, nullptr);
		all = all && one > 0;
	}
	Check(all && api->Subscribe(&OnChange, nullptr) < 0, "eight subscribers have room, a ninth is refused");
	for (const int one : tokens) {
		api->Unsubscribe(one);
	}
	Check(api->Subscribe(nullptr, nullptr) < 0, "no callback: refused");
}

void TestResources(HMODULE module) {
	std::printf("The description and its texts in the plugin's resources\n");
	const std::string description = Resource(module, L"ASISETTINGS", L"SETTINGS");
	Check(!description.empty() && description[0] == '{', "the description: type ASISETTINGS, name SETTINGS, JSON without a mark before it");
	Check(Has(description, "\"format\": \"asi-settings\"") && Has(description, "\"version\": \"1.0\"") &&
	          Has(description, "\"id\": \"VR.HudInRoom\"") && Has(description, "\"file\": \"BlacklistVR.ini\""),
	      "it is the plugin's: its format, its version, a setting of it, its file");
	const std::string english = Resource(module, L"ASISETTINGS_TEXT", L"en");
	const std::string german = Resource(module, L"ASISETTINGS_TEXT", L"de");
	Check(Has(english, "\"VR.HudInRoom\": \"HUD stands still\""), "the English texts: type ASISETTINGS_TEXT, name en");
	Check(Has(german, "\"VR.HudInRoom\": \"HUD steht still\""), "the German ones: name de");
}

}  // namespace

int main(int argc, char** argv) {
	if (argc < 2) {
		std::printf("usage: plugin_api_test <path to BlacklistVR.asi>\n");
		return 2;
	}
	char temp[MAX_PATH];
	GetTempPathA(sizeof(temp), temp);
	g_folder = std::string(temp) + "blvr-api-test-" + std::to_string(GetCurrentProcessId());
	CreateDirectoryA(g_folder.c_str(), nullptr);
	const std::string plugin = g_folder + "\\BlacklistVR.asi";
	const std::string file = g_folder + "\\BlacklistVR.ini";
	if (!CopyFileA(argv[1], plugin.c_str(), FALSE)) {
		std::printf("the plugin at %s could not be copied (error %lu)\n", argv[1], GetLastError());
		return 2;
	}
	WriteAll(file, kFile);

	const HMODULE module = LoadLibraryA(plugin.c_str());
	using GetApiFn = const AsiSettingsApi*(__cdecl*)(uint32_t);
	const auto getApi = module != nullptr ? reinterpret_cast<GetApiFn>(GetProcAddress(module, "AsiSettings_GetApi")) : nullptr;
	const AsiSettingsApi* api = getApi != nullptr ? getApi(blvr::settings::kInterfaceVersion) : nullptr;
	std::printf("The plugin as a menu host finds it\n");
	Check(module != nullptr, "it loads");
	Check(getApi != nullptr, "it exports AsiSettings_GetApi by that very name");
	Check(api != nullptr, "the export answers a table");
	if (api != nullptr) {
		Check(getApi(1) == api && getApi(1001) == api, "the same table whatever version the caller names");
		TestTable(api);
		TestValues(api, file);
		TestResources(module);
	}
	if (module != nullptr) {
		FreeLibrary(module);
	}
	for (const char* name : {"\\BlacklistVR.asi", "\\BlacklistVR.ini", "\\BlacklistVR.log"}) {
		DeleteFileA((g_folder + name).c_str());
	}
	RemoveDirectoryA(g_folder.c_str());
	if (g_failures != 0) {
		std::printf("%d check(s) failed\n", g_failures);
		return 1;
	}
	std::printf("all checks passed\n");
	return 0;
}
