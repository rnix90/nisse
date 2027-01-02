/* SPDX-License-Identifier: LGPL-2.1-or-later */
/*
 * Second round for the error object functions of combase: empty and NULL messages, transforms to
 * success with an object stored, classic IErrorInfo objects, the IErrorInfo and reference of the
 * restricted object, the flags with capture and refused objects, the codes from 0x80000000, and
 * forced exceptions caught by the program. Every output line starts with the name of the
 * function it is about.
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <wchar.h>
#include <windows.h>

#define FNF HRESULT_FROM_WIN32(ERROR_FILE_NOT_FOUND)
#define FALLBACK_TEXT L"The text associated with this error code could not be found.\r\n"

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

typedef struct CEI CEI;
typedef struct CEI_VT {
    HRESULT (WINAPI *QueryInterface)(CEI *, const GUID *, void **);
    ULONG (WINAPI *AddRef)(CEI *);
    ULONG (WINAPI *Release)(CEI *);
    HRESULT (WINAPI *SetGUID)(CEI *, const GUID *);
    HRESULT (WINAPI *SetSource)(CEI *, const WCHAR *);
    HRESULT (WINAPI *SetDescription)(CEI *, const WCHAR *);
    HRESULT (WINAPI *SetHelpFile)(CEI *, const WCHAR *);
    HRESULT (WINAPI *SetHelpContext)(CEI *, DWORD);
} CEI_VT;
struct CEI { const CEI_VT *lpVtbl; };

typedef BOOL (WINAPI *fn_origW)(HRESULT, UINT32, const WCHAR *);
typedef BOOL (WINAPI *fn_orig)(HRESULT, void *);
typedef BOOL (WINAPI *fn_transW)(HRESULT, HRESULT, UINT32, const WCHAR *);
typedef BOOL (WINAPI *fn_trans)(HRESULT, HRESULT, void *);
typedef HRESULT (WINAPI *fn_get)(RIEI **);
typedef HRESULT (WINAPI *fn_match)(HRESULT, RIEI **);
typedef HRESULT (WINAPI *fn_set)(RIEI *);
typedef HRESULT (WINAPI *fn_capture)(HRESULT);
typedef void (WINAPI *fn_clear)(void);
typedef HRESULT (WINAPI *fn_setflags)(UINT32);
typedef HRESULT (WINAPI *fn_createstr)(const WCHAR *, UINT32, void **);
typedef HRESULT (WINAPI *fn_deletestr)(void *);
typedef HRESULT (WINAPI *fn_geterr)(ULONG, IEI **);
typedef HRESULT (WINAPI *fn_seterr)(ULONG, IEI *);
typedef HRESULT (WINAPI *fn_createerr)(CEI **);
typedef void (WINAPI *fn_sysfree)(BSTR);
typedef UINT (WINAPI *fn_strlen)(BSTR);

static fn_origW p_origW;
static fn_orig p_orig;
static fn_transW p_transW;
static fn_trans p_trans;
static fn_get p_get;
static fn_match p_match;
static fn_set p_set;
static fn_capture p_capture;
static fn_clear p_clear;
static fn_setflags p_setflags;
static fn_createstr p_createstr;
static fn_deletestr p_deletestr;
static fn_geterr p_geterr;
static fn_seterr p_seterr;
static fn_createerr p_createerr;
static fn_sysfree p_sysfree;
static fn_strlen p_strlen;

/* IID_IErrorInfo, as in the IDL of the Wine tree */
static const GUID iid_ierrorinfo = {0x1CF2B120, 0x547D, 0x101B, {0x8E, 0x65, 0x08, 0x00, 0x2B, 0x2B, 0xD1, 0x19}};

static FARPROC need(HMODULE m, const char *name) {
    FARPROC p = GetProcAddress(m, name);
    if (!p) {
        printf("missing %s\n", name);
        exit(1);
    }
    return p;
}

static void free_bstr(BSTR b) {
    if (b) p_sysfree(b);
}

static void clear_thread(void) {
    p_clear();
}

/* a BSTR as text: printable ASCII in quotes with its length, or null */
static void show_bstr(BSTR b, char *buf) {
    char tmp[64];
    size_t i, n;

    if (!b) {
        strcpy(buf, "null");
        return;
    }
    n = p_strlen(b);
    for (i = 0; i < n && i < 40; i++)
        tmp[i] = (b[i] >= 32 && b[i] < 127) ? (char)b[i] : '?';
    tmp[i] = 0;
    sprintf(buf, "\"%s\"(len %lu)", tmp, (unsigned long)n);
}

