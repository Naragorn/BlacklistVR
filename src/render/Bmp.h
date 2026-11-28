#pragma once

#include "core/Types.h"

namespace blvr::render {

// A 24-bit Windows bitmap, the simplest picture file there is: the evidence
// dumps of the eye textures are written as these, and the harness turns them
// into PNGs. Pure byte work; tests/BmpTest.cpp.

constexpr UInt32 kBmpHeaderSize = 54;

// A row's size in the file: three bytes a pixel, padded to four bytes.
inline UInt32 BmpRowSize(UInt32 width) { return (width * 3 + 3) & ~3u; }

inline UInt32 BmpFileSize(UInt32 width, UInt32 height) { return kBmpHeaderSize + BmpRowSize(width) * height; }

inline void PutU32(UInt8* out, UInt32 value) {
	out[0] = static_cast<UInt8>(value);
	out[1] = static_cast<UInt8>(value >> 8);
	out[2] = static_cast<UInt8>(value >> 16);
	out[3] = static_cast<UInt8>(value >> 24);
}

// The file header and the info header. The height is written negative: the
// rows then go top to bottom, as they lie in a texture.
inline void FillBmpHeader(UInt8* out, UInt32 width, UInt32 height) {
	for (UInt32 i = 0; i < kBmpHeaderSize; ++i) {
		out[i] = 0;
	}
	out[0] = 'B';
	out[1] = 'M';
	PutU32(out + 2, BmpFileSize(width, height));
	PutU32(out + 10, kBmpHeaderSize);
	PutU32(out + 14, 40);
	PutU32(out + 18, width);
	PutU32(out + 22, 0u - height);
	out[26] = 1;   // planes
	out[28] = 24;  // bits a pixel
	PutU32(out + 34, BmpRowSize(width) * height);
}

// One row of a texture (four bytes a pixel) as a bitmap row: blue, green,
// red, the padding zeroed. bgraSource: the texture is B8G8R8A8 rather than
// R8G8B8A8. `out` holds BmpRowSize(width) bytes.
inline void FillBmpRow(const UInt8* source, UInt32 width, bool bgraSource, UInt8* out) {
	for (UInt32 x = 0; x < width; ++x) {
		const UInt8* pixel = source + x * 4;
		out[x * 3 + 0] = bgraSource ? pixel[0] : pixel[2];
		out[x * 3 + 1] = pixel[1];
		out[x * 3 + 2] = bgraSource ? pixel[2] : pixel[0];
	}
	for (UInt32 i = width * 3; i < BmpRowSize(width); ++i) {
		out[i] = 0;
	}
}

// The same row's alpha as a grey picture: white where the texture is opaque.
inline void FillBmpAlphaRow(const UInt8* source, UInt32 width, UInt8* out) {
	for (UInt32 x = 0; x < width; ++x) {
		out[x * 3 + 0] = out[x * 3 + 1] = out[x * 3 + 2] = source[x * 4 + 3];
	}
	for (UInt32 i = width * 3; i < BmpRowSize(width); ++i) {
		out[i] = 0;
	}
}

}  // namespace blvr::render
