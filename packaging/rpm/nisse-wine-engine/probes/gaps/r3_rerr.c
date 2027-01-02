/* SPDX-License-Identifier: LGPL-2.1-or-later */
/*
 * Error object functions of combase: RoOriginateError(W), RoTransformError(W),
 * RoGetMatchingRestrictedErrorInfo, Get/SetRestrictedErrorInfo, RoOriginateLanguageException,
 * RoCaptureErrorContext, RoClearError and the error reporting flags. Every output line
 * starts with the name of the function it is about.
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <wchar.h>
#include <windows.h>

#define NOT_CALLED ((HRESULT)0x7EEDBEEF)
#define FLAG_SUPPRESS_EXC 0x1
#define FLAG_FORCE_EXC 0x2
#define FLAG_USE_SETERRORINFO 0x4
#define FLAG_SUPPRESS_SETERRORINFO 0x8
#define ARR(a) (sizeof(a) / sizeof((a)[0]))
/* groups to run: 1 origination, 2 transformation, 4 get/set/language, 8 capture and clear, 16 flags, 0x20 matching;
   0x100 only the COM mode, 0x200 the COM mode too */
#define RUN_MASK 0x23F
#define FALLBACK_TEXT L"The text associated with this error code could not be found.\r\n"
#ifndef E_FILENOTFOUND
#define E_FILENOTFOUND HRESULT_FROM_WIN32(ERROR_FILE_NOT_FOUND)
#endif
#ifndef COINIT_APARTMENTTHREADED
#define COINIT_APARTMENTTHREADED 0x2
#endif

static int skip(const char *name) {
    char a[4000], b[200];
    if (!GetEnvironmentVariableA("GAP_LEFT", a, sizeof(a))) return 0;
    sprintf(b, ",%s,", name);
    return strstr(a, b) != NULL;
}

/* a function may be called: it is loaded and not left out */
#define CAN(name, fn) ((fn) != NULL && !skip(name))

/* ---- interface layouts ---- */

typedef struct RIEI RIEI;
typedef struct RIEI_VT {
    HRESULT (WINAPI *QueryInterface)(RIEI *, const GUID *, void **);
    ULONG (WINAPI *AddRef)(RIEI *);
    ULONG (WINAPI *Release)(RIEI *);
    HRESULT (WINAPI *GetErrorDetails)(RIEI *, BSTR *, HRESULT *, BSTR *, BSTR *);
    HRESULT (WINAPI *GetReference)(RIEI *, BSTR *);
} RIEI_VT;
struct RIEI { const RIEI_VT *lpVtbl; };

typedef struct IEI IEI;
typedef struct IEI_VT {
    HRESULT (WINAPI *QueryInterface)(IEI *, const GUID *, void **);
    ULONG (WINAPI *AddRef)(IEI *);
    ULONG (WINAPI *Release)(IEI *);
    HRESULT (WINAPI *GetGUID)(IEI *, GUID *);
    HRESULT (WINAPI *GetSource)(IEI *, BSTR *);
    HRESULT (WINAPI *GetDescription)(IEI *, BSTR *);
    HRESULT (WINAPI *GetHelpFile)(IEI *, BSTR *);
    HRESULT (WINAPI *GetHelpContext)(IEI *, DWORD *);
} IEI_VT;
struct IEI { const IEI_VT *lpVtbl; };

typedef struct IUNK_VT {
    HRESULT (WINAPI *QueryInterface)(void *, const GUID *, void **);
    ULONG (WINAPI *AddRef)(void *);
    ULONG (WINAPI *Release)(void *);
} IUNK_VT;

typedef BOOL (WINAPI *fn_origW)(HRESULT, UINT32, const WCHAR *);
typedef BOOL (WINAPI *fn_orig)(HRESULT, void *);
typedef BOOL (WINAPI *fn_transW)(HRESULT, HRESULT, UINT32, const WCHAR *);
typedef BOOL (WINAPI *fn_trans)(HRESULT, HRESULT, void *);
typedef HRESULT (WINAPI *fn_match)(HRESULT, RIEI **);
typedef HRESULT (WINAPI *fn_get)(RIEI **);
typedef HRESULT (WINAPI *fn_set)(RIEI *);
typedef BOOL (WINAPI *fn_lang)(HRESULT, void *, void *);
typedef HRESULT (WINAPI *fn_capture)(HRESULT);
typedef void (WINAPI *fn_clear)(void);
typedef HRESULT (WINAPI *fn_getflags)(UINT32 *);
typedef HRESULT (WINAPI *fn_setflags)(UINT32);
typedef HRESULT (WINAPI *fn_createstr)(const WCHAR *, UINT32, void **);
typedef HRESULT (WINAPI *fn_deletestr)(void *);
typedef HRESULT (WINAPI *fn_coinit)(void *, DWORD);
typedef void (WINAPI *fn_couninit)(void);
typedef BSTR (WINAPI *fn_sysalloc)(const WCHAR *);
typedef UINT (WINAPI *fn_strlen)(BSTR);
typedef void (WINAPI *fn_sysfree)(BSTR);
typedef HRESULT (WINAPI *fn_geterrinfo)(ULONG, void **);

static fn_origW p_origW;
static fn_orig p_orig;
static fn_transW p_transW;
static fn_trans p_trans;
static fn_match p_match;
static fn_get p_get;
static fn_set p_set;
static fn_lang p_lang;
static fn_capture p_capture;
static fn_clear p_clear;
static fn_getflags p_getflags;
static fn_setflags p_setflags;
static fn_createstr p_createstr;
static fn_deletestr p_deletestr;
static fn_coinit p_coinit;
static fn_couninit p_couninit;
static fn_sysalloc p_sysalloc;
static fn_strlen p_strlen;
static fn_sysfree p_sysfree;
static fn_geterrinfo p_geterrinfo;

static const GUID iid_unknown = {0x00000000, 0x0000, 0x0000, {0xC0, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x46}};
static const GUID iid_rei = {0x82ba7092, 0x4c88, 0x427d, {0xa7, 0xbc, 0x16, 0xdd, 0x93, 0xfe, 0xb6, 0x7e}};

static WCHAR big[601];
static const WCHAR emb[] = {'a', 'b', 0, 'c', 'd', 0};
static const WCHAR uni[] = {'h', 0xe9, 'l', 'l', 'o', 0};
static const WCHAR hello[] = {'h', 'e', 'l', 'l', 'o', 0};
static const char *cur_mode = "no COM";

/* ---- text helpers ---- */

static char ring[16][256];
static int ring_next;

static char *slot(void) {
    ring_next = (ring_next + 1) % 16;
    return ring[ring_next];
}

static const char *hr_s(HRESULT hr) {
    static const struct { HRESULT hr; const char *name; } names[] = {
        {S_OK, "S_OK"}, {S_FALSE, "S_FALSE"}, {E_FAIL, "E_FAIL"},
        {E_UNEXPECTED, "E_UNEXPECTED"}, {E_POINTER, "E_POINTER"},
        {E_NOTIMPL, "E_NOTIMPL"}, {E_INVALIDARG, "E_INVALIDARG"},
        {E_OUTOFMEMORY, "E_OUTOFMEMORY"}, {E_ACCESSDENIED, "E_ACCESSDENIED"},
        {E_FILENOTFOUND, "E_FILENOTFOUND"}, {E_NOINTERFACE, "E_NOINTERFACE"},
        {NOT_CALLED, "not called"}};
    char *b = slot();
    size_t i;
    for (i = 0; i < ARR(names); i++)
        if (names[i].hr == hr) return names[i].name;
    sprintf(b, "0x%08lX", (unsigned long)(DWORD)hr);
    return b;
}

static const char *bool_s(int r) {
    return r ? "TRUE" : "FALSE";
}