/* the details of a restricted object; its BSTRs are freed */
static void show_details(RIEI *o, char *out) {
    BSTR d = NULL, rd = NULL, sid = NULL;
    HRESULT err = 0, hr;
    char dt[128], rt[128];

    hr = o->lpVtbl->GetErrorDetails(o, &d, &err, &rd, &sid);
    if (FAILED(hr)) {
        sprintf(out, "details 0x%08lX", (unsigned long)hr);
        return;
    }
    show_bstr(d, dt);
    show_bstr(rd, rt);
    sprintf(out, "desc=%s err=0x%08lX rdesc=%s sid=%s", dt, (unsigned long)err, rt,
            sid ? "set" : "null");
    free_bstr(d);
    free_bstr(rd);
    free_bstr(sid);
}

/* GetRestrictedErrorInfo, then the details of the object it hands over, which is released */
static void get_show(char *out) {
    RIEI *o = NULL;
    HRESULT g = p_get(&o);
    char d[400];

    if (SUCCEEDED(g) && o) {
        show_details(o, d);
        o->lpVtbl->Release(o);
    } else {
        strcpy(d, "no object");
    }
    sprintf(out, "0x%08lX %s", (unsigned long)g, d);
}

static void print_origin(const char *label, BOOL r) {
    char g[400];

    get_show(g);
    printf("%s -> %s; GetRestrictedErrorInfo: %s\n", label, r ? "TRUE" : "FALSE", g);
}

/* GetErrorInfo, then the description of the object it hands over, which is released */
static void errinfo_show(char *out) {
    IEI *e = NULL;
    HRESULT h = p_geterr(0, &e);
    BSTR desc = NULL;
    HRESULT hd;
    char d[400];

    if (SUCCEEDED(h) && e) {
        hd = e->lpVtbl->GetDescription(e, &desc);
        show_bstr(desc, d);
        sprintf(out, "0x%08lX desc=%s (GetDescription 0x%08lX)", (unsigned long)h, d, (unsigned long)hd);
        free_bstr(desc);
        e->lpVtbl->Release(e);
    } else {
        sprintf(out, "0x%08lX no object", (unsigned long)h);
    }
}

static void guid_s(const GUID *g, char *out) {
    sprintf(out, "{%08lX-%04X-%04X-%02X%02X-%02X%02X%02X%02X%02X%02X}", (unsigned long)g->Data1,
            g->Data2, g->Data3, g->Data4[0], g->Data4[1], g->Data4[2], g->Data4[3], g->Data4[4],
            g->Data4[5], g->Data4[6], g->Data4[7]);
}

/* messages that are NULL, empty or start with NUL */
static void case_messages(void) {
    static const WCHAR nul_first[] = {0, 'a', 'b', 'c', 0};
    void *h = NULL;
    BOOL r;

    clear_thread();
    r = p_orig(E_FAIL, NULL);
    print_origin("RoOriginateError: [NULL HSTRING] E_FAIL", r);

    clear_thread();
    p_createstr(L"", 0, &h);
    r = p_orig(E_FAIL, h);
    print_origin("RoOriginateError: [empty HSTRING] E_FAIL", r);
    if (h) p_deletestr(h);

    clear_thread();
    h = NULL;
    p_createstr(nul_first, 4, &h);
    r = p_orig(E_FAIL, h);
    print_origin("RoOriginateError: [HSTRING starting with NUL, length 4] E_FAIL", r);
    if (h) p_deletestr(h);

    clear_thread();
    r = p_origW(E_FAIL, 0, NULL);
    print_origin("RoOriginateErrorW: [n=0, NULL] E_FAIL", r);

    clear_thread();
    r = p_origW(E_FAIL, 5, NULL);
    print_origin("RoOriginateErrorW: [n=5, NULL] E_FAIL", r);

    clear_thread();
    r = p_origW(E_FAIL, 5, L"");
    print_origin("RoOriginateErrorW: [n=5, empty] E_FAIL", r);

    clear_thread();
    r = p_origW(E_FAIL, 5, nul_first);
    print_origin("RoOriginateErrorW: [n=5, starts with NUL] E_FAIL", r);

    clear_thread();
    r = p_transW(E_FAIL, E_ACCESSDENIED, 0, NULL);
    print_origin("RoTransformErrorW: [n=0, NULL] E_FAIL to E_ACCESSDENIED", r);

    clear_thread();
    p_createstr(L"", 0, &h);
    r = p_trans(E_FAIL, E_ACCESSDENIED, h);
    print_origin("RoTransformError: [empty HSTRING] E_FAIL to E_ACCESSDENIED", r);
    if (h) p_deletestr(h);
    clear_thread();
}

