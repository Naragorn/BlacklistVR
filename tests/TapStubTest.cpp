// Checks the bytes of a tap stub (core/TapStub.h). Runs natively: pure byte
// arithmetic. The expected bytes were written out by hand from the Intel
// encodings; each rel32 is target - (address of the next instruction).

#include <cstdio>

#include "core/TapStub.h"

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

void CheckBytes(const UInt8* actual, const UInt8* expected, UInt32 size, const char* what) {
	for (UInt32 i = 0; i < size; ++i) {
		if (actual[i] != expected[i]) {
			std::printf("  FAIL  %s: byte %u is %02X, expected %02X\n", what, i, actual[i], expected[i]);
			++g_failures;
			return;
		}
	}
	std::printf("  ok    %s\n", what);
}

using namespace blvr::mem;

// The entry of the game's view render (0x016DBA90):
//   push ebp; mov ebp, esp; sub esp, 8        55 8B EC 83 EC 08
constexpr UInt32 kSite = 0x016DBA90;
const UInt8 kSiteBytes[6] = {0x55, 0x8B, 0xEC, 0x83, 0xEC, 0x08};
constexpr UInt32 kStub = 0x20000000;
constexpr UInt32 kCallback = 0x30000000;

void TestStub() {
	std::printf("Tap stub\n");
	UInt8 buffer[kTapStubMaxSize] = {};
	const UInt32 size = BuildTapStub(buffer, sizeof(buffer), kStub, kSite, kSiteBytes, 6, kCallback);

	// The call sits at stub + 18 and ends at stub + 23:
	//   rel = 0x30000000 - 0x20000017 = 0x0FFFFFE9
	// The jump back sits at stub + 40 and ends at stub + 45:
	//   rel = (0x016DBA90 + 6) - 0x2000002D = 0xE16DBA69
	const UInt8 expected[] = {
		0x9C,                                // pushfd
		0x60,                                // pushad
		0x8B, 0xEC,                          // mov ebp, esp
		0x83, 0xE4, 0xF0,                    // and esp, -16
		0x81, 0xEC, 0x00, 0x02, 0x00, 0x00,  // sub esp, 512
		0x0F, 0xAE, 0x04, 0x24,              // fxsave [esp]
		0x55,                                // push ebp
		0xE8, 0xE9, 0xFF, 0xFF, 0x0F,        // call callback
		0x83, 0xC4, 0x04,                    // add esp, 4
		0x0F, 0xAE, 0x0C, 0x24,              // fxrstor [esp]
		0x8B, 0xE5,                          // mov esp, ebp
		0x61,                                // popad
		0x9D,                                // popfd
		0x55, 0x8B, 0xEC, 0x83, 0xEC, 0x08,  // the displaced instructions
		0xE9, 0x69, 0xBA, 0x6D, 0xE1,        // jmp site + 6
	};
	Check(size == sizeof(expected), "the stub's size");
	CheckBytes(buffer, expected, sizeof(expected), "the stub's bytes");
}

void TestBeforeAnotherJump() {
	std::printf("Tap stub in front of another plugin's jump\n");
	UInt8 buffer[kTapStubMaxSize] = {};
	// Another plugin's code at 0x0EB61F0A. The jump to it sits at stub + 34
	// and ends at stub + 39:
	//   rel = 0x0EB61F0A - 0x20000027 = 0xEEB61EE3
	const UInt32 size = BuildTapStubBefore(buffer, sizeof(buffer), kStub, kCallback, 0x0EB61F0A);
	const UInt8 expected[] = {
		0x9C,                                // pushfd
		0x60,                                // pushad
		0x8B, 0xEC,                          // mov ebp, esp
		0x83, 0xE4, 0xF0,                    // and esp, -16
		0x81, 0xEC, 0x00, 0x02, 0x00, 0x00,  // sub esp, 512
		0x0F, 0xAE, 0x04, 0x24,              // fxsave [esp]
		0x55,                                // push ebp
		0xE8, 0xE9, 0xFF, 0xFF, 0x0F,        // call callback
		0x83, 0xC4, 0x04,                    // add esp, 4
		0x0F, 0xAE, 0x0C, 0x24,              // fxrstor [esp]
		0x8B, 0xE5,                          // mov esp, ebp
		0x61,                                // popad
		0x9D,                                // popfd
		0xE9, 0xE3, 0x1E, 0xB6, 0xEE,        // jmp where the other plugin's jump led
	};
	Check(size == sizeof(expected), "its size: no displaced instructions, they are the other plugin's to run");
	CheckBytes(buffer, expected, sizeof(expected), "its bytes");
	Check(BuildTapStubBefore(buffer, 38, kStub, kCallback, 0x0EB61F0A) == 0, "a buffer one byte short is refused");
	Check(BuildTapStubBefore(buffer, 39, kStub, kCallback, 0x0EB61F0A) == 39, "one that just fits is taken");
}

void TestRefusals() {
	std::printf("Refusals\n");
	UInt8 buffer[kTapStubMaxSize] = {};
	Check(BuildTapStub(buffer, sizeof(buffer), kStub, kSite, kSiteBytes, 4, kCallback) == 0,
	      "a site shorter than a jump is refused");
	Check(BuildTapStub(buffer, 44, kStub, kSite, kSiteBytes, 6, kCallback) == 0, "a buffer one byte short is refused");
	Check(BuildTapStub(buffer, 45, kStub, kSite, kSiteBytes, 6, kCallback) == 45, "a buffer that just fits is taken");
}

void TestContext() {
	std::printf("Context\n");
	// A stack as the stub leaves it: the context, then the site's stack.
	UInt32 memory[12] = {1, 2, 3, 4, 5, 6, 7, 8, 0x246, 0x00401234, 0xAAAA, 0xBBBB};
	auto* context = reinterpret_cast<TapContext*>(memory);
	Check(context->edi == 1 && context->ecx == 7 && context->eax == 8 && context->eflags == 0x246,
	      "the registers in pushad's order, the flags after them");
	Check(context->SiteStack() == reinterpret_cast<UInt32>(&memory[9]), "the site's stack lies behind the context");
	Check(context->Stack(0) == 0x00401234 && context->Stack(1) == 0xAAAA && context->Stack(2) == 0xBBBB,
	      "the return address and the stack arguments");
	context->Stack(1) = 0xCCCC;
	Check(memory[10] == 0xCCCC, "a stack value can be written");
}

}  // namespace

int main() {
	TestStub();
	TestBeforeAnotherJump();
	TestRefusals();
	TestContext();
	if (g_failures != 0) {
		std::printf("%d check(s) failed\n", g_failures);
		return 1;
	}
	std::printf("all checks passed\n");
	return 0;
}
