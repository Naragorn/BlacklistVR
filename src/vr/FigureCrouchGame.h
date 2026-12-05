#pragma once

namespace blvr::vr {

// The game's side of vr/FigureCrouch.h: Sam's stance from his pawn and his
// eyes over his feet from his bones, told to the runtime with every state;
// the runtime's holding the view up said in the log. Nothing with OpenVR.

// Each tick, on the game's thread, after the bones' tick
// (vr/FigureBonesGame.h). `figure`: the player's pawn, or null.
void UpdateFigureCrouch(void* figure, bool follows);

}  // namespace blvr::vr
