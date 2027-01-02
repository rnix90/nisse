/* SPDX-License-Identifier: LGPL-2.1-or-later */
/*
 * r2_wininet: InternetSetCookieEx2, InternetGetCookieEx2 and InternetFreeCookies
 * are called with many inputs; the other functions of the group are only
 * checked for presence. Cookies are made for http://gap-test.invalid/ and
 * http://gap-other.invalid/ and removed again before the end.
 */
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <stdio.h>
#include <string.h>

/* INTERNET_COOKIE2 as documented; own copy, so the test does not need wininet.h */
typedef struct
{
    LPWSTR pwszName;
    LPWSTR pwszValue;
    LPWSTR pwszDomain;
    LPWSTR pwszPath;
    DWORD dwFlags;
    FILETIME ftExpires;
    BOOL fExpiresSet;
} TEST_COOKIE2;

typedef DWORD (WINAPI *set_cookie_ex2_t)(LPCWSTR, const TEST_COOKIE2 *, LPCWSTR, DWORD, PDWORD);
typedef DWORD (WINAPI *get_cookie_ex2_t)(LPCWSTR, LPCWSTR, DWORD, TEST_COOKIE2 **, PDWORD);
typedef VOID (WINAPI *free_cookies_t)(TEST_COOKIE2 *, DWORD);

/* Cookie flag values as in Wine's include/wininet.h (public values) */
#define TEST_COOKIE_THIRD_PARTY      0x00000010
#define TEST_COOKIE_PROMPT_REQUIRED  0x00000020 /* opens a dialog: never set it */
#define TEST_COOKIE_EVALUATE_P3P     0x00000040
#define TEST_COOKIE_NON_SCRIPT       0x00001000
#define TEST_COOKIE_HTTPONLY         0x00002000

#define UNTOUCHED 0xdeadbeefUL

static WCHAR long_value[5001];

static void to_wide(const char *src, LPWSTR dst, int count)
{
    MultiByteToWideChar(CP_ACP, 0, src, -1, dst, count);
}

static FILETIME year_time(WORD year)
{
    SYSTEMTIME st;
    FILETIME ft;

    memset(&st, 0, sizeof(st));
    st.wYear = year;
    st.wMonth = 1;
    st.wDay = 1;
    SystemTimeToFileTime(&st, &ft);
    return ft;
}

static void init_cookie(TEST_COOKIE2 *c, LPWSTR name, LPWSTR value, DWORD flags)
{
    memset(c, 0, sizeof(*c));
    c->pwszName = name;
    c->pwszValue = value;
    c->dwFlags = flags;
}

static const char *ptr_text(const void *p, const void *sentinel)
{
    if (p == sentinel)
        return "untouched";
    return p ? "set" : "NULL";
}

static void put_dword(char *buf, DWORD v)
{
    if (v == UNTOUCHED)
        sprintf(buf, "untouched");
    else
        sprintf(buf, "%lu", (unsigned long)v);
}

static void try_set(set_cookie_ex2_t fn, const char *label, LPCWSTR url,
                    const TEST_COOKIE2 *c, LPCWSTR p3p, DWORD flags, int want_state)
{
    DWORD state = UNTOUCHED;
    DWORD r;
    char text[32];

    r = fn(url, c, p3p, flags, want_state ? &state : NULL);
    if (want_state)
        put_dword(text, state);
    else
        strcpy(text, "not requested");
    printf("InternetSetCookieEx2: %s: result=%lu state=%s\n", label, (unsigned long)r, text);
}

static void print_cookie(const char *label, const TEST_COOKIE2 *c)
{
    SYSTEMTIME st;
    char expires[32];

    if (c->fExpiresSet)
    {
        FileTimeToSystemTime(&c->ftExpires, &st);
        sprintf(expires, "year %u", (unsigned)st.wYear);
    }
    else
        strcpy(expires, "none");
    printf("InternetGetCookieEx2: %s: name=%ls value=%ls domain=%ls path=%ls flags=0x%lx expires=%s\n",
           label,
           c->pwszName ? c->pwszName : L"(null)",
           c->pwszValue ? c->pwszValue : L"(null)",
           c->pwszDomain ? c->pwszDomain : L"(null)",
           c->pwszPath ? c->pwszPath : L"(null)",
           (unsigned long)c->dwFlags, expires);
}

