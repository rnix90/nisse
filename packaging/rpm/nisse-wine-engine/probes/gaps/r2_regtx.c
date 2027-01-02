/* SPDX-License-Identifier: LGPL-2.1-or-later */
/*
 * Tests for RegOpenKeyTransacted[AW], RegCreateKeyTransacted[AW],
 * RegDeleteKeyTransacted[AW], RegDisablePredefinedCacheEx and
 * SaferGetLevelInformation. Every output line starts with the name of
 * the function it is about.
 */

#include <windows.h>
#include <stdio.h>
#include <string.h>
#include <ctype.h>

#define SENT ((HKEY)(ULONG_PTR)0x5a5a)
#define DSENT 0x55555555UL

typedef LSTATUS (WINAPI *open_a_fn)(HKEY, LPCSTR, DWORD, REGSAM, PHKEY, HANDLE, PVOID);
typedef LSTATUS (WINAPI *open_w_fn)(HKEY, LPCWSTR, DWORD, REGSAM, PHKEY, HANDLE, PVOID);
typedef LSTATUS (WINAPI *create_a_fn)(HKEY, LPCSTR, DWORD, LPSTR, DWORD, REGSAM,
                                      LPSECURITY_ATTRIBUTES, PHKEY, LPDWORD, HANDLE, PVOID);
typedef LSTATUS (WINAPI *create_w_fn)(HKEY, LPCWSTR, DWORD, LPWSTR, DWORD, REGSAM,
                                      LPSECURITY_ATTRIBUTES, PHKEY, LPDWORD, HANDLE, PVOID);
typedef LSTATUS (WINAPI *delete_a_fn)(HKEY, LPCSTR, REGSAM, DWORD, HANDLE, PVOID);
typedef LSTATUS (WINAPI *delete_w_fn)(HKEY, LPCWSTR, REGSAM, DWORD, HANDLE, PVOID);
typedef LSTATUS (WINAPI *nocache_fn)(void);
typedef HANDLE (WINAPI *createtx_fn)(LPSECURITY_ATTRIBUTES, LPGUID, DWORD, DWORD, DWORD, DWORD, LPWSTR);
typedef BOOL (WINAPI *committx_fn)(HANDLE);
typedef BOOL (WINAPI *safercreate_fn)(DWORD, DWORD, DWORD, void **, LPVOID);
typedef BOOL (WINAPI *saferget_fn)(void *, DWORD, LPVOID, DWORD, LPDWORD);
typedef BOOL (WINAPI *saferclose_fn)(void *);

static open_a_fn p_open_a;
static open_w_fn p_open_w;
static create_a_fn p_create_a;
static create_w_fn p_create_w;
static delete_a_fn p_delete_a;
static delete_w_fn p_delete_w;
static nocache_fn p_nocache;
static createtx_fn p_createtx;
static committx_fn p_committx;
static safercreate_fn p_safer_create;
static saferget_fn p_safer_get;
static saferclose_fn p_safer_close;

static char msg[2048];
static char rootbuf[64];
static char rbuf[8][192];
static unsigned rslot;

/* Path under HKEY_CURRENT_USER: this process root plus the suffix. */
static const char *rp(const char *suffix)
{
    char *b = rbuf[rslot++ & 7];
    sprintf(b, "%s%s", rootbuf, suffix);
    return b;
}

/* Same as rp, in upper case (key names are not case sensitive). */
static const char *rp_upper(const char *suffix)
{
    char *b = (char *)rp(suffix);
    char *c;
    for (c = b; *c; c++)
        *c = (char)toupper((unsigned char)*c);
    return b;
}
static wchar_t wbuf[512];
static wchar_t wcls[64];
static char acls[64];

/* Print one line: the function name, a colon, then the text. */
#define PR(fn, ...) do { sprintf(msg, __VA_ARGS__); printf("%s: %s\n", (fn), msg); } while (0)

static void out(const char *fn, const char *text)
{
    printf("%s: %s\n", fn, text);
}

/* Append " bit:result" to a list of results. */
static void add_item(char *list, size_t cap, unsigned long bit, unsigned long r)
{
    char tmp[48];
    sprintf(tmp, " %lu:%lu", bit, r);
    strncat(list, tmp, cap - strlen(list) - 1);
}

