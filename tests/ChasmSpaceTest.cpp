// Checks the arithmetic between the Chasms VR Framework's space and the
// plugin's own (vr/ChasmSpace.h).

#include <cmath>
#include <cstdio>

#include "vr/ChasmSpace.h"
#include "vr/ViewLedger.h"

namespace {

using namespace blvr;
using namespace blvr::vr;
using namespace blvr::vr::chasm;

int g_failures = 0;

void Check(bool condition, const char* what) {
	if (condition) {
		std::printf("  ok    %s\n", what);
	} else {
		std::printf("  FAIL  %s\n", what);
		++g_failures;
	}
}

bool Near(float a, float b, float within = 1e-4f) { return std::fabs(a - b) < within; }
bool Near(Vec3 a, Vec3 b, float within = 1e-4f) { return Near(a.x, b.x, within) && Near(a.y, b.y, within) && Near(a.z, b.z, within); }
bool Near(const Pose& a, const Pose& b) {
	return Near(a.right, b.right) && Near(a.up, b.up) && Near(a.back, b.back) && Near(a.position, b.position);
}

// A turn about the vertical as the framework writes it: from +z (forward)
// towards +x (the right), radians.
LinkPose TurnedRight(float radians, float x, float y, float z) {
	LinkPose pose;
	pose.valid = 1;
	pose.pos[0] = x, pose.pos[1] = y, pose.pos[2] = z;
	pose.rot[0] = 0.0f, pose.rot[1] = std::sin(radians * 0.5f), pose.rot[2] = 0.0f, pose.rot[3] = std::cos(radians * 0.5f);
	return pose;
}

// The framework's own formula for a mapping (its SlotMap): the world point,
// metres, x right, y up, z forward.
Vec3 ByMap(const LinkMap& map, Vec3 trackingLeftHanded) {
	const float dx = trackingLeftHanded.x - map.origin[0], dy = trackingLeftHanded.y - map.origin[1];
	const float dz = trackingLeftHanded.z - map.origin[2];
	const float c = std::cos(map.bodyYaw), s = std::sin(map.bodyYaw);
	return {map.anchor[0] + (dx * c + dz * s) * map.worldPerMetre, map.anchor[1] + dy * map.worldPerMetre,
	        map.anchor[2] + (-dx * s + dz * c) * map.worldPerMetre};
}

void Poses() {
	std::printf("Poses\n");
	LinkPose straight;
	straight.valid = 1;
	straight.pos[0] = 0.1f, straight.pos[1] = 1.6f, straight.pos[2] = 0.3f;
	Pose pose = FromLink(straight);
	Check(Near(pose, Pose{{1, 0, 0}, {0, 1, 0}, {0, 0, 1}, {0.1f, 1.6f, -0.3f}}),
	      "looking straight ahead: the plugin's axes as they are, what is ahead of the origin has a negative z");

	// A quarter turn to the left: the framework's turn is to the right.
	pose = FromLink(TurnedRight(-game::kPi / 2.0f, 0.0f, 0.0f, 0.0f));
	Check(Near(pose, YawPose(game::kPi / 2.0f)), "a quarter turn to the left is the plugin's positive yaw");
	pose = FromLink(TurnedRight(0.4f, 0.0f, 0.0f, 0.0f));
	Check(Near(YawOf(pose), -0.4f), "a turn to the right is a negative yaw");

	// Looking up: for the framework a NEGATIVE turn about x (its pitch is positive downwards).
	LinkPose up;
	up.valid = 1;
	up.rot[0] = std::sin(-0.15f), up.rot[3] = std::cos(-0.15f);
	Check(Near(FromLink(up), PitchPose(0.3f)), "looking up by 0.3");

	// The head tilted to the left, the left ear down: a turn about z, which
	// is the same turn whichever way z points.
	LinkPose tilted;
	tilted.valid = 1;
	tilted.rot[2] = std::sin(0.1f), tilted.rot[3] = std::cos(0.1f);
	Check(Near(FromLink(tilted), RollPose(0.2f)), "tilted to the left by 0.2");

	const Pose head = HeadPose(0.7f, -0.3f, 0.2f, {0.4f, 1.5f, -0.9f});
	const LinkPose there = ToLink(head);
	Check(there.valid == 1 && Near(there.pos[0], 0.4f) && Near(there.pos[1], 1.5f) && Near(there.pos[2], 0.9f),
	      "a pose handed back: tracked, its place with z turned round");
	Check(Near(FromLink(there), head), "there and back: the same pose");
	const float length = std::sqrt(there.rot[0] * there.rot[0] + there.rot[1] * there.rot[1] + there.rot[2] * there.rot[2] +
	                               there.rot[3] * there.rot[3]);
	Check(Near(length, 1.0f), "its rotation has length 1");
	// Every branch of the matrix's way to a quaternion: a half turn about each axis.
	Check(Near(FromLink(ToLink(HeadPose(game::kPi, 0.0f, 0.0f, {}))), HeadPose(game::kPi, 0.0f, 0.0f, {})),
	      "a half turn about the vertical, there and back");
	Check(Near(FromLink(ToLink(PitchPose(game::kPi * 0.99f))), PitchPose(game::kPi * 0.99f)),
	      "nearly a half turn about x, there and back");
	Check(Near(FromLink(ToLink(RollPose(game::kPi * 0.99f))), RollPose(game::kPi * 0.99f)),
	      "nearly a half turn about z, there and back");

	// The eye in the head: the head's pose taken out of the eye's.
	const Pose eyeInHead{{1, 0, 0}, {0, 1, 0}, {0, 0, 1}, {0.032f, 0.0f, -0.01f}};
	const Pose eye = Compose(head, eyeInHead);
	Check(Near(InParent(head, eye), eyeInHead), "the eye against the head: 32 mm to its right, 10 mm ahead");
	Check(Near(Compose(head, InParent(head, eye)), eye), "and put back on the head: the eye");
}

void Projections() {
	std::printf("Fields of view\n");
	const LinkFov fov{-1.2f, 0.9f, 1.0f, -1.1f};
	const RawProjection raw = FromLink(fov);
	Check(Near(raw.left, -1.2f) && Near(raw.right, 0.9f), "left and right as they are");
	Check(Near(raw.bottom, 1.0f) && Near(raw.top, -1.1f),
	      "the upper edge is the raw projection's 'bottom', the lower its 'top' (vr/EyeProjection.h)");
	const LinkFov back = ToLink(raw);
	Check(Near(back.left, fov.left) && Near(back.right, fov.right) && Near(back.up, fov.up) && Near(back.down, fov.down),
	      "there and back: the same field");

	std::printf("The whole picture's field of view\n");
	// The stand-in's Bigscreen Beyond: both eyes rendered with the centred
	// frustum that covers both, the eye's own field a rectangle of the picture.
	const RawProjection left{-1.1516f, 0.8250f, -1.1646f, 0.8165f}, right{-0.8419f, 1.1417f, -1.1572f, 0.8309f};
	const CentredFrustum rendered = FitToFrame(CoveringFrustum(left, right), 2986.0f / 3020.0f);
	for (int eye = 0; eye < 2; ++eye) {
		const RawProjection& own = eye == 0 ? left : right;
		const LinkFov whole = WholePictureFov(BoundsOfEye(rendered, own), own);
		Check(Near(whole.left, -rendered.halfWidth, 1e-3f) && Near(whole.right, rendered.halfWidth, 1e-3f) &&
		          Near(whole.up, rendered.halfHeight, 1e-3f) && Near(whole.down, -rendered.halfHeight, 1e-3f),
		      eye == 0 ? "the left eye's whole picture: the centred frustum it was rendered with"
		               : "the right eye's whole picture: the same centred frustum");
	}
	LinkFov whole = WholePictureFov(EyeBounds{}, left);
	Check(Near(whole.left, left.left) && Near(whole.right, left.right) && Near(whole.up, left.bottom) && Near(whole.down, left.top),
	      "the eye's field over the whole picture: that field");
	whole = WholePictureFov(EyeBounds{0.25f, 0.5f, 0.75f, 1.0f}, RawProjection{-1.0f, 1.0f, -1.0f, 1.0f});
	Check(Near(whole.left, -2.0f) && Near(whole.right, 2.0f), "a rectangle in the middle half across: twice the field across");
	Check(Near(whole.up, 3.0f) && Near(whole.down, -1.0f), "a rectangle in the lower half: the field reaches as far again upwards");
	whole = WholePictureFov(EyeBounds{0.5f, 0.0f, 0.5f, 1.0f}, left);
	Check(Near(whole.left, left.left) && Near(whole.up, left.bottom), "a rectangle with no width: the eye's field, nothing divided by nothing");

	std::printf("Which runtime\n");
	bool known = false;
	Check(RuntimeKindByName("Chasm", &known) == RuntimeKind::Chasm && known, "Chasm");
	Check(RuntimeKindByName("chasm", &known) == RuntimeKind::Chasm && known, "in any case");
	Check(RuntimeKindByName("OpenVR", &known) == RuntimeKind::OpenVR && known, "OpenVR");
	Check(RuntimeKindByName("openxr", &known) == RuntimeKind::OpenVR && !known, "anything else: OpenVR, and not known");
	Check(RuntimeKindByName("", &known) == RuntimeKind::OpenVR && !known, "nothing: OpenVR, and not known");
	Check(RuntimeKindByName(nullptr, &known) == RuntimeKind::OpenVR && !known, "no text at all: OpenVR");
	Check(RuntimeKindByName("chasms", &known) == RuntimeKind::OpenVR && !known, "a longer word is another word");
}

void Headsets() {
	std::printf("The headset, from a frame\n");
	LinkFrame frame;
	frame.flags = kFrameActive;
	frame.refreshHz = 90.0f;
	frame.eyeSize[0] = 2560, frame.eyeSize[1] = 2570;
	frame.hmd = TurnedRight(0.5f, 0.2f, 1.7f, 0.1f);
	// The eyes 32 mm to either side of the head's middle, along its own right.
	const float c = std::cos(0.5f), s = std::sin(0.5f);
	frame.eyes[0] = TurnedRight(0.5f, 0.2f - 0.032f * c, 1.7f, 0.1f + 0.032f * s);
	frame.eyes[1] = TurnedRight(0.5f, 0.2f + 0.032f * c, 1.7f, 0.1f - 0.032f * s);
	frame.fov[0] = {-1.2f, 0.9f, 1.0f, -1.1f};
	frame.fov[1] = {-0.9f, 1.2f, 1.0f, -1.1f};
	HeadsetInfo headset;
	Check(DescribeHeadset(frame, headset), "a frame with eyes, a size and fields of view describes a headset");
	Check(headset.eyeWidth == 2560 && headset.eyeHeight == 2570 && Near(headset.displayHz, 90.0f), "its size and its rate");
	Check(Near(headset.eyeToHead[0].position, {-0.032f, 0.0f, 0.0f}) && Near(headset.eyeToHead[1].position, {0.032f, 0.0f, 0.0f}),
	      "the eyes 32 mm to either side, in the head's own axes, however the head is turned");
	Check(Near(headset.eyeToHead[0].right, {1, 0, 0}) && Near(headset.eyeToHead[1].back, {0, 0, 1}), "and turned as the head is");
	Check(Near(headset.projection[1].right, 1.2f) && Near(headset.projection[0].top, -1.1f), "the fields of view");

	LinkFrame none = frame;
	none.eyeSize[0] = 0;
	Check(!DescribeHeadset(none, headset), "no eye size: no headset");
	none = frame;
	none.fov[1] = {0.0f, 0.0f, 0.0f, 0.0f};
	Check(!DescribeHeadset(none, headset), "an eye without a field of view: no headset");
	none = frame;
	none.hmd.valid = 0;
	Check(!DescribeHeadset(none, headset), "no tracked head: no headset yet (the eyes' places come from it)");
	none = frame;
	none.eyes[1].valid = 0;
	Check(!DescribeHeadset(none, headset), "an eye not placed: no headset yet");
	Check(HeadTracked(frame), "a frame's head is tracked when the runtime is active and says so");
	none = frame;
	none.flags = 0;
	Check(!HeadTracked(none), "the runtime not active: no head pose");
	none = frame;
	none.hmd.valid = 0;
	Check(!HeadTracked(none), "the head not tracked: no head pose");
}

void Mappings() {
	std::printf("Where the plugin has the player\n");
	// The view stands at (700, 2040, 160) looking 40 degrees to the right of
	// the engine's +x; the reference was taken with the head at (0.3, 1.2,
	// -0.4), turned 25 degrees to the left. A hundred units to the metre.
	const game::Vector base{700.0f, 2040.0f, 160.0f};
	const float baseYaw = 40.0f / 57.29578f, referenceYaw = 25.0f / 57.29578f, unitsPerMetre = 100.0f;
	const Vec3 reference{0.3f, 1.2f, -0.4f};
	const LinkMap map = MapOf(base, baseYaw, referenceYaw, reference, unitsPerMetre);
	Check(Near(map.worldPerMetre, 1.0f), "a metre of the room is a metre of the world");
	Check(Near(map.origin[0], 0.3f) && Near(map.origin[1], 1.2f) && Near(map.origin[2], 0.4f),
	      "the reference's place is the point that maps onto the view's base");
	Check(Near(map.anchor[0], 20.40f) && Near(map.anchor[1], 1.60f) && Near(map.anchor[2], 7.00f),
	      "the base in the framework's world: the engine's y, z and x, in metres");
	// The plugin's own way from a head in the room to the engine's world, and
	// the framework's formula with the mapping reported: the same point.
	const Vec3 heads[] = {{0.3f, 1.2f, -0.4f}, {0.9f, 1.5f, -1.4f}, {-0.6f, 0.8f, 0.7f}, {0.3f, 1.2f, -1.4f}};
	bool same = true;
	for (const Vec3& head : heads) {
		Pose pose;
		pose.position = head;
		const EngineAxes inEngine = AxesInEngine(RelativeTo(pose, referenceYaw, reference), base, baseYaw, unitsPerMetre);
		const Vec3 byMap = ByMap(map, {head.x, head.y, -head.z});
		same = same && Near(ToWorld(inEngine.location, unitsPerMetre), byMap, 1e-3f);
	}
	Check(same, "four heads in the room land where the plugin's own arithmetic puts them");
	Check(Near(ToWorld(game::Vector{700.0f, 2040.0f, 160.0f}, 100.0f), Vec3{20.4f, 1.6f, 7.0f}), "an engine point in the framework's world");
	Check(Near(ToWorld(game::Vector{700.0f, 2040.0f, 160.0f}, 0.0f), Vec3{}), "no scale: no world");
	const LinkMap noScale = MapOf(base, baseYaw, referenceYaw, reference, 0.0f);
	Check(noScale.worldPerMetre == 0.0f, "no scale: a mapping that says 'not given'");

	// Where the head looks, for the state: the head 10 degrees to the left of
	// the reference looks 10 degrees to the left of the base's heading.
	const Pose head = HeadPose(referenceYaw + 10.0f / 57.29578f, 0.2f, 0.0f, reference);
	const LinkTracking tracking = TrackingOf(map, head, 7);
	Check(Near(tracking.lookYaw, baseYaw - 10.0f / 57.29578f), "the look's yaw in the world: the base's heading and the head's turn");
	Check(Near(tracking.lookPitch, -0.2f), "looking up is a negative pitch for the framework");
	Check(tracking.appliedRecenter == 7 && Near(tracking.bodyYaw, map.bodyYaw) && Near(tracking.anchor[2], map.anchor[2]) &&
	          Near(tracking.origin[0], map.origin[0]) && Near(tracking.worldPerMetre, 1.0f),
	      "the state carries the mapping and the recenter it answers");
}

void Flags() {
	std::printf("What the game is doing\n");
	Check(StateFlags({true, false, false, false}) == kStateInGame, "the world, the camera following the figure: in the game");
	Check(StateFlags({true, true, false, false}) == (kStateInGame | kStateScripted), "a shot the game directs: scripted");
	Check(StateFlags({false, false, false, false}) == kStateLoading, "no view of the world (a loading screen, a film): loading");
	Check(StateFlags({true, false, true, false}) == kStateInGame,
	      "something covers the game: not said as a menu - the plugin draws it into the eyes' pictures itself");
	Check(StateFlags({true, false, false, true}) == (kStateInGame | kStatePlayerRig), "the runtime's body and hands asked for");
	Check(StateFlags({true, true, false, true}) == (kStateInGame | kStateScripted), "not in a shot the game directs");
	Check(StateFlags({false, false, false, true}) == kStateLoading, "and not without the world");
	Check(StateFlags({false, false, true, false, true}) == kStateMenu,
	      "what covers the game handed over as a screen: a menu, and the runtime shows its panel");
	Check(StateFlags({true, false, true, true, true}) == (kStateInGame | kStateMenu), "over the world: a menu in the game");
	Check(StateFlags({true, false, false, true, false, true}) == (kStateInGame | kStatePlayerRig | kStateDrawsBody),
	      "the game draws the figure for the runtime's body: the runtime draws none of its own");
	Check(StateFlags({true, false, false, false, false, true}) == kStateInGame, "only with the runtime's body asked for");
	Check(StateFlags({true, true, false, true, false, true}) == (kStateInGame | kStateScripted), "not in a shot the game directs");
	Check(StateFlags({true, false, false, true, false, true, true}) == (kStateInGame | kStatePlayerRig | kStateDrawsBody | kStateCrouched),
	      "Sam crouches: said, for the runtime's crouch by the player's own");
	Check(StateFlags({true, true, false, false, false, false, true}) == (kStateInGame | kStateScripted | kStateCrouched),
	      "in a shot the game directs too: the runtime presses nothing there, its tally of Sam's stance stays right");
	Check(StateFlags({true, false, true, true, true, false, true}) == (kStateInGame | kStateMenu | kStateCrouched),
	      "and under a menu over the world");
	Check(StateFlags({false, false, false, false, false, false, true}) == kStateLoading, "not without the world: nothing is known of him");

	std::printf("A recenter the runtime asks for\n");
	UInt32 seen = 0;
	bool known = false;
	Check(!RecenterAsked(5, seen, known) && seen == 5 && known, "the first count seen is where the runtime stands: nothing asked");
	Check(!RecenterAsked(5, seen, known), "the same count: nothing asked");
	Check(RecenterAsked(6, seen, known) && seen == 6, "a new count: a recenter");
	Check(!RecenterAsked(6, seen, known), "taken once");
}

void Reports() {
	std::printf("What a slot and a state say\n");
	HeadsetInfo headset;
	headset.eyeToHead[0].position = {-0.032f, 0.0f, 0.0f};
	headset.eyeToHead[1].position = {0.032f, 0.0f, 0.0f};
	headset.projection[0] = {-1.2f, 0.9f, -1.1f, 1.0f};
	headset.projection[1] = {-0.9f, 1.2f, -1.1f, 1.0f};
	FrameReport report;
	report.world = true;
	report.unitsPerMetre = 100.0f;
	report.eye[0] = {true, {700.0f, 2040.0f, 160.0f}, 0.5f, 0.2f, {0.3f, 1.2f, -0.4f}};
	report.eye[1] = {true, {710.0f, 2040.0f, 160.0f}, 0.6f, 0.2f, {0.3f, 1.2f, -0.4f}};
	report.now = report.eye[1];
	report.head = HeadPose(0.3f, 0.1f, 0.0f, {0.3f, 1.25f, -0.4f});
	EyeGiven given[2];
	given[0].head = HeadPose(0.0f, 0.0f, 0.0f, {0.0f, 1.6f, 0.0f});
	given[1].head = HeadPose(game::kPi / 2.0f, 0.0f, 0.0f, {0.0f, 1.6f, 0.0f});
	given[0].bounds = given[1].bounds = EyeBounds{0.25f, 0.0f, 0.75f, 1.0f};

	LinkSubmit submit = SubmitOf(41, given, headset, report);
	Check(submit.frameIndex == 41 && submit.flags == kSlotStereo, "the frame it was rendered for, and that it is two eyes' pictures");
	Check(Near(submit.eyePose[0].pos[0], -0.032f) && Near(submit.eyePose[0].pos[1], 1.6f) && Near(submit.eyePose[0].pos[2], 0.0f),
	      "the left eye 32 mm to the left of the head it was rendered with");
	// The right eye's head looks to the left (-x): its right is -z of the plugin's space, the framework's +z.
	Check(Near(submit.eyePose[1].pos[0], 0.0f) && Near(submit.eyePose[1].pos[2], 0.032f),
	      "the right eye to the right of ITS head, which was turned a quarter to the left");
	Check(Near(submit.fov[0].left, -2.25f) && Near(submit.fov[0].right, 1.95f) && Near(submit.fov[1].right, 2.25f),
	      "each eye's whole picture: its own field reckoned on to the picture's edges");
	Check(Near(submit.eyeMap[0].anchor[2], 7.0f) && Near(submit.eyeMap[1].anchor[2], 7.1f) && Near(submit.eyeMap[0].bodyYaw, 0.7f) &&
	          Near(submit.eyeMap[1].bodyYaw, 0.8f),
	      "each eye's own mapping: where its view stood when it was drawn");
	LinkState state = StateOf(report, 3);
	Check(state.flags == kStateInGame && Near(state.tracking.anchor[2], 7.1f) && Near(state.tracking.bodyYaw, 0.8f) &&
	          state.tracking.appliedRecenter == 3,
	      "the state: in the game, the newest mapping, the recenter answered");
	Check(Near(state.tracking.lookYaw, 0.8f - 0.3f) && Near(state.tracking.lookPitch, -0.1f), "and where the head looks in the world");
	Check(state.eyeAboveFeet == 0.0f, "Sam's eyes over his feet not known: 0, the runtime holds no view up");
	report.eyeAboveFeet = 1.58f;
	report.crouched = true;
	state = StateOf(report, 3);
	Check(Near(state.eyeAboveFeet, 1.58f) && (state.flags & kStateCrouched) != 0, "known: his eyes over his feet, and his stance");
	report.eyeAboveFeet = 0.0f;
	report.crouched = false;

	report.eye[0].known = false;
	submit = SubmitOf(42, given, headset, report);
	Check(submit.eyeMap[0].worldPerMetre == 0.0f && submit.eyeMap[1].worldPerMetre == 1.0f,
	      "an eye whose place in the world is not known: its mapping not given");
	report.world = false;
	submit = SubmitOf(43, given, headset, report);
	Check(submit.eyeMap[1].worldPerMetre == 0.0f && submit.flags == kSlotStereo && Near(submit.eyePose[0].pos[1], 1.6f),
	      "a picture that is no view of the world: no mapping, the eyes' places all the same");
	state = StateOf(report, 4);
	Check(state.flags == kStateLoading && state.tracking.worldPerMetre == 0.0f && state.tracking.appliedRecenter == 4,
	      "its state: loading, no mapping, the recenter still answered");
	report.world = true;
	report.now.known = false;
	state = StateOf(report, 5);
	Check(state.flags == kStateInGame && state.tracking.worldPerMetre == 0.0f, "the world from a place not known yet: no mapping");

	std::printf("The game's interface for the runtime's HUD texture\n");
	report.now.known = true;
	const InterfaceGiven none;
	const InterfaceGiven layer{true, false, 2460, 1384};
	const InterfaceGiven screen{true, true, 2460, 1384};
	submit = SubmitOf(44, given, headset, report, none);
	Check(submit.flags == kSlotStereo && submit.hudAspect == 0.0f, "none in the slot: the two eyes alone");
	submit = SubmitOf(45, given, headset, report, layer);
	Check(submit.flags == (kSlotStereo | kSlotHud) && Near(submit.hudAspect, 2460.0f / 1384.0f),
	      "the interface's layer in the slot: over the two eyes, with its shape");
	submit = SubmitOf(46, given, headset, report, screen);
	Check(submit.flags == (kSlotHud | kSlotMenu) && Near(submit.hudAspect, 2460.0f / 1384.0f),
	      "a screen in the slot: the game's whole picture, and no eyes - theirs are not in it");
	submit = SubmitOf(47, given, headset, report, InterfaceGiven{true, false, 100, 0});
	Check(submit.flags == kSlotStereo && submit.hudAspect == 0.0f, "an interface without a size: not said");
	state = StateOf(report, 6, true);
	Check((state.flags & kStateMenu) != 0, "the state with a screen handed over: a menu");
	state = StateOf(report, 6);
	Check((state.flags & kStateMenu) == 0, "and without: none");

	UInt32 width = 0, height = 0;
	HudSizeToAsk(none, 2460, 2288, width, height);
	Check(width == 2460 && height == 1384, "the HUD texture asked for before any interface came: the stage's part of the eyes' picture");
	HudSizeToAsk(none, 3840, 1080, width, height);
	Check(width == 1920 && height == 1080, "of a picture wider than the stage: its middle pillar");
	HudSizeToAsk(InterfaceGiven{true, false, 2986, 3020}, 2986, 3020, width, height);
	Check(width == 2986 && height == 3020, "an interface given: its own size");
	HudSizeToAsk(InterfaceGiven{true, true, 0, 0}, 2460, 2288, width, height);
	Check(width == 2460 && height == 1384, "one given without a size: as none");
	HudSizeToAsk(none, 0, 0, width, height);
	Check(width == 0 && height == 0, "no picture's size known: nothing to ask for");

	Check(WriteFormatOf(27) == 28, "a typeless RGBA texture is written as RGBA, eight bits a channel");
	Check(WriteFormatOf(90) == 87, "a typeless BGRA one as BGRA");
	Check(WriteFormatOf(28) == 28 && WriteFormatOf(87) == 87, "a format that is one already: itself");
	Check(WriteFormatOf(29) == 28 && WriteFormatOf(91) == 87, "an sRGB one: its plain member, an alpha is no colour");
	Check(WriteFormatOf(10) == 0 && WriteFormatOf(0) == 0, "any other: none, nothing is written");
}

void Ledger() {
	std::printf("Where each eye's view stood\n");
	ViewLedger views;
	const Pose head = HeadPose(0.1f, 0.0f, 0.0f, {0.0f, 1.2f, 0.0f});
	FrameReport report = views.Report(true, true, false, false, 100.0f, head);
	Check(!report.eye[0].known && !report.eye[1].known && !report.now.known, "nothing submitted yet: no mapping known");
	const ViewMapping first{true, {100.0f, 200.0f, 50.0f}, 0.5f, 0.1f, {0.0f, 1.2f, 0.0f}};
	const ViewMapping second{true, {110.0f, 200.0f, 50.0f}, 0.6f, 0.1f, {0.0f, 1.2f, 0.0f}};
	views.Submitted(0, first);
	report = views.Report(true, true, false, false, 100.0f, head);
	Check(!report.eye[0].known && report.now.known && report.now.base.x == 100.0f,
	      "a view submitted and not yet a picture: the newest mapping, the eye's picture still the old one");
	views.Pictured(0);
	views.Submitted(1, second);
	views.Submitted(0, second);
	report = views.Report(true, true, false, false, 100.0f, head);
	Check(report.eye[0].known && report.eye[0].base.x == 100.0f && report.eye[0].baseYaw == 0.5f,
	      "the eye's picture keeps the mapping of the view it was drawn from, though a newer view is submitted");
	Check(!report.eye[1].known && report.now.base.x == 110.0f, "the other eye has no picture of its view yet");
	views.Pictured(1);
	views.Pictured(0);
	report = views.Report(true, true, false, false, 100.0f, head);
	Check(report.eye[0].base.x == 110.0f && report.eye[1].base.x == 110.0f, "both pictured: both mappings the views' own");
	views.Submitted(1, ViewMapping{});
	views.Pictured(1);
	report = views.Report(true, true, false, false, 100.0f, head);
	Check(!report.eye[1].known && !report.now.known && report.eye[0].known, "a view of the game's own: noted as not known");
	views.Submitted(2, first);
	views.Submitted(-1, first);
	views.Pictured(2);
	views.Pictured(-1);
	report = views.Report(true, true, false, false, 100.0f, head);
	Check(!report.now.known && report.eye[0].base.x == 110.0f, "an eye that is none (the flush): nothing noted");

	report = views.Report(true, true, true, true, 100.0f, head);
	Check(report.world && !report.directed && report.covered && report.rig && report.unitsPerMetre == 100.0f &&
	          Near(report.head.position.y, 1.2f),
	      "the report carries what it was told");
	Check(StateFlags({report.world, report.directed, report.covered, report.rig}) == (kStateInGame | kStatePlayerRig),
	      "the camera follows the figure, first person: the runtime's own body is wanted");
	report = views.Report(true, false, false, true, 100.0f, head);
	Check(report.directed && StateFlags({report.world, report.directed, report.covered, report.rig}) == (kStateInGame | kStateScripted),
	      "a shot the game directs: scripted, no body of the runtime's");
	report = views.Report(false, true, false, true, 100.0f, head);
	Check(StateFlags({report.world, report.directed, report.covered, report.rig}) == kStateLoading,
	      "a picture shown flat: no world, whatever else is said");
}

void Rects() {
	std::printf("An eye's part of its picture for the runtime's texture\n");
	// The eye's own part is 2563x2569 at (0, 451) of a 2986x3020 picture; the
	// runtime's texture is 2563x2569.
	CopyPlan plan = PlanCopy({0, 451, 2563, 2569}, 2986, 3020, 2563, 2569);
	Check(plan.copy && plan.x == 0 && plan.y == 451 && plan.width == 2563 && plan.height == 2569 && plan.exact,
	      "the part and the texture the same size: copied as it is");
	plan = PlanCopy({0, 451, 2563, 2569}, 2986, 3020, 2560, 2570);
	Check(plan.copy && plan.width == 2560 && plan.height == 2569 && !plan.exact,
	      "a texture some pixels off: what fits of both is copied, and it is said");
	plan = PlanCopy({400, 0, 2600, 3020}, 2986, 3020, 2600, 3020);
	Check(plan.copy && plan.x == 400 && plan.width == 2586 && !plan.exact, "a part that would leave the picture ends at its edge");
	plan = PlanCopy({0, 0, 0, 100}, 2986, 3020, 2560, 2570);
	Check(!plan.copy, "a part with no width: nothing to copy");
	plan = PlanCopy({0, 0, 100, 100}, 2986, 3020, 0, 2570);
	Check(!plan.copy, "no texture: nothing to copy");
	plan = PlanCopy({3000, 0, 100, 100}, 2986, 3020, 2560, 2570);
	Check(!plan.copy, "a part outside the picture: nothing to copy");
}

}  // namespace

int main() {
	Poses();
	Projections();
	Headsets();
	Mappings();
	Flags();
	Reports();
	Ledger();
	Rects();
	std::printf("%s\n", g_failures == 0 ? "all checks passed" : "CHECKS FAILED");
	return g_failures == 0 ? 0 : 1;
}
