/* SPDX-License-Identifier: LGPL-2.1-or-later */
/*
 * Test of the NDR64 user marshaling functions: NAME_UserSize64,
 * NAME_UserMarshal64, NAME_UserUnmarshal64 and NAME_UserFree64 for the
 * types HWND, CLIPFORMAT, HBITMAP, HDC, HGLOBAL, HICON, HMENU, HACCEL,
 * HPALETTE, STGMEDIUM, SNB and HSTRING.
 * Every line starts with the name of the function it is about.
 */

#include <windows.h>
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include <setjmp.h>

#define P(name, ...) do { printf("%s: ", (name)); printf(__VA_ARGS__); printf("\n"); } while (0)

typedef ULONG (WINAPI *size_fn)(ULONG *, ULONG, void *);
typedef unsigned char *(WINAPI *marshal_fn)(ULONG *, unsigned char *, void *);
typedef void (WINAPI *free_fn)(ULONG *, void *);
typedef long (WINAPI *wcs_fn)(const WCHAR *, UINT32, void **);
typedef long (WINAPI *wds_fn)(void *);
typedef const WCHAR *(WINAPI *wgr_fn)(void *, UINT32 *);
typedef void *(WINAPI *ctm_alloc_fn)(SIZE_T);
typedef void (WINAPI *ctm_free_fn)(void *);

enum kind { K_HANDLE, K_HGLOBAL, K_CF, K_STG, K_SNB, K_HSTRING };

/* One object of any of the types; all of them sit at offset 0. */
union store {
    void *p;
    WORD w;
    STGMEDIUM stg;
};

static HMODULE mods[2];
static wcs_fn p_wcs;
static wds_fn p_wds;
static wgr_fn p_wgr;
static ctm_alloc_fn p_ctm_alloc;
static ctm_free_fn p_ctm_free;

static void *get_fn(const char *name)
{
    FARPROC p = NULL;
    int i;
    for (i = 0; i < 2 && !p; i++)
        if (mods[i]) p = GetProcAddress(mods[i], name);
    return (void *)p;
}

static int kind_of(const char *t)
{
    if (!strcmp(t, "CLIPFORMAT")) return K_CF;
    if (!strcmp(t, "HGLOBAL")) return K_HGLOBAL;
    if (!strcmp(t, "STGMEDIUM")) return K_STG;
    if (!strcmp(t, "SNB")) return K_SNB;
    if (!strcmp(t, "HSTRING")) return K_HSTRING;
    return K_HANDLE;
}

static void *make_global(int n)
{
    HGLOBAL h = GlobalAlloc(GMEM_MOVEABLE, n);
    unsigned char *p;
    int i;
    if (!h) return NULL;
    p = GlobalLock(h);
    for (i = 0; i < n; i++) p[i] = (unsigned char)(i * 3 + 1);
    GlobalUnlock(h);
    return (void *)h;
}

static void *make_snb(void)
{
    WCHAR **arr, *s;
    if (!p_ctm_alloc) return NULL;
    arr = p_ctm_alloc(3 * sizeof(*arr));
    if (!arr) return NULL;
    s = p_ctm_alloc(3 * sizeof(WCHAR));
    wcscpy(s, L"ab");
    arr[0] = s;
    s = p_ctm_alloc(4 * sizeof(WCHAR));
    wcscpy(s, L"cde");
    arr[1] = s;
    arr[2] = NULL;
    return arr;
}

