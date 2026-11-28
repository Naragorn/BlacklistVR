#pragma once

#include "core/Types.h"
#include "vr/FlatScreen.h"
#include "vr/HudPlacement.h"

namespace blvr::vr {

// The game's interface over the world - the HUD - on a layer of its own that
// stands in the room ([VR] HudInRoom).
//
// The game draws its interface last, into the frame that holds the world's
// picture. Drawn into an eye's picture it can only be a rectangle of that
// picture: it goes with the head, or tilts with it (vr/HudPlacement.h). So
// it is taken out of the eyes' pictures:
//   - where the renderer is about to draw the interface (game/Sites.h,
//     HudViewport), the frame so far - the world - is kept as the eye's
//     picture, and the frame is emptied to transparent;
//   - the interface is drawn into that empty frame, across the stage's part
//     of it, as on a monitor;
//   - where the render presents, that part is the layer's picture: the
//     runtime draws it itself (an overlay), ahead of the recenter reference,
//     from the head's pose of the moment. It stands still whatever the head
//     does, as the screen for menus does (vr/FlatScreen.h), with the world
//     around and behind it.
// One picture a tick is enough: the first of a tick's renders that shows an
// eye gives it.
//
// What stands in the room is where the player expects it after a recenter;
// the two things that belong to the head are told to the interface as places
// ON that standing stage: a mark on the world goes where the line from the
// head to its point meets the stage, the reticle where the head's line of
// sight does (vr/HudPlacement.h, PointOnStandingStage). Where the head looks
// past the stage's edge the interface cannot draw a reticle; the plugin shows
// a dot of its own there, fixed to the head (vr/ReticleDot.h).
//
// Pure; tests/HudLayerTest.cpp.

enum class HudWay : UInt8 {
	AsDrawn,   // where the game draws it, over the whole frame ([VR] Hud=0)
	WithHead,  // on a plane inside the eyes' pictures, ahead of the head
	InRoom,    // on the layer, ahead of the recenter reference
};

struct HudState {
	bool wanted = false;          // [VR] Hud
	bool inRoom = false;          // [VR] HudInRoom
	bool layerReady = false;      // the runtime gave the layer and has not refused its pictures
	bool referenceKnown = false;  // straight ahead is known
};

inline HudWay WayOf(const HudState& state) {
	if (!state.wanted) {
		return HudWay::AsDrawn;
	}
	return state.inRoom && state.layerReady && state.referenceKnown ? HudWay::InRoom : HudWay::WithHead;
}

// The interface's viewport while it is drawn for the layer. The layer shows
// the stage's part of the frame (StageRect), so the stage has to fill that
// part. The game stretches its stage over whatever viewport it has: one that
// is the whole frame, with nobody before us at the site, becomes that part.
// What a plugin before us made of it stays - it has cut the viewport to the
// stage already, or scales the stage into the frame's middle itself
// (vr/HudPlacement.h, ShapeFor).
inline HudRect LayerViewport(const HudRect& found, bool hookedBeforeUs, UInt32 frameWidth, UInt32 frameHeight,
                             float stageAspect) {
	const bool wholeFrame = found.x == 0 && found.y == 0 && found.width == static_cast<SInt32>(frameWidth) &&
	                        found.height == static_cast<SInt32>(frameHeight);
	if (!wholeFrame || hookedBeforeUs || frameWidth == 0 || frameHeight == 0) {
		return found;
	}
	return StageRect(frameWidth, frameHeight, stageAspect);
}

// Whether this render gives the layer its picture: its world was kept aside
// (so what is in the frame is the interface alone), and no render of the
// tick has given one yet.
inline bool GivesLayer(bool worldKept, bool givenThisTick) { return worldKept && !givenThisTick; }

// The layer is shown for as long as the game draws its interface. A tick in
// which no render gave a picture - a film, a level without a HUD - and the
// layer would show a picture the game no longer draws.
inline bool LayerStale(UInt32 tick, UInt32 lastPictureTick) { return tick - lastPictureTick > 1; }

}  // namespace blvr::vr
