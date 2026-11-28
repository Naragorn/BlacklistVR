// Checks the moves that put the interface's marks at their points' depth (render/LayerStereo.h).

#include <cstdio>

#include "render/LayerStereo.h"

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

LayerMark Mark(float u, float v, float shift) {
	LayerMark mark;
	mark.u = u, mark.v = v;
	mark.du[0] = -shift, mark.du[1] = shift;
	return mark;
}

void TestPlan() {
	std::printf("The moves for a tick's marks\n");
	// A picture of 2000x1000 that is the stage: a mark's rectangle is 320x140,
	// 100 pixels of it left of the place told.
	LayerMove moves[kLayerMarks];
	LayerMark marks[4] = {Mark(0.5f, 0.5f, 0.01f)};
	UInt32 count = PlanMoves(marks, 1, 2000, 1000, 1.0f, 1.0f, moves, kLayerMarks);
	Check(count == 1 && moves[0].x == 900 && moves[0].y == 430 && moves[0].width == 320 && moves[0].height == 140,
	      "one mark in the middle: the rectangle round it, more of it to the right - where a mark's writing is");
	Check(moves[0].dx[0] == -20 && moves[0].dx[1] == 20 && moves[0].dy[0] == 0 && moves[0].dy[1] == 0,
	      "moved a hundredth of the width for each eye, the left eye's to the left");

	marks[0] = Mark(0.5f, 0.5f, 0.0f);
	Check(PlanMoves(marks, 1, 2000, 1000, 1.0f, 1.0f, moves, kLayerMarks) == 0, "a mark at the layer's own depth moves nothing: no move");

	// A person 3 m off and an objective far behind them, next to each other.
	marks[0] = Mark(0.50f, 0.5f, 0.004f);
	marks[1] = Mark(0.53f, 0.5f, 0.011f);
	count = PlanMoves(marks, 2, 2000, 1000, 1.0f, 1.0f, moves, kLayerMarks);
	Check(count == 2, "two marks whose rectangles lie over each other: each keeps its own move");
	Check(moves[0].dx[1] == 22 && moves[0].x == 960 && moves[1].dx[1] == 8 && moves[1].x == 900,
	      "the farther one is moved first, the nearer last - where they overlap the nearer has the place");
	marks[0] = Mark(0.53f, 0.5f, 0.011f);
	marks[1] = Mark(0.50f, 0.5f, 0.004f);
	count = PlanMoves(marks, 2, 2000, 1000, 1.0f, 1.0f, moves, kLayerMarks);
	Check(count == 2 && moves[0].dx[1] == 22 && moves[1].dx[1] == 8, "whatever order they were told in");
	marks[0] = Mark(0.2f, 0.3f, 0.01f);
	marks[1] = Mark(0.8f, 0.7f, -0.005f);
	marks[2] = Mark(0.5f, 0.5f, 0.002f);
	count = PlanMoves(marks, 3, 2000, 1000, 1.0f, 1.0f, moves, kLayerMarks);
	Check(count == 3 && moves[0].dx[1] == 20 && moves[1].dx[1] == 4 && moves[2].dx[1] == -10 && moves[2].dx[0] == 10,
	      "one before the layer comes last of all: it is the nearest, its eyes' lines cross");

	marks[0] = Mark(0.02f, 0.03f, 0.01f);
	count = PlanMoves(marks, 1, 2000, 1000, 1.0f, 1.0f, moves, kLayerMarks);
	Check(count == 1 && moves[0].x == 0 && moves[0].y == 0 && moves[0].width == 260 && moves[0].height == 100,
	      "a mark at the picture's corner: the part of its rectangle that is in the picture");
	marks[0] = Mark(1.5f, 0.5f, 0.01f);
	Check(PlanMoves(marks, 1, 2000, 1000, 1.0f, 1.0f, moves, kLayerMarks) == 0, "a mark off the picture: none");
	Check(PlanMoves(marks, 1, 0, 0, 1.0f, 1.0f, moves, kLayerMarks) == 0, "no picture: none");

	// The stage as the middle 0.5 of a picture's height (another plugin lays the interface out over a taller frame).
	marks[0] = Mark(0.5f, 1.0f, 0.01f);
	count = PlanMoves(marks, 1, 2000, 2000, 1.0f, 0.5f, moves, kLayerMarks);
	Check(count == 1 && moves[0].y == 1430 && moves[0].height == 140 && moves[0].dx[1] == 20,
	      "the stage as the middle half of a taller picture: its lower edge is three quarters down, a mark as high as on the stage");

	marks[0] = Mark(0.2f, 0.2f, 0.01f);
	marks[1] = Mark(0.8f, 0.2f, 0.01f);
	marks[2] = Mark(0.5f, 0.8f, 0.01f);
	Check(PlanMoves(marks, 3, 2000, 1000, 1.0f, 1.0f, moves, 2) == 2, "more marks than there is room for: those that fit");
}

void TestMove() {
	std::printf("One eye's move inside the picture\n");
	LayerMove move;
	move.x = 800, move.y = 380, move.width = 400, move.height = 240;
	move.dx[0] = -20, move.dx[1] = 20, move.dy[0] = 0, move.dy[1] = 5;
	SInt32 sx, sy, w, h, tx, ty;
	Check(MoveFor(move, 0, 2000, 1000, sx, sy, w, h, tx, ty) && sx == 800 && sy == 380 && w == 400 && h == 240 && tx == 780 && ty == 380,
	      "inside the picture: the whole rectangle, to its new place");
	Check(MoveFor(move, 1, 2000, 1000, sx, sy, w, h, tx, ty) && tx == 820 && ty == 385, "the other eye's the other way");
	move.x = 0, move.dx[0] = -20;
	Check(MoveFor(move, 0, 2000, 1000, sx, sy, w, h, tx, ty) && sx == 20 && w == 380 && tx == 0,
	      "over the left edge: the part that stays in, from the edge");
	move.x = 1600, move.dx[1] = 20;
	Check(MoveFor(move, 1, 2000, 1000, sx, sy, w, h, tx, ty) && sx == 1600 && w == 380 && tx == 1620, "over the right edge: cut there");
	move.y = 0, move.dy[1] = -30;
	Check(MoveFor(move, 1, 2000, 1000, sx, sy, w, h, tx, ty) && sy == 30 && h == 210 && ty == 0, "over the top: the same");
	move.y = 990, move.dy[1] = 20;
	Check(!MoveFor(move, 1, 2000, 1000, sx, sy, w, h, tx, ty), "moved out of the picture altogether: nothing");
}

}  // namespace

int main() {
	TestPlan();
	TestMove();
	if (g_failures != 0) {
		std::printf("%d check(s) failed\n", g_failures);
		return 1;
	}
	std::printf("all checks passed\n");
	return 0;
}
