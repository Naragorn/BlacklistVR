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
	std::printf("Sam's stance from the game's camera\n");
	const Crouch none;
	Crouch c = CrouchOfCamera(true, 2, 2, none);
	Check(c.known && c.crouched, "kind 2, mode 2: crouching");
	c = CrouchOfCamera(true, 2, 3, none);
	Check(c.known && c.crouched, "mode 3: aiming from the crouch");
	c = CrouchOfCamera(true, 2, 10, {true, true});
	Check(c.known && !c.crouched, "mode 10: standing, whatever was before");
	c = CrouchOfCamera(true, 2, 11, {true, true});
	Check(c.known && !c.crouched, "mode 11: aiming standing");
	const Crouch down{true, true};
	c = CrouchOfCamera(true, 4, 0, down);
	Check(c.known && c.crouched, "a blend between two cameras: the last known stays");
	c = CrouchOfCamera(true, 2, 90, down);
	Check(c.known && c.crouched, "another mode of the figure's camera (cover, a climb): the last known stays");
	c = CrouchOfCamera(true, 3, 384, down);
	Check(c.known && c.crouched, "a menu: the last known stays");
	c = CrouchOfCamera(false, 2, 10, down);
	Check(c.known && c.crouched, "no camera to read: the last known stays");
	c = CrouchOfCamera(true, 8, 249, none);
	Check(!c.known && !c.crouched, "nothing known yet and a shot the game directs: still nothing known");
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
}

}  // namespace

int main() {
	Stance();
	Height();
	View();
	std::printf(g_failed == 0 ? "all passed\n" : "%d FAILED\n", g_failed);
	return g_failed == 0 ? 0 : 1;
}