/* a string of n characters as text: at most 40 of them, then its length */
static const char *fmt_n(const WCHAR *s, size_t n) {
    char *b = slot();
    size_t i = 0, k;
    if (!s) return "null";
    b[i++] = '"';
    for (k = 0; k < n && k < 40; k++) {
        WCHAR c = s[k];
        if (c == '\r') { b[i++] = '\\'; b[i++] = 'r'; }
        else if (c == '\n') { b[i++] = '\\'; b[i++] = 'n'; }
        else if (c < 32 || c > 126) b[i++] = '?';
        else b[i++] = (char)c;
    }
    b[i++] = '"';
    if (n > 40) { b[i++] = '.'; b[i++] = '.'; b[i++] = '.'; }
    sprintf(b + i, "(len %lu)", (unsigned long)n);
    return b;
}

/* a BSTR compared with the system text of its code and with the fixed fallback text */
static size_t bstr_len(BSTR b) {
    return p_strlen ? p_strlen(b) : wcslen(b);
}

static const char *desc_s(BSTR s, const WCHAR *sys) {
    if (!s) return "null";
    if (sys && !wcscmp(s, sys)) return "system";
    if (!wcscmp(s, FALLBACK_TEXT)) return "fallback";
    return fmt_n(s, bstr_len(s));
}

/* the system text for an HRESULT from FormatMessage, NULL when there is none; free with sys_free */
static WCHAR *sys_text(HRESULT hr) {
    WCHAR *text = NULL;
    DWORD len = FormatMessageW(FORMAT_MESSAGE_ALLOCATE_BUFFER | FORMAT_MESSAGE_FROM_SYSTEM |
            FORMAT_MESSAGE_IGNORE_INSERTS, NULL, (DWORD)hr, 0, (LPWSTR)&text, 0, NULL);
    return len ? text : NULL;
}

static void sys_free(WCHAR *t) {
    if (t) LocalFree(t);
}

static void free_bstr(BSTR b) {
    if (b && p_sysfree) p_sysfree(b);
}

static void release_iunk(void *p) {
    ((IUNK_VT *)*(void **)p)->Release(p);
}

static void rel_rei(RIEI *o) {
    if (o && o != (RIEI *)1) o->lpVtbl->Release(o);
}

static const char *outst(RIEI *o) {
    if (o == (RIEI *)1) return "untouched";
    return o ? "set" : "null";
}

/* the restricted details of an object: desc is compared with the system text, rdesc with msg */
static void det(RIEI *o, const WCHAR *sys, HRESULT code, const WCHAR *msg, UINT32 mlen, char *out) {
    BSTR desc = NULL, rdesc = NULL, sid = NULL;
    HRESULT err = 0, hr;
    char dtxt[128], rtxt[128];

    hr = o->lpVtbl->GetErrorDetails(o, &desc, &err, &rdesc, &sid);
    if (FAILED(hr)) {
        sprintf(out, "details=%s", hr_s(hr));
        return;
    }
    strcpy(dtxt, desc_s(desc, sys));
    if (!rdesc) strcpy(rtxt, "null");
    else if (sys && !wcscmp(rdesc, sys)) strcpy(rtxt, "system");
    else if (!wcscmp(rdesc, FALLBACK_TEXT)) strcpy(rtxt, "fallback");
    else if (msg && mlen && bstr_len(rdesc) == mlen && memcmp(rdesc, msg, mlen * sizeof(WCHAR)) == 0)
        strcpy(rtxt, "same");
    else strcpy(rtxt, fmt_n(rdesc, bstr_len(rdesc)));
    sprintf(out, "desc=%s", dtxt);
    if (err != code) sprintf(out + strlen(out), " err=%s", hr_s(err));
    if (strcmp(rtxt, "same") != 0) sprintf(out + strlen(out), " rdesc=%s", rtxt);
    if (sid) strcat(out, " sid=set");
    free_bstr(desc);
    free_bstr(rdesc);
    free_bstr(sid);
}

/* one GetRestrictedErrorInfo call: the object it hands over is read and released */
static void get_once(const WCHAR *sys, HRESULT code, const WCHAR *msg, UINT32 mlen, char *out) {
    RIEI *o = NULL;
    HRESULT g;
    char d[512];

    if (!CAN("GetRestrictedErrorInfo", p_get)) {
        strcpy(out, "not called");
        return;
    }
    g = p_get(&o);
    if (g == S_OK && o) {
        det(o, sys, code, msg, mlen, d);
        sprintf(out, "S_OK %s", d);
        o->lpVtbl->Release(o);
    } else {
        sprintf(out, "%s", hr_s(g));
    }
}

/* empties the thread of restricted error info: each object handed over is released */
static void clear_thread(void) {
    int i;
    for (i = 0; i < 8 && CAN("GetRestrictedErrorInfo", p_get); i++) {
        RIEI *o = NULL;
        if (p_get(&o) == S_OK && o) o->lpVtbl->Release(o);
        else break;
    }
}

/* GetErrorInfo: takes the thread's IErrorInfo and reads its description */
static void get_ei_text(const WCHAR *sys, char *out) {
    void *ei = NULL;
    HRESULT h;
    if (!CAN("GetErrorInfo", p_geterrinfo)) {
        strcpy(out, "not called");
        return;
    }
    h = p_geterrinfo(0, &ei);
    if (h == S_OK && ei) {
        BSTR desc = NULL;
        HRESULT hd = ((IEI *)ei)->lpVtbl->GetDescription((IEI *)ei, &desc);
        if (SUCCEEDED(hd)) sprintf(out, "S_OK desc=%s", desc_s(desc, sys));
        else sprintf(out, "S_OK description %s", hr_s(hd));
        free_bstr(desc);
        ((IEI *)ei)->lpVtbl->Release((IEI *)ei);
    } else {
        sprintf(out, "%s", hr_s(h));
    }
}

static int orig_w(HRESULT hr, UINT32 n, const WCHAR *m) {
    return CAN("RoOriginateErrorW", p_origW) ? p_origW(hr, n, m) : -1;
}

static int orig_h(HRESULT hr, void *h) {
    return CAN("RoOriginateError", p_orig) ? p_orig(hr, h) : -1;
}

static void *mk_h(const WCHAR *s, UINT32 len) {
    void *h = NULL;
    if (!s || !CAN("WindowsCreateString", p_createstr)) return NULL;
    p_createstr(s, len, &h);
    return h;
}

static void free_h(void *h) {
    if (h && p_deletestr) p_deletestr(h);
}

/* run-length output of a loop: consecutive codes with the same outcome share a line */
typedef struct { char cur[512]; unsigned long start, end; int have; } rle_t;

static void rle_flush(rle_t *r, const char *fn) {
    if (!r->have) return;
    if (r->start == r->end)
        printf("%s: [%s] code 0x%08lX %s\n", fn, cur_mode, r->start, r->cur);
    else
        printf("%s: [%s] codes 0x%08lX-0x%08lX %s\n", fn, cur_mode, r->start, r->end, r->cur);
    r->have = 0;
}

static void rle_add(rle_t *r, const char *fn, unsigned long code, const char *outcome) {
    if (r->have && r->end + 1 == code && strcmp(r->cur, outcome) == 0) {
        r->end = code;
        return;
    }
    rle_flush(r, fn);
    strncpy(r->cur, outcome, sizeof(r->cur) - 1);
    r->cur[sizeof(r->cur) - 1] = 0;
    r->start = r->end = code;
    r->have = 1;
}

/* a code probe: writes the outcome of one code into out */
typedef void (*probe_fn)(HRESULT code, char *out);

/* runs a probe over the failure codes of facility 7 and over codes 0 to 255 */
static void run_codes(const char *fn, probe_fn f) {
    rle_t rl;
    unsigned long c, usual;
    char out[512];

    rl.have = 0;
    usual = 0;
    for (c = 0x80070000UL; c < 0x80070100UL; c++) {
        f((HRESULT)c, out);
        if (out[0]) rle_add(&rl, fn, c, out);
        else usual++;
    }
    rle_flush(&rl, fn);
    printf("%s: [%s] codes 0x80070000-0x800700FF: %lu as usual, the others are listed above\n", fn, cur_mode, usual);
    rl.have = 0;
    usual = 0;
    for (c = 0; c < 0x100UL; c++) {
        f((HRESULT)c, out);
        if (out[0]) rle_add(&rl, fn, c, out);
        else usual++;
    }
    rle_flush(&rl, fn);
    printf("%s: [%s] codes 0x00000000-0x000000FF: %lu as usual, the others are listed above\n", fn, cur_mode, usual);
}

