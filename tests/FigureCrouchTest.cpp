// Sam's stance and height for the runtime's crouch by the player's own
// (vr/FigureCrouch.h).

#include <cmath>
#include <cstdio>

#include "vr/FigureCrouch.h"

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

bool Near(float a, float b) { return std::fabs(a - b) < 1e-4f; }

void Stance() {
	std::printf("Sam's stance from his pawn\n");
	const Crouch none;
	Crouch c = CrouchOfStance(true, 1, none);
	Check(c.known && c.crouched, "1: crouched");
	c = CrouchOfStance(true, 0, {true, true});
	Check(c.known && !c.crouched, "0: standing, whatever was before");
	const Crouch down{true, true};
	c = CrouchOfStance(true, 3, down);
	Check(c.known && c.crouched, "3, in cover: the last known stays");
	c = CrouchOfStance(true, 2, {true, false});
	Check(c.known && !c.crouched, "another value: the last known stays");
	c = CrouchOfStance(false, 1, {true, false});
	Check(c.known && !c.crouched, "no pawn to read: the last known stays");
	c = CrouchOfStance(true, 7, none);
	Check(!c.known && !c.crouched, "nothing known yet and a value of no meaning: still nothing known");
}

void Height() {
	std::printf("Sam's eyes over his feet\n");
	Check(Near(EyesOverFeet(true, 160.0f, 3.0f, 5.0f, 100.0f), 1.57f), "from the lower toe up to the eyes, in metres");
	Check(Near(EyesOverFeet(true, 160.0f, 9.0f, 4.0f, 100.0f), 1.56f), "either toe can be the lower");
	Check(EyesOverFeet(false, 160.0f, 3.0f, 5.0f, 100.0f) == 0.0f, "the bones not seen: 0");
	Check(EyesOverFeet(true, 160.0f, 3.0f, 5.0f, 0.0f) == 0.0f, "no scale: 0");
	Check(EyesOverFeet(true, 0.0f, 3.0f, 5.0f, 100.0f) == 0.0f, "eyes under the feet (a model not made yet): 0, never below");
}

void View() {
	std::printf("The eyes the view follows\n");
	const game::Vector eyes{15.0f, 11.0f, 28.0f};
	game::Vector v = EyesForView(eyes, 0.0f, 100.0f);
	Check(Near(v.x, 15.0f) && Near(v.y, 11.0f) && Near(v.z, 28.0f), "no compensation: Sam's own eyes");
	v = EyesForView(eyes, 0.45f, 100.0f);
	Check(Near(v.x, 15.0f) && Near(v.z, 73.0f), "the duck crouched Sam: held up by as far as his eyes went down");
	v = EyesForView(eyes, -0.2f, 100.0f);
	Check(Near(v.z, 28.0f), "a compensation below 0 is none: the runtime only ever holds the view up");
	v = EyesForView(eyes, 0.45f, 0.0f);
	Check(Near(v.z, 28.0f), "no scale: none");
	std::printf("How far the view is held up\n");
	Check(Near(ViewHold(0.79f, 0.08f, false), 0.79f), "the framework's way: by all Sam's eyes went down");
	Check(Near(ViewHold(0.79f, 0.08f, true), 0.08f), "the duck lowers the view: held up by the real duck only - the view at Sam's eyes");
	Check(Near(ViewHold(0.79f, 0.95f, true), 0.79f), "a real crouch deeper than Sam's: by Sam's own, the view one to one below");
	Check(Near(ViewHold(0.30f, 0.10f, true), 0.10f), "Sam half down, the duck made: by the duck");
	Check(Near(ViewHold(0.05f, 0.10f, true), 0.05f), "Sam's eyes only starting down: no more than they went");
	Check(Near(ViewHold(0.0f, 0.10f, true), 0.0f) && Near(ViewHold(0.79f, -0.1f, true), 0.0f), "no compensation or no duck: none");
}

}  // namespace

int main() {
	Stance();
	Height();
	View();
	std::printf(g_failed == 0 ? "all passed\n" : "%d FAILED\n", g_failed);
	return g_failed == 0 ? 0 : 1;
}
