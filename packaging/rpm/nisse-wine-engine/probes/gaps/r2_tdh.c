/* SPDX-License-Identifier: LGPL-2.1-or-later */
/*
 * Black-box test of the TDH group in tdh.dll: decoding handles, decoding
 * parameters, event information and property formatting.
 * Every output line starts with the name of the function it is about.
 */

#include <windows.h>
#include <stdio.h>
#include <string.h>
#include <stddef.h>

/* Layouts as the public docs give them (evntcons.h, evntprov.h, tdh.h). */
typedef struct {
    USHORT Id;
    UCHAR Version;
    UCHAR Channel;
    UCHAR Level;
    UCHAR Opcode;
    USHORT Task;
    ULONGLONG Keyword;
} EVT_DESC;

typedef struct {
    USHORT Size;
    USHORT HeaderType;
    USHORT Flags;
    USHORT EventProperty;
    ULONG ThreadId;
    ULONG ProcessId;
    LARGE_INTEGER TimeStamp;
    GUID ProviderId;
    EVT_DESC EventDescriptor;
    union {
        struct { ULONG KernelTime; ULONG UserTime; } k;
        ULONG64 ProcessorTime;
    } t;
    GUID ActivityId;
} EVT_HEADER;

typedef struct {
    UCHAR ProcessorNumber;
    UCHAR Alignment;
    USHORT LoggerId;
} ETW_CTX;

typedef struct {
    EVT_HEADER EventHeader;
    ETW_CTX BufferContext;
    USHORT ExtendedDataCount;
    USHORT UserDataLength;
    void *ExtendedData;
    void *UserData;
    void *UserContext;
} EVT_RECORD;

typedef struct {
    ULONGLONG ParameterValue;
    ULONG ParameterType;
    ULONG ParameterSize;
} TDH_CTX;

typedef struct {
    ULONGLONG PropertyName;
    ULONG ArrayIndex;
    ULONG Reserved;
} PDD;

typedef struct {
    ULONG Flags;
    ULONG NameOffset;
    union {
        struct { USHORT InType; USHORT OutType; ULONG MapNameOffset; } n;
        struct { USHORT StructStartIndex; USHORT NumOfStructMembers; ULONG padding; } s;
    } u;
    USHORT count;
    USHORT length;
    ULONG Reserved;
} EPI;

typedef struct {
    GUID ProviderGuid;
    GUID EventGuid;
    EVT_DESC EventDescriptor;
    ULONG DecodingSource;
    ULONG Offsets[12];
    ULONG PropertyCount;
    ULONG TopLevelPropertyCount;
    ULONG Flags;
    EPI arr[1];
} TEI;

typedef ULONG (WINAPI *PFN_GEI)(EVT_RECORD *, ULONG, TDH_CTX *, TEI *, ULONG *);
typedef ULONG (WINAPI *PFN_GPS)(EVT_RECORD *, ULONG, TDH_CTX *, ULONG, PDD *, ULONG *);
typedef ULONG (WINAPI *PFN_GP)(EVT_RECORD *, ULONG, TDH_CTX *, ULONG, PDD *, ULONG, BYTE *);
typedef ULONG (WINAPI *PFN_GEMI)(EVT_RECORD *, WCHAR *, void *, ULONG *);
typedef ULONG (WINAPI *PFN_OPEN)(void **);
typedef ULONG (WINAPI *PFN_SET)(void *, TDH_CTX *);
typedef ULONG (WINAPI *PFN_CLOSE)(void *);
typedef ULONG (WINAPI *PFN_FMT)(TEI *, void *, ULONG, USHORT, USHORT, USHORT, USHORT,
                                BYTE *, ULONG *, WCHAR *, USHORT *);

static void status_text(ULONG rc, char *out, size_t n)
{
    switch (rc) {
    case 0: strncpy(out, "success", n); break;
    case 2: strncpy(out, "file not found", n); break;
    case 8: strncpy(out, "not enough memory", n); break;
    case 87: strncpy(out, "invalid parameter", n); break;
    case 122: strncpy(out, "insufficient buffer", n); break;
    case 1168: strncpy(out, "not found", n); break;
    default: snprintf(out, n, "status %lu", (unsigned long)rc); break;
    }
    out[n - 1] = 0;
}

