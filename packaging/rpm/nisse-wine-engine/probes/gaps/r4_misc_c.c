/* SPDX-License-Identifier: LGPL-2.1-or-later */
/* Observes SymNext, SymNextW, SymPrev, SymGetSymbolFile (and W), PdhOpenQueryH, CreateStdAccessibleProxy (A and W),
   IsWindowInDestroy and GetWindowBand. */

#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include <windows.h>
#include <unknwn.h>
#include <dbghelp.h>
#include <pdh.h>
#include <oleacc.h>

#define SYMBUF (sizeof(SYMBOL_INFOW) + 1024)

typedef BOOL (WINAPI *t_SymInitialize)(HANDLE, PCSTR, BOOL);
typedef BOOL (WINAPI *t_SymCleanup)(HANDLE);
typedef BOOL (WINAPI *t_SymFromName)(HANDLE, PCSTR, PSYMBOL_INFO);
typedef BOOL (WINAPI *t_SymFromNameW)(HANDLE, PCWSTR, PSYMBOL_INFOW);
typedef BOOL (WINAPI *t_SymFromAddr)(HANDLE, DWORD64, PDWORD64, PSYMBOL_INFO);
typedef BOOL (WINAPI *t_SymNext)(HANDLE, PSYMBOL_INFO);
typedef BOOL (WINAPI *t_SymNextW)(HANDLE, PSYMBOL_INFOW);
typedef BOOL (WINAPI *t_SymPrev)(HANDLE, PSYMBOL_INFO);
typedef BOOL (WINAPI *t_SymGetSymbolFile)(HANDLE, PCSTR, PCSTR, DWORD, PSTR, size_t, PSTR, size_t);
typedef BOOL (WINAPI *t_SymGetSymbolFileW)(HANDLE, PCWSTR, PCWSTR, DWORD, PWSTR, size_t, PWSTR, size_t);
typedef LONG (WINAPI *t_PdhOpenQueryH)(HANDLE, DWORD_PTR, HANDLE *);
typedef LONG (WINAPI *t_PdhCloseQuery)(HANDLE);
typedef HRESULT (WINAPI *t_ProxyA)(HWND, LPCSTR, LONG, REFIID, void **);
typedef HRESULT (WINAPI *t_ProxyW)(HWND, LPCWSTR, LONG, REFIID, void **);
typedef BOOL (WINAPI *t_IsWindowInDestroy)(HWND);
typedef BOOL (WINAPI *t_GetWindowBand)(HWND, PDWORD);

static t_SymInitialize p_SymInitialize;
static t_SymCleanup p_SymCleanup;
static t_SymFromName p_SymFromName;
static t_SymFromNameW p_SymFromNameW;
static t_SymFromAddr p_SymFromAddr;
static t_SymNext p_SymNext;
static t_SymNextW p_SymNextW;
static t_SymPrev p_SymPrev;
static t_SymGetSymbolFile p_SymGetSymbolFile;
static t_SymGetSymbolFileW p_SymGetSymbolFileW;
static t_PdhOpenQueryH p_PdhOpenQueryH;
static t_PdhCloseQuery p_PdhCloseQuery;
static t_ProxyA p_ProxyA;
static t_ProxyW p_ProxyW;
static t_IsWindowInDestroy p_IsWindowInDestroy;
static t_GetWindowBand p_GetWindowBand;

static const GUID iid_accessible = {0x618736e0, 0x3c3d, 0x11cf, {0x81, 0x0c, 0x00, 0xaa, 0x00, 0x38, 0x9b, 0x71}};
static const GUID iid_dispatch = {0x00020400, 0x0000, 0x0000, {0xc0, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x46}};
static const GUID iid_enumvariant = {0x00020404, 0x0000, 0x0000, {0xc0, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x46}};
static const GUID iid_unknown = {0x00000000, 0x0000, 0x0000, {0xc0, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x46}};
static const GUID iid_bogus = {0x12345678, 0x1234, 0x1234, {0x12, 0x34, 0x12, 0x34, 0x12, 0x34, 0x12, 0x34}};

static const char *cls_a[10] = {"BUTTON", "EDIT", "", "NoSuchClassXYZ", "button", "Static", "ListBox", "ComboBox", "ScrollBar", "SysListView32"};
static const WCHAR *cls_w[10] = {L"BUTTON", L"EDIT", L"", L"NoSuchClassXYZ", L"button", L"Static", L"ListBox", L"ComboBox", L"ScrollBar", L"SysListView32"};

static char sa[SYMBUF], sb[SYMBUF];

/* Set by the window procedure: 1 = IsWindowInDestroy TRUE inside WM_DESTROY, 0 = FALSE, -1 = not called. */
static int destroy_seen = -1;
static unsigned long destroy_err;
static int destroy_probe;

/* Returns 1 when the test must not call the named function. */
static int skip(const char *name)
{
    char a[4000], b[200];
    if (!GetEnvironmentVariableA("GAP_LEFT", a, sizeof(a))) return 0;
    sprintf(b, ",%s,", name);
    return strstr(a, b) != NULL;
}

static FARPROC load(HMODULE mod, const char *name)
{
    FARPROC p = mod ? GetProcAddress(mod, name) : NULL;
    if (!p) printf("%s: missing\n", name);
    return p;
}

static unsigned long err(void)
{
    return (unsigned long)GetLastError();
}

static SYMBOL_INFO *si_a(char *buf, ULONG maxname)
{
    SYMBOL_INFO *s = (SYMBOL_INFO *)buf;
    memset(buf, 0, SYMBUF);
    s->SizeOfStruct = sizeof(SYMBOL_INFO);
    s->MaxNameLen = maxname;
    return s;
}

static SYMBOL_INFOW *si_w(char *buf, ULONG maxname)
{
    SYMBOL_INFOW *s = (SYMBOL_INFOW *)buf;
    memset(buf, 0, SYMBUF);
    s->SizeOfStruct = sizeof(SYMBOL_INFOW);
    s->MaxNameLen = maxname;
    return s;
}

