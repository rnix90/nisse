// nisse_first.h: read before every file of WinUI's core, for a compiler that is not Microsoft's (N-927t)
// SPDX-License-Identifier: MIT
#pragma once
#ifdef __cplusplus
#include <tchar.h>
#include <windows.h>
#include <inspectable.h>
// The numbers of generic types for values are worked out from a name; Microsoft's headers mark the structs that take part.
namespace Windows { namespace Foundation { namespace Collections { template <class T> struct is_foundation_struct { enum { value = 0 }; }; } } }
namespace ABI { namespace Windows { namespace Foundation { namespace Collections { template <class T> struct is_foundation_struct { enum { value = 0 }; }; } } } }
#endif