/* Cookie with fExpiresSet and a time in 1601 deletes the cookie of the same name */
static void remove_all(set_cookie_ex2_t set_fn, get_cookie_ex2_t get_fn, free_cookies_t free_fn,
                       LPCWSTR url, const char *label)
{
    TEST_COOKIE2 *list = NULL;
    DWORD count = 0, i, left = 0;
    DWORD r;
    TEST_COOKIE2 del;
    FILETIME zero;
    DWORD state = 0;

    memset(&zero, 0, sizeof(zero));
    r = get_fn(url, NULL, 0, &list, &count);
    if (r == 0 && list)
    {
        for (i = 0; i < count; i++)
        {
            del = list[i];
            del.ftExpires = zero;
            del.fExpiresSet = TRUE;
            del.dwFlags = 0;
            set_fn(url, &del, NULL, 0, &state);
        }
        free_fn(list, count);
    }

    list = NULL;
    count = 0;
    r = get_fn(url, NULL, 0, &list, &count);
    if (r == 0)
    {
        left = count;
        if (list)
            free_fn(list, count);
    }
    printf("InternetGetCookieEx2: cleanup %s: result=%lu cookies_left=%lu\n",
           label, (unsigned long)r, (unsigned long)left);
}

static void run_cookie_tests(set_cookie_ex2_t set_fn, get_cookie_ex2_t get_fn, free_cookies_t free_fn)
{
    TEST_COOKIE2 c;
    FILETIME future = year_time(2030), past = year_time(2000);
    WCHAR url_valid[] = L"http://gap-test.invalid/";
    WCHAR url_other[] = L"http://gap-other.invalid/";
    DWORD i, k;
    char name[32];
    WCHAR wname[32];
    char acc[512] = "", rej[512] = "", part[32];
    DWORD bit, flag, count = 0, mask = 0, bit_count = 0, r;
    TEST_COOKIE2 *list = NULL;
    TEST_COOKIE2 *sentinel_list = (TEST_COOKIE2 *)(ULONG_PTR)1;
    DWORD sentinel_count = 0x7777;
    DWORD bit_state = 0;

    /* ---- InternetSetCookieEx2 ---- */

    init_cookie(&c, (LPWSTR)L"gap_r2_a", (LPWSTR)L"one", 0);
    try_set(set_fn, "url NULL", NULL, &c, NULL, 0, 1);
    try_set(set_fn, "url empty", L"", &c, NULL, 0, 1);
    try_set(set_fn, "url without scheme", L"gap-test.invalid/", &c, NULL, 0, 1);
    try_set(set_fn, "cookie NULL", url_valid, NULL, NULL, 0, 1);

    init_cookie(&c, NULL, NULL, 0);
    try_set(set_fn, "name NULL and value NULL", url_valid, &c, NULL, 0, 1);

    init_cookie(&c, (LPWSTR)L"gap_r2_nov", NULL, 0);
    try_set(set_fn, "name set, value NULL", url_valid, &c, NULL, 0, 1);

    init_cookie(&c, NULL, (LPWSTR)L"vonly", 0);
    try_set(set_fn, "name NULL, value set", url_valid, &c, NULL, 0, 1);

    init_cookie(&c, (LPWSTR)L"gap_r2_sess", (LPWSTR)L"s", 0);
    try_set(set_fn, "session cookie, state NULL", url_valid, &c, NULL, 0, 0);

    init_cookie(&c, (LPWSTR)L"gap_r2_a", (LPWSTR)L"one", 0);
    try_set(set_fn, "session cookie, state requested", url_valid, &c, NULL, 0, 1);

    init_cookie(&c, (LPWSTR)L"gap_r2_a", (LPWSTR)L"two", 0);
    try_set(set_fn, "same name again, new value", url_valid, &c, NULL, 0, 1);

    c.ftExpires = future;
    c.fExpiresSet = TRUE;
    init_cookie(&c, (LPWSTR)L"gap_r2_exp", (LPWSTR)L"persist", 0);
    c.ftExpires = future;
    c.fExpiresSet = TRUE;
    try_set(set_fn, "expires 2030", url_valid, &c, NULL, 0, 1);

    init_cookie(&c, (LPWSTR)L"gap_r2_past", (LPWSTR)L"old", 0);
    c.ftExpires = past;
    c.fExpiresSet = TRUE;
    try_set(set_fn, "expires in 2000", url_valid, &c, NULL, 0, 1);

    init_cookie(&c, (LPWSTR)L"gap_r2_fx", (LPWSTR)L"nofx", 0);
    c.ftExpires = future;
    c.fExpiresSet = FALSE;
    try_set(set_fn, "fExpiresSet FALSE with time", url_valid, &c, NULL, 0, 1);

    init_cookie(&c, (LPWSTR)L"gap_r2_path", (LPWSTR)L"p", 0);
    c.pwszPath = (LPWSTR)L"/gap";
    try_set(set_fn, "path /gap", url_valid, &c, NULL, 0, 1);

    init_cookie(&c, (LPWSTR)L"gap_r2_dom", (LPWSTR)L"d", 0);
    c.pwszDomain = (LPWSTR)L"other.invalid";
    try_set(set_fn, "domain other.invalid on gap-test url", url_valid, &c, NULL, 0, 1);

    init_cookie(&c, (LPWSTR)L"gap_r2_p3p", (LPWSTR)L"p3p", 0);
    try_set(set_fn, "EVALUATE_P3P with policy", url_valid, &c, (LPWSTR)L"CP=\"NOI\"",
            TEST_COOKIE_EVALUATE_P3P, 1);

    init_cookie(&c, (LPWSTR)L"gap_r2_p3n", (LPWSTR)L"p3n", 0);
    try_set(set_fn, "EVALUATE_P3P with policy NULL", url_valid, &c, NULL,
            TEST_COOKIE_EVALUATE_P3P, 1);

    init_cookie(&c, (LPWSTR)L"gap_r2_semi", (LPWSTR)L"a;b", 0);
    try_set(set_fn, "value with semicolon", url_valid, &c, NULL, 0, 1);

    init_cookie(&c, (LPWSTR)L"gap r2", (LPWSTR)L"sp", 0);
    try_set(set_fn, "name with space", url_valid, &c, NULL, 0, 1);

    for (i = 0; i < 5000; i++)
        long_value[i] = L'x';
    long_value[5000] = 0;
    long_value[4096] = 0;
    init_cookie(&c, (LPWSTR)L"gap_r2_long", long_value, 0);
    try_set(set_fn, "value 4096 characters", url_valid, &c, NULL, 0, 1);

    long_value[4096] = L'x';
    init_cookie(&c, (LPWSTR)L"gap_r2_long2", long_value, 0);
    try_set(set_fn, "value 5000 characters", url_valid, &c, NULL, 0, 1);

    init_cookie(&c, (LPWSTR)L"gap_r2_allf", (LPWSTR)L"f", 0);
    try_set(set_fn, "flags 0xffffffff", url_valid, &c, NULL, 0xffffffffUL, 1);

    init_cookie(&c, (LPWSTR)L"gap_r2_other", (LPWSTR)L"o", 0);
    try_set(set_fn, "on gap-other url", url_other, &c, NULL, 0, 1);

    /* Each single flag bit on its own cookie; bit 0x20 (prompt) is never used */
    for (bit = 0; bit < 32; bit++)
    {
        flag = 1UL << bit;
        if (flag == TEST_COOKIE_PROMPT_REQUIRED)
            continue;
        sprintf(name, "gap_r2_b%02lu", (unsigned long)bit);
        to_wide(name, wname, 32);
        init_cookie(&c, wname, (LPWSTR)L"b", 0);
        sprintf(part, "0x%lx ", (unsigned long)flag);
        if (set_fn(url_valid, &c, NULL, flag, &bit_state) == 0)
            strcat(acc, part);
        else
            strcat(rej, part);
    }
    printf("InternetSetCookieEx2: single flag bits accepted: %s\n", acc);
    printf("InternetSetCookieEx2: single flag bits rejected: %s\n", rej);

    /* ---- InternetGetCookieEx2 ---- */

    list = sentinel_list;
    count = sentinel_count;
    r = get_fn(NULL, NULL, 0, &list, &count);
    printf("InternetGetCookieEx2: url NULL: result=%lu cookies=%s count=%s\n", (unsigned long)r,
           ptr_text(list, sentinel_list), count == sentinel_count ? "untouched" : "changed");

    list = sentinel_list;
    count = sentinel_count;
    r = get_fn((LPCWSTR)L"", NULL, 0, &list, &count);
    printf("InternetGetCookieEx2: url empty: result=%lu cookies=%s count=%s\n", (unsigned long)r,
           ptr_text(list, sentinel_list), count == sentinel_count ? "untouched" : "changed");

    list = NULL;
    count = 0;
    r = get_fn((LPCWSTR)L"gap-test.invalid/", NULL, 0, &list, &count);
    printf("InternetGetCookieEx2: url without scheme: result=%lu count=%lu\n", (unsigned long)r,
           (unsigned long)count);

    list = NULL;
    count = 0;
    r = get_fn(url_valid, NULL, 0, &list, &count);
    if (r == 0 && list)
    {
        for (k = 0; k < count; k++)
        {
            mask |= list[k].dwFlags;
            if (list[k].pwszName && wcsncmp(list[k].pwszName, L"gap_r2_b", 8) == 0)
                bit_count++;
        }
    }
    printf("InternetGetCookieEx2: all cookies of gap-test url: result=%lu count=%lu flag_bit_cookies=%lu flags_or=0x%lx\n",
           (unsigned long)r, (unsigned long)count, (unsigned long)bit_count, (unsigned long)mask);
    if (r == 0 && list)
    {
        printf("InternetFreeCookies: array of %lu cookies freed\n", (unsigned long)count);
        free_fn(list, count);
    }

    list = NULL;
    count = 0;
    r = get_fn(url_valid, (LPCWSTR)L"gap_r2_a", 0, &list, &count);
    if (r == 0 && list && count > 0)
        print_cookie("name gap_r2_a", &list[0]);
    printf("InternetGetCookieEx2: name gap_r2_a: result=%lu count=%lu\n", (unsigned long)r, (unsigned long)count);
    if (r == 0 && list)
        free_fn(list, count);

    list = NULL;
    count = 0;
    r = get_fn(url_valid, (LPCWSTR)L"gap_r2_exp", 0, &list, &count);
    if (r == 0 && list && count > 0)
        print_cookie("name gap_r2_exp", &list[0]);
    printf("InternetGetCookieEx2: name gap_r2_exp: result=%lu count=%lu\n", (unsigned long)r, (unsigned long)count);
    if (r == 0 && list)
        free_fn(list, count);

    list = NULL;
    count = 0;
    r = get_fn(url_valid, (LPCWSTR)L"gap_r2_path", 0, &list, &count);
    if (r == 0 && list && count > 0)
        print_cookie("name gap_r2_path", &list[0]);
    printf("InternetGetCookieEx2: name gap_r2_path: result=%lu count=%lu\n", (unsigned long)r, (unsigned long)count);
    if (r == 0 && list)
        free_fn(list, count);

    list = NULL;
    count = 0;
    r = get_fn(url_valid, (LPCWSTR)L"gap_r2_past", 0, &list, &count);
    printf("InternetGetCookieEx2: name gap_r2_past (expired in 2000): result=%lu count=%lu\n",
           (unsigned long)r, (unsigned long)count);
    if (r == 0 && list)
        free_fn(list, count);

    list = NULL;
    count = 0;
    r = get_fn(url_valid, (LPCWSTR)L"gap_r2_nope", 0, &list, &count);
    printf("InternetGetCookieEx2: name not present: result=%lu count=%lu\n", (unsigned long)r,
           (unsigned long)count);
    if (r == 0 && list)
        free_fn(list, count);

    list = NULL;
    count = 0;
    r = get_fn(url_valid, (LPCWSTR)L"GAP_R2_A", 0, &list, &count);
    printf("InternetGetCookieEx2: name upper case GAP_R2_A: result=%lu count=%lu\n", (unsigned long)r,
           (unsigned long)count);
    if (r == 0 && list)
        free_fn(list, count);

    list = NULL;
    count = 0;
    r = get_fn(url_valid, (LPCWSTR)L"", 0, &list, &count);
    printf("InternetGetCookieEx2: name empty: result=%lu count=%lu\n", (unsigned long)r, (unsigned long)count);
    if (r == 0 && list)
        free_fn(list, count);

    list = NULL;
    count = 0;
    r = get_fn(url_valid, (LPCWSTR)L"gap_r2_b13", 0, &list, &count);
    printf("InternetGetCookieEx2: name gap_r2_b13 (bit 0x2000) flags 0: result=%lu count=%lu\n",
           (unsigned long)r, (unsigned long)count);
    if (r == 0 && list)
        free_fn(list, count);

    list = NULL;
    count = 0;
    r = get_fn(url_valid, (LPCWSTR)L"gap_r2_b13", TEST_COOKIE_NON_SCRIPT, &list, &count);
    printf("InternetGetCookieEx2: name gap_r2_b13 flags NON_SCRIPT: result=%lu count=%lu\n",
           (unsigned long)r, (unsigned long)count);
    if (r == 0 && list)
        free_fn(list, count);

    list = NULL;
    count = 0;
    r = get_fn(url_valid, (LPCWSTR)L"gap_r2_a", TEST_COOKIE_THIRD_PARTY, &list, &count);
    printf("InternetGetCookieEx2: name gap_r2_a flags THIRD_PARTY: result=%lu count=%lu\n",
           (unsigned long)r, (unsigned long)count);
    if (r == 0 && list)
        free_fn(list, count);

    list = NULL;
    count = 0;
    r = get_fn(url_valid, (LPCWSTR)L"gap_r2_a", 0xffffffffUL, &list, &count);
    printf("InternetGetCookieEx2: name gap_r2_a flags 0xffffffff: result=%lu count=%lu\n",
           (unsigned long)r, (unsigned long)count);
    if (r == 0 && list)
        free_fn(list, count);

    list = sentinel_list;
    count = sentinel_count;
    r = get_fn(url_valid, NULL, 0, NULL, &count);
    printf("InternetGetCookieEx2: ppCookies NULL: result=%lu count=%s\n", (unsigned long)r,
           count == sentinel_count ? "untouched" : "changed");

    list = sentinel_list;
    r = get_fn(url_valid, (LPCWSTR)L"gap_r2_a", 0, &list, NULL);
    printf("InternetGetCookieEx2: pdwCookieCount NULL: result=%lu cookies=%s\n", (unsigned long)r,
           ptr_text(list, sentinel_list));

    list = NULL;
    count = sentinel_count;
    r = get_fn(url_other, NULL, 0, &list, &count);
    printf("InternetGetCookieEx2: other url all: result=%lu count=%lu\n", (unsigned long)r, (unsigned long)count);
    if (r == 0 && list)
    {
        for (k = 0; k < count; k++)
            print_cookie("other url cookie", &list[k]);
        free_fn(list, count);
    }

    /* ---- InternetFreeCookies ---- */

    free_fn(NULL, 0);
    printf("InternetFreeCookies: NULL array, count 0: returned\n");

    /* ---- cleanup: remove every cookie made by this test ---- */

    remove_all(set_fn, get_fn, free_fn, url_valid, "gap-test");
    remove_all(set_fn, get_fn, free_fn, url_other, "gap-other");
}

