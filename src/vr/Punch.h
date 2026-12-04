#pragma once

#include "core/Types.h"
#include "game/EngineTypes.h"

namespace blvr::vr {

// A guard knocked out by a punch of the player's hand, without the game's
// takedown ([VR] PunchKnockOut). Pure; the caller is vr/PunchGame.cpp.
//
// The framework's strike (a hand thrust forward fast) presses hand to hand
// (vr/HandInput.h). With this set, the press first looks for a guard the
// fist is at: within 0.45 m across of the guard's place (the middle of its
// body) and from 0.6 m under it to 0.9 m over it - chest to head. One there
// is knocked out the game's own way: its Kill (AEPawn's vtable +618h, the
// end of the game's own non-lethal takedowns, READ 2026-12-04 in
// UStealthKillState 0x0153BF20 and UHumanShieldBagAndTagState 0x015D3F80)
// with hand to hand, silent and non-lethal; the game's takedown button is
// then not pressed. None there: the press is the game's, as before.

constexpr float kPunchAcrossMetres = 0.45f;
constexpr float kPunchBelowMetres = 0.6f;
constexpr float kPunchAboveMetres = 0.9f;

// The damage's details (READ: the game's formatter 0x0092B7F0): method 3,
// hand to hand; extras 1, silent, and 10h, non-lethal - shifted by four.
constexpr UInt32 kKnockOutDetails = 3u | ((0x01u | 0x10u) << 4);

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
