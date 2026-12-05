#pragma once

#include "core/Types.h"
#include "vr/BoneMath.h"
#include "vr/FigureBones.h"
#include "vr/FigureMove.h"

namespace blvr::vr {

// The figure's arm posed to the player's: its wrist where the runtime has the
// player's wrist, its elbow bent the way the player's is, its hand turned as
// the player's hand. Pure; the caller is vr/FigureBodyGame.cpp.
//
// The game has worked the figure's bones out in the world (game/Sites.h,
// AnimWorldPose); this changes them there. The shoulder stays where the
// game's animation has it and the bones keep their lengths: the upper arm is
// turned so the elbow comes where both bones reach the wrist (two bones'
// inverse kinematics, bent towards the runtime's elbow), the forearm towards
// the wrist, the hand so its frame is the runtime's hand's. A bone in the
// world does not carry its children (vr/FigureBones.h), so each turn takes
// every bone under the turned one with it - the fingers, the helper bones of
// the muscles.
//
// The hand's frame is the framework's convention for any skeleton (READ: its
// protocol's world.rs, "Body"): Y along the hand towards the fingers, Z to the
// thumb's side, X = Y x Z. The figure's hand gives it by its own bones: Y
// from the wrist to the middle finger's knuckle, Z from the pinky's knuckle
// to the index finger's - the knuckles are fixed on the hand, so the frame
// is too.

// The arm's bones by their index in the skeleton; -1 for one not found.
struct ArmBones {
	int upper = -1, fore = -1, hand = -1;
	int index = -1, middle = -1, pinky = -1;  // the knuckles: each finger's first bone
};

// The bones each turn takes with it (vr/FigureBones.h, SubtreeOf).
struct ArmMasks {
	bool upper[kMostBones] = {};
	bool fore[kMostBones] = {};
	bool hand[kMostBones] = {};
};

// The runtime's arm in the engine's space: its joints' places, and its
// hand's frame as two of its axes (Y and Z above).
struct ArmTarget {
	game::Vector shoulder{0.0f, 0.0f, 0.0f}, elbow{0.0f, 0.0f, 0.0f}, wrist{0.0f, 0.0f, 0.0f};
	game::Vector along{0.0f, 0.0f, 0.0f}, thumb{0.0f, 0.0f, 0.0f};
};

struct ArmPosed {
	bool posed = false;  // the bones were changed
	float missed = 0.0f;  // how far the wrist is from the runtime's, in the engine's units: beyond the arm's reach
};

namespace detail {

// A frame from its Y and a second direction for its Z; false where they make none.
inline bool FrameOf(game::Vector along, game::Vector thumb, game::Vector& x, game::Vector& y, game::Vector& z) {
	y = Normalized(along);
	z = Normalized(thumb - y * Dot(thumb, y));
	x = Cross(y, z);
	return Length(y) > 0.5f && Length(z) > 0.5f;
}

inline bool Within(int bone, UInt32 count) { return bone >= 0 && static_cast<UInt32>(bone) < count; }

// Any direction at right angles to `d`.
inline game::Vector Across(game::Vector d) {
	const game::Vector a = Cross(d, game::Vector{0.0f, 0.0f, 1.0f});
	return Normalized(Length(a) > 1e-3f ? a : Cross(d, game::Vector{0.0f, 1.0f, 0.0f}));
}

}  // namespace detail

// Where the elbow goes for a shoulder `s`, bones of lengths `a` (upper) and
// `b` (forearm) and a wrist wanted at `t`: on both lengths, in the plane
// towards `pole` (or towards `fallback` where `pole` lies along the reach).
// `clamped`: the wrist is beyond the bones' reach, or nearer than they fold
// - the elbow is then as the nearest reach has it.
inline game::Vector ElbowFor(game::Vector s, float a, float b, game::Vector t, game::Vector pole, game::Vector fallback,
                             bool& clamped) {
	const game::Vector reach = t - s;
	float c = Length(reach);
	const game::Vector d = c > 1e-6f ? reach * (1.0f / c) : detail::Across(pole);
	const float longest = a + b, shortest = a > b ? a - b : b - a;
	clamped = c > longest || c < shortest;
	c = c > longest ? longest : c < shortest ? shortest : c;
	const float x = c > 1e-6f ? (a * a - b * b + c * c) / (2.0f * c) : 0.0f;
	const float h2 = a * a - x * x;
	const float h = h2 > 0.0f ? std::sqrt(h2) : 0.0f;
	game::Vector p = Normalized(pole - d * Dot(pole, d));
	if (Length(p) < 0.5f) {
		p = Normalized(fallback - d * Dot(fallback, d));
	}
	if (Length(p) < 0.5f) {
		p = detail::Across(d);
	}
	return s + d * x + p * h;
}

// The turn about the upright (the engine's z) that takes the figure's
// shoulders' line to the runtime's: the torso turned with the player's,
// where the game's animation turns it later or not at all. At most
// `mostRadians` either way - the hips stay the game's, and a waist turned
// further than a body turns looks broken. `turned`: false where either line
// has no way across (one shoulder above the other) - then no turn.
inline Quat TorsoTurn(game::Vector figureLeft, game::Vector figureRight, game::Vector runtimeLeft, game::Vector runtimeRight,
                      float mostRadians, bool& turned) {
	game::Vector from = figureRight - figureLeft, to = runtimeRight - runtimeLeft;
	from.z = 0.0f;
	to.z = 0.0f;
	from = Normalized(from);
	to = Normalized(to);
	turned = Length(from) > 0.5f && Length(to) > 0.5f;
	if (!turned) {
		return {};
	}
	float angle = std::atan2(Cross(from, to).z, Dot(from, to));
	angle = angle > mostRadians ? mostRadians : angle < -mostRadians ? -mostRadians : angle;
	return {0.0f, 0.0f, std::sin(angle * 0.5f), std::cos(angle * 0.5f)};
}

// How far the torso is moved across so its shoulders' middle comes to the
// runtime's: the arms then reach the player's hands - the figure's shoulders
// stood 20 to 45 cm from the runtime's (MEASURED, the player's game of
// 2026-12-04 14:24). Across only, at most `mostUnits`: the height of the
// shoulders stays the game's (its crouch, its stance), and the waist above
// hips the game keeps stretches no further than that.
inline game::Vector TorsoShift(game::Vector figureLeft, game::Vector figureRight, game::Vector runtimeLeft, game::Vector runtimeRight,
                               float mostUnits) {
	game::Vector shift = (runtimeLeft + runtimeRight) * 0.5f - (figureLeft + figureRight) * 0.5f;
	shift.z = 0.0f;
	const float length = Length(shift);
	return length > mostUnits && length > 1e-6f ? shift * (mostUnits / length) : shift;
}

// How far the whole figure is drawn moved across so its eyes stand over
// its place, where the view is (vr/ViewBase.h): at most `mostUnits`. The
// legs go with it - in first person they are seen little; a body that leans
// over its feet is drawn standing over them.
inline game::Vector EyesToPlace(game::Vector eyes, game::Vector place, float mostUnits) {
	game::Vector shift{place.x - eyes.x, place.y - eyes.y, 0.0f};
	const float length = Length(shift);
	return length > mostUnits && length > 1e-6f ? shift * (mostUnits / length) : shift;
}

inline void MoveBones(WorldBone* bones, const bool* marked, UInt32 count, game::Vector by) {
	for (UInt32 i = 0; i < count; ++i) {
		if (marked[i]) {
			bones[i].place = bones[i].place + by;
		}
	}
}

// Between the game's pose (`game`, the marked bones as the game had them)
// and the one posed here (`bones`): `weight` 0 the game's, 1 the player's.
// A change of who poses the figure - into a takedown, out of a climb - so
// glides instead of jumping.
inline void BlendBones(WorldBone* bones, const WorldBone* game, const bool* marked, UInt32 count, float weight) {
	if (weight >= 1.0f) {
		return;
	}
	const float w = weight < 0.0f ? 0.0f : weight;
	for (UInt32 i = 0; i < count; ++i) {
		if (!marked[i]) {
			continue;
		}
		const WorldBone& from = game[i];
		WorldBone& to = bones[i];
		to.place = from.place + (to.place - from.place) * w;
		Quat a = from.turn, b = to.turn;
		if (a.x * b.x + a.y * b.y + a.z * b.z + a.w * b.w < 0.0f) {
			b = {-b.x, -b.y, -b.z, -b.w};
		}
		to.turn = NormalizedTurn({a.x + (b.x - a.x) * w, a.y + (b.y - a.y) * w, a.z + (b.z - a.z) * w, a.w + (b.w - a.w) * w});
	}
}

// The blend's weight a step on: towards 1 while the player poses the figure,
// towards 0 while the game does, a quarter second all the way.
constexpr float kBlendSeconds = 0.25f;

inline float BlendWeightStep(float weight, bool player, float seconds) {
	const float step = seconds > 0.0f ? seconds / kBlendSeconds : 0.0f;
	const float next = player ? weight + step : weight - step;
	return next < 0.0f ? 0.0f : next > 1.0f ? 1.0f : next;
}

// Whether the player poses the figure's torso and arms in this state: while
// it walks. In cover, climbing, hand to hand, marking and executing, using
// things, the game's animation shows - Sam's own arms taking a guard down.
// With `ownTakedown` ([VR] TakedownOwnBody) the player's arms stay the
// player's in hand to hand too: only the guard plays the game's animation.
inline bool PlayerPoses(Move move, bool ownTakedown) {
	return move == Move::Moving || (ownTakedown && move == Move::HandToHand);
}

// Poses the arm. Nothing is changed where a bone is not there or the
// runtime's hand has no frame.
inline ArmPosed PoseArm(WorldBone* bones, UInt32 count, const ArmBones& arm, const ArmMasks& masks, const ArmTarget& target) {
	ArmPosed result;
	const int all[] = {arm.upper, arm.fore, arm.hand, arm.index, arm.middle, arm.pinky};
	for (const int bone : all) {
		if (!detail::Within(bone, count) || count > kMostBones) {
			return result;
		}
	}
	game::Vector rx, ry, rz, sx, sy, sz;
	if (!detail::FrameOf(target.along, target.thumb, rx, ry, rz) ||
	    !detail::FrameOf(bones[arm.middle].place - bones[arm.hand].place, bones[arm.index].place - bones[arm.pinky].place, sx, sy, sz)) {
		return result;
	}
	const game::Vector s = bones[arm.upper].place, e = bones[arm.fore].place, w = bones[arm.hand].place;
	const float a = Length(e - s), b = Length(w - e);
	if (a < 1e-3f || b < 1e-3f) {
		return result;
	}
	bool clamped = false;
	const game::Vector elbow = ElbowFor(s, a, b, target.wrist, target.elbow - target.shoulder, e - s, clamped);
	TurnBones(bones, masks.upper, count, FromTo(Normalized(e - s), Normalized(elbow - s)), s);
	const game::Vector e1 = bones[arm.fore].place;
	TurnBones(bones, masks.fore, count, FromTo(Normalized(bones[arm.hand].place - e1), Normalized(target.wrist - e1)), e1);
	// The hand: the turn that takes the figure's hand frame (as the turns
	// above left it) to the runtime's.
	detail::FrameOf(bones[arm.middle].place - bones[arm.hand].place, bones[arm.index].place - bones[arm.pinky].place, sx, sy, sz);
	const game::Vector column[3] = {rx * sx.x + ry * sy.x + rz * sz.x, rx * sx.y + ry * sy.y + rz * sz.y, rx * sx.z + ry * sy.z + rz * sz.z};
	TurnBones(bones, masks.hand, count, OfColumns(column[0], column[1], column[2]), bones[arm.hand].place);
	result.posed = true;
	result.missed = Length(bones[arm.hand].place - target.wrist);
	return result;
}

}  // namespace blvr::vr
