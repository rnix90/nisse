/* SPDX-License-Identifier: LGPL-2.1-or-later */
/* Scans doubles of many sizes through the integer conversions, to find where
   Windows starts to refuse a double for Int64 and UInt64. */

#include <windows.h>
#include <ole2.h>
#include <oleauto.h>
#include <propidl.h>
#include <stdio.h>
#include <string.h>

typedef HRESULT (WINAPI *PV_TO_I64)(const PROPVARIANT *, LONGLONG *);
typedef HRESULT (WINAPI *PV_TO_U64)(const PROPVARIANT *, ULONGLONG *);

static PV_TO_I64 p_i64;
static PV_TO_U64 p_u64;

/* Gets a function of propsys.dll by name; a missing one is reported. */
static void *load(const char *name) {
    HMODULE h = GetModuleHandleA("propsys.dll");
    void *f;

    if (!h) h = LoadLibraryA("propsys.dll");
    f = h ? (void *)GetProcAddress(h, name) : NULL;
    if (!f) printf("missing %s\n", name);
    return f;
}

/* Prints the INT64 and UINT64 results of one double. */
static void run(const char *label, double d) {
    PROPVARIANT p;
    LONGLONG ll = 0;
    ULONGLONG ull = 0;
    HRESULT h1, h2;

    memset(&p, 0, sizeof(p));
    p.vt = VT_R8;
    p.dblVal = d;
    h1 = p_i64(&p, &ll);
    h2 = p_u64(&p, &ull);
    printf("%s: I64 %08lX %lld; U64 %08lX %llu\n", label, (unsigned long)h1, (long long)ll,
           (unsigned long)h2, (unsigned long long)ull);
}

int main(void) {
    p_i64 = (PV_TO_I64)load("PropVariantToInt64");
    p_u64 = (PV_TO_U64)load("PropVariantToUInt64");

    run("2^62-512", 4611686018427387392.0);
    run("2^62-1024", 4611686018427386880.0);
    run("-2^62-1024", -4611686018427388928.0);
    run("-2^62-2048", -4611686018427389952.0);
    run("-2^62-2^30", -4612686018427387904.0);
    run("-2^62-2^50", -5763607523034234880.0);
    run("-2^62", -4611686018427387904.0);
    run("2^62", 4611686018427387904.0);

    return 0;
}
