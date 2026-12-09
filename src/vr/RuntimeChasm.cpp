#include "vr/RuntimeChasm.h"

#define WIN32_LEAN_AND_MEAN
#include <windows.h>

#include "core/Log.h"
#include "platform/Paths.h"
#include "render/OpaqueAlpha.h"
#include "render/SharedByName.h"
#include "render/TextureCopy.h"
#include "vr/ChasmSpace.h"
#include "vr/HandGun.h"

namespace blvr::vr::chasm {
namespace {

constexpr const char* kLibrary = "blvr_chasm.dll";
// The name the runtime knows the game by: its log's, and its settings
// profile's (profiles\blacklist.toml in the runtime's folder).
constexpr const char* kAdapterName = "blacklist";
// How long the game's start waits for the runtime to describe a tracked
// headset. A headset that sleeps on the desk is not tracked.
constexpr DWORD kHeadsetWaitMs = 20000;
// How long a tick waits for the runtime's next frame. Its frames come at the
// headset's rate; a runtime that stopped must not hold the game.
constexpr UInt32 kFrameWaitMs = 50;

HMODULE g_library = nullptr;
LinkApi g_api;
LinkFrame g_frame;            // the frame the tick was begun with (WaitHead)
bool g_haveFrame = false;
bool g_attached = false;      // the adapter stands on the game's device
bool g_attachRefused = false;
UInt32 g_recenterSeen = 0;
bool g_recenterKnown = false;
bool g_recenterAsked = false;

struct EyeNote {
	bool has = false;
	void* texture = nullptr;
	EyeGiven given;
};
float g_turnApplied = 0.0f;  // the runtime's turning the game has answered for (NoteTurnApplied)
UInt32 g_gunAsked = kGunNone;  // the guns the runtime's hands were last asked to get (vr/HandGun.h, GunWanted)
bool g_drawsBody = false;           // NoteGameDrawsBody
bool g_crouched = false;            // NoteGameStance
float g_eyeAboveFeet = 0.0f;
UInt32 g_gunsCarried = kGunPistol;  // the guns the game carries a weapon for (NoteGunsCarried)

EyeNote g_eyes[2];
bool g_noted = false;  // an eye was handed over since the last Finish

// The game's interface for the HUD texture (NoteInterface): the texture is
// held while it is kept here.
struct InterfaceNote {
	void* texture = nullptr;
	PixelRect part;
	bool screen = false;
};
InterfaceNote g_interface;

InterfaceGiven Shown() { return {g_interface.texture != nullptr, g_interface.screen, g_interface.part.width, g_interface.part.height}; }

void __cdecl LogLine(const char* line) { BLVR_LOG("Chasm: %s", line); }

template <typename Fn>
bool Resolve(Fn& out, const char* name) {
	out = reinterpret_cast<Fn>(GetProcAddress(g_library, name));
	if (out == nullptr) {
		BLVR_LOG("Chasm: %s lacks %s - the game runs flat", kLibrary, name);
	}
	return out != nullptr;
}

bool LoadLink() {
	char path[MAX_PATH];
	if (platform::PluginFilePath(kLibrary, path, sizeof(path))) {
		g_library = LoadLibraryA(path);
	}
	if (g_library == nullptr) {
		BLVR_LOG("Chasm: %s not found beside BlacklistVR.asi (error %lu) - the game runs flat", kLibrary, GetLastError());
		return false;
	}
	const bool whole = Resolve(g_api.abi, "blvr_chasm_abi") && Resolve(g_api.open, "blvr_chasm_open") &&
	                   Resolve(g_api.frame, "blvr_chasm_frame") && Resolve(g_api.request, "blvr_chasm_request") &&
	                   Resolve(g_api.attach, "blvr_chasm_attach") && Resolve(g_api.begin, "blvr_chasm_begin") &&
	                   Resolve(g_api.submit, "blvr_chasm_submit") && Resolve(g_api.state, "blvr_chasm_state") &&
	                   Resolve(g_api.close, "blvr_chasm_close") && Resolve(g_api.hands, "blvr_chasm_hands") &&
	                   Resolve(g_api.gun, "blvr_chasm_gun") && Resolve(g_api.gunAmmo, "blvr_chasm_gun_ammo") &&
	                   Resolve(g_api.gunState, "blvr_chasm_gun_state") && Resolve(g_api.gunFire, "blvr_chasm_gun_fire") &&
	                   Resolve(g_api.body, "blvr_chasm_body") && Resolve(g_api.hud, "blvr_chasm_hud");
	if (!whole) {
		return false;
	}
	if (g_api.abi() != kAbi) {
		BLVR_LOG("Chasm: %s speaks interface %u, the plugin %u - they are not of one build; the game runs flat", kLibrary,
		         g_api.abi(), kAbi);
		return false;
	}
	return true;
}

// The newest frame into g_frame. The runtime's recenter count is watched in
// every frame taken.
bool TakeFrame(UInt32 waitMs) {
	LinkFrame frame;
	if (g_api.frame(waitMs, &frame) == 0) {
		return false;
	}
	g_frame = frame;
	g_haveFrame = true;
	if (RecenterAsked(frame.tracking.recenterSeq, g_recenterSeen, g_recenterKnown)) {
		g_recenterAsked = true;
	}
	return true;
}

// The runtime's textures are asked for in the size and format of the eyes'
// pictures, which go into them whole (vr/ChasmSpace.h, WholePictureFov). The
// runtime reads what is asked with the game's state, so no state is written
// before this was said once: its first textures are the right ones.
// With them a HUD texture for the game's interface, in the interface's own
// size (vr/ChasmSpace.h, HudSizeToAsk): asked anew when that changes, and
// the runtime makes all its textures again.
render::TextureFacts g_asked;
UInt32 g_askedHud[2] = {0, 0};

void AskFor(const render::TextureFacts& facts, const InterfaceGiven& shown) {
	UInt32 hudWidth = 0, hudHeight = 0;
	HudSizeToAsk(shown, facts.width, facts.height, hudWidth, hudHeight);
	if (g_asked.width == facts.width && g_asked.height == facts.height && g_asked.format == facts.format &&
	    g_askedHud[0] == hudWidth && g_askedHud[1] == hudHeight) {
		return;
	}
	g_asked = facts;
	g_askedHud[0] = hudWidth;
	g_askedHud[1] = hudHeight;
	g_api.request(facts.format, kTargetHud, facts.width, facts.height, hudWidth, hudHeight);
	BLVR_LOG("Chasm: the runtime is asked for eye textures of %ux%u, format %u - the eyes' pictures' own - and a HUD texture "
	         "of %ux%u for the game's interface",
	         facts.width, facts.height, facts.format, hudWidth, hudHeight);
}

// The adapter on the game's device, once there is a texture to know the
// device by.
bool Attach(void* texture) {
	if (g_attached || g_attachRefused) {
		return g_attached;
	}
	// (Under Proton the device opens no shared texture by name: render/SharedByName.h.)
	render::OpenByNameThroughKernel(render::DeviceOf(texture));
	g_attached = g_api.attach(render::DeviceOf(texture)) != 0;
	g_attachRefused = !g_attached;
	BLVR_LOG(g_attached ? "Chasm: connecting on the game's device" : "Chasm: no adapter on the game's device - no pictures this session");
	return g_attached;
}

// Said when it changes: whether the runtime takes the pictures.
void SayTaking(bool taking, const char* why) {
	static int s_taking = -1;
	if (s_taking != static_cast<int>(taking)) {
		s_taking = taking;
		BLVR_LOG(taking ? "Chasm: the runtime takes the eyes' pictures%s" : "Chasm: the runtime takes no pictures%s", why);
	}
}

// Both eyes' whole pictures into the slot's textures. Only where each fills
// its texture exactly: a picture copied in part would be shown with a field
// of view it does not have. After a change of the game's frame the runtime's
// textures follow within some frames; until then it keeps showing the last
// picture it was given.
// The interface into the slot's HUD texture, whole and unscaled: only where
// it fills the texture exactly. Said when it changes.
//
// The runtime reads the texture's alpha as the picture's coverage. The
// layer's is that (render/LayerBlend.h). A screen is a copy of the game's
// frame, whose alpha is whatever the game's blending left: it covers all of
// its panel, so its alpha is written as one.
bool CopyInterface(const LinkSlot& slot) {
	static int s_way = -1;
	int way = 0;  // 0 none, 1 the layer, 2 a screen, 3 refused for its size, 4 a screen with the frame's alpha
	bool copied = false;
	render::TextureFacts facts;
	if (g_interface.texture != nullptr && render::FactsOf(g_interface.texture, facts)) {
		const CopyPlan plan = PlanCopy(g_interface.part, facts.width, facts.height, slot.hudWidth, slot.hudHeight);
		copied = slot.hud != nullptr && facts.samples == 1 && plan.exact &&
		         render::CopyPart(g_interface.texture, plan.x, plan.y, plan.width, plan.height, slot.hud);
		way = copied ? (g_interface.screen ? 2 : 1) : 3;
		if (way == 2 && !render::MakeOpaque(slot.hud, WriteFormatOf(slot.format))) {
			way = 4;
		}
	}
	if (way != s_way) {
		s_way = way;
		static const char* const kSaid[] = {
		    "the game's interface is not handed to the runtime (none is there to hand over)",
		    "the game's interface over the world goes into the runtime's HUD texture",
		    "what covers the game goes into the runtime's HUD texture as a screen, its alpha written as one - the runtime shows "
		    "it as its panel",
		    "the game's interface does not fit the runtime's HUD texture yet - not handed over until the texture is its size",
		    "what covers the game goes into the runtime's HUD texture as a screen with the frame's own alpha, which could not be "
		    "written over - its panel is seen through"};
		BLVR_LOG("Chasm: %s (the interface %ux%u, the HUD texture %ux%u)", kSaid[way], g_interface.part.width,
		         g_interface.part.height, slot.hudWidth, slot.hudHeight);
	}
	return copied;
}

bool CopyEyes(const LinkSlot& slot) {
	CopyPlan plans[2];
	for (int eye = 0; eye < 2; ++eye) {
		render::TextureFacts facts;
		render::FactsOf(g_eyes[eye].texture, facts);
		plans[eye] = PlanCopy({0, 0, facts.width, facts.height}, facts.width, facts.height, slot.eyeWidth, slot.eyeHeight);
		if (!plans[eye].exact) {
			static UInt32 s_said = 0;
			if (s_said != slot.generation) {
				s_said = slot.generation;
				BLVR_LOG("Chasm: the runtime's textures are %ux%u, the eyes' pictures %ux%u - nothing handed over until its "
				         "textures are the size asked for",
				         slot.eyeWidth, slot.eyeHeight, facts.width, facts.height);
			}
			return false;
		}
	}
	for (int eye = 0; eye < 2; ++eye) {
		if (!render::CopyPart(g_eyes[eye].texture, 0, 0, plans[eye].width, plans[eye].height, slot.eyes[eye])) {
			return false;
		}
	}
	return true;
}

}  // namespace

bool Start(HeadsetInfo& headset) {
	if (!LoadLink()) {
		return false;
	}
	if (g_api.open(kAdapterName, &LogLine) == 0) {
		BLVR_LOG("Chasm: no runtime runs (start rustvr-play.exe before the game) - the game runs flat");
		return false;
	}
	const DWORD started = GetTickCount();
	bool said = false;
	while (!(TakeFrame(100) && DescribeHeadset(g_frame, headset))) {
		if (GetTickCount() - started > kHeadsetWaitMs) {
			BLVR_LOG("Chasm: the runtime described no tracked headset within %lu s - the game runs flat", kHeadsetWaitMs / 1000);
			g_api.close();
			return false;
		}
		if (!said) {
			said = true;
			BLVR_LOG("Chasm: waiting for the runtime's headset to be tracked (up to %lu s; put it on, or wake it)",
			         kHeadsetWaitMs / 1000);
		}
		Sleep(50);
	}
	lstrcpynA(headset.model, (g_frame.flags & kFrameSimulated) != 0 ? "Chasms VR runtime (simulated headset)" : "Chasms VR runtime",
	          sizeof(headset.model));
	for (int eye = 0; eye < 2; ++eye) {
		const LinkFov& fov = g_frame.fov[eye];
		const Pose& pose = headset.eyeToHead[eye];
		BLVR_LOG("Chasm: %s eye field of view left=%.4f right=%.4f up=%.4f down=%.4f, in the head at (%.4f %.4f %.4f) m",
		         eye == 0 ? "left" : "right", fov.left, fov.right, fov.up, fov.down, pose.position.x, pose.position.y,
		         pose.position.z);
	}
	BLVR_LOG("Chasm: headset '%s', %ux%u an eye, %.1f Hz", headset.model, headset.eyeWidth, headset.eyeHeight, headset.displayHz);
	return true;
}

bool WaitHead(openvr::HmdMatrix34& head) {
	// A runtime that has stopped answering is not waited for: its last frame
	// comes back at once, and the game keeps its pace.
	const bool waits = !g_attached || !g_haveFrame || g_frame.connected != 0;
	if (!TakeFrame(waits ? kFrameWaitMs : 0) || !HeadTracked(g_frame)) {
		return false;
	}
	head = ToMatrix(FromLink(g_frame.hmd));
	return true;
}

bool HeadNow(openvr::HmdMatrix34& head) {
	// Not into g_frame: that is the tick's, which the pictures are rendered
	// with, and this may be asked from another thread than the tick's.
	LinkFrame frame;
	if (g_api.frame(0, &frame) == 0 || !HeadTracked(frame)) {
		return false;
	}
	head = ToMatrix(FromLink(frame.hmd));
	return true;
}

void NoteEye(int eye, void* texture, const EyeBounds& bounds, const openvr::HmdMatrix34* renderedWith) {
	if (eye < 0 || eye > 1 || texture == nullptr) {
		return;
	}
	EyeNote& note = g_eyes[eye];
	note.has = true;
	note.texture = texture;
	note.given.bounds = bounds;
	note.given.head = renderedWith != nullptr ? FromMatrix(*renderedWith) : FromLink(g_frame.hmd);
	g_noted = true;
}

bool Hands(LinkHands& hands, float& turnTotal) {
	if (g_api.hands == nullptr || !g_haveFrame || g_api.hands(&hands) == 0) {
		return false;
	}
	turnTotal = g_frame.tracking.turnTotal;
	return true;
}

void NoteTurnApplied(float total) { g_turnApplied = total; }

bool MenuPart(PixelRect& part) {
	if (g_interface.texture == nullptr || !g_interface.screen) {
		return false;
	}
	part = g_interface.part;
	return true;
}

bool Gun(UInt32 kind, LinkGun& gun) {
	if (g_api.gunState == nullptr || (g_gunAsked & kind) == 0 || g_api.gunState(kind, &gun) == 0) {
		return false;
	}
	gun.kind = kind;
	return true;
}

void GunAmmo(UInt32 kind, const AmmoCounts& counts) {
	if (g_api.gunAmmo != nullptr) {
		g_api.gunAmmo(kind, counts.magazine, counts.chambered ? 1 : 0, counts.reserve, counts.capacity);
	}
}

void NoteGunsCarried(UInt32 guns) { g_gunsCarried = guns; }

void NoteGameDrawsBody(bool draws) { g_drawsBody = draws; }

void NoteGameStance(bool crouched, float eyeAboveFeet) {
	g_crouched = crouched;
	g_eyeAboveFeet = eyeAboveFeet;
}

float HeightComp() { return g_haveFrame ? g_frame.tracking.heightComp : 0.0f; }

float DuckDepth() {
	LinkHands hands;
	return g_api.hands != nullptr && g_haveFrame && g_api.hands(&hands) != 0 ? hands.duck : 0.0f;
}

void HudPieces(UInt32 flags, const LinkHudPiece* pieces, UInt32 count) {
	if (g_api.hud != nullptr) {
		g_api.hud(flags, pieces, count);
	}
}

bool Body(LinkBody& out) { return g_api.body != nullptr && g_api.body(&out) != 0 && (out.flags & kBodyValid) != 0; }

void GunFire(UInt32 kind, const FireTold& fire) {
	if (g_api.gunFire != nullptr && fire.known) {
		g_api.gunFire(kind, fire.automatic ? 1 : 0, fire.roundsPerSecond);
	}
}

bool NoteInterface(void* texture, const EyeBounds& part, bool screen) {
	render::TextureFacts facts;
	if (!render::FactsOf(texture, facts)) {
		return false;
	}
	if (texture != g_interface.texture) {
		render::Hold(texture);
		render::LetGo(g_interface.texture);
	}
	g_interface = {texture, ToPixels(part, facts.width, facts.height), screen};
	return true;
}

void DropInterface(bool screen) {
	if (g_interface.texture != nullptr && g_interface.screen == screen) {
		render::LetGo(g_interface.texture);
		g_interface = {};
	}
}

void Finish(const FrameReport& report, const HeadsetInfo& headset) {
	// With a screen the eyes get a small black picture, or none: the screen is
	// the tick's picture, and the size and format to ask for are the
	// screen's - a copy of the same frame the eyes' pictures are copies of.
	const InterfaceGiven shown = Shown();
	const bool pictures = shown.screen || (g_noted && g_eyes[0].has && g_eyes[1].has);
	void* const picture = shown.screen ? g_interface.texture : g_eyes[0].texture;
	render::TextureFacts facts;
	if (pictures && render::FactsOf(picture, facts)) {
		AskFor(facts, shown);
	}
	if (g_asked.width == 0) {
		return;  // nothing asked for yet: no state, so that the runtime makes no textures of a size of its own
	}
	// The state every time, pictures or none: the runtime makes its textures
	// for a game whose state it reads, and holds the game for gone without it.
	FrameReport told = report;
	told.drawsBody = g_drawsBody;
	told.crouched = g_crouched;
	told.eyeAboveFeet = g_eyeAboveFeet;
	LinkState state = StateOf(told, g_recenterSeen, shown.screen);
	state.tracking.appliedTurn = g_turnApplied;
	// The gun comes and goes with the runtime's own body, in the same tick
	// as the state that asks for that body or sends it away.
	if (const UInt32 guns = GunWanted(state.flags, g_gunsCarried); guns != g_gunAsked) {
		g_gunAsked = guns;
		g_api.gun(guns);
		BLVR_LOG(guns == kGunNone ? "Chasm: the runtime's hands get no gun - its own body is not in the game"
		         : guns == kGunPistol ? "Chasm: the runtime's hands get a pistol, in the holster at the right hip"
		         : guns == kGunRifle  ? "Chasm: the runtime's hands get a long gun, over the right shoulder"
		                              : "Chasm: the runtime's hands get a pistol at the right hip and a long gun over the right shoulder");
	}
	g_api.state(&state);
	if (!pictures) {
		return;
	}
	g_noted = false;
	if (facts.samples != 1) {
		SayTaking(false, " - the eyes' pictures have more than one sample a pixel");
		return;
	}
	if (!Attach(picture)) {
		return;
	}
	// A slot begun stays held until it is published; begun again it is the
	// same one (or, after the runtime remade its textures, the new one).
	LinkSlot slot;
	if (g_api.begin(&slot) == 0) {
		SayTaking(false, " yet - it has not acknowledged the game, or its textures are not open");
		return;
	}
	if (!shown.screen && !CopyEyes(slot)) {
		SayTaking(false, " yet - its textures are not the eyes' pictures' size");
		return;
	}
	const bool interfaceIn = CopyInterface(slot);
	if (shown.screen && !interfaceIn) {
		// Nothing to show in this slot: the runtime keeps the picture it has.
		SayTaking(false, " yet - its HUD texture is not the screen's size");
		return;
	}
	const EyeGiven given[2] = {g_eyes[0].given, g_eyes[1].given};
	const LinkSubmit submit = SubmitOf(g_frame.frameIndex, given, headset, report, interfaceIn ? shown : InterfaceGiven{});
	const bool published = g_api.submit(&submit) != 0;
	SayTaking(published, published ? "" : " - the slot was refused");
}

bool TakeRecenter() {
	const bool asked = g_recenterAsked;
	g_recenterAsked = false;
	return asked;
}

}  // namespace blvr::vr::chasm
