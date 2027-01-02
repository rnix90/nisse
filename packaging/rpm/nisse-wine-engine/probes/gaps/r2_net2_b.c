/* SPDX-License-Identifier: LGPL-2.1-or-later */

/*
 * r2_net: black-box checks for netapi32 local group, user, modal and
 * connection functions, and for the ntdsapi DN and RDN text functions.
 * Every output line starts with the name of the function it is about.
 */

#include <windows.h>
#include <lm.h>
#include <lmjoin.h>
#include <stdarg.h>
#include <stdio.h>
#include <string.h>
#include <wchar.h>

/* PART selects which section prints; 0 prints all. Silenced sections still run. */
#ifndef PART
#define PART 0
#endif
static int quiet;

static int qprintf(const char *fmt, ...)
{
    va_list ap;
    int n = 0;

    if (!quiet) {
        va_start(ap, fmt);
        n = vprintf(fmt, ap);
        va_end(ap);
    }
    return n;
}

static int qputchar(int c)
{
    if (!quiet)
        fputc(c, stdout);
    return c;
}

#define printf qprintf
#define putchar qputchar
#define SECTION(n, call) do { quiet = !(PART == 0 || PART == (n)); call; quiet = 0; } while (0)

#define SENT 0xdeadbeefUL
#define GS L"12345678-1234-1234-1234-123456789abc"
#define GSA "12345678-1234-1234-1234-123456789abc"
/* Names carry the bit width: the 32 and 64 bit tests may run at the same time. */
#ifdef _WIN64
#define BITS L"64"
#else
#define BITS L"32"
#endif
#define G1 L"r2net" BITS L"_grp1"
#define G2 L"r2net" BITS L"_grp2"
#define G3 L"r2net" BITS L"_grp3"
#define G4 L"r2net" BITS L"_grp4"
#define GLVL L"r2net" BITS L"_lvl"

typedef DWORD (WINAPI *PFN_LGA)(LPCWSTR, DWORD, LPBYTE, LPDWORD);
typedef DWORD (WINAPI *PFN_LGD)(LPCWSTR, LPCWSTR);
typedef DWORD (WINAPI *PFN_LGAM)(LPCWSTR, LPCWSTR, DWORD, LPBYTE, DWORD);
typedef DWORD (WINAPI *PFN_LGGM)(LPCWSTR, LPCWSTR, DWORD, LPBYTE *, DWORD, LPDWORD, LPDWORD, PDWORD_PTR);
typedef DWORD (WINAPI *PFN_LGGI)(LPCWSTR, LPCWSTR, DWORD, LPBYTE *);
typedef DWORD (WINAPI *PFN_USI)(LPCWSTR, LPCWSTR, DWORD, LPBYTE, LPDWORD);
typedef DWORD (WINAPI *PFN_UMG)(LPCWSTR, DWORD, LPBYTE *);
typedef DWORD (WINAPI *PFN_UMS)(LPCWSTR, DWORD, LPBYTE, LPDWORD);
typedef DWORD (WINAPI *PFN_CE)(LPCWSTR, LPCWSTR, DWORD, LPBYTE *, DWORD, LPDWORD, LPDWORD, LPDWORD);
typedef DWORD (WINAPI *PFN_UNJ)(LPCWSTR, LPCWSTR, LPCWSTR, DWORD);
typedef DWORD (WINAPI *PFN_JI)(LPCWSTR, LPWSTR *, PNETSETUP_JOIN_STATUS);
typedef DWORD (WINAPI *PFN_FREE)(LPVOID);
typedef BOOL (WINAPI *PFN_CRW)(LPCWSTR, DWORD, GUID *, DWORD *);
typedef BOOL (WINAPI *PFN_CRA)(LPCSTR, DWORD, GUID *, DWORD *);
typedef DWORD (WINAPI *PFN_GETRDN)(LPCWSTR *, DWORD *, LPCWSTR *, DWORD *, LPCWSTR *, DWORD *);
typedef DWORD (WINAPI *PFN_QT)(DWORD, LPCWSTR, DWORD *, LPWSTR);
typedef DWORD (WINAPI *PFN_UQT)(DWORD, LPCWSTR, DWORD *, LPWSTR);
typedef BOOL (WINAPI *PFN_ISDN)(LPCWSTR, DWORD);
typedef BOOL (WINAPI *PFN_ISRDN)(LPCWSTR, DWORD, DWORD);

