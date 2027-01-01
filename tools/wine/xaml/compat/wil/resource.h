// SPDX-License-Identifier: MIT
// resource.h: WIL's, and the owner of a PROPVARIANT that it only has for Microsoft's compiler (N-927t)
#include <propidl.h>
#include_next <wil/resource.h>
#ifndef NISSE_WIL_PROPVARIANT
#define NISSE_WIL_PROPVARIANT
#if !defined(_MSC_EXTENSIONS)
namespace wil {
inline void nisse_prop_variant_init(PROPVARIANT *value) noexcept { memset(value, 0, sizeof(*value)); }
using unique_prop_variant = unique_struct<PROPVARIANT, decltype(&::PropVariantClear), ::PropVariantClear, decltype(&nisse_prop_variant_init), nisse_prop_variant_init>;
}
#endif
#endif
