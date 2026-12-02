// Checks when a tick takes changed settings (vr/SettingsTurn.h).

#include <cstdio>

#include "vr/SettingsTurn.h"

namespace {

using namespace blvr::vr;

int g_failures = 0;

void Check(bool condition, const char* what) {
	if (condition) {
		std::printf("  ok    %s\n", what);
	} else {
		std::printf("  FAIL  %s\n", what);
		++g_failures;
	}
}

}  // namespace

int main() {
	std::printf("When changed settings are taken\n");
	SettingsTurn none;
	Check(none.AtRenders() && none.AtRenders(), "no tick start ever: every render takes them");
	SettingsTurn turn;
	Check(turn.AtStart(), "a tick's start takes them");
	Check(!turn.AtRenders(), "its renders do not: the tick goes by what its start had");
	Check(turn.AtStart() && !turn.AtRenders(), "and so the next tick");
	Check(turn.AtRenders(), "renders with no start since the last: they take them");
	Check(turn.AtStart() && turn.AtStart() && !turn.AtRenders(), "two starts before a render: taken at each, not at the render");
	std::printf("%s\n", g_failures == 0 ? "all checks passed" : "CHECKS FAILED");
	return g_failures == 0 ? 0 : 1;
}
