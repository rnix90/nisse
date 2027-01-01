// SPDX-License-Identifier: MIT
// LsClient.h: see Ptls-min.h (N-927t). Made for the calls of WinUI's core; the numbers of the interfaces are nisse's own.
#pragma once
#include <windows.h>
// the spaces a line may end at: the same five as in the core's own file of this name
static inline bool IsLSSpaceCharacter(WCHAR c) { return c == 0x0020 || c == 0x2003 || c == 0x2002 || c == 0x2009 || c == 0x3000; }
