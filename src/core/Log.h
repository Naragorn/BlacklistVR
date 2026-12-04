#pragma once

namespace blvr::log {

// Creates the log file next to the game's executable (src/SYSTEM), where the
// plugin's own file lies one folder down in scripts/. The previous run's log
// is kept once as <name>.prev: the game is usually restarted before anyone
// asks what the last run said. If the file cannot be made, the lines still go
// to the debugger.
void Open(const char* fileName);
void Close();

// One line, printf style, with the time since Open in front. Longer lines
// are cut at about a kilobyte, so the logger needs no heap. Thread-safe.
void Write(const char* format, ...);

// The seconds since Open, the clock in front of each line.
double Seconds();

}  // namespace blvr::log

#define BLVR_LOG(...) ::blvr::log::Write(__VA_ARGS__)