/* transforms with an object stored: to success, and with a different old error */
static void case_transform(void) {
    BOOL r;

    clear_thread();
    p_origW(E_FAIL, 5, L"hello");
    r = p_transW(E_FAIL, S_OK, 0, NULL);
    print_origin("RoTransformErrorW: [stored E_FAIL hello] E_FAIL to S_OK", r);

    clear_thread();
    p_origW(E_FAIL, 5, L"hello");
    r = p_transW(E_ACCESSDENIED, S_OK, 0, NULL);
    print_origin("RoTransformErrorW: [stored E_FAIL hello] E_ACCESSDENIED to S_OK", r);

    clear_thread();
    p_origW(E_FAIL, 5, L"hello");
    r = p_transW(E_ACCESSDENIED, FNF, 5, L"world");
    print_origin("RoTransformErrorW: [stored E_FAIL hello] E_ACCESSDENIED to FILE_NOT_FOUND world", r);

    clear_thread();
    p_origW(E_FAIL, 5, L"hello");
    r = p_transW(E_ACCESSDENIED, E_FAIL, 5, L"world");
    print_origin("RoTransformErrorW: [stored E_FAIL hello] E_ACCESSDENIED to E_FAIL world", r);
    clear_thread();
}

/* a classic IErrorInfo with a description, set on the thread with SetErrorInfo */
static void classic_set(const WCHAR *text) {
    CEI *c = NULL;
    IEI *e = NULL;
    HRESULT h = p_createerr(&c);

    if (FAILED(h) || !c) {
        printf("CreateErrorInfo 0x%08lX\n", (unsigned long)h);
        return;
    }
    c->lpVtbl->SetDescription(c, text);
    if (SUCCEEDED(c->lpVtbl->QueryInterface(c, &iid_ierrorinfo, (void **)&e)) && e) {
        p_seterr(0, e);
        e->lpVtbl->Release(e);
    }
    c->lpVtbl->Release(c);
}

/* an IErrorInfo that is not a restricted object, then each function that reads or replaces the thread's */
static void case_classic(void) {
    RIEI *o = NULL;
    HRESULT hr;
    BOOL r;
    char d[400], e[600];

    clear_thread();
    classic_set(L"classic");
    get_show(d);
    errinfo_show(e);
    printf("GetRestrictedErrorInfo: [classic IErrorInfo] -> %s; GetErrorInfo then: %s\n", d, e);

    clear_thread();
    classic_set(L"classic");
    hr = p_match(E_FAIL, &o);
    if (SUCCEEDED(hr) && o) {
        show_details(o, d);
        o->lpVtbl->Release(o);
    } else {
        strcpy(d, "no object");
    }
    errinfo_show(e);
    printf("RoGetMatchingRestrictedErrorInfo: [classic IErrorInfo] E_FAIL -> 0x%08lX %s; GetErrorInfo then: %s\n",
            (unsigned long)hr, d, e);

    clear_thread();
    classic_set(L"classic");
    hr = p_capture(E_FAIL);
    errinfo_show(e);
    printf("RoCaptureErrorContext: [classic IErrorInfo] E_FAIL -> 0x%08lX; GetErrorInfo then: %s\n",
            (unsigned long)hr, e);

    clear_thread();
    classic_set(L"classic");
    r = p_transW(E_FAIL, S_OK, 0, NULL);
    errinfo_show(e);
    printf("RoTransformErrorW: [classic IErrorInfo] E_FAIL to S_OK -> %s; GetErrorInfo then: %s\n",
            r ? "TRUE" : "FALSE", e);
    clear_thread();
}

/* the IErrorInfo of an originated error: its GUID, source, description, help file and context */
static void case_ierrorinfo(void) {
    IEI *e = NULL;
    HRESULT h, rg, rs, rd, rf, rc;
    GUID gu;
    BSTR src = NULL, desc = NULL, hf = NULL;
    DWORD hc = 0xFFFF;
    char a[400], b[400], c[400], gs[64];

    clear_thread();
    p_origW(E_FAIL, 5, L"hello");
    h = p_geterr(0, &e);
    if (FAILED(h) || !e) {
        printf("GetErrorInfo: [after RoOriginateErrorW E_FAIL hello] 0x%08lX no object\n", (unsigned long)h);
        return;
    }
    memset(&gu, 0, sizeof(gu));
    rg = e->lpVtbl->GetGUID(e, &gu);
    rs = e->lpVtbl->GetSource(e, &src);
    rd = e->lpVtbl->GetDescription(e, &desc);
    rf = e->lpVtbl->GetHelpFile(e, &hf);
    rc = e->lpVtbl->GetHelpContext(e, &hc);
    guid_s(&gu, gs);
    show_bstr(src, a);
    show_bstr(desc, b);
    show_bstr(hf, c);
    printf("GetErrorInfo: [after RoOriginateErrorW E_FAIL hello] GetGUID 0x%08lX %s; GetSource 0x%08lX %s; "
            "GetDescription 0x%08lX %s; GetHelpFile 0x%08lX %s; GetHelpContext 0x%08lX value %lu\n",
            (unsigned long)rg, gs, (unsigned long)rs, a, (unsigned long)rd, b, (unsigned long)rf, c,
            (unsigned long)rc, (unsigned long)hc);
    free_bstr(src);
    free_bstr(desc);
    free_bstr(hf);
    e->lpVtbl->Release(e);
    clear_thread();
}