static PFN_LGA p_lga;
static PFN_LGD p_lgd;
static PFN_LGAM p_lgam;
static PFN_LGGM p_lggm;
static PFN_LGGI p_lggi;
static PFN_USI p_usi;
static PFN_UMG p_umg;
static PFN_UMS p_ums;
static PFN_CE p_ce;
static PFN_UNJ p_unj;
static PFN_JI p_ji;
static PFN_FREE p_free;
static PFN_CRW p_crw;
static PFN_CRA p_cra;
static PFN_GETRDN p_getrdn;
static PFN_QT p_qt;
static PFN_UQT p_uqt;
static PFN_ISDN p_isdn;
static PFN_ISRDN p_isrdn;

#define LOAD(m, fn, var, ty) do { var = (ty)GetProcAddress(m, #fn); if (!var) printf(#fn ": missing\n"); } while (0)

/* Name of a Win32 or NERR code, with its number. Four buffers rotate. */
static const char *en(DWORD e)
{
    static char ring[4][48];
    static int idx;
    char *b = ring[idx++ & 3];
    const char *n = "other";

    switch (e) {
    case 0: n = "ERROR_SUCCESS"; break;
    case ERROR_ACCESS_DENIED: n = "ERROR_ACCESS_DENIED"; break;
    case ERROR_INVALID_NAME: n = "ERROR_INVALID_NAME"; break;
    case ERROR_INVALID_PARAMETER: n = "ERROR_INVALID_PARAMETER"; break;
    case ERROR_INVALID_LEVEL: n = "ERROR_INVALID_LEVEL"; break;
    case ERROR_INSUFFICIENT_BUFFER: n = "ERROR_INSUFFICIENT_BUFFER"; break;
    case ERROR_BUFFER_OVERFLOW: n = "ERROR_BUFFER_OVERFLOW"; break;
    case ERROR_MORE_DATA: n = "ERROR_MORE_DATA"; break;
    case ERROR_NO_SUCH_ALIAS: n = "ERROR_NO_SUCH_ALIAS"; break;
    case ERROR_ALIAS_EXISTS: n = "ERROR_ALIAS_EXISTS"; break;
    case ERROR_MEMBER_IN_ALIAS: n = "ERROR_MEMBER_IN_ALIAS"; break;
    case ERROR_NO_SUCH_MEMBER: n = "ERROR_NO_SUCH_MEMBER"; break;
    case ERROR_NOT_SUPPORTED: n = "ERROR_NOT_SUPPORTED"; break;
    case ERROR_BAD_USERNAME: n = "ERROR_BAD_USERNAME"; break;
    case NERR_UserNotFound: n = "NERR_UserNotFound"; break;
    case NERR_GroupNotFound: n = "NERR_GroupNotFound"; break;
    case NERR_BufTooSmall: n = "NERR_BufTooSmall"; break;
    case NERR_GroupExists: n = "NERR_GroupExists"; break;
    case NERR_UserExists: n = "NERR_UserExists"; break;
    case NERR_InvalidComputer: n = "NERR_InvalidComputer"; break;
    case NERR_SetupNotJoined: n = "NERR_SetupNotJoined"; break;
    default: break;
    }
    sprintf(b, "%lu %s", (unsigned long)e, n);
    return b;
}

/* Parameter-error index of a Net call, or "unchanged". */
static const char *pe_text(DWORD pe)
{
    static char b[40];
    if (pe == SENT)
        strcpy(b, "parm_err unchanged");
    else
        sprintf(b, "parm_err %lu", (unsigned long)pe);
    return b;
}

