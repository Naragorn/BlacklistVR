# Puts the built plugin into the player's own game on Windows: BlacklistVR.asi,
# Valve's openvr_api.dll and, where there is none yet, the default
# BlacklistVR.ini, into <game>\src\SYSTEM\scripts. The Linux counterpart is
# tools/deploy.sh. Where it is built, blvr_chasm.dll goes along (the link to the
# Chasms VR Framework's runtime, only loaded with [VR] Runtime=Chasm).
#
#   tools\win\deploy.ps1                      the game in a Steam library
#   tools\win\deploy.ps1 -Game "D:\Games\Tom Clancy's Splinter Cell Blacklist"
#   tools\win\deploy.ps1 -Remove              takes the plugin's files out again
#
# The harness never needs this: it runs from its own mirror. This is for
# playing. Nothing is copied while the game runs or when the build is missing,
# and a settings file that is there is left as it is.
param(
	[string]$Game = '',
	[string]$Build = '',
	[switch]$Remove
)
$ErrorActionPreference = 'Stop'
$root = Split-Path (Split-Path $PSScriptRoot -Parent) -Parent
if (-not $Build) { $Build = Join-Path $root 'build-msvc' }

function Find-Game {
	$steam = (Get-ItemProperty 'HKCU:\Software\Valve\Steam' -ErrorAction SilentlyContinue).SteamPath
	if (-not $steam) { return $null }
	$libraries = @($steam)
	$index = Join-Path $steam 'steamapps\libraryfolders.vdf'
	if (Test-Path $index) {
		foreach ($line in Get-Content $index) {
			if ($line -match '"path"\s+"([^"]+)"') { $libraries += $Matches[1].Replace('\\', '\') }
		}
	}
	foreach ($library in $libraries) {
		$candidate = Join-Path $library "steamapps\common\Tom Clancy's Splinter Cell Blacklist"
		if (Test-Path (Join-Path $candidate 'src\SYSTEM')) { return $candidate }
	}
	return $null
}

if (-not $Game) { $Game = Find-Game }
if (-not $Game -or -not (Test-Path (Join-Path $Game 'src\SYSTEM'))) {
	throw "the game was not found - give its folder with -Game"
}
$scripts = Join-Path $Game 'src\SYSTEM\scripts'
if (-not (Test-Path $scripts)) {
	throw "no scripts folder in $Game - the Ultimate ASI Loader (it comes with the Fusion Fix) is not installed there"
}
if (Get-Process Blacklist_DX11_game, Blacklist_game -ErrorAction SilentlyContinue) {
	throw 'the game is running - nothing changed'
}

$files = 'BlacklistVR.asi', 'openvr_api.dll', 'openvr_api-LICENSE.txt', 'blvr_chasm.dll'
if ($Remove) {
	foreach ($name in $files) {
		$path = Join-Path $scripts $name
		if (Test-Path $path) { Remove-Item $path -Confirm:$false; "removed $path" }
	}
	"left in place: $(Join-Path $scripts 'BlacklistVR.ini') (your settings) - delete it yourself if you want"
	return
}

$plugin = Join-Path $Build 'BlacklistVR.asi'
if (-not (Test-Path $plugin)) { throw "no build at $Build - build the plugin first (AGENTS.md, Build and test)" }
Copy-Item $plugin (Join-Path $scripts 'BlacklistVR.asi') -Force
Copy-Item (Join-Path $root 'third_party\openvr\win32\openvr_api.dll') (Join-Path $scripts 'openvr_api.dll') -Force
Copy-Item (Join-Path $root 'third_party\openvr\LICENSE') (Join-Path $scripts 'openvr_api-LICENSE.txt') -Force
$chasm = Join-Path $root 'chasm\target\i686-pc-windows-msvc\release\blvr_chasm.dll'
if (Test-Path $chasm) { Copy-Item $chasm (Join-Path $scripts 'blvr_chasm.dll') -Force }
$ini = Join-Path $scripts 'BlacklistVR.ini'
if (-not (Test-Path $ini)) { Copy-Item (Join-Path $root 'assets\BlacklistVR.ini') $ini }
$hash = (Get-FileHash (Join-Path $scripts 'BlacklistVR.asi') -Algorithm SHA256).Hash.Substring(0, 16)
"deployed to $scripts ($hash)"