static int make_obj(const char *t, union store *s)
{
    memset(s, 0, sizeof(*s));
    if (!strcmp(t, "HWND"))
        s->p = (void *)CreateWindowExA(0, "STATIC", "", 0, 0, 0, 0, 0, HWND_MESSAGE, NULL, GetModuleHandleA(NULL), NULL);
    else if (!strcmp(t, "HDC"))
        s->p = (void *)CreateCompatibleDC(NULL);
    else if (!strcmp(t, "HBITMAP"))
        s->p = (void *)CreateBitmap(4, 4, 1, 1, NULL);
    else if (!strcmp(t, "HICON"))
        s->p = (void *)LoadIconA(NULL, (LPCSTR)IDI_APPLICATION);
    else if (!strcmp(t, "HMENU"))
        s->p = (void *)CreateMenu();
    else if (!strcmp(t, "HACCEL"))
    {
        ACCEL a;
        a.fVirt = FVIRTKEY;
        a.key = 'A';
        a.cmd = 100;
        s->p = (void *)CreateAcceleratorTableA(&a, 1);
    }
    else if (!strcmp(t, "HPALETTE"))
    {
        struct { WORD v; WORD n; PALETTEENTRY e[2]; } pal = { 0x300, 2, { { 1, 2, 3, 0 }, { 4, 5, 6, 0 } } };
        s->p = (void *)CreatePalette((LOGPALETTE *)&pal);
    }
    else if (!strcmp(t, "HGLOBAL"))
        s->p = make_global(16);
    else if (!strcmp(t, "CLIPFORMAT"))
        s->w = CF_TEXT;
    else if (!strcmp(t, "STGMEDIUM"))
    {
        s->stg.tymed = TYMED_HGLOBAL;
        s->stg.hGlobal = (HGLOBAL)make_global(16);
        s->stg.pUnkForRelease = NULL;
    }
    else if (!strcmp(t, "SNB"))
        s->p = make_snb();
    else if (!strcmp(t, "HSTRING"))
    {
        if (p_wcs) p_wcs(L"abc", 3, &s->p);
    }
    if (kind_of(t) == K_CF) return 1;
    if (kind_of(t) == K_STG) return s->stg.hGlobal != NULL;
    return s->p != NULL;
}

static void destroy_obj(const char *t, union store *s)
{
    int i;
    if (!strcmp(t, "HWND")) DestroyWindow((HWND)s->p);
    else if (!strcmp(t, "HDC")) DeleteDC((HDC)s->p);
    else if (!strcmp(t, "HBITMAP") || !strcmp(t, "HPALETTE")) DeleteObject((HGDIOBJ)s->p);
    else if (!strcmp(t, "HMENU")) DestroyMenu((HMENU)s->p);
    else if (!strcmp(t, "HACCEL")) DestroyAcceleratorTable((HACCEL)s->p);
    else if (!strcmp(t, "HGLOBAL")) GlobalFree((HGLOBAL)s->p);
    else if (!strcmp(t, "STGMEDIUM")) { if (s->stg.tymed == TYMED_HGLOBAL && s->stg.hGlobal) GlobalFree(s->stg.hGlobal); }
    else if (!strcmp(t, "SNB") && s->p && p_ctm_free)
    {
        WCHAR **arr = s->p;
        for (i = 0; arr[i]; i++) p_ctm_free(arr[i]);
        p_ctm_free(arr);
    }
    else if (!strcmp(t, "HSTRING") && s->p && p_wds) p_wds(s->p);
}

/* Prints the value in s; handles are printed as null or non-null only. */
static void print_value(const char *name, const char *lbl, int k, const union store *s)
{
    if (k == K_HANDLE) P(name, "%s: %s", lbl, s->p ? "non-null" : "null");
    else if (k == K_CF) P(name, "%s: clipboard format %u", lbl, (unsigned)s->w);
    else if (k == K_HGLOBAL)
    {
        if (!s->p) P(name, "%s: null", lbl);
        else
        {
            unsigned char *b = GlobalLock((HGLOBAL)s->p);
            SIZE_T n = GlobalSize((HGLOBAL)s->p);
            SIZE_T i;
            printf("%s: %s: size %lu, bytes", name, lbl, (unsigned long)n);
            for (i = 0; b && i < n && i < 16; i++) printf(" %02x", b[i]);
            printf("\n");
            GlobalUnlock((HGLOBAL)s->p);
        }
    }
    else if (k == K_STG)
    {
        P(name, "%s: tymed %lu, %s", lbl, (unsigned long)s->stg.tymed,
          s->stg.tymed == TYMED_HGLOBAL ? (s->stg.hGlobal ? "hGlobal non-null" : "hGlobal null") : "other medium");
    }
    else if (k == K_SNB)
    {
        WCHAR **arr = s->p;
        int i = 0;
        if (!arr) { P(name, "%s: null", lbl); return; }
        printf("%s: %s: strings", name, lbl);
        for (i = 0; arr[i]; i++)
        {
            WCHAR *c;
            printf(" [");
            for (c = arr[i]; *c; c++) printf("%c", (char)*c);
            printf("]");
        }
        printf("\n");
    }
    else if (k == K_HSTRING)
    {
        UINT32 len = 0;
        const WCHAR *raw = (s->p && p_wgr) ? p_wgr(s->p, &len) : NULL;
        UINT32 i;
        printf("%s: %s: length %lu, text [", name, lbl, (unsigned long)len);
        for (i = 0; raw && i < len; i++) printf("%c", (char)raw[i]);
        printf("]\n");
    }
}

