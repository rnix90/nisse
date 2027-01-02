/* SPDX-License-Identifier: LGPL-2.1-or-later */
/*
 * Second test of the CRT group: the _o_ error number and the functions that
 * use it, the lead byte at the end of the buffer and the count of
 * _mbsncat_s_l with double-byte text, and precise libm results for inputs
 * that real programs compute. Every output line starts with its function.
 */
#include <windows.h>
#include <stdio.h>
#include <string.h>
#include <stdint.h>
#include <locale.h>
#include <math.h>

#define TRUNCATE_V ((size_t)-1)

typedef int *(__cdecl *errno_fn)(void);
typedef int (__cdecl *strerror_fn)(char *, size_t, const char *);
typedef int (__cdecl *mbsncat_fn)(unsigned char *, size_t, const unsigned char *, size_t);
typedef int (__cdecl *mbsncat_l_fn)(unsigned char *, size_t, const unsigned char *, size_t, void *);
typedef void *(__cdecl *create_locale_fn)(int, const char *);
typedef void (__cdecl *free_locale_fn)(void *);
typedef void (__cdecl *handler_fn)(const wchar_t *, const wchar_t *, const wchar_t *,
                                   unsigned int, uintptr_t);
typedef handler_fn (__cdecl *set_handler_fn)(handler_fn);

static volatile LONG handler_calls;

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

/* Prints n bytes as two hex digits each. */
static void show_hex(const unsigned char *p, size_t n)
{
    size_t i;
    for (i = 0; i < n; i++)
        printf("%02x", p[i]);
}

