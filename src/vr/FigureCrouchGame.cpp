#include "vr/FigureCrouchGame.h"

#include <cmath>

#include "core/Log.h"
#include "core/Readable.h"
#include "game/EngineLayout.h"
#include "vr/FigureBonesGame.h"
#include "vr/FigureCrouch.h"
#include "vr/Runtime.h"

namespace blvr::vr {
namespace {

Crouch g_crouch;
SInt32 g_stanceSaid = -99;
float g_compSaid = 0.0f;

}  // namespace

void UpdateFigureCrouch(void* figure, bool follows) {
	const bool known = figure != nullptr && mem::Readable(figure, game::kPawnStance + sizeof(SInt32));
	const SInt32 stance = known ? game::Field<SInt32>(figure, game::kPawnStance) : -1;
	const Crouch crouch = CrouchOfStance(known, stance, g_crouch);
	const float eyes = FigureEyesOverFeetNow();
	if (known && stance != g_stanceSaid) {
		BLVR_LOG("Crouch: Sam's stance is %d (the pawn's +B24h; Sam's eyes %.2f m over his feet) - the runtime is told he %s", stance, eyes,
		         !crouch.known ? "stands (nothing known yet)" : crouch.crouched ? "crouches" : "stands");
		g_stanceSaid = stance;
	}
	g_crouch = crouch;
	RuntimeGameStance(crouch.crouched, eyes);
	// The runtime's holding the view up, each change of 5 cm or more - with
	// Sam's eyes over his feet, which it goes by.
	const float comp = follows ? FigureViewHoldNow() : 0.0f;
	if (std::fabs(comp - g_compSaid) >= 0.05f || (comp == 0.0f && g_compSaid != 0.0f)) {
		BLVR_LOG("Crouch: the view is held up by %.2f m (the runtime's account %.2f m, the player's duck %.2f m; Sam's eyes %.2f m over his feet)", comp,
		         RuntimeHeightComp(), RuntimeDuckDepth(), eyes);
		g_compSaid = comp;
	}
}

}  // namespace blvr::vr
