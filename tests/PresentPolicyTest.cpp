// Checks what the game is told about a present (render/PresentPolicy.h).

#include <cstdio>

#include "render/PresentPolicy.h"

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

void TestAnswers() {
	using namespace blvr::render;
	std::printf("Present answers\n");
	const long failed = static_cast<long>(0x887A0005);  // DXGI_ERROR_DEVICE_REMOVED

	Check(PresentAnswer(kPresentOk, false) == kPresentOk, "flat, shown: as it is");
	Check(PresentAnswer(kPresentOccluded, false) == kPresentOccluded, "flat, window occluded: the game is told so");
	Check(PresentAnswer(failed, false) == failed, "flat, an error: as it is");

	Check(PresentAnswer(kPresentOk, true) == kPresentOk, "headset, shown: as it is");
	Check(PresentAnswer(kPresentOccluded, true) == kPresentOk, "headset, window occluded: the game is not told");
	Check(PresentAnswer(failed, true) == failed, "headset, an error: still an error");
}

}  // namespace

int main() {
	TestAnswers();
	if (g_failures != 0) {
		std::printf("%d check(s) failed\n", g_failures);
		return 1;
	}
	std::printf("all checks passed\n");
	return 0;
}