static void load(void)
{
    sprintf(rootbuf, "Software\\R2_REGTX_%lu", (unsigned long)GetCurrentProcessId());
    HMODULE adv = LoadLibraryA("advapi32.dll");
    HMODULE ktm = LoadLibraryA("ktmw32.dll");

    p_open_a = (open_a_fn)GetProcAddress(adv, "RegOpenKeyTransactedA");
    p_open_w = (open_w_fn)GetProcAddress(adv, "RegOpenKeyTransactedW");
    p_create_a = (create_a_fn)GetProcAddress(adv, "RegCreateKeyTransactedA");
    p_create_w = (create_w_fn)GetProcAddress(adv, "RegCreateKeyTransactedW");
    p_delete_a = (delete_a_fn)GetProcAddress(adv, "RegDeleteKeyTransactedA");
    p_delete_w = (delete_w_fn)GetProcAddress(adv, "RegDeleteKeyTransactedW");
    p_nocache = (nocache_fn)GetProcAddress(adv, "RegDisablePredefinedCacheEx");
    p_safer_create = (safercreate_fn)GetProcAddress(adv, "SaferCreateLevel");
    p_safer_get = (saferget_fn)GetProcAddress(adv, "SaferGetLevelInformation");
    p_safer_close = (saferclose_fn)GetProcAddress(adv, "SaferCloseLevel");
    p_createtx = ktm ? (createtx_fn)GetProcAddress(ktm, "CreateTransaction") : NULL;
    p_committx = ktm ? (committx_fn)GetProcAddress(ktm, "CommitTransaction") : NULL;
}

/* Convert an ASCII path to wide text in a static buffer; NULL stays NULL. */
static LPCWSTR wide(const char *s)
{
    if (!s)
        return NULL;
    MultiByteToWideChar(CP_ACP, 0, s, -1, wbuf, 512);
    return wbuf;
}

/* 1 if the key exists, checked with plain (non-transacted) calls. */
static int exists(const char *path)
{
    HKEY h;
    if (RegOpenKeyExA(HKEY_CURRENT_USER, path, 0, KEY_READ, &h) != ERROR_SUCCESS)
        return 0;
    RegCloseKey(h);
    return 1;
}

static void mk(const char *path)
{
    HKEY h;
    if (RegCreateKeyExA(HKEY_CURRENT_USER, path, 0, NULL, 0, KEY_ALL_ACCESS, NULL, &h, NULL) == ERROR_SUCCESS)
        RegCloseKey(h);
}

static void wipe(void)
{
    RegDeleteTreeA(HKEY_CURRENT_USER, rootbuf);
}

static const char *hstate(HKEY before, HKEY now, LSTATUS r)
{
    if (now == before)
        return "unchanged";
    if (now == NULL)
        return "NULL";
    return r == ERROR_SUCCESS ? "valid" : "set after failure";
}

static HANDLE new_tx(void)
{
    return p_createtx(NULL, NULL, 0, 0, 0, 0, NULL);
}

static void close_tx(HANDLE t)
{
    if (t && t != INVALID_HANDLE_VALUE)
        CloseHandle(t);
}

static LSTATUS call_open(int ansi, HKEY base, const char *path, DWORD opt, REGSAM sam,
                         HKEY *res, HANDLE t, PVOID ext)
{
    if (ansi)
        return p_open_a(base, path, opt, sam, res, t, ext);
    return p_open_w(base, wide(path), opt, sam, res, t, ext);
}

static LSTATUS call_create(int ansi, HKEY base, const char *path, DWORD reserved, const char *cls,
                           DWORD opt, REGSAM sam, DWORD *disp, HKEY *res, HANDLE t, PVOID ext)
{
    if (cls) {
        strcpy(acls, cls);
        MultiByteToWideChar(CP_ACP, 0, cls, -1, wcls, 64);
    }
    if (ansi)
        return p_create_a(base, path, reserved, cls ? acls : NULL, opt, sam, NULL, res, disp, t, ext);
    return p_create_w(base, wide(path), reserved, cls ? wcls : NULL, opt, sam, NULL, res, disp, t, ext);
}

static LSTATUS call_delete(int ansi, HKEY base, const char *path, REGSAM sam, DWORD reserved,
                           HANDLE t, PVOID ext)
{
    if (ansi)
        return p_delete_a(base, path, sam, reserved, t, ext);
    return p_delete_w(base, wide(path), sam, reserved, t, ext);
}