/* Print n wide characters: printable ASCII as is, the rest as \xHHHH. */
static void pws(const WCHAR *s, DWORD n)
{
    DWORD i;
    putchar('"');
    for (i = 0; s && i < n; i++) {
        WCHAR c = s[i];
        if (c == L'"')
            printf("\\q");
        else if (c >= 0x20 && c < 0x7f)
            putchar((int)c);
        else
            printf("\\x%04X", (unsigned)c);
    }
    putchar('"');
}

static void pguid(const GUID *g)
{
    printf("{%08lX-%04X-%04X-%02X%02X-%02X%02X%02X%02X%02X%02X}",
           (unsigned long)g->Data1, g->Data2, g->Data3, g->Data4[0], g->Data4[1],
           g->Data4[2], g->Data4[3], g->Data4[4], g->Data4[5], g->Data4[6], g->Data4[7]);
}

static const char *mangle_text(DWORD m)
{
    static char b[40];
    switch (m) {
    case 0: return "DS_MANGLE_UNKNOWN(0)";
    case 1: return "DS_MANGLE_OBJECT_RDN_FOR_DELETION(1)";
    case 2: return "DS_MANGLE_OBJECT_RDN_FOR_NAME_CONFLICT(2)";
    default: sprintf(b, "value %lu", (unsigned long)m); return b;
    }
}

static PSID usid;
static BYTE tokbuf[512];

/* ---- ntdsapi: DsQuoteRdnValueW ---- */

static DWORD run_quote(const WCHAR *in, DWORD cap, WCHAR *out, DWORD *pn)
{
    DWORD n = cap, r;

    memset(out, 0, 64 * sizeof(WCHAR));
    r = p_qt((DWORD)wcslen(in), in, &n, out);
    *pn = n;
    return r;
}

static void show_quote(const WCHAR *in, DWORD cap)
{
    WCHAR out[64];
    DWORD n = 0, r;

    r = run_quote(in, cap, out, &n);
    printf("DsQuoteRdnValueW: in ");
    pws(in, (DWORD)wcslen(in));
    printf(" cap %lu -> %s, length %lu", (unsigned long)cap, en(r), (unsigned long)n);
    if (r == 0) {
        printf(", out ");
        pws(out, n > 63 ? 63 : n);
    }
    printf("\n");
}

/* Runs of consecutive characters with one description; the usual description is not printed. */
struct runs {
    char prev[256];
    DWORD start, last;
    int open;
    int dec;   /* 1: the values are levels, printed in decimal */
};

static void runs_close(struct runs *s, const char *fn, const char *usual)
{
    if (s->open && strcmp(s->prev, usual) != 0) {
        if (s->dec) {
            if (s->start == s->last)
                printf("%s: level %lu: %s\n", fn, (unsigned long)s->start, s->prev);
            else
                printf("%s: levels %lu-%lu: %s\n", fn, (unsigned long)s->start,
                       (unsigned long)s->last, s->prev);
        } else if (s->start == s->last) {
            printf("%s: char 0x%02lX: %s\n", fn, (unsigned long)s->start, s->prev);
        } else {
            printf("%s: chars 0x%02lX-0x%02lX: %s\n", fn, (unsigned long)s->start,
                   (unsigned long)s->last, s->prev);
        }
    }
    s->open = 0;
}

static void runs_feed(struct runs *s, const char *fn, const char *usual, DWORD c, const char *desc)
{
    if (s->open && c == s->last + 1 && strcmp(desc, s->prev) == 0) {
        s->last = c;
        return;
    }
    runs_close(s, fn, usual);
    strncpy(s->prev, desc, sizeof(s->prev) - 1);
    s->prev[sizeof(s->prev) - 1] = 0;
    s->start = s->last = c;
    s->open = 1;
}