static int same_value(int k, const union store *a, const union store *b)
{
    if (k == K_HANDLE) return a->p == b->p;
    if (k == K_CF) return a->w == b->w;
    if (k == K_HGLOBAL)
    {
        SIZE_T n;
        if (!a->p || !b->p) return a->p == b->p;
        n = GlobalSize((HGLOBAL)a->p);
        if (n != GlobalSize((HGLOBAL)b->p)) return 0;
        return !memcmp(GlobalLock((HGLOBAL)a->p), GlobalLock((HGLOBAL)b->p), n);
    }
    if (k == K_STG)
    {
        if (a->stg.tymed != b->stg.tymed) return 0;
        if (a->stg.tymed != TYMED_HGLOBAL) return 1;
        return same_value(K_HGLOBAL, (const union store *)&a->stg.hGlobal, (const union store *)&b->stg.hGlobal);
    }
    if (k == K_SNB)
    {
        WCHAR **x = a->p, **y = b->p;
        int i;
        if (!x || !y) return x == y;
        for (i = 0; x[i] && y[i]; i++) if (wcscmp(x[i], y[i])) return 0;
        return x[i] == NULL && y[i] == NULL;
    }
    if (k == K_HSTRING)
    {
        UINT32 la = 0, lb = 0;
        const WCHAR *ra = p_wgr ? p_wgr(a->p, &la) : NULL;
        const WCHAR *rb = p_wgr ? p_wgr(b->p, &lb) : NULL;
        return la == lb && ra && rb && !memcmp(ra, rb, la * sizeof(WCHAR));
    }
    return 0;
}

/* The compiler has no __try, so a vectored handler longjmps out of a
 * call that raises an exception and hands back its code. */
static jmp_buf guard_jb;
static volatile LONG in_guard;
static volatile DWORD last_exc;

static LONG CALLBACK guard_handler(EXCEPTION_POINTERS *ep)
{
    if (in_guard)
    {
        last_exc = ep->ExceptionRecord->ExceptionCode;
        in_guard = 0;
        longjmp(guard_jb, 1);
    }
    return EXCEPTION_CONTINUE_SEARCH;
}

static void call_size(size_fn f, ULONG fl, ULONG start, void *obj, ULONG *res, DWORD *exc)
{
    *exc = 0;
    *res = 0;
    in_guard = 1;
    if (setjmp(guard_jb)) { *exc = last_exc; return; }
    *res = f(&fl, start, obj);
    in_guard = 0;
}

static void call_marshal(marshal_fn f, ULONG fl, unsigned char *buf, void *obj, unsigned char **ret, DWORD *exc)
{
    *exc = 0;
    *ret = NULL;
    in_guard = 1;
    if (setjmp(guard_jb)) { *exc = last_exc; return; }
    *ret = f(&fl, buf, obj);
    in_guard = 0;
}

static void call_free(free_fn f, ULONG fl, void *obj, DWORD *exc)
{
    *exc = 0;
    in_guard = 1;
    if (setjmp(guard_jb)) { *exc = last_exc; return; }
    f(&fl, obj);
    in_guard = 0;
}

/* Collects the answers that differ from the usual one, grouped by answer,
 * with the low and high bytes of the values seen (keeps the output short). */
struct cls { DWORD exc; ULONG res; ULONG count; unsigned char lo[256]; unsigned char hi[256]; };
struct run { int n; struct cls c[16]; };

static void fmt_set(const unsigned char *set, ULONG count_of, char *out, size_t n)
{
    unsigned i, kinds = 0;
    size_t len = 0;
    out[0] = 0;
    for (i = 0; i < 256; i++) if (set[i]) kinds++;
    if (kinds > 24) { snprintf(out, n, "many"); return; }
    for (i = 0; i < 256; i++)
        if (set[i]) len += snprintf(out + len, n - len, "%s0x%02x", len ? "," : "", i);
    (void)count_of;
}

