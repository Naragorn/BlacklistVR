#pragma once

#include "core/Types.h"

namespace blvr::vr {

// The figure's bones: one found by its name, the bones under it. Pure; the
// caller is vr/FigureBonesGame.cpp.
//
// The figure's animation model has a skeleton whose bones each carry a name
// and the index of their parent (READ, 2026-12-04: the skeleton's
// serializer 0x01CEEF60 and the bone's factory 0x01CF0BD0;
// game/EngineLayout.h, kSkeletonBones). A bone's scale in the world does not
// reach its children (READ: 0x01CDFC00 composes a child's scale from the
// model's and its own, never its parent's), so whatever is done to a bone
// in the world is done to each bone under it too.

// The most bones a model has (READ: the bitset of its bones, 0x01CE04A0, is
// seven words).
constexpr UInt32 kMostBones = 224;

namespace detail {

inline char Lower(char c) { return c >= 'A' && c <= 'Z' ? static_cast<char>(c - 'A' + 'a') : c; }

inline bool SameName(const char* a, const char* b) {
	for (; *a != '\0' && *b != '\0'; ++a, ++b) {
		if (Lower(*a) != Lower(*b)) {
			return false;
		}
	}
	return *a == *b;
}

}  // namespace detail

// The index of the bone named `wanted`, whatever the case; -1 for none.
// `names[i]` may be null: a name that could not be read.
inline int BoneNamed(const char* const* names, UInt32 count, const char* wanted) {
	if (names == nullptr || wanted == nullptr || *wanted == '\0') {
		return -1;
	}
	for (UInt32 i = 0; i < count; ++i) {
		if (names[i] != nullptr && detail::SameName(names[i], wanted)) {
			return static_cast<int>(i);
		}
	}
	return -1;
}

// Marks in `under` (count entries) the bone `root` and every bone whose
// chain of parents reaches it; returns how many. A chain is followed at
// most `count` steps: a loop of parents, or a parent past the end, is under
// nothing. The game orders a skeleton parents first (DERIVED: 0x01CDFC00
// works the bones out from 0 up, each from its parent's); this does not
// count on it.
inline UInt32 SubtreeOf(const SInt16* parents, UInt32 count, int root, bool* under) {
	if (under == nullptr) {
		return 0;
	}
	for (UInt32 i = 0; i < count; ++i) {
		under[i] = false;
	}
	if (parents == nullptr || root < 0 || static_cast<UInt32>(root) >= count) {
		return 0;
	}
	UInt32 marked = 0;
	for (UInt32 i = 0; i < count; ++i) {
		int bone = static_cast<int>(i);
		for (UInt32 steps = 0; steps <= count && bone >= 0 && static_cast<UInt32>(bone) < count; ++steps) {
			if (bone == root) {
				under[i] = true;
				++marked;
				break;
			}
			bone = parents[bone];
		}
	}
	return marked;
}

// Whether a probe acts at `seconds`: from `from` on, and before `until`
// where that is given (over 0).
inline bool ProbeActs(float seconds, float from, float until) { return seconds >= from && (until <= 0.0f || seconds < until); }

}  // namespace blvr::vr