/* the usual answer of an origination or transformation: TRUE with the FormatMessage text
   (or the fixed fallback text where there is none) and a matching code; FALSE with nothing stored */
static int usual_origin(int r, const char *g, const WCHAR *sys) {
    if (r) return strcmp(g, sys ? "S_OK desc=system" : "S_OK desc=fallback") == 0;
    return strcmp(g, "S_FALSE") == 0;
}

/* ---- custom IRestrictedErrorInfo objects (never freed, so their counts can be read) ---- */

/* behavior of the custom object, set before each use */
static int cfg_rei = 1;      /* QueryInterface grants IRestrictedErrorInfo */
static int cfg_any = 0;      /* QueryInterface grants every IID */
/* calls Windows made on the custom object: QI for IUnknown, IRestrictedErrorInfo, other; AddRef; Release; details; reference */
static int calls[7];
static GUID first_other;     /* the first IID other than IUnknown and IRestrictedErrorInfo that was asked for */
static int have_other;

static const char *guid_s(const GUID *g) {
    char *b = slot();
    sprintf(b, "{%08lX-%04X-%04X-%02X%02X-%02X%02X%02X%02X%02X%02X}", (unsigned long)g->Data1,
            (unsigned)g->Data2, (unsigned)g->Data3, g->Data4[0], g->Data4[1], g->Data4[2], g->Data4[3],
            g->Data4[4], g->Data4[5], g->Data4[6], g->Data4[7]);
    return b;
}
static int cfg_det = 0;      /* GetErrorDetails variant */
static int cfg_ref = 0;      /* GetReference variant */
static HRESULT cfg_err = E_ACCESSDENIED;

struct cust { const RIEI_VT *lpVtbl; LONG refs; };

static HRESULT WINAPI cust_qi(RIEI *self, const GUID *riid, void **out) {
    if (!out) return E_POINTER;
    *out = NULL;
    if (!riid) return E_POINTER;
    if (memcmp(riid, &iid_unknown, sizeof(GUID)) == 0) calls[0]++;
    else if (memcmp(riid, &iid_rei, sizeof(GUID)) == 0) calls[1]++;
    else {
        calls[2]++;
        if (!have_other) {
            have_other = 1;
            first_other = *riid;
        }
    }
    if (cfg_any || memcmp(riid, &iid_unknown, sizeof(GUID)) == 0 ||
            (cfg_rei && memcmp(riid, &iid_rei, sizeof(GUID)) == 0)) {
        *out = self;
        ((struct cust *)self)->refs++;
        return S_OK;
    }
    return E_NOINTERFACE;
}

static ULONG WINAPI cust_addref(RIEI *self) {
    calls[3]++;
    return (ULONG)++((struct cust *)self)->refs;
}

static ULONG WINAPI cust_release(RIEI *self) {
    calls[4]++;
    return (ULONG)--((struct cust *)self)->refs;
}

static HRESULT WINAPI cust_details(RIEI *self, BSTR *desc, HRESULT *err, BSTR *rdesc, BSTR *sid) {
    (void)self;
    calls[5]++;
    if (!desc || !err || !rdesc || !sid) return E_POINTER;
    *desc = NULL;
    *rdesc = NULL;
    *sid = NULL;
    *err = cfg_err;
    switch (cfg_det) {
    case 0:
        if (p_sysalloc) {
            *desc = p_sysalloc(L"custom description");
            *rdesc = p_sysalloc(L"custom restricted");
        }
        return S_OK;
    case 1:
        return S_OK;
    case 2:
        return E_FAIL;
    case 3:
        if (p_sysalloc) *desc = p_sysalloc(L"custom description");
        return S_OK;
    case 4:
        if (p_sysalloc) {
            *desc = p_sysalloc(L"custom description");
            *rdesc = p_sysalloc(L"custom restricted");
            *sid = p_sysalloc(L"custom sid");
        }
        return S_OK;
    }
    return E_NOTIMPL;
}

static HRESULT WINAPI cust_getref(RIEI *self, BSTR *ref) {
    (void)self;
    calls[6]++;
    if (!ref) return E_POINTER;
    *ref = NULL;
    switch (cfg_ref) {
    case 0:
        return S_OK;
    case 1:
        if (p_sysalloc) *ref = p_sysalloc(L"custom reference");
        return S_OK;
    }
    return E_NOTIMPL;
}

static const RIEI_VT cust_vt = {cust_qi, cust_addref, cust_release, cust_details, cust_getref};

static void cust_init(struct cust *c) {
    c->lpVtbl = &cust_vt;
    c->refs = 1;
}

/* ---- custom IUnknown used as language exception ---- */

struct lexobj { const IUNK_VT *lpVtbl; LONG refs; };
static struct lexobj lex_obj;

static HRESULT WINAPI lex_qi(void *self, const GUID *riid, void **out) {
    if (!out) return E_POINTER;
    *out = NULL;
    if (!riid) return E_POINTER;
    if (memcmp(riid, &iid_unknown, sizeof(GUID)) == 0) {
        *out = self;
        ((struct lexobj *)self)->refs++;
        return S_OK;
    }
    return E_NOINTERFACE;
}

static ULONG WINAPI lex_addref(void *self) {
    return (ULONG)++((struct lexobj *)self)->refs;
}

static ULONG WINAPI lex_release(void *self) {
    return (ULONG)--((struct lexobj *)self)->refs;
}

static const IUNK_VT lex_vt = {lex_qi, lex_addref, lex_release};

/* ---- code probes (used by run_codes) ---- */

static void pr_origW(HRESULT code, char *out) {
    WCHAR *sys;
    char g[512];
    int r;
    clear_thread();
    sys = sys_text(code);
    r = orig_w(code, 5, hello);
    get_once(sys, code, hello, 5, g);
    out[0] = 0;
    if (!usual_origin(r, g, sys)) sprintf(out, "ret=%s get=%s", bool_s(r), g);
    sys_free(sys);
}

static void pr_orig(HRESULT code, char *out) {
    WCHAR *sys;
    void *h;
    char g[512];
    int r;
    clear_thread();
    sys = sys_text(code);
    h = mk_h(hello, 5);
    r = orig_h(code, h);
    get_once(sys, code, hello, 5, g);
    out[0] = 0;
    if (!usual_origin(r, g, sys)) sprintf(out, "ret=%s get=%s", bool_s(r), g);
    free_h(h);
    sys_free(sys);
}

static void pr_transW(HRESULT code, char *out) {
    WCHAR *sys;
    char g[512];
    int r;
    clear_thread();
    sys = sys_text(code);
    r = CAN("RoTransformErrorW", p_transW) ? p_transW(E_FAIL, code, 5, hello) : -1;
    get_once(sys, code, hello, 5, g);
    out[0] = 0;
    if (!usual_origin(r, g, sys)) sprintf(out, "ret=%s get=%s", bool_s(r), g);
    sys_free(sys);
}

static void pr_trans(HRESULT code, char *out) {
    WCHAR *sys;
    void *h;
    char g[512];
    int r;
    clear_thread();
    sys = sys_text(code);
    h = mk_h(hello, 5);
    r = CAN("RoTransformError", p_trans) ? p_trans(E_FAIL, code, h) : -1;
    get_once(sys, code, hello, 5, g);
    out[0] = 0;
    if (!usual_origin(r, g, sys)) sprintf(out, "ret=%s get=%s", bool_s(r), g);
    free_h(h);
    sys_free(sys);
}

