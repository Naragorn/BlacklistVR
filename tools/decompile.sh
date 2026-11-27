#!/usr/bin/env bash
# Decompiles functions of the DirectX 11 executable with Ghidra, without the
# full analysis: tools/decompile.sh 0x5bbab0 0x668d10 ...
# Output: artifacts/decompile/0x<address>.c (one file a function).
#
# The first call imports the executable into a project of its own (no
# analysis, under a minute); later calls reuse it. Entry addresses only - find
# the function an inner address belongs to with tools/pescan.py fn.
set -euo pipefail
root="$(cd "$(dirname "$0")/.." && pwd)"
ghidra="${GHIDRA_HOME:-$HOME/tools/ghidra_12.1.4_PUBLIC}"
export JAVA_HOME="${JAVA_HOME:-$HOME/tools/jdk-21}"
export PATH="$JAVA_HOME/bin:$PATH"
export GHIDRA_HEADLESS_MAXMEM="${GHIDRA_HEADLESS_MAXMEM:-4G}"
projects="${BLVR_GHIDRA_PROJECTS:-$HOME/tools/ghidra-projects}"
project=BlacklistDX11Quick
exe="$HOME/.local/share/Steam/steamapps/common/Tom Clancy's Splinter Cell Blacklist/src/SYSTEM/Blacklist_DX11_game.exe"
if [ -n "${BLVR_EXE:-}" ]; then exe="$BLVR_EXE"; fi
out="$root/artifacts/decompile"
mkdir -p "$out"
if [ ! -e "$projects/$project.gpr" ]; then
	"$ghidra/support/analyzeHeadless" "$projects" "$project" -import "$exe" -noanalysis >"$out/import.log" 2>&1
fi
"$ghidra/support/analyzeHeadless" "$projects" "$project" -process "$(basename "$exe")" -noanalysis \
	-scriptPath "$root/tools/ghidra" -postScript DecompileAt.java "$out" "$@" >"$out/last-run.log" 2>&1
grep -E "wrote |ERROR|Exception" "$out/last-run.log" | sed 's/^.*> //' || true