static int ends_ci(const char *s, const char *suf)
{
    size_t n = strlen(s), m = strlen(suf);
    return n >= m && _stricmp(s + n - m, suf) == 0;
}

static int ends_ciw(const WCHAR *s, const WCHAR *suf)
{
    size_t n = wcslen(s), m = wcslen(suf);
    return n >= m && _wcsicmp(s + n - m, suf) == 0;
}

static void add_item(char *list, unsigned long v)
{
    char t[32];
    sprintf(t, "%s%lu", list[0] ? "," : "", v);
    strcat(list, t);
}

static const DWORD type_values[] = {0, 1, 2, 3, 4, 5, 0xFFFFFFFFUL};

/* Symbol walking without SymInitialize, and bad arguments that need no symbols. */
static void test_uninit(void)
{
    SYMBOL_INFO *s;
    SYMBOL_INFOW *w;
    BOOL r;

    if (p_SymNext && !skip("SymNext")) {
        s = si_a(sa, 256);
        SetLastError(0xdeadbeef);
        r = p_SymNext(GetCurrentProcess(), s);
        printf("SymNext: no SymInitialize, zeroed SYMBOL_INFO: %s, error %lu\n", r ? "TRUE" : "FALSE", (r ? 0UL : err()));
        s = si_a(sa, 256);
        s->SizeOfStruct = 0;
        s->Address = 0x1234;
        SetLastError(0xdeadbeef);
        r = p_SymNext(GetCurrentProcess(), s);
        printf("SymNext: no SymInitialize, SizeOfStruct 0: %s, error %lu, Address unchanged: %s\n",
               r ? "TRUE" : "FALSE", (r ? 0UL : err()), s->Address == 0x1234 ? "yes" : "no");
    }
    if (p_SymPrev && !skip("SymPrev")) {
        s = si_a(sa, 256);
        SetLastError(0xdeadbeef);
        r = p_SymPrev(GetCurrentProcess(), s);
        printf("SymPrev: no SymInitialize, zeroed SYMBOL_INFO: %s, error %lu\n", r ? "TRUE" : "FALSE", (r ? 0UL : err()));
        s = si_a(sa, 256);
        s->SizeOfStruct = 0;
        s->Address = 0x1234;
        SetLastError(0xdeadbeef);
        r = p_SymPrev(GetCurrentProcess(), s);
        printf("SymPrev: no SymInitialize, SizeOfStruct 0: %s, error %lu, Address unchanged: %s\n",
               r ? "TRUE" : "FALSE", (r ? 0UL : err()), s->Address == 0x1234 ? "yes" : "no");
    }
    if (p_SymNextW && !skip("SymNextW")) {
        w = si_w(sa, 256);
        SetLastError(0xdeadbeef);
        r = p_SymNextW(GetCurrentProcess(), w);
        printf("SymNextW: no SymInitialize, zeroed SYMBOL_INFOW: %s, error %lu\n", r ? "TRUE" : "FALSE", (r ? 0UL : err()));
        w = si_w(sa, 256);
        w->SizeOfStruct = 0;
        w->Address = 0x1234;
        SetLastError(0xdeadbeef);
        r = p_SymNextW(GetCurrentProcess(), w);
        printf("SymNextW: no SymInitialize, SizeOfStruct 0: %s, error %lu, Address unchanged: %s\n",
               r ? "TRUE" : "FALSE", (r ? 0UL : err()), w->Address == 0x1234 ? "yes" : "no");
    }
}