static void run_flush(const char *name, const char *lbl, struct run *r)
{
    int i;
    char lo[400], hi[400];
    for (i = 0; i < r->n; i++)
    {
        struct cls *c = &r->c[i];
        fmt_set(c->lo, c->count, lo, sizeof(lo));
        fmt_set(c->hi, c->count, hi, sizeof(hi));
        if (c->exc) P(name, "%s: %lu differ, exception 0x%lx, low {%s} high {%s}",
                      lbl, (unsigned long)c->count, (unsigned long)c->exc, lo, hi);
        else P(name, "%s: %lu differ, size %lu, low {%s} high {%s}",
               lbl, (unsigned long)c->count, (unsigned long)c->res, lo, hi);
    }
    r->n = 0;
}

static void run_feed(const char *name, const char *lbl, struct run *r, ULONG v,
                     DWORD exc, ULONG res, DWORD uexc, ULONG ures)
{
    int i, differs = (exc != uexc) || (!exc && res != ures);
    struct cls *c = NULL;
    (void)name; (void)lbl;
    if (!differs) return;
    for (i = 0; i < r->n; i++)
        if (r->c[i].exc == exc && r->c[i].res == res) c = &r->c[i];
    if (!c)
    {
        if (r->n == 16) return;
        c = &r->c[r->n++];
        memset(c, 0, sizeof(*c));
        c->exc = exc;
        c->res = res;
    }
    c->count++;
    c->lo[v & 0xff] = 1;
    c->hi[(v >> 8) & 0xff] = 1;
}

