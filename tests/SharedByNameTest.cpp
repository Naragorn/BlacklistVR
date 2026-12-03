// Checks the pure part of opening a shared texture by name where the device
// itself cannot (render/SharedByName.h): when the kernel is asked, and the
// object's path it is asked for.

#include <cstdio>
#include <cwchar>

#include "render/SharedByName.h"

namespace {

using namespace blvr;
using namespace blvr::render;

int g_failures = 0;

void Check(bool condition, const char* what) {
	if (condition) {
		std::printf("  ok    %s\n", what);
	} else {
		std::printf("  FAIL  %s\n", what);
		++g_failures;
	}
}

void TestWhen() {
	std::printf("When the kernel is asked\n");
	Check(AsksKernel(static_cast<long>(0x80004001u)), "the device says 'not implemented'");
	Check(!AsksKernel(0), "the device opened it: no");
	Check(!AsksKernel(static_cast<long>(0x80070057u)), "'the parameter is incorrect' is the device's answer: no");
	Check(!AsksKernel(static_cast<long>(0x80070002u)), "'not found' is an answer too: no");
}

void TestPath() {
	std::printf("The object's path\n");
	wchar_t path[96];
	Check(ObjectPath(1, L"Local\\RustVR_blvr_slot1_g1_eyeL_0", path, 96) &&
	          std::wcscmp(path, L"\\Sessions\\1\\BaseNamedObjects\\Local\\RustVR_blvr_slot1_g1_eyeL_0") == 0,
	      "the session's named objects, then the name as it was given");
	Check(ObjectPath(4294967295u, L"x", path, 96) && std::wcscmp(path, L"\\Sessions\\4294967295\\BaseNamedObjects\\x") == 0,
	      "the largest session number");
	Check(ObjectPath(0, L"x", path, 96) && std::wcscmp(path, L"\\Sessions\\0\\BaseNamedObjects\\x") == 0, "session 0");
	Check(!ObjectPath(1, static_cast<const wchar_t*>(nullptr), path, 96) && !ObjectPath(1, L"", path, 96), "no name: none");
	Check(!ObjectPath(1, L"x", static_cast<wchar_t*>(nullptr), 96) && !ObjectPath(1, L"x", path, 0), "nowhere to write it: none");
	// "\Sessions\1\BaseNamedObjects\" is 29 characters; with "abc" and the end 33.
	wchar_t tight[33];
	Check(ObjectPath(1, L"abc", tight, 33) && std::wcslen(tight) == 32, "a path that just fits");
	wchar_t small[32] = L"untouched";
	Check(!ObjectPath(1, L"abc", small, 32) && small[0] == 0, "one character too long: none, and nothing half written");
}

}  // namespace

int main() {
	TestWhen();
	TestPath();
	if (g_failures != 0) {
		std::printf("%d check(s) failed\n", g_failures);
		return 1;
	}
	std::printf("all checks passed\n");
	return 0;
}