static void pr_match(HRESULT code, char *out) {
    RIEI *obj = NULL;
    WCHAR *sys = sys_text(code);
    HRESULT ret;
    char d[512];
    clear_thread();
    ret = p_match(code, &obj);
    if (obj && ret == S_OK) det(obj, sys, code, NULL, 0, d);
    else strcpy(d, obj ? "object (not S_OK)" : "no object");
    if (obj) obj->lpVtbl->Release(obj);
    out[0] = 0;
    /* usual: nothing stored and S_FALSE, or the system text of the code twice */
    if (ret == S_FALSE && !obj) out[0] = 0;
    else if (ret == S_OK && strcmp(d, sys ? "desc=system rdesc=system" : "desc=fallback rdesc=fallback") == 0) out[0] = 0;
    else sprintf(out, "ret=%s %s", hr_s(ret), d);
    sys_free(sys);
}

static void pr_capture(HRESULT code, char *out) {
    WCHAR *sys = sys_text(code);
    HRESULT r;
    char g[512];
    clear_thread();
    r = p_capture(code);
    get_once(sys, code, NULL, 0, g);
    /* usual: a failure code leaves its system text, a success code gives E_INVALIDARG and nothing */
    out[0] = 0;
    if (r == S_OK && strcmp(g, sys ? "S_OK desc=system rdesc=system" : "S_OK desc=fallback rdesc=fallback") == 0)
        out[0] = 0;
    else if (r == E_INVALIDARG && strcmp(g, "S_FALSE") == 0)
        out[0] = 0;
    else sprintf(out, "ret=%s get=%s", hr_s(r), g);
    sys_free(sys);
}

static void pr_lang(HRESULT code, char *out) {
    WCHAR *sys = sys_text(code);
    void *h = mk_h(hello, 5);
    int r;
    char g[512];
    clear_thread();
    lex_obj.lpVtbl = &lex_vt;
    lex_obj.refs = 1;
    r = p_lang(code, h, &lex_obj);
    get_once(sys, code, hello, 5, g);
    out[0] = 0;
    if (!(usual_origin(r, g, sys) && lex_obj.refs == 1))
        sprintf(out, "ret=%s lex refs %ld get=%s", bool_s(r), (long)lex_obj.refs, g);
    free_h(h);
    sys_free(sys);
}

/* ---- RoOriginateErrorW ---- */

struct ocase_w { const char *label; HRESULT hr; UINT32 n; const WCHAR *msg; };

static void t_origW(void) {
    static const struct ocase_w cases[] = {
        {"E_FAIL n=5 hello", E_FAIL, 5, hello},
        {"E_FAIL n=0 hello", E_FAIL, 0, hello},
        {"E_FAIL n=1 hello", E_FAIL, 1, hello},
        {"E_FAIL n=3 hello", E_FAIL, 3, hello},
        {"E_FAIL n=0xFFFFFFFF hello", E_FAIL, 0xFFFFFFFFu, hello},
        {"E_FAIL n=5 embedded NUL", E_FAIL, 5, emb},
        {"E_FAIL n=5 accented", E_FAIL, 5, uni},
        {"E_FAIL n=0 600 chars", E_FAIL, 0, big},
        {"E_FAIL n=511 600 chars", E_FAIL, 511, big},
        {"E_FAIL n=512 600 chars", E_FAIL, 512, big},
        {"E_FAIL n=513 600 chars", E_FAIL, 513, big},
        {"E_FAIL n=600 600 chars", E_FAIL, 600, big},
        {"E_FAIL n=0xFFFFFFFF 600 chars", E_FAIL, 0xFFFFFFFFu, big},
        {"S_OK n=5 hello", S_OK, 5, hello},
        {"S_FALSE n=5 hello", S_FALSE, 5, hello},
        {"E_ACCESSDENIED n=5 hello", E_ACCESSDENIED, 5, hello},
        {"code 1 n=5 hello", (HRESULT)1, 5, hello},
    };
    size_t i;
    if (!CAN("RoOriginateErrorW", p_origW)) return;
    for (i = 0; i < ARR(cases); i++) {
        const struct ocase_w *k = &cases[i];
        WCHAR *sys = sys_text(k->hr);
        int r;
        char g1[512], g2[512];
        clear_thread();
        r = orig_w(k->hr, k->n, k->msg);
        get_once(sys, k->hr, k->msg, k->n, g1);
        get_once(sys, k->hr, k->msg, k->n, g2);
        printf("RoOriginateErrorW: [%s] %s -> %s; GetRestrictedErrorInfo: %s; again: %s\n",
                cur_mode, k->label, bool_s(r), g1, g2);
        sys_free(sys);
    }

    /* a second origination replaces the first object, or a success code leaves it alone */
    {
        char g[512];
        WCHAR *sys;
        clear_thread();
        orig_w(E_FAIL, 5, hello);
        orig_w(E_ACCESSDENIED, 5, uni);
        sys = sys_text(E_ACCESSDENIED);
        get_once(sys, E_ACCESSDENIED, uni, 5, g);
        printf("RoOriginateErrorW: [%s] E_FAIL hello then E_ACCESSDENIED accented -> GetRestrictedErrorInfo: %s\n", cur_mode, g);
        sys_free(sys);
    }
    {
        char g[512];
        WCHAR *sys;
        clear_thread();
        orig_w(E_FAIL, 5, hello);
        orig_w(S_OK, 5, uni);
        sys = sys_text(E_FAIL);
        get_once(sys, E_FAIL, hello, 5, g);
        printf("RoOriginateErrorW: [%s] E_FAIL hello then S_OK accented -> GetRestrictedErrorInfo: %s\n", cur_mode, g);
        sys_free(sys);
    }
    {
        char g[512];
        WCHAR *sys;
        clear_thread();
        orig_w(E_FAIL, 5, hello);
        orig_w(S_FALSE, 5, uni);
        sys = sys_text(E_FAIL);
        get_once(sys, E_FAIL, hello, 5, g);
        printf("RoOriginateErrorW: [%s] E_FAIL hello then S_FALSE accented -> GetRestrictedErrorInfo: %s\n", cur_mode, g);
        sys_free(sys);
    }

    /* the thread's IErrorInfo after an origination: taken by GetErrorInfo, then the restricted object */
    {
        char e[512], g[512];
        WCHAR *sys;
        clear_thread();
        orig_w(E_FAIL, 5, hello);
        sys = sys_text(E_FAIL);
        get_ei_text(sys, e);
        get_once(sys, E_FAIL, hello, 5, g);
        printf("RoOriginateErrorW: [%s] E_FAIL hello, GetErrorInfo: %s; then GetRestrictedErrorInfo: %s\n", cur_mode, e, g);
        sys_free(sys);
    }
    {
        char g[512], e[512];
        WCHAR *sys;
        clear_thread();
        orig_w(E_FAIL, 5, hello);
        sys = sys_text(E_FAIL);
        get_once(sys, E_FAIL, hello, 5, g);
        get_ei_text(sys, e);
        printf("RoOriginateErrorW: [%s] E_FAIL hello, GetRestrictedErrorInfo: %s; then GetErrorInfo: %s\n", cur_mode, g, e);
        sys_free(sys);
    }

    run_codes("RoOriginateErrorW", pr_origW);
    clear_thread();
}

/* ---- RoOriginateError (HSTRING) ---- */

struct ocase_h { const char *label; HRESULT hr; const WCHAR *msg; UINT32 len; };

