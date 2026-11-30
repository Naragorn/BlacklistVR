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
using blvr::KeyChord;
using blvr::KeyHold;
using blvr::ParseChord;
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
	Check(KeyByName("PadA") == 0xC8 && KeyByName("padb") == 0xC9 && KeyByName("PadX") == 0xCA && KeyByName("PadY") == 0xCB,
	      "a gamepad's four face buttons");
	Check(KeyByName("PadLB") == 0xCC && KeyByName("PadRB") == 0xCD && KeyByName("PadLT") == 0xD3 && KeyByName("PadRT") == 0xD2,
	      "its shoulders and triggers");
	Check(KeyByName("PadBack") == 0xCE && KeyByName("PadStart") == 0xCF && KeyByName("PadL3") == 0xD0 && KeyByName("PadR3") == 0xD1,
	      "Back, Start and the sticks pressed in");
	Check(KeyByName("PadUp") == 0xD4 && KeyByName("PadRight") == 0xD5 && KeyByName("PadDown") == 0xD6 && KeyByName("PadLeft") == 0xD7,
	      "the directional pad");
	Check(KeyByName("Pad") == 0 && KeyByName("PadQ") == 0, "no such button");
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

void TestChord() {
	std::printf("Two keys pressed together\n");
	const int press = 1, release = 5;
	KeyChord chord;
	Check(ParseChord("PadL3+PadR3", chord) && chord.first == 0xD0 && chord.second == 0xD1, "two names with a plus between");
	Check(!chord.OnEvent(0xD0, press, press, release), "the first one down: its press passes");
	Check(!chord.Take(), "one key is no chord");
	Check(chord.OnEvent(0xD1, press, press, release), "the second one down while the first is held: its press is the chord's");
	Check(chord.Take() && !chord.Take(), "the chord, taken once");
	Check(chord.OnEvent(0xD1, 2, press, release) && chord.OnEvent(0xD1, press, press, release) && !chord.Take(),
	      "whatever else the game says of that key while it is held is kept from it too, and is no second chord");
	Check(!chord.OnEvent(0xD0, 2, press, release), "the first key's other events pass");
	Check(chord.OnEvent(0xD1, release, press, release), "the release of the press that was swallowed is swallowed too");
	Check(!chord.OnEvent(0xD0, release, press, release), "the first key's release passes");

	// As the game does it (run win-pad-recenter): a key it has not seen go
	// down is pressed anew every tick while the button is held, and never
	// released.
	chord.OnEvent(0xD0, press, press, release);
	chord.OnTick();
	Check(chord.OnEvent(0xD1, press, press, release) && chord.Take(), "the game's way: the chord");
	chord.OnTick();
	Check(chord.OnEvent(0xD1, press, press, release) && !chord.Take(), "the next tick's press of the held key: kept, no chord");
	chord.OnTick();
	Check(chord.OnEvent(0xD1, press, press, release), "and the one after");
	chord.OnTick();
	Check(chord.swallowed == 0xD1, "a tick's start with a press since the last: still held");
	chord.OnTick();
	Check(chord.swallowed == 0 && !chord.secondDown, "a tick without a press: the key is up");
	Check(chord.OnEvent(0xD1, press, press, release) && chord.Take(), "pressed again with the first still held: the chord again");
	chord.OnTick();
	chord.OnTick();
	chord.OnEvent(0xD0, release, press, release);
	Check(!chord.OnEvent(0xD1, press, press, release) && !chord.Take(), "pressed alone after both were up: the game's, no chord");
	chord.OnEvent(0xD1, release, press, release);
	chord.OnTick();
	Check(chord.swallowed == 0 && !chord.firstDown && !chord.secondDown, "ticks change nothing when nothing is kept");
	Check(!chord.OnEvent(0xD1, press, press, release) && !chord.Take(), "the second alone afterwards: no chord");
	Check(!chord.OnEvent(0xD1, release, press, release), "and its release passes");
	Check(!chord.OnEvent(0xD1, press, press, release), "the other order: the second first");
	Check(chord.OnEvent(0xD0, press, press, release) && chord.Take(), "then the first: the chord as well");
	chord.OnEvent(0xD0, release, press, release);
	chord.OnEvent(0xD1, release, press, release);
	Check(!chord.OnEvent(0x41, press, press, release) && !chord.Take(), "other keys are none of its business");

	KeyChord none;
	Check(ParseChord("", none) && none.first == 0, "no chord named: none, and meant so");
	Check(!none.OnEvent(0xD0, press, press, release) && !none.Take(), "and it does nothing");
	none.OnTick();
	Check(ParseChord(nullptr, none) && ParseChord("  ", none) && ParseChord("None", none) && ParseChord(" none", none) &&
	          none.first == 0,
	      "no text, spaces, None: meant as none too");
	KeyChord half;
	Check(!ParseChord("PadL3", half) && half.first == 0 && half.second == 0, "one key is no chord");
	KeyChord wrong;
	Check(!ParseChord("PadL3+Nothing", wrong) && wrong.first == 0 && wrong.second == 0, "a name that is no key: no chord");
	KeyChord same;
	Check(!ParseChord("PadL3+PadL3", same) && same.first == 0 && same.second == 0, "the same key twice: no chord");
	KeyChord three;
	Check(!ParseChord("PadL3+PadR3+PadA", three) && three.first == 0, "three keys: no chord");
	KeyChord tooLong;
	Check(!ParseChord("PadL3+AVeryLongNameOfNoKeyAtAll", tooLong) && tooLong.first == 0, "a name too long to be a key: no chord");
	KeyChord spaced;
	Check(ParseChord(" PadBack + PadStart ", spaced) && spaced.first == 0xCE && spaced.second == 0xCF,
	      "spaces around the names do not matter");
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

void TestTapsParsed() {
	std::printf("Keys tapped for a test: the setting\n");
	blvr::KeyTap taps[blvr::kKeyTaps];
	UInt32 skipped = 99;
	UInt32 count = blvr::ParseKeyTaps("60:0x1B,63:0x1B", taps, blvr::kKeyTaps, &skipped);
	Check(count == 2 && skipped == 0 && taps[0].atMs == 60000 && taps[0].key == 0x1B && taps[1].atMs == 63000,
	      "seconds and a key, separated by commas");
	count = blvr::ParseKeyTaps(" 63 : R , 1.25:F9 ", taps, blvr::kKeyTaps, &skipped);
	Check(count == 2 && skipped == 0 && taps[0].atMs == 1250 && taps[0].key == 0x78 && taps[1].atMs == 63000 &&
	          taps[1].key == 'R',
	      "spaces around the parts, fractions of a second, put in time order");
	count = blvr::ParseKeyTaps("x:R,60,60:Bogus,,5:,:R,7:A", taps, blvr::kKeyTaps, &skipped);
	Check(count == 1 && skipped == 6 && taps[0].atMs == 7000 && taps[0].key == 'A',
	      "an entry that is not seconds and a known key is left out, and counted");
	count = blvr::ParseKeyTaps("1:A,2:A,3:A", taps, 2, &skipped);
	Check(count == 2 && skipped == 1 && taps[1].atMs == 2000, "no more than there is room for");
	Check(blvr::ParseKeyTaps("", taps, blvr::kKeyTaps, &skipped) == 0 && skipped == 0 &&
	          blvr::ParseKeyTaps(nullptr, taps, blvr::kKeyTaps, &skipped) == 0 && skipped == 0,
	      "no setting: no taps");
}

void TestTapsSent() {
	std::printf("Keys tapped for a test: what the game is sent\n");
	blvr::KeyTaps taps;
	UInt32 skipped = 0;
	taps.count = blvr::ParseKeyTaps("60:0x1B,60:R", taps.taps, blvr::kKeyTaps, &skipped);
	UInt32 key = 0;
	Check(taps.OnTick(59999, key) == KeyHold::Step::None, "before its time: nothing");
	Check(taps.OnTick(60000, key) == KeyHold::Step::Press && key == 0x1B, "at its time: pressed");
	Check(taps.OnTick(60010, key) == KeyHold::Step::Release && key == 0x1B, "the next tick: let go");
	Check(taps.OnTick(60020, key) == KeyHold::Step::Press && key == 'R',
	      "a second tap of the same time: a tick later, one key event a tick");
	Check(taps.OnTick(60030, key) == KeyHold::Step::Release && key == 'R', "and let go");
	Check(taps.OnTick(60040, key) == KeyHold::Step::None && taps.OnTick(999999, key) == KeyHold::Step::None,
	      "all tapped: nothing more");
	blvr::KeyTaps late;
	late.count = blvr::ParseKeyTaps("5:A", late.taps, blvr::kKeyTaps, &skipped);
	Check(late.OnTick(9000, key) == KeyHold::Step::Press && key == 'A', "a tap first seen late is still made");
	blvr::KeyTaps none;
	Check(none.OnTick(5000, key) == KeyHold::Step::None, "no taps: nothing");
}

}  // namespace

int main() {
	TestNames();
	TestLatch();
	TestChord();
	TestHold();
	TestTapsParsed();
	TestTapsSent();
	if (g_failures != 0) {
		std::printf("%d check(s) failed\n", g_failures);
		return 1;
	}
	std::printf("all checks passed\n");
	return 0;
}