static void open_case(int ansi, const char *label, HKEY base, const char *path, DWORD opt,
                      REGSAM sam, HANDLE t, PVOID ext)
{
    const char *fn = ansi ? "RegOpenKeyTransactedA" : "RegOpenKeyTransactedW";
    HKEY res = SENT;
    LSTATUS r = call_open(ansi, base, path, opt, sam, &res, t, ext);

    PR(fn, "%s: result %lu, handle %s", label, (unsigned long)r, hstate(SENT, res, r));
    if (res != SENT && res != NULL && res != HKEY_CURRENT_USER)
        RegCloseKey(res);
}

static void create_case(int ansi, const char *label, HKEY base, const char *path, DWORD reserved,
                        const char *cls, DWORD opt, REGSAM sam, PVOID ext, HANDLE t, int commit,
                        const char *check)
{
    const char *fn = ansi ? "RegCreateKeyTransactedA" : "RegCreateKeyTransactedW";
    HKEY res = SENT;
    DWORD disp = DSENT;
    char d[32];
    const char *hs;
    LSTATUS r = call_create(ansi, base, path, reserved, cls, opt, sam, &disp, &res, t, ext);

    if (disp == DSENT)
        strcpy(d, "unchanged");
    else
        sprintf(d, "%lu", (unsigned long)disp);
    hs = hstate(SENT, res, r);
    if (res != SENT && res != NULL && res != HKEY_CURRENT_USER)
        RegCloseKey(res);
    if (commit)
        p_committx(t);
    if (check)
        PR(fn, "%s: result %lu, handle %s, disposition %s, key at end %s", label, (unsigned long)r,
           hs, d, exists(check) ? "yes" : "no");
    else
        PR(fn, "%s: result %lu, handle %s, disposition %s", label, (unsigned long)r, hs, d);
}

static void delete_case(int ansi, const char *label, HKEY base, const char *path, REGSAM sam,
                        DWORD reserved, PVOID ext, HANDLE t, int commit, const char *check)
{
    const char *fn = ansi ? "RegDeleteKeyTransactedA" : "RegDeleteKeyTransactedW";
    LSTATUS r = call_delete(ansi, base, path, sam, reserved, t, ext);

    if (commit)
        p_committx(t);
    if (check)
        PR(fn, "%s: result %lu, key at end %s", label, (unsigned long)r, exists(check) ? "yes" : "no");
    else
        PR(fn, "%s: result %lu", label, (unsigned long)r);
}

