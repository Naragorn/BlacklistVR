#include "game/GameImage.h"

#include <cstring>

#define WIN32_LEAN_AND_MEAN
#include <windows.h>

#include "core/BranchDecode.h"
#include "core/Log.h"
#include "platform/ImportHook.h"

namespace blvr::game {

bool ReadGameImage(GameImage& out) {
	const HMODULE module = GetModuleHandleA(nullptr);
	if (module == nullptr) {
		return false;
	}
	out.base = reinterpret_cast<UInt32>(module);

	char path[MAX_PATH] = "";
	GetModuleFileNameA(module, path, sizeof(path));
	strncpy_s(out.fileName, sizeof(out.fileName), mem::FileBaseName(path), _TRUNCATE);
	out.directX11 = platform::FindImportSlot("d3d11.dll", "D3D11CreateDeviceAndSwapChain") != nullptr;

	const auto* dos = reinterpret_cast<const IMAGE_DOS_HEADER*>(module);
	if (dos->e_magic != IMAGE_DOS_SIGNATURE) {
		return false;
	}
	const auto* nt = reinterpret_cast<const IMAGE_NT_HEADERS32*>(out.base + dos->e_lfanew);
	if (nt->Signature != IMAGE_NT_SIGNATURE) {
		return false;
	}
	out.end = out.base + nt->OptionalHeader.SizeOfImage;
	const IMAGE_SECTION_HEADER* section = IMAGE_FIRST_SECTION(nt);
	for (UInt32 i = 0; i < nt->FileHeader.NumberOfSections; ++i, ++section) {
		if (std::memcmp(section->Name, ".text", 6) == 0) {
			out.codeBase = out.base + section->VirtualAddress;
			out.codeSize = section->Misc.VirtualSize;
			return true;
		}
	}
	return false;
}

UInt32 ResolveSites(const GameImage& image, SiteTable& out) {
	UInt32 missing = 0;
	const auto* code = reinterpret_cast<const UInt8*>(image.codeBase);
	for (UInt32 i = 0; i < kSiteCount; ++i) {
		const SiteSpec& spec = kSites[i];
		const SiteResult result = ResolveSite(spec, code, image.codeSize, image.codeBase);
		out.address[i] = result.address;
		if (result.status == SiteStatus::Found) {
			BLVR_LOG("Site %-22s %08X", spec.name, result.address);
		} else {
			++missing;
			BLVR_LOG("Site %-22s not found: %s (%u match(es), %u expected)", spec.name,
			         SiteStatusText(result.status), result.found, spec.matches);
		}
	}
	return missing;
}

}  // namespace blvr::game
