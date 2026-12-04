#pragma once

#include <cmath>

#include "core/Types.h"
#include "game/EngineTypes.h"

namespace blvr::vr {

// Where the eyes' views stand: the game's camera place, or nearer to the
// player's figure than that ([VR] CameraDistance, CameraHeight), or at the
// figure's head ([VR] FirstPerson; HeadView, at the end).
//
// The game's camera follows the figure from some metres behind and beside it.
// In a headset that reads as watching from afar. The view can stand nearer:
// the camera's place moved FORWARD ALONG THE CAMERA'S OWN HEADING, by a share
// of how far ahead of it the figure stands, and raised or lowered. It keeps
// its place beside the figure - the over-the-shoulder view - and comes up
// level with it rather than onto it.
//
// Not towards the figure's own place: that is the place of its actor, and in
// a move the game animates - the entry over a fence, a takedown - the body is
// drawn up to metres away from it. MEASURED: moved halfway to the actor's
// place the view stood in the figure's legs during the mission's entry (run
// win-closer of 18:21). Along the camera's line of sight nothing stands in the
// way that the camera was not already looking past.
//
// The game's own camera stays where it is - it still collides, swings and
// aims as the game wants; only where the picture is taken from changes, and
// with it where a shot's line starts and what the interface's marks are
// reckoned from (vr/GazeHooks.h, ViewBaseFor).
//
// Nearer only: a view further back than the game's camera could stand in a
// wall, which the game's camera never does. Never nearer than kNearestView
// behind the figure unless the game's own camera is (aiming over the
// shoulder, in a tight corner). A camera far from the figure is not the one
// behind it - a film's, a map's - and is left as it is; so is one the figure
// stands behind.
//
// Only while the game's camera is the one that follows the figure
// (FollowsFigure). In a shot the game directs - the entry over a fence, a
// film - the camera stands where the shot was set up, and a step forward from
// there ends in whatever the shot looks at. MEASURED (run win-closer of
// 18:38): in the mission's entry the view, 1.6 m ahead of the camera, stood in
// the fence's wire. When the camera becomes the figure's again the view goes
// forward over kEaseInSeconds rather than at once; into a directed shot it
// goes back at once - the game cuts there itself.
//
// Pure; tests/ViewBaseTest.cpp.

// What the game's camera is doing, as its object says (game/EngineLayout.h,
// kCameraState).
struct CameraDoing {
	bool known = false;
	SInt32 kind = -1;
	SInt32 mode = -1;
};

// The kinds (game/EngineLayout.h has what was measured of them).
constexpr SInt32 kCameraOfFigure = 2;  // the camera that follows the figure: standing, walking, aiming
constexpr SInt32 kCameraBetween = 4;   // between two others, and the one at rest after a directed shot
// Modes of the figure's kind that are a film's all the same (READ: Fusion Fix
// CameraFrame.ixx, Cinematic; not met in a run).
constexpr SInt32 kFirstFilmMode = 248;
constexpr SInt32 kLastFilmMode = 250;

// How long the kind between two cameras keeps what was said before it. Where
// one of the figure's cameras gives way to another it lasts 0.1 to 0.3 s
// (MEASURED: aiming begun and let go, run win-closer-state of 18:56). After a
// directed shot it STAYS, with the camera at rest behind the figure, until the
// player moves (measured: 21 s, to the first push of the stick); the camera
// has come back from the shot's place within a second of it.
constexpr float kBetweenSettles = 1.0f;

// Whether the camera is the one that follows the figure. `before`: what this
// said in the tick before. `secondsInKind`: how long the camera has been of
// this kind. Between two cameras it stays what it was - the view does not go
// back and forth where aiming begins or ends - and after kBetweenSettles the
// camera counts as the figure's.
inline bool FollowsFigure(const CameraDoing& doing, bool before, float secondsInKind) {
	if (!doing.known) {
		return false;
	}
	if (doing.kind == kCameraBetween) {
		return before || secondsInKind >= kBetweenSettles;
	}
	return doing.kind == kCameraOfFigure && (doing.mode < kFirstFilmMode || doing.mode > kLastFilmMode);
}

constexpr float kEaseInSeconds = 0.4f;

// How much of the nearer view is in effect, 0 to 1, a tick of `seconds` on:
// up over kEaseInSeconds while the camera follows the figure, none at once
// when it does not.
inline float CloserShare(float share, bool follows, float seconds) {
	if (!follows) {
		return 0.0f;
	}
	if (!(seconds > 0.0f)) {
		return share;
	}
	const float next = share + seconds / kEaseInSeconds;
	return next > 1.0f ? 1.0f : next;
}

struct CloserView {
	float distance = 1.0f;  // of the camera's distance behind the figure; 1: the game's own
	float raise = 0.0f;     // metres up (down: negative)
	float share = 1.0f;     // how much of both is in effect (CloserShare)
};

constexpr float kNearestView = 0.70f;   // metres behind the figure, along the camera's heading
constexpr float kFigureReach = 8.0f;    // metres: a camera further from the figure is not the one that follows it
constexpr float kLeastDistance = 0.30f; // the smallest factor taken

inline bool ViewIsCloser(const CloserView& closer) { return closer.distance < 0.999f || closer.raise != 0.0f; }

// camera, figure: places in the world's units. heading: the camera's own,
// radians (x ahead, y to the right of heading 0, as the engine has it).
// figureKnown: the figure's place could be read.
inline game::Vector ViewBase(const game::Vector& camera, float heading, const game::Vector& figure, bool figureKnown,
                             const CloserView& closer, float unitsPerMetre) {
	game::Vector base = camera;
	if (!figureKnown || !(unitsPerMetre > 0.0f) || !ViewIsCloser(closer) || !(closer.share > 0.0f)) {
		return base;
	}
	const float share = closer.share > 1.0f ? 1.0f : closer.share;
	const float dx = figure.x - camera.x, dy = figure.y - camera.y;
	if (std::sqrt(dx * dx + dy * dy) > kFigureReach * unitsPerMetre) {
		return base;
	}
	base.z += closer.raise * unitsPerMetre * share;
	const float aheadX = std::cos(heading), aheadY = std::sin(heading);
	const float ahead = dx * aheadX + dy * aheadY;  // how far ahead of the camera the figure stands
	const float factor = closer.distance < kLeastDistance ? kLeastDistance : (closer.distance > 1.0f ? 1.0f : closer.distance);
	const float nearest = kNearestView * unitsPerMetre;
	float kept = ahead * factor;
	if (kept < nearest) {
		kept = ahead < nearest ? ahead : nearest;
	}
	const float forward = (ahead - kept) * share;
	if (forward > 0.0f) {
		base.x += aheadX * forward;
		base.y += aheadY * forward;
	}
	return base;
}

// The view from the figure's head ([VR] FirstPerson, docs/spec-first-person.md,
// its rough option B): the figure's place, raised to where its eyes are, and a
// hand ahead of that along the camera's heading - ahead of the face, so the
// head's own mesh is behind the lens while the figure looks where the camera
// does. The heading stays the camera's: it is what the mouse and the stick
// turn, and the head looks about on top of it as before.
//
// The figure's PLACE, not its head: it does not swing with the body's
// animation (Luke Ross on Elden Ring's head: it "bobs up and down like there's
// no tomorrow"), and where the head's bone is, is not read yet. The price: the
// height is a number ([VR] FirstPersonHeight), right for one stance, and the
// body is not drawn on its place's axis. MEASURED (run win-fp-cal, the view a
// metre behind the place and 0.6 m above it, the head's middle read off the
// left eye's picture): 0.51 m above the place and 0.05 m beside it standing
// after a walk, 0.43 m and 0.08 m aiming, 0.39 m and 0.22 m at rest in a
// crouch after the mission's entry. The eyes are some centimetres above the
// head's middle; 0.5 m is between the two stances one walks and aims in.
//
// NOT GOOD ENOUGH TO PLAY, and no number makes it so. MEASURED (run win-fp
// against win-fp-off): the body leans. Walking, standing and aiming, the head
// is some 0.4 m AHEAD of the figure's place - a hand ahead of the place the
// view stood behind the head, and the back of the helmet filled half the
// picture; at rest in a crouch the head is not ahead at all. What it takes is
// the head's own place, from its bone (docs/status.md, Open).
//
// Only while the game's camera is the one that follows the figure
// (FollowsFigure): a shot the game directs is seen from the game's camera, and
// the view is there and back AT ONCE, as the game itself cuts - two metres
// glided over in a moment would be a ride.
//
// With the figure posed by the runtime's body ([VR] FigureBody) its eyes are
// known: the middle of its eye bones, worked out by the game
// (vr/FigureBonesGame.h). The view stands as high as they are, followed
// smoothly (EyesFollow below), in place of FirstPersonHeight, and across
// straight over the figure's place: the figure is drawn moved so its eyes
// stand there (vr/FigureArms.h, EyesToPlace). A view that rode the body's lean
// of some 0.4 m ahead walking (above) lurched with every start (the player,
// 2026-12-04: starting, stopping and turning already feel heavy); a view a
// hand ahead of the place stood inside the crouching body's back (run
// win-chasm-walk of 15:41: the inside of its shoulders before the eyes). MEASURED (the
// player's game of 2026-12-04 14:24, the Paladin's hub, standing): the head's
// bone 18 to 25 cm above where the 0.5 m put the view - the view stood in the
// figure's neck and the inside of its collar showed.
struct HeadView {
	bool on = false;       // the player switched to it
	float height = 0.5f;   // metres above the figure's place
	float ahead = 0.15f;   // metres ahead of that along the camera's heading; behind: negative
	bool eyesKnown = false;  // the figure's own eyes are known:
	game::Vector eyes{0.0f, 0.0f, 0.0f};  // where they are from its place, the engine's units
};

// The figure's eyes from its place, followed smoothly: the animation's sway of
// the head - a step's bob of some centimetres twice a second - is mostly left
// out (the camera bobbing is what makes a body's head sickening to ride, the
// comment above), a change of stance (a crouch, standing up) comes through
// within a second. A first sample, or a jump of a metre or more (another
// model, a cut), is taken as it is.
constexpr float kEyesFollowSeconds = 0.25f;  // the time constant; a 2 Hz bob is cut to some 30 %

class EyesFollow {
public:
	void Step(const game::Vector& seen, float seconds, float snapUnits = 100.0f) {
		const float dx = seen.x - eyes_.x, dy = seen.y - eyes_.y, dz = seen.z - eyes_.z;
		if (!known_ || dx * dx + dy * dy + dz * dz >= snapUnits * snapUnits) {
			eyes_ = seen;
			known_ = true;
			return;
		}
		if (!(seconds > 0.0f)) {
			return;
		}
		const float share = 1.0f - std::exp(-seconds / kEyesFollowSeconds);
		eyes_ = {eyes_.x + dx * share, eyes_.y + dy * share, eyes_.z + dz * share};
	}
	void Forget() { known_ = false; }
	bool Known(game::Vector& eyes) const {
		if (known_) {
			eyes = eyes_;
		}
		return known_;
	}

private:
	game::Vector eyes_{0.0f, 0.0f, 0.0f};
	bool known_ = false;
};

// Whether the view is the head's in this tick.
inline bool ViewFromHead(const HeadView& head, bool follows, bool figureKnown, const game::Vector& camera,
                         const game::Vector& figure, float unitsPerMetre) {
	if (!head.on || !follows || !figureKnown || !(unitsPerMetre > 0.0f)) {
		return false;
	}
	const float dx = figure.x - camera.x, dy = figure.y - camera.y;
	return std::sqrt(dx * dx + dy * dy) <= kFigureReach * unitsPerMetre;
}

// Where the eyes' views stand: at the figure's head, or else where ViewBase
// says.
inline game::Vector ViewPlace(const game::Vector& camera, float heading, const game::Vector& figure, bool figureKnown,
                              bool follows, const HeadView& head, const CloserView& closer, float unitsPerMetre) {
	if (!ViewFromHead(head, follows, figureKnown, camera, figure, unitsPerMetre)) {
		return ViewBase(camera, heading, figure, figureKnown, closer, unitsPerMetre);
	}
	game::Vector place = figure;
	if (head.eyesKnown) {
		place.z += head.eyes.z;
		return place;
	}
	place.x += std::cos(heading) * head.ahead * unitsPerMetre;
	place.y += std::sin(heading) * head.ahead * unitsPerMetre;
	place.z += head.height * unitsPerMetre;
	return place;
}

}  // namespace blvr::vr