static void test_open(int ansi)
{
    const char *fn = ansi ? "RegOpenKeyTransactedA" : "RegOpenKeyTransactedW";
    HKEY hk = HKEY_CURRENT_USER;
    HANDLE t, ev, ct;
    LSTATUS first = 0;
    DWORD i;
    char list[512] = "";

    if (ansi ? !p_open_a : !p_open_w) {
        out(fn, "missing");
        return;
    }
    if (!p_createtx || !p_committx) {
        out(fn, "missing CreateTransaction or CommitTransaction");
        return;
    }
    wipe();
    mk(rp("\\open"));
    t = new_tx();
    if (t == INVALID_HANDLE_VALUE) {
        out(fn, "CreateTransaction failed");
        return;
    }

    open_case(ansi, "existing subkey, valid transaction, KEY_READ", hk, rp("\\open"), 0, KEY_READ, t, NULL);
    open_case(ansi, "missing subkey", hk, rp("\\nope"), 0, KEY_READ, t, NULL);
    open_case(ansi, "missing subkey, several levels deep", hk, rp("\\nope\\deeper\\deepest"), 0, KEY_READ, t, NULL);
    open_case(ansi, "name NULL on HKEY_CURRENT_USER", hk, NULL, 0, KEY_READ, t, NULL);
    open_case(ansi, "name empty on HKEY_CURRENT_USER", hk, "", 0, KEY_READ, t, NULL);
    open_case(ansi, "name in upper case, existing key", hk, rp_upper("\\OPEN"), 0, KEY_READ, t, NULL);
    open_case(ansi, "ulOptions 1", hk, rp("\\open"), 1, KEY_READ, t, NULL);
    open_case(ansi, "ulOptions 0xffffffff", hk, rp("\\open"), 0xffffffffUL, KEY_READ, t, NULL);
    open_case(ansi, "pExtendedParameter not NULL", hk, rp("\\open"), 0, KEY_READ, t, (PVOID)(ULONG_PTR)1);
    open_case(ansi, "samDesired 0", hk, rp("\\open"), 0, 0, t, NULL);
    open_case(ansi, "samDesired KEY_ALL_ACCESS", hk, rp("\\open"), 0, KEY_ALL_ACCESS, t, NULL);
    open_case(ansi, "samDesired KEY_WRITE on existing key", hk, rp("\\open"), 0, KEY_WRITE, t, NULL);
    open_case(ansi, "hTransaction NULL", hk, rp("\\open"), 0, KEY_READ, NULL, NULL);
    open_case(ansi, "hTransaction INVALID_HANDLE_VALUE", hk, rp("\\open"), 0, KEY_READ, INVALID_HANDLE_VALUE, NULL);
    ev = CreateEventA(NULL, TRUE, FALSE, NULL);
    open_case(ansi, "hTransaction is an event handle", hk, rp("\\open"), 0, KEY_READ, ev, NULL);
    CloseHandle(ev);
    ct = new_tx();
    p_committx(ct);
    open_case(ansi, "hTransaction already committed", hk, rp("\\open"), 0, KEY_READ, ct, NULL);
    close_tx(ct);
    open_case(ansi, "hKey NULL", NULL, rp("\\open"), 0, KEY_READ, t, NULL);
    open_case(ansi, "hKey invalid value", (HKEY)(ULONG_PTR)0x1234, rp("\\open"), 0, KEY_READ, t, NULL);

    if (!ansi) {
    /* Every single ulOptions bit: print only the bits whose result differs from bit 0. */
    for (i = 0; i < 32; i++) {
        HKEY res = SENT;
        LSTATUS r = call_open(ansi, hk, rp("\\open"), 1UL << i, KEY_READ, &res, t, NULL);

        if (res != SENT && res != NULL && r == ERROR_SUCCESS)
            RegCloseKey(res);
        if (i == 0)
            first = r;
        else if (r != first)
            add_item(list, sizeof list, i, r);
    }
    PR(fn, "ulOptions bits 1 to 31 that differ from bit 0 (bit:result):%s; bit 0 result %lu", list,
       (unsigned long)first);
    }

    p_committx(t);
    close_tx(t);
}

