#pragma once

namespace blvr::vr {

// The game's side of vr/FigureCrouch.h: Sam's stance from the game's camera
// and his eyes over his feet from his bones, told to the runtime with every
// state; the runtime's holding the view up said in the log. Nothing with
// OpenVR.

// Each tick, on the game's thread, after the camera was read
// (vr/GazeHooks.h, CameraDoingNow) and the bones' tick (vr/FigureBonesGame.h).
void UpdateFigureCrouch(bool follows);

}  // namespace blvr::vr
