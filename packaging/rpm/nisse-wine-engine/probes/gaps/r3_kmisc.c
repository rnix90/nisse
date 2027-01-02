/* SPDX-License-Identifier: LGPL-2.1-or-later */

/* Tests for the kernel32/kernelbase functions of group r3_kmisc. */

#define _WIN32_WINNT 0x0A00
#define WINVER 0x0A00
#include <windows.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <stdarg.h>

/* one line, one write: unbuffered stdout costs a write per piece of a line */
static int outp(const char *fmt, ...)
{
    char buf[8192];
    va_list ap;
    int n;
    va_start(ap, fmt);
    n = vsnprintf(buf, sizeof(buf), fmt, ap);
    va_end(ap);
    fputs(buf, stdout);
    return n;
}

static int skip(const char *name)
{
    char a[4000], b[200];
    if (!GetEnvironmentVariableA("GAP_LEFT", a, sizeof(a))) return 0;
    sprintf(b, ",%s,", name);
    return strstr(a, b) != NULL;
}

typedef int (WINAPI *fn_GetStringScripts)(DWORD, LPCWSTR, int, LPWSTR, int);
typedef BOOL (WINAPI *fn_VerifyScripts)(DWORD, LPCWSTR, int, LPCWSTR, int);
typedef BOOL (WINAPI *fn_SetThreadpoolWaitEx)(PTP_WAIT, HANDLE, PFILETIME, PVOID);
typedef BOOL (WINAPI *fn_SetThreadpoolTimerEx)(PTP_TIMER, PFILETIME, DWORD, DWORD);
typedef DWORD (WINAPI *fn_OfferVirtualMemory)(PVOID, SIZE_T, DWORD);
typedef DWORD (WINAPI *fn_ReclaimVirtualMemory)(const void *, SIZE_T);
typedef DWORD (WINAPI *fn_DiscardVirtualMemory)(PVOID, SIZE_T);
typedef BOOL (WINAPI *fn_CheckTokenMembershipEx)(HANDLE, PSID, DWORD, PBOOL);
typedef BOOL (WINAPI *fn_GetThreadSelectedCpuSets)(HANDLE, PULONG, ULONG, PULONG);
typedef BOOL (WINAPI *fn_SetThreadSelectedCpuSets)(HANDLE, const ULONG *, ULONG);
typedef BOOL (WINAPI *fn_QueryIdleProcessorCycleTimeEx)(USHORT, PULONG, PULONG64);
typedef BOOL (WINAPI *fn_GetSystemCpuSetInformation)(SYSTEM_CPU_SET_INFORMATION *, ULONG, PULONG, HANDLE, ULONG);

static fn_GetStringScripts pGetStringScripts;
static fn_VerifyScripts pVerifyScripts;
static fn_SetThreadpoolWaitEx pSetThreadpoolWaitEx;
static fn_SetThreadpoolTimerEx pSetThreadpoolTimerEx;
static fn_OfferVirtualMemory pOfferVirtualMemory;
static fn_ReclaimVirtualMemory pReclaimVirtualMemory;
static fn_DiscardVirtualMemory pDiscardVirtualMemory;
static fn_CheckTokenMembershipEx pCheckTokenMembershipEx;
static fn_GetThreadSelectedCpuSets pGetThreadSelectedCpuSets;
static fn_SetThreadSelectedCpuSets pSetThreadSelectedCpuSets;
static fn_QueryIdleProcessorCycleTimeEx pQueryIdleProcessorCycleTimeEx;
static fn_GetSystemCpuSetInformation pGetSystemCpuSetInformation;

static HMODULE k32;

#define LOADFN(var, type, name) do { \
    var = (type)GetProcAddress(k32, name); \
    if (!var) outp("%s: missing\n", name); \
} while (0)

/* ASCII helpers: convert and print UTF-16 text that holds only ASCII or '?' */
static void a2w(const char *s, WCHAR *d)
{
    while ((*d++ = (WCHAR)(unsigned char)*s++));
}

static void w2a(const WCHAR *s, char *d, size_t dn)
{
    size_t i;
    for (i = 0; s[i] && i + 1 < dn; i++) d[i] = s[i] < 128 ? (char)s[i] : '?';
    d[i] = 0;
}

static int wlen(const WCHAR *s)
{
    int n = 0;
    while (s[n]) n++;
    return n;
}

/* ===================================================================== */
/* GetStringScripts and VerifyScripts                                     */
/* ===================================================================== */

static const WCHAR in_ascii[] = {'M','i','c','r','o','s','o','f','t','.','c','o','m',0};
static const WCHAR in_ni_pre[] = {'N','i',0x00F1,'o',0};
static const WCHAR in_ni_dec[] = {'N','i','n',0x0303,'o',0};
static const WCHAR in_spoof[] = {'S','p',0x043E,0x043E,'f',0};
static const WCHAR in_cyr_lat[] = {0x0430,'a',0};
static const WCHAR in_lat_cyr[] = {'a',0x0430,0};
static const WCHAR in_cyr[] = {0x0430,0x0431,0};
static const WCHAR in_kana[] = {0x3042,0x30A2,0x4E00,0};
static const WCHAR in_common[] = {' ','.','1',0};
static const WCHAR in_inherit[] = {0x0300,0};
static const WCHAR in_unassigned[] = {0xF000,0};
static const WCHAR in_arabic[] = {0x0627,0x0628,0};
static const WCHAR in_emoji[] = {0xD83D,0xDE00,0};
static const WCHAR in_empty[] = {0};

static const struct { const char *name; const WCHAR *s; } gss_in[] = {
    {"Microsoft.com", in_ascii},
    {"Ni-precomposed", in_ni_pre},
    {"Ni-decomposed", in_ni_dec},
    {"Spoof-cyrillic-o", in_spoof},
    {"cyrillic-then-latin", in_cyr_lat},
    {"latin-then-cyrillic", in_lat_cyr},
    {"cyrillic-letters", in_cyr},
    {"kana-and-han", in_kana},
    {"common-only", in_common},
    {"inherited-only", in_inherit},
    {"unassigned-F000", in_unassigned},
    {"arabic", in_arabic},
    {"emoji-surrogate-pair", in_emoji},
    {"empty", in_empty},
};

/* one call; the last error is set to 0xdeadbeef first */
static int gss_call(DWORD fl, const WCHAR *in, int cin, WCHAR *out, int cout, DWORD *err)
{
    int r;
    SetLastError(0xdeadbeef);
    r = pGetStringScripts(fl, in, cin, out, cout);
    *err = GetLastError();
    return r;
}

/* text of one answer: the scripts, "(none)", or "error N" */
static void gss_text(int r, DWORD err, const WCHAR *out, int cout, char *d, size_t dn)
{
    if (r == 0) { sprintf(d, "error %lu", (unsigned long)err); return; }
    if (cout == 0) { strcpy(d, ""); return; }
    if (out[0] == 0) { strcpy(d, "(none)"); return; }
    w2a(out, d, dn);
}

static void gss_answer(DWORD fl, const WCHAR *in, int cin, char *d, size_t dn)
{
    WCHAR out[64];
    DWORD err;
    int r = gss_call(fl, in, cin, out, 64, &err);
    gss_text(r, err, out, 64, d, dn);
}

/* a run of code points with the same answer, printed when it ends */
struct gss_run {
    int open;
    int start;
    int last;
    char text[600];
};

/* sweep lines are collected here and written once: a write per line is slow */
static char *sw_buf;
static size_t sw_len, sw_cap;

static void sw_add(const char *t)
{
    size_t n = strlen(t);
    if (sw_len + n + 1 > sw_cap) {
        size_t cap = sw_cap ? sw_cap * 2 : 65536;
        char *nb;
        while (cap < sw_len + n + 1) cap *= 2;
        nb = realloc(sw_buf, cap);
        if (!nb) return;
        sw_buf = nb;
        sw_cap = cap;
    }
    memcpy(sw_buf + sw_len, t, n);
    sw_len += n;
    sw_buf[sw_len] = 0;
}

static void gss_flush(struct gss_run *g, DWORD fl)
{
    char t[700];
    if (!g->open) return;
    sprintf(t, "GetStringScripts: flags 0x%lx U+%04X-U+%04X %s\n", (unsigned long)fl,
            (unsigned)g->start, (unsigned)g->last, g->text);
    sw_add(t);
    g->open = 0;
}

static void gss_open(struct gss_run *g, int cp, const char *text)
{
    strcpy(g->text, text);
    g->start = g->last = cp;
    g->open = 1;
}

/* one raw answer: return value, last error and the output units */
struct gss_raw {
    int r;
    DWORD e;
    WCHAR out[64];
};

static void gss_raw_get(DWORD fl, const WCHAR *in, int n, struct gss_raw *x)
{
    memset(x->out, 0, sizeof(x->out));
    x->r = gss_call(fl, in, n, x->out, 64, &x->e);
}

static int gss_raw_eq(const struct gss_raw *a, const struct gss_raw *b)
{
    return a->r == b->r && a->e == b->e && !memcmp(a->out, b->out, sizeof(a->out));
}

