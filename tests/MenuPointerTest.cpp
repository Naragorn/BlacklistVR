// The runtime's laser on the menu's panel as the game's mouse (vr/MenuPointer.h).

#include <cmath>
#include <cstdio>

#include "vr/MenuPointer.h"

using namespace blvr;
using namespace blvr::vr;
using blvr::vr::chasm::LinkHands;

namespace {

int g_failed = 0;

void Check(bool ok, const char* what) {
	std::printf("  %s %s\n", ok ? "ok  " : "FAIL", what);
	if (!ok) {
		++g_failed;
	}
}

bool Near(float a, float b) { return std::fabs(a - b) < 1e-3f; }

LinkHands Hands(UInt32 flags, float u = 0.5f, float v = 0.5f) {
	LinkHands hands;
	hands.flags = flags;
	hands.cursorUv[0] = u;
	hands.cursorUv[1] = v;
	return hands;
}

constexpr UInt32 kOnPanel = chasm::kHandsMenuMode | chasm::kHandsCursor;
constexpr UInt32 kPulled = kOnPanel | chasm::kHandsCursorDown;

// The menu's part of a 1920x1200 frame: its 16:9 middle.
const PixelRect kPart = {0, 60, 1920, 1080};

void Place() {
	std::printf("Where the cursor goes\n");
	MenuPointer pointer;
	LinkHands hands = Hands(kOnPanel, 0.25f, 0.5f);
	PointerWish wish = pointer.Update(&hands, kPart);
	Check(wish.place, "the laser on the panel places the cursor");
	Check(Near(wish.x, 480.0f) && Near(wish.y, 600.0f), "at the frame's pixel of the panel's point (the part's place added)");
	hands = Hands(kOnPanel, -0.2f, 1.4f);
	wish = pointer.Update(&hands, kPart);
	Check(Near(wish.x, 0.0f) && Near(wish.y, 1140.0f), "a point past the panel's edge is held at the edge");
	hands = Hands(chasm::kHandsMenuMode);
	Check(!pointer.Update(&hands, kPart).place, "the laser off the panel leaves the cursor where it is");
	hands = Hands(chasm::kHandsCursor);
	Check(!pointer.Update(&hands, kPart).place, "no menu: no cursor");
	Check(!pointer.Update(nullptr, kPart).place, "no hands: no cursor");
	hands = Hands(kOnPanel);
	Check(!pointer.Update(&hands, PixelRect{}).place, "no menu picture handed over: nowhere to put it");
}

void Click() {
	std::printf("The click\n");
	MenuPointer pointer;
	LinkHands hands = Hands(kOnPanel);
	Check(pointer.Update(&hands, kPart).click == 0, "pointing alone clicks nothing");
	hands = Hands(kPulled);
	Check(pointer.Update(&hands, kPart).click == 1, "the trigger pulled: the button goes down");
	Check(pointer.Down(), "and is held");
	Check(pointer.Update(&hands, kPart).click == 0, "held: no second press");
	hands = Hands(kOnPanel);
	Check(pointer.Update(&hands, kPart).click == -1, "let go: the button comes up");
	Check(!pointer.Down(), "and is up");
	Check(pointer.Update(&hands, kPart).click == 0, "up stays up");

	std::printf("A click that loses its panel\n");
	hands = Hands(kPulled);
	pointer.Update(&hands, kPart);
	hands = Hands(chasm::kHandsMenuMode | chasm::kHandsCursorDown);
	Check(pointer.Update(&hands, kPart).click == -1, "the laser leaves the panel while pulled: the button comes up");
	hands = Hands(kPulled);
	pointer.Update(&hands, kPart);
	Check(pointer.Update(nullptr, kPart).click == -1, "the hands go away while pulled: the button comes up");
	hands = Hands(kPulled);
	pointer.Update(&hands, kPart);
	hands = Hands(chasm::kHandsCursor | chasm::kHandsCursorDown);
	Check(pointer.Update(&hands, kPart).click == -1, "the menu closes while pulled: the button comes up");
	Check(pointer.Update(nullptr, kPart).click == 0, "nothing more after that");
	hands = Hands(kPulled);
	Check(pointer.Update(&hands, PixelRect{}).click == 0, "no menu picture: no click");
}

void Keep() {
	std::printf("The game's own release of the button\n");
	MenuPointer pointer;
	Check(!pointer.KeepsDown(kMouseLeft, 5, 5), "nothing held: nothing kept");
	LinkHands hands = Hands(kPulled);
	pointer.Update(&hands, kPart);
	Check(pointer.KeepsDown(kMouseLeft, 5, 5), "held: the game's release of the button is kept from it");
	Check(!pointer.KeepsDown(kMouseLeft, 1, 5), "a press is not");
	Check(!pointer.KeepsDown(0xC8, 5, 5), "another key's release is not");
	hands = Hands(kOnPanel);
	pointer.Update(&hands, kPart);
	Check(!pointer.KeepsDown(kMouseLeft, 5, 5), "let go: the release goes through");
}

}  // namespace

int main() {
	Place();
	Click();
	Keep();
	std::printf(g_failed == 0 ? "all passed\n" : "%d failed\n", g_failed);
	return g_failed == 0 ? 0 : 1;
}
