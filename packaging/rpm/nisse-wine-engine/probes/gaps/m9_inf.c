/* SPDX-License-Identifier: LGPL-2.1-or-later */
/* Copyright 2027 the nisse project */
/* The text of numbers that are no numbers, which 32-bit Windows writes in another way than 64-bit. */
#include <windows.h>
#include <propvarutil.h>
#include <stdio.h>
int main(void)
{
    static const ULONGLONG b[] = { 0x7ff0000000000000ull, 0xfff0000000000000ull, 0x7ff8000000000000ull, 0xfff8000000000000ull, 0x7ff8000000000001ull, 0xfff8000000000001ull, 0x7ff0000000000001ull, 0xfff0000000000001ull, 0x7fffffffffffffffull };
    static const DWORD f[] = { 0x7f800000, 0xff800000, 0x7fc00000, 0xffc00000, 0x7fc00001, 0x7f800001, 0xffffffff };
    int i; PROPVARIANT v; WCHAR *s, buf[40]; HRESULT hr; double d[3];
    setvbuf(stdout, NULL, _IONBF, 0);
    for (i = 0; i < 9; i++) { memset(&v, 0, sizeof(v)); v.vt = VT_R8; memcpy(&v.dblVal, &b[i], 8); s = NULL; hr = PropVariantToStringAlloc(&v, &s); printf("PropVariantToStringAlloc: R8 %08lx%08lx: %08lx %ls\n", (DWORD)(b[i] >> 32), (DWORD)b[i], hr, s ? s : L"-"); CoTaskMemFree(s);
        memset(buf, 0, sizeof(buf)); hr = PropVariantToString(&v, buf, 5); printf("PropVariantToString: R8 row %d in 5: %08lx %ls\n", i, hr, buf); }
    for (i = 0; i < 7; i++) { memset(&v, 0, sizeof(v)); v.vt = VT_R4; memcpy(&v.fltVal, &f[i], 4); s = NULL; hr = PropVariantToStringAlloc(&v, &s); printf("PropVariantToStringAlloc: R4 %08lx: %08lx %ls\n", f[i], hr, s ? s : L"-"); CoTaskMemFree(s); }
    memcpy(d, b, 16); d[2] = 1.5; memset(&v, 0, sizeof(v)); v.vt = VT_VECTOR | VT_R8; v.cadbl.cElems = 3; v.cadbl.pElems = d; s = NULL; hr = PropVariantToStringAlloc(&v, &s); printf("PropVariantToStringAlloc: vector: %08lx %ls\n", hr, s ? s : L"-");
    printf("end\n"); return 0;
}
