#pragma once

#include <cmath>

#include "core/Types.h"
#include "game/EngineTypes.h"

namespace blvr::vr {

// A guard knocked out by a punch of the player's hand, without the game's
// takedown ([VR] PunchKnockOut). Pure; the caller is vr/PunchGame.cpp.
//
// The framework's strike (a hand thrust forward fast) presses hand to hand
// (vr/HandInput.h). With this set, the press first looks for a guard the
// fist is at: within 0.65 m across of the guard's place (the middle of its
// body) and from 0.6 m under it to 0.9 m over it - chest to head. One there
// is knocked out the game's own way: its Kill (AEPawn's vtable +618h, the
// end of the game's own non-lethal takedowns, READ 2026-12-04 in
// UStealthKillState 0x0153BF20 and UHumanShieldBagAndTagState 0x015D3F80)
// with hand to hand, silent and non-lethal; the game's takedown button is
// then not pressed. None there: the press is the game's, as before.
//
// The call is made as UHumanShieldBagAndTagState makes it - the game's one
// non-lethal kill of a standing guard without an animation of the two (READ
// 2026-12-09, 0x015D3F80): the guard's takedown kind (pawn +506h) set to 3
// and no animated reaction asked for (the fifth argument 0: the body falls by
// its own, 0x00C843D0; 1 asks the guard's controller for an animation,
// 0x00C52D20). Until then the plugin asked for the reaction and left +506h.
// SEEN in the headset (2026-12-09): "does not work" - of five strikes one was
// at a guard (the log), and 0.9 s later a guard was still awake within 3 m;
// whether that was the same one the log did not say. The reach was 0.45 m:
// two bodies cannot stand nearer than about 0.7 m, and the runtime counts
// the strike while the fist is still on its way (GUESSED why four missed).

constexpr float kPunchAcrossMetres = 0.65f;
constexpr float kPunchBelowMetres = 0.6f;
constexpr float kPunchAboveMetres = 0.9f;

// The damage's details (READ: the game's formatter 0x0092B7F0): method 3,
// hand to hand; extras 1, silent, and 10h, non-lethal - shifted by four.
constexpr UInt32 kKnockOutDetails = 3u | ((0x01u | 0x10u) << 4);

// How near a fist came to a guard, for the log: the guard nearest across to
// either fist, with how far across and how far the fist is over its place.
struct FistReach {
	int guard = -1;
	float across = 0.0f, over = 0.0f;  // the engine's units
};

inline FistReach NearestToFist(const game::Vector* hands, UInt32 handCount, const game::Vector* guards, UInt32 guardCount) {
	FistReach reach;
	float best = 0.0f;
	for (UInt32 g = 0; g < guardCount; ++g) {
		for (UInt32 h = 0; h < handCount; ++h) {
			const float dx = hands[h].x - guards[g].x, dy = hands[h].y - guards[g].y;
			const float across = dx * dx + dy * dy;
			if (reach.guard < 0 || across < best) {
				best = across;
				reach.guard = static_cast<int>(g);
				reach.over = hands[h].z - guards[g].z;
			}
		}
	}
	reach.across = reach.guard >= 0 ? std::sqrt(best) : 0.0f;
	return reach;
}

// The guard a fist is at: the index into `guards` (their places), or -1.
// The nearest to either fist across wins; a tie, the first.
inline int StruckGuard(const game::Vector* hands, UInt32 handCount, const game::Vector* guards, UInt32 guardCount,
                       float unitsPerMetre) {
	int best = -1;
	float bestAcross = 0.0f;
	const float reach = kPunchAcrossMetres * unitsPerMetre;
	for (UInt32 g = 0; g < guardCount; ++g) {
		for (UInt32 h = 0; h < handCount; ++h) {
			const float dx = hands[h].x - guards[g].x, dy = hands[h].y - guards[g].y, dz = hands[h].z - guards[g].z;
			const float across = dx * dx + dy * dy;
			if (across > reach * reach || dz < -kPunchBelowMetres * unitsPerMetre || dz > kPunchAboveMetres * unitsPerMetre) {
				continue;
			}
			if (best < 0 || across < bestAcross) {
				best = static_cast<int>(g);
				bestAcross = across;
			}
		}
	}
	return best;
}

}  // namespace blvr::vr
