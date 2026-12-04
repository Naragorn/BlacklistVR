#include "vr/CameraBlend.h"

#include "core/Readable.h"
#include "game/EngineLayout.h"

namespace blvr::vr {

using game::Field;
using mem::Readable;

int BlendTarget(void* state) {
	if (state == nullptr || !Readable(state, game::kBlendWeight + sizeof(float))) {
		return -1;
	}
	void* to = Field<void*>(state, game::kBlendTo);
	if (to == nullptr || !Readable(to, game::kCameraStateMode + sizeof(SInt32))) {
		return -1;
	}
	return Field<SInt32>(to, game::kCameraStateKind);
}

bool EndBlend(void* state) {
	if (state == nullptr || !Readable(state, game::kBlendWeight + sizeof(float))) {
		return false;
	}
	Field<float>(state, game::kBlendProgress) = 1.0f;
	Field<float>(state, game::kBlendWeight) = 1.0f;
	return true;
}

}  // namespace blvr::vr