/* the reference of the restricted object of an originated error */
static void case_reference(void) {
    RIEI *o = NULL;
    BSTR ref = NULL;
    HRESULT g, r;
    char b[200];

    clear_thread();
    p_origW(E_FAIL, 5, L"hello");
    g = p_get(&o);
    if (SUCCEEDED(g) && o) {
        r = o->lpVtbl->GetReference(o, &ref);
        show_bstr(ref, b);
        printf("GetRestrictedErrorInfo: [E_FAIL hello] GetReference 0x%08lX %s\n", (unsigned long)r, b);
        free_bstr(ref);
        o->lpVtbl->Release(o);
    } else {
        printf("GetRestrictedErrorInfo: [E_FAIL hello] 0x%08lX no object\n", (unsigned long)g);
    }
    clear_thread();
}

/* an object that refuses every interface, for SetRestrictedErrorInfo */
static HRESULT WINAPI refuse_qi(RIEI *self, const GUID *iid, void **obj) {
    (void)self;
    (void)iid;
    *obj = NULL;
    return E_NOINTERFACE;
}

static ULONG WINAPI refuse_addref(RIEI *self) {
    (void)self;
    return 1;
}

static ULONG WINAPI refuse_release(RIEI *self) {
    (void)self;
    return 1;
}

static HRESULT WINAPI refuse_details(RIEI *self, BSTR *d, HRESULT *e, BSTR *r, BSTR *s) {
    (void)self;
    (void)d;
    (void)e;
    (void)r;
    (void)s;
    return E_NOTIMPL;
}

static HRESULT WINAPI refuse_reference(RIEI *self, BSTR *b) {
    (void)self;
    (void)b;
    return E_NOTIMPL;
}

static const RIEI_VT refuse_vt = {refuse_qi, refuse_addref, refuse_release, refuse_details, refuse_reference};
static RIEI refuse_obj = {&refuse_vt};

/* capture and a refused SetRestrictedErrorInfo, with the flags that keep the object off the thread */
static void case_flags(void) {
    static const UINT32 flags[2] = {0, 8};
    HRESULT h;
    char d[400];
    int i;

    for (i = 0; i < 2; i++) {
        clear_thread();
        p_setflags(flags[i]);
        h = p_capture(E_FAIL);
        get_show(d);
        printf("RoCaptureErrorContext: [flags 0x%X] E_FAIL -> 0x%08lX; GetRestrictedErrorInfo: %s\n",
                (unsigned int)flags[i], (unsigned long)h, d);

        clear_thread();
        p_setflags(flags[i]);
        h = p_set(&refuse_obj);
        get_show(d);
        printf("SetRestrictedErrorInfo: [flags 0x%X] refusing object -> 0x%08lX; GetRestrictedErrorInfo: %s\n",
                (unsigned int)flags[i], (unsigned long)h, d);
    }
    p_setflags(4);
    clear_thread();
}

/* the codes 0x80000000 to 0x800000FF: F where Windows gives the fallback text, S where it gives a system text */
static void case_codes(void) {
    char line[257];
    unsigned long c;
    int n = 0;

    clear_thread();
    for (c = 0x80000000UL; c <= 0x800000FFUL; c++) {
        RIEI *o = NULL;
        HRESULT g;
        char mark = 'X';

        p_origW((HRESULT)c, 0, NULL);
        g = p_get(&o);
        if (SUCCEEDED(g) && o) {
            BSTR d = NULL, rd = NULL, sid = NULL;
            HRESULT err = 0;

            if (SUCCEEDED(o->lpVtbl->GetErrorDetails(o, &d, &err, &rd, &sid)) && d)
                mark = wcscmp(d, FALLBACK_TEXT) == 0 ? 'F' : 'S';
            free_bstr(d);
            free_bstr(rd);
            free_bstr(sid);
            o->lpVtbl->Release(o);
        }
        line[n++] = mark;
        clear_thread();
    }
    line[n] = 0;
    printf("RoOriginateErrorW: [codes 0x80000000-0x800000FF] fallback F, system S, none X: %s\n", line);
}