/* SymNext and SymPrev with symbols of kernel32 found by name (ANSI). */
static void test_sym_a(HANDLE h)
{
    SYMBOL_INFO *s;
    ULONG64 start;
    BOOL ok;
    int i;

    if (!p_SymFromName) return;

    s = si_a(sa, 256);
    SetLastError(0xdeadbeef);
    ok = p_SymFromName(h, "WinExec", s);
    printf("SymNext: start symbol WinExec found: %s, error %lu\n", ok ? "yes" : "no", (ok ? 0UL : err()));
    if (!ok) return;

    if (p_SymNext && !skip("SymNext")) {
        s = si_a(sa, 256);
        p_SymFromName(h, "WinExec", s);
        {
            ULONG64 prev = s->Address, mb = s->ModBase;
            int mono = 1, same_mod = 1;
            ok = TRUE;
            SetLastError(0xdeadbeef);
            for (i = 0; i < 5 && ok; i++) {
                ok = p_SymNext(h, s);
                if (ok && s->Address <= prev) mono = 0;
                if (ok && s->ModBase != mb) same_mod = 0;
                if (ok) prev = s->Address;
            }
            printf("SymNext: five steps in a row, all TRUE: %s, addresses rise: %s, same module: %s, error %lu\n",
                   ok ? "yes" : "no", mono ? "yes" : "no", same_mod ? "yes" : "no", (ok ? 0UL : err()));
        }

        s = si_a(sa, 256);
        p_SymFromName(h, "WinExec", s);
        for (i = 0; i < 20000 && p_SymNext(h, s); i++) ;
        SetLastError(0xdeadbeef);
        ok = p_SymNext(h, s);
        printf("SymNext: walk to the end stops before 20000 steps: %s, last call %s, error %lu\n",
               i < 20000 ? "yes" : "no", ok ? "TRUE" : "FALSE", (ok ? 0UL : err()));

        s = si_a(sa, 256);
        p_SymFromName(h, "WinExec", s);
        start = s->Address;
        SetLastError(0xdeadbeef);
        ok = p_SymNext(h, s);
        printf("SymNext: one step, TRUE: %s, next symbol has a name: %s, error %lu\n", ok ? "yes" : "no",
               ok && s->NameLen ? "yes" : "no", (ok ? 0UL : err()));
        if (ok && p_SymFromAddr) {
            SYMBOL_INFO *t = si_a(sb, 256);
            DWORD64 disp = 0;
            SetLastError(0xdeadbeef);
            if (p_SymFromAddr(h, s->Address, &disp, t))
                printf("SymNext: name from SymFromAddr of the next symbol matches: %s, error %lu\n",
                       strcmp(t->Name, s->Name) == 0 ? "yes" : "no", 0UL);
            else
                printf("SymNext: SymFromAddr of the next symbol: failed, error %lu\n", err());
        }
        if (ok && p_SymPrev && !skip("SymPrev")) {
            SetLastError(0xdeadbeef);
            ok = p_SymPrev(h, s);
            printf("SymPrev: back from the symbol after WinExec, TRUE: %s, same start address: %s, error %lu\n",
                   ok ? "yes" : "no", s->Address == start ? "yes" : "no", (ok ? 0UL : err()));
        }

        s = si_a(sa, 256);
        p_SymFromName(h, "WinExec", s);
        s->MaxNameLen = 1;
        SetLastError(0xdeadbeef);
        ok = p_SymNext(h, s);
        printf("SymNext: MaxNameLen 1, %s, error %lu, NameLen at most 1: %s\n", ok ? "TRUE" : "FALSE", (ok ? 0UL : err()),
               ok && s->NameLen <= 1 ? "yes" : "no");

        s = si_a(sa, 256);
        p_SymFromName(h, "WinExec", s);
        s->SizeOfStruct = 0;
        start = s->Address;
        SetLastError(0xdeadbeef);
        ok = p_SymNext(h, s);
        printf("SymNext: SizeOfStruct 0, %s, error %lu, Address unchanged: %s\n", ok ? "TRUE" : "FALSE", (ok ? 0UL : err()),
               s->Address == start ? "yes" : "no");

        s = si_a(sa, 256);
        p_SymFromName(h, "WinExec", s);
        s->SizeOfStruct = sizeof(SYMBOL_INFO) - 1;
        SetLastError(0xdeadbeef);
        ok = p_SymNext(h, s);
        printf("SymNext: SizeOfStruct one short, %s, error %lu\n", ok ? "TRUE" : "FALSE", (ok ? 0UL : err()));

        s = si_a(sa, 256);
        p_SymFromName(h, "WinExec", s);
        SetLastError(0xdeadbeef);
        ok = p_SymNext((HANDLE)0x1234, s);
        printf("SymNext: process handle not from SymInitialize, %s, error %lu\n", ok ? "TRUE" : "FALSE", (ok ? 0UL : err()));
    }

    if (p_SymPrev && !skip("SymPrev")) {
        ULONG64 prev;
        int fell;

        s = si_a(sa, 256);
        p_SymFromName(h, "WinExec", s);
        prev = s->Address;
        fell = 1;
        ok = TRUE;
        SetLastError(0xdeadbeef);
        for (i = 0; i < 5 && ok; i++) {
            ok = p_SymPrev(h, s);
            if (ok && s->Address >= prev) fell = 0;
            if (ok) prev = s->Address;
        }
        printf("SymPrev: five steps in a row, all TRUE: %s, addresses fall: %s, error %lu\n",
               ok ? "yes" : "no", fell ? "yes" : "no", (ok ? 0UL : err()));

        s = si_a(sa, 256);
        p_SymFromName(h, "WinExec", s);
        s->MaxNameLen = 1;
        SetLastError(0xdeadbeef);
        ok = p_SymPrev(h, s);
        printf("SymPrev: MaxNameLen 1, %s, error %lu, NameLen at most 1: %s\n", ok ? "TRUE" : "FALSE", (ok ? 0UL : err()),
               ok && s->NameLen <= 1 ? "yes" : "no");

        s = si_a(sa, 256);
        p_SymFromName(h, "WinExec", s);
        s->SizeOfStruct = 0;
        start = s->Address;
        SetLastError(0xdeadbeef);
        ok = p_SymPrev(h, s);
        printf("SymPrev: SizeOfStruct 0, %s, error %lu, Address unchanged: %s\n", ok ? "TRUE" : "FALSE", (ok ? 0UL : err()),
               s->Address == start ? "yes" : "no");

        s = si_a(sa, 256);
        p_SymFromName(h, "WinExec", s);
        SetLastError(0xdeadbeef);
        ok = p_SymPrev((HANDLE)0x1234, s);
        printf("SymPrev: process handle not from SymInitialize, %s, error %lu\n", ok ? "TRUE" : "FALSE", (ok ? 0UL : err()));
    }
}

/* SymNextW with a symbol found by its wide name. */
static void test_sym_w(HANDLE h)
{
    SYMBOL_INFOW *s;
    ULONG64 start;
    BOOL ok;
    int i;

    if (!p_SymFromNameW) return;

    s = si_w(sa, 256);
    SetLastError(0xdeadbeef);
    ok = p_SymFromNameW(h, L"WinExec", s);
    printf("SymNextW: start symbol WinExec found: %s, error %lu\n", ok ? "yes" : "no", (ok ? 0UL : err()));
    if (!ok) return;

    if (p_SymNextW && !skip("SymNextW")) {
        ULONG64 prev;
        int mono = 1;

        s = si_w(sa, 256);
        p_SymFromNameW(h, L"WinExec", s);
        prev = s->Address;
        ok = TRUE;
        SetLastError(0xdeadbeef);
        for (i = 0; i < 5 && ok; i++) {
            ok = p_SymNextW(h, s);
            if (ok && s->Address <= prev) mono = 0;
            if (ok) prev = s->Address;
        }
        printf("SymNextW: five steps in a row, all TRUE: %s, addresses rise: %s, error %lu\n",
               ok ? "yes" : "no", mono ? "yes" : "no", (ok ? 0UL : err()));

        s = si_w(sa, 256);
        p_SymFromNameW(h, L"WinExec", s);
        start = s->Address;
        SetLastError(0xdeadbeef);
        ok = p_SymNextW(h, s);
        printf("SymNextW: one step, TRUE: %s, next symbol has a name: %s, error %lu\n", ok ? "yes" : "no",
               ok && s->NameLen ? "yes" : "no", (ok ? 0UL : err()));
        (void)start;

        s = si_w(sa, 256);
        p_SymFromNameW(h, L"WinExec", s);
        s->SizeOfStruct = 0;
        start = s->Address;
        SetLastError(0xdeadbeef);
        ok = p_SymNextW(h, s);
        printf("SymNextW: SizeOfStruct 0, %s, error %lu, Address unchanged: %s\n", ok ? "TRUE" : "FALSE", (ok ? 0UL : err()),
               s->Address == start ? "yes" : "no");

        s = si_w(sa, 256);
        p_SymFromNameW(h, L"WinExec", s);
        SetLastError(0xdeadbeef);
        ok = p_SymNextW((HANDLE)0x1234, s);
        printf("SymNextW: process handle not from SymInitialize, %s, error %lu\n", ok ? "TRUE" : "FALSE", (ok ? 0UL : err()));
    }
}

