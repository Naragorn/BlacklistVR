// The interface in pieces at the gun and the wrist (vr/HudPieces.h).

#include <cstdio>

#include "vr/HudPieces.h"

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

UInt32 CountOf(const chasm::LinkHudPiece* pieces, UInt32 count, UInt32 role) {
	UInt32 n = 0;
	for (UInt32 i = 0; i < count; ++i) {
		n += pieces[i].role == role ? 1u : 0u;
	}
	return n;
}

void Pieces() {
	std::printf("Which pieces\n");
	chasm::LinkHudPiece pieces[kMostHudPieces];
	UInt32 flags = 99;
	Check(HudPiecesFor(false, true, pieces, flags) == 0 && flags == 0, "not set: one panel as before");
	Check(HudPiecesFor(true, false, pieces, flags) == 0 && flags == 0, "third person: one panel - no hands hold the game");
	const UInt32 count = HudPiecesFor(true, true, pieces, flags);
	Check(count == 5 && flags == chasm::kHudRestHidden, "first person: five pieces, the rest of the interface not drawn");
	Check(CountOf(pieces, count, chasm::kHudAmmo) == 1 && CountOf(pieces, count, chasm::kHudStatus) == 2,
	      "the ammunition at the gun; the gadget and the radar at the wrist");
	Check(CountOf(pieces, count, chasm::kHudHints) == 1 && CountOf(pieces, count, chasm::kHudPrompts) == 1,
	      "the objective and the prompts where the runtime puts hints and prompts");
	bool inside = true;
	for (UInt32 i = 0; i < count; ++i) {
		const float* uv = pieces[i].uv;
		inside = inside && uv[0] >= 0.0f && uv[1] >= 0.0f && uv[2] <= 1.0f && uv[3] <= 1.0f && uv[0] < uv[2] && uv[1] < uv[3];
	}
	Check(inside, "every rectangle inside the picture, not empty");
	Check(pieces[0].role == chasm::kHudAmmo && pieces[0].uv[0] > 0.8f && pieces[0].uv[1] > 0.85f, "the ammunition: bottom right");
}

}  // namespace

int main() {
	Pieces();
	std::printf(g_failed == 0 ? "all passed\n" : "%d failed\n", g_failed);
	return g_failed == 0 ? 0 : 1;
}
