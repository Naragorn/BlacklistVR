// The figure's bones: one found by name, the bones under it (vr/FigureBones.h).

#include <cstdio>

#include "vr/FigureBones.h"

using namespace blvr;
using namespace blvr::vr;

namespace {

int g_failed = 0;

void Check(bool ok, const char* what) {
	std::printf("  %s %s\n", ok ? "ok  " : "FAIL", what);
	if (!ok) {
		++g_failed;
	}
}

void Names() {
	std::printf("A bone by its name\n");
	const char* const names[] = {"Root", "Hips", "Spine", "Neck", "Head", "HeadNub"};
	Check(BoneNamed(names, 6, "Head") == 4, "Head: the fifth");
	Check(BoneNamed(names, 6, "head") == 4 && BoneNamed(names, 6, "HEAD") == 4, "whatever the case");
	Check(BoneNamed(names, 6, "Hea") == -1 && BoneNamed(names, 6, "HeadNubs") == -1, "the whole name, no more, no less");
	Check(BoneNamed(names, 6, "Tail") == -1, "none of that name: -1");
	Check(BoneNamed(names, 0, "Head") == -1 && BoneNamed(nullptr, 6, "Head") == -1, "no bones: -1");
	Check(BoneNamed(names, 6, nullptr) == -1 && BoneNamed(names, 6, "") == -1, "no name asked: -1");
	const char* const gaps[] = {nullptr, "Head"};
	Check(BoneNamed(gaps, 2, "Head") == 1, "a bone whose name was not read is passed over");
}

void Under() {
	std::printf("The bones under one\n");
	//   0 Root - 1 Hips - 2 Spine - 3 Neck - 4 Head - 5 HeadNub
	//                            \- 6 LArm - 7 LHand
	//                     4 Head - 8 Jaw
	const SInt16 parents[] = {-1, 0, 1, 2, 3, 4, 2, 6, 4};
	bool under[9] = {};
	Check(SubtreeOf(parents, 9, 4, under) == 3 && under[4] && under[5] && under[8] && !under[3] && !under[6] && !under[7],
	      "the head: itself, its nub and the jaw");
	Check(SubtreeOf(parents, 9, 0, under) == 9, "the root: all of them");
	Check(SubtreeOf(parents, 9, 7, under) == 1 && under[7] && !under[6], "a leaf: itself alone");
	Check(SubtreeOf(parents, 9, 2, under) == 7 && !under[0] && !under[1], "the spine: all but the root and the hips");
}

void Refusals() {
	std::printf("What is not a skeleton\n");
	const SInt16 parents[] = {-1, 0, 1};
	bool under[3] = {true, true, true};
	Check(SubtreeOf(parents, 3, -1, under) == 0 && !under[0] && !under[1] && !under[2], "no bone asked: none, the marks cleared");
	Check(SubtreeOf(parents, 3, 3, under) == 0, "a bone past the end: none");
	Check(SubtreeOf(nullptr, 3, 0, under) == 0 && SubtreeOf(parents, 3, 0, nullptr) == 0, "nothing to read or to mark: none");
	const SInt16 loop[] = {-1, 2, 1, 1};
	bool marked[4] = {};
	Check(SubtreeOf(loop, 4, 0, marked) == 1 && marked[0] && !marked[1] && !marked[2] && !marked[3],
	      "a loop of parents ends: those in it are not under the root");
	const SInt16 wild[] = {-1, 0, 40, 2};
	bool wildMarked[4] = {};
	Check(SubtreeOf(wild, 4, 0, wildMarked) == 2 && !wildMarked[2] && !wildMarked[3], "a parent past the end: not under anything");
	const SInt16 later[] = {-1, 2, 0};
	bool laterMarked[3] = {};
	Check(SubtreeOf(later, 3, 2, laterMarked) == 2 && laterMarked[1], "a parent after its child is still found");
}

void Window() {
	std::printf("When the probe acts\n");
	Check(!ProbeActs(10.0f, 20.0f, 30.0f) && ProbeActs(20.0f, 20.0f, 30.0f) && ProbeActs(29.9f, 20.0f, 30.0f) &&
	          !ProbeActs(30.0f, 20.0f, 30.0f),
	      "from its first second to before its last");
	Check(ProbeActs(1000.0f, 20.0f, 0.0f) && !ProbeActs(19.0f, 20.0f, 0.0f), "no end: from its first second on");
	Check(ProbeActs(0.0f, 0.0f, 0.0f), "neither: always");
}

}  // namespace

int main() {
	Names();
	Under();
	Refusals();
	Window();
	std::printf(g_failed == 0 ? "all passed\n" : "%d failed\n", g_failed);
	return g_failed == 0 ? 0 : 1;
}
