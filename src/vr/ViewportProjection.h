#pragma once

#include "game/EngineLayout.h"

namespace blvr::vr {

// The projection fields of a viewport BlacklistVR writes for an eye, read
// before and written back after (vr/Director.cpp, SubmitViewHook).
struct ViewportProjection {
	SInt32 scaleX, scaleY, subFrustum;
	float left, right, top, bottom;
	SInt32 fullX, fullY, fovByAspect;
};

inline ViewportProjection ReadProjection(void* viewport) {
	using game::Field;
	return {Field<SInt32>(viewport, game::kViewportScaleX), Field<SInt32>(viewport, game::kViewportScaleY),
	        Field<SInt32>(viewport, game::kViewportSubFrustum), Field<float>(viewport, game::kViewportSubLeft),
	        Field<float>(viewport, game::kViewportSubRight), Field<float>(viewport, game::kViewportSubTop),
	        Field<float>(viewport, game::kViewportSubBottom), Field<SInt32>(viewport, game::kViewportFullX),
	        Field<SInt32>(viewport, game::kViewportFullY), Field<SInt32>(viewport, game::kViewportFovByAspect)};
}

inline void WriteProjection(void* viewport, const ViewportProjection& p) {
	using game::Field;
	Field<SInt32>(viewport, game::kViewportScaleX) = p.scaleX;
	Field<SInt32>(viewport, game::kViewportScaleY) = p.scaleY;
	Field<SInt32>(viewport, game::kViewportSubFrustum) = p.subFrustum;
	Field<float>(viewport, game::kViewportSubLeft) = p.left;
	Field<float>(viewport, game::kViewportSubRight) = p.right;
	Field<float>(viewport, game::kViewportSubTop) = p.top;
	Field<float>(viewport, game::kViewportSubBottom) = p.bottom;
	Field<SInt32>(viewport, game::kViewportFullX) = p.fullX;
	Field<SInt32>(viewport, game::kViewportFullY) = p.fullY;
	Field<SInt32>(viewport, game::kViewportFovByAspect) = p.fovByAspect;
}

}  // namespace blvr::vr