/* Describe a call result: the code, and the output with the tested character shown as C. */
static void desc_of(char *d, size_t cap, const char *pre, DWORD r, const WCHAR *out, DWORD n, WCHAR c)
{
    char tmp[200];
    size_t k = 0;
    DWORD i;

    if (r != 0) {
        sprintf(d, "%s%s", pre, en(r));
        return;
    }
    for (i = 0; i < n && i < 24 && k < sizeof(tmp) - 16; i++) {
        WCHAR w = out[i];
        if (w == c)
            tmp[k++] = 'C';
        else if (w >= 0x20 && w < 0x7f)
            tmp[k++] = (char)w;
        else
            k += sprintf(tmp + k, "\\x%04X", (unsigned)w);
    }
    tmp[k] = 0;
    sprintf(d, "%s%s out \"%s\" length %lu", pre, en(r), tmp, (unsigned long)n);
    (void)cap;
}

static void quote_chars(void)
{
    WCHAR in[4], out[64];
    DWORD n = 0, r;
    DWORD c;
    char usual[256], desc[256];
    struct runs s;

    in[0] = L'a';
    in[1] = L'x';
    in[2] = L'b';
    in[3] = 0;
    r = run_quote(in, 64, out, &n);
    desc_of(usual, sizeof(usual), "", r, out, n, L'x');
    memset(&s, 0, sizeof(s));
    for (c = 1; c < 128; c++) {
        in[1] = (WCHAR)c;
        r = run_quote(in, 64, out, &n);
        desc_of(desc, sizeof(desc), "", r, out, n, (WCHAR)c);
        runs_feed(&s, "DsQuoteRdnValueW", usual, c, desc);
    }
    runs_close(&s, "DsQuoteRdnValueW", usual);
}

static void quote_cases(void)
{
    show_quote(L"Smith", 64);
    show_quote(L"Smith, John", 64);
    show_quote(L"", 64);
    show_quote(L" Smith", 64);
    show_quote(L"Smith ", 64);
    show_quote(L"#Smith", 64);
    show_quote(L"a+b", 64);
    show_quote(L"a\"b", 64);
    show_quote(L"a\\b", 64);
    show_quote(L"a<b>c", 64);
    show_quote(L"a;b", 64);
    show_quote(L"a=b", 64);
    show_quote(L"Smith, John", 5);   /* too small for the quoted result */
    show_quote(L"Smith", 0);         /* zero capacity */

    /* Every ASCII character inside a value: runs that differ from a plain letter. */
    quote_chars();
}

/* ---- ntdsapi: DsUnquoteRdnValueW ---- */

static DWORD run_unq(const WCHAR *in, DWORD cap, WCHAR *out, DWORD *pn)
{
    DWORD n = cap, r;

    memset(out, 0, 64 * sizeof(WCHAR));
    r = p_uqt((DWORD)wcslen(in), in, &n, out);
    *pn = n;
    return r;
}

static void show_unq(const WCHAR *in, DWORD cap)
{
    WCHAR out[64];
    DWORD n = 0, r;

    r = run_unq(in, cap, out, &n);
    printf("DsUnquoteRdnValueW: in ");
    pws(in, (DWORD)wcslen(in));
    printf(" cap %lu -> %s, length %lu", (unsigned long)cap, en(r), (unsigned long)n);
    if (r == 0) {
        printf(", out ");
        pws(out, n > 63 ? 63 : n);
    }
    printf("\n");
}

/* Build "a" c "b" (form 0), "a\" c "b" (form 1) or "\"a" c "b\"" (form 2). */
static DWORD make_form(WCHAR *d, int form, WCHAR c)
{
    DWORD k = 0;

    if (form == 2)
        d[k++] = L'"';
    d[k++] = L'a';
    if (form == 1)
        d[k++] = L'\\';
    d[k++] = c;
    d[k++] = L'b';
    if (form == 2)
        d[k++] = L'"';
    d[k] = 0;
    return k;
}

static void unq_form_runs(int form, const char *pre)
{
    WCHAR in[8], out[64];
    DWORD n = 0, r, c;
    char usual[256], desc[256];
    struct runs s;

    make_form(in, form, L'x');
    r = run_unq(in, 64, out, &n);
    desc_of(usual, sizeof(usual), pre, r, out, n, L'x');
    memset(&s, 0, sizeof(s));
    for (c = 1; c < 128; c++) {
        make_form(in, form, (WCHAR)c);
        r = run_unq(in, 64, out, &n);
        desc_of(desc, sizeof(desc), pre, r, out, n, (WCHAR)c);
        runs_feed(&s, "DsUnquoteRdnValueW", usual, c, desc);
    }
    runs_close(&s, "DsUnquoteRdnValueW", usual);
}

