// The figure's fingers curled as the player's (vr/FigureHands.h).

#include <cmath>
#include <cstdio>

#include "vr/FigureHands.h"

using namespace blvr;
using namespace blvr::vr;
using game::Vector;

namespace {

int g_failed = 0;

void Check(bool ok, const char* what) {
	std::printf("  %s %s\n", ok ? "ok  " : "FAIL", what);
	if (!ok) {
		++g_failed;
	}
}

bool Near(float a, float b, float eps = 1e-3f) { return std::fabs(a - b) <= eps; }
bool Near(const Vector& a, const Vector& b, float eps = 1e-3f) { return Near(a.x, b.x, eps) && Near(a.y, b.y, eps) && Near(a.z, b.z, eps); }

// A finger of three bones straight along +x (the hand's Y), its knuckle at
// the origin, the thumb's side +z (the hand's Z), the palm towards -y.
struct Finger {
	WorldBone bones[3];
	int chain[3] = {0, 1, 2};
	Finger() {
		bones[0].place = {0, 0, 0};
		bones[1].place = {4, 0, 0};
		bones[2].place = {7, 0, 0};
	}
};

void Curled() {
	std::printf("A finger curled\n");
	const Vector along{1, 0, 0}, thumb{0, 0, 1}, palm{0, -1, 0};
	Finger open;
	CurlFinger(open.bones, 3, open.chain, along, thumb, palm, 0.0f);
	Check(Near(open.bones[1].place, Vector{4, 0, 0}) && Near(open.bones[2].place, Vector{7, 0, 0}), "no curl: straight along the hand");
	Finger fist;
	CurlFinger(fist.bones, 3, fist.chain, along, thumb, palm, 1.0f);
	Check(Near(fist.bones[0].place, Vector{0, 0, 0}), "the knuckle stays");
	Check(Near(Length(fist.bones[1].place - fist.bones[0].place), 4.0f) && Near(Length(fist.bones[2].place - fist.bones[1].place), 3.0f),
	      "the bones keep their lengths");
	Check(fist.bones[1].place.y < -3.5f, "curled: the first bone bent towards the palm");
	Check(fist.bones[2].place.x < fist.bones[1].place.x, "and the second further, back under the knuckle");
	Check(Near(fist.bones[1].place.z, 0.0f) && Near(fist.bones[2].place.z, 0.0f), "about the line of the knuckles only");
	Finger half;
	CurlFinger(half.bones, 3, half.chain, along, thumb, palm, 0.5f);
	Check(half.bones[1].place.y < -0.5f && half.bones[1].place.y > fist.bones[1].place.y, "half curled: between");
	Finger already;
	already.bones[1].place = {0, -4, 0};
	already.bones[2].place = {0, -7, 0};
	CurlFinger(already.bones, 3, already.chain, along, thumb, palm, 0.0f);
	Check(Near(already.bones[1].place, Vector{4, 0, 0}) && Near(already.bones[2].place, Vector{7, 0, 0}),
	      "bent by the game, no curl asked: straightened");
	Finger missing;
	const int none[3] = {0, -1, 2};
	CurlFinger(missing.bones, 3, none, along, thumb, palm, 1.0f);
	Check(Near(missing.bones[1].place, Vector{4, 0, 0}), "a bone not found: the finger as it was");
	Check(Near(CurlAngle(0, 1.0f), 1.4f, 0.01f) && Near(CurlAngle(1, 0.5f), 0.85f, 0.01f) && Near(CurlAngle(2, 2.0f), 1.2f, 0.01f),
	      "each joint its own share of the curl, no more than all of it");
}

}  // namespace

int main() {
	Curled();
	std::printf(g_failed == 0 ? "all passed\n" : "%d failed\n", g_failed);
	return g_failed == 0 ? 0 : 1;
}
