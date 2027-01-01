// SPDX-License-Identifier: MIT
// numerics.cpp: the two functions of compat/nisse_numerics.h (N-927t). Build: clang++ -fms-extensions -Icompat tests/numerics.cpp
#include <windowsnumerics.h>
#include <stdio.h>
#include <math.h>
using namespace Windows::Foundation::Numerics;
static int bad;
#define OK(x) do { bool ok = (x); if (!ok) ++bad; printf("%s %s\n", ok ? "ok " : "BAD", #x); } while (0)
static bool same(const float4x4 &a, const float4x4 &b) { for (int i = 0; i < 16; ++i) if (!(fabsf((&a.m11)[i] - (&b.m11)[i]) < 1e-5f)) return false; return true; }
int main()
{
    float4x4 m(1, 2, 3, 0, 0, 1, 4, 0, 5, 6, 0, 0, 7, 8, 9, 1), i, turn(0, 1, 0, 0, -1, 0, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1), flat(1, 2, 3, 4, 2, 4, 6, 8, 0, 0, 1, 0, 0, 0, 0, 1);
    OK(invert(m, &i) && same(m * i, float4x4::identity()) && same(i * m, float4x4::identity()));
    OK(!invert(flat, &i) && isnan(i.m11));
    OK(same(make_float4x4_from_axis_angle(float3(0, 0, 1), 1.57079633f), turn));       // a quarter turn takes x to y, as the reference says for rows
    printf(bad ? "FAIL %d\n" : "PASS\n", bad); return bad != 0;
}