static void put_rc(const char *name, const char *what, ULONG rc)
{
    char s[64];
    status_text(rc, s, sizeof s);
    printf("%s: %s -> %s\n", name, what, s);
}

/* Copy a wide string to ASCII, at most max characters. */
static void wide_text(const WCHAR *w, size_t max, char *out, size_t n)
{
    size_t i;
    for (i = 0; i < max && i + 1 < n && w[i]; i++)
        out[i] = w[i] < 128 ? (char)w[i] : '?';
    out[i] = 0;
}

static const char *buf_state(const BYTE *b, size_t n)
{
    size_t i;
    for (i = 0; i < n; i++)
        if (b[i] != 0x55)
            return "written";
    return "unchanged";
}

static EVT_RECORD *make_rec(EVT_RECORD *r, int zero_provider)
{
    memset(r, 0, sizeof *r);
    if (!zero_provider) {
        r->EventHeader.ProviderId.Data1 = 0x7a1c2b3d;
        r->EventHeader.ProviderId.Data2 = 0x4e5f;
        r->EventHeader.ProviderId.Data3 = 0x6071;
        memcpy(r->EventHeader.ProviderId.Data4, "\x81\x92\xa3\xb4\xc5\xd6\xe7\xf8", 8);
    }
    r->EventHeader.Size = sizeof(EVT_HEADER);
    return r;
}

/* One-property TRACE_EVENT_INFO, built in memory. Name "n" sits at offset 200. */
static TEI *make_info(USHORT in, USHORT out, USHORT len)
{
    static ULONGLONG buf[64];
    TEI *t = (TEI *)buf;
    EPI *p;

    memset(buf, 0, sizeof buf);
    t->PropertyCount = 1;
    t->TopLevelPropertyCount = 1;
    p = (EPI *)((BYTE *)t + offsetof(TEI, arr));
    p->NameOffset = 200;
    p->u.n.InType = in;
    p->u.n.OutType = out;
    p->count = 1;
    p->length = len;
    ((WCHAR *)((BYTE *)t + 200))[0] = L'n';
    return t;
}

static BYTE fdata[16384];
static WCHAR fb[256];
static BYTE gbuf[8192];