/* SymGetSymbolFile (ANSI) for kernel32.dll; tag tells whether a process handle is given. */
static void test_symfile_a(HANDLE h, const char *tag)
{
    char sym[MAX_PATH + 16], dbg[MAX_PATH + 16], ok_list[128], bad_list[128];
    char img[32], sp[MAX_PATH + 32];
    BOOL r;
    size_t i, n;

    if (!p_SymGetSymbolFile || skip("SymGetSymbolFile")) return;

    /* The system directory is the symbol path; the image is named kernel32.dll. */
    GetSystemDirectoryA(sp, sizeof(sp));
    strcpy(img, "kernel32.dll");

    memset(sym, 0, sizeof(sym));
    memset(dbg, 0, sizeof(dbg));
    SetLastError(0xdeadbeef);
    r = p_SymGetSymbolFile(h, sp, img, 0, sym, sizeof(sym), dbg, sizeof(dbg));
    printf("SymGetSymbolFile: %s, kernel32.dll type 0: %s, error %lu\n", tag, r ? "TRUE" : "FALSE", (r ? 0UL : err()));
    if (r) {
        printf("SymGetSymbolFile: %s, symbol file name ends with kernel32.dll: %s, error %lu\n", tag,
               ends_ci(sym, "kernel32.dll") ? "yes" : "no", 0UL);
        printf("SymGetSymbolFile: %s, full path ends with kernel32.dll: %s, error %lu\n", tag,
               ends_ci(dbg, "kernel32.dll") ? "yes" : "no", 0UL);
    }

    /* Buffer sizes one below, at and one above the length of the name from the first call. */
    if (r) {
        size_t k, need = strlen(sym) + 1;
        char small[MAX_PATH + 16], first[MAX_PATH + 16];
        strcpy(first, sym);
        for (k = 0; k < 3; k++) {
            size_t sz = k == 0 ? need - 1 : (k == 1 ? need : need + 1);
            memset(small, 0, sizeof(small));
            SetLastError(0xdeadbeef);
            r = p_SymGetSymbolFile(h, sp, img, 0, small, sz, dbg, sizeof(dbg));
            printf("SymGetSymbolFile: %s, SymbolFile size %s: %s, name equals first call: %s, error %lu\n", tag,
                   k == 0 ? "needed-1" : (k == 1 ? "needed" : "needed+1"), r ? "TRUE" : "FALSE",
                   strcmp(small, first) == 0 ? "yes" : "no", (r ? 0UL : err()));
        }
    }

    ok_list[0] = bad_list[0] = 0;
    for (i = 0; i < sizeof(type_values) / sizeof(type_values[0]); i++) {
        memset(sym, 0, sizeof(sym));
        memset(dbg, 0, sizeof(dbg));
        r = p_SymGetSymbolFile(h, sp, img, type_values[i], sym, sizeof(sym), dbg, sizeof(dbg));
        add_item(r ? ok_list : bad_list, type_values[i]);
    }
    printf("SymGetSymbolFile: %s, type values giving TRUE: %s\n", tag, ok_list[0] ? ok_list : "none");
    printf("SymGetSymbolFile: %s, type values giving FALSE: %s\n", tag, bad_list[0] ? bad_list : "none");

    memset(sym, 0, sizeof(sym));
    memset(dbg, 0, sizeof(dbg));
    sym[0] = 'X';
    SetLastError(0xdeadbeef);
    r = p_SymGetSymbolFile(h, sp, img, 0, sym, 1, dbg, sizeof(dbg));
    printf("SymGetSymbolFile: %s, SymbolFile size 1: %s, error %lu, first char %s\n", tag,
           r ? "TRUE" : "FALSE", (r ? 0UL : err()), sym[0] == 'X' ? "unchanged" : "changed");

    memset(sym, 0, sizeof(sym));
    memset(dbg, 0, sizeof(dbg));
    SetLastError(0xdeadbeef);
    r = p_SymGetSymbolFile(h, sp, img, 0, sym, sizeof(sym), dbg, 1);
    printf("SymGetSymbolFile: %s, DbgFile size 1: %s, error %lu\n", tag, r ? "TRUE" : "FALSE", (r ? 0UL : err()));

    memset(sym, 0, sizeof(sym));
    memset(dbg, 0, sizeof(dbg));
    SetLastError(0xdeadbeef);
    r = p_SymGetSymbolFile(h, sp, img, 0, sym, 0, dbg, sizeof(dbg));
    printf("SymGetSymbolFile: %s, SymbolFile size 0: %s, error %lu\n", tag, r ? "TRUE" : "FALSE", (r ? 0UL : err()));

    memset(sym, 0, sizeof(sym));
    memset(dbg, 0, sizeof(dbg));
    SetLastError(0xdeadbeef);
    r = p_SymGetSymbolFile(h, ".", "no_such_module_xyz.dll", 0, sym, sizeof(sym), dbg, sizeof(dbg));
    printf("SymGetSymbolFile: %s, missing image: %s, error %lu\n", tag, r ? "TRUE" : "FALSE", (r ? 0UL : err()));

    if (h) {
        memset(sym, 0, sizeof(sym));
        memset(dbg, 0, sizeof(dbg));
        SetLastError(0xdeadbeef);
        r = p_SymGetSymbolFile(h, NULL, img, 0, sym, sizeof(sym), dbg, sizeof(dbg));
        n = strlen(sym);
        printf("SymGetSymbolFile: %s, SymPath NULL with process: %s, error %lu, name ends with kernel32.dll: %s\n",
               tag, r ? "TRUE" : "FALSE", (r ? 0UL : err()), r && n >= 12 && ends_ci(sym, "kernel32.dll") ? "yes" : "no");
    }
}