static void gss_raw_text(const struct gss_raw *x, char *d, size_t dn)
{
    gss_text(x->r, x->e, x->out, 64, d, dn);
}

/* every code point 0..10FFFF: flags 0 in full, and the other flag where it differs */
static void gss_sweep(DWORD fl)
{
    struct gss_run g0, gf;
    struct gss_raw r0, rf, p0, pr0, pf;
    int cp, have0 = 0;
    char t[600];
    memset(&g0, 0, sizeof(g0));
    memset(&gf, 0, sizeof(gf));
    memset(&p0, 0, sizeof(p0));
    memset(&pr0, 0, sizeof(pr0));
    memset(&pf, 0, sizeof(pf));
    for (cp = 0; cp <= 0x10FFFF; cp++) {
        WCHAR u[2];
        int n;
        if (cp < 0x10000) { u[0] = (WCHAR)cp; n = 1; }
        else {
            u[0] = (WCHAR)(0xD800 + ((cp - 0x10000) >> 10));
            u[1] = (WCHAR)(0xDC00 + ((cp - 0x10000) & 0x3FF));
            n = 2;
        }
        gss_raw_get(0, u, n, &r0);
        if (!have0 || !gss_raw_eq(&r0, &p0)) {
            gss_flush(&g0, 0);
            gss_raw_text(&r0, t, sizeof(t));
            gss_open(&g0, cp, t);
            p0 = r0;
            have0 = 1;
        }
        g0.last = cp;
        if (fl) {
            gss_raw_get(fl, u, n, &rf);
            if (gss_raw_eq(&rf, &r0)) {
                gss_flush(&gf, fl);
            } else {
                if (!gf.open || !gss_raw_eq(&rf, &pf) || !gss_raw_eq(&r0, &pr0)) {
                    char a[256], b[256];
                    gss_flush(&gf, fl);
                    gss_raw_text(&rf, a, sizeof(a));
                    gss_raw_text(&r0, b, sizeof(b));
                    sprintf(t, "%s (flags 0: %s)", a, b);
                    gss_open(&gf, cp, t);
                    pf = rf;
                    pr0 = r0;
                }
                gf.last = cp;
            }
        }
    }
    gss_flush(&g0, 0);
    gss_flush(&gf, fl);
    fputs(sw_buf ? sw_buf : "", stdout);
    sw_len = 0;
    if (sw_buf) sw_buf[0] = 0;
}

static void gss_case(const char *label, DWORD fl, const WCHAR *s, int cin, int cout)
{
    WCHAR out[256];
    DWORD e;
    int r, i;
    char t[256];
    for (i = 0; i < 256; i++) out[i] = 0xAAAA;
    r = gss_call(fl, s, cin, out, cout, &e);
    gss_text(r, e, out, cout, t, sizeof(t));
    if (r == 0)
        outp("GetStringScripts: %s flags 0x%lx cch %d cout %d -> 0 gle %lu head 0x%04X\n",
               label, (unsigned long)fl, cin, cout, (unsigned long)e, (unsigned)out[0]);
    else
        outp("GetStringScripts: %s flags 0x%lx cch %d cout %d -> %d [%s]\n",
               label, (unsigned long)fl, cin, cout, r, t);
}

static void test_gss(void)
{
    static DWORD acc[64];
    int nacc = 0, rejected = 0, i, j;
    DWORD f;
    WCHAR probe[] = {'N','i','n',0x0303,'o',0x0300,0x0430,'A',' ',0};
    char a0[256], af[256];
    DWORD sweep_flags[8];
    int nsweep = 0;

    /* every low flag value, then the single high bits and all ones */
    for (f = 0; f <= 0xFFFF; f++) {
        WCHAR out[64];
        DWORD e;
        int r = gss_call(f, probe, -1, out, 64, &e);
        if (r == 0 && e == ERROR_INVALID_FLAGS) { rejected++; continue; }
        if (nacc < 64) acc[nacc] = f;
        nacc++;
    }
    for (i = 16; i <= 31; i++) {
        WCHAR out[64];
        DWORD e;
        int r = gss_call(1UL << i, probe, -1, out, 64, &e);
        if (!(r == 0 && e == ERROR_INVALID_FLAGS)) { if (nacc < 64) acc[nacc] = 1UL << i; nacc++; }
    }
    {
        WCHAR out[64];
        DWORD e;
        int r = gss_call(0xFFFFFFFFUL, probe, -1, out, 64, &e);
        if (!(r == 0 && e == ERROR_INVALID_FLAGS)) { if (nacc < 64) acc[nacc] = 0xFFFFFFFFUL; nacc++; }
    }
    outp("GetStringScripts: rejected low flags (0..0xFFFF) %d\n", rejected);
    outp("GetStringScripts: accepted flags (%d):", nacc);
    for (i = 0; i < nacc && i < 64; i++) outp(" 0x%lx", (unsigned long)acc[i]);
    outp("\n");

    gss_answer(0, probe, -1, a0, sizeof(a0));
    outp("GetStringScripts: probe flags 0x0 -> %s\n", a0);
    for (i = 0; i < nacc && i < 64; i++) {
        if (acc[i] == 0) continue;
        gss_answer(acc[i], probe, -1, af, sizeof(af));
        outp("GetStringScripts: probe flags 0x%lx -> %s\n", (unsigned long)acc[i], af);
        if (strcmp(a0, af) && nsweep < 8) sweep_flags[nsweep++] = acc[i];
    }

    if (!skip("GetStringScripts")) {
        /* fixed inputs, output sizes and count sizes */
        for (i = 0; i < (int)(sizeof(gss_in) / sizeof(gss_in[0])); i++) {
            const WCHAR *s = gss_in[i].s;
            int n = wlen(s);
            DWORD req_e;
            int req;
            char lab[64];
            sprintf(lab, "%s", gss_in[i].name);
            gss_case(lab, 0, s, -1, 256);
            if (n > 0) gss_case(lab, 0, s, n, 256);
            gss_case(lab, 0, s, n + 1, 256);
            gss_case(lab, 0, s, 0, 256);
            gss_case(lab, 0, s, -1, 0);
            gss_case(lab, 0, s, -1, 1);
            req = gss_call(0, s, -1, NULL, 0, &req_e);
            outp("GetStringScripts: %s required size with NULL buffer -> %d gle %lu\n",
                   lab, req, (unsigned long)req_e);
            if (req > 1) gss_case(lab, 0, s, -1, req - 1);
            if (req > 0) gss_case(lab, 0, s, -1, req);
            for (j = 0; j < nsweep && j < 3; j++) gss_case(lab, sweep_flags[j], s, -1, 256);
        }
        /* NULL string with zero count, invalid count, NULL buffer with a size */
        {
            WCHAR out[64];
            DWORD e;
            int r = gss_call(0, NULL, 0, out, 64, &e);
            outp("GetStringScripts: NULL string cch 0 -> %d gle %lu\n", r, (unsigned long)e);
            r = gss_call(0, in_ascii, -2, out, 64, &e);
            outp("GetStringScripts: cch -2 -> %d gle %lu\n", r, (unsigned long)e);
            r = gss_call(0, in_ascii, -1, NULL, 16, &e);
            outp("GetStringScripts: NULL buffer cout 16 -> %d gle %lu\n", r, (unsigned long)e);
            r = gss_call(0, in_ascii, -1, out, -1, &e);
            outp("GetStringScripts: cout -1 -> %d gle %lu\n", r, (unsigned long)e);
        }
        /* every code point: flags 0 in full, other flags only where they differ */
        gss_sweep(0);
        for (j = 0; j < nsweep; j++) {
            outp("GetStringScripts: sweep flags 0x%lx\n", (unsigned long)sweep_flags[j]);
            gss_sweep(sweep_flags[j]);
        }
    } else {
        outp("GetStringScripts: left out by GAP_LEFT, not called\n");
    }
}

static void vs_run(const char *loc, const char *tst, int ct, DWORD fl)
{
    WCHAR l[128], t[128];
    BOOL r;
    DWORD e;
    a2w(loc, l);
    a2w(tst, t);
    SetLastError(0xdeadbeef);
    r = pVerifyScripts(fl, l, -1, t, ct);
    e = GetLastError();
    if (r)
        outp("VerifyScripts: locale \"%s\" test \"%s\" cch %d flags 0x%lx -> TRUE\n",
               loc, tst, ct, (unsigned long)fl);
    else
        outp("VerifyScripts: locale \"%s\" test \"%s\" cch %d flags 0x%lx -> FALSE gle %lu\n",
               loc, tst, ct, (unsigned long)fl, (unsigned long)e);
}

