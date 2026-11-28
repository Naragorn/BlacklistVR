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
using blvr::KeyHold;
using blvr::KeyLatch;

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

void TestLatch() {
	std::printf("A key of the plugin's own among the game's key events\n");
	const int press = 1, release = 5, axis = 6;
	KeyLatch latch;
	Check(!latch.Take(), "nothing happened: nothing to take");
	latch.OnEvent(0x78, 0x78, press, press);
	Check(latch.Take(), "the key's press: taken once");
	Check(!latch.Take(), "and not again");
	latch.OnEvent(0x78, 0x78, release, press);
	Check(!latch.Take(), "its release is no press");
	latch.OnEvent(0x78, 0x77, press, press);
	Check(!latch.Take(), "another key's press is not this key's");
	latch.OnEvent(0x78, 0x78, axis, press);
	Check(!latch.Take(), "an axis with the key's number is no press");
	latch.OnEvent(0, 0, press, press);
	Check(!latch.Take(), "no key wanted: nothing is a press of it");
	latch.OnEvent(0x78, 0x78, press, press);
	latch.OnEvent(0x78, 0x78, press, press);
	Check(latch.Take() && !latch.Take(), "two presses before anyone asks are one");
	latch.OnEvent(0x78, 0x78, press, press);
	latch.OnEvent(0x78, 0x78, release, press);
	Check(latch.Take(), "a press stays until it is taken, released or not");
}

void TestHold() {
	std::printf("A key held down for a test\n");
	const int press = 1, release = 5;
	KeyHold hold;
	hold.key = 0x02;
	hold.fromMs = 1000;
	hold.untilMs = 3000;
	Check(hold.OnTick(999) == KeyHold::Step::None, "before its time: nothing");
	Check(!hold.Swallows(0x02, release, release), "and the game's own release passes");
	Check(hold.OnTick(1000) == KeyHold::Step::Press, "at its time: pressed");
	Check(hold.OnTick(1010) == KeyHold::Step::None, "once");
	Check(hold.Swallows(0x02, release, release), "while it is held the game's own release of it is swallowed");
	Check(!hold.Swallows(0x02, press, release), "a press of it passes");
	Check(!hold.Swallows(0x01, release, release), "another key's release passes");
	Check(hold.OnTick(3000) == KeyHold::Step::Release, "when its time is over: released");
	Check(!hold.Swallows(0x02, release, release), "and the release passes again");
	Check(hold.OnTick(3010) == KeyHold::Step::None && hold.OnTick(999999) == KeyHold::Step::None, "once, for good");
	KeyHold none;
	Check(none.OnTick(5000) == KeyHold::Step::None && !none.Swallows(0, release, release), "no key: nothing is held");
	KeyHold late;
	late.key = 0x02;
	late.fromMs = 1000;
	late.untilMs = 3000;
	Check(late.OnTick(4000) == KeyHold::Step::None, "a hold whose whole time has passed unseen is not begun");
}

}  // namespace

int main() {
	TestNames();
	TestLatch();
	TestHold();
	if (g_failures != 0) {
		std::printf("%d check(s) failed\n", g_failures);
		return 1;
	}
	std::printf("all checks passed\n");
	return 0;
}