/* SymGetSymbolFileW (wide) for kernel32.dll. */
static void test_symfile_w(HANDLE h, const char *tag)
{
    WCHAR sym[MAX_PATH + 16], dbg[MAX_PATH + 16];
    char ok_list[128], bad_list[128];
    WCHAR img[32], sp[MAX_PATH + 32];
    BOOL r;
    size_t i;

    if (!p_SymGetSymbolFileW || skip("SymGetSymbolFileW")) return;

    /* The system directory is the symbol path; the image is named kernel32.dll. */
    GetSystemDirectoryW(sp, MAX_PATH + 32);
    wcscpy(img, L"kernel32.dll");

    memset(sym, 0, sizeof(sym));
    memset(dbg, 0, sizeof(dbg));
    SetLastError(0xdeadbeef);
    r = p_SymGetSymbolFileW(h, sp, img, 0, sym, sizeof(sym) / sizeof(WCHAR), dbg,
                            sizeof(dbg) / sizeof(WCHAR));
    printf("SymGetSymbolFileW: %s, kernel32.dll type 0: %s, error %lu\n", tag, r ? "TRUE" : "FALSE", (r ? 0UL : err()));
    if (r) {
        printf("SymGetSymbolFileW: %s, symbol file name ends with kernel32.dll: %s, error %lu\n", tag,
               ends_ciw(sym, L"kernel32.dll") ? "yes" : "no", 0UL);
        printf("SymGetSymbolFileW: %s, full path ends with kernel32.dll: %s, error %lu\n", tag,
               ends_ciw(dbg, L"kernel32.dll") ? "yes" : "no", 0UL);
    }

    /* Buffer sizes one below, at and one above the length of the name from the first call. */
    if (r) {
        size_t k, need = wcslen(sym) + 1;
        WCHAR small[MAX_PATH + 16], first[MAX_PATH + 16];
        wcscpy(first, sym);
        for (k = 0; k < 3; k++) {
            size_t sz = k == 0 ? need - 1 : (k == 1 ? need : need + 1);
            memset(small, 0, sizeof(small));
            SetLastError(0xdeadbeef);
            r = p_SymGetSymbolFileW(h, sp, img, 0, small, sz, dbg, sizeof(dbg) / sizeof(WCHAR));
            printf("SymGetSymbolFileW: %s, SymbolFile size %s: %s, name equals first call: %s, error %lu\n", tag,
                   k == 0 ? "needed-1" : (k == 1 ? "needed" : "needed+1"), r ? "TRUE" : "FALSE",
                   wcscmp(small, first) == 0 ? "yes" : "no", (r ? 0UL : err()));
        }
    }

    ok_list[0] = bad_list[0] = 0;
    for (i = 0; i < sizeof(type_values) / sizeof(type_values[0]); i++) {
        memset(sym, 0, sizeof(sym));
        memset(dbg, 0, sizeof(dbg));
        r = p_SymGetSymbolFileW(h, sp, img, type_values[i], sym, sizeof(sym) / sizeof(WCHAR), dbg,
                                sizeof(dbg) / sizeof(WCHAR));
        add_item(r ? ok_list : bad_list, type_values[i]);
    }
    printf("SymGetSymbolFileW: %s, type values giving TRUE: %s\n", tag, ok_list[0] ? ok_list : "none");
    printf("SymGetSymbolFileW: %s, type values giving FALSE: %s\n", tag, bad_list[0] ? bad_list : "none");

    memset(sym, 0, sizeof(sym));
    memset(dbg, 0, sizeof(dbg));
    sym[0] = L'X';
    SetLastError(0xdeadbeef);
    r = p_SymGetSymbolFileW(h, sp, img, 0, sym, 1, dbg, sizeof(dbg) / sizeof(WCHAR));
    printf("SymGetSymbolFileW: %s, SymbolFile size 1: %s, error %lu, first char %s\n", tag,
           r ? "TRUE" : "FALSE", (r ? 0UL : err()), sym[0] == L'X' ? "unchanged" : "changed");

    memset(sym, 0, sizeof(sym));
    memset(dbg, 0, sizeof(dbg));
    SetLastError(0xdeadbeef);
    r = p_SymGetSymbolFileW(h, sp, img, 0, sym, sizeof(sym) / sizeof(WCHAR), dbg, 1);
    printf("SymGetSymbolFileW: %s, DbgFile size 1: %s, error %lu\n", tag, r ? "TRUE" : "FALSE", (r ? 0UL : err()));

    memset(sym, 0, sizeof(sym));
    memset(dbg, 0, sizeof(dbg));
    SetLastError(0xdeadbeef);
    r = p_SymGetSymbolFileW(h, L".", L"no_such_module_xyz.dll", 0, sym, sizeof(sym) / sizeof(WCHAR), dbg,
                            sizeof(dbg) / sizeof(WCHAR));
    printf("SymGetSymbolFileW: %s, missing image: %s, error %lu\n", tag, r ? "TRUE" : "FALSE", (r ? 0UL : err()));
}