static void t_orig(void) {
    static const struct ocase_h cases[] = {
        {"E_FAIL hello", E_FAIL, hello, 5},
        {"E_FAIL accented", E_FAIL, uni, 5},
        {"E_FAIL embedded NUL len 6", E_FAIL, emb, 6},
        {"E_FAIL len 511 of 600 chars", E_FAIL, big, 511},
        {"E_FAIL len 512 of 600 chars", E_FAIL, big, 512},
        {"E_FAIL len 513 of 600 chars", E_FAIL, big, 513},
        {"E_FAIL len 600 of 600 chars", E_FAIL, big, 600},
        {"S_OK hello", S_OK, hello, 5},
        {"S_FALSE hello", S_FALSE, hello, 5},
        {"E_ACCESSDENIED hello", E_ACCESSDENIED, hello, 5},
    };
    size_t i;
    if (!CAN("RoOriginateError", p_orig)) return;
    for (i = 0; i < ARR(cases); i++) {
        const struct ocase_h *k = &cases[i];
        WCHAR *sys = sys_text(k->hr);
        void *h = mk_h(k->msg, k->len);
        int r;
        char g[512];
        clear_thread();
        r = orig_h(k->hr, h);
        get_once(sys, k->hr, k->msg, k->len, g);
        printf("RoOriginateError: [%s] %s -> %s; GetRestrictedErrorInfo: %s\n", cur_mode, k->label, bool_s(r), g);
        free_h(h);
        sys_free(sys);
    }
    run_codes("RoOriginateError", pr_orig);
    clear_thread();
}

/* ---- RoTransformErrorW ---- */

struct tcase_w { const char *label; HRESULT oldc, newc; UINT32 n; const WCHAR *msg; int pre; };

static void t_transW(void) {
    static const struct tcase_w cases[] = {
        {"E_FAIL to E_FILENOTFOUND n=0 hello", E_FAIL, E_FILENOTFOUND, 0, hello, 0},
        {"E_FAIL to E_FILENOTFOUND n=3 hello", E_FAIL, E_FILENOTFOUND, 3, hello, 0},
        {"E_FAIL to E_FAIL hello", E_FAIL, E_FAIL, 0, hello, 0},
        {"S_OK to E_FAIL hello", S_OK, E_FAIL, 0, hello, 0},
        {"E_FAIL to S_OK hello", E_FAIL, S_OK, 0, hello, 0},
        {"S_OK to S_FALSE hello", S_OK, S_FALSE, 0, hello, 0},
        {"E_FAIL to E_ACCESSDENIED embedded NUL n=0", E_FAIL, E_ACCESSDENIED, 0, emb, 0},
        {"E_FAIL to E_ACCESSDENIED embedded NUL n=5", E_FAIL, E_ACCESSDENIED, 5, emb, 0},
        {"E_FAIL to E_ACCESSDENIED 600 chars n=0", E_FAIL, E_ACCESSDENIED, 0, big, 0},
        {"E_FAIL to E_ACCESSDENIED 600 chars n=512", E_FAIL, E_ACCESSDENIED, 512, big, 0},
        {"E_FAIL to E_ACCESSDENIED 600 chars n=513", E_FAIL, E_ACCESSDENIED, 513, big, 0},
        {"after originate hello: E_ACCESSDENIED to E_FILENOTFOUND world", E_ACCESSDENIED, E_FILENOTFOUND, 0, L"world", 1},
        {"after originate hello: E_FAIL to E_ACCESSDENIED world", E_FAIL, E_ACCESSDENIED, 0, L"world", 1},
        {"after originate hello: E_FAIL to E_FAIL world", E_FAIL, E_FAIL, 0, L"world", 1},
        {"after originate hello: S_OK to E_FAIL world", S_OK, E_FAIL, 0, L"world", 1},
    };
    size_t i;
    if (!CAN("RoTransformErrorW", p_transW)) return;
    for (i = 0; i < ARR(cases); i++) {
        const struct tcase_w *k = &cases[i];
        WCHAR *sys = sys_text(k->newc);
        int r;
        char g1[512], g2[512];
        clear_thread();
        if (k->pre) orig_w(E_FAIL, 5, hello);
        r = p_transW(k->oldc, k->newc, k->n, k->msg);
        get_once(sys, k->newc, k->msg, k->n, g1);
        get_once(sys, k->newc, k->msg, k->n, g2);
        printf("RoTransformErrorW: [%s] %s -> %s; GetRestrictedErrorInfo: %s; again: %s\n",
                cur_mode, k->label, bool_s(r), g1, g2);
        sys_free(sys);
    }
    run_codes("RoTransformErrorW", pr_transW);
    clear_thread();
}

/* ---- RoTransformError (HSTRING) ---- */

struct tcase_h { const char *label; HRESULT oldc, newc; const WCHAR *msg; UINT32 len; };

static void t_trans(void) {
    static const struct tcase_h cases[] = {
        {"E_FAIL to E_FILENOTFOUND hello", E_FAIL, E_FILENOTFOUND, hello, 5},
        {"E_FAIL to E_FAIL hello", E_FAIL, E_FAIL, hello, 5},
        {"S_OK to E_FAIL hello", S_OK, E_FAIL, hello, 5},
        {"E_FAIL to S_OK hello", E_FAIL, S_OK, hello, 5},
        {"E_FAIL to E_ACCESSDENIED embedded NUL len 6", E_FAIL, E_ACCESSDENIED, emb, 6},
    };
    size_t i;
    if (!CAN("RoTransformError", p_trans)) return;
    for (i = 0; i < ARR(cases); i++) {
        const struct tcase_h *k = &cases[i];
        WCHAR *sys = sys_text(k->newc);
        void *h = mk_h(k->msg, k->len);
        int r;
        char g[512];
        clear_thread();
        r = p_trans(k->oldc, k->newc, h);
        get_once(sys, k->newc, k->msg, k->len, g);
        printf("RoTransformError: [%s] %s -> %s; GetRestrictedErrorInfo: %s\n", cur_mode, k->label, bool_s(r), g);
        free_h(h);
        sys_free(sys);
    }
    run_codes("RoTransformError", pr_trans);
    clear_thread();
}

/* ---- RoGetMatchingRestrictedErrorInfo ---- */

static void m_case(const char *label, HRESULT code, int get_after) {
    RIEI *o = NULL;
    HRESULT ret;
    WCHAR *sys = sys_text(code);
    char d[1024], g[1024];
    DWORD le;

    SetLastError(0xdeadbeef);
    ret = p_match(code, &o);
    le = GetLastError();
    if (o && ret == S_OK) det(o, sys, code, NULL, 0, d);
    else strcpy(d, o ? "object (not S_OK)" : "no object");
    if (o) o->lpVtbl->Release(o);
    if (get_after) get_once(sys, code, NULL, 0, g);
    else strcpy(g, "-");
    printf("RoGetMatchingRestrictedErrorInfo: [%s] %s -> %s; object: %s; LastError=0x%08lX; GetRestrictedErrorInfo: %s\n",
            cur_mode, label, hr_s(ret), d, (unsigned long)le, g);
    sys_free(sys);
}

static void t_match(void) {
    RIEI *o;
    HRESULT r;

    if (!CAN("RoGetMatchingRestrictedErrorInfo", p_match)) return;

    clear_thread();
    orig_w(E_FAIL, 5, hello);
    m_case("originated E_FAIL hello, match E_FAIL", E_FAIL, 1);
    clear_thread();
    orig_w(E_FAIL, 5, hello);
    m_case("originated E_FAIL hello, match E_ACCESSDENIED", E_ACCESSDENIED, 1);
    clear_thread();
    m_case("no object, match E_FAIL", E_FAIL, 1);
    clear_thread();
    orig_w(E_FAIL, 5, hello);
    m_case("originated E_FAIL hello, match E_FAIL (first, taken)", E_FAIL, 0);
    m_case("originated E_FAIL hello, match E_FAIL (second)", E_FAIL, 1);
    clear_thread();
    m_case("no object, match S_OK", S_OK, 1);
    clear_thread();
    m_case("no object, match S_FALSE", S_FALSE, 1);
    clear_thread();
    m_case("no object, match 0x00000001", (HRESULT)1, 1);

    /* the out pointer when nothing matches */
    clear_thread();
    o = (RIEI *)1;
    r = p_match(E_FAIL, &o);
    printf("RoGetMatchingRestrictedErrorInfo: [%s] no object, E_FAIL, out pointer before call untouched -> %s; out %s\n",
            cur_mode, hr_s(r), outst(o));
    rel_rei(o);
    clear_thread();
    orig_w(E_FAIL, 5, hello);
    o = (RIEI *)1;
    r = p_match(E_ACCESSDENIED, &o);
    printf("RoGetMatchingRestrictedErrorInfo: [%s] originated E_FAIL hello, E_ACCESSDENIED, out pointer before call untouched -> %s; out %s\n",
            cur_mode, hr_s(r), outst(o));
    rel_rei(o);
    clear_thread();

    /* a matching object: the out pointer is set */
    clear_thread();
    orig_w(E_FAIL, 5, hello);
    o = (RIEI *)1;
    r = p_match(E_FAIL, &o);
    printf("RoGetMatchingRestrictedErrorInfo: [%s] originated E_FAIL hello, E_FAIL, out pointer before call untouched -> %s; out %s\n",
            cur_mode, hr_s(r), outst(o));
    rel_rei(o);
    clear_thread();

    run_codes("RoGetMatchingRestrictedErrorInfo", pr_match);
    clear_thread();
}

