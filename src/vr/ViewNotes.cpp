#include "vr/ViewNotes.h"

#define WIN32_LEAN_AND_MEAN
#include <windows.h>

#include "core/Log.h"
#include "game/EngineLayout.h"
#include "game/Rtti.h"

namespace blvr::vr {

void NoteViewClasses(void* controller, void* viewActor, const game::GameImage& image, UInt32 tick) {
	static const void* s_lastController = nullptr;
	static const void* s_lastActor = nullptr;
	const void* controllerClass = controller != nullptr ? *static_cast<void**>(controller) : nullptr;
	const void* actorClass = viewActor != nullptr ? *static_cast<void**>(viewActor) : nullptr;
	if (controllerClass == s_lastController && actorClass == s_lastActor) {
		return;
	}
	s_lastController = controllerClass;
	s_lastActor = actorClass;
	const char* controllerName = game::ClassNameOf(controller, image.base, image.end);
	const char* actorName = game::ClassNameOf(viewActor, image.base, image.end);
	BLVR_LOG("VR: the view's controller is %s, its view actor %s (tick %u)",
	         controllerName != nullptr ? controllerName : "(unknown)", actorName != nullptr ? actorName : "(unknown)", tick);
}

void NoteCameraObject(void* camera, const char* why) {
	static void* s_camera = nullptr;
	static const char* s_why = nullptr;
	if (camera == s_camera && (camera != nullptr || why == s_why)) {
		return;
	}
	s_camera = camera;
	s_why = why;
	if (camera == nullptr) {
		BLVR_LOG("VR: no camera object of the player's - %s", why);
		return;
	}
	MEMORY_BASIC_INFORMATION region = {};
	const bool known = VirtualQuery(camera, &region, sizeof(region)) != 0;
	const UInt32 left =
	    known ? reinterpret_cast<UInt32>(region.BaseAddress) + static_cast<UInt32>(region.RegionSize) - reinterpret_cast<UInt32>(camera)
	          : 0;
	BLVR_LOG("VR: the player's camera object is %p - %s", camera,
	         left >= game::kCameraObjectSize ? "in one region of memory" : "across two regions of memory");
}

void NoteViewsBehind(UInt32 behind, int antialiasing, bool setByDebug) {
	static UInt32 s_behind = 2;
	if (behind == s_behind) {
		return;
	}
	s_behind = behind;
	BLVR_LOG("VR: a render presents %s (the game's antialiasing is %d%s)",
	         behind != 0 ? "the view of the render before it - a tick is the two eyes and a flush"
	                     : "the view it submits - a tick is the two eyes",
	         antialiasing, setByDebug ? "; set by [Debug] ViewsBehind" : "");
}

void NoteFrustum(SInt32 width, SInt32 height, const CentredFrustum& rendered, const HeadsetInfo& headset) {
	static SInt32 s_width = 0, s_height = 0;
	static float s_halfWidth = 0.0f;
	if (width == s_width && height == s_height && rendered.halfWidth == s_halfWidth) {
		return;
	}
	s_width = width;
	s_height = height;
	s_halfWidth = rendered.halfWidth;
	const EyeBounds left = BoundsOfEye(rendered, headset.projection[0]);
	const EyeBounds right = BoundsOfEye(rendered, headset.projection[1]);
	BLVR_LOG("VR: both eyes are rendered %.2f degrees across into %dx%d (half extents %.4f x %.4f); the left eye's part "
	         "is u %.4f..%.4f, v %.4f..%.4f, the right eye's u %.4f..%.4f, v %.4f..%.4f",
	         FovDegrees(rendered), width, height, rendered.halfWidth, rendered.halfHeight, left.uMin, left.uMax,
	         left.vMin, left.vMax, right.uMin, right.uMax, right.vMin, right.vMax);
}

void NoteHeadPose(bool valid, UInt32 tick) {
	static bool s_said = false, s_valid = false;
	if (s_said && s_valid == valid) {
		return;
	}
	s_said = true;
	s_valid = valid;
	BLVR_LOG(valid ? "VR: the runtime gives a head pose (tick %u)"
	               : "VR: the runtime gives no valid head pose (tick %u) - the picture stays where the game's camera looks "
	                 "until the headset is tracked",
	         tick);
}

void NoteInterfaceWay(HudWay way, bool screen, UInt32 tick) {
	static HudWay s_way = HudWay::AsDrawn;
	if (way == s_way || screen) {
		return;
	}
	s_way = way;
	BLVR_LOG(way == HudWay::InRoom     ? "VR: the interface over the world is drawn on its layer in the room (tick %u)"
	         : way == HudWay::WithHead ? "VR: the interface over the world goes with the head (tick %u)"
	                                   : "VR: the interface over the world stays where the game draws it (tick %u)",
	         tick);
}

}  // namespace blvr::vr
