// Checks a VR session's hold on the game's frame choice (vr/FrameOptions.h):
// what is applied, what is remembered as the player's, what goes to disk.

#include <cstdio>
#include <cstring>

#include "vr/FrameOptions.h"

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

using namespace blvr::vr;

constexpr FrameChoiceLayout kLayout{0x74, 0x84, 0x94};
constexpr UInt32 kBlockSize = 0x154;

FrameChoice Players() {
	FrameChoice choice;
	choice.mode = 1;
	choice.width[0] = 1280;
	choice.height[0] = 720;
	choice.width[1] = 3840;
	choice.height[1] = 2160;
	choice.width[2] = 2560;
	choice.height[2] = 1440;
	return choice;
}

void TestBlock() {
	std::printf("The choice in an options block\n");
	UInt8 block[kBlockSize];
	std::memset(block, 0xAA, sizeof(block));
	WriteChoice(block, kLayout, Players());
	const FrameChoice read = ReadChoice(block, kLayout);
	Check(SameChoice(read, Players()), "what is written is read back");
	Check(OptionAt(block, 0x74) == 1 && OptionAt(block, 0x84) == 1280 && OptionAt(block, 0x88) == 3840 &&
	          OptionAt(block, 0x8C) == 2560 && OptionAt(block, 0x94) == 720 && OptionAt(block, 0x98) == 2160 &&
	          OptionAt(block, 0x9C) == 1440,
	      "the mode and a size for each mode, at their places");
	bool untouched = true;
	for (UInt32 i = 0; i < kBlockSize; ++i) {
		const bool ours = (i >= 0x74 && i < 0x78) || (i >= 0x84 && i < 0x90) || (i >= 0x94 && i < 0xA0);
		untouched = untouched && (ours || block[i] == 0xAA);
	}
	Check(untouched, "nothing else in the block is written");

	FrameChoice other = Players();
	Check(SameChoice(other, Players()), "equal choices are the same");
	other.mode = 2;
	Check(!SameChoice(other, Players()), "another mode is another choice");
	other = Players();
	other.width[2] = 1;
	Check(!SameChoice(other, Players()), "another width is another choice");
	other = Players();
	other.height[0] = 1;
	Check(!SameChoice(other, Players()), "another height is another choice");
}

void TestApply() {
	std::printf("A block about to be applied\n");
	FrameSession session;
	Check(!session.Known(), "a new session holds nothing");
	FrameChoice applied = session.OnApply(Players(), FrameSize{2986, 3020}, 0);
	Check(applied.mode == 0 && applied.width[0] == 2986 && applied.height[0] == 3020, "the headset's frame, in a window");
	Check(applied.width[1] == 3840 && applied.height[1] == 2160 && applied.width[2] == 2560 && applied.height[2] == 1440,
	      "the other modes' sizes as they came");
	Check(session.Known() && SameChoice(session.Players(), Players()), "the first block is remembered as the player's");

	// A later block - the applied options with a change, as the menu or
	// Alt+Enter makes them - is not the player's.
	FrameChoice later = applied;
	later.mode = 1;
	applied = session.OnApply(later, FrameSize{2986, 3020}, 0);
	Check(applied.mode == 0 && applied.width[0] == 2986 && applied.height[0] == 3020, "a later request for fullscreen stays a window");
	Check(SameChoice(session.Players(), Players()), "and does not replace the player's choice");

	// Another frame (the scale changed): the new one is applied.
	applied = session.OnApply(later, FrameSize{1494, 1510}, 0);
	Check(applied.width[0] == 1494 && applied.height[0] == 1510, "the frame of the moment is applied");
}

void TestNoFrame() {
	std::printf("Without a frame\n");
	FrameSession session;
	FrameChoice applied = session.OnApply(Players(), FrameSize{}, 0);
	Check(SameChoice(applied, Players()) && !session.Known(), "no frame: the block stays, nothing is remembered");
	applied = session.OnApply(Players(), FrameSize{2986, 0}, 0);
	Check(SameChoice(applied, Players()) && !session.Known(), "a frame with one side missing is none");
	applied = session.OnApply(Players(), FrameSize{0, 3020}, 0);
	Check(SameChoice(applied, Players()) && !session.Known(), "whichever side");
	applied = session.OnApply(Players(), FrameSize{2986, 3020}, 3);
	Check(SameChoice(applied, Players()) && !session.Known(), "a window mode outside the three: the block stays");
	applied = session.OnApply(Players(), FrameSize{2986, 3020}, -1);
	Check(SameChoice(applied, Players()) && !session.Known(), "a negative one likewise");
}

void TestSave() {
	std::printf("A block about to be written to disk\n");
	FrameSession session;
	FrameChoice other = Players();
	other.mode = 2;
	Check(SameChoice(session.OnSave(other), other), "before the session holds a choice the block is written as it is");
	const FrameChoice applied = session.OnApply(Players(), FrameSize{2986, 3020}, 0);
	Check(SameChoice(session.OnSave(applied), Players()), "the headset's frame does not reach the disk: the player's choice does");
	Check(SameChoice(session.OnSave(other), Players()), "nor does a change made during the session");
}

}  // namespace

int main() {
	TestBlock();
	TestApply();
	TestNoFrame();
	TestSave();
	if (g_failures != 0) {
		std::printf("%d check(s) failed\n", g_failures);
		return 1;
	}
	std::printf("all checks passed\n");
	return 0;
}