int main(void)
{
    HMODULE lib;
    set_cookie_ex2_t set_fn;
    get_cookie_ex2_t get_fn;
    free_cookies_t free_fn;

    lib = LoadLibraryA("wininet.dll");
    if (!lib)
    {
        printf("wininet.dll: load failed\n");
        return 1;
    }

    set_fn = (set_cookie_ex2_t)GetProcAddress(lib, "InternetSetCookieEx2");
    get_fn = (get_cookie_ex2_t)GetProcAddress(lib, "InternetGetCookieEx2");
    free_fn = (free_cookies_t)GetProcAddress(lib, "InternetFreeCookies");
    printf("InternetSetCookieEx2: %s\n", set_fn ? "present" : "missing");
    printf("InternetGetCookieEx2: %s\n", get_fn ? "present" : "missing");
    printf("InternetFreeCookies: %s\n", free_fn ? "present" : "missing");
    if (set_fn && get_fn && free_fn)
        run_cookie_tests(set_fn, get_fn, free_fn);

    /* Presence only: no prototype in a public source, so they are not called */
    printf("InternetSecurityProtocolToStringW: %s\n",
           GetProcAddress(lib, "InternetSecurityProtocolToStringW") ? "present" : "missing");
    printf("InternetSecurityProtocolToStringA: %s\n",
           GetProcAddress(lib, "InternetSecurityProtocolToStringA") ? "present" : "missing");
    printf("InternetAlgIdToStringW: %s\n", GetProcAddress(lib, "InternetAlgIdToStringW") ? "present" : "missing");
    printf("InternetAlgIdToStringA: %s\n", GetProcAddress(lib, "InternetAlgIdToStringA") ? "present" : "missing");
    printf("UrlCacheFindFirstEntry: %s\n", GetProcAddress(lib, "UrlCacheFindFirstEntry") ? "present" : "missing");
    printf("UrlCacheFindNextEntry: %s\n", GetProcAddress(lib, "UrlCacheFindNextEntry") ? "present" : "missing");
    printf("UrlCacheFreeEntryInfo: %s\n", GetProcAddress(lib, "UrlCacheFreeEntryInfo") ? "present" : "missing");
    printf("UrlCacheCreateContainer: %s\n", GetProcAddress(lib, "UrlCacheCreateContainer") ? "present" : "missing");
    printf("ReadUrlCacheEntryStreamEx: %s\n", GetProcAddress(lib, "ReadUrlCacheEntryStreamEx") ? "present" : "missing");
    printf("GetUrlCacheEntryBinaryBlob: %s\n", GetProcAddress(lib, "GetUrlCacheEntryBinaryBlob") ? "present" : "missing");
    printf("CommitUrlCacheEntryBinaryBlob: %s\n", GetProcAddress(lib, "CommitUrlCacheEntryBinaryBlob") ? "present" : "missing");

    return 0;
}