/* Prints a number with enough digits to tell two doubles apart. */
static void put_d(char *out, double x)
{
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

/* Calls one _mbsncat_s_l (or _o__ form) on a buffer that starts as init (n bytes). */
static void cat_show(const char *label, mbsncat_l_fn f, errno_fn e, errno_fn oe,
                     const unsigned char *init, size_t n, size_t size,
                     const unsigned char *src, size_t count, void *loc)
{
    unsigned char dst[16];
    int ret;

    memset(dst, 0, sizeof dst);
    memcpy(dst, init, n);
    *e() = 0;
    *oe() = 0;
    handler_calls = 0;
    ret = f(dst, size, src, count, loc);
    printf("%s: ret=%d handler=%s number=%d dst=", label, ret,
           handler_text(), strncmp(label, "_o__", 4) ? *e() : *oe());
    show_hex(dst, 6);
    printf("\n");
}

/* Error line of a call: the _o_ functions have their number, the others theirs. */
static void errno_show(const char *label, int ret, errno_fn e, errno_fn oe, const char *msg)
{
    printf("%s: ret=%d handler=%s number=%d %s\n", label, ret,
           handler_text(), strncmp(label, "_o__", 4) ? *e() : *oe(), msg);
}

static void libm_cases(HMODULE crt)
{
    static const double exp_in[] = { 0.5, -0.5, 2.5, 100.0, -100.0, 700.0, -708.0, -740.0,
                                     709.782712893384, 709.7827128933841, 1e-20, -1e-20 };
    static const double log_in[] = { 10.0, 0.5, 2.0, 1000000.0, 1e-310, 0.1, 3.0 };
    static const double px[] = { 10.0, 2.0, 1.0000001, 7.0, 0.5, -2.0, 2.0, 2.0, 10.0,
                                 -0.5, 3.0, 1e300, 0.5, 2.0, -INFINITY, 1.5, -8.0, 0.0 };
    static const double py[] = { -5.0, 0.1, 1e9, 13.0, 3.5, -3.0, -1074.0, 1023.5, -320.0,
                                 3.0, 0.5, 1.5, INFINITY, -INFINITY, -1.0, -0.0, 1.0 / 3.0, 0.0 };
    size_t i;
    char a[64], b[64], r[64];
    void *fp;

    fp = get_proc(crt, "_libm_sse2_exp_precise");
    for (i = 0; i < sizeof exp_in / sizeof exp_in[0]; i++) {
        if (!fp) { printf("_libm_sse2_exp_precise: msvcrt: missing\n"); break; }
        put_d(a, exp_in[i]);
        put_d(r, libm_call(fp, exp_in[i], 0.0));
        printf("_libm_sse2_exp_precise: msvcrt: in=%s -> %s\n", a, r);
    }
    fp = get_proc(crt, "_libm_sse2_log_precise");
    for (i = 0; i < sizeof log_in / sizeof log_in[0]; i++) {
        if (!fp) { printf("_libm_sse2_log_precise: msvcrt: missing\n"); break; }
        put_d(a, log_in[i]);
        put_d(r, libm_call(fp, log_in[i], 0.0));
        printf("_libm_sse2_log_precise: msvcrt: in=%s -> %s\n", a, r);
    }
    fp = get_proc(crt, "_libm_sse2_pow_precise");
    for (i = 0; i < sizeof px / sizeof px[0]; i++) {
        if (!fp) { printf("_libm_sse2_pow_precise: msvcrt: missing\n"); break; }
        put_d(a, px[i]);
        put_d(b, py[i]);
        put_d(r, libm_call(fp, px[i], py[i]));
        printf("_libm_sse2_pow_precise: msvcrt: x=%s y=%s -> %s\n", a, b, r);
    }
}

int main(void)
{
    HMODULE ucrt = LoadLibraryA("ucrtbase.dll");
    HMODULE crt = LoadLibraryA("msvcrt.dll");
    errno_fn e = (errno_fn)get_proc(ucrt, "_errno");
    errno_fn oe = (errno_fn)get_proc(ucrt, "_o__errno");
    strerror_fn str_s = (strerror_fn)get_proc(ucrt, "_strerror_s");
    strerror_fn ostr_s = (strerror_fn)get_proc(ucrt, "_o__strerror_s");
    mbsncat_fn cat_s = (mbsncat_fn)get_proc(ucrt, "_mbsncat_s");
    mbsncat_fn ocat_s = (mbsncat_fn)get_proc(ucrt, "_o__mbsncat_s");
    mbsncat_l_fn catl_s = (mbsncat_l_fn)get_proc(ucrt, "_mbsncat_s_l");
    mbsncat_l_fn ocatl_s = (mbsncat_l_fn)get_proc(ucrt, "_o__mbsncat_s_l");
    create_locale_fn create = (create_locale_fn)get_proc(ucrt, "_create_locale");
    free_locale_fn freeloc = (free_locale_fn)get_proc(ucrt, "_free_locale");
    set_handler_fn sh = (set_handler_fn)get_proc(ucrt, "_set_invalid_parameter_handler");
    handler_fn old = NULL;
    char buf[128];
    void *loc = NULL;
    int ret;

    if (!e || !oe || !str_s || !ostr_s || !cat_s || !ocat_s || !catl_s || !ocatl_s) {
        printf("ucrtbase.dll: missing functions\n");
        return 1;
    }
    if (sh)
        old = sh(test_handler);

    /* _o__errno has the error of the _o_ functions. */
    {
        void *(__cdecl *open)(const char *, const char *) = (void *)get_proc(ucrt, "_o_fopen");
        int (__cdecl *set)(int) = (void *)get_proc(ucrt, "_o__set_errno");

        *oe() = 0;
        if (open) open("C:\\no such folder\\file", "r");
        printf("_o__errno: after _o_fopen: %d\n", *oe());
        *oe() = 0;
        if (set) set(5);
        printf("_o__errno: after _o__set_errno: %d\n", *oe());
    }

    /* _o__strerror_s reads _o__errno, not _errno. */
    *e() = 0; *oe() = 2; strcpy(buf, "keep");
    ret = ostr_s(buf, sizeof buf, NULL);
    errno_show("_o__strerror_s: errno _o__=2, msg NULL", ret, e, oe, buf);
    *e() = 0; *oe() = 2; strcpy(buf, "keep");
    ret = ostr_s(buf, sizeof buf, "abc");
    errno_show("_o__strerror_s: errno _o__=2, msg abc", ret, e, oe, buf);
    *e() = 2; *oe() = 0; strcpy(buf, "keep");
    ret = ostr_s(buf, sizeof buf, "abc");
    errno_show("_o__strerror_s: errno _=2, _o__=0, msg abc", ret, e, oe, buf);

    /* The plain _strerror_s reads _errno, not _o__errno. */
    *oe() = 22; *e() = 0; strcpy(buf, "keep");
    ret = str_s(buf, sizeof buf, "abc");
    errno_show("_strerror_s: errno _=0, _o__=22, msg abc", ret, e, oe, buf);

    /* Errors of the _o__ functions: which errno they set, and the handler. */
    *e() = 0; *oe() = 0; strcpy(buf, "keep");
    handler_calls = 0;
    ret = ostr_s(NULL, sizeof buf, NULL);
    errno_show("_o__strerror_s: buffer NULL", ret, e, oe, "");
    *e() = 0; *oe() = 0; strcpy(buf, "keep");
    handler_calls = 0;
    ret = str_s(NULL, sizeof buf, NULL);
    errno_show("_strerror_s: buffer NULL", ret, e, oe, "");
    *e() = 0; *oe() = 0; strcpy(buf, "keep");
    handler_calls = 0;
    ret = ostr_s(buf, 0, "abc");
    errno_show("_o__strerror_s: size 0", ret, e, oe, buf);
    *e() = 0; *oe() = 0; strcpy(buf, "keep");
    handler_calls = 0;
    ret = str_s(buf, 0, "abc");
    errno_show("_strerror_s: size 0", ret, e, oe, buf);

    {
        static const unsigned char abc[] = "";
        static const unsigned char x[] = "b";
        unsigned char d1[16];
        unsigned char d2[16];

        memset(d1, 0, sizeof d1);
        memset(d2, 0, sizeof d2);
        /* Message of size 1: the append does not fit, ERANGE with the handler. */
        cat_show("_o__mbsncat_s: append b, size 1", (mbsncat_l_fn)ocat_s, e, oe,
                 abc, 0, 1, x, 1, NULL);
        cat_show("_mbsncat_s: append b, size 1", (mbsncat_l_fn)cat_s, e, oe,
                 abc, 0, 1, x, 1, NULL);
        /* Size 0: EINVAL with the handler. */
        cat_show("_o__mbsncat_s: size 0", (mbsncat_l_fn)ocat_s, e, oe,
                 abc, 0, 0, x, 1, NULL);
        cat_show("_mbsncat_s: size 0", (mbsncat_l_fn)cat_s, e, oe,
                 abc, 0, 0, x, 1, NULL);
        /* Source NULL with count 0: the answer is not known from the first test. */
        cat_show("_o__mbsncat_s_l: src NULL count 0, size 10", ocatl_s, e, oe,
                 (const unsigned char *)"hi", 3, 10, NULL, 0, NULL);
        cat_show("_mbsncat_s_l: src NULL count 0, size 10", catl_s, e, oe,
                 (const unsigned char *)"hi", 3, 10, NULL, 0, NULL);
    }

    /* Double-byte text in the Japanese code page: a lead byte at the end of dst, counts in characters. */
    if (create)
        loc = create(LC_ALL, "ja-JP");
    if (!loc) {
        printf("_create_locale: ja-JP: missing\n");
    } else {
        static const unsigned char lead_only[] = { 0x81, 0 };
        static const unsigned char sjis2[] = { 0x81, 0x40, 0x81, 0x41, 0 };
        static const unsigned char sjis_pair[] = { 0x81, 0x40, 0 };
        static const unsigned char lead_src[] = { 0x81, 0 };
        static const unsigned char ascii[] = { 'a', 0 };
        static const unsigned char empty[] = { 0 };

        cat_show("_mbsncat_s_l: dst ends in lead byte, append a, size 10", catl_s, e, oe,
                 lead_only, 2, 10, ascii, 1, loc);
        cat_show("_o__mbsncat_s_l: dst ends in lead byte, append a, size 10", ocatl_s, e, oe,
                 lead_only, 2, 10, ascii, 1, loc);
        cat_show("_mbsncat_s_l: append two characters, count 1, size 10", catl_s, e, oe,
                 empty, 1, 10, sjis2, 1, loc);
        cat_show("_mbsncat_s_l: double-byte pair into size 2, truncate", catl_s, e, oe,
                 empty, 1, 2, sjis_pair, TRUNCATE_V, loc);
        cat_show("_mbsncat_s_l: double-byte pair into size 3", catl_s, e, oe,
                 empty, 1, 3, sjis_pair, 2, loc);
        cat_show("_mbsncat_s_l: src ends in lead byte, count 2", catl_s, e, oe,
                 empty, 1, 10, lead_src, 2, loc);
        if (freeloc)
            freeloc(loc);
    }

    libm_cases(crt);

    if (sh)
        sh(old);
    return 0;
}