static void vs_rows(DWORD fl)
{
    vs_run("Hani;Hira;Kana;", "Hani;", -1, fl);
    vs_run("Hani;Hira;Kana;", "Hani;Latn;", -1, fl);
    vs_run("Hani;Hira;Kana;", "Cyrl;", -1, fl);
    vs_run("Hani;", "Hani;Hira;Kana;", -1, fl);
    vs_run("Hani;Hira;Kana;", "Cyrl", -1, fl);
    vs_run("Hani;Hira;Kana;", "", -1, fl);
    vs_run("Latn;Cyrl;", "Latn;", -1, fl);
    vs_run("Latn;", "Latn;Cyrl;", -1, fl);
    vs_run("Hani;Hira;Kana;", "Hani;Hani;", -1, fl);
    vs_run("Latn;Cyrl;", "Latn", -1, fl);
    vs_run("Latn;Cyrl;", "Latn;;", -1, fl);
    vs_run("Latn;Cyrl;", "latn;", -1, fl);
    vs_run("Latn;Cyrl;", "Lat;", -1, fl);
    vs_run("Latn;Cyrl;", "Latnn;", -1, fl);
    vs_run("Latn;Cyrl;", "Zzzz;", -1, fl);
    vs_run("Latn;Cyrl;", "Cyrl;Latn;", -1, fl);
    vs_run("Cyrl;Latn;", "Latn;Cyrl;", -1, fl);
    vs_run("Latn;", "Hani;", -1, fl);
    vs_run("Latn;", "Latn;", -1, fl);
    vs_run(";", ";", -1, fl);
}

static void test_vs(void)
{
    static DWORD acc[64];
    int nacc = 0, rejected = 0, i, j;
    DWORD f;
    WCHAR loc[] = {'H','a','n','i',';','H','i','r','a',';','K','a','n','a',';',0};
    WCHAR tst[] = {'H','a','n','i',';','L','a','t','n',';',0};
    DWORD sweep_dummy;
    (void)sweep_dummy;

    for (f = 0; f <= 0xFFFF; f++) {
        BOOL r;
        DWORD e;
        SetLastError(0xdeadbeef);
        r = pVerifyScripts(f, loc, -1, tst, -1);
        e = GetLastError();
        if (!r && e == ERROR_INVALID_FLAGS) { rejected++; continue; }
        if (nacc < 64) acc[nacc] = f;
        nacc++;
    }
    for (i = 16; i <= 31; i++) {
        BOOL r;
        DWORD e;
        SetLastError(0xdeadbeef);
        r = pVerifyScripts(1UL << i, loc, -1, tst, -1);
        e = GetLastError();
        if (!(!r && e == ERROR_INVALID_FLAGS)) { if (nacc < 64) acc[nacc] = 1UL << i; nacc++; }
    }
    {
        BOOL r;
        DWORD e;
        SetLastError(0xdeadbeef);
        r = pVerifyScripts(0xFFFFFFFFUL, loc, -1, tst, -1);
        e = GetLastError();
        if (!(!r && e == ERROR_INVALID_FLAGS)) { if (nacc < 64) acc[nacc] = 0xFFFFFFFFUL; nacc++; }
    }
    outp("VerifyScripts: rejected low flags (0..0xFFFF) %d\n", rejected);
    outp("VerifyScripts: accepted flags (%d):", nacc);
    for (i = 0; i < nacc && i < 64; i++) outp(" 0x%lx", (unsigned long)acc[i]);
    outp("\n");

    if (skip("VerifyScripts")) {
        outp("VerifyScripts: left out by GAP_LEFT, not called\n");
        return;
    }

    vs_rows(0);
    for (i = 0; i < nacc && i < 64; i++) {
        if (acc[i] == 0) continue;
        vs_rows(acc[i]);
    }

    /* cut test lists and missing sizes */
    for (j = 1; j <= 10; j++) vs_run("Hani;Hira;Kana;", "Hani;Hira;", j, 0);
    {
        BOOL r;
        DWORD e;
        SetLastError(0xdeadbeef);
        r = pVerifyScripts(0, NULL, 0, NULL, 0);
        e = GetLastError();
        outp("VerifyScripts: NULL lists cch 0 -> %s gle %lu\n", r ? "TRUE" : "FALSE", (unsigned long)e);
        SetLastError(0xdeadbeef);
        r = pVerifyScripts(0, loc, 0, tst, -1);
        e = GetLastError();
        outp("VerifyScripts: locale cch 0 -> %s gle %lu\n", r ? "TRUE" : "FALSE", (unsigned long)e);
        SetLastError(0xdeadbeef);
        r = pVerifyScripts(0, loc, -1, tst, 0);
        e = GetLastError();
        outp("VerifyScripts: test cch 0 -> %s gle %lu\n", r ? "TRUE" : "FALSE", (unsigned long)e);
    }

    /* real output of GetStringScripts fed back into VerifyScripts */
    if (pGetStringScripts && !skip("GetStringScripts")) {
        for (i = 0; i < (int)(sizeof(gss_in) / sizeof(gss_in[0])); i++) {
            WCHAR out[64];
            DWORD e;
            int r = gss_call(0, gss_in[i].s, -1, out, 64, &e);
            char t[256];
            if (r <= 0) {
                outp("VerifyScripts: real output for %s not available\n", gss_in[i].name);
                continue;
            }
            w2a(out, t, sizeof(t));
            outp("VerifyScripts: real output for %s is \"%s\"\n", gss_in[i].name, t);
            {
                BOOL ok;
                DWORD ge;
                WCHAR l1[] = {'L','a','t','n',';',0};
                WCHAR l2[] = {'L','a','t','n',';','C','y','r','l',';',0};
                WCHAR l3[] = {'H','a','n','i',';',0};
                SetLastError(0xdeadbeef);
                ok = pVerifyScripts(0, l1, -1, out, -1);
                ge = GetLastError();
                outp("VerifyScripts: output of %s against \"Latn;\" -> %s gle %lu\n", gss_in[i].name, ok ? "TRUE" : "FALSE", (unsigned long)ge);
                SetLastError(0xdeadbeef);
                ok = pVerifyScripts(0, l2, -1, out, -1);
                ge = GetLastError();
                outp("VerifyScripts: output of %s against \"Latn;Cyrl;\" -> %s gle %lu\n", gss_in[i].name, ok ? "TRUE" : "FALSE", (unsigned long)ge);
                SetLastError(0xdeadbeef);
                ok = pVerifyScripts(0, l3, -1, out, -1);
                ge = GetLastError();
                outp("VerifyScripts: output of %s against \"Hani;\" -> %s gle %lu\n", gss_in[i].name, ok ? "TRUE" : "FALSE", (unsigned long)ge);
            }
        }
    }
}

/* ===================================================================== */
/* SetThreadpoolWaitEx (left out of the group: needs TpSetWaitEx in ntdll) */
/* ===================================================================== */

static volatile LONG wait_hits;
static volatile LONG wait_last;

static VOID CALLBACK wait_cb(PTP_CALLBACK_INSTANCE inst, PVOID ctx, PTP_WAIT wait, TP_WAIT_RESULT res)
{
    InterlockedIncrement(&wait_hits);
    InterlockedExchange(&wait_last, (LONG)res);
}

static int poll_hits(volatile LONG *c, LONG want)
{
    DWORD t0 = GetTickCount();
    while (*c < want && GetTickCount() - t0 < 5000) Sleep(1);
    return *c >= want;
}

static const char *wait_class(LONG r)
{
    if (r == WAIT_OBJECT_0) return "signaled";
    if (r == WAIT_TIMEOUT) return "timeout";
    return "other";
}

