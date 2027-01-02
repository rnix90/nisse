/* SPDX-License-Identifier: LGPL-2.1-or-later */
/* Edge cases of SymGetSymbolFile (and W), PdhOpenQueryH and CreateStdAccessibleProxy (A and W). */

#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include <wchar.h>
#include <windows.h>
#include <unknwn.h>
#include <dbghelp.h>
#include <pdh.h>
#include <oleacc.h>

typedef BOOL (WINAPI *t_SymGetSymbolFile)(HANDLE, PCSTR, PCSTR, DWORD, PSTR, size_t, PSTR, size_t);
typedef BOOL (WINAPI *t_SymGetSymbolFileW)(HANDLE, PCWSTR, PCWSTR, DWORD, PWSTR, size_t, PWSTR, size_t);
typedef PDH_STATUS (WINAPI *t_PdhOpenQueryH)(PDH_HLOG, DWORD_PTR, PDH_HQUERY *);
typedef HRESULT (WINAPI *t_ProxyA)(HWND, LPCSTR, LONG, REFIID, void **);
typedef HRESULT (WINAPI *t_ProxyW)(HWND, LPCWSTR, LONG, REFIID, void **);

static t_SymGetSymbolFile p_SymGetSymbolFile;
static t_SymGetSymbolFileW p_SymGetSymbolFileW;
static t_PdhOpenQueryH p_PdhOpenQueryH;
static t_ProxyA p_ProxyA;
static t_ProxyW p_ProxyW;

static const GUID iid_accessible = {0x618736e0, 0x3c3d, 0x11cf, {0x81, 0x0c, 0x00, 0xaa, 0x00, 0x38, 0x9b, 0x71}};
static const GUID iid_unknown = {0x00000000, 0x0000, 0x0000, {0xc0, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x46}};
static const GUID iid_bogus = {0x12345678, 0x1234, 0x1234, {0x12, 0x34, 0x12, 0x34, 0x12, 0x34, 0x12, 0x34}};

static unsigned long err(void)
{
    return (unsigned long)GetLastError();
}

/* 1 when the name ends the path, compared without case. */
static int ends_ciw(const WCHAR *s, const WCHAR *suf)
{
    size_t n = wcslen(s), m = wcslen(suf);
    return n >= m && _wcsicmp(s + n - m, suf) == 0;
}

/* Role of the child self of an accessible object, or -1 when it cannot be read. */
static long get_role(IAccessible *acc)
{
    VARIANT vc, vr;
    HRESULT hr;

    VariantInit(&vc);
    VariantInit(&vr);
    vc.vt = VT_I4;
    vc.lVal = CHILDID_SELF;
    hr = acc->lpVtbl->get_accRole(acc, vc, &vr);
    if (hr != S_OK || vr.vt != VT_I4) return -1;
    return vr.lVal;
}

static void proxy_w(HWND hwnd, const WCHAR *cls, LONG id, REFIID riid, const char *label)
{
    IAccessible *acc = NULL;
    HRESULT hr;
    long role;

    SetLastError(0xdeadbeef);
    hr = p_ProxyW(hwnd, cls, id, riid, (void **)&acc);
    role = (hr == S_OK && acc) ? get_role(acc) : -2;
    printf("CreateStdAccessibleProxyW: %s: %08lx, error %lu, object %s, role %s\n", label, (unsigned long)hr,
           (hr == S_OK) ? 0UL : err(), acc ? "yes" : "no", role == -2 ? "-" : (role == -1 ? "unreadable" : "read"));
    if (role >= 0) printf("CreateStdAccessibleProxyW: %s: role value %ld\n", label, role);
    if (acc) acc->lpVtbl->Release(acc);
}

static void proxy_a(HWND hwnd, const char *cls, LONG id, REFIID riid, const char *label)
{
    IAccessible *acc = NULL;
    HRESULT hr;
    long role;

    SetLastError(0xdeadbeef);
    hr = p_ProxyA(hwnd, cls, id, riid, (void **)&acc);
    role = (hr == S_OK && acc) ? get_role(acc) : -2;
    printf("CreateStdAccessibleProxyA: %s: %08lx, error %lu, object %s\n", label, (unsigned long)hr,
           (hr == S_OK) ? 0UL : err(), acc ? "yes" : "no");
    if (role >= 0) printf("CreateStdAccessibleProxyA: %s: role value %ld\n", label, role);
    if (acc) acc->lpVtbl->Release(acc);
}

