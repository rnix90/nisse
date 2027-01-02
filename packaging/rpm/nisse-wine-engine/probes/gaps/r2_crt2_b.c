/* SPDX-License-Identifier: LGPL-2.1-or-later */
/*
 * Test of the CRT group: _strerror_s, _mbsncat_s (and _l and _o__ names),
 * __strncnt, __wcsncnt, _invoke_watson, msvcp140 locale ids,
 * _ReportUnobservedException and the _libm_sse2_*_precise functions.
 * Each case runs in its own child process, so a crash ends only that case
 * and is printed as its exit code.
 * Every output line starts with the name of the function it is about.
 */
#include <windows.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>

#define ENOENT_V 2
#define TRUNCATE_V ((size_t)-1)

typedef void (__cdecl *handler_fn)(const wchar_t *, const wchar_t *, const wchar_t *,
                                   unsigned int, uintptr_t);
typedef handler_fn (__cdecl *set_handler_fn)(handler_fn);
typedef int *(__cdecl *errno_fn)(void);
typedef int (__cdecl *strerror_fn)(char *, size_t, const char *);
typedef int (__cdecl *mbsncat_fn)(unsigned char *, size_t, const unsigned char *, size_t);
typedef int (__cdecl *mbsncat_l_fn)(unsigned char *, size_t, const unsigned char *, size_t, void *);
typedef size_t (__cdecl *strncnt_fn)(const char *, size_t);
typedef size_t (__cdecl *wcsncnt_fn)(const wchar_t *, size_t);
typedef void (__cdecl *watson_fn)(const wchar_t *, const wchar_t *, const wchar_t *,
                                  unsigned int, uintptr_t);
typedef void (__cdecl *void_fn)(void);

static volatile LONG handler_calls;
static char sbuf[128];
static char longmsg[128];
static unsigned char cbuf[32];

/* Invalid parameter handler: counts calls and returns, so the CRT continues. */
static void __cdecl test_handler(const wchar_t *expr, const wchar_t *func,
                                 const wchar_t *file, unsigned int line, uintptr_t reserved)
{
    (void)expr; (void)func; (void)file; (void)line; (void)reserved;
    InterlockedIncrement(&handler_calls);
}

static void *get_proc(HMODULE h, const char *name)
{
    return h ? (void *)GetProcAddress(h, name) : NULL;
}

static const char *handler_text(void)
{
    return handler_calls ? "called" : "not called";
}

/* Prints at most max bytes, stopping at the first NUL. */
static void show_bytes(const unsigned char *p, size_t max)
{
    size_t i;
    for (i = 0; i < max && p[i]; i++)
        putchar(p[i]);
}

/* _strerror_s (buffer, size, message): message, ": " and the system text for errno. */
static void strerror_case(const char *p, const char *label, strerror_fn f, errno_fn ef,
                          char *buf, size_t size, const char *msg, int err)
{
    int ret;
    *ef() = err;
    handler_calls = 0;
    if (buf)
        strcpy(buf, "keep");
    ret = f(buf, size, msg);
    printf("%s: %s: ret=%d errno=%d handler=%s", p, label, ret, *ef(), handler_text());
    if (buf) {
        printf(" buf='");
        show_bytes((const unsigned char *)buf, sizeof sbuf);
        printf("'");
    }
    printf("\n");
}

/*
 * Every errno from -1 to 65535 with a NULL message. The usual answer is the one
 * for an unknown code (9999); only the values whose answer differs are printed.
 */
static void strerror_sweep(const char *p, strerror_fn f, errno_fn ef)
{
    char usual[128];
    long e;
    *ef() = 9999;
    f(usual, sizeof usual, NULL);
    for (e = -1; e <= 65535; e++) {
        int ret;
        *ef() = (int)e;
        sbuf[0] = 0;
        ret = f(sbuf, sizeof sbuf, NULL);
        if (ret != 0 || strcmp(sbuf, usual) != 0) {
            printf("%s: errno %ld: ret=%d message='", p, e, ret);
            show_bytes((const unsigned char *)sbuf, sizeof sbuf);
            printf("'\n");
        }
    }
    printf("%s: usual answer for an unknown errno: '%s'\n", p, usual);
}