static void test_wait(void)
{
    PTP_WAIT w;
    HANDLE ev_sig, ev_un;
    FILETIME ft;
    LARGE_INTEGER li;
    BOOL r;
    int fired;

    if (skip("SetThreadpoolWaitEx")) {
        outp("SetThreadpoolWaitEx: left out by GAP_LEFT, not called\n");
        return;
    }
    w = CreateThreadpoolWait(wait_cb, NULL, NULL);
    if (!w) { outp("SetThreadpoolWaitEx: CreateThreadpoolWait failed\n"); return; }
    ev_sig = CreateEventA(NULL, TRUE, TRUE, NULL);
    ev_un = CreateEventA(NULL, TRUE, FALSE, NULL);

    r = pSetThreadpoolWaitEx(w, NULL, NULL, NULL);
    outp("SetThreadpoolWaitEx: cancel fresh wait -> %s\n", r ? "TRUE" : "FALSE");

    InterlockedExchange(&wait_hits, 0);
    r = pSetThreadpoolWaitEx(w, ev_sig, NULL, NULL);
    outp("SetThreadpoolWaitEx: arm signaled event, no timeout -> %s\n", r ? "TRUE" : "FALSE");
    fired = poll_hits(&wait_hits, 1);
    WaitForThreadpoolWaitCallbacks(w, FALSE);
    outp("SetThreadpoolWaitEx: signaled event fired %s, result %s\n", fired ? "yes" : "no", wait_class(wait_last));

    r = pSetThreadpoolWaitEx(w, NULL, NULL, NULL);
    outp("SetThreadpoolWaitEx: cancel after firing -> %s\n", r ? "TRUE" : "FALSE");

    InterlockedExchange(&wait_hits, 0);
    li.QuadPart = -100000LL;
    ft.dwLowDateTime = li.LowPart;
    ft.dwHighDateTime = li.HighPart;
    r = pSetThreadpoolWaitEx(w, ev_un, &ft, NULL);
    outp("SetThreadpoolWaitEx: arm unsignaled event, 10 ms relative -> %s\n", r ? "TRUE" : "FALSE");
    fired = poll_hits(&wait_hits, 1);
    WaitForThreadpoolWaitCallbacks(w, FALSE);
    outp("SetThreadpoolWaitEx: relative timeout fired %s, result %s\n", fired ? "yes" : "no", wait_class(wait_last));

    InterlockedExchange(&wait_hits, 0);
    ft.dwLowDateTime = 0;
    ft.dwHighDateTime = 0;
    r = pSetThreadpoolWaitEx(w, ev_un, &ft, NULL);
    outp("SetThreadpoolWaitEx: arm unsignaled event, zero timeout -> %s\n", r ? "TRUE" : "FALSE");
    fired = poll_hits(&wait_hits, 1);
    WaitForThreadpoolWaitCallbacks(w, FALSE);
    outp("SetThreadpoolWaitEx: zero timeout fired %s, result %s\n", fired ? "yes" : "no", wait_class(wait_last));

    li.QuadPart = -100000000LL;
    ft.dwLowDateTime = li.LowPart;
    ft.dwHighDateTime = li.HighPart;
    r = pSetThreadpoolWaitEx(w, ev_un, &ft, NULL);
    outp("SetThreadpoolWaitEx: arm 10 s pending -> %s\n", r ? "TRUE" : "FALSE");
    r = pSetThreadpoolWaitEx(w, ev_un, &ft, NULL);
    outp("SetThreadpoolWaitEx: re-arm while pending -> %s\n", r ? "TRUE" : "FALSE");
    r = pSetThreadpoolWaitEx(w, NULL, NULL, NULL);
    outp("SetThreadpoolWaitEx: cancel while pending -> %s\n", r ? "TRUE" : "FALSE");
    r = pSetThreadpoolWaitEx(w, NULL, NULL, NULL);
    outp("SetThreadpoolWaitEx: cancel again -> %s\n", r ? "TRUE" : "FALSE");


    WaitForThreadpoolWaitCallbacks(w, TRUE);
    CloseThreadpoolWait(w);
    CloseHandle(ev_sig);
    CloseHandle(ev_un);
}

/* ===================================================================== */
/* SetThreadpoolTimerEx                                                  */
/* ===================================================================== */

static volatile LONG timer_hits;

static VOID CALLBACK timer_cb(PTP_CALLBACK_INSTANCE inst, PVOID ctx, PTP_TIMER timer)
{
    InterlockedIncrement(&timer_hits);
}

static void tmr_set(PTP_TIMER t, const char *label, PFILETIME due, DWORD period, DWORD window)
{
    BOOL r;
    DWORD e;
    SetLastError(0xdeadbeef);
    r = pSetThreadpoolTimerEx(t, due, period, window);
    e = GetLastError();
    if (r)
        outp("SetThreadpoolTimerEx: %s -> TRUE\n", label);
    else
        outp("SetThreadpoolTimerEx: %s -> FALSE gle %lu\n", label, (unsigned long)e);
}

static void test_timer(void)
{
    PTP_TIMER t;
    FILETIME ft;
    LARGE_INTEGER li, now;
    int fired;
    BOOL r;

    if (skip("SetThreadpoolTimerEx")) {
        outp("SetThreadpoolTimerEx: left out by GAP_LEFT, not called\n");
        return;
    }
    t = CreateThreadpoolTimer(timer_cb, NULL, NULL);
    if (!t) { outp("SetThreadpoolTimerEx: CreateThreadpoolTimer failed\n"); return; }

    tmr_set(t, "cancel fresh timer (NULL due time)", NULL, 0, 0);

    li.QuadPart = -200000000LL;
    ft.dwLowDateTime = li.LowPart;
    ft.dwHighDateTime = li.HighPart;
    tmr_set(t, "arm 20 s relative, pending", &ft, 0, 0);
    tmr_set(t, "re-arm while pending", &ft, 0, 0);
    tmr_set(t, "cancel while pending (NULL due time)", NULL, 0, 0);
    tmr_set(t, "cancel again", NULL, 0, 0);

    InterlockedExchange(&timer_hits, 0);
    ft.dwLowDateTime = 0;
    ft.dwHighDateTime = 0;
    tmr_set(t, "zero due time, no period", &ft, 0, 0);
    fired = poll_hits(&timer_hits, 1);
    WaitForThreadpoolTimerCallbacks(t, FALSE);
    outp("SetThreadpoolTimerEx: zero due time fired %s, hits %ld\n", fired ? "yes" : "no", (long)timer_hits);

    InterlockedExchange(&timer_hits, 0);
    li.QuadPart = -10000LL;
    ft.dwLowDateTime = li.LowPart;
    ft.dwHighDateTime = li.HighPart;
    tmr_set(t, "1 ms relative, no period", &ft, 0, 0);
    fired = poll_hits(&timer_hits, 1);
    WaitForThreadpoolTimerCallbacks(t, FALSE);
    outp("SetThreadpoolTimerEx: 1 ms relative fired %s, hits %ld\n", fired ? "yes" : "no", (long)timer_hits);

    InterlockedExchange(&timer_hits, 0);
    ft.dwLowDateTime = 1;
    ft.dwHighDateTime = 0;
    tmr_set(t, "absolute time 1 (in the past), no period", &ft, 0, 0);
    fired = poll_hits(&timer_hits, 1);
    WaitForThreadpoolTimerCallbacks(t, FALSE);
    outp("SetThreadpoolTimerEx: absolute past fired %s, hits %ld\n", fired ? "yes" : "no", (long)timer_hits);

    InterlockedExchange(&timer_hits, 0);
    GetSystemTimeAsFileTime(&ft);
    li.LowPart = ft.dwLowDateTime;
    li.HighPart = ft.dwHighDateTime;
    now = li;
    li.QuadPart = now.QuadPart + 36000000000LL;
    ft.dwLowDateTime = li.LowPart;
    ft.dwHighDateTime = li.HighPart;
    tmr_set(t, "absolute one hour ahead", &ft, 0, 0);
    r = pSetThreadpoolTimerEx(t, NULL, 0, 0);
    outp("SetThreadpoolTimerEx: cancel absolute one hour ahead -> %s\n", r ? "TRUE" : "FALSE");

    InterlockedExchange(&timer_hits, 0);
    li.QuadPart = -100000LL;
    ft.dwLowDateTime = li.LowPart;
    ft.dwHighDateTime = li.HighPart;
    tmr_set(t, "10 ms relative, period 10 ms", &ft, 10, 0);
    fired = poll_hits(&timer_hits, 3);
    outp("SetThreadpoolTimerEx: periodic reached 3 hits: %s\n", fired ? "yes" : "no");
    r = pSetThreadpoolTimerEx(t, NULL, 0, 0);
    outp("SetThreadpoolTimerEx: cancel periodic -> %s\n", r ? "TRUE" : "FALSE");
    WaitForThreadpoolTimerCallbacks(t, TRUE);

    InterlockedExchange(&timer_hits, 0);
    li.QuadPart = -10000LL;
    ft.dwLowDateTime = li.LowPart;
    ft.dwHighDateTime = li.HighPart;
    tmr_set(t, "1 ms relative, window 1000 ms", &ft, 0, 1000);
    fired = poll_hits(&timer_hits, 1);
    WaitForThreadpoolTimerCallbacks(t, FALSE);
    outp("SetThreadpoolTimerEx: window fired %s, hits %ld\n", fired ? "yes" : "no", (long)timer_hits);

    tmr_set(t, "cancel with window 1000 and NULL due time", NULL, 0, 1000);

    WaitForThreadpoolTimerCallbacks(t, TRUE);
    CloseThreadpoolTimer(t);
}

/* ===================================================================== */
/* Offer, reclaim and discard of virtual memory                           */
/* ===================================================================== */

static const char *reclaim_text(DWORD r)
{
    static char b[64];
    if (r == 0) return "ERROR_SUCCESS (intact)";
    if (r == ERROR_BUSY) return "ERROR_BUSY (discarded)";
    sprintf(b, "error %lu", (unsigned long)r);
    return b;
}

static void offer_print(const char *label, DWORD r)
{
    if (r == 0) outp("OfferVirtualMemory: %s -> ERROR_SUCCESS\n", label);
    else outp("OfferVirtualMemory: %s -> error %lu\n", label, (unsigned long)r);
}

static void reclaim_print(const char *label, DWORD r)
{
    outp("ReclaimVirtualMemory: %s -> %s\n", label, reclaim_text(r));
}

static void discard_print(const char *label, DWORD r)
{
    if (r == 0) outp("DiscardVirtualMemory: %s -> ERROR_SUCCESS\n", label);
    else outp("DiscardVirtualMemory: %s -> error %lu\n", label, (unsigned long)r);
}