int main(void)
{
    HMODULE dbghelp = LoadLibraryA("dbghelp.dll");
    HMODULE pdh = LoadLibraryA("pdh.dll");
    HMODULE oleacc = LoadLibraryA("oleacc.dll");
    WCHAR sysdir[MAX_PATH], image[MAX_PATH], path[MAX_PATH * 2], out[MAX_PATH], dbgout[MAX_PATH];
    char sysdirA[MAX_PATH], imageA[MAX_PATH], outA[MAX_PATH], dbgA[MAX_PATH], longname[300];
    HANDLE proc = GetCurrentProcess();
    HANDLE bogus = (HANDLE)(ULONG_PTR)0x1234;
    HWND bw, nul = NULL;
    BOOL r;
    PDH_HQUERY q;
    PDH_STATUS st;
    size_t i;

    p_SymGetSymbolFile = (t_SymGetSymbolFile)GetProcAddress(dbghelp, "SymGetSymbolFile");
    p_SymGetSymbolFileW = (t_SymGetSymbolFileW)GetProcAddress(dbghelp, "SymGetSymbolFileW");
    p_PdhOpenQueryH = (t_PdhOpenQueryH)GetProcAddress(pdh, "PdhOpenQueryH");
    p_ProxyA = (t_ProxyA)GetProcAddress(oleacc, "CreateStdAccessibleProxyA");
    p_ProxyW = (t_ProxyW)GetProcAddress(oleacc, "CreateStdAccessibleProxyW");
    if (!p_SymGetSymbolFile || !p_SymGetSymbolFileW || !p_PdhOpenQueryH || !p_ProxyA || !p_ProxyW) {
        printf("missing export\n");
        return 1;
    }

    setvbuf(stdout, NULL, _IONBF, 0);
    GetSystemDirectoryW(sysdir, MAX_PATH);
    GetSystemDirectoryA(sysdirA, MAX_PATH);
    lstrcpyW(image, sysdir);
    lstrcatW(image, L"\\kernel32.dll");
    lstrcpyA(imageA, sysdirA);
    lstrcatA(imageA, "\\kernel32.dll");

    /* full image path, a search path that does not hold it */
    lstrcpyW(path, L"C:\\gap_no_such_dir_4711");
    for (i = 0; i < MAX_PATH; i++) dbgout[i] = L'#';
    dbgout[MAX_PATH - 1] = 0;
    SetLastError(0xdeadbeef);
    r = p_SymGetSymbolFileW(proc, path, image, 0, out, MAX_PATH, dbgout, MAX_PATH);
    printf("SymGetSymbolFileW: full image path, other SymPath: %s, error %lu, found %s, DbgFile empty %s\n",
           r ? "TRUE" : "FALSE", r ? 0UL : err(), r && ends_ciw(out, L"kernel32.dll") ? "yes" : "no",
           (r && dbgout[0] == 0) ? "yes" : "no");
    SetLastError(0xdeadbeef);
    r = p_SymGetSymbolFile(proc, "C:\\gap_no_such_dir_4711", imageA, 0, outA, MAX_PATH, dbgA, MAX_PATH);
    printf("SymGetSymbolFile: full image path, other SymPath: %s, error %lu\n", r ? "TRUE" : "FALSE", r ? 0UL : err());

    /* empty entries in the search path */
    lstrcpyW(path, L";;");
    lstrcatW(path, sysdir);
    lstrcatW(path, L";");
    SetLastError(0xdeadbeef);
    r = p_SymGetSymbolFileW(proc, path, L"kernel32.dll", 0, out, MAX_PATH, dbgout, MAX_PATH);
    printf("SymGetSymbolFileW: empty entries in SymPath: %s, error %lu, found %s\n", r ? "TRUE" : "FALSE",
           r ? 0UL : err(), r && ends_ciw(out, L"kernel32.dll") ? "yes" : "no");

    /* SymbolFile buffer too small */
    for (i = 0; i < MAX_PATH; i++) out[i] = L'#';
    SetLastError(0xdeadbeef);
    r = p_SymGetSymbolFileW(proc, sysdir, L"kernel32.dll", 0, out, 4, dbgout, MAX_PATH);
    printf("SymGetSymbolFileW: 4-character SymbolFile buffer: %s, error %lu, length %lu\n", r ? "TRUE" : "FALSE",
           r ? 0UL : err(), r ? (unsigned long)wcslen(out) : 0UL);
    for (i = 0; i < MAX_PATH; i++) outA[i] = '#';
    SetLastError(0xdeadbeef);
    r = p_SymGetSymbolFile(proc, sysdirA, "kernel32.dll", 0, outA, 4, dbgA, MAX_PATH);
    printf("SymGetSymbolFile: 4-character SymbolFile buffer: %s, error %lu, length %lu\n", r ? "TRUE" : "FALSE",
           r ? 0UL : err(), r ? (unsigned long)strlen(outA) : 0UL);

    /* NULL and zero-size buffers */
    SetLastError(0xdeadbeef);
    r = p_SymGetSymbolFileW(proc, sysdir, L"kernel32.dll", 0, NULL, MAX_PATH, dbgout, MAX_PATH);
    printf("SymGetSymbolFileW: NULL SymbolFile: %s, error %lu\n", r ? "TRUE" : "FALSE", r ? 0UL : err());
    SetLastError(0xdeadbeef);
    r = p_SymGetSymbolFileW(proc, sysdir, L"kernel32.dll", 0, out, 0, dbgout, MAX_PATH);
    printf("SymGetSymbolFileW: zero-size SymbolFile: %s, error %lu\n", r ? "TRUE" : "FALSE", r ? 0UL : err());
    SetLastError(0xdeadbeef);
    r = p_SymGetSymbolFileW(proc, sysdir, L"kernel32.dll", 0, out, MAX_PATH, NULL, MAX_PATH);
    printf("SymGetSymbolFileW: NULL DbgFile: %s, error %lu\n", r ? "TRUE" : "FALSE", r ? 0UL : err());

    /* missing image name */
    SetLastError(0xdeadbeef);
    r = p_SymGetSymbolFileW(proc, sysdir, L"", 0, out, MAX_PATH, dbgout, MAX_PATH);
    printf("SymGetSymbolFileW: empty ImageFile: %s, error %lu\n", r ? "TRUE" : "FALSE", r ? 0UL : err());
    SetLastError(0xdeadbeef);
    r = p_SymGetSymbolFileW(proc, sysdir, L"no_such_gap_image.dll", 0, out, MAX_PATH, dbgout, MAX_PATH);
    printf("SymGetSymbolFileW: unknown ImageFile: %s, error %lu\n", r ? "TRUE" : "FALSE", r ? 0UL : err());

    /* a process handle that is not one */
    SetLastError(0xdeadbeef);
    r = p_SymGetSymbolFileW(bogus, NULL, L"kernel32.dll", 0, out, MAX_PATH, dbgout, MAX_PATH);
    printf("SymGetSymbolFileW: bogus handle, NULL SymPath: %s, error %lu\n", r ? "TRUE" : "FALSE", r ? 0UL : err());
    SetLastError(0xdeadbeef);
    r = p_SymGetSymbolFileW(bogus, sysdir, L"kernel32.dll", 0, out, MAX_PATH, dbgout, MAX_PATH);
    printf("SymGetSymbolFileW: bogus handle, SymPath given: %s, error %lu\n", r ? "TRUE" : "FALSE", r ? 0UL : err());

    /* file types other than the image */
    SetLastError(0xdeadbeef);
    r = p_SymGetSymbolFileW(proc, sysdir, L"kernel32.dll", 1, out, MAX_PATH, dbgout, MAX_PATH);
    printf("SymGetSymbolFileW: type 1 (DBG): %s, error %lu\n", r ? "TRUE" : "FALSE", r ? 0UL : err());
    SetLastError(0xdeadbeef);
    r = p_SymGetSymbolFileW(proc, sysdir, L"kernel32.dll", 2, out, MAX_PATH, dbgout, MAX_PATH);
    printf("SymGetSymbolFileW: type 2 (PDB): %s, error %lu\n", r ? "TRUE" : "FALSE", r ? 0UL : err());
    SetLastError(0xdeadbeef);
    r = p_SymGetSymbolFileW(proc, sysdir, L"kernel32.dll", 5, out, MAX_PATH, dbgout, MAX_PATH);
    printf("SymGetSymbolFileW: type 5: %s, error %lu\n", r ? "TRUE" : "FALSE", r ? 0UL : err());
    SetLastError(0xdeadbeef);
    r = p_SymGetSymbolFileW(proc, sysdir, L"kernel32.dll", 0xFFFFFFFFUL, out, MAX_PATH, dbgout, MAX_PATH);
    printf("SymGetSymbolFileW: type 0xFFFFFFFF: %s, error %lu\n", r ? "TRUE" : "FALSE", r ? 0UL : err());

    /* PdhOpenQueryH */
    q = (PDH_HQUERY)(ULONG_PTR)0x55;
    st = p_PdhOpenQueryH((PDH_HLOG)bogus, 0, &q);
    printf("PdhOpenQueryH: bogus log handle: %08lx, query %s\n", (unsigned long)st,
           q == NULL ? "NULL" : (q == (PDH_HQUERY)(ULONG_PTR)0x55 ? "unchanged" : "other"));
    st = p_PdhOpenQueryH(NULL, 0, NULL);
    printf("PdhOpenQueryH: NULL source, NULL query: %08lx\n", (unsigned long)st);

    /* CreateStdAccessibleProxy */
    bw = CreateWindowExW(0, L"BUTTON", L"x", WS_POPUP, 0, 0, 10, 10, NULL, NULL, GetModuleHandleW(NULL), NULL);
    proxy_w(bw, L"BUTTON", OBJID_CLIENT, &iid_accessible, "button window, BUTTON, OBJID_CLIENT");
    proxy_w(bw, L"EDIT", OBJID_CLIENT, &iid_accessible, "button window, EDIT, OBJID_CLIENT");
    proxy_w(bw, L"button", OBJID_CLIENT, &iid_accessible, "button window, lower case class");
    proxy_w(bw, L"NoSuchClassXYZ", OBJID_CLIENT, &iid_accessible, "button window, unknown class");
    proxy_w(bw, L"", OBJID_CLIENT, &iid_accessible, "button window, empty class");
    proxy_w(bw, L"BUTTON", OBJID_CLIENT, &iid_unknown, "button window, IID_IUnknown");
    proxy_w(bw, L"BUTTON", OBJID_CLIENT, &iid_bogus, "button window, unknown IID");
    proxy_w(nul, L"BUTTON", OBJID_CLIENT, &iid_accessible, "NULL window, BUTTON");
    proxy_w((HWND)(ULONG_PTR)0x1234, L"BUTTON", OBJID_CLIENT, &iid_accessible, "bogus window, BUTTON");
    proxy_w(bw, L"BUTTON", OBJID_WINDOW, &iid_accessible, "button window, BUTTON, OBJID_WINDOW");
    proxy_w(bw, L"BUTTON", 0, &iid_accessible, "button window, BUTTON, id 0");
    proxy_w(bw, L"BUTTON", OBJID_VSCROLL, &iid_accessible, "button window, BUTTON, OBJID_VSCROLL");

    proxy_a(bw, "BUTTON", OBJID_CLIENT, &iid_accessible, "button window, BUTTON");
    proxy_a(bw, "NoSuchClassXYZ", OBJID_CLIENT, &iid_accessible, "button window, unknown class");
    proxy_a(bw, "", OBJID_CLIENT, &iid_accessible, "button window, empty class");
    for (i = 0; i < sizeof(longname) - 1; i++) longname[i] = 'A';
    longname[sizeof(longname) - 1] = 0;
    proxy_a(bw, longname, OBJID_CLIENT, &iid_accessible, "button window, 299-character class");
    proxy_a(bw, "BUTTON", OBJID_CLIENT, &iid_bogus, "button window, unknown IID");

    DestroyWindow(bw);
    return 0;
}
