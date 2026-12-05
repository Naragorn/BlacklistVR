// The figure's arm posed to the runtime's arm (vr/FigureArms.h) and the
// turns it is made of (vr/BoneMath.h).

#include <cmath>
#include <cstdio>

#include "vr/FigureArms.h"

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

const Vector kX{1, 0, 0}, kY{0, 1, 0}, kZ{0, 0, 1};

void Turns() {
	std::printf("Turns\n");
	const Quat a = OfColumns(kY, Vector{-1, 0, 0}, kZ);  // a quarter turn about z
	Check(Near(Rotate(a, kX), kY) && Near(Rotate(a, kY), Vector{-1, 0, 0}) && Near(Rotate(a, kZ), kZ),
	      "a turn made of three columns takes x, y, z to them");
	const Quat b = OfColumns(kX, Vector{0, 0, 1}, Vector{0, -1, 0});  // a quarter turn about x
	const Vector v{0.3f, -0.7f, 2.0f};
	Check(Near(Rotate(Mul(a, b), v), Rotate(a, Rotate(b, v))), "a product turns by its right one first");
	Check(Near(Rotate(Mul(Conj(a), a), v), v), "a turn and its conjugate undo each other");
	const Vector u = Normalized(Vector{1, 2, 3}), w = Normalized(Vector{-2, 0.5f, 1});
	Check(Near(Rotate(FromTo(u, w), u), w), "from one way to another: the first is turned into the second");
	Check(Near(Rotate(FromTo(u, u), v), v), "from a way to itself: no turn");
	const Quat back = FromTo(kX, Vector{-1, 0, 0});
	Check(Near(Rotate(back, kX), Vector{-1, 0, 0}) && Near(Length(Rotate(back, kY)), 1.0f), "to the opposite way: half a turn");
	Check(Near(Cross(kX, kY), kZ) && Near(Dot(kX, kY), 0.0f), "the cross product of x and y is z");
}

void Bones() {
	std::printf("Bones turned together\n");
	WorldBone bones[3];
	bones[0].place = {10, 0, 0};
	bones[1].place = {20, 0, 0};
	bones[2].place = {20, 5, 0};
	const bool under[3] = {false, true, true};
	const Quat quarter = OfColumns(kY, Vector{-1, 0, 0}, kZ);
	TurnBones(bones, under, 3, quarter, Vector{10, 0, 0});
	Check(Near(bones[0].place, Vector{10, 0, 0}) && Near(bones[0].turn.w, 1.0f), "a bone not marked stays");
	Check(Near(bones[1].place, Vector{10, 10, 0}) && Near(bones[2].place, Vector{5, 10, 0}), "the marked ones turn about the pivot");
	Check(Near(Rotate(bones[1].turn, kX), kY), "and their own axes with them");
}

// A straight left-to-right arm along x: shoulder 0, elbow 30, wrist 55, the
// knuckles 8 on, the index finger towards +z (the thumb's side), the pinky
// towards -z.
struct Arm {
	WorldBone bones[7];
	SInt16 parents[7] = {-1, 0, 1, 2, 2, 2, 2};
	ArmBones index{0, 1, 2, 3, 4, 5};
	Arm() {
		bones[0].place = {0, 0, 0};
		bones[1].place = {30, 0, 0};
		bones[2].place = {55, 0, 0};
		bones[3].place = {63, 0, 2};   // index
		bones[4].place = {63, 0, 0};   // middle
		bones[5].place = {62, 0, -2};  // pinky
		bones[6].place = {58, 0, 4};   // thumb
	}
	ArmMasks Masks() const {
		ArmMasks masks;
		SubtreeOf(parents, 7, index.upper, masks.upper);
		SubtreeOf(parents, 7, index.fore, masks.fore);
		SubtreeOf(parents, 7, index.hand, masks.hand);
		return masks;
	}
};