/* ---- GetRestrictedErrorInfo ---- */

static void t_get(void) {
    RIEI *o;
    HRESULT r;
    WCHAR *sys;
    char g[512];

    if (!CAN("GetRestrictedErrorInfo", p_get)) return;

    clear_thread();
    o = (RIEI *)1;
    r = p_get(&o);
    printf("GetRestrictedErrorInfo: [%s] nothing stored -> %s; out %s\n", cur_mode, hr_s(r), outst(o));
    rel_rei(o);

    clear_thread();
    orig_w(E_FAIL, 5, hello);
    sys = sys_text(E_FAIL);
    get_once(sys, E_FAIL, hello, 5, g);
    printf("GetRestrictedErrorInfo: [%s] after originate E_FAIL hello -> %s\n", cur_mode, g);
    get_once(sys, E_FAIL, hello, 5, g);
    printf("GetRestrictedErrorInfo: [%s] second call -> %s\n", cur_mode, g);
    sys_free(sys);
    clear_thread();
}

/* ---- SetRestrictedErrorInfo ---- */

struct cvar { const char *label; int rei, det, ref; HRESULT err; int any; };
static const struct cvar cvars[] = {
    {"QI for both, details set, error E_ACCESSDENIED", 1, 0, 0, E_ACCESSDENIED, 0},
    {"QI for both, details empty, error E_FAIL", 1, 1, 0, E_FAIL, 0},
    {"QI refuses IRestrictedErrorInfo, details set", 0, 0, 0, E_ACCESSDENIED, 0},
    {"GetErrorDetails fails E_FAIL", 1, 2, 0, E_ACCESSDENIED, 0},
    {"reference is a string", 1, 0, 1, E_ACCESSDENIED, 0},
    {"rdesc NULL", 1, 3, 0, E_ACCESSDENIED, 0},
    {"sid is set", 1, 4, 0, E_ACCESSDENIED, 0},
    {"GetReference not implemented", 1, 0, 2, E_ACCESSDENIED, 0},
    {"error S_OK, details set", 1, 0, 0, S_OK, 0},
    {"QI answers every IID, details set", 1, 0, 0, E_ACCESSDENIED, 1},
};
static struct cust custs[ARR(cvars) + 1];

static void set_cfg(const struct cvar *v) {
    cfg_rei = v->rei;
    cfg_det = v->det;
    cfg_ref = v->ref;
    cfg_err = v->err;
    cfg_any = v->any;
}

static void t_set(void) {
    RIEI *o = NULL;
    HRESULT r, g;
    WCHAR *sys;
    char d[512], out[512];
    size_t i;
    int ok = -1;

    if (!CAN("SetRestrictedErrorInfo", p_set)) return;

    /* custom objects: each variant of the object the thread may take */
    for (i = 0; i < ARR(cvars); i++) {
        const struct cvar *v = &cvars[i];
        long before;
        clear_thread();
        set_cfg(v);
        cust_init(&custs[i]);
        before = custs[i].refs;
        memset(calls, 0, sizeof(calls));
        have_other = 0;
        r = p_set((RIEI *)&custs[i]);
        printf("SetRestrictedErrorInfo: [%s] custom: %s -> %s; refs before %ld after %ld; calls QI IUnknown %d, QI IRestrictedErrorInfo %d, QI other %d (first other IID %s), AddRef %d, Release %d, details %d, reference %d\n",
                cur_mode, v->label, hr_s(r), before, (long)custs[i].refs, calls[0], calls[1], calls[2],
                have_other ? guid_s(&first_other) : "none", calls[3], calls[4], calls[5], calls[6]);
        if (r == S_OK && ok < 0) ok = (int)i;
        if (CAN("GetRestrictedErrorInfo", p_get)) {
            o = NULL;
            g = p_get(&o);
            if (g == S_OK && o) {
                det(o, NULL, v->err, NULL, 0, d);
                printf("GetRestrictedErrorInfo: [%s] after set, custom: %s -> S_OK same=%s %s; refs %ld\n",
                        cur_mode, v->label, (void *)o == (void *)&custs[i] ? "yes" : "no", d, (long)custs[i].refs);
                o->lpVtbl->Release(o);
            } else {
                printf("GetRestrictedErrorInfo: [%s] after set, custom: %s -> %s; refs %ld\n",
                        cur_mode, v->label, hr_s(g), (long)custs[i].refs);
            }
        }
    }
    cfg_rei = 1;
    cfg_det = 0;
    cfg_ref = 0;
    cfg_err = E_ACCESSDENIED;
    cfg_any = 0;

    /* an accepted custom object, then a later origination, match and clear */
    if (ok < 0) {
        printf("SetRestrictedErrorInfo: [%s] no custom object accepted, interplay not run\n", cur_mode);
    } else {
        const struct cvar *v = &cvars[ok];
        struct cust *c = &custs[ARR(cvars)];
        clear_thread();
        set_cfg(v);
        cust_init(c);
        r = p_set((RIEI *)c);
        printf("SetRestrictedErrorInfo: [%s] accepted custom, then RoOriginateErrorW E_FAIL hello: set -> %s\n",
                cur_mode, hr_s(r));
        orig_w(E_FAIL, 5, hello);
        sys = sys_text(E_FAIL);
        get_once(sys, E_FAIL, hello, 5, out);
        printf("GetRestrictedErrorInfo: [%s] accepted custom, then RoOriginateErrorW E_FAIL hello -> %s\n", cur_mode, out);
        sys_free(sys);

        cust_init(c);
        r = p_set((RIEI *)c);
        o = NULL;
        g = CAN("RoGetMatchingRestrictedErrorInfo", p_match) ? p_match(v->err, &o) : NOT_CALLED;
        printf("RoGetMatchingRestrictedErrorInfo: [%s] accepted custom (set %s), match %s -> %s; object %s; refs %ld\n",
                cur_mode, hr_s(r), hr_s(v->err), hr_s(g), o ? "set" : "null", (long)c->refs);
        if (o) o->lpVtbl->Release(o);
        clear_thread();

        cust_init(c);
        r = p_set((RIEI *)c);
        orig_w(E_FAIL, 5, hello);
        clear_thread();
        printf("SetRestrictedErrorInfo: [%s] accepted custom (set %s), then RoOriginateErrorW and clear -> refs %ld\n",
                cur_mode, hr_s(r), (long)c->refs);
        cfg_rei = 1;
        cfg_det = 0;
        cfg_ref = 0;
        cfg_err = E_ACCESSDENIED;
        cfg_any = 0;
    }

    /* NULL sets the thread to nothing */
    clear_thread();
    orig_w(E_FAIL, 5, hello);
    r = p_set(NULL);
    g = CAN("GetRestrictedErrorInfo", p_get) ? p_get(&o) : NOT_CALLED;
    printf("SetRestrictedErrorInfo: [%s] NULL after originate E_FAIL hello -> %s; GetRestrictedErrorInfo -> %s\n",
            cur_mode, hr_s(r), hr_s(g));
    if (g == S_OK) rel_rei(o);

    /* a system object taken from the thread and set again */
    clear_thread();
    orig_w(E_FAIL, 5, hello);
    o = NULL;
    g = CAN("GetRestrictedErrorInfo", p_get) ? p_get(&o) : NOT_CALLED;
    if (g == S_OK && o) {
        sys = sys_text(E_FAIL);
        r = p_set(o);
        o->lpVtbl->Release(o);
        printf("SetRestrictedErrorInfo: [%s] system object from GetRestrictedErrorInfo -> %s\n", cur_mode, hr_s(r));
        get_once(sys, E_FAIL, hello, 5, out);
        printf("GetRestrictedErrorInfo: [%s] after setting the system object -> %s\n", cur_mode, out);
        sys_free(sys);
    } else {
        printf("SetRestrictedErrorInfo: [%s] no system object to set (GetRestrictedErrorInfo %s)\n", cur_mode, hr_s(g));
    }
    clear_thread();
}