typedef struct {
    const char *label;
    size_t size;
    const char *msg;
    size_t fill;     /* if not 0: message of this many 'a' characters */
    int err;
    int null_buf;
} strerror_case_t;

static const strerror_case_t str_cases[] = {
    { "msg abc, size 128", 128, "abc", 0, ENOENT_V, 0 },
    { "msg NULL, errno ENOENT, size 128", 128, NULL, 0, ENOENT_V, 0 },
    { "msg NULL, errno 0, size 128", 128, NULL, 0, 0, 0 },
    { "msg NULL, errno ENOENT, size 10", 10, NULL, 0, ENOENT_V, 0 },
    { "msg abc, size 0", 0, "abc", 0, ENOENT_V, 0 },
    { "msg empty, size 128", 128, "", 0, ENOENT_V, 0 },
    { "msg 94 chars, size 128", 128, NULL, 94, ENOENT_V, 0 },
    { "msg NULL, errno 9999, size 128", 128, NULL, 0, 9999, 0 },
    { "buffer NULL, size 128", 128, "abc", 0, ENOENT_V, 1 },
};
#define NSTR ((int)(sizeof str_cases / sizeof str_cases[0]))
#define STR_SWEEP NSTR

/* _mbsncat_s family: dst is set from init (init_n bytes), then appended to. */
typedef struct {
    const char *label;
    const char *init;
    size_t init_n;
    size_t size;
    const char *src;
    size_t count;
    int dst_null;
    int src_null;
} cat_case_t;

static const cat_case_t cat_cases[] = {
    { "append 4 of there, size 10", "hi ", 4, 10, "there", 4, 0, 0 },
    { "append 5 of there, size 10", "hi ", 4, 10, "there", 5, 0, 0 },
    { "append 6 of there, size 10", "hi ", 4, 10, "there", 6, 0, 0 },
    { "count 0, size 10", "hi ", 4, 10, "there", 0, 0, 0 },
    { "truncate there, size 10", "hello ", 7, 10, "there", TRUNCATE_V, 0, 0 },
    { "truncate !, size 10", "hello ", 7, 10, "!", TRUNCATE_V, 0, 0 },
    { "34567 count 3 into size 5", "12", 3, 5, "34567", 3, 0, 0 },
    { "dst NULL, size 10", "", 1, 10, "a", 1, 1, 0 },
    { "size 0", "abc", 4, 0, "x", 1, 0, 0 },
    { "src NULL, size 10", "abc", 4, 10, NULL, 1, 0, 1 },
    { "dst not terminated in size 4", "abcd", 4, 4, "x", 1, 0, 0 },
    { "truncate xyz into full size 5", "abcd", 5, 5, "xyz", TRUNCATE_V, 0, 0 },
    { "empty src, count 3", "ab", 3, 10, "", 3, 0, 0 },
    { "append a, size 1", "", 1, 1, "a", 1, 0, 0 },
    { "append a, size 2", "", 1, 2, "a", 1, 0, 0 },
    { "truncate empty src, size 1", "", 1, 1, "", TRUNCATE_V, 0, 0 },
};
#define NCAT ((int)(sizeof cat_cases / sizeof cat_cases[0]))

static void cat_case(const char *p, const char *label, int with_l, void *fp,
                     unsigned char *dst, size_t size, const unsigned char *src, size_t count)
{
    int ret;
    handler_calls = 0;
    if (with_l)
        ret = ((mbsncat_l_fn)fp)(dst, size, src, count, NULL);
    else
        ret = ((mbsncat_fn)fp)(dst, size, src, count);
    printf("%s: %s: ret=%d handler=%s dst=", p, label, ret, handler_text());
    if (dst) {
        putchar('\'');
        show_bytes(dst, sizeof cbuf);
        putchar('\'');
    } else {
        printf("(null)");
    }
    printf("\n");
}

