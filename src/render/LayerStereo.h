#pragma once

#include <cmath>
#include <initializer_list>

#include "core/Types.h"

namespace blvr::render {

// Marks at the depth of what they mark.
//
// The interface's layer is one flat picture some metres away (vr/HudLayer.h).
// A mark drawn on it for a person twenty metres off lies at the layer's depth,
// not the person's: with the eyes on the person the mark is seen twice. The
// game places a mark once a tick, for both eyes.
//
// So the layer is given a picture for each eye (side by side in one texture,
// which the runtime shows half to an eye): the interface's picture as it was
// drawn, with the place round every mark moved sideways by what separates
// that eye's line to the marked point from the head's middle's - a few dozen
// pixels at most. The eyes then meet on the mark at the point's own depth.
//
// The move is a copy of a rectangle, no drawing: what else lies in a mark's
// rectangle moves with it, by that little. Every mark has its own move.
// Where two rectangles lie over each other the nearer mark's is put last and
// has the place: a mark on a person three metres off must not take the depth
// of an objective eighty metres behind them. (Moving what touches as one, by
// the mean, did that - MEASURED: nine marks a tick in a mission, the
// reticle's four among them, all in one rectangle and at one depth; run
// win-mark-depth of 22:40.)
//
// Pure; tests/LayerStereoTest.cpp.

// A mark the interface was told a place for: where on the stage (fractions
// across and down), and how far from there each eye sees the marked point's
// line meet the stage (the same fractions; eye 0 the left).
struct LayerMark {
	float u = 0.0f, v = 0.0f;
	float du[2] = {0.0f, 0.0f};
	float dv[2] = {0.0f, 0.0f};
};

constexpr UInt32 kLayerMarks = 32;

// A mark's rectangle round the place it was told, as fractions of the stage's
// width and height: the mark's picture and the writing to its right
// (MEASURED on an objective's mark: its picture begins 11 thousandths right
// of the place told and its writing ends 88 right of it; the same run).
constexpr float kMarkLeft = 0.05f;
constexpr float kMarkRight = 0.11f;
constexpr float kMarkUp = 0.07f;
constexpr float kMarkDown = 0.07f;

// A rectangle of the layer's picture (pixels) and where it goes for each eye.
struct LayerMove {
	SInt32 x = 0, y = 0, width = 0, height = 0;
	SInt32 dx[2] = {0, 0};
	SInt32 dy[2] = {0, 0};
};

inline SInt32 Rounded(float value) { return static_cast<SInt32>(std::lround(value)); }

// The moves for a tick's marks in a picture of `width` x `height` pixels, of
// which the stage takes `across` of the width and `down` of the height, in
// its middle (vr/HudLayer.h, StageShare). In the order they are to be made:
// the farthest mark first, the nearest last. Returns how many; a mark that
// moves nothing has none, nor have marks past `capacity`.
inline UInt32 PlanMoves(const LayerMark* marks, UInt32 count, UInt32 width, UInt32 height, float across, float down,
                        LayerMove* out, UInt32 capacity) {
	const float w = static_cast<float>(width), h = static_cast<float>(height);
	UInt32 planned = 0;
	for (UInt32 i = 0; i < count && planned < capacity && width != 0 && height != 0; ++i) {
		const LayerMark& mark = marks[i];
		LayerMove move;
		const float cx = (0.5f + (mark.u - 0.5f) * across) * w, cy = (0.5f + (mark.v - 0.5f) * down) * h;
		const SInt32 left = Rounded(cx - kMarkLeft * across * w), top = Rounded(cy - kMarkUp * down * h);
		const SInt32 right = Rounded(cx + kMarkRight * across * w), bottom = Rounded(cy + kMarkDown * down * h);
		move.x = left > 0 ? left : 0;
		move.y = top > 0 ? top : 0;
		move.width = (right < static_cast<SInt32>(width) ? right : static_cast<SInt32>(width)) - move.x;
		move.height = (bottom < static_cast<SInt32>(height) ? bottom : static_cast<SInt32>(height)) - move.y;
		for (int eye = 0; eye < 2; ++eye) {
			move.dx[eye] = Rounded(mark.du[eye] * across * w);
			move.dy[eye] = Rounded(mark.dv[eye] * down * h);
		}
		if (move.width <= 0 || move.height <= 0 ||
		    (move.dx[0] == 0 && move.dx[1] == 0 && move.dy[0] == 0 && move.dy[1] == 0)) {
			continue;  // its place is off the picture, or it lies at the layer's own depth
		}
		// The farther a point, the further right the right eye sees its mark:
		// kept in that order, the farthest first.
		UInt32 at = planned++;
		for (; at > 0 && out[at - 1].dx[1] < move.dx[1]; --at) {
			out[at] = out[at - 1];
		}
		out[at] = move;
	}
	return planned;
}

// One eye's move inside the picture: the part of the rectangle (from sx, sy,
// w x h) that lands inside it, and where (tx, ty). False when none does.
inline bool MoveFor(const LayerMove& move, int eye, UInt32 width, UInt32 height, SInt32& sx, SInt32& sy, SInt32& w,
                    SInt32& h, SInt32& tx, SInt32& ty) {
	sx = move.x, sy = move.y, w = move.width, h = move.height;
	tx = move.x + move.dx[eye], ty = move.y + move.dy[eye];
	if (tx < 0) {
		sx -= tx, w += tx, tx = 0;
	}
	if (ty < 0) {
		sy -= ty, h += ty, ty = 0;
	}
	if (tx + w > static_cast<SInt32>(width)) {
		w = static_cast<SInt32>(width) - tx;
	}
	if (ty + h > static_cast<SInt32>(height)) {
		h = static_cast<SInt32>(height) - ty;
	}
	return w > 0 && h > 0;
}

}  // namespace blvr::render
