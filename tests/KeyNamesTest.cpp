// Checks the key names of the settings file (core/KeyNames.h).

#include <cstdio>

#include "core/KeyNames.h"

namespace {

int g_failures = 0;

void Check(bool condition, const char* what) {
	if (condition) {
		std::printf("  ok    %s\n", what);
	} else {
		std::printf("  FAIL  %s\n", what);
		++g_failures;
	}
}

using blvr::KeyByName;
using blvr::KeyEdge;

void TestNames() {
	std::printf("Key names\n");
	Check(KeyByName("R") == 0x52 && KeyByName("r") == 0x52, "a letter, either case");
	Check(KeyByName("5") == 0x35, "a digit");
	Check(KeyByName("F1") == 0x70 && KeyByName("F9") == 0x78 && KeyByName("f12") == 0x7B && KeyByName("F24") == 0x87, "function keys");
	Check(KeyByName("Home") == 0x24 && KeyByName("INSERT") == 0x2D && KeyByName("pagedown") == 0x22, "named keys without case");
	Check(KeyByName("0x78") == 0x78 && KeyByName("0X7b") == 0x7B && KeyByName("0x5") == 0x05, "a hexadecimal code");
	Check(KeyByName("None") == 0 && KeyByName("") == 0 && KeyByName(nullptr) == 0, "none, empty and missing are no key");
	Check(KeyByName("F0") == 0 && KeyByName("F25") == 0 && KeyByName("Fx") == 0, "function keys out of range");
	Check(KeyByName("F") == 0x46, "a lone F is the letter");
	Check(KeyByName("0x") == 0 && KeyByName("0xZZ") == 0 && KeyByName("0x100") == 0, "a malformed or too large code");
	Check(KeyByName("Homer") == 0 && KeyByName("Hom") == 0 && KeyByName("!") == 0, "words that are no key");
}

void TestEdge() {
	std::printf("Key edge\n");
	KeyEdge edge;
	Check(!edge.Pressed(false), "up: nothing");
	Check(edge.Pressed(true), "down: pressed once");
	Check(!edge.Pressed(true), "held: not again");
	Check(!edge.Pressed(false), "released: nothing");
	Check(edge.Pressed(true), "down again: pressed again");
}

}  // namespace

int main() {
	TestNames();
	TestEdge();
	if (g_failures != 0) {
		std::printf("%d check(s) failed\n", g_failures);
		return 1;
	}
	std::printf("all checks passed\n");
	return 0;
}
