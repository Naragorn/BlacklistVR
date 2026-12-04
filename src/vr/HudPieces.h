#pragma once

#include "core/Types.h"
#include "vr/ChasmLink.h"

namespace blvr::vr {

// The game's interface in pieces ([VR] HudPieces, on the Chasm runtime): the
// ammunition at the gun, the gadget and the radar at the off hand's wrist,
// the objective and the prompts where the runtime puts hints and prompts,
// the rest not drawn - the framework's way (READ: its protocol's hud.rs, the
// roles; its runtime's hud.rs, place: the ammunition beside the sight while
// a hand holds a gun, the status pieces at the wrist while its palm is up and
// looked at). Only in first person, where the hands hold the game; elsewhere
// the one panel as before. Pure; the caller is vr/FigureHideGame.cpp.
//
// Where Blacklist draws them, as shares of its interface's picture (MEASURED
// from 100 captures of the interface's alpha, runs win-chasm-hud and others;
// the gadget's and the objective's right ends grow with their text, so they
// are given room - GUESSED):
//   the weapon's box with its rounds, bottom right   0.816 0.861 0.919 0.956
//   the gadget's box, bottom left of the middle      0.163 0.861 0.340 0.935
//   the radar, bottom left                           0.047 0.756 0.153 0.939
//   the objective, top left                          0.053 0.100 0.320 0.183
//   a prompt ("[SPACE] USE SMI"), above the radar     0.056 0.672 0.220 0.706

constexpr UInt32 kMostHudPieces = 8;

inline chasm::LinkHudPiece HudPiece(UInt32 role, float u0, float v0, float u1, float v1) {
	chasm::LinkHudPiece piece;
	piece.role = role;
	piece.uv[0] = u0;
	piece.uv[1] = v0;
	piece.uv[2] = u1;
	piece.uv[3] = v1;
	return piece;
}

// The pieces for now into `out` (kMostHudPieces of room), their count, and
// the layout's flags; 0 and 0: the one panel.
inline UInt32 HudPiecesFor(bool wanted, bool firstPerson, chasm::LinkHudPiece* out, UInt32& flags) {
	flags = 0;
	if (!wanted || !firstPerson) {
		return 0;
	}
	flags = chasm::kHudRestHidden;
	out[0] = HudPiece(chasm::kHudAmmo, 0.816f, 0.861f, 0.919f, 0.956f);
	out[1] = HudPiece(chasm::kHudStatus, 0.163f, 0.861f, 0.340f, 0.935f);
	out[2] = HudPiece(chasm::kHudStatus, 0.047f, 0.756f, 0.153f, 0.939f);
	out[3] = HudPiece(chasm::kHudHints, 0.053f, 0.100f, 0.320f, 0.183f);
	out[4] = HudPiece(chasm::kHudPrompts, 0.056f, 0.672f, 0.220f, 0.706f);
	return 5;
}

}  // namespace blvr::vr