static void unq_cases(void)
{
    static const WCHAR *cases[] = {
        L"Smith", L"\"Smith, John\"", L"Smith\\, John", L"  Smith  ",
        L"  \"Smith\"  ", L"\\89", L"\\2C", L"#04024142", L"#zz", L"#0",
        L"\\a", L"\\", L"", L"\"Smith", L"Smith\"", L"a\"b", L"\"a\"b\"",
        L"\"a\\\"b\"", L"\"a\"x", L"  a\\ "
    };
    DWORD i;

    for (i = 0; i < sizeof(cases) / sizeof(cases[0]); i++)
        show_unq(cases[i], 64);

    show_unq(L"Smith, John", 64);
    show_unq(L"Smith", 2);     /* too small */
    show_unq(L"Smith", 0);     /* zero capacity */

}



/* ---- ntdsapi: DsGetRdnW ---- */

static void getrdn_walk(const WCHAR *dn)
{
    const WCHAR *p = dn, *key, *val;
    DWORD cdn = (DWORD)wcslen(dn), ckey, cval, r;
    int step;

    printf("DsGetRdnW: walk of ");
    pws(dn, cdn);
    printf(" (%lu chars)\n", (unsigned long)cdn);
    for (step = 0; step < 8; step++) {
        key = val = NULL;
        ckey = cval = 0;
        r = p_getrdn(&p, &cdn, &key, &ckey, &val, &cval);
        printf("DsGetRdnW: step %d -> %s", step, en(r));
        if (r == 0) {
            printf(", key ");
            pws(key, ckey);
            printf(", value ");
            pws(val, cval);
        }
        printf(", rest %lu, offset %lu\n", (unsigned long)cdn, (unsigned long)(p - dn));
        if (r != 0 || cdn == 0)
            break;
    }
}

static void getrdn_cases(void)
{
    static const WCHAR *dns[] = {
        L"cn=Smith,dc=corp,dc=fabrikam,dc=com", L"cn=a\\,b,dc=x", L"cn=\"a,b\",dc=x",
        L"cn=", L"=x", L"cnx", L"", L"cn=a+sn=b,dc=x", L"cn=x,", L"cn=Smith",
        L"cn=a\\2Cb", L"cn=#0402", L"cn=x\\", L"cn=\"a", L"cn=a\"b", L"cn=a\nb"
    };
    const WCHAR *p;
    DWORD cdn, ckey = 0, cval = 0, r;
    const WCHAR *key = NULL, *val = NULL;
    DWORD i;

    for (i = 0; i < sizeof(dns) / sizeof(dns[0]); i++)
        getrdn_walk(dns[i]);

    /* A zero count on entry: nothing to parse. */
    p = L"cn=x,dc=y";
    cdn = 0;
    r = p_getrdn(&p, &cdn, &key, &ckey, &val, &cval);
    printf("DsGetRdnW: zero count on entry -> %s, rest %lu\n", en(r), (unsigned long)cdn);
}

/* ---- ntdsapi: DsCrackUnquotedMangledRdnW / A ---- */

struct crack_case {
    const WCHAR *s;
    DWORD cch;
};

/* The sentinel 0xFFFFFFFF means: the whole string. */
static DWORD cch_of(const WCHAR *s, DWORD cch)
{
    return cch == 0xFFFFFFFFUL ? (DWORD)wcslen(s) : cch;
}

