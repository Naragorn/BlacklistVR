#include "vr/ViewNotes.h"

#include "core/Log.h"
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

}  // namespace blvr::vr
