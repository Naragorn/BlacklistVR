// Checks the stand-in gamepad's script (tools/mock-xinput/PadScript.h): the
// lines of the script, the pad at a time, and the numbers XInput reports.

#include <cstdio>

#include "PadScript.h"

namespace {

using namespace blvr;
using namespace blvr::mock;

int g_failures = 0;

void Check(bool condition, const char* what) {
	if (condition) {
		std::printf("  ok    %s\n", what);
	} else {
		std::printf("  FAIL  %s\n", what);
		++g_failures;
	}
}

void TestLines() {
	std::printf("A line of the script\n");
	PadKey key;
	bool malformed = false;
	Check(ParsePadLine("12.5 0 0 0.5 -1", key, &malformed) && !malformed, "seconds and the two sticks");
	Check(key.seconds == 12.5f && key.leftX == 0.0f && key.rightX == 0.5f && key.rightY == -1.0f, "their values");
	Check(key.buttons == 0 && key.leftTrigger == 0.0f && key.rightTrigger == 0.0f, "no buttons, no triggers unless given");
	Check(ParsePadLine("3 0 1 0 0 0x1010 0.25 1", key, &malformed) && !malformed, "buttons in hexadecimal and the triggers");
	Check(key.buttons == 0x1010 && key.leftY == 1.0f && key.leftTrigger == 0.25f && key.rightTrigger == 1.0f, "their values");
	Check(!ParsePadLine("# a comment", key, &malformed) && !malformed, "a comment is no key and no mistake");
	Check(!ParsePadLine("   ", key, &malformed) && !malformed, "an empty line likewise");
	Check(!ParsePadLine("3 0 1 0", key, &malformed) && malformed, "too few numbers: a mistake");
	malformed = false;
	Check(!ParsePadLine("x 0 0 0 0", key, &malformed) && malformed, "no number where one belongs: a mistake");
	malformed = false;
	Check(!ParsePadLine("-1 0 0 0 0", key, &malformed) && malformed, "a time before the start: a mistake");
}

void TestScript() {
	std::printf("The script\n");
	const PadScript script = ParsePadScript("# the right stick\n10 0 0 1 0\n\n20 0 0 0 0.5 0x20\nbroken line\n15 0 0 0 0\n");
	Check(script.count == 3 && script.malformed == 1, "three keys kept, one line counted as malformed");
	Check(script.keys[0].seconds == 10.0f && script.keys[1].seconds == 15.0f && script.keys[2].seconds == 20.0f, "in the order of time");
	Check(PadKeyAt(script, 5.0f).rightX == 0.0f && PadKeyAt(script, 5.0f).buttons == 0, "before the first key: a pad at rest");
	Check(PadKeyAt(script, 10.0f).rightX == 1.0f && PadKeyAt(script, 14.9f).rightX == 1.0f, "a key holds from its time on");
	Check(PadKeyAt(script, 15.0f).rightX == 0.0f, "until the next one");
	Check(PadKeyAt(script, 99.0f).rightY == 0.5f && PadKeyAt(script, 99.0f).buttons == 0x20, "the last key holds for good");
	const PadScript empty = ParsePadScript(nullptr);
	Check(empty.count == 0 && PadKeyAt(empty, 1.0f).leftX == 0.0f, "no script: a pad at rest");

	char many[kPadKeys * 16 + 64];
	int length = 0;
	for (UInt32 i = 0; i < kPadKeys + 5; ++i) {
		length += std::snprintf(many + length, sizeof(many) - static_cast<size_t>(length), "%u 0 0 0 0\n", i);
	}
	const PadScript full = ParsePadScript(many);
	Check(full.count == kPadKeys && full.dropped == 5, "more keys than there is room for are counted, not kept");
}

void TestReport() {
	std::printf("What XInput reports\n");
	PadKey key;
	key.leftX = 1.0f;
	key.leftY = -1.0f;
	key.rightX = 0.5f;
	key.rightY = 2.0f;  // out of range
	key.leftTrigger = 0.5f;
	key.rightTrigger = 7.0f;
	key.buttons = 0x12345;
	const PadReport report = ToReport(key);
	Check(report.leftX == 32767 && report.leftY == -32767, "a stick pushed all the way: 32767 either side");
	Check(report.rightX == 16384 || report.rightX == 16383, "half way");
	Check(report.rightY == 32767, "more than all the way is all the way");
	Check(report.leftTrigger == 128 || report.leftTrigger == 127, "a trigger half pulled");
	Check(report.rightTrigger == 255, "a trigger is at most 255");
	Check(report.buttons == 0x2345, "the buttons are sixteen bits");
	Check(SameReport(report, ToReport(key)), "the same key gives the same report");
	key.buttons = 0;
	Check(!SameReport(report, ToReport(key)), "another button state is another report");
}

}  // namespace

int main() {
	TestLines();
	TestScript();
	TestReport();
	if (g_failures != 0) {
		std::printf("%d check(s) failed\n", g_failures);
		return 1;
	}
	std::printf("all checks passed\n");
	return 0;
}
