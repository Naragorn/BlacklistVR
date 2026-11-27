#pragma once

#include "core/Settings.h"
#include "game/Sites.h"

namespace blvr::probe {

// Reconnaissance for head-gaze aiming, switched on with [Debug]
// CameraProbeAtSecond: finds out where the game keeps its camera's direction
// and what a look input does to it.
//
// From the viewport's input update it sends look-axis input the way a mouse
// does (UWindowsViewport::CauseInputEvent, IK_MouseX / IK_MouseY as an axis)
// and writes the player controller's and the camera's memory to
// BlacklistVR-dumps\camera-<n>.bin before, between and after:
//   0  at CameraProbeAtSecond
//   1  after LookInjectX a frame for 30 frames, and 30 frames of rest
//   2  after LookInjectY a frame for 30 frames, and 30 frames of rest
// tools/camdiff.py lists what changed between them. Each snapshot's controller
// place and direction also go to the log.
void InstallCameraProbe(const game::SiteTable& sites, const Settings& settings);

}  // namespace blvr::probe
