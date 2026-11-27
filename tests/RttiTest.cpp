// Checks the class-name lookup through MSVC's type information (game/Rtti.h)
// on a made-up image.

#include <cstdio>
#include <cstring>

#include "game/Rtti.h"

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

using blvr::game::ClassNameOf;

// The "image": words 0-3 the locator, 8-9 the vtable's locator slot and its
// first entry, 16-17 the descriptor's header, then the name.
UInt32 g_image[32];
UInt32 At(UInt32 word) { return reinterpret_cast<UInt32>(&g_image[word]); }

void Build() {
	std::memset(g_image, 0, sizeof(g_image));
	g_image[0] = 0;            // signature
	g_image[3] = At(16);       // -> the type descriptor
	g_image[8] = At(0);        // the slot before the vtable -> the locator
	g_image[9] = 0x00401000;   // the vtable's first entry
	std::memcpy(&g_image[18], ".?AVUThing@@", 13);
}

void TestName() {
	std::printf("Class name\n");
	Build();
	const UInt32 base = At(0);
	const UInt32 end = At(32);
	UInt32 object[2] = {At(9), 0};
	const char* name = ClassNameOf(object, base, end);
	Check(name != nullptr && std::strcmp(name, ".?AVUThing@@") == 0, "an object's class name");

	Check(ClassNameOf(nullptr, base, end) == nullptr, "no object");

	UInt32 number[2] = {0x12345678, 0};
	Check(ClassNameOf(number, base, end) == nullptr, "a vtable pointer outside the image");
	UInt32 zero[2] = {0, 0};
	Check(ClassNameOf(zero, base, end) == nullptr, "a null vtable pointer");
	UInt32 first[2] = {base, 0};
	Check(ClassNameOf(first, base, end) == nullptr, "a vtable at the image's very start has no slot before it");

	Build();
	g_image[8] = 0x7FFFFFF0;
	Check(ClassNameOf(object, base, end) == nullptr, "a locator outside the image");
	Build();
	g_image[8] = At(30);
	Check(ClassNameOf(object, base, end) == nullptr, "a locator that would run past the image's end");
	Build();
	g_image[0] = 1;
	Check(ClassNameOf(object, base, end) == nullptr, "a locator with another signature");
	Build();
	g_image[3] = 0x10;
	Check(ClassNameOf(object, base, end) == nullptr, "a type descriptor outside the image");
	Build();
	std::memcpy(&g_image[18], "Thing", 6);
	Check(ClassNameOf(object, base, end) == nullptr, "a name that is not a decorated type name");
}

}  // namespace

int main() {
	TestName();
	if (g_failures != 0) {
		std::printf("%d check(s) failed\n", g_failures);
		return 1;
	}
	std::printf("all checks passed\n");
	return 0;
}
