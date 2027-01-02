/* SPDX-License-Identifier: LGPL-2.1-or-later */
/*
 * Second black-box test of the TDH group in tdh.dll: integer and string
 * output types, fixed lengths, date and SID layouts, counted strings,
 * pointer sizes, decoding parameters and null arguments.
 * Every output line starts with the name of the function it is about.
 */

#include <windows.h>
#include <stdio.h>
#include <string.h>
#include <stddef.h>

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

static PFN_GEI pgei;
static PFN_GPS pgps;
static PFN_GP pgp;
static PFN_GEMI pgemi;
static PFN_OPEN popen_;
static PFN_SET pset;
static PFN_CLOSE pclose_;
static PFN_FMT pfmt;

/* One property named "n" in a TRACE_EVENT_INFO built in memory. */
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

/* Prints wide text with printable ASCII as it is and other characters as \uXXXX. */
static void put_escaped(const WCHAR *w, size_t max)
{
    size_t i;

    for (i = 0; i < max && w[i]; i++) {
        if (w[i] >= 0x20 && w[i] < 0x7f && w[i] != '\\' && w[i] != '"')
            putchar((int)w[i]);
        else
            printf("\\u%04X", (unsigned)w[i]);
    }
}

static WCHAR fb[1024];

/* One TdhFormatProperty call with the given types, length and user data. */
static void fmt_call(const char *label, USHORT in, USHORT out, USHORT len, ULONG ptr,
                     BYTE *data, USHORT dlen, ULONG bsz_in)
{
    ULONG bsz = bsz_in, rc;
    USHORT cons = 0xFFFF;
    TEI *t = make_info(in, out, len);

    memset(fb, 0, sizeof fb);
    rc = pfmt(t, NULL, ptr, in, out, len, dlen, data, &bsz, fb, &cons);
    if (rc) {
        printf("%s: status %lu, consumed %u, size after %lu\n", label, (unsigned long)rc,
               (unsigned)cons, (unsigned long)bsz);
        return;
    }
    printf("%s: \"", label);
    put_escaped(fb, sizeof fb / sizeof fb[0]);
    printf("\", consumed %u, size %lu\n", (unsigned)cons, (unsigned long)bsz);
}

static const BYTE d8[8] = { 0xF0, 0x12, 0x34, 0xF2, 0x01, 0x00, 0x00, 0x80 };

/* Integer, float and boolean inputs with every output type 0 to 40. */
static void probe_integers(void)
{
    static const struct { USHORT in, len; } types[] = {
        { 3, 1 }, { 4, 1 }, { 5, 2 }, { 6, 2 }, { 7, 4 }, { 8, 4 }, { 9, 8 }, { 10, 8 },
        { 11, 4 }, { 12, 8 }, { 13, 4 }, { 20, 4 }, { 21, 8 }
    };
    size_t k;
    USHORT o;
    char label[128];

    for (k = 0; k < sizeof types / sizeof types[0]; k++)
        for (o = 0; o <= 40; o++) {
            snprintf(label, sizeof label, "TdhFormatProperty: in %u len %u out %u",
                     (unsigned)types[k].in, (unsigned)types[k].len, (unsigned)o);
            fmt_call(label, types[k].in, o, types[k].len, 8, (BYTE *)d8, 8, 1024);
        }

    /* Length different from the size of the type. */
    fmt_call("TdhFormatProperty: in 13 len 1, out 0", 13, 0, 1, 8, (BYTE *)d8, 8, 1024);
    fmt_call("TdhFormatProperty: in 13 len 2, out 0", 13, 0, 2, 8, (BYTE *)d8, 8, 1024);
    fmt_call("TdhFormatProperty: in 21 len 4, out 0", 21, 0, 4, 8, (BYTE *)d8, 8, 1024);
    fmt_call("TdhFormatProperty: in 20 len 8, out 0", 20, 0, 8, 8, (BYTE *)d8, 8, 1024);
    fmt_call("TdhFormatProperty: in 8 len 2, out 0", 8, 0, 2, 8, (BYTE *)d8, 8, 1024);
    fmt_call("TdhFormatProperty: in 3 len 2, out 0", 3, 0, 2, 8, (BYTE *)d8, 8, 1024);
    fmt_call("TdhFormatProperty: in 11 len 8, out 0", 11, 0, 8, 8, (BYTE *)d8, 8, 1024);
    fmt_call("TdhFormatProperty: in 9 len 4, out 0", 9, 0, 4, 8, (BYTE *)d8, 8, 1024);
    fmt_call("TdhFormatProperty: in 5 len 1, out 0", 5, 0, 1, 8, (BYTE *)d8, 8, 1024);
}