void Elbow() {
	std::printf("The elbow\n");
	bool clamped = false;
	const Vector s{0, 0, 0}, t{40, 0, 0}, pole{0, 1, 0};
	const Vector e = ElbowFor(s, 30, 25, t, pole, kZ, clamped);
	Check(Near(Length(e - s), 30.0f) && Near(Length(t - e), 25.0f) && !clamped, "on both bones' lengths");
	Check(e.y > 0.0f && Near(e.z, 0.0f), "bent towards the pole");
	const Vector far = ElbowFor(s, 30, 25, Vector{100, 0, 0}, pole, kZ, clamped);
	Check(clamped && Near(far, Vector{30, 0, 0}, 0.2f), "a wrist out of reach: the arm straight towards it");
	const Vector near = ElbowFor(s, 30, 25, Vector{1, 0, 0}, pole, kZ, clamped);
	Check(clamped && Near(Length(near - s), 30.0f), "a wrist nearer than the bones can fold: as near as they can");
	const Vector along = ElbowFor(s, 30, 25, t, Vector{1, 0, 0}, kZ, clamped);
	Check(along.z > 0.0f && Near(along.y, 0.0f), "a pole along the reach says nothing: the other one is taken");
}

void Posed() {
	std::printf("The arm posed\n");
	Arm arm;
	const ArmMasks masks = arm.Masks();
	ArmTarget target;
	target.shoulder = {0, 0, 0};
	target.elbow = {0, 30, 0};  // the runtime's elbow up: the pole
	target.wrist = {30, 30, 0};
	target.along = kY;       // the hand points up
	target.thumb = {-1, 0, 0};  // the thumb backwards
	const ArmPosed posed = PoseArm(arm.bones, 7, arm.index, masks, target);
	Check(posed.posed && Near(posed.missed, 0.0f, 0.01f), "posed, the wrist reached");
	Check(Near(arm.bones[2].place, target.wrist, 0.01f), "the wrist at the runtime's wrist");
	Check(Near(Length(arm.bones[1].place - arm.bones[0].place), 30.0f, 0.01f) &&
	          Near(Length(arm.bones[2].place - arm.bones[1].place), 25.0f, 0.01f),
	      "the bones keep their lengths");
	Check(Near(arm.bones[0].place, Vector{0, 0, 0}), "the shoulder stays where the game has it");
	Check(arm.bones[1].place.y > 0.0f && Cross(arm.bones[1].place, target.wrist).z < 0.0f,
	      "the elbow on the runtime's elbow's side");
	const Vector middle = Normalized(arm.bones[4].place - arm.bones[2].place);
	const Vector across = arm.bones[3].place - arm.bones[5].place;
	Check(Near(middle, kY, 0.01f), "the hand points where the runtime's points");
	Check(Dot(across, target.thumb) > 0.9f * Length(across), "its thumb's side where the runtime's is");
	Check(Near(Length(arm.bones[6].place - arm.bones[2].place), Length(Vector{3, 0, 4}), 0.01f), "the thumb comes with the hand");
}

void OutOfReach() {
	std::printf("Out of reach, and nothing to pose\n");
	Arm arm;
	const ArmMasks masks = arm.Masks();
	ArmTarget target;
	target.shoulder = {0, 0, 0};
	target.elbow = {0, 30, 0};
	target.wrist = {0, 100, 0};
	target.along = kY;
	target.thumb = kZ;
	const ArmPosed posed = PoseArm(arm.bones, 7, arm.index, masks, target);
	Check(posed.posed && Near(posed.missed, 45.0f, 0.3f), "posed, the wrist 45 short of the runtime's");
	Check(Near(arm.bones[2].place, Vector{0, 55, 0}, 0.3f), "the arm straight towards it");

	Arm untouched;
	ArmTarget bad = target;
	bad.along = {0, 0, 0};
	const ArmPosed refused = PoseArm(untouched.bones, 7, untouched.index, masks, bad);
	Check(!refused.posed && Near(untouched.bones[2].place, Vector{55, 0, 0}), "a hand with no way to point: nothing changed");
	ArmBones missing = untouched.index;
	missing.middle = -1;
	Check(!PoseArm(untouched.bones, 7, missing, masks, target).posed, "a finger not found: nothing changed");
	missing = untouched.index;
	missing.hand = 9;
	Check(!PoseArm(untouched.bones, 7, missing, masks, target).posed, "a bone past the end: nothing changed");
	Check(Near(untouched.bones[1].place, Vector{30, 0, 0}), "the arm as the game had it");
}

