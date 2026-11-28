#include "core/TapStub.h"

#include "core/CodeWriter.h"

namespace blvr::mem {

namespace {

// Everything saved, the callback called, everything restored.
void CallWithContext(CodeWriter& code, UInt32 callbackAddress) {
	code.PushFlags();           // 9C
	code.PushAllRegisters();    // 60
	// ebp is saved by now and free: it keeps the context's address across the
	// stack alignment fxsave asks for.
	static const UInt8 kSaveState[] = {
		0x8B, 0xEC,                          // mov ebp, esp
		0x83, 0xE4, 0xF0,                    // and esp, -16
		0x81, 0xEC, 0x00, 0x02, 0x00, 0x00,  // sub esp, 512
		0x0F, 0xAE, 0x04, 0x24,              // fxsave [esp]
		0x55,                                // push ebp        (the callback's argument)
	};
	code.Bytes(kSaveState, sizeof(kSaveState));
	code.CallRelative(callbackAddress);
	static const UInt8 kRestoreState[] = {
		0x83, 0xC4, 0x04,                    // add esp, 4
		0x0F, 0xAE, 0x0C, 0x24,              // fxrstor [esp]
		0x8B, 0xE5,                          // mov esp, ebp
	};
	code.Bytes(kRestoreState, sizeof(kRestoreState));
	code.PopAllRegisters();     // 61
	code.PopFlags();            // 9D
}

}  // namespace

UInt32 BuildTapStubBefore(UInt8* buffer, UInt32 capacity, UInt32 stubAddress, UInt32 callbackAddress,
                          UInt32 foreignTarget) {
	CodeWriter code(buffer, capacity, stubAddress);
	CallWithContext(code, callbackAddress);
	code.JumpRelative(foreignTarget);
	return code.Overflowed() ? 0 : code.Size();
}

UInt32 BuildTapStub(UInt8* buffer, UInt32 capacity, UInt32 stubAddress, UInt32 siteAddress,
                    const UInt8* siteBytes, UInt32 siteLength, UInt32 callbackAddress) {
	if (siteLength < 5) {
		return 0;
	}
	CodeWriter code(buffer, capacity, stubAddress);
	CallWithContext(code, callbackAddress);
	code.Bytes(siteBytes, siteLength);
	code.JumpRelative(siteAddress + siteLength);

	if (code.Overflowed()) {
		return 0;
	}
	return code.Size();
}

}  // namespace blvr::mem