/* Runs one strerror case (or the sweep) in this process. */
static void section_strerror(const char *dll, const char *name, int idx)
{
    char p[200];
    HMODULE h = LoadLibraryA(dll);
    strerror_fn f = (strerror_fn)get_proc(h, name);
    errno_fn ef = (errno_fn)get_proc(h, "_errno");
    set_handler_fn sh = (set_handler_fn)get_proc(h, "_set_invalid_parameter_handler");
    handler_fn old = NULL;

    sprintf(p, "%s: %s", name, dll);
    if (!f || !ef) {
        printf("%s: missing\n", p);
        return;
    }
    if (sh)
        old = sh(test_handler);
    if (idx == STR_SWEEP) {
        strerror_sweep(p, f, ef);
    } else {
        const strerror_case_t *c = &str_cases[idx];
        const char *msg = c->msg;
        if (c->fill) {
            memset(longmsg, 'a', c->fill);
            longmsg[c->fill] = 0;
            msg = longmsg;
        }
        strerror_case(p, c->label, f, ef, c->null_buf ? NULL : sbuf, c->size, msg, c->err);
    }
    if (sh)
        sh(old);
}

/* Runs one _mbsncat_s case in this process. */
static void section_mbsncat(const char *dll, const char *name, int idx)
{
    char p[200];
    HMODULE h = LoadLibraryA(dll);
    void *fp = get_proc(h, name);
    set_handler_fn sh = (set_handler_fn)get_proc(h, "_set_invalid_parameter_handler");
    const cat_case_t *c = &cat_cases[idx];
    handler_fn old = NULL;

    sprintf(p, "%s: %s", name, dll);
    if (!fp) {
        printf("%s: missing\n", p);
        return;
    }
    if (sh)
        old = sh(test_handler);
    memset(cbuf, 0, sizeof cbuf);
    memcpy(cbuf, c->init, c->init_n);
    cat_case(p, c->label, strstr(name, "_s_l") != NULL, fp,
             c->dst_null ? NULL : cbuf, c->size,
             c->src_null ? NULL : (const unsigned char *)c->src, c->count);
    if (sh)
        sh(old);
}

static void run_strncnt(const char *name, const char *dll)
{
    static const struct { const char *label; const char *s; size_t n; } c[] = {
        { "empty, count 0", "", 0 },
        { "empty, count 5", "", 5 },
        { "abc, count 0", "abc", 0 },
        { "abc, count 2", "abc", 2 },
        { "abc, count 3", "abc", 3 },
        { "abc, count 10", "abc", 10 },
        { "abc, count max", "abc", TRUNCATE_V },
        { "abcdef, count 4", "abcdef", 4 },
        { "utf-8 e-acute, count 1", "\xc3\xa9", 1 },
        { "utf-8 e-acute, count 2", "\xc3\xa9", 2 },
        { "shift-jis lead byte pair, count 1", "\x81\x40", 1 },
        { "shift-jis lead byte pair, count 2", "\x81\x40", 2 },
        { "shift-jis lead byte pair, count 3", "\x81\x40", 3 },
    };
    char p[200];
    strncnt_fn f = (strncnt_fn)get_proc(LoadLibraryA(dll), name);
    size_t i;

    sprintf(p, "%s: %s", name, dll);
    if (!f) {
        printf("%s: missing\n", p);
        return;
    }
    for (i = 0; i < sizeof c / sizeof c[0]; i++)
        printf("%s: %s -> %lu\n", p, c[i].label, (unsigned long)f(c[i].s, c[i].n));
}

