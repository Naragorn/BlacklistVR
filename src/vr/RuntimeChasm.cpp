#include "vr/RuntimeChasm.h"

#define WIN32_LEAN_AND_MEAN
#include <windows.h>

#include "core/Log.h"
#include "platform/Paths.h"
#include "render/TextureCopy.h"
#include "vr/ChasmSpace.h"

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
EyeNote g_eyes[2];
bool g_noted = false;  // an eye was handed over since the last Finish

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
	                   Resolve(g_api.close, "blvr_chasm_close");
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
render::TextureFacts g_asked;

void AskFor(const render::TextureFacts& facts) {
	if (g_asked.width == facts.width && g_asked.height == facts.height && g_asked.format == facts.format) {
		return;
	}
	g_asked = facts;
	g_api.request(facts.format, 0, facts.width, facts.height, 0, 0);
	BLVR_LOG("Chasm: the runtime is asked for eye textures of %ux%u, format %u - the eyes' pictures' own", facts.width,
	         facts.height, facts.format);
}

// The adapter on the game's device, once there is a texture to know the
// device by.
bool Attach(void* texture) {
	if (g_attached || g_attachRefused) {
		return g_attached;
	}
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

void Finish(const FrameReport& report, const HeadsetInfo& headset) {
	const bool pictures = g_noted && g_eyes[0].has && g_eyes[1].has;
	render::TextureFacts facts;
	if (pictures && render::FactsOf(g_eyes[0].texture, facts)) {
		AskFor(facts);
	}
	if (g_asked.width == 0) {
		return;  // nothing asked for yet: no state, so that the runtime makes no textures of a size of its own
	}
	// The state every time, pictures or none: the runtime makes its textures
	// for a game whose state it reads, and holds the game for gone without it.
	const LinkState state = StateOf(report, g_recenterSeen);
	g_api.state(&state);
	if (!pictures) {
		return;
	}
	g_noted = false;
	if (facts.samples != 1) {
		SayTaking(false, " - the eyes' pictures have more than one sample a pixel");
		return;
	}
	if (!Attach(g_eyes[0].texture)) {
		return;
	}
	// A slot begun stays held until it is published; begun again it is the
	// same one (or, after the runtime remade its textures, the new one).
	LinkSlot slot;
	if (g_api.begin(&slot) == 0) {
		SayTaking(false, " yet - it has not acknowledged the game, or its textures are not open");
		return;
	}
	if (!CopyEyes(slot)) {
		SayTaking(false, " yet - its textures are not the eyes' pictures' size");
		return;
	}
	const EyeGiven given[2] = {g_eyes[0].given, g_eyes[1].given};
	const LinkSubmit submit = SubmitOf(g_frame.frameIndex, given, headset, report);
	const bool published = g_api.submit(&submit) != 0;
	SayTaking(published, published ? "" : " - the slot was refused");
}

bool TakeRecenter() {
	const bool asked = g_recenterAsked;
	g_recenterAsked = false;
	return asked;
}

}  // namespace blvr::vr::chasm