/* GUID, binary and hex dump inputs. */
static void probe_blobs(void)
{
    static BYTE guid[16] = { 0x78, 0x56, 0x34, 0x12, 0x34, 0x12, 0x78, 0x56,
                             0x9A, 0xBC, 0xDE, 0xF0, 0x12, 0x34, 0x56, 0x78 };
    static BYTE hd[8] = { 2, 0, 0, 0, 0xAB, 0xCD, 0x00, 0x11 };

    fmt_call("TdhFormatProperty: guid len 16, out 0", 15, 0, 16, 8, guid, 16, 1024);
    fmt_call("TdhFormatProperty: guid len 16, out 14", 15, 14, 16, 8, guid, 16, 1024);
    fmt_call("TdhFormatProperty: guid len 4, out 0", 15, 0, 4, 8, guid, 16, 1024);
    fmt_call("TdhFormatProperty: binary len 0, out 0", 14, 0, 0, 8, guid, 16, 1024);
    fmt_call("TdhFormatProperty: binary len 3, out 0", 14, 0, 3, 8, guid, 16, 1024);
    fmt_call("TdhFormatProperty: binary len 3, out 15", 14, 15, 3, 8, guid, 16, 1024);
    fmt_call("TdhFormatProperty: hexdump count 2", 309, 0, 0, 8, hd, 6, 1024);
    fmt_call("TdhFormatProperty: hexdump count 0", 309, 0, 0, 8, hd, 4, 1024);
    fmt_call("TdhFormatProperty: hexdump count past data", 309, 0, 0, 8, hd, 3, 1024);
}

/* Pointer inputs with pointer sizes 0, 3, 4 and 8. */
static void probe_pointers(void)
{
    static BYTE p4[4] = { 0x78, 0x56, 0x34, 0x12 };

    fmt_call("TdhFormatProperty: pointer size 4, in 16 len 4, out 0", 16, 0, 4, 4, p4, 4, 1024);
    fmt_call("TdhFormatProperty: pointer size 4, in 308 len 4, out 0", 308, 0, 4, 4, p4, 4, 1024);
    fmt_call("TdhFormatProperty: pointer size 4, in 16 len 4, out 9", 16, 9, 4, 4, p4, 4, 1024);
    fmt_call("TdhFormatProperty: pointer size 8, in 16 len 8, out 0", 16, 0, 8, 8, (BYTE *)d8, 8, 1024);
    fmt_call("TdhFormatProperty: pointer size 8, in 16 len 8, out 9", 16, 9, 8, 8, (BYTE *)d8, 8, 1024);
    fmt_call("TdhFormatProperty: pointer size 8, in 16 len 8, out 10", 16, 10, 8, 8, (BYTE *)d8, 8, 1024);
    fmt_call("TdhFormatProperty: pointer size 3, in 16 len 3, out 0", 16, 0, 3, 3, (BYTE *)d8, 8, 1024);
    fmt_call("TdhFormatProperty: pointer size 0, in 16 len 0, out 0", 16, 0, 0, 0, (BYTE *)d8, 8, 1024);
}

