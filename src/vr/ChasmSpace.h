#pragma once

#include <cmath>

#include "game/EngineTypes.h"
#include "vr/ChasmLink.h"
#include "vr/EyeProjection.h"
#include "vr/FlatScreen.h"
#include "vr/Runtime.h"
#include "vr/VrMath.h"

namespace blvr::vr::chasm {

// The arithmetic between the Chasms VR Framework's space (vr/ChasmLink.h) and
// the plugin's own (vr/VrMath.h). Pure; tests/ChasmSpaceTest.cpp.
//
// The framework's tracking space is the plugin's with z turned round: x to
// the right, y up, z FORWARD, left-handed. A point changes the sign of its z.
// A rotation (x, y, z, w) becomes (-x, -y, z, w): turns about x and y run the
// other way, a turn about z stays (READ: the framework does the same at its
// own border to OpenXR, docs/DESIGN.md there, "Spaces").

// The framework's pose as the plugin's: its three axes and its place.
inline Pose FromLink(const LinkPose& link) {
	const float x = -link.rot[0], y = -link.rot[1], z = link.rot[2], w = link.rot[3];
	Pose pose;
	pose.right = {1.0f - 2.0f * (y * y + z * z), 2.0f * (x * y + w * z), 2.0f * (x * z - w * y)};
	pose.up = {2.0f * (x * y - w * z), 1.0f - 2.0f * (x * x + z * z), 2.0f * (y * z + w * x)};
	pose.back = {2.0f * (x * z + w * y), 2.0f * (y * z - w * x), 1.0f - 2.0f * (x * x + y * y)};
	pose.position = {link.pos[0], link.pos[1], -link.pos[2]};
	return pose;
}

// The plugin's pose as the framework's. The axes are taken to be at right
// angles and of length 1, as every pose the plugin makes is.
inline LinkPose ToLink(const Pose& pose) {
	// The matrix whose columns are the axes, to a quaternion: the largest of
	// the four squares is taken as the divisor, so none is ever near zero.
	const float m00 = pose.right.x, m11 = pose.up.y, m22 = pose.back.z;
	float x, y, z, w;
	const float trace = m00 + m11 + m22;
	if (trace > 0.0f) {
		const float s = std::sqrt(trace + 1.0f) * 2.0f;
		w = 0.25f * s;
		x = (pose.up.z - pose.back.y) / s;
		y = (pose.back.x - pose.right.z) / s;
		z = (pose.right.y - pose.up.x) / s;
	} else if (m00 > m11 && m00 > m22) {
		const float s = std::sqrt(1.0f + m00 - m11 - m22) * 2.0f;
		w = (pose.up.z - pose.back.y) / s;
		x = 0.25f * s;
		y = (pose.up.x + pose.right.y) / s;
		z = (pose.back.x + pose.right.z) / s;
	} else if (m11 > m22) {
		const float s = std::sqrt(1.0f + m11 - m00 - m22) * 2.0f;
		w = (pose.back.x - pose.right.z) / s;
		x = (pose.up.x + pose.right.y) / s;
		y = 0.25f * s;
		z = (pose.back.y + pose.up.z) / s;
	} else {
		const float s = std::sqrt(1.0f + m22 - m00 - m11) * 2.0f;
		w = (pose.right.y - pose.up.x) / s;
		x = (pose.back.x + pose.right.z) / s;
		y = (pose.back.y + pose.up.z) / s;
		z = 0.25f * s;
	}
	LinkPose link;
	link.valid = 1;
	link.pos[0] = pose.position.x, link.pos[1] = pose.position.y, link.pos[2] = -pose.position.z;
	link.rot[0] = -x, link.rot[1] = -y, link.rot[2] = z, link.rot[3] = w;
	return link;
}

// The child's pose in the parent's own axes: what Compose does, undone. The
// eye in the room becomes the eye in the head.
inline Pose InParent(const Pose& parent, const Pose& child) {
	const auto turned = [&parent](Vec3 v) {
		return Vec3{v.x * parent.right.x + v.y * parent.right.y + v.z * parent.right.z,
		            v.x * parent.up.x + v.y * parent.up.y + v.z * parent.up.z,
		            v.x * parent.back.x + v.y * parent.back.y + v.z * parent.back.z};
	};
	Pose out;
	out.right = turned(child.right);
	out.up = turned(child.up);
	out.back = turned(child.back);
	out.position = turned(child.position - parent.position);
	return out;
}

// The framework names a field of view's edges as they lie; the raw
// projection names the vertical pair backwards (vr/EyeProjection.h).
inline RawProjection FromLink(const LinkFov& fov) { return {fov.left, fov.right, fov.down, fov.up}; }
inline LinkFov ToLink(const RawProjection& raw) { return {raw.left, raw.right, raw.bottom, raw.top}; }

// The field of view of a WHOLE picture of which the rectangle `bounds` is the
// eye's own field `eye`: the picture's edges, reckoned on from the
// rectangle's. The plugin renders an eye into a centred frustum wider than
// the eye's own and knows the eye's part of it (vr/EyeProjection.h); the
// framework takes a picture with whatever field it is said to have and cuts
// the headset's out of it itself (READ: its session.rs draws a picture
// through the field its slot names where that is not the headset's). So the
// whole picture is handed over, with its own field - both eyes' textures the
// same size, nothing scaled here. A rectangle with no width or height: the
// eye's field for the whole picture.
inline LinkFov WholePictureFov(const EyeBounds& bounds, const RawProjection& eye) {
	LinkFov fov = ToLink(eye);
	const float across = bounds.uMax - bounds.uMin, down = bounds.vMax - bounds.vMin;
	if (!(across > 1e-6f) || !(down > 1e-6f)) {
		return fov;
	}
	const float perU = (eye.right - eye.left) / across;
	// v runs downwards from the upper edge, which is raw.bottom.
	const float perV = (eye.top - eye.bottom) / down;
	fov.left = eye.left - bounds.uMin * perU;
	fov.right = eye.right + (1.0f - bounds.uMax) * perU;
	fov.up = eye.bottom - bounds.vMin * perV;
	fov.down = eye.top + (1.0f - bounds.vMax) * perV;
	return fov;
}

// Whether a frame carries a head pose to render with.
inline bool HeadTracked(const LinkFrame& frame) { return (frame.flags & kFrameActive) != 0 && frame.hmd.valid != 0; }

// The headset as a frame describes it: the eyes' size, their fields of view,
// and where each eye is in the head (the head's pose taken out of the eye's).
// False while the frame lacks any of it - the runtime writes frames before
// its headset is tracked.
inline bool DescribeHeadset(const LinkFrame& frame, HeadsetInfo& out) {
	if (frame.eyeSize[0] == 0 || frame.eyeSize[1] == 0 || frame.hmd.valid == 0) {
		return false;
	}
	for (int eye = 0; eye < 2; ++eye) {
		const LinkFov& fov = frame.fov[eye];
		if (frame.eyes[eye].valid == 0 || !(fov.right - fov.left > 1e-4f) || !(fov.up - fov.down > 1e-4f)) {
			return false;
		}
	}
	out.eyeWidth = frame.eyeSize[0];
	out.eyeHeight = frame.eyeSize[1];
	out.displayHz = frame.refreshHz;
	const Pose head = FromLink(frame.hmd);
	for (int eye = 0; eye < 2; ++eye) {
		out.projection[eye] = FromLink(frame.fov[eye]);
		out.eyeToHead[eye] = InParent(head, FromLink(frame.eyes[eye]));
	}
	return true;
}

// An engine point in the framework's world: metres, x to the right, y up, z
// forward - the engine's Y, Z and X.
inline Vec3 ToWorld(const game::Vector& engine, float unitsPerMetre) {
	if (!(unitsPerMetre > 0.0f)) {
		return {};
	}
	return {engine.y / unitsPerMetre, engine.z / unitsPerMetre, engine.x / unitsPerMetre};
}

// Where the plugin has the player, as the framework writes a mapping (its
// SlotMap, vr/ChasmLink.h). The plugin puts a head pose on the view's base
// (vr/ViewBase.h) by its recenter reference: the reference's place is the
// tracking point that lands on the base, and tracking space's forward looks
// along the base's heading turned by the reference's own (vr/VrMath.h,
// RelativeTo and AxesInEngine). baseYaw: the engine's sense, radians,
// positive to the right; referenceYaw: the plugin's, positive to the left.
// Without a scale: all zero, which the framework reads as "not given".
inline LinkMap MapOf(const game::Vector& base, float baseYaw, float referenceYaw, Vec3 referencePosition, float unitsPerMetre) {
	LinkMap map;
	if (!(unitsPerMetre > 0.0f)) {
		return map;
	}
	map.origin[0] = referencePosition.x, map.origin[1] = referencePosition.y, map.origin[2] = -referencePosition.z;
	map.bodyYaw = baseYaw + referenceYaw;
	const Vec3 anchor = ToWorld(base, unitsPerMetre);
	map.anchor[0] = anchor.x, map.anchor[1] = anchor.y, map.anchor[2] = anchor.z;
	map.worldPerMetre = 1.0f;
	return map;
}

// The mapping as the game's state carries it, with where the head looks in
// the world (yaw from the world's +z towards +x, pitch positive DOWNWARDS)
// and the runtime's recenter count it answers. head: the head in the plugin's
// tracking space.
inline LinkTracking TrackingOf(const LinkMap& map, const Pose& head, UInt32 recenterSeq) {
	LinkTracking tracking;
	for (int i = 0; i < 3; ++i) {
		tracking.origin[i] = map.origin[i];
		tracking.anchor[i] = map.anchor[i];
	}
	tracking.bodyYaw = map.bodyYaw;
	tracking.worldPerMetre = map.worldPerMetre;
	tracking.appliedRecenter = recenterSeq;
	tracking.lookYaw = map.bodyYaw - YawOf(head);
	tracking.lookPitch = -std::asin(Clamp(-head.back.y, -1.0f, 1.0f));
	return tracking;
}

// What the game is doing, for the framework's state.
struct StateInput {
	bool world = false;     // the eyes get a view of the world
	bool directed = false;  // a shot the game directs: its camera does not follow the figure
	bool covered = false;   // a menu, a dialog covers the game
	bool rig = false;       // the runtime's own body and hands are asked for
	bool screen = false;    // what covers the game is handed over as a screen (InterfaceGiven)
	bool drawsBody = false; // the game draws the figure posed by the runtime's body ([VR] FigureBody)
	bool crouched = false;  // Sam crouches (vr/FigureCrouch.h)
};

// A menu is said as one only where its picture is handed over as a screen:
// the runtime then drops the eyes' pictures and shows that screen as a panel
// of its own with a laser (READ: its session.rs keeps the stereo picture only
// while no game menu is open). A menu the plugin draws into the eyes'
// pictures itself is not said.
inline UInt32 StateFlags(const StateInput& in) {
	if (in.screen) {
		return kStateMenu | (in.world ? kStateInGame | (in.crouched ? kStateCrouched : 0u) : 0u);
	}
	if (!in.world) {
		return kStateLoading;
	}
	UInt32 flags = kStateInGame;
	if (in.directed) {
		flags |= kStateScripted;
	} else if (in.rig) {
		flags |= kStatePlayerRig | (in.drawsBody ? kStateDrawsBody : 0u);
	}
	return flags | (in.crouched ? kStateCrouched : 0u);
}

// The game's state for the framework: what it is doing and, while the eyes
// get the world from a known place, where the plugin has the player.
inline LinkState StateOf(const FrameReport& report, UInt32 recenterSeq, bool screen = false) {
	LinkState state;
	state.flags = StateFlags({report.world, report.directed, report.covered, report.rig, screen, report.drawsBody, report.crouched});
	state.eyeAboveFeet = report.eyeAboveFeet;
	if (report.world && report.now.known) {
		const LinkMap map =
		    MapOf(report.now.base, report.now.baseYaw, report.now.referenceYaw, report.now.referencePosition, report.unitsPerMetre);
		state.tracking = TrackingOf(map, report.head, recenterSeq);
	} else {
		state.tracking.appliedRecenter = recenterSeq;
	}
	return state;
}

// One eye's picture as it was handed over: the eye's own part of it and the
// head pose it was rendered with (tracking space).
struct EyeGiven {
	EyeBounds bounds;
	Pose head;
};

// The game's interface as it goes into the framework's HUD texture: the
// interface's layer over the world (clear where nothing is drawn), or a
// screen - what covers the game or stands in the world's place: a menu, a
// film, a loading screen.
struct InterfaceGiven {
	bool given = false;
	bool screen = false;
	UInt32 width = 0, height = 0;  // pixels
};

inline bool Sized(const InterfaceGiven& given) { return given.given && given.width != 0 && given.height != 0; }

// The size the HUD texture is asked for: the interface's own, which is
// copied into it whole and unscaled. Before one came, the stage's part of
// the eyes' picture - what the interface is as a rule, so that the textures
// are not made twice.
inline void HudSizeToAsk(const InterfaceGiven& given, UInt32 pictureWidth, UInt32 pictureHeight, UInt32& width, UInt32& height) {
	if (Sized(given)) {
		width = given.width;
		height = given.height;
		return;
	}
	const HudRect stage = StageRect(pictureWidth, pictureHeight, 16.0f / 9.0f);
	width = static_cast<UInt32>(stage.width);
	height = static_cast<UInt32>(stage.height);
}

// The format (DXGI_FORMAT) a slot's texture is written as where the plugin
// draws into it (render/OpaqueAlpha.h): the framework makes its textures
// typeless, in the family of the format asked for, and a typeless texture has
// no format of its own to draw with. 0: a family the plugin does not write.
inline UInt32 WriteFormatOf(UInt32 format) {
	switch (format) {
	case 27:  // R8G8B8A8_TYPELESS
	case 28:  // R8G8B8A8_UNORM
	case 29:  // R8G8B8A8_UNORM_SRGB
		return 28;
	case 87:  // B8G8R8A8_UNORM
	case 90:  // B8G8R8A8_TYPELESS
	case 91:  // B8G8R8A8_UNORM_SRGB
		return 87;
	default:
		return 0;
	}
}

// What the two pictures of a slot were rendered with, for the framework:
// each eye's place in tracking space (the head it was rendered with and the
// eye's place in the head), the field of view of its whole picture, and -
// for a view of the world from a known place - where it stood in the world.
// `hud`: the interface that IS in the slot's HUD texture. With a screen there
// the slot is that screen alone: the eyes' textures were not written.
inline LinkSubmit SubmitOf(UInt64 frameIndex, const EyeGiven given[2], const HeadsetInfo& headset, const FrameReport& report,
                           const InterfaceGiven& hud = {}) {
	LinkSubmit submit;
	submit.frameIndex = frameIndex;
	submit.flags = kSlotStereo;
	if (Sized(hud)) {
		submit.flags = hud.screen ? (kSlotHud | kSlotMenu) : (kSlotStereo | kSlotHud);
		submit.hudAspect = static_cast<float>(hud.width) / static_cast<float>(hud.height);
	}
	for (int eye = 0; eye < 2; ++eye) {
		submit.eyePose[eye] = ToLink(Compose(given[eye].head, headset.eyeToHead[eye]));
		submit.fov[eye] = WholePictureFov(given[eye].bounds, headset.projection[eye]);
		const ViewMapping& drawn = report.eye[eye];
		if (report.world && drawn.known) {
			submit.eyeMap[eye] = MapOf(drawn.base, drawn.baseYaw, drawn.referenceYaw, drawn.referencePosition, report.unitsPerMetre);
		}
	}
	return submit;
}

// The runtime counts the recenters it asks for. The count found first is
// where it stands, not a request; a change after that is one.
inline bool RecenterAsked(UInt32 count, UInt32& seen, bool& known) {
	const bool asked = known && count != seen;
	seen = count;
	known = true;
	return asked;
}

// The part of an eye's picture that goes into the runtime's texture: the
// eye's own rectangle, where it lies inside the picture and fits into the
// texture. `exact`: all of the rectangle fills all of the texture.
struct CopyPlan {
	bool copy = false;
	UInt32 x = 0, y = 0, width = 0, height = 0;
	bool exact = false;
};

inline CopyPlan PlanCopy(const PixelRect& part, UInt32 pictureWidth, UInt32 pictureHeight, UInt32 textureWidth,
                         UInt32 textureHeight) {
	CopyPlan plan;
	if (part.width == 0 || part.height == 0 || textureWidth == 0 || textureHeight == 0 || part.x >= pictureWidth ||
	    part.y >= pictureHeight) {
		return plan;
	}
	const auto smaller = [](UInt32 a, UInt32 b) { return a < b ? a : b; };
	plan.copy = true;
	plan.x = part.x;
	plan.y = part.y;
	plan.width = smaller(smaller(part.width, pictureWidth - part.x), textureWidth);
	plan.height = smaller(smaller(part.height, pictureHeight - part.y), textureHeight);
	plan.exact = plan.width == part.width && plan.height == part.height && plan.width == textureWidth &&
	             plan.height == textureHeight;
	return plan;
}

}  // namespace blvr::vr::chasm