static void test_vm(void)
{
    SYSTEM_INFO si;
    SIZE_T pg;
    char *base;
    char *p;
    DWORD r;
    int v;
    static const struct { const char *name; DWORD prot; } prots[] = {
        {"PAGE_NOACCESS", PAGE_NOACCESS},
        {"PAGE_READONLY", PAGE_READONLY},
        {"PAGE_READWRITE", PAGE_READWRITE},
        {"PAGE_WRITECOPY", PAGE_WRITECOPY},
        {"PAGE_EXECUTE", PAGE_EXECUTE},
        {"PAGE_EXECUTE_READ", PAGE_EXECUTE_READ},
        {"PAGE_EXECUTE_READWRITE", PAGE_EXECUTE_READWRITE},
        {"PAGE_EXECUTE_WRITECOPY", PAGE_EXECUTE_WRITECOPY},
    };
    unsigned i;
    char lab[128];
    MEMORY_BASIC_INFORMATION mbi;

    GetSystemInfo(&si);
    pg = si.dwPageSize;

    base = VirtualAlloc(NULL, 16 * pg, MEM_RESERVE | MEM_COMMIT, PAGE_READWRITE);
    if (!base) { outp("OfferVirtualMemory: VirtualAlloc failed\n"); return; }

    /* ---- OfferVirtualMemory: every priority value, each followed by reclaim ---- */
    if (!skip("OfferVirtualMemory") && pOfferVirtualMemory) {
        for (v = 0; v <= 16; v++) {
            sprintf(lab, "page 0 size 1 page priority %d", v);
            r = pOfferVirtualMemory(base, pg, (DWORD)v);
            offer_print(lab, r);
            if (r == 0) reclaim_print(lab, pReclaimVirtualMemory ? pReclaimVirtualMemory(base, pg) : 0);
        }
        r = pOfferVirtualMemory(base, pg, 0xFFFFFFFFUL);
        offer_print("page 0 priority 0xffffffff", r);
        if (r == 0 && pReclaimVirtualMemory) reclaim_print("page 0 priority 0xffffffff", pReclaimVirtualMemory(base, pg));

        /* arguments: alignment, size 0, size not a page multiple */
        r = pOfferVirtualMemory(base + 1, pg, 4);
        offer_print("unaligned address base+1, size 1 page, priority 4", r);
        r = pOfferVirtualMemory(base, 0, 4);
        offer_print("size 0, priority 4", r);
        r = pOfferVirtualMemory(base + 7 * pg, 100, 4);
        offer_print("page 7, size 100, priority 4", r);
        if (r == 0 && pReclaimVirtualMemory) reclaim_print("page 7, size 100", pReclaimVirtualMemory(base + 7 * pg, 100));
        r = pOfferVirtualMemory(base + 8 * pg, 2 * pg, 4);
        offer_print("pages 8-9, priority 4", r);
        if (r == 0 && pReclaimVirtualMemory) {
            reclaim_print("pages 8 only", pReclaimVirtualMemory(base + 8 * pg, pg));
            reclaim_print("page 9 only", pReclaimVirtualMemory(base + 9 * pg, pg));
        }

        /* memory kinds: reserved only, freed, each page protection */
        {
            char *res = VirtualAlloc(NULL, pg, MEM_RESERVE, PAGE_READWRITE);
            char *fr = VirtualAlloc(NULL, pg, MEM_RESERVE | MEM_COMMIT, PAGE_READWRITE);
            if (res) {
                r = pOfferVirtualMemory(res, pg, 4);
                offer_print("reserved, not committed, priority 4", r);
                VirtualFree(res, 0, MEM_RELEASE);
            }
            if (fr) {
                VirtualFree(fr, 0, MEM_RELEASE);
                r = pOfferVirtualMemory(fr, pg, 4);
                offer_print("freed region, priority 4", r);
            }
        }
        for (i = 0; i < sizeof(prots) / sizeof(prots[0]); i++) {
            char *q = VirtualAlloc(NULL, pg, MEM_RESERVE | MEM_COMMIT, prots[i].prot);
            if (!q) continue;
            sprintf(lab, "committed %s, priority 4", prots[i].name);
            r = pOfferVirtualMemory(q, pg, 4);
            offer_print(lab, r);
            if (r == 0 && pReclaimVirtualMemory) {
                sprintf(lab, "committed %s", prots[i].name);
                reclaim_print(lab, pReclaimVirtualMemory(q, pg));
            }
            VirtualFree(q, 0, MEM_RELEASE);
        }
        {
            HANDLE map = CreateFileMappingA(INVALID_HANDLE_VALUE, NULL, PAGE_READWRITE, 0, (DWORD)pg, NULL);
            if (map) {
                char *view = MapViewOfFile(map, FILE_MAP_WRITE, 0, 0, pg);
                if (view) {
                    r = pOfferVirtualMemory(view, pg, 4);
                    offer_print("mapped view, priority 4", r);
                    if (r == 0 && pReclaimVirtualMemory) reclaim_print("mapped view", pReclaimVirtualMemory(view, pg));
                    UnmapViewOfFile(view);
                }
                CloseHandle(map);
            }
        }

        /* sequences: reclaim without offer, double offer, partial reclaim, offer then discard */
        reclaim_print("committed page 10, never offered", pReclaimVirtualMemory ? pReclaimVirtualMemory(base + 10 * pg, pg) : 0);
        r = pOfferVirtualMemory(base + 11 * pg, pg, 4);
        offer_print("page 11 first offer", r);
        r = pOfferVirtualMemory(base + 11 * pg, pg, 4);
        offer_print("page 11 second offer", r);
        if (pReclaimVirtualMemory) reclaim_print("page 11 after double offer", pReclaimVirtualMemory(base + 11 * pg, pg));
        r = pOfferVirtualMemory(base + 12 * pg, 2 * pg, 4);
        offer_print("pages 12-13 offer", r);
        if (pReclaimVirtualMemory) {
            reclaim_print("page 12 only", pReclaimVirtualMemory(base + 12 * pg, pg));
            reclaim_print("page 13 only", pReclaimVirtualMemory(base + 13 * pg, pg));
        }
        r = pOfferVirtualMemory(base + 14 * pg, pg, 4);
        offer_print("page 14 offer", r);
        if (r == 0) {
            if (VirtualQuery(base + 14 * pg, &mbi, sizeof(mbi)))
                outp("OfferVirtualMemory: page 14 after offer VirtualQuery state 0x%lx protect 0x%lx\n",
                       (unsigned long)mbi.State, (unsigned long)mbi.Protect);
            else
                outp("OfferVirtualMemory: page 14 after offer VirtualQuery failed\n");
        }
        if (pDiscardVirtualMemory) {
            DWORD dr = pDiscardVirtualMemory(base + 14 * pg, pg);
            discard_print("page 14 offered then discard", dr);
        }
        if (r == 0 && pReclaimVirtualMemory) reclaim_print("page 14 after failed discard", pReclaimVirtualMemory(base + 14 * pg, pg));
    } else if (!skip("OfferVirtualMemory")) {
        /* missing: printed by the loader */
    } else {
        outp("OfferVirtualMemory: left out by GAP_LEFT, not called\n");
    }

    /* ---- DiscardVirtualMemory ---- */
    if (pDiscardVirtualMemory && !skip("DiscardVirtualMemory")) {
        char *rw, *ro, *na, *rs, *part;
        char *ra = VirtualAlloc(NULL, 2 * pg, MEM_RESERVE | MEM_COMMIT, PAGE_READWRITE);
        HANDLE map;

        rw = VirtualAlloc(NULL, pg, MEM_RESERVE | MEM_COMMIT, PAGE_READWRITE);
        if (rw) {
            *rw = 0x77;
            r = pDiscardVirtualMemory(rw, pg);
            discard_print("committed PAGE_READWRITE, one page", r);
            if (r == 0) {
                *rw = 0x55;
                outp("DiscardVirtualMemory: PAGE_READWRITE page accessible after discard: %s\n", *rw == 0x55 ? "yes" : "no");
            }
            VirtualFree(rw, 0, MEM_RELEASE);
        }

        ro = VirtualAlloc(NULL, pg, MEM_RESERVE | MEM_COMMIT, PAGE_READWRITE);
        if (ro) {
            DWORD old;
            *ro = 0x5A;
            VirtualProtect(ro, pg, PAGE_READONLY, &old);
            r = pDiscardVirtualMemory(ro, pg);
            discard_print("committed PAGE_READONLY", r);
            VirtualProtect(ro, pg, PAGE_READWRITE, &old);
            outp("DiscardVirtualMemory: PAGE_READONLY contents kept after failure: %s\n", *ro == 0x5A ? "yes" : "no");
            VirtualFree(ro, 0, MEM_RELEASE);
        }

        for (i = 0; i < sizeof(prots) / sizeof(prots[0]); i++) {
            char *q = VirtualAlloc(NULL, pg, MEM_RESERVE | MEM_COMMIT, prots[i].prot);
            if (!q) continue;
            sprintf(lab, "committed %s", prots[i].name);
            r = pDiscardVirtualMemory(q, pg);
            discard_print(lab, r);
            VirtualFree(q, 0, MEM_RELEASE);
        }

        na = VirtualAlloc(NULL, pg, MEM_RESERVE, PAGE_READWRITE);
        if (na) {
            r = pDiscardVirtualMemory(na, pg);
            discard_print("reserved, not committed", r);
            VirtualFree(na, 0, MEM_RELEASE);
        }

        rs = VirtualAlloc(NULL, pg, MEM_RESERVE | MEM_COMMIT, PAGE_READWRITE);
        if (rs) {
            VirtualFree(rs, 0, MEM_RELEASE);
            r = pDiscardVirtualMemory(rs, pg);
            discard_print("freed region", r);
        }

        if (ra) {
            r = pDiscardVirtualMemory(ra, 0);
            discard_print("two pages committed, size 0", r);
            r = pDiscardVirtualMemory(ra, 1);
            discard_print("two pages committed, size 1", r);
            r = pDiscardVirtualMemory(ra, pg + 1);
            discard_print("two pages committed, size page+1", r);
            r = pDiscardVirtualMemory(ra, 2 * pg);
            discard_print("two pages committed, size 2 pages", r);
            r = pDiscardVirtualMemory(ra + 1, pg);
            discard_print("unaligned address ra+1, size 1 page", r);
            VirtualFree(ra, 0, MEM_RELEASE);
        }

        part = VirtualAlloc(NULL, 2 * pg, MEM_RESERVE, PAGE_READWRITE);
        if (part) {
            if (VirtualAlloc(part, pg, MEM_COMMIT, PAGE_READWRITE)) {
                r = pDiscardVirtualMemory(part, 2 * pg);
                discard_print("page 0 committed, page 1 reserved, 2 pages", r);
            }
            VirtualFree(part, 0, MEM_RELEASE);
        }

        rw = VirtualAlloc(NULL, 16 * pg, MEM_RESERVE | MEM_COMMIT, PAGE_READWRITE);
        if (rw) {
            r = pDiscardVirtualMemory(rw, 16 * pg);
            discard_print("committed PAGE_READWRITE, 16 pages", r);
            VirtualFree(rw, 0, MEM_RELEASE);
        }

        map = CreateFileMappingA(INVALID_HANDLE_VALUE, NULL, PAGE_READWRITE, 0, (DWORD)pg, NULL);
        if (map) {
            rw = MapViewOfFile(map, FILE_MAP_WRITE, 0, 0, pg);
            if (rw) {
                r = pDiscardVirtualMemory(rw, pg);
                discard_print("mapped view PAGE_READWRITE", r);
                UnmapViewOfFile(rw);
            }
            CloseHandle(map);
        }
    }
    (void)p;

    VirtualFree(base, 0, MEM_RELEASE);
}

