#pragma once

#include "core/Types.h"

namespace blvr::game {

// The class name of a game object, read from the MSVC run-time type
// information the executables carry: the slot before an object's vtable
// points to a locator, the locator to a type descriptor, and that holds the
// decorated name (".?AVACharacterControl@@").
//
// For the log: which class the player's controller really is, which camera
// is in use. Every pointer on the way is checked against the executable's
// image [imageBase, imageEnd) before it is followed, so an object that is
// not one - a freed one, a number - gives nullptr and no fault. The object's
// own first four bytes are the caller's to vouch for.
inline const char* ClassNameOf(const void* object, UInt32 imageBase, UInt32 imageEnd) {
	const auto inside = [imageBase, imageEnd](UInt32 address, UInt32 size) {
		return address >= imageBase && address <= imageEnd && size <= imageEnd - address;
	};
	if (object == nullptr) {
		return nullptr;
	}
	const UInt32 vtable = *static_cast<const UInt32*>(object);
	if (vtable < 4 || !inside(vtable - 4, 4)) {
		return nullptr;
	}
	const UInt32 locator = *reinterpret_cast<const UInt32*>(vtable - 4);
	// The locator: signature, offset, constructor offset, type descriptor.
	if (!inside(locator, 16) || *reinterpret_cast<const UInt32*>(locator) != 0) {
		return nullptr;
	}
	const UInt32 descriptor = *reinterpret_cast<const UInt32*>(locator + 12);
	// The descriptor: the type_info vtable, a spare pointer, the name.
	if (!inside(descriptor, 12)) {
		return nullptr;
	}
	const char* name = reinterpret_cast<const char*>(descriptor + 8);
	if (name[0] != '.' || name[1] != '?') {
		return nullptr;
	}
	return name;
}

}  // namespace blvr::game