static void test_create(int ansi)
{
    const char *fn = ansi ? "RegCreateKeyTransactedA" : "RegCreateKeyTransactedW";
    HKEY hk = HKEY_CURRENT_USER;
    HANDLE t, ev, ct;
    char path[128];
    LSTATUS ref, r;
    DWORD i, disp;
    HKEY res;
    char list[512] = "";

    if (ansi ? !p_create_a : !p_create_w) {
        out(fn, "missing");
        return;
    }
    if (!p_createtx || !p_committx) {
        out(fn, "missing CreateTransaction or CommitTransaction");
        return;
    }
    wipe();

    t = new_tx();
    create_case(ansi, "new multi-level key, valid transaction, KEY_ALL_ACCESS", hk,
                rp("\\create\\sub\\leaf"), 0, NULL, 0, KEY_ALL_ACCESS, NULL, t, 1,
                rp("\\create\\sub\\leaf"));
    close_tx(t);

    t = new_tx();
    create_case(ansi, "existing key, valid transaction", hk, rp("\\create\\sub\\leaf"), 0, NULL,
                0, KEY_READ, NULL, t, 1, NULL);
    close_tx(t);

    t = new_tx();
    create_case(ansi, "name empty on HKEY_CURRENT_USER", hk, "", 0, NULL, 0, KEY_READ, NULL, t, 1, NULL);
    close_tx(t);

    t = new_tx();
    create_case(ansi, "Reserved 1", hk, rp("\\create\\res1"), 1, NULL, 0, KEY_ALL_ACCESS, NULL, t, 1,
                rp("\\create\\res1"));
    close_tx(t);

    t = new_tx();
    create_case(ansi, "lpClass given as cls", hk, rp("\\create\\cls"), 0, "cls", 0, KEY_ALL_ACCESS,
                NULL, t, 1, rp("\\create\\cls"));
    close_tx(t);

    t = new_tx();
    create_case(ansi, "pExtendedParameter not NULL", hk, rp("\\create\\ext"), 0, NULL, 0,
                KEY_ALL_ACCESS, (PVOID)(ULONG_PTR)1, t, 1, rp("\\create\\ext"));
    close_tx(t);

    t = new_tx();
    create_case(ansi, "samDesired 0", hk, rp("\\create\\sam0"), 0, NULL, 0, 0, NULL, t, 1,
                rp("\\create\\sam0"));
    close_tx(t);

    t = new_tx();
    create_case(ansi, "samDesired KEY_READ", hk, rp("\\create\\samread"), 0, NULL, 0, KEY_READ, NULL,
                t, 1, rp("\\create\\samread"));
    close_tx(t);

    t = new_tx();
    create_case(ansi, "dwOptions 1 (REG_OPTION_VOLATILE)", hk, rp("\\create\\volatile"), 0, NULL, 1,
                KEY_ALL_ACCESS, NULL, t, 1, rp("\\create\\volatile"));
    close_tx(t);

    if (!ansi) {
    /* Reference result for the dwOptions and samDesired bit loops below. */
    t = new_tx();
    ref = call_create(ansi, hk, rp("\\create\\optref"), 0, NULL, 0, KEY_ALL_ACCESS, &disp, &res, t, NULL);
    if (res != SENT && res != NULL && ref == ERROR_SUCCESS)
        RegCloseKey(res);
    p_committx(t);
    close_tx(t);

    /* Every single dwOptions bit except 0x2 (CREATE_LINK) and 0x4 (BACKUP_RESTORE), which are not tried. */
    list[0] = 0;
    for (i = 0; i < 32; i++) {
        if (i == 1 || i == 2)
            continue;
        sprintf(path, rp("\\create\\opt%lu"), (unsigned long)i);
        t = new_tx();
        disp = DSENT;
        res = SENT;
        r = call_create(ansi, hk, path, 0, NULL, 1UL << i, KEY_ALL_ACCESS, &disp, &res, t, NULL);
        if (res != SENT && res != NULL && r == ERROR_SUCCESS)
            RegCloseKey(res);
        p_committx(t);
        close_tx(t);
        if (r != ref)
            add_item(list, sizeof list, i, r);
    }
    PR(fn, "dwOptions bits except 1 and 2 that differ from dwOptions 0 (bit:result):%s; dwOptions 0 result %lu",
       list, (unsigned long)ref);

    /* Every single samDesired bit: print only the bits whose result differs from samDesired 0. */
    list[0] = 0;
    t = new_tx();
    ref = call_create(ansi, hk, rp("\\create\\samref"), 0, NULL, 0, 0, &disp, &res, t, NULL);
    if (res != SENT && res != NULL && ref == ERROR_SUCCESS)
        RegCloseKey(res);
    p_committx(t);
    close_tx(t);
    for (i = 0; i < 32; i++) {
        sprintf(path, rp("\\create\\sam%lu"), (unsigned long)i);
        t = new_tx();
        disp = DSENT;
        res = SENT;
        r = call_create(ansi, hk, path, 0, NULL, 0, 1UL << i, &disp, &res, t, NULL);
        if (res != SENT && res != NULL && r == ERROR_SUCCESS)
            RegCloseKey(res);
        p_committx(t);
        close_tx(t);
        if (r != ref)
            add_item(list, sizeof list, i, r);
    }
    PR(fn, "samDesired bits that differ from samDesired 0 (bit:result):%s; samDesired 0 result %lu",
       list, (unsigned long)ref);
    }

    if (!ansi) {
    /* Transaction handles that are not usable. The key must not appear. */
    create_case(ansi, "hTransaction NULL", hk, rp("\\create\\txnnull"), 0, NULL, 0, KEY_ALL_ACCESS,
                NULL, NULL, 0, rp("\\create\\txnnull"));
    create_case(ansi, "hTransaction INVALID_HANDLE_VALUE", hk, rp("\\create\\txninv"), 0, NULL, 0,
                KEY_ALL_ACCESS, NULL, INVALID_HANDLE_VALUE, 0, rp("\\create\\txninv"));
    ev = CreateEventA(NULL, TRUE, FALSE, NULL);
    create_case(ansi, "hTransaction is an event handle", hk, rp("\\create\\txnev"), 0, NULL, 0,
                KEY_ALL_ACCESS, NULL, ev, 0, rp("\\create\\txnev"));
    CloseHandle(ev);
    ct = new_tx();
    p_committx(ct);
    create_case(ansi, "hTransaction already committed", hk, rp("\\create\\txncommitted"), 0, NULL, 0,
                KEY_ALL_ACCESS, NULL, ct, 0, rp("\\create\\txncommitted"));
    close_tx(ct);

    /* Invalid hKey values. */
    t = new_tx();
    create_case(ansi, "hKey NULL", NULL, rp("\\create\\basenull"), 0, NULL, 0, KEY_ALL_ACCESS, NULL,
                t, 1, rp("\\create\\basenull"));
    close_tx(t);
    t = new_tx();
    create_case(ansi, "hKey invalid value", (HKEY)(ULONG_PTR)0x1234, rp("\\create\\basebogus"), 0,
                NULL, 0, KEY_ALL_ACCESS, NULL, t, 1, rp("\\create\\basebogus"));
    close_tx(t);
    }
}

