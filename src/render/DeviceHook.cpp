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
	const HRESULT real = g_presentOriginal(swapChain, syncInterval, flags);
	const HRESULT answer = static_cast<HRESULT>(PresentAnswer(real, handler != nullptr));
	if (answer != real) {
		static std::atomic<bool> s_noted{false};
		if (!s_noted.exchange(true)) {
			BLVR_LOG("D3D11: the game's window is occluded - not passed on while the headset shows the frames");
		}
	}
	return answer;
}

void HookPresent(IDXGISwapChain* swapChain) {
	if (g_presentOriginal != nullptr) {
		return;
	}
	const UInt32 vtable = *reinterpret_cast<UInt32*>(swapChain);
	mem::ReplaceVtableSlot("Present", vtable, kPresentSlot, reinterpret_cast<void*>(&PresentHook),
	                       reinterpret_cast<void**>(&g_presentOriginal));
}

HRESULT WINAPI CreateDeviceAndSwapChainHook(IDXGIAdapter* adapter, D3D_DRIVER_TYPE driverType,
                                            HMODULE software, UINT flags,
                                            const D3D_FEATURE_LEVEL* levels, UINT levelCount,
                                            UINT sdkVersion, const DXGI_SWAP_CHAIN_DESC* desc,
                                            IDXGISwapChain** swapChain, ID3D11Device** device,
                                            D3D_FEATURE_LEVEL* level, ID3D11DeviceContext** context) {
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
	if (SUCCEEDED(result) && swapChain != nullptr && *swapChain != nullptr) {
		HookPresent(*swapChain);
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

void SetPresentObserver(PresentObserver observer) { g_observer.store(observer, std::memory_order_relaxed); }

UInt32 PresentedFrames() { return g_presented.load(std::memory_order_relaxed); }

}  // namespace blvr::render