/* ===================================================================== */
/* CheckTokenMembershipEx                                                */
/* ===================================================================== */

static void ctm_case(const char *tname, HANDLE tok, const char *sname, PSID sid, DWORD fl, int show_member)
{
    BOOL m = (BOOL)0x5A5A5A5A;
    BOOL m2 = FALSE;
    BOOL ok;
    DWORD e;
    BOOL plain;
    SetLastError(0xdeadbeef);
    ok = pCheckTokenMembershipEx(tok, sid, fl, &m);
    e = GetLastError();
    plain = CheckTokenMembership(tok, sid, &m2);
    if (ok) {
        if (show_member)
            outp("CheckTokenMembershipEx: token %s sid %s flags 0x%lx -> TRUE member %ld\n",
                   tname, sname, (unsigned long)fl, (long)m);
        else
            outp("CheckTokenMembershipEx: token %s sid %s flags 0x%lx -> TRUE\n",
                   tname, sname, (unsigned long)fl);
    } else {
        outp("CheckTokenMembershipEx: token %s sid %s flags 0x%lx -> FALSE gle %lu member %ld\n",
             tname, sname, (unsigned long)fl, (unsigned long)e, (long)m);
    }
    if (ok && plain)
        outp("CheckTokenMembershipEx: token %s sid %s agrees with CheckTokenMembership: %s\n",
               tname, sname, (m ? 1 : 0) == (m2 ? 1 : 0) ? "yes" : "no");
}

static void test_ctm(void)
{
    HANDLE prim = NULL, imp = NULL, noq = NULL, closed = NULL, deny = NULL, rest = NULL, ev = NULL;
    HANDLE dup = NULL;
    HANDLE deny_imp = NULL, rest_imp = NULL;
    TOKEN_USER *tu = NULL;
    DWORD len = 0;
    PSID everyone = NULL, fake = NULL, users = NULL, usersid = NULL;
    SID_IDENTIFIER_AUTHORITY world = SECURITY_WORLD_SID_AUTHORITY;
    SID_IDENTIFIER_AUTHORITY nt = SECURITY_NT_AUTHORITY;
    SID_AND_ATTRIBUTES sa;
    DWORD f;
    int i;
    BYTE *tubuf;

    if (skip("CheckTokenMembershipEx")) {
        outp("CheckTokenMembershipEx: left out by GAP_LEFT, not called\n");
        return;
    }

    OpenProcessToken(GetCurrentProcess(), TOKEN_QUERY | TOKEN_DUPLICATE, &prim);
    DuplicateToken(prim, SecurityImpersonation, &imp);
    OpenProcessToken(GetCurrentProcess(), TOKEN_DUPLICATE, &noq);
    DuplicateToken(prim, SecurityImpersonation, &dup);
    CloseHandle(dup);
    DuplicateToken(prim, SecurityImpersonation, &closed);
    CloseHandle(closed);
    ev = CreateEventA(NULL, TRUE, FALSE, NULL);

    AllocateAndInitializeSid(&world, 1, SECURITY_WORLD_RID, 0, 0, 0, 0, 0, 0, 0, &everyone);
    AllocateAndInitializeSid(&nt, 5, 21, 1, 2, 3, 1234, 0, 0, 0, &fake);
    AllocateAndInitializeSid(&nt, 2, SECURITY_BUILTIN_DOMAIN_RID, DOMAIN_ALIAS_RID_USERS, 0, 0, 0, 0, 0, 0, &users);

    GetTokenInformation(prim, TokenUser, NULL, 0, &len);
    tubuf = malloc(len ? len : 1);
    if (tubuf && GetTokenInformation(prim, TokenUser, tubuf, len, &len)) {
        tu = (TOKEN_USER *)tubuf;
        usersid = tu->User.Sid;
    }

    sa.Sid = everyone;
    sa.Attributes = 0;
    deny = NULL;
    if (prim && everyone) {
        CreateRestrictedToken(prim, 0, 1, &sa, 0, NULL, 0, NULL, &deny);
        sa.Attributes = 0;
        CreateRestrictedToken(prim, 0, 0, NULL, 0, NULL, 1, &sa, &rest);
        if (deny) DuplicateToken(deny, SecurityImpersonation, &deny_imp);
        if (rest) DuplicateToken(rest, SecurityImpersonation, &rest_imp);
    }

    /* token kinds against each SID */
    {
        struct { const char *name; HANDLE h; } toks[] = {
            {"primary", NULL},
            {"impersonation", NULL},
            {"null", NULL},
            {"no-query-access", NULL},
            {"closed-handle", NULL},
            {"event-object", NULL},
            {"restricted-deny-everyone", NULL},
            {"restricted-restricting-everyone", NULL},
            {"impersonation-restricted-deny-everyone", NULL},
            {"impersonation-restricted-restricting-everyone", NULL},
        };
        toks[0].h = prim;
        toks[1].h = imp;
        toks[2].h = NULL;
        toks[3].h = noq;
        toks[4].h = closed;
        toks[5].h = ev;
        toks[6].h = deny;
        toks[7].h = rest;
        toks[8].h = deny_imp;
        toks[9].h = rest_imp;
        for (i = 0; i < 10; i++) {
            if (!toks[i].h && i != 2) continue;
            if (everyone) ctm_case(toks[i].name, toks[i].h, "Everyone", everyone, 0, 1);
            if (usersid) ctm_case(toks[i].name, toks[i].h, "own user", usersid, 0, 1);
            if (fake) ctm_case(toks[i].name, toks[i].h, "fake S-1-5-21-1-2-3-1234", fake, 0, 1);
            if (users) ctm_case(toks[i].name, toks[i].h, "Users", users, 0, 0);
        }
    }

    /* every single flag bit on the primary token with Everyone */
    if (prim && everyone) {
        BOOL m0;
        DWORD e0;
        BOOL ok0;
        SetLastError(0xdeadbeef);
        ok0 = pCheckTokenMembershipEx(prim, everyone, 0, &m0);
        e0 = GetLastError();
        outp("CheckTokenMembershipEx: flags 0x0 reference -> %s member %ld gle %lu\n",
               ok0 ? "TRUE" : "FALSE", (long)m0, (unsigned long)e0);
        for (i = 0; i < 32; i++) {
            BOOL m;
            DWORD e;
            BOOL ok;
            f = 1UL << i;
            SetLastError(0xdeadbeef);
            ok = pCheckTokenMembershipEx(prim, everyone, f, &m);
            e = GetLastError();
            if (ok != ok0 || (ok && m != m0) || (!ok && e != e0))
                outp("CheckTokenMembershipEx: flags 0x%lx differs -> %s member %ld gle %lu\n",
                       (unsigned long)f, ok ? "TRUE" : "FALSE", (long)m, (unsigned long)e);
        }
        f = 0xFFFFFFFFUL;
        SetLastError(0xdeadbeef);
        ok0 = pCheckTokenMembershipEx(prim, everyone, f, &m0);
        outp("CheckTokenMembershipEx: flags 0xffffffff -> %s gle %lu\n",
               ok0 ? "TRUE" : "FALSE", (unsigned long)GetLastError());
    }

    /* the flag bits on the restricted token, where the deny-only group sits */
    if (deny && everyone) {
        BOOL m;
        DWORD e;
        BOOL ok;
        SetLastError(0xdeadbeef);
        ok = pCheckTokenMembershipEx(deny_imp, everyone, 1, &m);
        e = GetLastError();
        outp("CheckTokenMembershipEx: deny-only Everyone flags 0x1 -> %s member %ld gle %lu\n",
               ok ? "TRUE" : "FALSE", (long)m, (unsigned long)e);
    }

    if (everyone) {
        SetLastError(0xdeadbeef);
        (void)0;
    }

    free(tubuf);
    if (everyone) FreeSid(everyone);
    if (fake) FreeSid(fake);
    if (users) FreeSid(users);
    if (deny) CloseHandle(deny);
    if (rest) CloseHandle(rest);
    if (deny_imp) CloseHandle(deny_imp);
    if (rest_imp) CloseHandle(rest_imp);
    if (ev) CloseHandle(ev);
    if (noq) CloseHandle(noq);
    if (imp) CloseHandle(imp);
    if (prim) CloseHandle(prim);
}