void Torso() {
	std::printf("The torso turned with the runtime's\n");
	// The figure's shoulders across y (its right towards -y), the runtime's
	// turned a quarter to the left.
	const Vector samLeft{0, 20, 150}, samRight{0, -20, 150};
	bool turned = false;
	Quat q = TorsoTurn(samLeft, samRight, Vector{20, 0, 140}, Vector{-20, 0, 140}, 1.6f, turned);
	Check(turned && Near(Rotate(q, Vector{0, -1, 0}), Vector{-1, 0, 0}, 0.01f), "its right turned to where the runtime's right is");
	Check(Near(Rotate(q, Vector{0, 0, 1}), Vector{0, 0, 1}, 0.01f), "about the upright only: the height of the shoulders is not the runtime's");
	q = TorsoTurn(samLeft, samRight, Vector{20, 0, 140}, Vector{-20, 0, 140}, 0.5f, turned);
	const Vector right = Rotate(q, Vector{0, -1, 0});
	Check(turned && Near(std::acos(Dot(right, Vector{0, -1, 0})), 0.5f, 0.01f), "no further than the most it may");
	q = TorsoTurn(samLeft, samRight, samLeft, samRight, 1.0f, turned);
	Check(turned && Near(Rotate(q, Vector{1, 2, 3}), Vector{1, 2, 3}), "already turned so: no turn");
	q = TorsoTurn(samLeft, samRight, Vector{0, 0, 140}, Vector{0, 0, 180}, 1.0f, turned);
	Check(!turned && Near(q.w, 1.0f), "shoulders one above the other: no way across, no turn");
}

void TorsoPosed() {
	std::printf("The torso and the arms together\n");
	// A spine bone with the arm of the tests above under it.
	WorldBone bones[8];
	SInt16 parents[8] = {-1, 0, 1, 2, 3, 3, 3, 3};
	bones[0].place = {0, 0, 0};    // spine
	bones[1].place = {0, -20, 0};  // shoulder of the arm: to the spine's right
	bones[2].place = {30, -20, 0};
	bones[3].place = {55, -20, 0};
	bones[4].place = {63, -20, 2};
	bones[5].place = {63, -20, 0};
	bones[6].place = {62, -20, -2};
	bones[7].place = {58, -20, 4};
	bool spine[8];
	SubtreeOf(parents, 8, 0, spine);
	TurnBones(bones, spine, 8, FromTo(Vector{0, -1, 0}, Vector{-1, 0, 0}), bones[0].place);
	Check(Near(bones[1].place, Vector{-20, 0, 0}) && Near(bones[3].place, Vector{-20, -55, 0}), "the spine turned: the arm on it goes along");
}

