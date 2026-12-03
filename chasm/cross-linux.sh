#!/usr/bin/env bash
# Runs cargo on Linux for a Windows target, for the link (chasm/, 32-bit) and for the
# framework's own programs (a clone of it, 64-bit):
#
#   chasm/cross-linux.sh i686   build --release --target i686-pc-windows-msvc       (in chasm/)
#   chasm/cross-linux.sh x86_64 build --release --target x86_64-pc-windows-msvc -p rustvr-runtime -p rustvr-xrsim
#
# One-time setup (MEASURED 2026-12-03; nothing of it touches the system's own Rust):
#
#   mkdir -p ~/tools/rust-win && cd ~/tools/rust-win
#   curl -sSf -o rustup-init https://static.rust-lang.org/rustup/dist/x86_64-unknown-linux-gnu/rustup-init && chmod +x rustup-init
#   RUSTUP_HOME=$PWD/rustup CARGO_HOME=$PWD/cargo ./rustup-init -y --no-modify-path --profile minimal \
#       --default-toolchain 1.99.0 -t x86_64-pc-windows-msvc -t i686-pc-windows-msvc
#   xwin --accept-license --arch x86_64 --cache-dir ~/tools/xwin-cache splat --use-winsysroot-style \
#       --preserve-ms-arch-notation --output ~/tools/xwin-x64
#
# (~/tools/xwin, the 32-bit sysroot, is the plugin's: cmake/toolchain-linux-clang-cl.cmake.)
# BLVR_RUST_HOME, BLVR_WINSYSROOT and BLVR_WINSYSROOT_X64 point elsewhere.
set -eu
arch="${1:?x86_64 or i686, then the arguments for cargo}"
shift
rust="${BLVR_RUST_HOME:-$HOME/tools/rust-win}"
case "$arch" in
	x86_64) sysroot="${BLVR_WINSYSROOT_X64:-$HOME/tools/xwin-x64}"; upper=X86_64 ;;
	i686) sysroot="${BLVR_WINSYSROOT:-$HOME/tools/xwin}"; upper=I686 ;;
	*) echo "not an architecture: $arch (x86_64 or i686)" >&2; exit 2 ;;
esac
for needed in "$rust/cargo/bin/cargo" "$sysroot/VC/Tools/MSVC"; do
	[ -e "$needed" ] || { echo "missing: $needed - see the setup at the top of $0" >&2; exit 2; }
done
here="$(cd "$(dirname "$0")" && pwd)"
export RUSTUP_HOME="$rust/rustup" CARGO_HOME="$rust/cargo" PATH="$rust/cargo/bin:$PATH"
# git may rewrite GitHub's addresses to ssh; cargo's own git cannot sign in there.
export CARGO_NET_GIT_FETCH_WITH_CLI=true
export "CARGO_TARGET_${upper}_PC_WINDOWS_MSVC_LINKER=lld-link"
export "CARGO_TARGET_${upper}_PC_WINDOWS_MSVC_RUSTFLAGS=-Clink-arg=/winsysroot:$sysroot"
export BLVR_CROSS_ARCH="$arch" BLVR_CROSS_SYSROOT="$sysroot"
export CMAKE_GENERATOR=Ninja "CMAKE_TOOLCHAIN_FILE_${arch}_pc_windows_msvc=$here/cross/toolchain.cmake"
export "CC_${arch}_pc_windows_msvc=clang-cl" "CXX_${arch}_pc_windows_msvc=clang-cl" "AR_${arch}_pc_windows_msvc=llvm-lib"
export "CFLAGS_${arch}_pc_windows_msvc=/winsysroot $sysroot" "CXXFLAGS_${arch}_pc_windows_msvc=/winsysroot $sysroot"
# cargo test: the test programs are Windows programs and run under Wine, in a prefix of
# their own.
if command -v wine >/dev/null 2>&1; then
	export WINEPREFIX="$rust/wine-test" WINEDEBUG=-all
	export "CARGO_TARGET_${upper}_PC_WINDOWS_MSVC_RUNNER=wine"
fi
exec cargo "$@"