/* Strings: UNICODESTRING and ANSISTRING with every output type. */
static void probe_strings(void)
{
    static const WCHAR ustr[] = L"a\"<&\\\x01\xe9";
    static const char astr[] = "a\"<&\\\x01";
    static const BYTE u8[] = { 'a', 0xC3, 0xA9, 0 };
    char label[128];
    USHORT o;

    for (o = 0; o <= 40; o++) {
        snprintf(label, sizeof label, "TdhFormatProperty: unicode string len 7, out %u", (unsigned)o);
        fmt_call(label, 1, o, 7, 8, (BYTE *)ustr, 14, 1024);
    }
    for (o = 0; o <= 40; o++) {
        snprintf(label, sizeof label, "TdhFormatProperty: ansi string len 6, out %u", (unsigned)o);
        fmt_call(label, 2, o, 6, 8, (BYTE *)astr, 6, 1024);
    }
    fmt_call("TdhFormatProperty: unicode string len 0 (zero ended), out 0", 1, 0, 0, 8,
             (BYTE *)ustr, 16, 1024);
    fmt_call("TdhFormatProperty: ansi string len 0 (zero ended), out 0", 2, 0, 0, 8,
             (BYTE *)astr, 7, 1024);
    fmt_call("TdhFormatProperty: utf8 bytes, ansi string len 3, out 34", 2, 34, 3, 8,
             (BYTE *)u8, 4, 1024);
    fmt_call("TdhFormatProperty: utf8 bytes, ansi string len 3, out 35", 2, 35, 3, 8,
             (BYTE *)u8, 4, 1024);
    fmt_call("TdhFormatProperty: unicode string len 7, out 28 (xml)", 1, 28, 7, 8,
             (BYTE *)ustr, 14, 1024);
    fmt_call("TdhFormatProperty: unicode string len 7, out 34 (json)", 1, 34, 7, 8,
             (BYTE *)ustr, 14, 1024);
    fmt_call("TdhFormatProperty: unicode char, out 0", 306, 0, 0, 8, (BYTE *)ustr, 2, 1024);
    fmt_call("TdhFormatProperty: unicode char, out 1", 306, 1, 0, 8, (BYTE *)ustr, 2, 1024);
    fmt_call("TdhFormatProperty: ansi char, out 0", 307, 0, 0, 8, (BYTE *)astr, 1, 1024);
    fmt_call("TdhFormatProperty: ansi char, out 1", 307, 1, 0, 8, (BYTE *)astr, 1, 1024);
    fmt_call("TdhFormatProperty: non null terminated unicode, 5 bytes, out 0", 304, 0, 0, 8,
             (BYTE *)ustr, 5, 1024);
    fmt_call("TdhFormatProperty: non null terminated ansi, 3 bytes, out 0", 305, 0, 0, 8,
             (BYTE *)astr, 3, 1024);
}

/* Counted strings and binaries with their count in front. */
static void probe_counted(void)
{
    static const BYTE mc[] = { 4, 0, 'a', 0, 'b', 0 };
    static const BYTE mc_odd[] = { 3, 0, 'a', 0, 'b', 0 };
    static const BYTE rv[] = { 0, 4, 'a', 0, 'b', 0 };
    static const BYTE mca[] = { 3, 0, 'a', 'b', 'c' };
    static const BYTE mca_over[] = { 16, 0, 'a' };
    static const BYTE mcb[] = { 2, 0, 0xAB, 0xCD };
    static const BYTE ns[] = { 'a', 0, 'b', 0, 'c' };

    fmt_call("TdhFormatProperty: counted string 22, count 4 bytes, out 0", 22, 0, 0, 8, (BYTE *)mc, 6, 1024);
    fmt_call("TdhFormatProperty: counted string 22, count 3 bytes, out 0", 22, 0, 0, 8, (BYTE *)mc_odd, 6, 1024);
    fmt_call("TdhFormatProperty: counted string 302, big endian count 4, out 0", 302, 0, 0, 8, (BYTE *)rv, 6, 1024);
    fmt_call("TdhFormatProperty: counted ansi 23, count 3, out 0", 23, 0, 0, 8, (BYTE *)mca, 5, 1024);
    fmt_call("TdhFormatProperty: counted ansi 301, count 16 past data, out 0", 301, 0, 0, 8, (BYTE *)mca_over, 3, 1024);
    fmt_call("TdhFormatProperty: counted binary 25, count 2, out 0", 25, 0, 0, 8, (BYTE *)mcb, 4, 1024);
    fmt_call("TdhFormatProperty: counted binary 25, count 2, out 15", 25, 15, 0, 8, (BYTE *)mcb, 4, 1024);
    fmt_call("TdhFormatProperty: non null terminated unicode, 5 bytes, out 0 (second)", 304, 0, 0, 8,
             (BYTE *)ns, 5, 1024);
    fmt_call("TdhFormatProperty: wbem sid zero, out 0", 310, 0, 0, 8, (BYTE *)"\0\0\0\0", 4, 1024);
    fmt_call("TdhFormatProperty: wbem sid short, out 0", 310, 0, 0, 8, (BYTE *)"\1\0\0\0", 4, 1024);
}

