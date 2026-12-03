# CMake toolchain for the C and C++ that cargo builds on Linux for a Windows
# target (the OpenXR loader inside openxr-sys): clang-cl and lld-link against
# an xwin sysroot. chasm/cross-linux.sh sets the two variables and names this
# file to the cmake crate; it is not used on Windows.
#
#   BLVR_CROSS_ARCH     x86_64 or i686
#   BLVR_CROSS_SYSROOT  the sysroot of that architecture (~/tools/xwin-x64, ~/tools/xwin)
if(NOT DEFINED ENV{BLVR_CROSS_ARCH} OR NOT DEFINED ENV{BLVR_CROSS_SYSROOT})
	message(FATAL_ERROR "BLVR_CROSS_ARCH and BLVR_CROSS_SYSROOT are not set - build through chasm/cross-linux.sh")
endif()
set(BLVR_CROSS_ARCH "$ENV{BLVR_CROSS_ARCH}")
set(BLVR_CROSS_SYSROOT "$ENV{BLVR_CROSS_SYSROOT}")

set(CMAKE_SYSTEM_NAME Windows)
set(CMAKE_SYSTEM_VERSION 10.0)
if(BLVR_CROSS_ARCH STREQUAL "x86_64")
	set(CMAKE_SYSTEM_PROCESSOR AMD64)
else()
	set(CMAKE_SYSTEM_PROCESSOR x86)
endif()
set(CMAKE_C_COMPILER clang-cl)
set(CMAKE_CXX_COMPILER clang-cl)
set(CMAKE_C_COMPILER_TARGET ${BLVR_CROSS_ARCH}-pc-windows-msvc)
set(CMAKE_CXX_COMPILER_TARGET ${BLVR_CROSS_ARCH}-pc-windows-msvc)
set(CMAKE_LINKER lld-link)
set(CMAKE_AR llvm-lib)
set(CMAKE_RC_COMPILER llvm-rc)
set(CMAKE_MT llvm-mt)
set(CMAKE_C_FLAGS_INIT "/winsysroot ${BLVR_CROSS_SYSROOT} -fms-compatibility-version=19.44")
set(CMAKE_CXX_FLAGS_INIT "${CMAKE_C_FLAGS_INIT}")
# The resource compiler's preprocessing is clang-cl too and needs the SDK's
# headers (MEASURED 2026-12-03: without it the loader's loader.rc finds no winres.h).
set(CMAKE_RC_FLAGS_INIT "/winsysroot ${BLVR_CROSS_SYSROOT}")
foreach(kind EXE SHARED MODULE)
	set(CMAKE_${kind}_LINKER_FLAGS_INIT "/winsysroot:${BLVR_CROSS_SYSROOT} /manifest:no")
endforeach()
# xwin leaves Microsoft's debug runtime out: checks build in Release.
set(CMAKE_TRY_COMPILE_CONFIGURATION Release)
set(CMAKE_FIND_ROOT_PATH_MODE_PROGRAM NEVER)
set(CMAKE_FIND_ROOT_PATH_MODE_LIBRARY ONLY)
set(CMAKE_FIND_ROOT_PATH_MODE_INCLUDE ONLY)