static void run_wcsncnt(const char *name, const char *dll)
{
    static const struct { const char *label; const wchar_t *s; size_t n; } c[] = {
        { "empty, count 0", L"", 0 },
        { "abc, count 0", L"abc", 0 },
        { "abc, count 2", L"abc", 2 },
        { "abc, count 10", L"abc", 10 },
        { "abc, count max", L"abc", TRUNCATE_V },
        { "e-acute, count 1", L"\x00e9", 1 },
        { "surrogate pair, count 1", L"\xd83d\xde00", 1 },
        { "surrogate pair, count 2", L"\xd83d\xde00", 2 },
    };
    char p[200];
    wcsncnt_fn f = (wcsncnt_fn)get_proc(LoadLibraryA(dll), name);
    size_t i;

    sprintf(p, "%s: %s", name, dll);
    if (!f) {
        printf("%s: missing\n", p);
        return;
    }
    for (i = 0; i < sizeof c / sizeof c[0]; i++)
        printf("%s: %s -> %lu\n", p, c[i].label, (unsigned long)f(c[i].s, c[i].n));
}

/* Calls _invoke_watson in this process: kase 1 normal, 2 all NULL, 3 reserved set. */
static void section_watson(const char *dll, int kase)
{
    watson_fn fp;

    SetErrorMode(SEM_FAILCRITICALERRORS | SEM_NOGPFAULTERRORBOX | SEM_NOOPENFILEERRORBOX);
    fp = (watson_fn)get_proc(LoadLibraryA(dll), "_invoke_watson");
    if (!fp)
        return;
    switch (kase) {
    case 1:
        fp(L"expr", L"func", L"file", 42, 0);
        break;
    case 2:
        fp(NULL, NULL, NULL, 0, 0);
        break;
    case 3:
        fp(L"expr", L"func", L"file", 42, 0x1234);
        break;
    }
}

/* Bit pattern to double, so special values are exact. */
static double from_bits(uint64_t u)
{
    union { uint64_t u; double d; } v;
    v.u = u;
    return v.d;
}

/* Prints a double exactly: nan with sign, inf, zero with sign, else 17 digits. */
static void put_d(char *out, double x)
{
    union { double d; uint64_t u; } v;
    int neg;

    v.d = x;
    neg = (int)(v.u >> 63);
    if ((v.u & 0x7FF0000000000000ULL) == 0x7FF0000000000000ULL && (v.u & 0x000FFFFFFFFFFFFFULL))
        sprintf(out, "%snan", neg ? "-" : "");
    else if ((v.u & 0x7FFFFFFFFFFFFFFFULL) == 0x7FF0000000000000ULL)
        sprintf(out, "%sinf", neg ? "-" : "");
    else if ((v.u & 0x7FFFFFFFFFFFFFFFULL) == 0)
        sprintf(out, "%s0", neg ? "-" : "");
    else
        sprintf(out, "%.17g", x);
}

/*
 * The _libm_sse2 functions take their arguments in xmm0 and xmm1 and return
 * in xmm0, so they are called through inline assembly. The stack is aligned
 * to 16 bytes before the call, and the x64 shadow space is reserved.
 */
#if defined(__x86_64__) || defined(_M_X64)
static double libm_call(void *fn, double a, double b)
{
    double r;
    __asm__ __volatile__(
        "movsd %[a], %%xmm0\n\t"
        "movsd %[b], %%xmm1\n\t"
        "movq %%rsp, %%rsi\n\t"
        "andq $-16, %%rsp\n\t"
        "subq $32, %%rsp\n\t"
        "call *%[fn]\n\t"
        "movq %%rsi, %%rsp\n\t"
        "movsd %%xmm0, %[r]\n\t"
        : [r] "=m" (r)
        : [a] "m" (a), [b] "m" (b), [fn] "r" (fn)
        : "rax", "rcx", "rdx", "rsi", "r8", "r9", "r10", "r11",
          "xmm0", "xmm1", "xmm2", "xmm3", "xmm4", "xmm5", "memory", "cc");
    return r;
}
#else
__attribute__((target("sse2"), noinline))
static double libm_call(void *fn, double a, double b)
{
    double r;
    __asm__ __volatile__(
        "movsd %[a], %%xmm0\n\t"
        "movsd %[b], %%xmm1\n\t"
        "movl %%esp, %%esi\n\t"
        "andl $-16, %%esp\n\t"
        "call *%[fn]\n\t"
        "movl %%esi, %%esp\n\t"
        "movsd %%xmm0, %[r]\n\t"
        : [r] "=m" (r)
        : [a] "m" (a), [b] "m" (b), [fn] "r" (fn)
        : "eax", "ecx", "edx", "esi", "xmm0", "xmm1", "xmm2", "xmm3",
          "xmm4", "xmm5", "xmm6", "xmm7", "memory", "cc");
    return r;
}
#endif