/* PdhOpenQueryH: real-time and WBEM sources, and bogus source handles. */
static void test_pdh(void)
{
    HANDLE q;
    LONG r;

    if (!p_PdhOpenQueryH || skip("PdhOpenQueryH")) return;

    q = NULL;
    SetLastError(0xdeadbeef);
    r = p_PdhOpenQueryH(H_REALTIME_DATASOURCE, 1234, &q);
    printf("PdhOpenQueryH: real-time source, user data 1234: status 0x%08lx, handle %s, error %lu\n",
           (unsigned long)r, q ? "valid" : "NULL", (r == 0 ? 0UL : err()));
    if (r == 0 && q && p_PdhCloseQuery) p_PdhCloseQuery(q);

    q = NULL;
    SetLastError(0xdeadbeef);
    r = p_PdhOpenQueryH(H_REALTIME_DATASOURCE, 0, &q);
    printf("PdhOpenQueryH: real-time source, user data 0: status 0x%08lx, handle %s, error %lu\n",
           (unsigned long)r, q ? "valid" : "NULL", (r == 0 ? 0UL : err()));
    if (r == 0 && q && p_PdhCloseQuery) p_PdhCloseQuery(q);

    q = NULL;
    SetLastError(0xdeadbeef);
    r = p_PdhOpenQueryH(H_REALTIME_DATASOURCE, (DWORD_PTR)-1, &q);
    printf("PdhOpenQueryH: real-time source, user data all ones: status 0x%08lx, handle %s, error %lu\n",
           (unsigned long)r, q ? "valid" : "NULL", (r == 0 ? 0UL : err()));
    if (r == 0 && q && p_PdhCloseQuery) p_PdhCloseQuery(q);

    q = NULL;
    SetLastError(0xdeadbeef);
    r = p_PdhOpenQueryH(H_WBEM_DATASOURCE, 1234, &q);
    printf("PdhOpenQueryH: WBEM source, user data 1234: status 0x%08lx, handle %s, error %lu\n",
           (unsigned long)r, q ? "valid" : "NULL", (r == 0 ? 0UL : err()));
    if (r == 0 && q && p_PdhCloseQuery) p_PdhCloseQuery(q);

    q = NULL;
    SetLastError(0xdeadbeef);
    r = p_PdhOpenQueryH((HANDLE)0x1234, 1234, &q);
    printf("PdhOpenQueryH: bogus source handle 0x1234: status 0x%08lx, handle %s, error %lu\n",
           (unsigned long)r, q ? "valid" : "NULL", (r == 0 ? 0UL : err()));
    if (r == 0 && q && p_PdhCloseQuery) p_PdhCloseQuery(q);

    q = (HANDLE)0x55;
    SetLastError(0xdeadbeef);
    r = p_PdhOpenQueryH((HANDLE)0x1234, 1234, &q);
    printf("PdhOpenQueryH: bogus source, handle after failure: %s, status 0x%08lx, error %lu\n",
           q == (HANDLE)0x55 ? "unchanged" : (q == NULL ? "NULL" : "changed"), (unsigned long)r, (r == 0 ? 0UL : err()));
}

static unsigned long release_count(void *p)
{
    IUnknown *u = p;
    return (unsigned long)u->lpVtbl->Release(u);
}

/* Calls CreateStdAccessibleProxyA (wide = 0) or CreateStdAccessibleProxyW (wide = 1). */
static HRESULT proxy_call(int wide, HWND h, int ci, LONG id, REFIID iid, void **ppv)
{
    if (wide) return p_ProxyW(h, cls_w[ci], id, iid, ppv);
    return p_ProxyA(h, cls_a[ci], id, iid, ppv);
}