static void crack_print(const WCHAR *s, DWORD cch, BOOL ok, const GUID *g, DWORD m, const GUID *gsent, DWORD msent)
{
    printf("DsCrackUnquotedMangledRdnW: in ");
    pws(s, cch == 0xFFFFFFFFUL ? (DWORD)wcslen(s) : cch);
    printf(" -> %s", ok ? "TRUE" : "FALSE");
    if (g) {
        printf(", guid ");
        if (memcmp(g, gsent, sizeof(GUID)) == 0)
            printf("unchanged");
        else
            pguid(g);
    }
    if (m != msent)
        printf(", mangle %s", mangle_text(m));
    else if (ok)
        printf(", mangle unchanged");
    printf("\n");
}

static void crack_cases(void)
{
    static const struct crack_case cases[] = {
        { L"Smith\nDEL:" GS, 0xFFFFFFFFUL },
        { L"Smith\nCNF:" GS, 0xFFFFFFFFUL },
        { L"Smith", 0xFFFFFFFFUL },
        { L"Smith\nDEL:" GS, 10 },
        { L"Smith\nDEL:" GS, 6 },
        { L"Smith\nDEL:1234", 0xFFFFFFFFUL },
        { L"Smith\nXXX:" GS, 0xFFFFFFFFUL },
        { L"Smith DEL:" GS, 0xFFFFFFFFUL },
        { L"Smith\ndel:" GS, 0xFFFFFFFFUL },
        { L"Smith\nDEL:{" GS L"}", 0xFFFFFFFFUL },
        { L"Smith\nDEL:12345678-1234-1234-1234-123456789ABC", 0xFFFFFFFFUL },
        { L"Smith\nDEL:12345678123412341234123456789abc", 0xFFFFFFFFUL },
        { L"Smith\nDEL:" GS L"x", 0xFFFFFFFFUL },
        { L"\nDEL:" GS, 0xFFFFFFFFUL },
        { L"Smith\nDEL:" GS, 0 },
        { L"", 0 },
    };
    GUID g, gsent;
    DWORD m, msent = 0x55555555UL, i;
    BOOL ok;

    memset(&gsent, 0xAA, sizeof(gsent));
    for (i = 0; i < sizeof(cases) / sizeof(cases[0]); i++) {
        memset(&g, 0xAA, sizeof(g));
        m = msent;
        ok = p_crw(cases[i].s, cch_of(cases[i].s, cases[i].cch), &g, &m);
        crack_print(cases[i].s, cases[i].cch, ok, &g, m, &gsent, msent);
    }

    /* Optional output pointers may be NULL. */
    m = msent;
    ok = p_crw(L"Smith\nDEL:" GS, (DWORD)wcslen(L"Smith\nDEL:" GS), NULL, &m);
    printf("DsCrackUnquotedMangledRdnW: guid NULL, mangle kept -> %s, mangle %s\n",
           ok ? "TRUE" : "FALSE", mangle_text(m));
    memset(&g, 0xAA, sizeof(g));
    ok = p_crw(L"Smith\nCNF:" GS, (DWORD)wcslen(L"Smith\nCNF:" GS), &g, NULL);
    printf("DsCrackUnquotedMangledRdnW: mangle NULL, guid kept -> %s, guid ", ok ? "TRUE" : "FALSE");
    if (memcmp(&g, &gsent, sizeof(g)) == 0)
        printf("unchanged\n");
    else
        {  pguid(&g); printf("\n"); }
    ok = p_crw(L"Smith\nCNF:" GS, (DWORD)wcslen(L"Smith\nCNF:" GS), NULL, NULL);
    printf("DsCrackUnquotedMangledRdnW: both NULL -> %s\n", ok ? "TRUE" : "FALSE");

    /* The separator between name and marker: print the ones that are not FALSE. */
    {
        WCHAR s[64];
        WCHAR c;
        for (c = 1; c < 128; c++) {
            wcscpy(s, L"Smith");
            s[5] = c;
            s[6] = 0;
            wcscat(s, L"DEL:" GS);
            memset(&g, 0xAA, sizeof(g));
            m = msent;
            ok = p_crw(s, (DWORD)wcslen(s), &g, &m);
            if (ok)
                printf("DsCrackUnquotedMangledRdnW: separator char 0x%02X: TRUE, mangle %s\n",
                       (unsigned)c, mangle_text(m));
        }
    }
}