/* Dates and times, valid and not valid. */
static void probe_times(void)
{
    static const BYTE ft0[8] = { 0 };
    static BYTE ft1[8];
    static const WORD st_ok[8] = { 2020, 5, 2, 12, 10, 20, 30, 123 };
    static const WORD st_bad[8] = { 2020, 13, 2, 12, 10, 20, 30, 123 };
    static const WORD st_zero[8] = { 0, 0, 0, 0, 0, 0, 0, 0 };
    ULONGLONG v = 130000000000000000ULL;
    char label[128];
    USHORT o;

    memcpy(ft1, &v, 8);
    for (o = 0; o <= 40; o++) {
        snprintf(label, sizeof label, "TdhFormatProperty: filetime 130000000000000000, out %u", (unsigned)o);
        fmt_call(label, 17, o, 8, 8, ft1, 8, 1024);
    }
    fmt_call("TdhFormatProperty: filetime zero, out 0", 17, 0, 8, 8, (BYTE *)ft0, 8, 1024);
    fmt_call("TdhFormatProperty: filetime zero, out 33", 17, 33, 8, 8, (BYTE *)ft0, 8, 1024);
    fmt_call("TdhFormatProperty: systemtime valid, out 0", 18, 0, 16, 8, (BYTE *)st_ok, 16, 1024);
    fmt_call("TdhFormatProperty: systemtime valid, out 33", 18, 33, 16, 8, (BYTE *)st_ok, 16, 1024);
    fmt_call("TdhFormatProperty: systemtime month 13, out 0", 18, 0, 16, 8, (BYTE *)st_bad, 16, 1024);
    fmt_call("TdhFormatProperty: systemtime zero, out 0", 18, 0, 16, 8, (BYTE *)st_zero, 16, 1024);
}

/* SIDs in the layout Windows writes, and some that are not. */
static void probe_sids(void)
{
    static const BYTE s1[12] = { 1, 1, 0, 0, 0, 0, 0, 5, 18, 0, 0, 0 };
    static const BYTE s0[8] = { 1, 0, 0, 0, 0, 0, 0, 1 };
    static const BYTE s2[12] = { 2, 1, 0, 0, 0, 0, 0, 5, 18, 0, 0, 0 };
    static const BYTE sbig[12] = { 1, 1, 0, 0, 1, 0, 0, 0, 18, 0, 0, 0 };
    static const BYTE sshort[12] = { 1, 2, 0, 0, 0, 0, 0, 5, 18, 0, 0, 0 };

    fmt_call("TdhFormatProperty: sid one subauthority, out 0", 19, 0, 12, 8, (BYTE *)s1, 12, 1024);
    fmt_call("TdhFormatProperty: sid no subauthority, out 0", 19, 0, 8, 8, (BYTE *)s0, 8, 1024);
    fmt_call("TdhFormatProperty: sid revision 2, out 0", 19, 0, 12, 8, (BYTE *)s2, 12, 1024);
    fmt_call("TdhFormatProperty: sid authority 0x1000000, out 0", 19, 0, 12, 8, (BYTE *)sbig, 12, 1024);
    fmt_call("TdhFormatProperty: sid count 2 in 12 bytes, out 0", 19, 0, 12, 8, (BYTE *)sshort, 12, 1024);
}

