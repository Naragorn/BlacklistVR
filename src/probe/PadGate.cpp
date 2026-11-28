#include "probe/PadGate.h"

#define WIN32_LEAN_AND_MEAN
#include <windows.h>

#define DIRECTINPUT_VERSION 0x0800
#include <dinput.h>

#include "core/Log.h"
#include "game/TickTap.h"

namespace blvr::probe {
namespace {

// The game's bookkeeping of pads, as offsets from its table "is this pad an
// XInput pad" (the operand of the gate's instruction, game/Sites.h PadGate):
// the DirectInput device of each pad, and the pad the game plays with.
constexpr UInt32 kGateOperand = 3;
constexpr SInt32 kDevicesBeforeTable = 0x18;
constexpr SInt32 kChosenPadBeforeTable = 0x40;

// A DirectInput device that is nothing: the game keeps one for every pad it
// knows and calls it here and there (Acquire, Unacquire, Release - read in
// the input code's disassembly), XInput pad or not. Every call succeeds and
// does nothing; state asked of it is all zeros.
class NoDevice final : public IDirectInputDevice8A {
public:
	HRESULT STDMETHODCALLTYPE QueryInterface(REFIID, void** out) override {
		if (out != nullptr) {
			*out = this;
		}
		return S_OK;
	}
	ULONG STDMETHODCALLTYPE AddRef() override { return 2; }
	ULONG STDMETHODCALLTYPE Release() override { return 1; }
	HRESULT STDMETHODCALLTYPE GetCapabilities(LPDIDEVCAPS) override { return E_NOTIMPL; }
	HRESULT STDMETHODCALLTYPE EnumObjects(LPDIENUMDEVICEOBJECTSCALLBACKA, LPVOID, DWORD) override { return DI_OK; }
	HRESULT STDMETHODCALLTYPE GetProperty(REFGUID, LPDIPROPHEADER) override { return E_NOTIMPL; }
	HRESULT STDMETHODCALLTYPE SetProperty(REFGUID, LPCDIPROPHEADER) override { return DI_OK; }
	HRESULT STDMETHODCALLTYPE Acquire() override { return DI_OK; }
	HRESULT STDMETHODCALLTYPE Unacquire() override { return DI_OK; }
	HRESULT STDMETHODCALLTYPE GetDeviceState(DWORD size, LPVOID data) override {
		if (data != nullptr) {
			ZeroMemory(data, size);
		}
		return DI_OK;
	}
	HRESULT STDMETHODCALLTYPE GetDeviceData(DWORD, LPDIDEVICEOBJECTDATA, LPDWORD count, DWORD) override {
		if (count != nullptr) {
			*count = 0;
		}
		return DI_OK;
	}
	HRESULT STDMETHODCALLTYPE SetDataFormat(LPCDIDATAFORMAT) override { return DI_OK; }
	HRESULT STDMETHODCALLTYPE SetEventNotification(HANDLE) override { return DI_OK; }
	HRESULT STDMETHODCALLTYPE SetCooperativeLevel(HWND, DWORD) override { return DI_OK; }
	HRESULT STDMETHODCALLTYPE GetObjectInfo(LPDIDEVICEOBJECTINSTANCEA, DWORD, DWORD) override { return E_NOTIMPL; }
	HRESULT STDMETHODCALLTYPE GetDeviceInfo(LPDIDEVICEINSTANCEA) override { return E_NOTIMPL; }
	HRESULT STDMETHODCALLTYPE RunControlPanel(HWND, DWORD) override { return DI_OK; }
	HRESULT STDMETHODCALLTYPE Initialize(HINSTANCE, DWORD, REFGUID) override { return DI_OK; }
	HRESULT STDMETHODCALLTYPE CreateEffect(REFGUID, LPCDIEFFECT, LPDIRECTINPUTEFFECT*, LPUNKNOWN) override { return E_NOTIMPL; }
	HRESULT STDMETHODCALLTYPE EnumEffects(LPDIENUMEFFECTSCALLBACKA, LPVOID, DWORD) override { return DI_OK; }
	HRESULT STDMETHODCALLTYPE GetEffectInfo(LPDIEFFECTINFOA, REFGUID) override { return E_NOTIMPL; }
	HRESULT STDMETHODCALLTYPE GetForceFeedbackState(LPDWORD) override { return E_NOTIMPL; }
	HRESULT STDMETHODCALLTYPE SendForceFeedbackCommand(DWORD) override { return DI_OK; }
	HRESULT STDMETHODCALLTYPE EnumCreatedEffectObjects(LPDIENUMCREATEDEFFECTOBJECTSCALLBACK, LPVOID, DWORD) override {
		return DI_OK;
	}
	HRESULT STDMETHODCALLTYPE Escape(LPDIEFFESCAPE) override { return E_NOTIMPL; }
	HRESULT STDMETHODCALLTYPE Poll() override { return DI_OK; }
	HRESULT STDMETHODCALLTYPE SendDeviceData(DWORD, LPCDIDEVICEOBJECTDATA, LPDWORD, DWORD) override { return E_NOTIMPL; }
	HRESULT STDMETHODCALLTYPE EnumEffectsInFile(LPCSTR, LPDIENUMEFFECTSINFILECALLBACK, LPVOID, DWORD) override { return DI_OK; }
	HRESULT STDMETHODCALLTYPE WriteEffectToFile(LPCSTR, DWORD, LPDIFILEEFFECT, DWORD) override { return E_NOTIMPL; }
	HRESULT STDMETHODCALLTYPE BuildActionMap(LPDIACTIONFORMATA, LPCSTR, DWORD) override { return E_NOTIMPL; }
	HRESULT STDMETHODCALLTYPE SetActionMap(LPDIACTIONFORMATA, LPCSTR, DWORD) override { return E_NOTIMPL; }
	HRESULT STDMETHODCALLTYPE GetImageInfo(LPDIDEVICEIMAGEINFOHEADERA) override { return E_NOTIMPL; }
};

NoDevice g_device;
SInt32* g_table = nullptr;

// At the start of a tick: pad 0 is there, it is an XInput pad, and the game
// plays with it. The game takes these back when it looks for devices again
// (a level change), so they are said every tick.
void OnTick(void*) {
	if (g_table == nullptr) {
		return;
	}
	void** devices = reinterpret_cast<void**>(reinterpret_cast<UInt8*>(g_table) - kDevicesBeforeTable);
	SInt32& chosen = *reinterpret_cast<SInt32*>(reinterpret_cast<UInt8*>(g_table) - kChosenPadBeforeTable);
	static bool s_said = false;
	static UInt32 s_takenBack = 0;
	if (!s_said) {
		s_said = true;
		BLVR_LOG("PadGate: the game's pad 0 - device %p, XInput pad %d, the pad played with %d; set for the stand-in",
		         devices[0], g_table[0], chosen);
	} else if ((devices[0] == nullptr || g_table[0] != 1 || chosen == -1) && s_takenBack < 16) {
		// A device of the game's own (a real pad is connected) is left as it
		// is and is no change.
		++s_takenBack;
		BLVR_LOG("PadGate: the game took its pad 0 back since the last tick - device %p, XInput pad %d, the pad played "
		         "with %d; set again",
		         devices[0], g_table[0], chosen);
	}
	if (devices[0] == nullptr) {
		devices[0] = &g_device;
	}
	g_table[0] = 1;
	if (chosen == -1) {
		chosen = 0;
	}
}

}  // namespace

void InstallPadGate(const game::SiteTable& sites) {
	const UInt32 site = sites.Get(game::Site::PadGate);
	g_table = *reinterpret_cast<SInt32**>(site + kGateOperand);
	if (game::OnTickStart(sites, &OnTick)) {
		BLVR_LOG("PadGate: on - the game's table of XInput pads is at %p", static_cast<void*>(g_table));
	}
}

}  // namespace blvr::probe