static void test_proxy(int wide)
{
    const char *nm = wide ? "CreateStdAccessibleProxyW" : "CreateStdAccessibleProxyA";
    HWND btn, edit;
    void *ppv;
    HRESULT hr;
    int ci;
    LONG id;
    char list[256];
    HINSTANCE inst;

    if (wide ? !p_ProxyW : !p_ProxyA) return;
    if (skip(nm)) return;

    inst = GetModuleHandleA(NULL);
    btn = CreateWindowExA(0, "BUTTON", "T", WS_POPUP, 0, 0, 10, 10, NULL, NULL, inst, NULL);
    edit = CreateWindowExA(0, "EDIT", "", WS_POPUP, 0, 0, 10, 10, NULL, NULL, inst, NULL);
    if (!btn || !edit) {
        printf("%s: test windows: not created, error %lu\n", nm, err());
        return;
    }

    /* Class name: every test class with a button window, the usual id and IAccessible. */
    for (ci = 0; ci < 10; ci++) {
        ppv = NULL;
        SetLastError(0xdeadbeef);
        hr = proxy_call(wide, btn, ci, OBJID_CLIENT, (REFIID)&iid_accessible, &ppv);
        if (hr == S_OK && ppv)
            printf("%s: hwnd BUTTON, class index %d, OBJID_CLIENT, IAccessible: 0x%08lx, pointer valid, release count %lu, error %lu\n",
                   nm, ci, (unsigned long)hr, release_count(ppv), (hr == S_OK ? 0UL : err()));
        else
            printf("%s: hwnd BUTTON, class index %d, OBJID_CLIENT, IAccessible: 0x%08lx, pointer %s, error %lu\n",
                   nm, ci, (unsigned long)hr, ppv ? "set" : "NULL", (hr == S_OK ? 0UL : err()));
    }

    /* Window class of the handle differs from the class name given. */
    ppv = NULL;
    SetLastError(0xdeadbeef);
    hr = proxy_call(wide, edit, 0, OBJID_CLIENT, (REFIID)&iid_accessible, &ppv);
    printf("%s: hwnd EDIT, class name BUTTON, OBJID_CLIENT, IAccessible: 0x%08lx, pointer %s, error %lu\n",
           nm, (unsigned long)hr, ppv ? "set" : "NULL", (hr == S_OK ? 0UL : err()));
    if (ppv) release_count(ppv);

    /* Handle that is not a window. */
    ppv = NULL;
    SetLastError(0xdeadbeef);
    hr = proxy_call(wide, (HWND)0x12345, 0, OBJID_CLIENT, (REFIID)&iid_accessible, &ppv);
    printf("%s: invalid hwnd 0x12345, OBJID_CLIENT, IAccessible: 0x%08lx, pointer %s, error %lu\n",
           nm, (unsigned long)hr, ppv ? "set" : "NULL", (hr == S_OK ? 0UL : err()));
    if (ppv) release_count(ppv);

    /* Object identifiers: print the values whose result is not S_OK. */
    list[0] = 0;
    for (id = -20; id <= 2; id++) {
        ppv = NULL;
        hr = proxy_call(wide, btn, 0, id, (REFIID)&iid_accessible, &ppv);
        if (hr == S_OK && ppv) release_count(ppv);
        else if (hr != S_OK) {
            char t[40];
            sprintf(t, "%s%ld=0x%08lx", list[0] ? ", " : "", (long)id, (unsigned long)hr);
            strcat(list, t);
        }
    }
    printf("%s: idObject values with a result other than S_OK (id=HRESULT): %s\n", nm, list[0] ? list : "none");

    /* Interface identifiers. */
    ppv = NULL;
    SetLastError(0xdeadbeef);
    hr = proxy_call(wide, btn, 0, OBJID_CLIENT, (REFIID)&iid_dispatch, &ppv);
    printf("%s: IDispatch: 0x%08lx, pointer %s, error %lu\n", nm, (unsigned long)hr, ppv ? "set" : "NULL", (hr == S_OK ? 0UL : err()));
    if (hr == S_OK && ppv) release_count(ppv);

    ppv = NULL;
    SetLastError(0xdeadbeef);
    hr = proxy_call(wide, btn, 0, OBJID_CLIENT, (REFIID)&iid_enumvariant, &ppv);
    printf("%s: IEnumVARIANT: 0x%08lx, pointer %s, error %lu\n", nm, (unsigned long)hr, ppv ? "set" : "NULL", (hr == S_OK ? 0UL : err()));
    if (hr == S_OK && ppv) release_count(ppv);

    ppv = NULL;
    SetLastError(0xdeadbeef);
    hr = proxy_call(wide, btn, 0, OBJID_CLIENT, (REFIID)&iid_unknown, &ppv);
    printf("%s: IUnknown: 0x%08lx, pointer %s, error %lu\n", nm, (unsigned long)hr, ppv ? "set" : "NULL", (hr == S_OK ? 0UL : err()));
    if (hr == S_OK && ppv) release_count(ppv);

    ppv = NULL;
    SetLastError(0xdeadbeef);
    hr = proxy_call(wide, btn, 0, OBJID_CLIENT, (REFIID)&iid_bogus, &ppv);
    printf("%s: unsupported interface: 0x%08lx, pointer %s, error %lu\n", nm, (unsigned long)hr,
           ppv ? "set" : "NULL", (hr == S_OK ? 0UL : err()));

    /* Output pointer after a failure. */
    ppv = (void *)0x55;
    SetLastError(0xdeadbeef);
    hr = proxy_call(wide, btn, 0, OBJID_CLIENT, (REFIID)&iid_bogus, &ppv);
    printf("%s: output pointer after failure: %s, error %lu\n", nm,
           ppv == (void *)0x55 ? "unchanged" : (ppv == NULL ? "NULL" : "changed"), err());

    /* Object 0 (window) with IUnknown. */
    ppv = NULL;
    SetLastError(0xdeadbeef);
    hr = proxy_call(wide, btn, 0, OBJID_WINDOW, (REFIID)&iid_unknown, &ppv);
    printf("%s: OBJID_WINDOW with IUnknown: 0x%08lx, pointer %s, error %lu\n", nm, (unsigned long)hr,
           ppv ? "set" : "NULL", (hr == S_OK ? 0UL : err()));
    if (hr == S_OK && ppv) release_count(ppv);

    ppv = NULL;
    SetLastError(0xdeadbeef);
    hr = proxy_call(wide, NULL, 0, OBJID_CLIENT, (REFIID)&iid_accessible, &ppv);
    printf("%s: NULL hwnd: 0x%08lx, pointer %s, error %lu\n", nm, (unsigned long)hr, ppv ? "set" : "NULL", (hr == S_OK ? 0UL : err()));
    if (hr == S_OK && ppv) release_count(ppv);

    DestroyWindow(btn);
    DestroyWindow(edit);
}

/* Window procedure for the destroy test: asks IsWindowInDestroy while WM_DESTROY is handled. */
static LRESULT CALLBACK destroy_proc(HWND h, UINT m, WPARAM w, LPARAM l)
{
    if (m == WM_DESTROY && destroy_probe && p_IsWindowInDestroy) {
        SetLastError(0xdeadbeef);
        destroy_seen = p_IsWindowInDestroy(h) ? 1 : 0;
        destroy_err = destroy_seen == 1 ? 0UL : err();
    }
    return DefWindowProcA(h, m, w, l);
}

