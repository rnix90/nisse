/* SPDX-License-Identifier: LGPL-2.1-or-later */
/*
 * r2_wininet_b: second round for InternetSetCookieEx2 and InternetGetCookieEx2.
 * One cookie per set flag is read back with each read flag; also leading-dot
 * and host-only domains, and an HttpOnly cookie. Cookies are made for
 * http://gap-test.invalid/ and removed again before and after the run.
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

typedef DWORD (WINAPI *set_ex2_t)(LPCWSTR, const TEST_COOKIE2 *, LPCWSTR, DWORD, PDWORD);
typedef DWORD (WINAPI *get_ex2_t)(LPCWSTR, LPCWSTR, DWORD, TEST_COOKIE2 **, PDWORD);
typedef VOID (WINAPI *free_ex2_t)(TEST_COOKIE2 *, DWORD);
typedef DWORD (WINAPI *set_w_t)(LPCWSTR, LPCWSTR, LPCWSTR, DWORD, DWORD_PTR);

typedef struct
{
    set_ex2_t set;
    get_ex2_t get;
    free_ex2_t free;
} api_t;

/* Cookie flag values as used in the first test */
#define F_THIRD_PARTY   0x00000010
#define F_EVAL_P3P      0x00000040
#define F_NON_SCRIPT    0x00001000
#define F_HTTPONLY      0x00002000
#define F_HOST_ONLY     0x00008000
#define F_CROSS_SITE    0x00020000
#define F_RESTRICTED    0x00040000
#define F_UNKNOWN       0x40000000

static const WCHAR *const bit_names[] = {
    L"gap_b_10", L"gap_b_40", L"gap_b_1000", L"gap_b_8000",
    L"gap_b_20000", L"gap_b_40000", L"gap_b_40000000"
};
static const DWORD bit_flags[] = {
    F_THIRD_PARTY, F_EVAL_P3P, F_NON_SCRIPT, F_HOST_ONLY,
    F_CROSS_SITE, F_RESTRICTED, F_UNKNOWN
};
static const DWORD read_modes[] = {0, F_THIRD_PARTY, F_NON_SCRIPT, F_CROSS_SITE, F_RESTRICTED};

static void init_cookie(TEST_COOKIE2 *c, LPWSTR name, LPWSTR value, LPWSTR domain)
{
    memset(c, 0, sizeof(*c));
    c->pwszName = name;
    c->pwszValue = value;
    c->pwszDomain = domain;
}

static void print_set(const api_t *api, LPCWSTR url, LPCWSTR name, const TEST_COOKIE2 *c, DWORD flags)
{
    DWORD state = 0;
    DWORD r = api->set(url, c, NULL, flags, &state);

    printf("set %ls flags 0x%lx: result=%lu state=%lu\n", name, (unsigned long)flags,
           (unsigned long)r, (unsigned long)state);
}

static void print_read(const api_t *api, LPCWSTR url, LPCWSTR name, DWORD flags)
{
    TEST_COOKIE2 *list = NULL;
    DWORD count = 0;
    DWORD r = api->get(url, name, flags, &list, &count);

    printf("read %ls flags 0x%lx: result=%lu count=%lu", name, (unsigned long)flags,
           (unsigned long)r, (unsigned long)count);
    if (r == 0 && count > 0)
        printf(" domain=%ls path=%ls dwFlags=0x%lx", list[0].pwszDomain, list[0].pwszPath,
               (unsigned long)list[0].dwFlags);
    printf("\n");
    if (r == 0 && list)
        api->free(list, count);
}

/* One cookie per set flag, each read back with every read flag */
static void section_bits(const api_t *api, LPCWSTR url)
{
    TEST_COOKIE2 c;
    size_t i, m;

    for (i = 0; i < sizeof(bit_flags) / sizeof(bit_flags[0]); i++)
    {
        init_cookie(&c, (LPWSTR)bit_names[i], (LPWSTR)L"v", NULL);
        print_set(api, url, bit_names[i], &c, bit_flags[i]);
    }

    init_cookie(&c, (LPWSTR)L"gap_b_plain", (LPWSTR)L"v", NULL);
    print_set(api, url, L"gap_b_plain", &c, 0);

    for (m = 0; m < sizeof(read_modes) / sizeof(read_modes[0]); m++)
    {
        for (i = 0; i < sizeof(bit_flags) / sizeof(bit_flags[0]); i++)
            print_read(api, url, bit_names[i], read_modes[m]);
        print_read(api, url, L"gap_b_plain", read_modes[m]);
    }
}

