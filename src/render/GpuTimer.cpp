#include "render/GpuTimer.h"

#include <d3d11.h>

#include "render/GpuSpan.h"

namespace blvr::render {
namespace {

constexpr UInt32 kSets = 8;

struct QuerySet {
	ID3D11Query* disjoint = nullptr;
	ID3D11Query* begin = nullptr;
	ID3D11Query* end = nullptr;
	bool pending = false;  // asked, the answer not yet taken
};

QuerySet g_sets[kSets];
ID3D11Device* g_device = nullptr;  // the device the queries belong to; not held
UInt32 g_next = 0;
bool g_open = false;

void ReleaseSets() {
	for (QuerySet& set : g_sets) {
		ID3D11Query** queries[3] = {&set.disjoint, &set.begin, &set.end};
		for (ID3D11Query** query : queries) {
			if (*query != nullptr) {
				(*query)->Release();
				*query = nullptr;
			}
		}
		set.pending = false;
	}
	g_open = false;
}

// The swap chain's device context, and its queries made for that device.
ID3D11DeviceContext* ContextOf(void* swapChainPointer) {
	auto* swapChain = static_cast<IDXGISwapChain*>(swapChainPointer);
	ID3D11Device* device = nullptr;
	if (swapChain == nullptr || FAILED(swapChain->GetDevice(__uuidof(ID3D11Device), reinterpret_cast<void**>(&device))) ||
	    device == nullptr) {
		return nullptr;
	}
	if (device != g_device) {
		ReleaseSets();
		g_device = device;
	}
	ID3D11DeviceContext* context = nullptr;
	device->GetImmediateContext(&context);
	device->Release();
	return context;
}

bool EnsureSet(ID3D11Device* device, QuerySet& set) {
	if (set.end != nullptr) {
		return true;
	}
	D3D11_QUERY_DESC stamp = {D3D11_QUERY_TIMESTAMP, 0};
	D3D11_QUERY_DESC disjoint = {D3D11_QUERY_TIMESTAMP_DISJOINT, 0};
	return SUCCEEDED(device->CreateQuery(&disjoint, &set.disjoint)) && SUCCEEDED(device->CreateQuery(&stamp, &set.begin)) &&
	       SUCCEEDED(device->CreateQuery(&stamp, &set.end));
}

}  // namespace

void GpuSpanBegin(void* swapChain) {
	ID3D11DeviceContext* context = ContextOf(swapChain);
	if (context == nullptr) {
		return;
	}
	QuerySet& set = g_sets[g_next];
	if (!g_open && !set.pending && EnsureSet(g_device, set)) {
		context->Begin(set.disjoint);
		context->End(set.begin);
		// Handed to the card now: a stamp left waiting in the command buffer
		// is taken when the buffer goes, which may be a whole tick later.
		context->Flush();
		g_open = true;
	}
	context->Release();
}

void GpuSpanEnd(void* swapChain) {
	ID3D11DeviceContext* context = ContextOf(swapChain);
	if (context == nullptr) {
		return;
	}
	if (g_open) {
		QuerySet& set = g_sets[g_next];
		context->End(set.end);
		context->End(set.disjoint);
		// As above. Without it the span ran to the next tick's first present
		// where this render's present is not shown on the monitor, and every
		// span was one tick long whatever was drawn (run win-mission-dreamair
		// of 09:53: 13.84 ms in a menu and in a mission alike, at 72 ticks a
		// second).
		context->Flush();
		set.pending = true;
		g_next = (g_next + 1) % kSets;
		g_open = false;
	}
	context->Release();
}

bool GpuSpanTake(void* swapChain, float& milliseconds) {
	ID3D11DeviceContext* context = ContextOf(swapChain);
	if (context == nullptr) {
		return false;
	}
	bool taken = false;
	for (UInt32 i = 0; i < kSets && !taken; ++i) {
		// The oldest first: the set after the one asked last.
		QuerySet& set = g_sets[(g_next + i) % kSets];
		if (!set.pending) {
			continue;
		}
		D3D11_QUERY_DATA_TIMESTAMP_DISJOINT disjoint = {};
		UINT64 begin = 0, end = 0;
		if (context->GetData(set.disjoint, &disjoint, sizeof(disjoint), D3D11_ASYNC_GETDATA_DONOTFLUSH) != S_OK ||
		    context->GetData(set.begin, &begin, sizeof(begin), D3D11_ASYNC_GETDATA_DONOTFLUSH) != S_OK ||
		    context->GetData(set.end, &end, sizeof(end), D3D11_ASYNC_GETDATA_DONOTFLUSH) != S_OK) {
			break;  // the oldest is not answered yet: none after it is
		}
		set.pending = false;
		taken = SpanMilliseconds(begin, end, disjoint.Frequency, disjoint.Disjoint != FALSE, milliseconds);
	}
	context->Release();
	return taken;
}

}  // namespace blvr::render
