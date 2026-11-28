#pragma once

#include <cmath>

#include "core/Types.h"
#include "vr/EyeProjection.h"
#include "vr/HudPlacement.h"
#include "vr/VrMath.h"

namespace blvr::vr {

// Pictures that are not the world - a loading screen, a film: the game draws
// them once, flat, into the frame, from a thread of their own. Handed to
// both eyes as they are they would fill everything an eye sees and more. So
// they are shown on a screen in the room, where the interface's plane is
// (vr/HudPlacement.h): the runtime draws that screen itself (an overlay), in
// front of nothing - the world's picture is taken away for as long.
//
// A menu that covers the game goes the same way ([VR] MenuScreen=1): for as
// long, a tick is one render of the game's own view of its frame, as on a
// monitor, and that picture is what the screen shows. The screen stands
// still - upright and where it was put, whatever the head does - because the
// runtime draws it into each eye from the head's pose of the moment, which a
// rectangle inside the eyes' own pictures cannot be.
//
// What the screen shows is the stage's part of the frame: these pictures
// are made for 16:9 and sit in the middle of a frame of another shape.
//
// Pure; tests/FlatScreenTest.cpp.

// The stage's part of a frame of this size, as a rectangle of the picture:
// the middle band of a frame narrower than the stage, the middle pillar of
// a wider one. Without a size: the whole picture.
inline EyeBounds StagePart(UInt32 frameWidth, UInt32 frameHeight, float stageAspect) {
	EyeBounds part;
	if (frameWidth == 0 || frameHeight == 0) {
		return part;
	}
	const float stage = stageAspect > 1e-3f ? stageAspect : 16.0f / 9.0f;
	const float frame = static_cast<float>(frameWidth) / static_cast<float>(frameHeight);
	if (frame < stage) {
		const float share = frame / stage;
		part.vMin = (1.0f - share) * 0.5f;
		part.vMax = 1.0f - part.vMin;
	} else if (frame > stage) {
		const float share = stage / frame;
		part.uMin = (1.0f - share) * 0.5f;
		part.uMax = 1.0f - part.uMin;
	}
	return part;
}

// The same part in pixels: where the interface's viewport goes in a frame
// that nobody has cut to the stage's shape.
inline HudRect StageRect(UInt32 frameWidth, UInt32 frameHeight, float stageAspect) {
	HudRect rect;
	if (frameWidth == 0 || frameHeight == 0) {
		return rect;
	}
	const EyeBounds part = StagePart(frameWidth, frameHeight, stageAspect);
	const auto round = [](float value) { return static_cast<SInt32>(value + 0.5f); };
	rect.x = round(part.uMin * static_cast<float>(frameWidth));
	rect.y = round(part.vMin * static_cast<float>(frameHeight));
	rect.width = round((part.uMax - part.uMin) * static_cast<float>(frameWidth));
	rect.height = round((part.vMax - part.vMin) * static_cast<float>(frameHeight));
	return rect;
}

// What a tick shows: the eyes' pictures of the world, or the screen in the
// room. The screen: wanted ([VR] MenuScreen=1), a scene covers the game, the
// runtime has given the screen (an overlay), and straight ahead is known -
// the screen stands ahead of the recenter reference.
enum class Showing : UInt8 { Eyes, Screen };

inline Showing WhatToShow(SInt32 menuScreen, bool covered, bool screenReady, bool referenceKnown) {
	return menuScreen == 1 && covered && screenReady && referenceKnown ? Showing::Screen : Showing::Eyes;
}

inline float PlaneDistance(const HudPlane& plane) { return plane.distance > kNearestHud ? plane.distance : kNearestHud; }

// How wide the screen is, metres: the plane's angle at its distance.
inline float ScreenWidthMetres(const HudPlane& plane) {
	const float toRadians = 3.14159265358979f / 180.0f;
	return 2.0f * PlaneDistance(plane) * std::tan(Clamp(plane.widthDegrees, 1.0f, 178.0f) * 0.5f * toRadians);
}

// The screen's place against the head (for a head that has no reference
// yet): straight ahead at the plane's distance, facing back.
inline Pose ScreenAtHead(const HudPlane& plane) {
	const float toRadians = 3.14159265358979f / 180.0f;
	const float distance = PlaneDistance(plane);
	Pose pose;
	pose.position = {0.0f, -distance * std::tan(Clamp(plane.lowerDegrees, -89.0f, 89.0f) * toRadians), -distance};
	return pose;
}

// The screen's place in the room (tracking space): ahead of the recenter
// reference - its heading, its place - so that it stays where it is while
// the head looks around.
inline Pose ScreenInRoom(const HudPlane& plane, float referenceYaw, Vec3 referencePosition) {
	Pose reference = YawPose(referenceYaw);
	reference.position = referencePosition;
	return Compose(reference, ScreenAtHead(plane));
}

}  // namespace blvr::vr