static void test_delete(int ansi)
{
    const char *fn = ansi ? "RegDeleteKeyTransactedA" : "RegDeleteKeyTransactedW";
    HKEY hk = HKEY_CURRENT_USER;
    HANDLE t, ev, ct;
    LSTATUS ref, r;
    DWORD i;
    char path[128];
    char list[512] = "";

    if (ansi ? !p_delete_a : !p_delete_w) {
        out(fn, "missing");
        return;
    }
    if (!p_createtx || !p_committx) {
        out(fn, "missing CreateTransaction or CommitTransaction");
        return;
    }
    wipe();

    mk(rp("\\del\\leaf"));
    t = new_tx();
    delete_case(ansi, "existing key without subkeys, valid transaction, samDesired 0", hk,
                rp("\\del\\leaf"), 0, 0, NULL, t, 1, rp("\\del\\leaf"));
    close_tx(t);

    mk(rp("\\del\\tree\\child"));
    t = new_tx();
    delete_case(ansi, "key that still has a subkey", hk, rp("\\del\\tree"), 0, 0, NULL, t, 1,
                rp("\\del\\tree"));
    close_tx(t);

    t = new_tx();
    delete_case(ansi, "missing key", hk, rp("\\del\\nope"), 0, 0, NULL, t, 1, NULL);
    close_tx(t);

    t = new_tx();
    delete_case(ansi, "name empty on HKEY_CURRENT_USER", hk, "", 0, 0, NULL, t, 1, NULL);
    close_tx(t);

    mk(rp("\\del\\res"));
    t = new_tx();
    delete_case(ansi, "Reserved 1", hk, rp("\\del\\res"), 0, 1, NULL, t, 1, rp("\\del\\res"));
    close_tx(t);

    mk(rp("\\del\\ext"));
    t = new_tx();
    delete_case(ansi, "pExtendedParameter not NULL", hk, rp("\\del\\ext"), 0, 0,
                (PVOID)(ULONG_PTR)1, t, 1, rp("\\del\\ext"));
    close_tx(t);

    mk(rp("\\del\\wow64a"));
    t = new_tx();
    delete_case(ansi, "samDesired KEY_WOW64_64KEY", hk, rp("\\del\\wow64a"), KEY_WOW64_64KEY, 0, NULL,
                t, 1, rp("\\del\\wow64a"));
    close_tx(t);

    mk(rp("\\del\\wow32a"));
    t = new_tx();
    delete_case(ansi, "samDesired KEY_WOW64_32KEY", hk, rp("\\del\\wow32a"), KEY_WOW64_32KEY, 0, NULL,
                t, 1, rp("\\del\\wow32a"));
    close_tx(t);

    mk(rp("\\del\\wowboth"));
    t = new_tx();
    delete_case(ansi, "samDesired both KEY_WOW64 flags", hk, rp("\\del\\wowboth"),
                KEY_WOW64_32KEY | KEY_WOW64_64KEY, 0, NULL, t, 1, rp("\\del\\wowboth"));
    close_tx(t);

    mk(rp("\\del\\samread"));
    t = new_tx();
    delete_case(ansi, "samDesired KEY_READ", hk, rp("\\del\\samread"), KEY_READ, 0, NULL, t, 1,
                rp("\\del\\samread"));
    close_tx(t);

    if (!ansi) {
    /* Invalid transaction handles: the key must still exist afterwards. */
    mk(rp("\\del\\txnnull"));
    delete_case(ansi, "hTransaction NULL", hk, rp("\\del\\txnnull"), 0, 0, NULL, NULL, 0,
                rp("\\del\\txnnull"));
    mk(rp("\\del\\txninv"));
    delete_case(ansi, "hTransaction INVALID_HANDLE_VALUE", hk, rp("\\del\\txninv"), 0, 0, NULL,
                INVALID_HANDLE_VALUE, 0, rp("\\del\\txninv"));
    mk(rp("\\del\\txnev"));
    ev = CreateEventA(NULL, TRUE, FALSE, NULL);
    delete_case(ansi, "hTransaction is an event handle", hk, rp("\\del\\txnev"), 0, 0, NULL, ev, 0,
                rp("\\del\\txnev"));
    CloseHandle(ev);
    mk(rp("\\del\\txncommitted"));
    ct = new_tx();
    p_committx(ct);
    delete_case(ansi, "hTransaction already committed", hk, rp("\\del\\txncommitted"), 0, 0, NULL, ct, 0,
                rp("\\del\\txncommitted"));
    close_tx(ct);

    /* Invalid hKey values: the key must still exist afterwards. */
    mk(rp("\\del\\basenull"));
    t = new_tx();
    delete_case(ansi, "hKey NULL", NULL, rp("\\del\\basenull"), 0, 0, NULL, t, 1, rp("\\del\\basenull"));
    close_tx(t);
    mk(rp("\\del\\basebogus"));
    t = new_tx();
    delete_case(ansi, "hKey invalid value", (HKEY)(ULONG_PTR)0x1234, rp("\\del\\basebogus"), 0, 0, NULL,
                t, 1, rp("\\del\\basebogus"));
    close_tx(t);

    /* Every single samDesired bit: print only the bits whose result differs from samDesired 0. */
    list[0] = 0;
    mk(rp("\\del\\samref"));
    t = new_tx();
    ref = call_delete(ansi, hk, rp("\\del\\samref"), 0, 0, t, NULL);
    p_committx(t);
    close_tx(t);
    for (i = 0; i < 32; i++) {
        sprintf(path, rp("\\del\\sam%lu"), (unsigned long)i);
        mk(path);
        t = new_tx();
        r = call_delete(ansi, hk, path, 1UL << i, 0, t, NULL);
        p_committx(t);
        close_tx(t);
        if (r != ref)
            add_item(list, sizeof list, i, r);
    }
    PR(fn, "samDesired bits that differ from samDesired 0 (bit:result):%s; samDesired 0 result %lu",
       list, (unsigned long)ref);
    }
}

