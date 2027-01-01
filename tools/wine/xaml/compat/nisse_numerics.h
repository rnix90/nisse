// SPDX-License-Identifier: MIT
// nisse_numerics.h: two functions that llvm-mingw declares and does not have (N-927t).
#ifndef NISSE_NUMERICS
#define NISSE_NUMERICS
#include <math.h>
namespace Windows::Foundation::Numerics {
inline float4x4 make_float4x4_from_axis_angle(const float3 &axis, float angle) { return make_float4x4_from_quaternion(make_quaternion_from_axis_angle(axis, angle)); }
inline bool invert(const float4x4 &m, float4x4 *out)
{
    const float *a = &m.m11; float *o = &out->m11; double by = 0, r[16];
    for (int i = 0; i < 4; ++i) for (int j = 0; j < 4; ++j) {       // what is left without row j and column i, with its sign
        double s[9]; int n = 0;
        for (int y = 0; y < 4; ++y) for (int x = 0; x < 4; ++x) if (y != j && x != i) s[n++] = a[y * 4 + x];
        double d = s[0] * (s[4] * s[8] - s[5] * s[7]) - s[1] * (s[3] * s[8] - s[5] * s[6]) + s[2] * (s[3] * s[7] - s[4] * s[6]);
        r[i * 4 + j] = (i + j) % 2 ? -d : d;
    }
    for (int i = 0; i < 4; ++i) by += a[i] * r[i * 4];
    bool can = by != 0; for (int i = 0; i < 16; ++i) o[i] = can ? static_cast<float>(r[i] / by) : NAN;
    return can;
}
}
#endif
