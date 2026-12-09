#pragma once

#include "core/Settings.h"
#include "game/EngineTypes.h"
#include "game/GameImage.h"
#include "game/Sites.h"

namespace blvr::vr {

// A probe of the figure's bones: whether what the plugin writes into the
// bones of the player's figure is what the game draws - the first step to
// posing the figure by the player's body (docs/status.md, "Sam's body").
// With [Debug] BoneProbe=<a bone's name> the figure's skeleton is written to
// the log once, and from BoneProbeFrom to BoneProbeUntil that bone and every
// bone under it get the scale BoneProbeScale in the world, after the game
// has worked its bones out (game/Sites.h, AnimWorldPose). Without the
// setting nothing here is hooked or read.

void InstallFigureBones(const game::GameImage& image, const game::SiteTable& sites, const Settings& settings);

// Each tick, on the game's thread. `figure`: the player's figure or null.
// `posed`: it is posed by the runtime's body now (vr/FigureHide.h,
// FigurePosed) - with [VR] FigureBody it is then drawn without its head and
// with its arms to the player's hands (vr/FigureArms.h), and the runtime
// draws no body of its own.
void UpdateFigureBones(const Settings& settings, void* figure, bool posed);

// While the figure is posed: where its eyes are from its place, followed
// smoothly (vr/ViewBase.h, EyesFollow) - the view stands there. False
// otherwise.
bool FigureEyesNow(game::Vector& eyes);

// While the figure is posed: its eyes over its feet, metres (vr/FigureCrouch.h,
// EyesOverFeet). 0 otherwise.
float FigureEyesOverFeetNow();

// How far the view is held up now while the player's duck crouches Sam
// (metres; vr/FigureCrouch.h, ViewHold).
float FigureViewHoldNow();

// While the figure is posed: the yaw the player's body faces (the runtime's
// hips), the engine's units - the figure is turned to it as it walks
// (vr/DirectWalkGame.h). False otherwise.
bool FigureFacingNow(SInt32& yaw);

}  // namespace blvr::vr
