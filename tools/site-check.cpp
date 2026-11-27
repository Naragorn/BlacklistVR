// Resolves every site of src/game/Sites.h in an executable file on disk and
// prints the table: the check that the patterns find what they should in both
// of the game's executables, without starting the game.
//
//   site-check <Blacklist_DX11_game.exe> [<Blacklist_game.exe> ...]
//
// Built with the unit tests (tests/CMakeLists.txt); exit code 1 when a site
// is not found in one of the files.

#include <cstdio>
#include <cstring>
#include <vector>

#include "game/Sites.h"

namespace {

UInt32 U32(const std::vector<UInt8>& data, size_t at) {
	return data[at] | (data[at + 1] << 8) | (data[at + 2] << 16) | (static_cast<UInt32>(data[at + 3]) << 24);
}
UInt32 U16(const std::vector<UInt8>& data, size_t at) { return data[at] | (data[at + 1] << 8); }

// The .text section of a PE32 file: where it lies in the file and where it
// is loaded.
bool CodeSection(const std::vector<UInt8>& data, size_t& offset, UInt32& size, UInt32& address) {
	if (data.size() < 0x200 || data[0] != 'M' || data[1] != 'Z') {
		return false;
	}
	const size_t pe = U32(data, 0x3C);
	if (pe + 0x100 > data.size() || std::memcmp(&data[pe], "PE\0\0", 4) != 0 || U16(data, pe + 24) != 0x10B) {
		return false;
	}
	const UInt32 imageBase = U32(data, pe + 24 + 28);
	const size_t table = pe + 24 + U16(data, pe + 20);
	for (UInt32 i = 0; i < U16(data, pe + 6); ++i) {
		const size_t entry = table + i * 40;
		if (entry + 40 > data.size()) {
			return false;
		}
		if (std::memcmp(&data[entry], ".text\0\0\0", 8) == 0) {
			address = imageBase + U32(data, entry + 12);
			size = U32(data, entry + 16);
			offset = U32(data, entry + 20);
			return offset + size <= data.size();
		}
	}
	return false;
}

int CheckFile(const char* path) {
	std::FILE* file = std::fopen(path, "rb");
	if (file == nullptr) {
		std::printf("%s: cannot be opened\n", path);
		return 1;
	}
	std::vector<UInt8> data;
	UInt8 chunk[65536];
	for (size_t read; (read = std::fread(chunk, 1, sizeof(chunk), file)) != 0;) {
		data.insert(data.end(), chunk, chunk + read);
	}
	std::fclose(file);

	size_t offset = 0;
	UInt32 size = 0, address = 0;
	if (!CodeSection(data, offset, size, address)) {
		std::printf("%s: no .text section of a 32-bit executable\n", path);
		return 1;
	}
	std::printf("%s\n", path);
	int missing = 0;
	for (UInt32 i = 0; i < blvr::game::kSiteCount; ++i) {
		const blvr::game::SiteSpec& spec = blvr::game::kSites[i];
		const blvr::game::SiteResult result = blvr::game::ResolveSite(spec, &data[offset], size, address);
		if (result.status == blvr::game::SiteStatus::Found) {
			std::printf("  %-22s %08X\n", spec.name, result.address);
		} else {
			++missing;
			std::printf("  %-22s NOT FOUND: %s (%u match(es), %u expected)\n", spec.name,
			            blvr::game::SiteStatusText(result.status), result.found, spec.matches);
		}
	}
	return missing != 0 ? 1 : 0;
}

}  // namespace

int main(int argc, char** argv) {
	if (argc < 2) {
		std::printf("usage: site-check <executable> ...\n");
		return 2;
	}
	int failed = 0;
	for (int i = 1; i < argc; ++i) {
		failed |= CheckFile(argv[i]);
	}
	return failed;
}