static void libm_run1(const char *name, void *fp, const double *xs, size_t n)
{
    size_t i;
    for (i = 0; i < n; i++) {
        char a[64], r[64];
        put_d(a, xs[i]);
        put_d(r, libm_call(fp, xs[i], 0.0));
        printf("%s: msvcrt: in=%s -> %s\n", name, a, r);
    }
}

static void libm_run2(const char *name, void *fp, const double *xs, const double *ys, size_t n)
{
    size_t i;
    for (i = 0; i < n; i++) {
        char a[64], b[64], r[64];
        put_d(a, xs[i]);
        put_d(b, ys[i]);
        put_d(r, libm_call(fp, xs[i], ys[i]));
        printf("%s: msvcrt: x=%s y=%s -> %s\n", name, a, b, r);
    }
}

/* One _libm_sse2_*_precise function, with its inputs (nan, inf, signed zero, denormals included). */
static void section_libm(const char *name)
{
    HMODULE h = LoadLibraryA("msvcrt.dll");
    void *fp = get_proc(h, name);
    double pinf = from_bits(0x7FF0000000000000ULL);
    double ninf = from_bits(0xFFF0000000000000ULL);
    double qnan = from_bits(0x7FF8000000000000ULL);
    double nzero = from_bits(0x8000000000000000ULL);
    double mind = from_bits(0x0000000000000001ULL);
    double e = 2.718281828459045;
    double sx[14], cx[8], tx[8], ex[13], lx[9], qx[7];
    double px[15], py[15];

    if (!fp) {
        printf("%s: msvcrt: missing\n", name);
        return;
    }
    if (strcmp(name, "_libm_sse2_sin_precise") == 0) {
        sx[0] = 0.0; sx[1] = nzero; sx[2] = 1.0; sx[3] = 1.5707963267948966;
        sx[4] = 3.14159265358979323846; sx[5] = 6.283185307179586; sx[6] = 1e22;
        sx[7] = 1e300; sx[8] = 0.5; sx[9] = 1e-300; sx[10] = mind; sx[11] = pinf;
        sx[12] = ninf; sx[13] = qnan;
        libm_run1(name, fp, sx, 14);
    } else if (strcmp(name, "_libm_sse2_cos_precise") == 0) {
        cx[0] = 0.0; cx[1] = 1.0; cx[2] = 3.14159265358979323846; cx[3] = 1e22;
        cx[4] = 1e300; cx[5] = 1e-300; cx[6] = pinf; cx[7] = qnan;
        libm_run1(name, fp, cx, 8);
    } else if (strcmp(name, "_libm_sse2_tan_precise") == 0) {
        tx[0] = 0.0; tx[1] = nzero; tx[2] = 1.0; tx[3] = 0.78539816339744828;
        tx[4] = 1.5707963267948966; tx[5] = pinf; tx[6] = qnan; tx[7] = 1e300;
        libm_run1(name, fp, tx, 8);
    } else if (strcmp(name, "_libm_sse2_exp_precise") == 0) {
        ex[0] = 0.0; ex[1] = nzero; ex[2] = 1.0; ex[3] = -1.0; ex[4] = 709.782712893384;
        ex[5] = 709.79; ex[6] = -745.1332191019411; ex[7] = -745.2; ex[8] = -746.0;
        ex[9] = pinf; ex[10] = ninf; ex[11] = qnan; ex[12] = 1e-300;
        libm_run1(name, fp, ex, 13);
    } else if (strcmp(name, "_libm_sse2_log_precise") == 0) {
        lx[0] = 1.0; lx[1] = 0.0; lx[2] = nzero; lx[3] = -1.0; lx[4] = e; lx[5] = pinf;
        lx[6] = ninf; lx[7] = qnan; lx[8] = mind;
        libm_run1(name, fp, lx, 9);
    } else if (strcmp(name, "_libm_sse2_sqrt_precise") == 0) {
        qx[0] = 4.0; qx[1] = nzero; qx[2] = -1.0; qx[3] = pinf; qx[4] = ninf;
        qx[5] = qnan; qx[6] = mind;
        libm_run1(name, fp, qx, 7);
    } else if (strcmp(name, "_libm_sse2_pow_precise") == 0) {
        px[0] = 2.0;   py[0] = 10.0;
        px[1] = 2.0;   py[1] = 0.5;
        px[2] = 0.0;   py[2] = 0.0;
        px[3] = nzero; py[3] = 0.0;
        px[4] = -2.0;  py[4] = 3.0;
        px[5] = -2.0;  py[5] = 0.5;
        px[6] = 0.0;   py[6] = -1.0;
        px[7] = nzero; py[7] = -1.0;
        px[8] = 0.0;   py[8] = -3.0;
        px[9] = pinf;  py[9] = 0.0;
        px[10] = qnan; py[10] = 0.0;
        px[11] = 1.0;  py[11] = qnan;
        px[12] = -1.0; py[12] = pinf;
        px[13] = 10.0; py[13] = 308.0;
        px[14] = 10.0; py[14] = 309.0;
        libm_run2(name, fp, px, py, 15);
    }
}