/* ===================================================================== */
/* Thread CPU sets and idle cycle times                                   */
/* ===================================================================== */

static void test_cpusets(void)
{
    ULONG len = 0, n = 0, off;
    BYTE *buf;
    ULONG ids[2];
    HANDLE th;
    HANDLE th_q, th_s;
    ULONG req = 99;
    ULONG one[1], two[2];
    BOOL r;
    DWORD e;

    if (!pGetSystemCpuSetInformation) {
        outp("GetThreadSelectedCpuSets: no CPU set information function, not tested\n");
        return;
    }
    if (skip("GetThreadSelectedCpuSets") && skip("SetThreadSelectedCpuSets")) {
        outp("GetThreadSelectedCpuSets: left out by GAP_LEFT, not called\n");
        outp("SetThreadSelectedCpuSets: left out by GAP_LEFT, not called\n");
        return;
    }

    pGetSystemCpuSetInformation(NULL, 0, &len, NULL, 0);
    buf = malloc(len ? len : 1);
    if (!buf || !pGetSystemCpuSetInformation((SYSTEM_CPU_SET_INFORMATION *)buf, len, &len, NULL, 0)) {
        outp("GetThreadSelectedCpuSets: no CPU sets reported, not tested\n");
        free(buf);
        return;
    }
    off = 0;
    while (off < len && n < 2) {
        SYSTEM_CPU_SET_INFORMATION *info = (SYSTEM_CPU_SET_INFORMATION *)(buf + off);
        if (info->Size == 0) break;
        if (info->Type == CpuSetInformation) ids[n++] = info->CpuSet.Id;
        off += info->Size;
    }
    outp("GetThreadSelectedCpuSets: CPU sets present: %s\n", n ? "yes" : "no");
    free(buf);
    if (!n) return;

    th = GetCurrentThread();
    th_q = OpenThread(THREAD_QUERY_LIMITED_INFORMATION, FALSE, GetCurrentThreadId());
    th_s = OpenThread(THREAD_SET_LIMITED_INFORMATION, FALSE, GetCurrentThreadId());

    if (pGetThreadSelectedCpuSets && !skip("GetThreadSelectedCpuSets")) {
        req = 99;
        SetLastError(0xdeadbeef);
        r = pGetThreadSelectedCpuSets(th, NULL, 0, &req);
        e = GetLastError();
        outp("GetThreadSelectedCpuSets: no assignment, NULL buffer -> %s required %lu gle %lu\n",
               r ? "TRUE" : "FALSE", (unsigned long)req, (unsigned long)e);
    }

    if (pSetThreadSelectedCpuSets && !skip("SetThreadSelectedCpuSets")) {
        SetLastError(0xdeadbeef);
        r = pSetThreadSelectedCpuSets(th, ids, 1);
        outp("SetThreadSelectedCpuSets: set first id -> %s\n", r ? "TRUE" : "FALSE");
    }

    if (pGetThreadSelectedCpuSets && !skip("GetThreadSelectedCpuSets")) {
        req = 99;
        r = pGetThreadSelectedCpuSets(th, NULL, 0, &req);
        e = GetLastError();
        outp("GetThreadSelectedCpuSets: after set, NULL buffer -> %s required %lu gle %lu\n",
               r ? "TRUE" : "FALSE", (unsigned long)req, (unsigned long)e);
        one[0] = 0xFFFFFFFFUL;
        req = 99;
        r = pGetThreadSelectedCpuSets(th, one, 1, &req);
        outp("GetThreadSelectedCpuSets: after set, 1 slot -> %s required %lu first id matches: %s\n",
               r ? "TRUE" : "FALSE", (unsigned long)req, one[0] == ids[0] ? "yes" : "no");
        two[0] = two[1] = 0xFFFFFFFFUL;
        req = 99;
        r = pGetThreadSelectedCpuSets(th, two, 2, &req);
        outp("GetThreadSelectedCpuSets: after set, 2 slots -> %s required %lu\n",
               r ? "TRUE" : "FALSE", (unsigned long)req);
        req = 99;
        SetLastError(0xdeadbeef);
        r = pGetThreadSelectedCpuSets(th, one, 0, &req);
        e = GetLastError();
        outp("GetThreadSelectedCpuSets: after set, buffer with 0 slots -> %s required %lu gle %lu\n",
               r ? "TRUE" : "FALSE", (unsigned long)req, (unsigned long)e);
    }

    if (pSetThreadSelectedCpuSets && !skip("SetThreadSelectedCpuSets")) {
        {
            ULONG dup[2];
            dup[0] = dup[1] = ids[0];
            r = pSetThreadSelectedCpuSets(th, dup, 2);
            outp("SetThreadSelectedCpuSets: duplicate first id twice -> %s\n", r ? "TRUE" : "FALSE");
        }
        {
            ULONG bogus = 0;
            SetLastError(0xdeadbeef);
            r = pSetThreadSelectedCpuSets(th, &bogus, 1);
            outp("SetThreadSelectedCpuSets: id 0 -> %s gle %lu\n", r ? "TRUE" : "FALSE", (unsigned long)GetLastError());
            bogus = 0xDEADBEEFUL;
            SetLastError(0xdeadbeef);
            r = pSetThreadSelectedCpuSets(th, &bogus, 1);
            outp("SetThreadSelectedCpuSets: id 0xdeadbeef -> %s gle %lu\n", r ? "TRUE" : "FALSE", (unsigned long)GetLastError());
        }
        r = pSetThreadSelectedCpuSets(th, ids, 0);
        outp("SetThreadSelectedCpuSets: count 0 with buffer -> %s\n", r ? "TRUE" : "FALSE");
        if (pGetThreadSelectedCpuSets && !skip("GetThreadSelectedCpuSets")) {
            req = 99;
            r = pGetThreadSelectedCpuSets(th, NULL, 0, &req);
            outp("GetThreadSelectedCpuSets: after count 0 set -> %s required %lu\n",
                   r ? "TRUE" : "FALSE", (unsigned long)req);
        }
        r = pSetThreadSelectedCpuSets(th, ids, 1);
        if (pGetThreadSelectedCpuSets && !skip("GetThreadSelectedCpuSets")) {
            req = 99;
            r = pGetThreadSelectedCpuSets(th, NULL, 0, &req);
            outp("GetThreadSelectedCpuSets: set again, then NULL buffer -> %s required %lu\n",
                   r ? "TRUE" : "FALSE", (unsigned long)req);
        }
        SetLastError(0xdeadbeef);
        r = pSetThreadSelectedCpuSets(NULL, ids, 1);
        outp("SetThreadSelectedCpuSets: NULL handle -> %s gle %lu\n", r ? "TRUE" : "FALSE", (unsigned long)GetLastError());
        if (th_q) {
            r = pSetThreadSelectedCpuSets(th_q, ids, 1);
            outp("SetThreadSelectedCpuSets: query-only handle -> %s\n", r ? "TRUE" : "FALSE");
            CloseHandle(th_q);
        }
        if (th_s) {
            /* set-only handle: setting works, getting needs query rights */
            if (pGetThreadSelectedCpuSets && !skip("GetThreadSelectedCpuSets")) {
                req = 99;
                r = pGetThreadSelectedCpuSets(th_s, NULL, 0, &req);
                outp("GetThreadSelectedCpuSets: set-only handle -> %s\n", r ? "TRUE" : "FALSE");
            }
            CloseHandle(th_s);
        }
    }

    /* clear the current thread again */
    if (pSetThreadSelectedCpuSets && !skip("SetThreadSelectedCpuSets"))
        pSetThreadSelectedCpuSets(th, NULL, 0);
    if (pGetThreadSelectedCpuSets && !skip("GetThreadSelectedCpuSets")) {
        req = 99;
        r = pGetThreadSelectedCpuSets(th, NULL, 0, &req);
        outp("GetThreadSelectedCpuSets: after clear -> %s required %lu\n",
               r ? "TRUE" : "FALSE", (unsigned long)req);
    }
}