/* IsWindowInDestroy and GetWindowBand on live, destroyed and bogus windows. */
static void test_window(void)
{
    HINSTANCE inst = GetModuleHandleA(NULL);
    WNDCLASSEXA wc;
    HWND w, top, dead;
    BOOL r;
    DWORD band;
    int okclass;

    memset(&wc, 0, sizeof(wc));
    wc.cbSize = sizeof(wc);
    wc.lpfnWndProc = destroy_proc;
    wc.hInstance = inst;
    wc.lpszClassName = "R4MiscDestroyWnd";
    okclass = RegisterClassExA(&wc) != 0;
    if (!okclass) printf("IsWindowInDestroy: test class: not registered, error %lu\n", err());

    if (p_IsWindowInDestroy && !skip("IsWindowInDestroy") && okclass) {
        w = CreateWindowExA(0, "R4MiscDestroyWnd", "T", WS_POPUP, 0, 0, 10, 10, NULL, NULL, inst, NULL);
        if (!w) {
            printf("IsWindowInDestroy: test window: not created, error %lu\n", err());
        } else {
            SetLastError(0xdeadbeef);
            r = p_IsWindowInDestroy(w);
            printf("IsWindowInDestroy: live window: %s, error %lu\n", r ? "TRUE" : "FALSE", (r ? 0UL : err()));

            destroy_probe = 1;
            destroy_seen = -1;
            destroy_err = 0;
            DestroyWindow(w);
            destroy_probe = 0;
            printf("IsWindowInDestroy: inside WM_DESTROY: %s, error %lu\n",
                   destroy_seen == 1 ? "TRUE" : (destroy_seen == 0 ? "FALSE" : "not called"), destroy_err);

            SetLastError(0xdeadbeef);
            r = p_IsWindowInDestroy(w);
            printf("IsWindowInDestroy: destroyed handle: %s, error %lu\n", r ? "TRUE" : "FALSE", (r ? 0UL : err()));
        }

        SetLastError(0xdeadbeef);
        r = p_IsWindowInDestroy(NULL);
        printf("IsWindowInDestroy: NULL hwnd: %s, error %lu\n", r ? "TRUE" : "FALSE", (r ? 0UL : err()));

        SetLastError(0xdeadbeef);
        r = p_IsWindowInDestroy((HWND)0x12345);
        printf("IsWindowInDestroy: invalid hwnd 0x12345: %s, error %lu\n", r ? "TRUE" : "FALSE", (r ? 0UL : err()));
    }

    if (p_GetWindowBand && !skip("GetWindowBand") && okclass) {
        top = CreateWindowExA(0, "R4MiscDestroyWnd", "T", WS_POPUP, 0, 0, 10, 10, NULL, NULL, inst, NULL);
        dead = CreateWindowExA(0, "R4MiscDestroyWnd", "T", WS_POPUP, 0, 0, 10, 10, NULL, NULL, inst, NULL);
        if (!top || !dead) {
            printf("GetWindowBand: test windows: not created, error %lu\n", err());
        } else {
            DestroyWindow(dead);

            band = 0x55555555UL;
            SetLastError(0xdeadbeef);
            r = p_GetWindowBand(top, &band);
            printf("GetWindowBand: normal window: %s, error %lu, band written: %s\n", r ? "TRUE" : "FALSE", (r ? 0UL : err()),
                   band == 0x55555555UL ? "no" : "yes");

            DestroyWindow(top);
            top = CreateWindowExA(WS_EX_TOPMOST, "R4MiscDestroyWnd", "T", WS_POPUP, 0, 0, 10, 10, NULL, NULL, inst, NULL);
            if (top) {
                band = 0x55555555UL;
                SetLastError(0xdeadbeef);
                r = p_GetWindowBand(top, &band);
                printf("GetWindowBand: topmost window: %s, error %lu, band written: %s\n", r ? "TRUE" : "FALSE", (r ? 0UL : err()),
                       band == 0x55555555UL ? "no" : "yes");
                DestroyWindow(top);
            }

            band = 0x55555555UL;
            SetLastError(0xdeadbeef);
            r = p_GetWindowBand(dead, &band);
            printf("GetWindowBand: destroyed handle: %s, error %lu, band %s\n", r ? "TRUE" : "FALSE", (r ? 0UL : err()),
                   band == 0x55555555UL ? "unchanged" : "changed");

            SetLastError(0xdeadbeef);
            r = p_GetWindowBand((HWND)0x12345, &band);
            printf("GetWindowBand: invalid hwnd 0x12345: %s, error %lu, band %s\n", r ? "TRUE" : "FALSE", (r ? 0UL : err()),
                   band == 0x55555555UL ? "unchanged" : "changed");

            band = 0x55555555UL;
            SetLastError(0xdeadbeef);
            r = p_GetWindowBand(NULL, &band);
            printf("GetWindowBand: NULL hwnd: %s, error %lu, band %s\n", r ? "TRUE" : "FALSE", (r ? 0UL : err()),
                   band == 0x55555555UL ? "unchanged" : "changed");
        }
    }

    if (okclass) UnregisterClassA("R4MiscDestroyWnd", inst);
}

int main(void)
{
    HMODULE dbg, pdh, oac, usr;
    HANDLE h;
    BOOL init_ok;

    setvbuf(stdout, NULL, _IONBF, 0);

    dbg = LoadLibraryA("dbghelp.dll");
    pdh = LoadLibraryA("pdh.dll");
    oac = LoadLibraryA("oleacc.dll");
    usr = LoadLibraryA("user32.dll");

    p_SymInitialize = (t_SymInitialize)load(dbg, "SymInitialize");
    p_SymCleanup = (t_SymCleanup)load(dbg, "SymCleanup");
    p_SymFromName = (t_SymFromName)load(dbg, "SymFromName");
    p_SymFromNameW = (t_SymFromNameW)load(dbg, "SymFromNameW");
    p_SymFromAddr = (t_SymFromAddr)load(dbg, "SymFromAddr");
    p_SymNext = (t_SymNext)load(dbg, "SymNext");
    p_SymNextW = (t_SymNextW)load(dbg, "SymNextW");
    p_SymPrev = (t_SymPrev)load(dbg, "SymPrev");
    p_SymGetSymbolFile = (t_SymGetSymbolFile)load(dbg, "SymGetSymbolFile");
    p_SymGetSymbolFileW = (t_SymGetSymbolFileW)load(dbg, "SymGetSymbolFileW");
    p_PdhOpenQueryH = (t_PdhOpenQueryH)load(pdh, "PdhOpenQueryH");
    p_PdhCloseQuery = (t_PdhCloseQuery)load(pdh, "PdhCloseQuery");
    p_ProxyA = (t_ProxyA)load(oac, "CreateStdAccessibleProxyA");
    p_ProxyW = (t_ProxyW)load(oac, "CreateStdAccessibleProxyW");
    p_IsWindowInDestroy = (t_IsWindowInDestroy)load(usr, "IsWindowInDestroy");
    p_GetWindowBand = (t_GetWindowBand)load(usr, "GetWindowBand");

    /* Before SymInitialize: no process is registered for symbols. */
    test_uninit();
    test_symfile_a(NULL, "no process");
    test_symfile_w(NULL, "no process");

    h = GetCurrentProcess();
    init_ok = p_SymInitialize && p_SymCleanup ? p_SymInitialize(h, NULL, TRUE) : FALSE;
    if (init_ok) {
        test_sym_a(h);
        test_sym_w(h);
        test_symfile_a(h, "with process");
        test_symfile_w(h, "with process");
        p_SymCleanup(h);
    }

    test_pdh();
    test_proxy(0);
    test_proxy(1);
    test_window();

    return 0;
}
