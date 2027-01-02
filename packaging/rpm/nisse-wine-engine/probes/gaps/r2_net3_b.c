/* SPDX-License-Identifier: LGPL-2.1-or-later */

/* Second test: ntdsapi quote/unquote/DN/mangled-RDN functions and two
 * netapi32 checks. Prints only the answers of the functions. */

#include <windows.h>
#include <lm.h>
#include <stdio.h>
#include <string.h>

typedef DWORD (WINAPI *quote_fn)(DWORD, LPCWSTR, DWORD *, LPWSTR);
typedef DWORD (WINAPI *getrdn_fn)(LPCWSTR *, DWORD *, LPCWSTR *, DWORD *, LPCWSTR *, DWORD *);
typedef BOOL (WINAPI *crack_fn)(LPCWSTR, DWORD, GUID *, DWORD *);
typedef BOOL (WINAPI *isval_fn)(LPCWSTR, DWORD, int);
typedef BOOL (WINAPI *isdn_fn)(LPCWSTR, int);
typedef DWORD (WINAPI *userset_fn)(LPCWSTR, LPCWSTR, DWORD, LPBYTE, LPDWORD);
typedef DWORD (WINAPI *connenum_fn)(LPCWSTR, LPCWSTR, DWORD, LPBYTE *, DWORD, LPDWORD, LPDWORD, LPDWORD);

static quote_fn p_quote, p_unquote;
static getrdn_fn p_getrdn;
static crack_fn p_crack;
static isval_fn p_isval;
static isdn_fn p_isdn;
static userset_fn p_userset;
static connenum_fn p_connenum;

#define GUID_TXT L"0f8fad5b-d9cb-469f-a165-70867728950e"

static void dump(const WCHAR *s, DWORD n)
{
    DWORD i;

    printf("[");
    for (i = 0; i < n; i++)
        printf("%s%04X", i ? " " : "", (unsigned)s[i]);
    printf("]");
}

static void test_quote(const WCHAR *in)
{
    WCHAR buf[64];
    DWORD size = 0, ret;

    ret = p_quote((DWORD)wcslen(in), in, &size, NULL);
    printf("quote size-query ret=%lu size=%lu\n", ret, size);
    memset(buf, 0, sizeof(buf));
    size = 64;
    ret = p_quote((DWORD)wcslen(in), in, &size, buf);
    printf("quote ret=%lu size=%lu ", ret, size);
    dump(buf, size < 64 ? size : 64);
    printf("\n");
}

static void test_unquote(const WCHAR *in)
{
    WCHAR buf[64];
    DWORD size = 0, ret;

    ret = p_unquote((DWORD)wcslen(in), in, &size, NULL);
    printf("unquote size-query ret=%lu size=%lu\n", ret, size);
    memset(buf, 0, sizeof(buf));
    size = 64;
    ret = p_unquote((DWORD)wcslen(in), in, &size, buf);
    printf("unquote ret=%lu size=%lu ", ret, size);
    dump(buf, size < 64 ? size : 64);
    printf("\n");
}

static void test_getrdn(LPCWSTR dn)
{
    LPCWSTR p = dn, key = NULL, val = NULL;
    DWORD n = (DWORD)wcslen(dn), ck = 0, cv = 0, ret;

    ret = p_getrdn(&p, &n, &key, &ck, &val, &cv);
    printf("getrdn ret=%lu off=%ld left=%lu", ret, (long)(p - dn), n);
    if (ret == ERROR_SUCCESS)
    {
        printf(" key=");
        dump(key, ck);
        printf(" val=");
        dump(val, cv);
    }
    printf("\n");
}

static void test_crack(LPCWSTR s, DWORD n)
{
    GUID g;
    DWORD mangle = 0xFFFF;
    BOOL r;

    memset(&g, 0, sizeof(g));
    r = p_crack(s, n, &g, &mangle);
    printf("crack cch=%lu ret=%d", n, r != FALSE);
    if (r)
        printf(" mangle=%lu guid=%08lX-%04X-%04X-%02X%02X-%02X%02X%02X%02X%02X%02X",
               mangle, g.Data1, g.Data2, g.Data3, g.Data4[0], g.Data4[1], g.Data4[2],
               g.Data4[3], g.Data4[4], g.Data4[5], g.Data4[6], g.Data4[7]);
    printf("\n");
}

static void test_isval(LPCWSTR s, int mode)
{
    BOOL r = p_isval(s, (DWORD)wcslen(s), mode);

    printf("isval mode=%d ret=%d\n", mode, r != FALSE);
}

static void test_isdn(LPCWSTR s, int mode)
{
    BOOL r = p_isdn(s, mode);

    printf("isdn mode=%d ret=%d\n", mode, r != FALSE);
}

static void test_userset(LPCWSTR user, DWORD level)
{
    USER_INFO_1 ui;
    DWORD parm = 0, r;

    memset(&ui, 0, sizeof(ui));
    r = p_userset(NULL, user, level, (LPBYTE)&ui, &parm);
    printf("userset level=%lu ret=%lu\n", level, r);
}