void Shift() {
	std::printf("The torso moved to the runtime's shoulders\n");
	const Vector samLeft{0, 20, 150}, samRight{0, -20, 150};
	Vector d = TorsoShift(samLeft, samRight, Vector{10, 25, 170}, Vector{10, -15, 170}, 30.0f);
	Check(Near(d, Vector{10, 5, 0}), "the middle of the shoulders to the runtime's, across only - the height stays the game's");
	d = TorsoShift(samLeft, samRight, Vector{80, 0, 150}, Vector{80, -40, 150}, 30.0f);
	Check(Near(Length(d), 30.0f) && d.x > 0.0f && Near(d.z, 0.0f), "no further than the most it may");
	d = EyesToPlace(Vector{140, 10, 160}, Vector{100, 0, 100}, 60.0f);
	Check(Near(d, Vector{-40, -10, 0}), "the eyes over the place: across only");
	d = EyesToPlace(Vector{200, 0, 160}, Vector{100, 0, 100}, 60.0f);
	Check(Near(d, Vector{-60, 0, 0}), "no further than the most it may");
	WorldBone bones[3];
	bones[0].place = {1, 2, 3};
	bones[1].place = {4, 5, 6};
	const bool marked[3] = {true, false, true};
	MoveBones(bones, marked, 3, Vector{10, 0, -1});
	Check(Near(bones[0].place, Vector{11, 2, 2}) && Near(bones[1].place, Vector{4, 5, 6}) && Near(bones[2].place, Vector{10, 0, -1}),
	      "the marked bones moved, the others not");
}

void Blend() {
	std::printf("From the game's pose to the player's and back\n");
	WorldBone game[2], posed[2];
	game[0].place = {0, 0, 0};
	posed[0].place = {10, 0, 0};
	posed[0].turn = OfColumns(kY, Vector{-1, 0, 0}, kZ);
	game[1].place = {5, 5, 5};
	posed[1].place = {7, 7, 7};
	const bool marked[2] = {true, false};
	WorldBone half[2] = {posed[0], posed[1]};
	BlendBones(half, game, marked, 2, 0.5f);
	Check(Near(half[0].place, Vector{5, 0, 0}), "half way: the place half way");
	const Vector x = Rotate(half[0].turn, kX);
	Check(Near(Length(x), 1.0f) && Near(x.x, x.y, 0.01f), "and the turn half way (an eighth about z)");
	Check(Near(half[1].place, Vector{7, 7, 7}), "a bone not marked keeps what it has");
	WorldBone all[2] = {posed[0], posed[1]};
	BlendBones(all, game, marked, 2, 1.0f);
	Check(Near(all[0].place, Vector{10, 0, 0}), "all the way: the player's");
	WorldBone none[2] = {posed[0], posed[1]};
	BlendBones(none, game, marked, 2, 0.0f);
	Check(Near(none[0].place, Vector{0, 0, 0}) && Near(none[0].turn.w, 1.0f), "none of the way: the game's");
	float weight = 0.0f;
	weight = BlendWeightStep(weight, true, 0.1f);
	Check(Near(weight, 0.4f), "towards the player's: a quarter second to all");
	weight = BlendWeightStep(weight, true, 1.0f);
	Check(Near(weight, 1.0f), "and no further");
	weight = BlendWeightStep(weight, false, 0.125f);
	Check(Near(weight, 0.5f) && Near(BlendWeightStep(0.0f, false, 1.0f), 0.0f), "back the same way, and no further");
}

void Poses() {
	std::printf("Who poses the torso and the arms\n");
	Check(PlayerPoses(Move::Moving, false) && PlayerPoses(Move::Moving, true), "walking: the player, either way");
	Check(!PlayerPoses(Move::HandToHand, false), "a takedown: the game's animation");
	Check(PlayerPoses(Move::HandToHand, true), "a takedown with the player's own body: the player");
	const Move others[] = {Move::None, Move::Cover, Move::Climbing, Move::MarkExecute, Move::Other};
	bool game = true;
	for (const Move move : others) {
		game = game && !PlayerPoses(move, false) && !PlayerPoses(move, true);
	}
	Check(game, "cover, a climb, marking and executing, anything else: the game's animation, either way");
}

}  // namespace

int main() {
	Turns();
	Bones();
	Elbow();
	Posed();
	OutOfReach();
	Torso();
	TorsoPosed();
	Shift();
	Blend();
	Poses();
	std::printf(g_failed == 0 ? "all passed\n" : "%d failed\n", g_failed);
	return g_failed == 0 ? 0 : 1;
}