/* Child mode: run <section> <dll> <name> <index>. */
static int child_run(int argc, char **argv)
{
    const char *section = argv[2];
    const char *dll = argv[3];
    const char *name = argv[4];
    int idx = argc >= 6 ? atoi(argv[5]) : 0;

    setvbuf(stdout, NULL, _IONBF, 0);
    if (strcmp(section, "strerror") == 0)
        section_strerror(dll, name, idx);
    else if (strcmp(section, "mbsncat") == 0)
        section_mbsncat(dll, name, idx);
    else if (strcmp(section, "strncnt") == 0)
        run_strncnt(name, dll);
    else if (strcmp(section, "wcsncnt") == 0)
        run_wcsncnt(name, dll);
    else if (strcmp(section, "watson") == 0)
        section_watson(dll, idx);
    else if (strcmp(section, "libm") == 0)
        section_libm(name);
    else
        return 2;
    return 0;
}

/* Starts this program as a child with the given arguments; returns its exit code. */
static DWORD run_child(const char *section, const char *dll, const char *name, int idx)
{
    char exe[MAX_PATH];
    char cmd[MAX_PATH * 2 + 256];
    STARTUPINFOA si;
    PROCESS_INFORMATION pi;
    DWORD code = 0xFFFFFFFE;

    GetModuleFileNameA(NULL, exe, sizeof exe);
    sprintf(cmd, "\"%s\" run %s %s %s %d", exe, section, dll, name, idx);
    memset(&si, 0, sizeof si);
    memset(&pi, 0, sizeof pi);
    si.cb = sizeof si;
    /* The child writes to the same standard handles as this process. */
    si.dwFlags = STARTF_USESTDHANDLES;
    si.hStdInput = GetStdHandle(STD_INPUT_HANDLE);
    si.hStdOutput = GetStdHandle(STD_OUTPUT_HANDLE);
    si.hStdError = GetStdHandle(STD_ERROR_HANDLE);
    if (!CreateProcessA(NULL, cmd, NULL, NULL, TRUE, 0, NULL, NULL, &si, &pi))
        return 0xFFFFFFFE;
    if (WaitForSingleObject(pi.hProcess, 20000) != WAIT_OBJECT_0) {
        TerminateProcess(pi.hProcess, 1);
        WaitForSingleObject(pi.hProcess, 5000);
        code = 0xFFFFFFFD;
    } else {
        GetExitCodeProcess(pi.hProcess, &code);
    }
    CloseHandle(pi.hThread);
    CloseHandle(pi.hProcess);
    return code;
}