/* Print an ASCII string with escapes for control characters. */
static void pas(const char *s)
{
    putchar('"');
    for (; *s; s++) {
        unsigned char c = (unsigned char)*s;
        if (c == '"')
            printf("\\q");
        else if (c >= 0x20 && c < 0x7f)
            putchar(c);
        else
            printf("\\x%02X", (unsigned)c);
    }
    putchar('"');
}

static void crack_cases_a(void)
{
    static const char *cases[] = {
        "Smith\nDEL:" GSA, "Smith\nCNF:" GSA, "Smith", "Smith\nXXX:" GSA,
        "Smith DEL:" GSA, "\nDEL:" GSA, ""
    };
    GUID g;
    DWORD m, i;
    BOOL ok;

    for (i = 0; i < sizeof(cases) / sizeof(cases[0]); i++) {
        memset(&g, 0xAA, sizeof(g));
        m = 0x55555555UL;
        ok = p_cra(cases[i], (DWORD)strlen(cases[i]), &g, &m);
        printf("DsCrackUnquotedMangledRdnA: in ");
        pas(cases[i]);
        printf(" -> %s", ok ? "TRUE" : "FALSE");
        if (ok) {
            printf(", guid ");
            pguid(&g);
            printf(", mangle %s", mangle_text(m));
        }
        printf("\n");
    }
    m = 0x55555555UL;
    ok = p_cra("Smith\nDEL:" GSA, 10, NULL, &m);
    printf("DsCrackUnquotedMangledRdnA: cch 10 guid NULL -> %s, mangle %s\n", ok ? "TRUE" : "FALSE", mangle_text(m));
}

/* ---- ntdsapi: DsIsMangledDnW, DsIsMangledRdnValueW ---- */

static void isdn_cases(void)
{
    DWORD e;
    BOOL ok;
    static const WCHAR *dns[] = {
        L"cn=Smith\nDEL:" GS L",dc=x", L"cn=Smith\nCNF:" GS L",dc=x", L"cn=Smith,dc=x",
        L"cn=\"Smith\nDEL:" GS L"\",dc=x", L"", L"Smith\nDEL:" GS
    };
    DWORD i;

    for (i = 0; i < sizeof(dns) / sizeof(dns[0]); i++) {
        for (e = 0; e <= 2; e++) {
            ok = p_isdn(dns[i], e);
            printf("DsIsMangledDnW: ");
            pws(dns[i], (DWORD)wcslen(dns[i]));
            printf(" for %s -> %s\n", mangle_text(e), ok ? "TRUE" : "FALSE");
        }
    }

    /* Every mangle value on a deleted-RDN DN and on a conflict DN: print the TRUE ones. */
    for (e = 0; e < 256; e++) {
        ok = p_isdn(L"cn=Smith\nDEL:" GS L",dc=x", e);
        if (ok)
            printf("DsIsMangledDnW: deleted DN is mangled for value %lu -> TRUE\n", (unsigned long)e);
    }
    for (e = 0; e < 256; e++) {
        ok = p_isdn(L"cn=Smith\nCNF:" GS L",dc=x", e);
        if (ok)
            printf("DsIsMangledDnW: conflict DN is mangled for value %lu -> TRUE\n", (unsigned long)e);
    }
}

