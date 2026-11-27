#pragma once

#include <cmath>

namespace blvr::vr {

// An eye's frustum as IVRSystem::GetProjectionRaw gives it: the tangents of
// the angles from the view axis. left is negative and right positive. The
// vertical pair is named backwards (Valve's own ComposeProjection puts
// "bottom" at the upper edge; OBVR confirmed it in a headset,
// docs/vr-modding/rendering-and-stereo.md there): `top` is negative and
// belongs to the lower edge, `bottom` positive and to the upper.
struct RawProjection {
	float left = -1.0f, right = 1.0f, top = -1.0f, bottom = 1.0f;
};

// The same frustum in the engine's own terms. The engine builds a camera's
// projection from a horizontal field of view, and can cut a sub-rectangle
// out of that symmetric frustum (0x0162B590, flag 4: the bounds are fractions
// of the symmetric frustum's half extents, the centre at 0, +1 the right and
// the upper edge). An eye's frustum is asymmetric, so it is given as the
// symmetric frustum that just covers it sideways plus the rectangle to cut.
struct EngineFrustum {
	float fovDegrees = 90.0f;
	float left = -1.0f, right = 1.0f, top = 1.0f, bottom = -1.0f;
};

// widthOverHeight: the aspect the engine derives the vertical extent from
// (the frame's width times the pixel aspect, over its height).
inline EngineFrustum ToEngineFrustum(const RawProjection& raw, float widthOverHeight) {
	const float kDegreesPerRadian = 57.29577951308232f;
	float reference = std::fabs(raw.left) > std::fabs(raw.right) ? std::fabs(raw.left) : std::fabs(raw.right);
	if (!(reference > 1e-4f) || !(widthOverHeight > 1e-4f)) {
		return EngineFrustum{};
	}
	const float vertical = reference / widthOverHeight;
	EngineFrustum out;
	out.fovDegrees = 2.0f * std::atan(reference) * kDegreesPerRadian;
	out.left = raw.left / reference;
	out.right = raw.right / reference;
	out.top = raw.bottom / vertical;
	out.bottom = raw.top / vertical;
	return out;
}

}  // namespace blvr::vr