/* Fixed-size integer types with user data shorter than the type or a zero length. */
static void probe_arguments(void)
{
    static BYTE one[4] = { 0x78, 0x56, 0x34, 0x12 };

    fmt_call("TdhFormatProperty: in 7, user data length 0", 7, 0, 4, 8, one, 0, 1024);
    fmt_call("TdhFormatProperty: in 7, exact buffer 20 bytes", 7, 0, 4, 8, one, 4, 20);
    fmt_call("TdhFormatProperty: in 7, buffer 19 bytes", 7, 0, 4, 8, one, 4, 19);
    fmt_call("TdhFormatProperty: in 7, user data 3 bytes", 7, 0, 4, 8, one, 3, 1024);
    fmt_call("TdhFormatProperty: in 2, user data 4 bytes, length 0, out 0", 2, 0, 0, 8, one, 4, 1024);
}

/* Decoding parameters that take a file name, and the handle close with no handle. */
static void probe_parameters(void)
{
    static const WCHAR missing[] = L"r2_tdh_b_missing_dir\\x.tmf";
    WCHAR tmp[MAX_PATH], missing_path[MAX_PATH], pdb_path[MAX_PATH];
    TDH_CTX ctx[4];
    void *h = NULL;
    ULONG rc;
    HANDLE f;

    GetTempPathW(MAX_PATH, tmp);
    lstrcpyW(missing_path, tmp);
    lstrcatW(missing_path, missing);
    lstrcpyW(pdb_path, tmp);
    lstrcatW(pdb_path, L"r2_tdh_b_probe.pdb");
    f = CreateFileW(pdb_path, GENERIC_WRITE, 0, NULL, CREATE_ALWAYS, 0, NULL);
    if (f != INVALID_HANDLE_VALUE) {
        DWORD written;
        WriteFile(f, "x", 1, &written, NULL);
        CloseHandle(f);
    }

    rc = popen_(&h);
    printf("TdhOpenDecodingHandle: for parameters -> status %lu\n", (unsigned long)rc);

    memset(ctx, 0, sizeof ctx);
    ctx[0].ParameterValue = (ULONGLONG)(ULONG_PTR)missing_path;
    ctx[0].ParameterType = 0;
    ctx[1].ParameterType = 5;
    rc = pset(h, ctx);
    printf("TdhSetDecodingParameter: wpp tmf file, missing file -> status %lu\n", (unsigned long)rc);

    memset(ctx, 0, sizeof ctx);
    ctx[0].ParameterValue = (ULONGLONG)(ULONG_PTR)missing_path;
    ctx[0].ParameterType = 1;
    ctx[1].ParameterType = 5;
    rc = pset(h, ctx);
    printf("TdhSetDecodingParameter: wpp search path, missing directory -> status %lu\n", (unsigned long)rc);

    memset(ctx, 0, sizeof ctx);
    ctx[0].ParameterValue = (ULONGLONG)(ULONG_PTR)missing_path;
    ctx[0].ParameterType = 4;
    ctx[1].ParameterType = 5;
    rc = pset(h, ctx);
    printf("TdhSetDecodingParameter: pdb path, missing file -> status %lu\n", (unsigned long)rc);

    memset(ctx, 0, sizeof ctx);
    ctx[0].ParameterValue = (ULONGLONG)(ULONG_PTR)pdb_path;
    ctx[0].ParameterType = 4;
    ctx[1].ParameterType = 5;
    rc = pset(h, ctx);
    printf("TdhSetDecodingParameter: pdb path, existing file -> status %lu\n", (unsigned long)rc);

    rc = pclose_(h);
    printf("TdhCloseDecodingHandle: after parameters -> status %lu\n", (unsigned long)rc);

    DeleteFileW(pdb_path);
}

int main(void)
{
    HMODULE lib;

    setvbuf(stdout, NULL, _IONBF, 0);
    lib = LoadLibraryA("tdh.dll");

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
    if (!pgei || !pgps || !pgp || !pgemi || !popen_ || !pset || !pclose_ || !pfmt) {
        printf("tdh: functions missing\n");
        if (lib) FreeLibrary(lib);
        return 0;
    }

    probe_integers();
    probe_blobs();
    probe_pointers();
    probe_strings();
    probe_counted();
    probe_times();
    probe_sids();
    probe_arguments();
    probe_parameters();

    FreeLibrary(lib);
    return 0;
}