static void test_safer(void)
{
    static const struct {
        DWORD scope;
        DWORD level;
        const char *name;
    } lv[] = {
        {2, 0x20000, "user normal"},
        {1, 0x40000, "machine fully trusted"},
    };
    const char *fn = "SaferGetLevelInformation";
    size_t n;

    if (!p_safer_get) {
        out(fn, "missing");
        return;
    }
    if (!p_safer_create || !p_safer_close) {
        out(fn, "missing SaferCreateLevel or SaferCloseLevel, no level handles");
        return;
    }

    for (n = 0; n < sizeof lv / sizeof lv[0]; n++) {
        void *h = NULL;
        BOOL ok;
        DWORD ty, err;
        char fails[512] = "";
        char oks[512] = "";
        char vals[512] = "";

        SetLastError(0xdeadbeef);
        ok = p_safer_create(lv[n].scope, lv[n].level, 1, &h, NULL);
        err = GetLastError();
        if (!ok) {
            PR(fn, "%s: level handle not created, error %lu", lv[n].name, (unsigned long)err);
            continue;
        }

        /* Every information class with a 1024 byte buffer. Print the values of classes 1 to 4,
           and lists of the other classes that fail and that succeed. */
        for (ty = 0; ty <= 20; ty++) {
            DWORD buf[256];
            DWORD outsz = 0;
            BOOL rr;
            size_t len;
            char tmp[80];

            memset(buf, 0, sizeof buf);
            SetLastError(0xdeadbeef);
            rr = p_safer_get(h, ty, buf, sizeof buf, &outsz);
            err = GetLastError();
            if (!rr) {
                sprintf(tmp, " %lu:%lu", (unsigned long)ty, (unsigned long)err);
                strncat(fails, tmp, sizeof fails - strlen(fails) - 1);
            } else if (ty == 1 || ty == 2) {
                sprintf(tmp, " %lu=%lu", (unsigned long)ty, (unsigned long)buf[0]);
                strncat(vals, tmp, sizeof vals - strlen(vals) - 1);
            } else if (ty == 3 || ty == 4) {
                len = wcslen((wchar_t *)buf);
                sprintf(tmp, " %lu=%s,%s", (unsigned long)ty, len ? "nonempty" : "empty",
                        outsz == (DWORD)((len + 1) * sizeof(wchar_t)) ? "size ok" : "size differs");
                strncat(vals, tmp, sizeof vals - strlen(vals) - 1);
            } else {
                sprintf(tmp, " %lu", (unsigned long)ty);
                strncat(oks, tmp, sizeof oks - strlen(oks) - 1);
            }
        }
        PR(fn, "%s: values:%s", lv[n].name, vals);
        PR(fn, "%s: classes that fail (class:error):%s", lv[n].name, fails);
        PR(fn, "%s: classes that succeed:%s", lv[n].name, oks);

        /* Buffer sizes for class 1 (a DWORD): too small, exact, and a NULL buffer. */
        if (n == 0) {
            static const DWORD sizes[] = {0, 1, 3, 4, 8};
            char sz[256] = "";
            size_t k;

            for (k = 0; k < sizeof sizes / sizeof sizes[0]; k++) {
                DWORD buf[4];
                DWORD outsz = 0xdddddddd;
                BOOL rr;
                char tmp[64];

                memset(buf, 0, sizeof buf);
                SetLastError(0xdeadbeef);
                rr = p_safer_get(h, 1, buf, sizes[k], &outsz);
                err = GetLastError();
                if (rr)
                    sprintf(tmp, " %lu:TRUE/%lu", (unsigned long)sizes[k], (unsigned long)outsz);
                else
                    sprintf(tmp, " %lu:FALSE/%lu/%lu", (unsigned long)sizes[k], (unsigned long)err,
                            (unsigned long)outsz);
                strncat(sz, tmp, sizeof sz - strlen(sz) - 1);
            }
            {
                DWORD outsz = 0xdddddddd;
                BOOL rr;
                char tmp[64];

                SetLastError(0xdeadbeef);
                rr = p_safer_get(h, 1, NULL, 0, &outsz);
                err = GetLastError();
                if (rr)
                    sprintf(tmp, " null:TRUE/%lu", (unsigned long)outsz);
                else
                    sprintf(tmp, " null:FALSE/%lu/%lu", (unsigned long)err, (unsigned long)outsz);
                strncat(sz, tmp, sizeof sz - strlen(sz) - 1);
            }
            PR(fn, "%s: class 1 by buffer size (size:result/error/out size, error only on FALSE):%s", lv[n].name, sz);
        }
        p_safer_close(h);
    }
}