static const char *force_names[3] = {"RoOriginateErrorW", "RoTransformErrorW", "RoCaptureErrorContext"};
static volatile LONG in_force;
static int force_index;

/* an exception while a forced call runs: reads the thread's object in the handler, then ends the process */
static LONG WINAPI force_veh(EXCEPTION_POINTERS *ep) {
    char d[400];

    if (!in_force) return EXCEPTION_CONTINUE_SEARCH;
    in_force = 0;
    get_show(d);
    printf("%s: E_FAIL -> exception 0x%08lX; GetRestrictedErrorInfo in the handler: %s\n",
            force_names[force_index], (unsigned long)ep->ExceptionRecord->ExceptionCode, d);
    fflush(stdout);
    ExitProcess(0);
    return EXCEPTION_CONTINUE_EXECUTION;
}

/* the child run: one forced call, the exception flags set; a child takes the call for the process */
static void force_child(int which, UINT32 flags) {
    HRESULT r = 0;

    force_index = which;
    AddVectoredExceptionHandler(1, force_veh);
    clear_thread();
    p_setflags(flags);
    in_force = 1;
    if (which == 0)
        r = p_origW(E_FAIL, 5, L"hello");
    else if (which == 1)
        r = p_transW(E_FAIL, FNF, 5, L"hello");
    else
        r = p_capture(E_FAIL);
    in_force = 0;
    printf("%s: [flags 0x%X] E_FAIL -> no exception, returned 0x%08lX\n", force_names[which],
            (unsigned int)flags, (unsigned long)r);
    fflush(stdout);
    ExitProcess(0);
}

/* runs the forced call in a child process of this program, so that the program itself goes on */
static void force_call(const char *self, int which, UINT32 flags) {
    char cmd[512];

    sprintf(cmd, "\"%s\" force %d %lu", self, which, (unsigned long)flags);
    printf("%s: [flags 0x%X] in a child process\n", force_names[which], (unsigned int)flags);
    fflush(stdout);
    system(cmd);
}

int main(int argc, char **argv) {
    HMODULE combase = LoadLibraryA("combase.dll");
    HMODULE oleaut = LoadLibraryA("oleaut32.dll");

    if (!combase || !oleaut) {
        printf("library missing\n");
        return 1;
    }
    p_origW = (fn_origW)need(combase, "RoOriginateErrorW");
    p_orig = (fn_orig)need(combase, "RoOriginateError");
    p_transW = (fn_transW)need(combase, "RoTransformErrorW");
    p_trans = (fn_trans)need(combase, "RoTransformError");
    p_get = (fn_get)need(combase, "GetRestrictedErrorInfo");
    p_match = (fn_match)need(combase, "RoGetMatchingRestrictedErrorInfo");
    p_set = (fn_set)need(combase, "SetRestrictedErrorInfo");
    p_capture = (fn_capture)need(combase, "RoCaptureErrorContext");
    p_clear = (fn_clear)need(combase, "RoClearError");
    p_setflags = (fn_setflags)need(combase, "RoSetErrorReportingFlags");
    p_createstr = (fn_createstr)need(combase, "WindowsCreateString");
    p_deletestr = (fn_deletestr)need(combase, "WindowsDeleteString");
    p_geterr = (fn_geterr)need(oleaut, "GetErrorInfo");
    p_seterr = (fn_seterr)need(oleaut, "SetErrorInfo");
    p_createerr = (fn_createerr)need(oleaut, "CreateErrorInfo");
    p_sysfree = (fn_sysfree)need(oleaut, "SysFreeString");
    p_strlen = (fn_strlen)need(oleaut, "SysStringLen");

    if (argc == 4 && strcmp(argv[1], "force") == 0) {
        force_child(atoi(argv[2]), (UINT32)strtoul(argv[3], NULL, 10));
        return 0;
    }

    p_setflags(4);
    clear_thread();
    case_messages();
    case_transform();
    case_classic();
    case_ierrorinfo();
    case_reference();
    case_flags();
    case_codes();
    fflush(stdout);

    /* the exception flags last: each forced call runs in a child process, caught by the child */
    force_call(argv[0], 0, 0x3);
    force_call(argv[0], 0, 0x6);
    force_call(argv[0], 0, 0xA);
    force_call(argv[0], 1, 0x6);
    force_call(argv[0], 2, 0x6);
    fflush(stdout);

    p_setflags(4);
    clear_thread();
    return 0;
}
