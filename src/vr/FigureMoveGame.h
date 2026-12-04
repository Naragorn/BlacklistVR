#pragma once

#include "game/GameImage.h"
#include "vr/FigureMove.h"

namespace blvr::vr {

// What the player's figure is doing, read from its state machines
// (game/EngineLayout.h, kPawnStateMachines; vr/FigureMove.h the decision).
// Only with the framework's runtime (vr/HandInputGame.cpp asks): without it
// nothing here reads anything.

void InstallFigureMove(const game::GameImage& image);

// At the tick's start, on the game's thread. `figure`: the player's figure or
// null. The move of the first machine (the one the game's own cover checks
// ask); the log says each machine's state whenever it changes.
Move FigureMoveNow(void* figure);

}  // namespace blvr::vr