static void isrdn_cases(void)
{
    DWORD e;
    BOOL ok;

    ok = p_isrdn(L"Smith\nDEL:" GS, (DWORD)wcslen(L"Smith\nDEL:" GS), 1);
    printf("DsIsMangledRdnValueW: full deletion RDN, mangle 1 -> %s\n", ok ? "TRUE" : "FALSE");
    ok = p_isrdn(L"Smith\nDEL:" GS, (DWORD)wcslen(L"Smith\nDEL:" GS), 2);
    printf("DsIsMangledRdnValueW: full deletion RDN, mangle 2 -> %s\n", ok ? "TRUE" : "FALSE");
    ok = p_isrdn(L"Smith\nCNF:" GS, (DWORD)wcslen(L"Smith\nCNF:" GS), 2);
    printf("DsIsMangledRdnValueW: full conflict RDN, mangle 2 -> %s\n", ok ? "TRUE" : "FALSE");
    ok = p_isrdn(L"Smith\nDEL:" GS, 10, 1);
    printf("DsIsMangledRdnValueW: cRdn cut before the GUID, mangle 1 -> %s\n", ok ? "TRUE" : "FALSE");
    ok = p_isrdn(L"Smith", 5, 1);
    printf("DsIsMangledRdnValueW: plain value, mangle 1 -> %s\n", ok ? "TRUE" : "FALSE");
    ok = p_isrdn(L"Smith\nDEL:" GS, 0, 1);
    printf("DsIsMangledRdnValueW: cRdn 0, mangle 1 -> %s\n", ok ? "TRUE" : "FALSE");
    ok = p_isrdn(L"\"Smith\nDEL:" GS L"\"", (DWORD)wcslen(L"\"Smith\nDEL:" GS L"\""), 1);
    printf("DsIsMangledRdnValueW: quoted deletion value, mangle 1 -> %s\n", ok ? "TRUE" : "FALSE");
    ok = p_isrdn(L"cn=Smith\nDEL:" GS, (DWORD)wcslen(L"cn=Smith\nDEL:" GS), 1);
    printf("DsIsMangledRdnValueW: value with key text, mangle 1 -> %s\n", ok ? "TRUE" : "FALSE");

    for (e = 0; e < 256; e++) {
        ok = p_isrdn(L"Smith\nDEL:" GS, (DWORD)wcslen(L"Smith\nDEL:" GS), e);
        if (ok)
            printf("DsIsMangledRdnValueW: deletion value is mangled for value %lu -> TRUE\n", (unsigned long)e);
    }
    for (e = 0; e < 256; e++) {
        ok = p_isrdn(L"Smith\nCNF:" GS, (DWORD)wcslen(L"Smith\nCNF:" GS), e);
        if (ok)
            printf("DsIsMangledRdnValueW: conflict value is mangled for value %lu -> TRUE\n", (unsigned long)e);
    }
}

/* ---- netapi32: local groups ---- */

/* ---- netapi32: users (no account is created or changed) ---- */

/* ---- netapi32: connections (local only) ---- */

/* ---- netapi32: NetUnjoinDomain, only with options that do nothing on a workgroup machine ---- */

/* ---- main ---- */

int main(void)
{
    HMODULE nd;

    /* Unbuffered, so that the last lines survive a crash. */
    setvbuf(stdout, NULL, _IONBF, 0);
    nd = LoadLibraryA("ntdsapi.dll");

    LOAD(nd, DsCrackUnquotedMangledRdnW, p_crw, PFN_CRW);
    LOAD(nd, DsCrackUnquotedMangledRdnA, p_cra, PFN_CRA);
    LOAD(nd, DsGetRdnW, p_getrdn, PFN_GETRDN);
    LOAD(nd, DsQuoteRdnValueW, p_qt, PFN_QT);
    LOAD(nd, DsUnquoteRdnValueW, p_uqt, PFN_UQT);
    LOAD(nd, DsIsMangledDnW, p_isdn, PFN_ISDN);
    LOAD(nd, DsIsMangledRdnValueW, p_isrdn, PFN_ISRDN);

    if (p_qt)
        SECTION(7, quote_cases());
    if (p_uqt) {
        SECTION(8, unq_cases());
        SECTION(9, unq_form_runs(0, "plain form "));
        SECTION(10, unq_form_runs(1, "escaped form "));
        SECTION(11, unq_form_runs(2, "quoted form "));
    }
    if (p_getrdn)
        SECTION(12, getrdn_cases());
    if (p_crw)
        SECTION(13, crack_cases());
    if (p_cra)
        SECTION(13, crack_cases_a());
    if (p_isdn)
        SECTION(14, isdn_cases());
    if (p_isrdn)
        SECTION(14, isrdn_cases());

    return 0;
}