/* Domain attribute with and without a leading dot, and the host-only flag */
static void section_domains(const api_t *api, LPCWSTR url)
{
    TEST_COOKIE2 c;

    init_cookie(&c, (LPWSTR)L"gap_b_dot", (LPWSTR)L"v", (LPWSTR)L".gap-test.invalid");
    print_set(api, url, L"gap_b_dot", &c, 0);

    init_cookie(&c, (LPWSTR)L"gap_b_exact", (LPWSTR)L"v", (LPWSTR)L"gap-test.invalid");
    print_set(api, url, L"gap_b_exact", &c, 0);

    init_cookie(&c, (LPWSTR)L"gap_b_hodom", (LPWSTR)L"v", (LPWSTR)L".gap-test.invalid");
    print_set(api, url, L"gap_b_hodom", &c, F_HOST_ONLY);

    init_cookie(&c, (LPWSTR)L"gap_b_hono", (LPWSTR)L"v", NULL);
    print_set(api, url, L"gap_b_hono", &c, F_HOST_ONLY);

    print_read(api, url, L"gap_b_dot", 0);
    print_read(api, url, L"gap_b_exact", 0);
    print_read(api, url, L"gap_b_hodom", 0);
    print_read(api, url, L"gap_b_hono", 0);
}

/* A cookie with the HttpOnly attribute, set with InternetSetCookieExW */
static void section_httponly(const api_t *api, set_w_t set_w, LPCWSTR url)
{
    DWORD r = set_w(url, L"gap_b_ho", L"v; HttpOnly", F_HTTPONLY, 0);

    printf("InternetSetCookieExW gap_b_ho HttpOnly: result=%lu\n", (unsigned long)r);
    print_read(api, url, L"gap_b_ho", 0);
    print_read(api, url, L"gap_b_ho", F_NON_SCRIPT);
}

/* Removes every cookie of the URL, then reports how many are left */
static void cleanup(const api_t *api, LPCWSTR url)
{
    TEST_COOKIE2 *list = NULL;
    TEST_COOKIE2 del;
    DWORD count = 0, i, state = 0, left = 0;
    DWORD r = api->get(url, NULL, F_NON_SCRIPT, &list, &count);

    if (r == 0 && list)
    {
        for (i = 0; i < count; i++)
        {
            init_cookie(&del, list[i].pwszName, list[i].pwszValue, NULL);
            del.fExpiresSet = TRUE;
            api->set(url, &del, NULL, F_NON_SCRIPT, &state);
        }
        api->free(list, count);
    }

    list = NULL;
    count = 0;
    r = api->get(url, NULL, F_NON_SCRIPT, &list, &count);
    if (r == 0)
    {
        left = count;
        if (list)
            api->free(list, count);
    }
    printf("cleanup: result=%lu left=%lu\n", (unsigned long)r, (unsigned long)left);
}

int main(void)
{
    static const WCHAR url[] = L"http://gap-test.invalid/";
    HMODULE wininet = LoadLibraryA("wininet.dll");
    api_t api;
    set_w_t set_w;

    if (!wininet)
    {
        printf("wininet.dll not loaded\n");
        return 1;
    }
    api.set = (set_ex2_t)GetProcAddress(wininet, "InternetSetCookieEx2");
    api.get = (get_ex2_t)GetProcAddress(wininet, "InternetGetCookieEx2");
    api.free = (free_ex2_t)GetProcAddress(wininet, "InternetFreeCookies");
    set_w = (set_w_t)GetProcAddress(wininet, "InternetSetCookieExW");
    if (!api.set || !api.get || !api.free || !set_w)
    {
        printf("export missing\n");
        return 1;
    }

    cleanup(&api, url);
    section_bits(&api, url);
    section_domains(&api, url);
    section_httponly(&api, set_w, url);
    cleanup(&api, url);
    return 0;
}
