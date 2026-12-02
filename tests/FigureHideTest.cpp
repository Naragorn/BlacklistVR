// Checks when the player's figure is kept out of the eyes' pictures and when
// it is shown again (vr/FigureHide.h).

#include <cstdio>

#include "vr/FigureHide.h"

namespace {

using namespace blvr;
using namespace blvr::vr;

int g_failures = 0;

void Check(bool condition, const char* what) {
	if (condition) {
		std::printf("  ok    %s\n", what);
	} else {
		std::printf("  FAIL  %s\n", what);
		++g_failures;
	}
}

bool Is(const FigureOrder& order, FigureStep step, void* figure, void* viewport) {
	return order.step == step && order.figure == figure && order.viewport == viewport;
}

}  // namespace

int main() {
	int a = 0, b = 0, v = 0, w = 0;
	void* sam = &a;
	void* other = &b;
	void* viewport = &v;
	void* second = &w;

	std::printf("Whether the figure is wanted out of the picture\n");
	Check(FigureUnwanted(true, false, true), "first person, its figure not to be drawn, the camera follows the figure: out");
	Check(!FigureUnwanted(false, false, true), "third person: it stays");
	Check(!FigureUnwanted(true, true, true), "first person with the figure asked to stay: it stays");
	Check(!FigureUnwanted(true, false, false), "a shot the game directs: it stays - the game's camera shows it from outside");

	std::printf("Which actor is a figure\n");
	Check(IsFigureClass(".?AVAEPlayerPawn@@"), "the player's pawn");
	Check(IsFigureClass(".?AVAEPawn@@"), "any pawn");
	Check(!IsFigureClass(".?AVACharacterControl@@"), "the controller the menus' view is rendered for: not a figure");
	Check(!IsFigureClass(""), "no name");
	Check(!IsFigureClass(nullptr), "no class at all");
	Check(!IsFigureClass(".?AVAPaw@@"), "a name that only begins like it");

	std::printf("Hidden and shown again\n");
	FigureHidden hidden;
	Check(Is(PlanFigure(hidden, false, sam, viewport), FigureStep::Nothing, nullptr, nullptr), "nothing hidden, nothing wanted: nothing");
	Check(Is(PlanFigure(hidden, true, sam, viewport), FigureStep::Hide, sam, viewport), "wanted out: hidden for the player's viewport");
	Check(hidden.figure == sam && hidden.viewport == viewport, "and remembered");
	Check(Is(PlanFigure(hidden, true, sam, viewport), FigureStep::Hide, sam, viewport),
	      "every tick again: the game shows it itself now and then, and a new outfit starts shown");
	Check(Is(PlanFigure(hidden, false, sam, viewport), FigureStep::Show, sam, viewport), "no longer wanted out: shown again");
	Check(hidden.figure == nullptr && hidden.viewport == nullptr, "and forgotten");
	Check(Is(PlanFigure(hidden, false, sam, viewport), FigureStep::Nothing, nullptr, nullptr), "shown once, not every tick");

	std::printf("What is not known\n");
	Check(Is(PlanFigure(hidden, true, nullptr, viewport), FigureStep::Nothing, nullptr, nullptr), "no figure: nothing to hide");
	Check(Is(PlanFigure(hidden, true, sam, nullptr), FigureStep::Nothing, nullptr, nullptr), "no viewport: nothing to hide it for");
	PlanFigure(hidden, true, sam, viewport);
	Check(Is(PlanFigure(hidden, true, nullptr, viewport), FigureStep::Nothing, nullptr, nullptr) && hidden.figure == nullptr,
	      "hidden, then the view is no figure's any more (a menu, a new level): forgotten, not touched - it may be gone");
	PlanFigure(hidden, true, sam, viewport);
	Check(Is(PlanFigure(hidden, false, other, viewport), FigureStep::Nothing, nullptr, nullptr) && hidden.figure == nullptr,
	      "hidden, then another figure when it is to be shown: the old one not touched");
	PlanFigure(hidden, true, sam, viewport);
	Check(Is(PlanFigure(hidden, false, sam, second), FigureStep::Nothing, nullptr, nullptr),
	      "hidden, then another viewport when it is to be shown: not touched");
	PlanFigure(hidden, true, sam, viewport);
	Check(Is(PlanFigure(hidden, true, other, viewport), FigureStep::Hide, other, viewport) && hidden.figure == other,
	      "another figure while wanted out: that one hidden, the old one left as it is");

	std::printf("What the node's list says\n");
	UInt32 key = 0x1234;
	UInt32 keys[3] = {0x1111, 0x1234, 0x2222};
	Check(ListHolds(keys, 3, key), "the viewport's key among the node's: hidden for it");
	Check(!ListHolds(keys, 1, key), "not among the first one");
	Check(!ListHolds(keys, 0, key) && !ListHolds(nullptr, 3, key), "an empty list, no list");
	Check(!ListHolds(keys, kListLimit + 1, key), "a count no list of viewports has: not believed");

	if (g_failures != 0) {
		std::printf("%d check(s) failed\n", g_failures);
		return 1;
	}
	std::printf("all checks passed\n");
	return 0;
}