static void test_connenum(LPCWSTR qual, DWORD level)
{
    LPBYTE buf = NULL;
    DWORD er = 0, te = 0, rh = 0, r;

    r = p_connenum(NULL, qual, level, &buf, (DWORD)-1, &er, &te, &rh);
    printf("connenum level=%lu ret=%lu\n", level, r);
    if (buf)
        NetApiBufferFree(buf);
}

int main(void)
{
    HMODULE nt = LoadLibraryW(L"ntdsapi.dll");
    HMODULE na = LoadLibraryW(L"netapi32.dll");

    if (!nt || !na)
    {
        printf("missing dll\n");
        return 1;
    }
    p_quote = (quote_fn)GetProcAddress(nt, "DsQuoteRdnValueW");
    p_unquote = (quote_fn)GetProcAddress(nt, "DsUnquoteRdnValueW");
    p_getrdn = (getrdn_fn)GetProcAddress(nt, "DsGetRdnW");
    p_crack = (crack_fn)GetProcAddress(nt, "DsCrackUnquotedMangledRdnW");
    p_isval = (isval_fn)GetProcAddress(nt, "DsIsMangledRdnValueW");
    p_isdn = (isdn_fn)GetProcAddress(nt, "DsIsMangledDnW");
    p_userset = (userset_fn)GetProcAddress(na, "NetUserSetInfo");
    p_connenum = (connenum_fn)GetProcAddress(na, "NetConnectionEnum");
    if (!p_quote || !p_unquote || !p_getrdn || !p_crack || !p_isval || !p_isdn ||
        !p_userset || !p_connenum)
    {
        printf("missing export\n");
        return 1;
    }

    test_quote(L"Smith, John");
    test_quote(L"#1");
    test_quote(L" x");
    test_quote(L"x ");
    test_quote(L"a\nb");
    test_quote(L"a\rb");
    test_quote(L"a=b+c;d<e>f\\g\"h");
    test_quote(L"a b");
    test_quote(L"");

    test_unquote(L"Smith\\, John");
    test_unquote(L"\"Smith, John\"");
    test_unquote(L"\\41");
    test_unquote(L"\\4");
    test_unquote(L"\\G");
    test_unquote(L"#040141");
    test_unquote(L"#04810141");
    test_unquote(L"#0101FF");
    test_unquote(L"\"abc");
    test_unquote(L"a,b");
    test_unquote(L"a  ");
    test_unquote(L"  ");
    test_unquote(L"\\ x");
    test_unquote(L"\"\"");
    test_unquote(L"\"a\"b");
    test_unquote(L"");

    test_getrdn(L"CN=Smith\\, John,OU=Users,DC=example,DC=com");
    test_getrdn(L"CN=\"Smith, John\",DC=com");
    test_getrdn(L"CN=a+b,DC=com");
    test_getrdn(L"CN = x , DC=com");
    test_getrdn(L"CN=,DC=com");
    test_getrdn(L"=x,DC=com");
    test_getrdn(L"CN x,DC=com");
    test_getrdn(L"CN=a\"b,DC=com");
    test_getrdn(L"");

    test_crack(L"Smith\nDEL:" GUID_TXT, 46);
    test_crack(L"Smith\nCNF:" GUID_TXT, 46);
    test_crack(L"Smith\nDEL:" GUID_TXT, 0);
    test_crack(L"Smith\nXYZ:" GUID_TXT, 46);
    test_crack(L"Smith\nDEL;" GUID_TXT, 46);
    test_crack(L"Smith\ndel:" GUID_TXT, 46);
    test_crack(L"Smith\nDEL:0F8FAD5B-D9CB-469F-A165-70867728950E", 46);
    test_crack(L"Smith\nDEL:0f8fad5b-d9cb-469f-a165-70867728950X", 46);
    test_crack(L"Smith\nDEL:0f8fad5bd9cb469fa16570867728950e", 42);

    test_isval(L"Smith\nDEL:" GUID_TXT, 1);
    test_isval(L"Smith\nDEL:" GUID_TXT, 0);
    test_isval(L"Smith\nXYZ:" GUID_TXT, 0);
    test_isval(L"Smith\nXYZ:" GUID_TXT, 1);
    test_isval(L"Smith\nCNF:" GUID_TXT, 2);
    test_isval(L"\"Smith\\0ADEL:" GUID_TXT L"\"", 1);
    test_isval(L"Smith\\0ADEL:" GUID_TXT, 1);
    test_isval(L"Smith\\0ADEL:" GUID_TXT, 2);

    test_isdn(L"CN=Smith\\0ADEL:" GUID_TXT L",DC=com", 1);
    test_isdn(L"CN=Smith\nDEL:" GUID_TXT L",DC=com", 1);
    test_isdn(L"CN=Smith\\0AXYZ:" GUID_TXT L",DC=com", 0);
    test_isdn(L"CN=Smith\\0AXYZ:" GUID_TXT L",DC=com", 1);
    test_isdn(L"CN=Smith,DC=com", 1);
    test_isdn(L"CN=Smith\\0ACNF:" GUID_TXT L",DC=com", 2);
    test_isdn(L"CN=Smith\\0ADEL:" GUID_TXT L",DC=com", 2);



    return 0;
}
