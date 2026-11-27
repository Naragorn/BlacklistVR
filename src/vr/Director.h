#pragma once

#include "core/Settings.h"
#include "game/GameImage.h"
#include "game/Sites.h"

namespace blvr::vr {

// Turns the game's frame into the headset's: the conductor of everything VR
// does in a tick.
//
// The shape (docs/architecture.md has the reasons):
//   - The VR runtime starts where the game reads its renderer settings, and
//     only when it starts does the game's renderer run on the game's own
//     thread (its [l3d] Threading taken as false). A frame is then one call:
//     RenderViewport draws the world, the interface and presents.
//   - Every tick that call is made once for each eye (Stereo) or for one eye
//     in turn (AER, vr/StereoPlan.h). The head's pose is taken once a tick,
//     just before.
//   - Inside it, where the player's view is built (SubmitView), the view's
//     place and direction become the eye's, and the viewport's projection
//     the eye's frustum; all put back afterwards, so nothing of the game's
//     own reckoning sees them.
//   - The engine renders what a tick queued one frame later; for an eye the
//     command queues are flipped before its render, so its picture shows the
//     view just submitted (RenderFrameHook in Director.cpp).
//   - Where the frame is presented its picture is copied into the eye's
//     texture; the left eye's also goes to the monitor.
//   - At the end of the tick both textures go to the compositor.
// Without a runtime nothing is changed and the game runs flat.
void InstallDirector(const game::GameImage& image, const game::SiteTable& sites, const Settings& settings);

// The actor the player's view was last rendered for - the player's figure -
// or null. For the reconnaissance probes.
void* PlayerFigure();

}  // namespace blvr::vr