/* ---- RoOriginateLanguageException ---- */

struct lcase { const char *label; HRESULT hr; const WCHAR *msg; UINT32 len; int use_ex; };

static void t_lang(void) {
    static const struct lcase cases[] = {
        {"E_FAIL hello, exception object", E_FAIL, hello, 5, 1},
        {"E_FAIL hello, NULL exception object", E_FAIL, hello, 5, 0},
        {"E_FAIL embedded NUL len 6, exception object", E_FAIL, emb, 6, 1},
        {"E_FAIL len 600, exception object", E_FAIL, big, 600, 1},
        {"S_OK hello, exception object", S_OK, hello, 5, 1},
        {"S_FALSE hello, exception object", S_FALSE, hello, 5, 1},
        {"E_ACCESSDENIED hello, NULL exception object", E_ACCESSDENIED, hello, 5, 0},
    };
    size_t i;

    if (!CAN("RoOriginateLanguageException", p_lang)) return;
    lex_obj.lpVtbl = &lex_vt;
    for (i = 0; i < ARR(cases); i++) {
        const struct lcase *k = &cases[i];
        WCHAR *sys = sys_text(k->hr);
        void *h = mk_h(k->msg, k->len);
        char g[512];
        int r;
        long refs_call, refs_get, refs_rel;

        clear_thread();
        lex_obj.refs = 1;
        r = p_lang(k->hr, h, k->use_ex ? (void *)&lex_obj : NULL);
        refs_call = (long)lex_obj.refs;
        get_once(sys, k->hr, k->msg, k->len, g);
        refs_get = (long)lex_obj.refs;
        refs_rel = (long)lex_obj.refs;
        printf("RoOriginateLanguageException: [%s] %s -> %s; lex refs after call %ld; GetRestrictedErrorInfo: %s; lex refs after get %ld, after release %ld\n",
                cur_mode, k->label, bool_s(r), refs_call, g, refs_get, refs_rel);
        free_h(h);
        sys_free(sys);
    }
    run_codes("RoOriginateLanguageException", pr_lang);
    clear_thread();
}

/* ---- RoCaptureErrorContext ---- */

static void t_capture(void) {
    static const struct { const char *label; HRESULT hr; int pre; } cases[] = {
        {"E_FAIL, nothing stored", E_FAIL, 0},
        {"S_OK, nothing stored", S_OK, 0},
        {"S_FALSE, nothing stored", S_FALSE, 0},
        {"E_FAIL, after originate E_FAIL hello", E_FAIL, 1},
        {"E_ACCESSDENIED, after originate E_FAIL hello", E_ACCESSDENIED, 1},
        {"S_OK, after originate E_FAIL hello", S_OK, 1},
    };
    size_t i;

    if (!CAN("RoCaptureErrorContext", p_capture)) return;
    for (i = 0; i < ARR(cases); i++) {
        WCHAR *sys = sys_text(cases[i].hr);
        HRESULT r;
        char g[512];
        clear_thread();
        if (cases[i].pre) orig_w(E_FAIL, 5, hello);
        r = p_capture(cases[i].hr);
        get_once(sys, cases[i].hr, NULL, 0, g);
        printf("RoCaptureErrorContext: [%s] %s -> %s; GetRestrictedErrorInfo: %s\n", cur_mode, cases[i].label, hr_s(r), g);
        sys_free(sys);
    }
    run_codes("RoCaptureErrorContext", pr_capture);
    clear_thread();
}

/* ---- RoClearError ---- */

static void t_clear(void) {
    char g[512], e[512];
    WCHAR *sys;

    if (!CAN("RoClearError", p_clear)) return;

    clear_thread();
    orig_w(E_FAIL, 5, hello);
    p_clear();
    sys = sys_text(E_FAIL);
    get_once(sys, E_FAIL, hello, 5, g);
    printf("RoClearError: [%s] after originate E_FAIL hello -> returns; GetRestrictedErrorInfo: %s\n", cur_mode, g);
    sys_free(sys);

    clear_thread();
    p_clear();
    get_once(NULL, E_FAIL, NULL, 0, g);
    printf("RoClearError: [%s] nothing stored -> returns; GetRestrictedErrorInfo: %s\n", cur_mode, g);

    clear_thread();
    orig_w(E_FAIL, 5, hello);
    p_clear();
    sys = sys_text(E_FAIL);
    get_ei_text(sys, e);
    sys_free(sys);
    printf("RoClearError: [%s] after originate E_FAIL hello -> returns; GetErrorInfo: %s\n", cur_mode, e);

    clear_thread();
    sys = sys_text(E_FAIL);
    if (CAN("RoCaptureErrorContext", p_capture)) p_capture(E_FAIL);
    p_clear();
    get_once(sys, E_FAIL, NULL, 0, g);
    printf("RoClearError: [%s] after capture E_FAIL -> returns; GetRestrictedErrorInfo: %s\n", cur_mode, g);
    sys_free(sys);

    clear_thread();
    orig_w(E_FAIL, 5, hello);
    p_clear();
    p_clear();
    get_once(NULL, E_FAIL, NULL, 0, g);
    printf("RoClearError: [%s] twice after originate -> returns; GetRestrictedErrorInfo: %s\n", cur_mode, g);
    clear_thread();
}

/* ---- reporting flags ---- */

