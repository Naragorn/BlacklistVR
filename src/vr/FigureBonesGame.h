#pragma once

#include "core/Settings.h"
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
void UpdateFigureBones(void* figure);

}  // namespace blvr::vr