/* Prints a line for each case whose child did not exit with 0 (a crash or a timeout). */
static void parent_cases(const char *section, const char *dll, const char *name, int count)
{
    char p[200];
    int idx;

    sprintf(p, "%s: %s", name, dll);
    if (!get_proc(LoadLibraryA(dll), name)) {
        printf("%s: missing\n", p);
        return;
    }
    for (idx = 0; idx < count; idx++) {
        DWORD code = run_child(section, dll, name, idx);
        if (code != 0) {
            const char *label = idx == STR_SWEEP ? "errno sweep"
                              : strcmp(section, "strerror") == 0 ? str_cases[idx].label
                              : cat_cases[idx].label;
            printf("%s: %s: exit=0x%08lX\n", p, label, (unsigned long)code);
        }
    }
}

int main(int argc, char **argv)
{
    static const char *libm_names[] = {
        "_libm_sse2_sin_precise", "_libm_sse2_cos_precise", "_libm_sse2_tan_precise",
        "_libm_sse2_exp_precise", "_libm_sse2_log_precise", "_libm_sse2_sqrt_precise",
        "_libm_sse2_pow_precise",
    };
    static const char *watson_dlls[] = { "ucrtbase.dll" };
    size_t i;
    int k;

    if (argc >= 5 && strcmp(argv[1], "run") == 0)
        return child_run(argc, argv);
    setvbuf(stdout, NULL, _IONBF, 0);

    /* _strerror_s: the message form; _o__strerror_s is the ucrtbase alias. */
    parent_cases("strerror", "ucrtbase.dll", "_strerror_s", NSTR + 1);
    parent_cases("strerror", "ucrtbase.dll", "_o__strerror_s", NSTR + 1);

    parent_cases("mbsncat", "ucrtbase.dll", "_mbsncat_s", NCAT);
    parent_cases("mbsncat", "ucrtbase.dll", "_mbsncat_s_l", NCAT);
    parent_cases("mbsncat", "ucrtbase.dll", "_o__mbsncat_s", NCAT);
    parent_cases("mbsncat", "ucrtbase.dll", "_o__mbsncat_s_l", NCAT);

    for (k = 0; k < 2; k++) {
        DWORD code = run_child(k == 0 ? "strncnt" : "wcsncnt", "ucrtbase.dll",
                               k == 0 ? "__strncnt" : "__wcsncnt", 0);
        if (code != 0)
            printf("%s: ucrtbase.dll: exit=0x%08lX\n", k == 0 ? "__strncnt" : "__wcsncnt",
                   (unsigned long)code);
    }

    for (i = 0; i < sizeof watson_dlls / sizeof watson_dlls[0]; i++) {
        int kase;
        char p[200];
        static const char *labels[] = { "", "normal args", "all NULL", "reserved 0x1234" };

        sprintf(p, "_invoke_watson: %s", watson_dlls[i]);
        for (kase = 1; kase <= 3; kase++)
            printf("%s: %s: exit=0x%08lX\n", p, labels[kase],
                   (unsigned long)run_child("watson", watson_dlls[i], "_invoke_watson", kase));
    }

    for (i = 0; i < sizeof libm_names / sizeof libm_names[0]; i++) {
        DWORD code = run_child("libm", "msvcrt.dll", libm_names[i], 0);
        if (code != 0)
            printf("%s: msvcrt: exit=0x%08lX\n", libm_names[i], (unsigned long)code);
    }
    return 0;
}
