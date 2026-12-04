#pragma once

#include "core/Settings.h"
#include "core/Types.h"
#include "game/GameImage.h"
#include "game/Sites.h"

namespace blvr::vr {

// The game's side of vr/FigureHide.h: the calls into the game that leave the
// player's figure out of the player's viewport, and the log's check that
// they arrived.

// Finds the game's two functions. Without them the figure stays drawn in
// first person, and the log says so.
void InstallFigureHide(const game::GameImage& image, const game::SiteTable& sites, const Settings& settings);

// Once a tick, on the game's thread, before the tick's renders. Whether the
// figure is left out of the picture or posed by the runtime's body is
// decided here by the settings (vr/FigureHide.h, FigureUnwanted,
// FigurePosed). `follows`: the game's camera follows the figure.
// `viewActor`: the actor the player's view was last rendered for.
void UpdateFigureHide(const Settings& settings, bool follows, void* viewActor, void* viewport, UInt32 tick);

}  // namespace blvr::vr
