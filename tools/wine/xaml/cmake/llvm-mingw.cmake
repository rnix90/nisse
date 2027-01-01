# SPDX-License-Identifier: GPL-2.0-or-later
# llvm-mingw.cmake: the compiler for nisse's build of WinUI's core (N-927t). Wants LLVM_MINGW in the environment.
set(CMAKE_SYSTEM_NAME Windows)
set(CMAKE_SYSTEM_PROCESSOR AMD64)
set(CMAKE_C_COMPILER $ENV{LLVM_MINGW}/bin/x86_64-w64-mingw32-clang)
set(CMAKE_CXX_COMPILER $ENV{LLVM_MINGW}/bin/x86_64-w64-mingw32-clang++)
set(CMAKE_RC_COMPILER $ENV{LLVM_MINGW}/bin/x86_64-w64-mingw32-windres)
set(CMAKE_AR $ENV{LLVM_MINGW}/bin/llvm-ar)
set(CMAKE_RANLIB $ENV{LLVM_MINGW}/bin/llvm-ranlib)