static void test_idle(void)
{
    DWORD nproc = GetActiveProcessorCount(0);
    DWORD ngroups = GetActiveProcessorGroupCount();
    ULONG n = nproc;
    ULONG64 *b1, *b2;
    ULONG size;
    BOOL r;
    DWORD e;
    int i;

    if (!pQueryIdleProcessorCycleTimeEx) return;
    if (skip("QueryIdleProcessorCycleTimeEx")) {
        outp("QueryIdleProcessorCycleTimeEx: left out by GAP_LEFT, not called\n");
        return;
    }
    b1 = malloc(sizeof(ULONG64) * 64 * (n + 2));
    b2 = malloc(sizeof(ULONG64) * 64 * (n + 2));
    if (!b1 || !b2) return;
    memset(b1, 0xAA, sizeof(ULONG64) * 64 * (n + 2));
    memset(b2, 0xAA, sizeof(ULONG64) * 64 * (n + 2));
    (void)ngroups;
    (void)i;

#define REL(out) ((out) == 8 * n ? "8*procs" : (out) == n ? "procs" : (out) == 0 ? "zero" : "other")

    /* size query with NULL times */
    size = 0;
    SetLastError(0xdeadbeef);
    r = pQueryIdleProcessorCycleTimeEx(0, &size, NULL);
    e = GetLastError();
    outp("QueryIdleProcessorCycleTimeEx: group 0, size 0, NULL times -> %s gle %lu size %s\n",
           r ? "TRUE" : "FALSE", (unsigned long)e, REL(size));

    size = 8 * n;
    SetLastError(0xdeadbeef);
    r = pQueryIdleProcessorCycleTimeEx(0, &size, NULL);
    outp("QueryIdleProcessorCycleTimeEx: group 0, size 8*procs, NULL times -> %s size %s\n",
           r ? "TRUE" : "FALSE", REL(size));

    size = 8 * n;
    SetLastError(0xdeadbeef);
    r = pQueryIdleProcessorCycleTimeEx(0, &size, b1);
    outp("QueryIdleProcessorCycleTimeEx: group 0, size 8*procs -> %s size %s\n",
           r ? "TRUE" : "FALSE", REL(size));
    {
        ULONG s2 = 8 * n;
        BOOL r2 = pQueryIdleProcessorCycleTimeEx(0, &s2, b2);
        int mono = 1;
        ULONG k;
        if (r && r2)
            for (k = 0; k < n; k++) if (b2[k] < b1[k]) mono = 0;
        if (r && r2)
            outp("QueryIdleProcessorCycleTimeEx: group 0 second query not below first: %s\n", mono ? "yes" : "no");
    }

    size = 8 * n + 8;
    memset(b1, 0xAA, sizeof(ULONG64) * 64 * (n + 2));
    r = pQueryIdleProcessorCycleTimeEx(0, &size, b1);
    outp("QueryIdleProcessorCycleTimeEx: group 0, size 8*procs+8 -> %s size %s\n",
           r ? "TRUE" : "FALSE", REL(size));

    if (n > 1) {
        size = 8 * n - 8;
        memset(b1, 0xAA, sizeof(ULONG64) * 64 * (n + 2));
        SetLastError(0xdeadbeef);
        r = pQueryIdleProcessorCycleTimeEx(0, &size, b1);
        e = GetLastError();
        outp("QueryIdleProcessorCycleTimeEx: group 0, size one element short -> %s gle %lu size %s buffer untouched: %s\n",
               r ? "TRUE" : "FALSE", (unsigned long)e, REL(size), ((unsigned char *)b1)[0] == 0xAA && ((unsigned char *)b1)[8 * n] == 0xAA ? "yes" : "no");
    }

    {
        ULONG sizes[3];
        sizes[0] = 1; sizes[1] = 7; sizes[2] = 8;
        for (i = 0; i < 3; i++) {
            size = sizes[i];
            memset(b1, 0xAA, sizeof(ULONG64) * 64 * (n + 2));
            SetLastError(0xdeadbeef);
            r = pQueryIdleProcessorCycleTimeEx(0, &size, b1);
            e = GetLastError();
            outp("QueryIdleProcessorCycleTimeEx: group 0, size %lu -> %s gle %lu size %s buffer untouched: %s\n",
                   (unsigned long)sizes[i], r ? "TRUE" : "FALSE", (unsigned long)e, REL(size),
                   ((unsigned char *)b1)[0] == 0xAA ? "yes" : "no");
        }
    }

    size = 0;
    SetLastError(0xdeadbeef);
    r = pQueryIdleProcessorCycleTimeEx(0, &size, b1);
    e = GetLastError();
    outp("QueryIdleProcessorCycleTimeEx: group 0, size 0 with buffer -> %s gle %lu size %s\n",
           r ? "TRUE" : "FALSE", (unsigned long)e, REL(size));

    size = 16 * n;
    r = pQueryIdleProcessorCycleTimeEx(0, &size, b1);
    outp("QueryIdleProcessorCycleTimeEx: group 0, size 16*procs with buffer -> %s size %s\n",
           r ? "TRUE" : "FALSE", REL(size));

    size = 8 * n;
    SetLastError(0xdeadbeef);
    r = pQueryIdleProcessorCycleTimeEx(0xFFFF, &size, b1);
    e = GetLastError();
    outp("QueryIdleProcessorCycleTimeEx: group 0xffff, size 8*procs -> %s gle %lu\n",
           r ? "TRUE" : "FALSE", (unsigned long)e);
    size = 0;
    SetLastError(0xdeadbeef);
    r = pQueryIdleProcessorCycleTimeEx(0xFFFF, &size, NULL);
    e = GetLastError();
    outp("QueryIdleProcessorCycleTimeEx: group 0xffff, size 0, NULL times -> %s gle %lu\n",
           r ? "TRUE" : "FALSE", (unsigned long)e);
    if (ngroups > 1) {
        size = 0;
        SetLastError(0xdeadbeef);
        r = pQueryIdleProcessorCycleTimeEx(1, &size, NULL);
        e = GetLastError();
        outp("QueryIdleProcessorCycleTimeEx: group 1, size 0, NULL times -> %s gle %lu\n",
               r ? "TRUE" : "FALSE", (unsigned long)e);
    }
    free(b1);
    free(b2);
}

/* ===================================================================== */

int main(void)
{
    setvbuf(stdout, NULL, _IONBF, 0);

    k32 = LoadLibraryA("kernel32.dll");
    LOADFN(pGetStringScripts, fn_GetStringScripts, "GetStringScripts");
    LOADFN(pVerifyScripts, fn_VerifyScripts, "VerifyScripts");
    LOADFN(pSetThreadpoolWaitEx, fn_SetThreadpoolWaitEx, "SetThreadpoolWaitEx");
    LOADFN(pSetThreadpoolTimerEx, fn_SetThreadpoolTimerEx, "SetThreadpoolTimerEx");
    LOADFN(pOfferVirtualMemory, fn_OfferVirtualMemory, "OfferVirtualMemory");
    LOADFN(pReclaimVirtualMemory, fn_ReclaimVirtualMemory, "ReclaimVirtualMemory");
    LOADFN(pDiscardVirtualMemory, fn_DiscardVirtualMemory, "DiscardVirtualMemory");
    LOADFN(pCheckTokenMembershipEx, fn_CheckTokenMembershipEx, "CheckTokenMembershipEx");
    LOADFN(pGetThreadSelectedCpuSets, fn_GetThreadSelectedCpuSets, "GetThreadSelectedCpuSets");
    LOADFN(pSetThreadSelectedCpuSets, fn_SetThreadSelectedCpuSets, "SetThreadSelectedCpuSets");
    LOADFN(pQueryIdleProcessorCycleTimeEx, fn_QueryIdleProcessorCycleTimeEx, "QueryIdleProcessorCycleTimeEx");
    LOADFN(pGetSystemCpuSetInformation, fn_GetSystemCpuSetInformation, "GetSystemCpuSetInformation");

    if (pSetThreadpoolWaitEx) test_wait();
    if (pSetThreadpoolTimerEx) test_timer();
    if (pGetStringScripts || pVerifyScripts) {
        if (pGetStringScripts) test_gss();
        if (pVerifyScripts) test_vs();
    }
    if (pOfferVirtualMemory || pReclaimVirtualMemory || pDiscardVirtualMemory) test_vm();
    if (pCheckTokenMembershipEx) test_ctm();
    if (pGetThreadSelectedCpuSets || pSetThreadSelectedCpuSets) test_cpusets();
    if (pQueryIdleProcessorCycleTimeEx) test_idle();

    return 0;
}