int main(void)
{
    HMODULE lib = LoadLibraryA("tdh.dll");
    PFN_GEI pgei = NULL;
    PFN_GPS pgps = NULL;
    PFN_GP pgp = NULL;
    PFN_GEMI pgemi = NULL;
    PFN_OPEN popen_ = NULL;
    PFN_SET pset = NULL;
    PFN_CLOSE pclose_ = NULL;
    PFN_FMT pfmt = NULL;

    if (lib) {
        pgei = (PFN_GEI)GetProcAddress(lib, "TdhGetEventInformation");
        pgps = (PFN_GPS)GetProcAddress(lib, "TdhGetPropertySize");
        pgp = (PFN_GP)GetProcAddress(lib, "TdhGetProperty");
        pgemi = (PFN_GEMI)GetProcAddress(lib, "TdhGetEventMapInformation");
        popen_ = (PFN_OPEN)GetProcAddress(lib, "TdhOpenDecodingHandle");
        pset = (PFN_SET)GetProcAddress(lib, "TdhSetDecodingParameter");
        pclose_ = (PFN_CLOSE)GetProcAddress(lib, "TdhCloseDecodingHandle");
        pfmt = (PFN_FMT)GetProcAddress(lib, "TdhFormatProperty");
    }

    if (!pgei) printf("TdhGetEventInformation: missing\n");
    if (!pgps) printf("TdhGetPropertySize: missing\n");
    if (!pgp) printf("TdhGetProperty: missing\n");
    if (!pgemi) printf("TdhGetEventMapInformation: missing\n");
    if (!popen_) printf("TdhOpenDecodingHandle: missing\n");
    if (!pset) printf("TdhSetDecodingParameter: missing\n");
    if (!pclose_) printf("TdhCloseDecodingHandle: missing\n");
    if (!pfmt) printf("TdhFormatProperty: missing\n");

    /* TdhGetEventInformation: events from a provider that is not registered. */
    if (pgei) {
        EVT_RECORD rec, zrec;
        TDH_CTX ctx[4];
        ULONG sz, rc;

        make_rec(&rec, 0);
        make_rec(&zrec, 1);
        memset(ctx, 0, sizeof ctx);
        ctx[0].ParameterValue = 8;
        ctx[0].ParameterType = 3;
        ctx[1].ParameterType = 5;

        sz = 0;
        rc = pgei(&rec, 0, NULL, NULL, &sz);
        put_rc("TdhGetEventInformation", "unknown provider, null buffer, size 0", rc);
        printf("TdhGetEventInformation: unknown provider, size 0 -> size after is %s\n",
               sz == 0 ? "zero" : "nonzero");

        sz = sizeof gbuf;
        memset(gbuf, 0x55, sizeof gbuf);
        rc = pgei(&rec, 0, NULL, (TEI *)gbuf, &sz);
        put_rc("TdhGetEventInformation", "unknown provider, 8 KB buffer", rc);
        printf("TdhGetEventInformation: unknown provider, 8 KB buffer -> buffer %s, size after is %s\n",
               buf_state(gbuf, sizeof gbuf), sz == 0 ? "zero" : "nonzero");

        sz = 4;
        memset(gbuf, 0x55, sizeof gbuf);
        rc = pgei(&rec, 0, NULL, (TEI *)gbuf, &sz);
        put_rc("TdhGetEventInformation", "unknown provider, 4 byte buffer", rc);
        printf("TdhGetEventInformation: unknown provider, 4 byte buffer -> buffer %s\n",
               buf_state(gbuf, sizeof gbuf));

        sz = sizeof gbuf;
        rc = pgei(&rec, 1, ctx, (TEI *)gbuf, &sz);
        put_rc("TdhGetEventInformation", "unknown provider, one POINTERSIZE context", rc);

        sz = sizeof gbuf;
        rc = pgei(&zrec, 0, NULL, (TEI *)gbuf, &sz);
        put_rc("TdhGetEventInformation", "zero provider GUID, 8 KB buffer", rc);
    }

    /* TdhGetPropertySize: property name "x" on an unknown provider. */
    if (pgps) {
        EVT_RECORD rec;
        PDD pdd[2];
        ULONG sz, rc;

        make_rec(&rec, 0);
        memset(pdd, 0, sizeof pdd);
        pdd[0].PropertyName = (ULONGLONG)(ULONG_PTR)L"x";
        pdd[0].ArrayIndex = 0xFFFFFFFF;
        pdd[1].PropertyName = (ULONGLONG)(ULONG_PTR)L"y";
        pdd[1].ArrayIndex = 0xFFFFFFFF;

        sz = 0xdead;
        rc = pgps(&rec, 0, NULL, 0, &pdd[0], &sz);
        put_rc("TdhGetPropertySize", "unknown provider, zero descriptors", rc);
        printf("TdhGetPropertySize: zero descriptors -> size %s\n", sz == 0xdead ? "untouched" : "changed");

        sz = 0xdead;
        rc = pgps(&rec, 0, NULL, 1, &pdd[0], &sz);
        put_rc("TdhGetPropertySize", "unknown provider, property x", rc);
        printf("TdhGetPropertySize: property x -> size %s\n", sz == 0xdead ? "untouched" : "changed");

        sz = 0xdead;
        rc = pgps(&rec, 0, NULL, 2, pdd, &sz);
        put_rc("TdhGetPropertySize", "unknown provider, structure member x.y", rc);
    }

    /* TdhGetProperty: same property, with buffers of several sizes. */
    if (pgp) {
        EVT_RECORD rec;
        PDD pdd;
        BYTE b[16];
        ULONG rc;

        make_rec(&rec, 0);
        memset(&pdd, 0, sizeof pdd);
        pdd.PropertyName = (ULONGLONG)(ULONG_PTR)L"x";
        pdd.ArrayIndex = 0xFFFFFFFF;

        memset(b, 0x55, sizeof b);
        rc = pgp(&rec, 0, NULL, 1, &pdd, sizeof b, b);
        put_rc("TdhGetProperty", "unknown provider, 16 byte buffer", rc);
        printf("TdhGetProperty: unknown provider, 16 byte buffer -> buffer %s\n", buf_state(b, sizeof b));

        memset(b, 0x55, sizeof b);
        rc = pgp(&rec, 0, NULL, 1, &pdd, 4, b);
        put_rc("TdhGetProperty", "unknown provider, 4 byte buffer", rc);
        printf("TdhGetProperty: unknown provider, 4 byte buffer -> buffer %s\n", buf_state(b, sizeof b));

        rc = pgp(&rec, 0, NULL, 1, &pdd, 0, b);
        put_rc("TdhGetProperty", "unknown provider, zero size", rc);

        rc = pgp(&rec, 0, NULL, 0, &pdd, sizeof b, b);
        put_rc("TdhGetProperty", "unknown provider, zero descriptors", rc);
    }

    /* TdhGetEventMapInformation: named maps on an unknown provider. */
    if (pgemi) {
        EVT_RECORD rec;
        BYTE b[512];
        ULONG sz, rc;

        make_rec(&rec, 0);

        sz = sizeof b;
        memset(b, 0x55, sizeof b);
        rc = pgemi(&rec, L"Map", b, &sz);
        put_rc("TdhGetEventMapInformation", "unknown provider, map Map, 512 byte buffer", rc);
        printf("TdhGetEventMapInformation: map Map -> buffer %s, size after is %s\n",
               buf_state(b, sizeof b), sz == 0 ? "zero" : "nonzero");

        sz = 0;
        rc = pgemi(&rec, L"Map", NULL, &sz);
        put_rc("TdhGetEventMapInformation", "unknown provider, map Map, size 0", rc);
        printf("TdhGetEventMapInformation: map Map, size 0 -> size after is %s\n",
               sz == 0 ? "zero" : "nonzero");

        sz = 4;
        memset(b, 0x55, sizeof b);
        rc = pgemi(&rec, L"Map", b, &sz);
        put_rc("TdhGetEventMapInformation", "unknown provider, map Map, 4 byte size", rc);
        printf("TdhGetEventMapInformation: map Map, 4 byte size -> buffer %s\n", buf_state(b, sizeof b));

        sz = sizeof b;
        rc = pgemi(&rec, L"", b, &sz);
        put_rc("TdhGetEventMapInformation", "unknown provider, empty map name", rc);

    }

    /* TdhOpenDecodingHandle, TdhCloseDecodingHandle and TdhSetDecodingParameter. */
    if (popen_) {
        void *h1 = NULL, *h2 = NULL;
        ULONG rc;

        rc = popen_(NULL);
        put_rc("TdhOpenDecodingHandle", "null handle pointer", rc);

        rc = popen_(&h1);
        put_rc("TdhOpenDecodingHandle", "valid pointer", rc);
        printf("TdhOpenDecodingHandle: handle %s\n", h1 ? "valid" : "null");

        rc = popen_(&h2);
        put_rc("TdhOpenDecodingHandle", "second handle", rc);
        printf("TdhOpenDecodingHandle: second handle %s\n", h2 ? "valid" : "null");

        if (pset) {
            TDH_CTX ctx[4];
            ULONG t;
            static const ULONGLONG pv[] = { 0, 1, 3, 4, 8, 16, 0xFFFFFFFFFFFFFFFFULL };
            size_t k;


            for (k = 0; k < sizeof pv / sizeof pv[0]; k++) {
                memset(ctx, 0, sizeof ctx);
                ctx[0].ParameterValue = pv[k];
                ctx[0].ParameterType = 3;
                ctx[1].ParameterType = 5;
                rc = pset(h1, ctx);
                printf("TdhSetDecodingParameter: POINTERSIZE value %llu -> ", (unsigned long long)pv[k]);
                {
                    char s[64];
                    status_text(rc, s, sizeof s);
                    printf("%s\n", s);
                }
            }

            /* Every context type value, with a terminating MAXIMUM entry. */
            for (t = 0; t <= 255; t++) {
                /* Types 0, 1 and 4 take a file name and are left out. */
                if (t <= 1 || t == 4)
                    continue;
                memset(ctx, 0, sizeof ctx);
                ctx[0].ParameterValue = 8;
                ctx[0].ParameterType = t;
                ctx[1].ParameterType = 5;
                rc = pset(h1, ctx);
                if (rc != 87) {
                    char s[64];
                    status_text(rc, s, sizeof s);
                    printf("TdhSetDecodingParameter: context type %lu -> %s\n",
                           (unsigned long)t, s);
                }
            }

            memset(ctx, 0, sizeof ctx);
            ctx[0].ParameterValue = 2;
            ctx[0].ParameterType = 2;
            ctx[1].ParameterType = 5;
            rc = pset(h1, ctx);
            put_rc("TdhSetDecodingParameter", "GMT flag 2", rc);

            memset(ctx, 0, sizeof ctx);
            ctx[0].ParameterValue = 8;
            ctx[0].ParameterType = 3;
            ctx[1].ParameterValue = 4;
            ctx[1].ParameterType = 3;
            ctx[2].ParameterType = 5;
            rc = pset(h1, ctx);
            put_rc("TdhSetDecodingParameter", "POINTERSIZE listed twice", rc);
        }

        if (pclose_) {
            rc = pclose_(h1);
            put_rc("TdhCloseDecodingHandle", "valid handle", rc);
            rc = pclose_(h2);
            put_rc("TdhCloseDecodingHandle", "second valid handle", rc);
        }
    }

    /* TdhFormatProperty: formats one property from an in-memory TRACE_EVENT_INFO. */
    if (pfmt) {
        static BYTE sdata[16384];
        ULONG bsz, i, rc;
        USHORT cons;
        TEI *t;
        char txt[256];
        ULONG in_u32 = 0xFFFFFFFF, in_str = 0xFFFFFFFF;

        memset(sdata, 0, sizeof sdata);
        memcpy(sdata, "A\0B\0\0\0C\0", 8);
        memset(fdata, 0, sizeof fdata);
        fdata[0] = 0x78;
        fdata[1] = 0x56;
        fdata[2] = 0x34;
        fdata[3] = 0x12;

        /* Pass 1: every input type with the default output, 4 bytes of data. */
        for (i = 0; i <= 0xFFFF; i++) {
            bsz = sizeof fb;
            cons = 0xFFFF;
            memset(fb, 0, sizeof fb);
            t = make_info((USHORT)i, 0, 4);
            rc = pfmt(t, NULL, 8, (USHORT)i, 0, 4, 4, fdata, &bsz, fb, &cons);
            if (rc == 0) {
                wide_text(fb, sizeof fb / sizeof fb[0], txt, sizeof txt);
                printf("TdhFormatProperty: in %lu, default out -> \"%s\", consumed %u, size %lu\n",
                       (unsigned long)i, txt, (unsigned)cons, (unsigned long)bsz);
                if (in_u32 == 0xFFFFFFFF && strcmp(txt, "305419896") == 0)
                    in_u32 = i;
            } else if (rc != 87 && rc != 50) {
                char s[64];
                status_text(rc, s, sizeof s);
                printf("TdhFormatProperty: in %lu, default out -> %s\n", (unsigned long)i, s);
            }
        }

        /* Find the input type that prints the bytes 78 56 34 12 as 305419896. */
        if (in_u32 != 0xFFFFFFFF) {
            for (i = 0; i <= 0xFFFF; i++) {
                bsz = sizeof fb;
                cons = 0xFFFF;
                memset(fb, 0, sizeof fb);
                t = make_info((USHORT)in_u32, (USHORT)i, 4);
                rc = pfmt(t, NULL, 8, (USHORT)in_u32, (USHORT)i, 4, 4, fdata, &bsz, fb, &cons);
                if (rc == 0) {
                    wide_text(fb, sizeof fb / sizeof fb[0], txt, sizeof txt);
                    if (strcmp(txt, "305419896") == 0)  /* same as the default out: not printed */
                        continue;
                    printf("TdhFormatProperty: in %lu, out %lu -> \"%s\", consumed %u, size %lu\n",
                           (unsigned long)in_u32, (unsigned long)i, txt, (unsigned)cons,
                           (unsigned long)bsz);
                } else if (rc != 87 && rc != 50) {
                    char s[64];
                    status_text(rc, s, sizeof s);
                    printf("TdhFormatProperty: in %lu, out %lu -> %s\n",
                           (unsigned long)in_u32, (unsigned long)i, s);
                }
            }

            /* Edge cases for the 4 byte input type. */
            t = make_info((USHORT)in_u32, 0, 4);
            bsz = sizeof fb;
            cons = 0xFFFF;
            rc = pfmt(t, NULL, 8, (USHORT)in_u32, 0, 4, 2, fdata, &bsz, fb, &cons);
            printf("TdhFormatProperty: in %lu, user data 2 bytes -> status %lu, consumed %u\n",
                   (unsigned long)in_u32, (unsigned long)rc, (unsigned)cons);

            t = make_info((USHORT)in_u32, 0, 0);
            bsz = sizeof fb;
            cons = 0xFFFF;
            rc = pfmt(t, NULL, 8, (USHORT)in_u32, 0, 0, 4, fdata, &bsz, fb, &cons);
            printf("TdhFormatProperty: in %lu, property length 0 -> status %lu, consumed %u\n",
                   (unsigned long)in_u32, (unsigned long)rc, (unsigned)cons);

            t = make_info((USHORT)in_u32, 0, 4);
            bsz = 2;
            cons = 0xFFFF;
            memset(fb, 0x55, sizeof fb);
            rc = pfmt(t, NULL, 8, (USHORT)in_u32, 0, 4, 4, fdata, &bsz, fb, &cons);
            printf("TdhFormatProperty: in %lu, 2 byte output buffer -> status %lu, size after %lu, buffer %s\n",
                   (unsigned long)in_u32, (unsigned long)rc, (unsigned long)bsz,
                   buf_state((BYTE *)fb, sizeof fb));

            t = make_info((USHORT)in_u32, 0, 4);
            bsz = 0;
            cons = 0xFFFF;
            rc = pfmt(t, NULL, 8, (USHORT)in_u32, 0, 4, 4, fdata, &bsz, NULL, &cons);
            printf("TdhFormatProperty: in %lu, size 0 and null buffer -> status %lu, size after %lu\n",
                   (unsigned long)in_u32, (unsigned long)rc, (unsigned long)bsz);

            t = make_info((USHORT)in_u32, 0, 4);
        } else {
            printf("TdhFormatProperty: no input type printed the 4 byte test value\n");
        }

        /* Find the input type that reads a null-terminated string "AB". */
        for (i = 0; i <= 0xFFFF; i++) {
            bsz = sizeof fb;
            cons = 0xFFFF;
            memset(fb, 0, sizeof fb);
            t = make_info((USHORT)i, 0, 0);
            rc = pfmt(t, NULL, 8, (USHORT)i, 0, 0, 6, (BYTE *)sdata, &bsz, fb, &cons);
            if (rc == 0) {
                wide_text(fb, sizeof fb / sizeof fb[0], txt, sizeof txt);
                if (strcmp(txt, "AB") == 0 && in_str == 0xFFFFFFFF)
                    in_str = i;
            }
        }
        if (in_str != 0xFFFFFFFF) {
            t = make_info((USHORT)in_str, 0, 0);
            bsz = sizeof fb;
            cons = 0xFFFF;
            memset(fb, 0, sizeof fb);
            rc = pfmt(t, NULL, 8, (USHORT)in_str, 0, 0, 6, (BYTE *)sdata, &bsz, fb, &cons);
            wide_text(fb, sizeof fb / sizeof fb[0], txt, sizeof txt);
            printf("TdhFormatProperty: string in %lu, length 0, user data 6 bytes -> status %lu, \"%s\", consumed %u\n",
                   (unsigned long)in_str, (unsigned long)rc, txt, (unsigned)cons);

            t = make_info((USHORT)in_str, 0, 2);
            bsz = sizeof fb;
            cons = 0xFFFF;
            memset(fb, 0, sizeof fb);
            rc = pfmt(t, NULL, 8, (USHORT)in_str, 0, 2, 6, (BYTE *)sdata, &bsz, fb, &cons);
            wide_text(fb, sizeof fb / sizeof fb[0], txt, sizeof txt);
            printf("TdhFormatProperty: string in %lu, length 2 -> status %lu, \"%s\", consumed %u\n",
                   (unsigned long)in_str, (unsigned long)rc, txt, (unsigned)cons);
        } else {
            printf("TdhFormatProperty: no input type printed the string AB\n");
        }
    }

    if (lib)
        FreeLibrary(lib);
    return 0;
}
