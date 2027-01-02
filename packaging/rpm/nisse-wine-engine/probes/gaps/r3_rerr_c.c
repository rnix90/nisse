/* SPDX-License-Identifier: LGPL-2.1-or-later */
/* Tests the exceptions that the error functions of combase raise when they are forced: what they carry,
 * and that they end inside the call, so a program without a handler goes on. */
#include <windows.h>
#include <stdio.h>

static LONG WINAPI veh(EXCEPTION_POINTERS *ep)
{
    EXCEPTION_RECORD *r = ep->ExceptionRecord;
    DWORD i, n = r->NumberParameters;
    const WCHAR *text;
    if (r->ExceptionCode != 0x40080201 && r->ExceptionCode != 0x40080202) return EXCEPTION_CONTINUE_SEARCH;
    printf("  exception %08lx params %lu:", r->ExceptionCode, n);
    for (i = 0; i + 1 < n; i++) printf(" %08lx", (ULONG)r->ExceptionInformation[i]);
    text = (const WCHAR *)r->ExceptionInformation[n - 1];
    printf(" text %s", text ? "" : "NULL");
    for (i = 0; text && text[i] && i < 40; i++) printf(text[i] < 32 ? "\\%x" : "%c", text[i]);
    printf(" length %d\n", text ? lstrlenW(text) : -1);
    return EXCEPTION_CONTINUE_SEARCH;
}

int main(void)
{
    HMODULE m = LoadLibraryA("combase.dll");
    HRESULT (WINAPI *set)(UINT32) = (void *)GetProcAddress(m, "RoSetErrorReportingFlags");
    BOOL (WINAPI *orig)(HRESULT, UINT, const WCHAR *) = (void *)GetProcAddress(m, "RoOriginateErrorW");
    BOOL (WINAPI *trans)(HRESULT, HRESULT, UINT, const WCHAR *) = (void *)GetProcAddress(m, "RoTransformErrorW");
    BOOL (WINAPI *orig_s)(HRESULT, void *) = (void *)GetProcAddress(m, "RoOriginateError");
    HRESULT (WINAPI *get)(IUnknown **) = (void *)GetProcAddress(m, "GetRestrictedErrorInfo");
    static WCHAR big[700];
    IUnknown *info;
    int i, pass;
    for (i = 0; i < 699; i++) big[i] = 'x';
    for (pass = 0; pass < 2; pass++)
    {
        if (pass) AddVectoredExceptionHandler(1, veh);
        set(2);
        printf("RoOriginateErrorW: text, pass %d\n", pass); printf("RoOriginateErrorW: returned %d\n", orig(E_FAIL, 0, L"abc"));
        printf("RoOriginateErrorW: part, pass %d\n", pass); printf("RoOriginateErrorW: returned %d\n", orig(E_FAIL, 2, L"abc"));
        printf("RoOriginateErrorW: no text, pass %d\n", pass); printf("RoOriginateErrorW: returned %d\n", orig(E_FAIL, 0, NULL));
        printf("RoOriginateErrorW: long, pass %d\n", pass); printf("RoOriginateErrorW: returned %d\n", orig(E_FAIL, 0, big));
        printf("RoOriginateErrorW: no system text, pass %d\n", pass); printf("RoOriginateErrorW: returned %d\n", orig(0x80000050, 0, NULL));
        printf("RoOriginateError: no string, pass %d\n", pass); printf("RoOriginateError: returned %d\n", orig_s(E_FAIL, NULL));
        printf("RoTransformErrorW: text, pass %d\n", pass); printf("RoTransformErrorW: returned %d\n", trans(E_INVALIDARG, E_FAIL, 0, L"abc"));
        printf("RoTransformErrorW: no text, pass %d\n", pass); printf("RoTransformErrorW: returned %d\n", trans(E_INVALIDARG, E_FAIL, 0, NULL));
        printf("RoTransformErrorW: same code, pass %d\n", pass); printf("RoTransformErrorW: returned %d\n", trans(E_FAIL, E_FAIL, 0, L"abc"));
        printf("RoTransformErrorW: to success, pass %d\n", pass); printf("RoTransformErrorW: returned %d\n", trans(E_FAIL, S_OK, 0, L"abc"));
        info = NULL; i = get(&info);
        printf("GetRestrictedErrorInfo: after the forced calls %08x %s\n", i, info ? "object" : "none");
        set(2 | 4);
        orig(E_FAIL, 0, L"abc"); info = NULL; i = get(&info);
        printf("GetRestrictedErrorInfo: forced with SetErrorInfo %08x %s\n", i, info ? "object" : "none");
    }
    return 0;
}