static void test_nocache(void)
{
    const char *fn = "RegDisablePredefinedCacheEx";
    LSTATUS r1, r2;
    HKEY h;
    LSTATUS rc, ro, rd;

    if (!p_nocache) {
        out(fn, "missing");
        return;
    }
    r1 = p_nocache();
    r2 = p_nocache();
    PR(fn, "first call result %lu, second call result %lu", (unsigned long)r1, (unsigned long)r2);

    /* Predefined HKEY_CURRENT_USER must still work afterwards. */
    rc = RegCreateKeyExA(HKEY_CURRENT_USER, rp("\\nocache"), 0, NULL, 0, KEY_ALL_ACCESS, NULL, &h, NULL);
    if (rc == ERROR_SUCCESS)
        RegCloseKey(h);
    ro = RegOpenKeyExA(HKEY_CURRENT_USER, rp("\\nocache"), 0, KEY_READ, &h);
    if (ro == ERROR_SUCCESS)
        RegCloseKey(h);
    rd = RegDeleteKeyA(HKEY_CURRENT_USER, rp("\\nocache"));
    PR(fn, "after the call, create %lu, open %lu, delete %lu", (unsigned long)rc,
       (unsigned long)ro, (unsigned long)rd);
}

int main(void)
{
    setbuf(stdout, NULL);
    load();
    test_open(0);
    test_open(1);
    test_create(0);
    test_create(1);
    test_delete(0);
    test_delete(1);
    test_safer();
    test_nocache();
    wipe();
    return 0;
}