static void t_flags(UINT32 def) {
    rle_t rl;
    UINT32 v;
    int i;
    HRESULT h;

    if (CAN("RoGetErrorReportingFlags", p_getflags)) {
        h = p_getflags(NULL);
        printf("RoGetErrorReportingFlags: [%s] NULL pointer -> %s\n", cur_mode, hr_s(h));
    }

    if (!CAN("RoSetErrorReportingFlags", p_setflags) || !CAN("RoGetErrorReportingFlags", p_getflags))
        return;

    rl.have = 0;
    for (v = 0; v < 32; v++) {
        UINT32 back = 0xFFFFFFFFu;
        HRESULT rs, rg;
        char out[256];
        p_setflags(0);
        rs = p_setflags(v);
        rg = p_getflags(&back);
        if (back == v) sprintf(out, "ret=%s get=%s readback=same", hr_s(rs), hr_s(rg));
        else sprintf(out, "ret=%s get=%s readback=0x%08lX", hr_s(rs), hr_s(rg), (unsigned long)back);
        rle_add(&rl, "RoSetErrorReportingFlags", v, out);
    }
    rle_flush(&rl, "RoSetErrorReportingFlags");

    /* single bits above the flag values, and all ones: usual is E_INVALIDARG with the flags unchanged */
    {
        unsigned long usual_n = 0;
        for (i = 5; i < 33; i++) {
            UINT32 back = 0xFFFFFFFFu;
            HRESULT rs;
            v = (i == 32) ? 0xFFFFFFFFu : (1u << i);
            p_setflags(0);
            rs = p_setflags(v);
            p_getflags(&back);
            if (rs == E_INVALIDARG && back == 0) usual_n++;
            else printf("RoSetErrorReportingFlags: [%s] value 0x%08lX -> %s, readback 0x%08lX\n",
                    cur_mode, (unsigned long)v, hr_s(rs), (unsigned long)back);
        }
        printf("RoSetErrorReportingFlags: [%s] single bits 0x00000020-0x80000000 and 0xFFFFFFFF: %lu as usual (E_INVALIDARG, flags unchanged)\n",
                cur_mode, usual_n);
    }

    /* the effect of the flags on the thread's IErrorInfo and restricted object after an origination */
    for (v = 0; v < 16; v++) {
        char e[512], g[512];
        WCHAR *sys = sys_text(E_FAIL);
        if (v & FLAG_FORCE_EXC) {
            /* with the exception flag the origination raises an exception: see t_force */
            sys_free(sys);
            continue;
        }
        p_setflags(v);
        clear_thread();
        orig_w(E_FAIL, 5, hello);
        get_ei_text(sys, e);
        clear_thread();
        orig_w(E_FAIL, 5, hello);
        get_once(sys, E_FAIL, hello, 5, g);
        printf("RoSetErrorReportingFlags: [%s] flags 0x%08lX: originate E_FAIL hello, GetErrorInfo: %s; originate again, GetRestrictedErrorInfo: %s\n",
                cur_mode, (unsigned long)v, e, g);
        sys_free(sys);
    }
    clear_thread();

    {
        UINT32 back = 0xFFFFFFFFu;
        HRESULT rs = p_setflags(def);
        p_getflags(&back);
        printf("RoSetErrorReportingFlags: [%s] restore default 0x%08lX -> %s, readback %s\n",
                cur_mode, (unsigned long)def, hr_s(rs), back == def ? "same" : "other");
    }
}

static volatile LONG in_force;

/* an exception raised while the exception flag is set: reported, then the test ends */
static LONG WINAPI force_veh(EXCEPTION_POINTERS *ep) {
    if (!in_force) return EXCEPTION_CONTINUE_SEARCH;
    printf("RoSetErrorReportingFlags: [no COM] flags 0x00000002: RoOriginateErrorW E_FAIL hello -> exception 0x%08lX\n",
            (unsigned long)ep->ExceptionRecord->ExceptionCode);
    ExitProcess(0);
    return EXCEPTION_CONTINUE_EXECUTION;
}

/* the exception flag: origination raises an exception, which ends the test; otherwise the flag is restored */
static void t_force(UINT32 def) {
    int r;
    if (!CAN("RoOriginateErrorW", p_origW) || !CAN("RoSetErrorReportingFlags", p_setflags)) return;
    AddVectoredExceptionHandler(1, force_veh);
    p_setflags(FLAG_FORCE_EXC);
    in_force = 1;
    r = orig_w(E_FAIL, 5, hello);
    in_force = 0;
    printf("RoSetErrorReportingFlags: [no COM] flags 0x00000002: RoOriginateErrorW E_FAIL hello -> %s\n", bool_s(r));
    p_setflags(def);
}

/* ---- the default flags after the tests: originate with no suppression ---- */

static void t_final(void) {
    WCHAR *sys;
    int r;
    char g[512];

    if (!CAN("RoOriginateErrorW", p_origW)) return;
    clear_thread();
    sys = sys_text(E_FAIL);
    r = orig_w(E_FAIL, 5, hello);
    get_once(sys, E_FAIL, hello, 5, g);
    printf("RoOriginateErrorW: [%s] default flags, E_FAIL hello -> %s; GetRestrictedErrorInfo: %s\n", cur_mode, bool_s(r), g);
    sys_free(sys);
    clear_thread();
}

static FARPROC getfn(HMODULE m, const char *name) {
    return m ? GetProcAddress(m, name) : NULL;
}

static FARPROC grp(HMODULE m, const char *name) {
    FARPROC p = getfn(m, name);
    if (!p) printf("%s: missing\n", name);
    return p;
}

int main(void) {
    HMODULE combase, oleaut;
    UINT32 def = 0, setup;
    int mode;
    size_t k;

    setvbuf(stdout, NULL, _IONBF, 0);
    for (k = 0; k < 600; k++) big[k] = L'x';
    big[600] = 0;

    combase = LoadLibraryA("combase.dll");
    oleaut = LoadLibraryA("oleaut32.dll");

    p_createstr = (fn_createstr)getfn(combase, "WindowsCreateString");
    p_deletestr = (fn_deletestr)getfn(combase, "WindowsDeleteString");
    p_coinit = (fn_coinit)getfn(combase, "CoInitializeEx");
    p_couninit = (fn_couninit)getfn(combase, "CoUninitialize");
    p_sysalloc = (fn_sysalloc)getfn(oleaut, "SysAllocString");
    p_sysfree = (fn_sysfree)getfn(oleaut, "SysFreeString");
    p_strlen = (fn_strlen)getfn(oleaut, "SysStringLen");
    p_geterrinfo = (fn_geterrinfo)getfn(oleaut, "GetErrorInfo");

    p_origW = (fn_origW)grp(combase, "RoOriginateErrorW");
    p_orig = (fn_orig)grp(combase, "RoOriginateError");
    p_transW = (fn_transW)grp(combase, "RoTransformErrorW");
    p_trans = (fn_trans)grp(combase, "RoTransformError");
    p_match = (fn_match)grp(combase, "RoGetMatchingRestrictedErrorInfo");
    p_get = (fn_get)grp(combase, "GetRestrictedErrorInfo");
    p_set = (fn_set)grp(combase, "SetRestrictedErrorInfo");
    p_lang = (fn_lang)grp(combase, "RoOriginateLanguageException");
    p_capture = (fn_capture)grp(combase, "RoCaptureErrorContext");
    p_clear = (fn_clear)grp(combase, "RoClearError");
    p_getflags = (fn_getflags)grp(combase, "RoGetErrorReportingFlags");
    p_setflags = (fn_setflags)grp(combase, "RoSetErrorReportingFlags");

    if (CAN("RoGetErrorReportingFlags", p_getflags)) {
        p_getflags(&def);
        printf("RoGetErrorReportingFlags: default flags 0x%08lX\n", (unsigned long)def);
    }

    /* suppress structured exceptions while testing, keep the other default bits */
    setup = (def & ~(UINT32)FLAG_FORCE_EXC) | FLAG_SUPPRESS_EXC;
    if (CAN("RoSetErrorReportingFlags", p_setflags))
        printf("RoSetErrorReportingFlags: [setup] suppress exceptions -> %s\n", hr_s(p_setflags(setup)));

    for (mode = 0; mode < 2; mode++) {
        int com = 0;

        /* 0x100: only the COM mode runs the groups; 0x200: the COM mode runs too */
        if (mode == 0 && (RUN_MASK & 0x100)) continue;
        if (mode == 1 && !(RUN_MASK & (0x100 | 0x200))) break;
        cur_mode = mode ? "COM" : "no COM";
        if (mode == 1 && p_coinit) {
            HRESULT h = p_coinit(NULL, COINIT_APARTMENTTHREADED);
            com = SUCCEEDED(h);
        }
        if (RUN_MASK & 0x1) { t_origW(); t_orig(); }
        if (RUN_MASK & 0x2) { t_transW(); t_trans(); }
        if (RUN_MASK & 0x20) { t_match(); }
        if (RUN_MASK & 0x4) { t_get(); t_set(); t_lang(); }
        if (RUN_MASK & 0x8) { t_capture(); t_clear(); }
        if (com && p_couninit) p_couninit();
    }

    cur_mode = "no COM";
    if (RUN_MASK & 0x10) {
        t_flags(def);
        if (CAN("RoSetErrorReportingFlags", p_setflags)) p_setflags(def);
        t_final();
        t_force(def);
    }

    return 0;
}