static void test_type(const char *t)
{
    char nsz[64], nmr[64], num[64], nfr[64], line[1024];
    size_fn fsz;
    marshal_fn fmr, fum;
    free_fn ffr;
    union store obj, out, nul, good;
    unsigned char *wire = NULL, *buf;
    ULONG wire_len = 0;
    int k = kind_of(t), have_wire = 0, have_good = 0;
    ULONG i, fl, len;
    DWORD exc, uexc;
    ULONG res, ures;
    static const ULONG starts[] = { 0, 1, 2, 3, 4, 5, 7, 8, 9, 16, 17 };
    static const ULONG flagset[] = { 0x0, 0x10, 0x2 };

    snprintf(nsz, sizeof(nsz), "%s_UserSize64", t);
    snprintf(nmr, sizeof(nmr), "%s_UserMarshal64", t);
    snprintf(num, sizeof(num), "%s_UserUnmarshal64", t);
    snprintf(nfr, sizeof(nfr), "%s_UserFree64", t);
    fsz = (size_fn)get_fn(nsz);
    fmr = (marshal_fn)get_fn(nmr);
    fum = (marshal_fn)get_fn(num);
    ffr = (free_fn)get_fn(nfr);
    if (!fsz) P(nsz, "missing");
    if (!fmr) P(nmr, "missing");
    if (!fum) P(num, "missing");
    if (!ffr) P(nfr, "missing");
    if (!fsz && !fmr && !fum && !ffr) return;

    if (!make_obj(t, &obj))
    {
        P(nsz, "setup failed, no object to marshal");
        return;
    }

    /* Size: starting sizes on one line */
    if (fsz)
    {
        struct run r;
        memset(&r, 0, sizeof(r));
        len = 0;
        line[0] = 0;
        call_size(fsz, 0, 0, &obj, &ures, &uexc);
        for (i = 0; i < sizeof(starts) / sizeof(starts[0]); i++)
        {
            call_size(fsz, 0, starts[i], &obj, &res, &exc);
            len += snprintf(line + len, sizeof(line) - len, "%s%s", len ? " " : "",
                            exc ? "E" : "");
            if (exc) len += snprintf(line + len, sizeof(line) - len, "%lx", (unsigned long)exc);
            else len += snprintf(line + len, sizeof(line) - len, "%lu", (unsigned long)res);
        }
        {
            char a1[48], a2[48];
            DWORD nexc;
            ULONG nres;
            memset(&nul, 0, sizeof(nul));
            call_size(fsz, 0x10, 0, &obj, &res, &exc);
            call_size(fsz, 0, 0, &nul, &nres, &nexc);
            if (exc) snprintf(a1, sizeof(a1), "exc 0x%lx", (unsigned long)exc);
            else snprintf(a1, sizeof(a1), "%lu", (unsigned long)res);
            if (nexc) snprintf(a2, sizeof(a2), "exc 0x%lx", (unsigned long)nexc);
            else snprintf(a2, sizeof(a2), "%lu", (unsigned long)nres);
            P(nsz, "by start: %s; flags 0x10: %s; null object: %s", line, a1, a2);
        }

        for (i = 1; i <= 0xffff; i++)
        {
            call_size(fsz, i, 0, &obj, &res, &exc);
            run_feed(nsz, "low word", &r, i, exc, res, uexc, ures);
        }
        run_flush(nsz, "low word", &r);
        memset(&r, 0, sizeof(r));
        for (i = 1; i <= 0xffff; i++)
        {
            call_size(fsz, i << 16, 0, &obj, &res, &exc);
            run_feed(nsz, "high word", &r, i, exc, res, uexc, ures);
        }
        run_flush(nsz, "high word", &r);

    }

    /* Marshal: every flag set on one line; keep the wire of flags 0 */
    if (fmr && fsz)
    {
        len = 0;
        line[0] = 0;
        for (i = 0; i < sizeof(flagset) / sizeof(flagset[0]); i++)
        {
            unsigned char *ret;
            ULONG sz, j;
            DWORD mexc;
            fl = flagset[i];
            call_size(fsz, fl, 0, &obj, &sz, &exc);
            if (exc)
            {
                len += snprintf(line + len, sizeof(line) - len, "%s0x%lx: size exc 0x%lx",
                                len ? "; " : "", (unsigned long)fl, (unsigned long)exc);
                continue;
            }
            buf = malloc(sz + 64);
            memset(buf, 0xaa, sz + 64);
            call_marshal(fmr, fl, buf, &obj, &ret, &mexc);
            if (mexc)
            {
                len += snprintf(line + len, sizeof(line) - len, "%s0x%lx: exc 0x%lx",
                                len ? "; " : "", (unsigned long)fl, (unsigned long)mexc);
                free(buf);
                continue;
            }
            {
                int guard = (ULONG)(ret - buf) <= sz + 64;
                for (j = (ULONG)(ret - buf); guard && j < sz + 64; j++)
                    if (buf[j] != 0xaa) guard = 0;
                len += snprintf(line + len, sizeof(line) - len,
                                "%s0x%lx: %lu bytes%s", len ? "; " : "", (unsigned long)fl,
                                (unsigned long)(ret - buf), guard ? "" : ", GUARD BROKEN");
            }
            if (fl == 0x0 && !have_wire)
            {
                ULONG j2 = 0, end = (ULONG)(ret - buf);
                /* the handle of a global block is written as a pointer too */
                void *h = (k == K_STG) ? obj.stg.hGlobal : obj.p;
                ULONG lo = (ULONG)(ULONG_PTR)h;
                int tok = (k == K_HANDLE || k == K_HGLOBAL || k == K_STG);
                char w[4096];
                size_t wl = 0;
                w[0] = 0;
                while (j2 < end && j2 < 32 && wl < sizeof(w) - 32)
                {
                    if (tok && j2 + sizeof(void *) <= end && !memcmp(buf + j2, &h, sizeof(void *)))
                    { wl += sprintf(w + wl, " <handle8>"); j2 += sizeof(void *); }
                    else if (tok && j2 + 4 <= end && !memcmp(buf + j2, &lo, 4))
                    { wl += sprintf(w + wl, " <handle4>"); j2 += 4; }
                    else { wl += sprintf(w + wl, " %02x", buf[j2]); j2++; }
                }
                P(nmr, "wire%s:%s", end > 32 ? " (first 32 bytes)" : "", w);
                wire = malloc(sz + 64);
                memcpy(wire, buf, sz + 64);
                wire_len = end;
                have_wire = 1;
            }
            free(buf);
        }
        P(nmr, "%s", line);
    }

    /* Unmarshal what Marshal wrote, then free the result */
    if (fum && have_wire)
    {
        unsigned char *ret;
        memset(&out, 0, sizeof(out));
        call_marshal(fum, 0x0, wire, &out, &ret, &exc);
        if (exc) P(num, "exception 0x%lx", (unsigned long)exc);
        else
        {
            P(num, "returned offset %lu, same length: %s, value equal to original: %s",
              (unsigned long)(ret - wire), (ULONG)(ret - wire) == wire_len ? "yes" : "no",
              same_value(k, &out, &obj) ? "yes" : "no");
            if (k != K_HANDLE) print_value(num, "value", k, &out);
            good = out;
            have_good = 1;
        }
        if (k == K_HANDLE)
        {
            /* Corrupt the context (first four bytes) for every 16-bit value */
            ULONG v, n_exc = 0, n_val = 0, n_same = 0, code = 0;
            for (v = 0; v <= 0xffff; v++)
            {
                unsigned char w[64];
                memcpy(w, wire, wire_len);
                memcpy(w, &v, 4);
                memset(&out, 0, sizeof(out));
                call_marshal(fum, 0x0, w, &out, &ret, &exc);
                if (exc) { n_exc++; code = exc; }
                else if (same_value(k, &out, &obj)) n_same++;
                else n_val++;
            }
            P(num, "context 0..0xffff: %lu exc 0x%lx, %lu value, %lu same",
              (unsigned long)n_exc, (unsigned long)code, (unsigned long)n_val, (unsigned long)n_same);
        }
        if (ffr && have_good)
        {
            DWORD fexc;
            call_free(ffr, 0x0, &good, &fexc);
            if (fexc) P(nfr, "exception 0x%lx", (unsigned long)fexc);
            else
                P(nfr, "returned%s",
                  !strcmp(t, "HWND") ? (IsWindow((HWND)obj.p) ? ", window still there" : ", window gone") : "");
        }
    }

    if (ffr)
    {
        DWORD fexc;
        memset(&nul, 0, sizeof(nul));
        call_free(ffr, 0x0, &nul, &fexc);
        if (fexc) P(nfr, "null output: exception 0x%lx", (unsigned long)fexc);
        else P(nfr, "null output: returned");
    }

    if (k == K_CF && fsz)
    {
        struct run r;
        memset(&r, 0, sizeof(r));
        for (i = 0; i <= 0xffff; i++)
        {
            union store cf;
            cf.w = (WORD)i;
            call_size(fsz, 0x0, 0, &cf, &ures, &uexc);
            call_size(fsz, 0x2, 0, &cf, &res, &exc);
            run_feed(nsz, "format", &r, i, exc, res, uexc, ures);
        }
        run_flush(nsz, "format, context 2", &r);
    }

    if (k == K_STG && fsz)
    {
        struct run r;
        memset(&r, 0, sizeof(r));
        call_size(fsz, 0, 0, &obj, &ures, &uexc);
        for (i = 0; i <= 15; i++)
        {
            union store s;
            s = obj;
            s.stg.tymed = i;
            call_size(fsz, 0, 0, &s, &res, &exc);
            run_feed(nsz, "tymed", &r, i, exc, res, uexc, ures);
        }
        run_flush(nsz, "tymed", &r);
    }

    destroy_obj(t, &obj);
    free(wire);
}

int main(void)
{
    static const char *types[] = {
        "HWND", "CLIPFORMAT", "HBITMAP", "HDC", "HGLOBAL", "HICON",
        "HMENU", "HACCEL", "HPALETTE", "STGMEDIUM", "SNB", "HSTRING"
    };
    size_t i;

    AddVectoredExceptionHandler(1, guard_handler);
    mods[0] = LoadLibraryA("ole32.dll");
    mods[1] = LoadLibraryA("combase.dll");
    p_wcs = (wcs_fn)get_fn("WindowsCreateString");
    p_wds = (wds_fn)get_fn("WindowsDeleteString");
    p_wgr = (wgr_fn)get_fn("WindowsGetStringRawBuffer");
    p_ctm_alloc = (ctm_alloc_fn)get_fn("CoTaskMemAlloc");
    p_ctm_free = (ctm_free_fn)get_fn("CoTaskMemFree");

    for (i = 0; i < sizeof(types) / sizeof(types[0]); i++)
        test_type(types[i]);

    return 0;
}
