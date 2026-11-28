// Checks the bitmap bytes of the eye dumps (render/Bmp.h).

#include <cstdio>

#include "render/Bmp.h"

namespace {

int g_failures = 0;

void Check(bool condition, const char* what) {
	if (condition) {
		std::printf("  ok    %s\n", what);
	} else {
		std::printf("  FAIL  %s\n", what);
		++g_failures;
	}
}

using namespace blvr::render;

UInt32 U32(const UInt8* at) { return at[0] | (at[1] << 8) | (at[2] << 16) | (static_cast<UInt32>(at[3]) << 24); }

void TestSizes() {
	std::printf("Sizes\n");
	Check(BmpRowSize(1) == 4 && BmpRowSize(2) == 8 && BmpRowSize(3) == 12 && BmpRowSize(4) == 12, "rows are padded to four bytes");
	Check(BmpFileSize(3, 2) == 54 + 24, "the file is the header and the rows");
}

void TestHeader() {
	std::printf("Header\n");
	UInt8 header[kBmpHeaderSize];
	for (UInt8& b : header) b = 0xEE;
	FillBmpHeader(header, 1920, 1080);
	Check(header[0] == 'B' && header[1] == 'M', "the signature");
	Check(U32(header + 2) == 54 + 5760 * 1080, "the file size");
	Check(U32(header + 6) == 0 && U32(header + 10) == 54 && U32(header + 14) == 40, "the offsets and the info header's size");
	Check(U32(header + 18) == 1920 && U32(header + 22) == 0xFFFFFBC8, "the width, and the height negative for top-down rows");
	Check(header[26] == 1 && header[27] == 0 && header[28] == 24 && header[29] == 0, "one plane, 24 bits");
	Check(U32(header + 30) == 0 && U32(header + 34) == 5760 * 1080, "no compression, the picture's size");
	Check(U32(header + 46) == 0 && U32(header + 50) == 0, "nothing left over from the buffer");
}

void TestRows() {
	std::printf("Rows\n");
	const UInt8 rgba[] = {10, 20, 30, 255, 40, 50, 60, 255, 70, 80, 90, 255};
	UInt8 row[12];
	for (UInt8& b : row) b = 0xEE;
	FillBmpRow(rgba, 3, false, row);
	Check(row[0] == 30 && row[1] == 20 && row[2] == 10 && row[3] == 60 && row[6] == 90 && row[8] == 70, "RGBA becomes blue, green, red");
	Check(row[9] == 0 && row[10] == 0 && row[11] == 0, "the padding is zeroed");
	FillBmpRow(rgba, 3, true, row);
	Check(row[0] == 10 && row[1] == 20 && row[2] == 30 && row[3] == 40, "BGRA is taken as it lies");
	UInt8 full[12];
	const UInt8 four[16] = {1, 2, 3, 0, 4, 5, 6, 0, 7, 8, 9, 0, 10, 11, 12, 0};
	FillBmpRow(four, 4, false, full);
	Check(full[9] == 12 && full[10] == 11 && full[11] == 10, "a row that needs no padding is filled to its end");

	const UInt8 clear[] = {10, 20, 30, 0, 40, 50, 60, 128, 70, 80, 90, 255};
	for (UInt8& b : row) b = 0xEE;
	FillBmpAlphaRow(clear, 3, row);
	Check(row[0] == 0 && row[1] == 0 && row[2] == 0, "the alpha as a grey picture: clear is black");
	Check(row[3] == 128 && row[4] == 128 && row[5] == 128 && row[6] == 255 && row[8] == 255, "half is grey, opaque is white");
	Check(row[9] == 0 && row[11] == 0, "its padding is zeroed too");
}

}  // namespace

int main() {
	TestSizes();
	TestHeader();
	TestRows();
	if (g_failures != 0) {
		std::printf("%d check(s) failed\n", g_failures);
		return 1;
	}
	std::printf("all checks passed\n");
	return 0;
}
