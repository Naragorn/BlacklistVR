#include "vr/FigureCrouchGame.h"

#include <cmath>

#include "core/Log.h"
#include "vr/FigureBonesGame.h"
#include "vr/FigureCrouch.h"
#include "vr/GazeHooks.h"
#include "vr/Runtime.h"

namespace blvr::vr {
namespace {

Crouch g_crouch;
float g_compSaid = 0.0f;

}  // namespace

void UpdateFigureCrouch(bool follows) {
	const CameraDoing doing = CameraDoingNow();
	const Crouch crouch = CrouchOfCamera(doing.known, doing.kind, doing.mode, g_crouch);
	if (crouch.known != g_crouch.known || crouch.crouched != g_crouch.crouched) {
		BLVR_LOG("Crouch: Sam %s (the camera's kind %d, mode %d) - the runtime is told so", crouch.crouched ? "crouches" : "stands",
		         doing.kind, doing.mode);
	}
	g_crouch = crouch;
	const float eyes = FigureEyesOverFeetNow();
	RuntimeGameStance(crouch.crouched, eyes);
	// The runtime's holding the view up, each change of 5 cm or more - with
	// Sam's eyes over his feet, which it goes by.
	const float comp = follows ? RuntimeHeightComp() : 0.0f;
	if (std::fabs(comp - g_compSaid) >= 0.05f || (comp == 0.0f && g_compSaid != 0.0f)) {
		BLVR_LOG("Crouch: the runtime holds the view up by %.2f m (Sam's eyes %.2f m over his feet)", comp, eyes);
		g_compSaid = comp;
	}
}

}  // namespace blvr::vr
