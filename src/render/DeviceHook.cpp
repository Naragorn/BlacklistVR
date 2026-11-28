#include "render/DeviceHook.h"

#include <atomic>
#include <intrin.h>

#define WIN32_LEAN_AND_MEAN
#include <windows.h>

#include <d3d11.h>
#include <dxgi.h>

#include "core/Hook.h"
#include "core/Log.h"
#include "core/StackWalk.h"
#include "platform/GameStart.h"
#include "platform/ImportHook.h"
#include "render/PresentPolicy.h"

namespace blvr::render {
namespace {

using CreateDeviceAndSwapChainFn = HRESULT(WINAPI*)(IDXGIAdapter*, D3D_DRIVER_TYPE, HMODULE, UINT,
                                                     const D3D_FEATURE_LEVEL*, UINT, UINT,
                                                     const DXGI_SWAP_CHAIN_DESC*, IDXGISwapChain**,
                                                     ID3D11Device**, D3D_FEATURE_LEVEL*,
                                                     ID3D11DeviceContext**);
using PresentFn = HRESULT(STDMETHODCALLTYPE*)(IDXGISwapChain*, UINT, UINT);

// IDXGISwapChain's vtable: IUnknown 0-2, IDXGIObject 3-6, IDXGIDeviceSubObject 7, then Present.
constexpr UInt32 kPresentSlot = 8;

CreateDeviceAndSwapChainFn g_createOriginal = nullptr;
PresentFn g_presentOriginal = nullptr;
std::atomic<UInt32> g_presented{0};
std::atomic<PresentObserver> g_observer{nullptr};
std::atomic<PresentHandler> g_handler{nullptr};
// How long the last present that was passed on took, in microseconds; 0 once
// it was asked for.
std::atomic<UInt32> g_presentMicroseconds{0};

HRESULT STDMETHODCALLTYPE PresentHook(IDXGISwapChain* swapChain, UINT syncInterval, UINT flags) {
	const bool test = (flags & DXGI_PRESENT_TEST) != 0;
	if (!test) {
		g_presented.fetch_add(1, std::memory_order_relaxed);
	}
	if (const PresentObserver observer = g_observer.load(std::memory_order_relaxed)) {
		observer(_ReturnAddress(), BLVR_CALLER_FRAME(), test);
	}
	// A handler is there exactly while a headset shows the frames.
	const PresentHandler handler = g_handler.load(std::memory_order_relaxed);
	if (!test && handler != nullptr) {
		const PresentDecision decision = handler(swapChain);
		if (decision.skip) {
			return S_OK;
		}
		if (decision.overrideInterval) {
			syncInterval = decision.interval;
		}
	}
	LARGE_INTEGER before, after, frequency;
	QueryPerformanceCounter(&before);
	const HRESULT real = g_presentOriginal(swapChain, syncInterval, flags);
	if (!test && handler != nullptr && QueryPerformanceCounter(&after) && QueryPerformanceFrequency(&frequency)) {
		const UInt64 microseconds = static_cast<UInt64>(after.QuadPart - before.QuadPart) * 1000000u /
		                            static_cast<UInt64>(frequency.QuadPart);
		g_presentMicroseconds.store(microseconds < 1 ? 1u : static_cast<UInt32>(microseconds), std::memory_order_relaxed);
	}
	const HRESULT answer = static_cast<HRESULT>(PresentAnswer(real, handler != nullptr));
	if (answer != real) {
		static std::atomic<bool> s_noted{false};
		if (!s_noted.exchange(true)) {
			BLVR_LOG("D3D11: the game's window is occluded - not passed on while the headset shows the frames");
		}
	}
	return answer;
}

// The swap chain whose Present is still to be hooked.
IDXGISwapChain* g_newSwapChain = nullptr;

// Present is hooked at the game's next own step after the swap chain was
// made (platform/GameStart.h), not inside the call that makes it: another
// plugin that wraps that call - the Fusion Fix, for its frame limiter - then
// finds the swap chain's own Present, and BlacklistVR's stands in front of
// it. MEASURED the other way round: the Fusion Fix put its limiter into
// BlacklistVR's own function, every present of a tick was held to its 60 a
// second - the ones that show nothing too - and a tick took four of them:
// 15 ticks a second (run win-fusionfix-hub of 19:34).
void HookPresent() {
	if (g_presentOriginal != nullptr || g_newSwapChain == nullptr) {
		return;
	}
	const UInt32 vtable = *reinterpret_cast<UInt32*>(g_newSwapChain);
	mem::ReplaceVtableSlot("Present", vtable, kPresentSlot, reinterpret_cast<void*>(&PresentHook),
	                       reinterpret_cast<void**>(&g_presentOriginal));
}

HRESULT WINAPI CreateDeviceAndSwapChainHook(IDXGIAdapter* adapter, D3D_DRIVER_TYPE driverType,
                                            HMODULE software, UINT flags,
                                            const D3D_FEATURE_LEVEL* levels, UINT levelCount,
                                            UINT sdkVersion, const DXGI_SWAP_CHAIN_DESC* desc,
                                            IDXGISwapChain** swapChain, ID3D11Device** device,
                                            D3D_FEATURE_LEVEL* level, ID3D11DeviceContext** context) {
	// The plugin's hooks are in long before a device is made; were they not,
	// here is the last point for them.
	platform::EnsureGameStarted();
	const HRESULT result = g_createOriginal(adapter, driverType, software, flags, levels, levelCount,
	                                        sdkVersion, desc, swapChain, device, level, context);
	BLVR_LOG("D3D11: CreateDeviceAndSwapChain flags=%08X -> %08X device=%p swapChain=%p level=%X", flags,
	         static_cast<UInt32>(result), device != nullptr ? static_cast<void*>(*device) : nullptr,
	         swapChain != nullptr ? static_cast<void*>(*swapChain) : nullptr,
	         level != nullptr ? static_cast<UInt32>(*level) : 0);
	if (desc != nullptr) {
		BLVR_LOG("D3D11: swap chain asked %ux%u format=%u refresh=%u/%u samples=%u buffers=%u windowed=%d "
		         "effect=%u usage=%X",
		         desc->BufferDesc.Width, desc->BufferDesc.Height, static_cast<UInt32>(desc->BufferDesc.Format),
		         desc->BufferDesc.RefreshRate.Numerator, desc->BufferDesc.RefreshRate.Denominator,
		         desc->SampleDesc.Count, desc->BufferCount, desc->Windowed,
		         static_cast<UInt32>(desc->SwapEffect), static_cast<UInt32>(desc->BufferUsage));
	}
	if (SUCCEEDED(result) && swapChain != nullptr && *swapChain != nullptr && g_presentOriginal == nullptr) {
		g_newSwapChain = *swapChain;
		platform::AtNextGameStep(&HookPresent);
	}
	return result;
}

}  // namespace

void InstallDeviceHook() {
	platform::ReplaceImport("D3D11", "d3d11.dll", "D3D11CreateDeviceAndSwapChain",
	                        reinterpret_cast<void*>(&CreateDeviceAndSwapChainHook),
	                        reinterpret_cast<void**>(&g_createOriginal));
}

void SetPresentHandler(PresentHandler handler) { g_handler.store(handler, std::memory_order_relaxed); }

bool TakePresentTime(float& milliseconds) {
	const UInt32 microseconds = g_presentMicroseconds.exchange(0, std::memory_order_relaxed);
	milliseconds = static_cast<float>(microseconds) / 1000.0f;
	return microseconds != 0;
}

void SetPresentObserver(PresentObserver observer) { g_observer.store(observer, std::memory_order_relaxed); }

UInt32 PresentedFrames() { return g_presented.load(std::memory_order_relaxed); }

}  // namespace blvr::render
