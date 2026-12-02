#pragma once

#include "core/Types.h"
#include "game/GameImage.h"
#include "vr/EyeProjection.h"
#include "vr/HudLayer.h"
#include "vr/Runtime.h"

namespace blvr::vr {

// What a report's log should say once about the view the eyes are built on.

// Which classes the player's controller and the view's actor are, once for
// every new pair: the mission's, a film's and the hub's cameras differ.
void NoteViewClasses(void* controller, void* viewActor, const game::GameImage& image, UInt32 tick);

// What the eyes are rendered with, once for every frame size.
void NoteFrustum(SInt32 width, SInt32 height, const CentredFrustum& rendered, const HeadsetInfo& headset);

// Whether the runtime gives a head pose, once each way: without one the
// picture does not follow the head, and a report's log should show that it
// is the tracking's doing (a headset no base station sees, one in standby).
void NoteHeadPose(bool valid, UInt32 tick);

// Where the interface over the world goes, when that changes - not while
// what covers the game is on the screen in the room.
void NoteInterfaceWay(HudWay way, bool screen, UInt32 tick);

}  // namespace blvr::vr
