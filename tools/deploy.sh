#!/usr/bin/env bash
# Puts the built plugin into the player's own game: BlacklistVR.asi, Valve's
# openvr_api.dll and, where there is none yet, the default BlacklistVR.ini,
# into src/SYSTEM/scripts of the Linux installation and of the Windows one on
# its partition (--linux-only: the Linux one alone).
#
# The harness never needs this: it runs from its own mirror. This is for
# playing. Nothing is copied while the game runs or when the build is missing.
set -euo pipefail
root="$(cd "$(dirname "$0")/.." && pwd)"
build="$root/build-linux-clangcl"
games=("$HOME/.local/share/Steam/steamapps/common/Tom Clancy's Splinter Cell Blacklist")
if [ "${1:-}" != "--linux-only" ]; then
	games+=("${BLVR_WINDOWS_GAME_DIR:-/run/media/$USER/Games/SteamLibrary/steamapps/common/Tom Clancy's Splinter Cell Blacklist}")
fi
[ -f "$build/BlacklistVR.asi" ] || { echo "no build at $build - cmake --build build-linux-clangcl first"; exit 1; }
if pgrep -f "Blacklist_DX11_game.exe|Blacklist_game.exe" >/dev/null; then
	echo "the game is running - nothing copied"; exit 1
fi
for game in "${games[@]}"; do
	scripts="$game/src/SYSTEM/scripts"
	if [ ! -d "$scripts" ]; then
		echo "skipped: no scripts folder in $game (the ASI loader and the Fusion Fix are not installed there)"
		continue
	fi
	cp "$build/BlacklistVR.asi" "$scripts/BlacklistVR.asi"
	cp "$root/third_party/openvr/win32/openvr_api.dll" "$scripts/openvr_api.dll"
	cp "$root/third_party/openvr/LICENSE" "$scripts/openvr_api-LICENSE.txt"
	[ -f "$scripts/BlacklistVR.ini" ] || cp "$root/assets/BlacklistVR.ini" "$scripts/BlacklistVR.ini"
	echo "deployed to $scripts ($(sha256sum "$scripts/BlacklistVR.asi" | cut -c1-16))"
done
