/* SPDX-License-Identifier: LGPL-2.1-or-later */
/*
 * Behavior test for the wevtapi group: bookmarks, log info, publisher and
 * channel enumeration, publisher metadata, object arrays and message text.
 * Only results that are the same on every computer are printed.
 */

#include <windows.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <wchar.h>

/* Constants and types from the Microsoft documentation of winevt.h */
typedef void *EVT_HANDLE;

typedef struct {
    union {
        BOOL BooleanVal;
        INT64 Int64Val;
        UINT64 UInt64Val;
        LPCWSTR StringVal;
        EVT_HANDLE EvtHandleVal;
    };
    DWORD Count;
    DWORD Type;
} TE_VARIANT;

enum {
    VT_Null = 0, VT_String = 1, VT_AnsiString = 2, VT_SByte = 3, VT_Byte = 4,
    VT_Int16 = 5, VT_UInt16 = 6, VT_Int32 = 7, VT_UInt32 = 8, VT_Int64 = 9,
    VT_UInt64 = 10, VT_Single = 11, VT_Double = 12, VT_Boolean = 13,
    VT_Binary = 14, VT_Guid = 15, VT_SizeT = 16, VT_FileTime = 17,
    VT_SysTime = 18, VT_Sid = 19, VT_HexInt32 = 20, VT_HexInt64 = 21,
    VT_EvtHandle = 32, VT_EvtXml = 35
};

#define RENDER_VALUES 0
#define RENDER_XML 1
#define RENDER_BOOKMARK 2
#define OPEN_CHANNEL_PATH 1
#define QUERY_CHANNEL_PATH 1
#define QUERY_FORWARD 0x100

typedef EVT_HANDLE (WINAPI *PFN_EvtOpenLog)(EVT_HANDLE, LPCWSTR, DWORD);
typedef EVT_HANDLE (WINAPI *PFN_EvtQuery)(EVT_HANDLE, LPCWSTR, LPCWSTR, DWORD);
typedef BOOL (WINAPI *PFN_EvtNext)(EVT_HANDLE, DWORD, EVT_HANDLE *, DWORD, DWORD, DWORD *);
typedef BOOL (WINAPI *PFN_EvtClose)(EVT_HANDLE);
typedef EVT_HANDLE (WINAPI *PFN_EvtCreateBookmark)(LPCWSTR);
typedef BOOL (WINAPI *PFN_EvtUpdateBookmark)(EVT_HANDLE, EVT_HANDLE);
typedef BOOL (WINAPI *PFN_EvtRender)(EVT_HANDLE, EVT_HANDLE, DWORD, DWORD, void *, DWORD *, DWORD *);
typedef BOOL (WINAPI *PFN_EvtGetLogInfo)(EVT_HANDLE, DWORD, DWORD, TE_VARIANT *, DWORD *);
typedef EVT_HANDLE (WINAPI *PFN_EvtOpenPublisherEnum)(EVT_HANDLE, DWORD);
typedef BOOL (WINAPI *PFN_EvtNextPublisherId)(EVT_HANDLE, DWORD, LPWSTR, DWORD *);
typedef EVT_HANDLE (WINAPI *PFN_EvtOpenPublisherMetadata)(EVT_HANDLE, LPCWSTR, LPCWSTR, LCID, DWORD);
typedef BOOL (WINAPI *PFN_EvtGetPublisherMetadataProperty)(EVT_HANDLE, DWORD, DWORD, DWORD, TE_VARIANT *, DWORD *);
typedef BOOL (WINAPI *PFN_EvtGetObjectArraySize)(EVT_HANDLE, DWORD *);
typedef BOOL (WINAPI *PFN_EvtGetObjectArrayProperty)(EVT_HANDLE, DWORD, DWORD, DWORD, DWORD, TE_VARIANT *, DWORD *);
typedef DWORD (WINAPI *PFN_EvtFormatMessage)(EVT_HANDLE, EVT_HANDLE, DWORD, DWORD, TE_VARIANT *, DWORD, DWORD, LPWSTR, DWORD *);
typedef EVT_HANDLE (WINAPI *PFN_EvtOpenChannelEnum)(EVT_HANDLE, DWORD);
typedef BOOL (WINAPI *PFN_EvtNextChannelPath)(EVT_HANDLE, DWORD, LPWSTR, DWORD *);

static HMODULE wevt;
static PFN_EvtOpenLog p_EvtOpenLog;
static PFN_EvtQuery p_EvtQuery;
static PFN_EvtNext p_EvtNext;
static PFN_EvtClose p_EvtClose;
static PFN_EvtCreateBookmark p_EvtCreateBookmark;
static PFN_EvtUpdateBookmark p_EvtUpdateBookmark;
static PFN_EvtRender p_EvtRender;
static PFN_EvtGetLogInfo p_EvtGetLogInfo;
static PFN_EvtOpenPublisherEnum p_EvtOpenPublisherEnum;
static PFN_EvtNextPublisherId p_EvtNextPublisherId;
static PFN_EvtOpenPublisherMetadata p_EvtOpenPublisherMetadata;
static PFN_EvtGetPublisherMetadataProperty p_EvtGetPublisherMetadataProperty;
static PFN_EvtGetObjectArraySize p_EvtGetObjectArraySize;
static PFN_EvtGetObjectArrayProperty p_EvtGetObjectArrayProperty;
static PFN_EvtFormatMessage p_EvtFormatMessage;
static PFN_EvtOpenChannelEnum p_EvtOpenChannelEnum;
static PFN_EvtNextChannelPath p_EvtNextChannelPath;

/* Publisher chosen at start: first one with an array of channel references. */
static WCHAR pub_id[512];
static int have_pub;

/* Buffer for variant results; aligned for the largest member. */
static union {
    TE_VARIANT v;
    unsigned long long align;
    unsigned char raw[4096];
} vb;

static WCHAR fbuf[2048];

/* Set to 1 when the test must not call the function named in GAP_LEFT. */
static int skip(const char *name)
{
    char a[4000], b[200];
    if (!GetEnvironmentVariableA("GAP_LEFT", a, sizeof(a))) return 0;
    sprintf(b, ",%s,", name);
    return strstr(a, b) != NULL;
}

#define CAN(name, ptr) ((ptr) != NULL && !skip(name))

static void load_fn(void **slot, const char *name, int report)
{
    *slot = (void *)GetProcAddress(wevt, name);
    if (!*slot && report) printf("%s: missing\n", name);
}

static void put_w(const WCHAR *s)
{
    if (!s) { printf("NULL"); return; }
    printf("\"");
    for (; *s; s++) putchar((*s >= 32 && *s < 127) ? (char)*s : '?');
    printf("\"");
}

static const char *vt_name(DWORD t)
{
    static char other[32];
    switch (t & ~128u) {
    case VT_Null: return "null type";
    case VT_String: return "string";
    case VT_AnsiString: return "ansi string";
    case VT_SByte: return "int8";
    case VT_Byte: return "uint8";
    case VT_Int16: return "int16";
    case VT_UInt16: return "uint16";
    case VT_Int32: return "int32";
    case VT_UInt32: return "uint32";
    case VT_Int64: return "int64";
    case VT_UInt64: return "uint64";
    case VT_Single: return "float";
    case VT_Double: return "double";
    case VT_Boolean: return "boolean";
    case VT_Binary: return "binary";
    case VT_Guid: return "guid";
    case VT_SizeT: return "size_t";
    case VT_FileTime: return "filetime";
    case VT_SysTime: return "systime";
    case VT_Sid: return "sid";
    case VT_HexInt32: return "hex int32";
    case VT_HexInt64: return "hex int64";
    case VT_EvtHandle: return "handle";
    case VT_EvtXml: return "xml";
    default:
        sprintf(other, "type %lu", (unsigned long)t);
        return other;
    }
}

/* One printed result line: "NAME: what -> TRUE" or "NAME: what -> FALSE, error N". */
static void report(const char *name, const char *what, BOOL ok, DWORD err)
{
    printf("%s: %s -> ", name, what);
    if (ok) printf("TRUE\n");
    else printf("FALSE, error %lu\n", (unsigned long)err);
}

static void closeh(EVT_HANDLE h)
{
    if (h && p_EvtClose) p_EvtClose(h);
}

/* Result signatures: a loop prints the first input of each distinct result. */
#define NOTYPE 0xffffffffUL
#define NOEXTRA 0x7fffffff
#define MAXSIG 64

struct sig {
    int ok;
    DWORD err;
    DWORD type;
    int nz;
    int extra;
    DWORD first;
    int count;
};

struct sigset {
    struct sig s[MAXSIG];
    int n;
};

static void sig_add(struct sigset *t, int ok, DWORD err, DWORD type, int nz, int extra, DWORD first)
{
    int i;
    if (ok) err = 0;
    for (i = 0; i < t->n; i++) {
        struct sig *s = &t->s[i];
        if (s->ok == ok && s->err == err && s->type == type && s->nz == nz && s->extra == extra) {
            s->count++;
            return;
        }
    }
    if (t->n < MAXSIG) {
        t->s[t->n].ok = ok;
        t->s[t->n].err = err;
        t->s[t->n].type = type;
        t->s[t->n].nz = nz;
        t->s[t->n].extra = extra;
        t->s[t->n].first = first;
        t->s[t->n].count = 1;
        t->n++;
    }
}

static void sig_print(const char *name, const char *label, const struct sigset *t)
{
    int i;
    for (i = 0; i < t->n; i++) {
        const struct sig *s = &t->s[i];
        printf("%s: %s %lu: ", name, label, (unsigned long)s->first);
        if (s->ok) printf("TRUE");
        else printf("FALSE, error %lu", (unsigned long)s->err);
        if (s->type != NOTYPE) printf(", %s", vt_name(s->type));
        if (s->nz == 0 || s->nz == 1) printf(", %s", s->nz ? "nonzero" : "zero");
        if (s->extra != NOEXTRA) printf(", extra %d", s->extra);
        printf(" (%d values)\n", s->count);
    }
}

/* Handles used by several tests: skipped or unavailable gives NULL. */
static EVT_HANDLE make_bm(LPCWSTR xml)
{
    if (skip("EvtCreateBookmark") || !p_EvtCreateBookmark) return NULL;
    return p_EvtCreateBookmark(xml);
}

static EVT_HANDLE get_event(void)
{
    EVT_HANDLE q, ev = NULL;
    DWORD ret = 0;
    if (!p_EvtQuery || !p_EvtNext) return NULL;
    q = p_EvtQuery(NULL, L"Application", L"*", OPEN_CHANNEL_PATH | QUERY_FORWARD);
    if (!q) return NULL;
    if (!p_EvtNext(q, 1, &ev, 5000, 0, &ret) || ret != 1) ev = NULL;
    closeh(q);
    return ev;
}

static EVT_HANDLE get_pm(void)
{
    if (!have_pub || skip("EvtOpenPublisherMetadata") || !p_EvtOpenPublisherMetadata) return NULL;
    return p_EvtOpenPublisherMetadata(NULL, pub_id, NULL, 0, 0);
}

/* Finds an array property of the metadata with at least one item. */
static int get_array(EVT_HANDLE pm, EVT_HANDLE *arr, DWORD *size)
{
    DWORD prop, used;
    if (!pm || !p_EvtGetPublisherMetadataProperty || !p_EvtGetObjectArraySize) return 0;
    if (skip("EvtGetPublisherMetadataProperty") || skip("EvtGetObjectArraySize")) return 0;
    for (prop = 0; prop <= 40; prop++) {
        memset(&vb, 0, sizeof(vb));
        used = 0;
        if (!p_EvtGetPublisherMetadataProperty(pm, prop, 0, sizeof(vb), &vb.v, &used)) continue;
        if (vb.v.Type != VT_EvtHandle) continue;
        if (!vb.v.EvtHandleVal) continue;
        if (!p_EvtGetObjectArraySize(vb.v.EvtHandleVal, size) || *size == 0) {
            closeh(vb.v.EvtHandleVal);
            continue;
        }
        *arr = vb.v.EvtHandleVal;
        return 1;
    }
    return 0;
}

/* Picks the publisher used by the metadata tests. */
static void find_publisher(void)
{
    EVT_HANDLE e;
    WCHAR cur[512], first[512];
    DWORD used = 0, n = 0, size = 0;
    int have_first = 0;
    EVT_HANDLE arr = NULL;

    have_pub = 0;
    if (skip("EvtOpenPublisherEnum") || skip("EvtNextPublisherId") || !p_EvtOpenPublisherEnum || !p_EvtNextPublisherId)
        return;
    e = p_EvtOpenPublisherEnum(NULL, 0);
    if (!e) return;
    while (n < 20 && p_EvtNextPublisherId(e, 512, cur, &used)) {
        EVT_HANDLE pm;
        n++;
        if (!have_first) { wcscpy(first, cur); have_first = 1; }
        pm = (skip("EvtOpenPublisherMetadata") || !p_EvtOpenPublisherMetadata) ? NULL
            : p_EvtOpenPublisherMetadata(NULL, cur, NULL, 0, 0);
        if (pm && get_array(pm, &arr, &size)) {
            wcscpy(pub_id, cur);
            have_pub = 1;
            closeh(arr);
            closeh(pm);
            break;
        }
        closeh(pm);
    }
    if (!have_pub && have_first) {
        wcscpy(pub_id, first);
        have_pub = 1;
    }
    closeh(e);
}

/* ---- EvtCreateBookmark ---- */

struct xcase {
    const char *desc;
    const WCHAR *xml;
};

static const struct xcase bm_cases[] = {
    { "NULL", NULL },
    { "valid", L"<BookmarkList><Bookmark Channel='Application' RecordId='1' IsCurrent='true'/></BookmarkList>" },
    { "empty string", L"" },
    { "empty list", L"<BookmarkList/>" },
    { "unclosed root", L"<BookmarkList>" },
    { "wrong root", L"<Foo/>" },
    { "plain text", L"not xml" },
    { "no RecordId", L"<BookmarkList><Bookmark Channel='Application'/></BookmarkList>" },
    { "RecordId not a number", L"<BookmarkList><Bookmark Channel='Application' RecordId='abc' IsCurrent='true'/></BookmarkList>" },
    { "RecordId 0", L"<BookmarkList><Bookmark Channel='Application' RecordId='0' IsCurrent='true'/></BookmarkList>" },
    { "RecordId max", L"<BookmarkList><Bookmark Channel='Application' RecordId='18446744073709551615' IsCurrent='true'/></BookmarkList>" },
    { "RecordId negative", L"<BookmarkList><Bookmark Channel='Application' RecordId='-1' IsCurrent='true'/></BookmarkList>" },
    { "IsCurrent false", L"<BookmarkList><Bookmark Channel='Application' RecordId='1' IsCurrent='false'/></BookmarkList>" },
    { "no Channel", L"<BookmarkList><Bookmark RecordId='1' IsCurrent='true'/></BookmarkList>" },
    { "unknown channel", L"<BookmarkList><Bookmark Channel='NisseGapNoSuchChannel' RecordId='1' IsCurrent='true'/></BookmarkList>" },
    { "two channels", L"<BookmarkList><Bookmark Channel='Application' RecordId='1' IsCurrent='true'/><Bookmark Channel='System' RecordId='2' IsCurrent='false'/></BookmarkList>" },
    { "double quotes", L"<BookmarkList><Bookmark Channel=\"Application\" RecordId=\"1\" IsCurrent=\"true\"/></BookmarkList>" },
    { "missing end tag", L"<BookmarkList><Bookmark Channel='Application' RecordId='1' IsCurrent='true'/>" },
};

static void test_create_bookmark(void)
{
    size_t i;
    if (!CAN("EvtCreateBookmark", p_EvtCreateBookmark)) return;
    for (i = 0; i < sizeof(bm_cases) / sizeof(bm_cases[0]); i++) {
        EVT_HANDLE h;
        SetLastError(0xdeadbeef);
        h = p_EvtCreateBookmark(bm_cases[i].xml);
        printf("EvtCreateBookmark: %s ", bm_cases[i].desc);
        put_w(bm_cases[i].xml);
        if (h) printf(" -> valid handle\n");
        else printf(" -> NULL, error %lu\n", (unsigned long)GetLastError());
        closeh(h);
    }
}

/* Rendered text of a bookmark, or NULL. Needs the size call first. */
static WCHAR *render_bm(EVT_HANDLE bm)
{
    DWORD used = 0, pc = 0;
    WCHAR *text;
    if (!bm || skip("EvtRender") || !p_EvtRender) return NULL;
    p_EvtRender(NULL, bm, RENDER_BOOKMARK, 0, NULL, &used, &pc);
    if (used == 0) return NULL;
    text = malloc(used + sizeof(WCHAR));
    if (!text) return NULL;
    if (!p_EvtRender(NULL, bm, RENDER_BOOKMARK, used, text, &used, &pc)) {
        free(text);
        return NULL;
    }
    return text;
}

static void upd(const char *what, EVT_HANDLE bm, EVT_HANDLE ev)
{
    BOOL ok;
    SetLastError(0xdeadbeef);
    ok = p_EvtUpdateBookmark(bm, ev);
    report("EvtUpdateBookmark", what, ok, GetLastError());
}

static void test_update_bookmark(void)
{
    EVT_HANDLE bm_new, bm_xml, ev;
    WCHAR *text;
    if (!CAN("EvtUpdateBookmark", p_EvtUpdateBookmark)) return;

    bm_new = make_bm(NULL);
    bm_xml = make_bm(L"<BookmarkList><Bookmark Channel='Application' RecordId='1' IsCurrent='true'/></BookmarkList>");
    ev = get_event();
    printf("EvtUpdateBookmark: event from the Application log: %s\n", ev ? "obtained" : "not obtained");

    upd("NULL bookmark, NULL event", NULL, NULL);
    if (bm_new) upd("new bookmark, NULL event", bm_new, NULL);
    if (bm_xml) upd("bookmark from XML, NULL event", bm_xml, NULL);
    if (bm_new && ev) {
        upd("new bookmark, event", bm_new, ev);
        text = render_bm(bm_new);
        if (text) {
            printf("EvtUpdateBookmark: rendered after update names Application: %s\n",
                   wcsstr(text, L"Application") ? "yes" : "no");
            printf("EvtUpdateBookmark: rendered after update has RecordId: %s\n",
                   wcsstr(text, L"RecordId") ? "yes" : "no");
            free(text);
        }
    }
    if (bm_xml && ev) upd("bookmark from XML, event", bm_xml, ev);

    closeh(ev);
    closeh(bm_new);
    closeh(bm_xml);
}

/* ---- EvtRender for bookmarks ---- */

static void test_render_bookmark(void)
{
    EVT_HANDLE bm_new, bm_xml;
    DWORD used = 0, pc = 0, flags, sz;
    struct sigset sigs;
    WCHAR *text;
    BOOL ok;
    if (!CAN("EvtRender", p_EvtRender)) return;

    bm_new = make_bm(NULL);
    if (!bm_new) goto done_new;

    memset(&sigs, 0, sizeof(sigs));
    for (flags = 0; flags <= 9; flags++) {
        used = 0;
        pc = 99;
        SetLastError(0xdeadbeef);
        ok = p_EvtRender(NULL, bm_new, flags, sizeof(fbuf), fbuf, &used, &pc);
        sig_add(&sigs, ok, ok ? 0 : GetLastError(), NOTYPE, -1, NOEXTRA, flags);
    }
    sig_print("EvtRender", "flags", &sigs);

    used = 0;
    pc = 99;
    SetLastError(0xdeadbeef);
    ok = p_EvtRender(NULL, bm_new, RENDER_BOOKMARK, 0, NULL, &used, &pc);
    printf("EvtRender: new bookmark, size 0, NULL buffer -> %s", ok ? "TRUE" : "FALSE");
    if (!ok) printf(", error %lu", (unsigned long)GetLastError());
    printf(", used is nonzero: %s, property count %lu\n", used ? "yes" : "no", (unsigned long)pc);
    sz = used;

    if (sz && sz <= sizeof(fbuf)) {
        pc = 99;
        SetLastError(0xdeadbeef);
        ok = p_EvtRender(NULL, bm_new, RENDER_BOOKMARK, sz - sizeof(WCHAR), fbuf, &used, &pc);
        printf("EvtRender: new bookmark, one character short -> %s", ok ? "TRUE" : "FALSE");
        if (!ok) printf(", error %lu, used equals size: %s", (unsigned long)GetLastError(), used == sz ? "yes" : "no");
        printf("\n");

        pc = 99;
        SetLastError(0xdeadbeef);
        ok = p_EvtRender(NULL, bm_new, RENDER_BOOKMARK, sz, fbuf, &used, &pc);
        printf("EvtRender: new bookmark, exact size -> %s, property count %lu, text: ",
               ok ? "TRUE" : "FALSE", (unsigned long)pc);
        if (ok) put_w(fbuf);
        printf("\n");
    }

    closeh(bm_new);
    bm_new = NULL;
done_new:

    bm_xml = make_bm(L"<BookmarkList><Bookmark Channel='Application' RecordId='1' IsCurrent='true'/></BookmarkList>");
    if (bm_xml) {
        used = 0;
        text = render_bm(bm_xml);
        printf("EvtRender: bookmark from XML, rendered text: ");
        put_w(text);
        printf("\n");
        free(text);
    }

    memset(&sigs, 0, sizeof(sigs));
    if (bm_xml) {
        SetLastError(0xdeadbeef);
        ok = p_EvtRender(NULL, NULL, RENDER_BOOKMARK, sizeof(fbuf), fbuf, &used, &pc);
        report("EvtRender", "NULL fragment, bookmark flag", ok, GetLastError());
        SetLastError(0xdeadbeef);
        ok = p_EvtRender(NULL, bm_xml, RENDER_XML, sizeof(fbuf), fbuf, &used, &pc);
        report("EvtRender", "bookmark as event, XML flag", ok, GetLastError());
        SetLastError(0xdeadbeef);
        ok = p_EvtRender(NULL, bm_xml, RENDER_VALUES, sizeof(fbuf), fbuf, &used, &pc);
        report("EvtRender", "bookmark as event, values flag, NULL context", ok, GetLastError());
    }

    closeh(bm_xml);
}

/* ---- EvtGetLogInfo ---- */

static void test_log_info(void)
{
    EVT_HANDLE log = NULL;
    struct sigset sigs;
    DWORD prop, size, used;
    BOOL ok;
    if (!CAN("EvtGetLogInfo", p_EvtGetLogInfo)) return;

    if (p_EvtOpenLog) log = p_EvtOpenLog(NULL, L"Application", OPEN_CHANNEL_PATH);

    memset(&sigs, 0, sizeof(sigs));
    for (prop = 0; prop <= 11; prop++) {
        memset(&vb, 0, sizeof(vb));
        used = 0;
        SetLastError(0xdeadbeef);
        ok = p_EvtGetLogInfo(log, prop, sizeof(vb), &vb.v, &used);
        if (ok)
            sig_add(&sigs, 1, 0, vb.v.Type, vb.v.UInt64Val != 0, NOEXTRA, prop);
        else
            sig_add(&sigs, 0, GetLastError(), NOTYPE, -1, NOEXTRA, prop);
    }
    sig_print("EvtGetLogInfo", "property", &sigs);

    memset(&vb, 0, sizeof(vb));
    used = 0;
    SetLastError(0xdeadbeef);
    ok = p_EvtGetLogInfo(NULL, 0, sizeof(vb), &vb.v, &used);
    report("EvtGetLogInfo", "NULL log handle, property 0", ok, GetLastError());

    memset(&sigs, 0, sizeof(sigs));
    for (size = 0; size <= 24; size++) {
        memset(&vb, 0, sizeof(vb));
        used = 0;
        SetLastError(0xdeadbeef);
        ok = p_EvtGetLogInfo(log, 0, size, &vb.v, &used);
        sig_add(&sigs, ok, ok ? 0 : GetLastError(), NOTYPE, -1, NOEXTRA, size);
    }
    sig_print("EvtGetLogInfo", "buffer size", &sigs);

    closeh(log);
}

/* ---- publisher enumeration ---- */

static void test_open_publisher_enum(void)
{
    EVT_HANDLE e;
    struct sigset sigs;
    DWORD flags;
    BOOL ok;
    if (!CAN("EvtOpenPublisherEnum", p_EvtOpenPublisherEnum)) return;

    e = p_EvtOpenPublisherEnum(NULL, 0);
    printf("EvtOpenPublisherEnum: NULL session, flags 0 -> %s\n", e ? "valid handle" : "NULL");
    closeh(e);

    memset(&sigs, 0, sizeof(sigs));
    for (flags = 1; flags <= 8; flags++) {
        SetLastError(0xdeadbeef);
        e = p_EvtOpenPublisherEnum(NULL, flags);
        ok = e != NULL;
        sig_add(&sigs, ok, ok ? 0 : GetLastError(), NOTYPE, -1, NOEXTRA, flags);
        closeh(e);
    }
    sig_print("EvtOpenPublisherEnum", "flags", &sigs);
    (void)ok;
}

static EVT_HANDLE open_pub_enum(void)
{
    if (skip("EvtOpenPublisherEnum") || !p_EvtOpenPublisherEnum) return NULL;
    return p_EvtOpenPublisherEnum(NULL, 0);
}

static void test_next_publisher(void)
{
    EVT_HANDLE e;
    WCHAR first[512], buf[512];
    DWORD used = 0, len, n = 0;
    BOOL ok;
    if (!CAN("EvtNextPublisherId", p_EvtNextPublisherId)) return;

    SetLastError(0xdeadbeef);
    ok = p_EvtNextPublisherId(NULL, 512, buf, &used);
    report("EvtNextPublisherId", "NULL enumerator", ok, GetLastError());

    e = open_pub_enum();
    if (!e) return;
    ok = p_EvtNextPublisherId(e, 512, first, &used);
    if (!ok) {
        report("EvtNextPublisherId", "first id", ok, GetLastError());
        closeh(e);
        return;
    }
    len = (DWORD)wcslen(first);
    printf("EvtNextPublisherId: first id nonempty: %s, used equals length plus one: %s\n",
           len ? "yes" : "no", used == len + 1 ? "yes" : "no");

    while (n < 5000 && p_EvtNextPublisherId(e, 512, buf, &used)) {
        if (wcslen(buf) == 0) break;
        n++;
    }
    SetLastError(0xdeadbeef);
    ok = p_EvtNextPublisherId(e, 512, buf, &used);
    report("EvtNextPublisherId", "after the last id", ok, GetLastError());
    closeh(e);

    e = open_pub_enum();
    if (!e) return;
    ok = p_EvtNextPublisherId(e, 0, NULL, &used);
    printf("EvtNextPublisherId: size 0, NULL buffer -> %s", ok ? "TRUE" : "FALSE");
    if (!ok) printf(", error %lu, used equals length plus one: %s",
                    (unsigned long)GetLastError(), used == len + 1 ? "yes" : "no");
    printf("\n");
    closeh(e);

    e = open_pub_enum();
    if (!e) return;
    SetLastError(0xdeadbeef);
    ok = p_EvtNextPublisherId(e, len, buf, &used);
    printf("EvtNextPublisherId: size equal to length (one short) -> %s", ok ? "TRUE" : "FALSE");
    if (!ok) printf(", error %lu, used equals length plus one: %s",
                    (unsigned long)GetLastError(), used == len + 1 ? "yes" : "no");
    printf("\n");
    closeh(e);

    e = open_pub_enum();
    if (!e) return;
    ok = p_EvtNextPublisherId(e, len + 1, buf, &used);
    printf("EvtNextPublisherId: size length plus one -> %s", ok ? "TRUE" : "FALSE");
    if (ok) printf(", same first id: %s", wcscmp(buf, first) == 0 ? "yes" : "no");
    printf("\n");
    closeh(e);

    e = open_pub_enum();
    if (!e) return;
    ok = p_EvtNextPublisherId(e, 1, buf, &used);
    printf("EvtNextPublisherId: size 1 first call -> %s\n", ok ? "TRUE" : "FALSE");
    ok = p_EvtNextPublisherId(e, 512, buf, &used);
    printf("EvtNextPublisherId: call after a failed small call -> %s, same first id: %s\n",
           ok ? "TRUE" : "FALSE", wcscmp(buf, first) == 0 ? "yes" : "no");
    closeh(e);
}

/* ---- publisher metadata ---- */

static void test_open_publisher_metadata(void)
{
    EVT_HANDLE h;
    HANDLE tf;
    char tmp[MAX_PATH], path[MAX_PATH + 64];
    WCHAR wpath[MAX_PATH];
    DWORD tl;
    int i;
    struct xcase_pm { const char *desc; LPCWSTR id; LPCWSTR file; LCID loc; DWORD flags; } cases[] = {
        { "registered publisher, NULL log", NULL, NULL, 0, 0 },
        { "NULL publisher", NULL, NULL, 0, 0 },
        { "empty publisher", L"", NULL, 0, 0 },
        { "unknown publisher", L"NisseGapNoSuchPublisher", NULL, 0, 0 },
        { "chosen publisher, locale 0", NULL, NULL, 0, 0 },
        { "chosen publisher, locale 1033", NULL, NULL, 1033, 0 },
        { "chosen publisher, locale 1", NULL, NULL, 1, 0 },
        { "chosen publisher, flags 1", NULL, NULL, 0, 1 },
        { "chosen publisher, flags 0x80000000", NULL, NULL, 0, 0x80000000UL },
        { "chosen publisher, missing log file", NULL, L"C:\\NisseGapNoSuchDir\\gap.evtx", 0, 0 },
        { "unknown publisher, missing log file", L"NisseGapNoSuchPublisher", L"C:\\NisseGapNoSuchDir\\gap.evtx", 0, 0 },
        { "chosen publisher, empty log file", NULL, NULL, 0, 0 },
    };
    if (!CAN("EvtOpenPublisherMetadata", p_EvtOpenPublisherMetadata)) return;

    cases[0].id = pub_id;
    cases[1].id = NULL;
    cases[2].id = L"";
    cases[3].id = L"NisseGapNoSuchPublisher";
    cases[4].id = pub_id;
    cases[5].id = pub_id;
    cases[6].id = pub_id;
    cases[7].id = pub_id;
    cases[8].id = pub_id;
    cases[9].id = pub_id;
    cases[10].id = L"NisseGapNoSuchPublisher";

    /* An empty file with the .evtx extension, removed at the end. */
    tl = GetTempPathA(sizeof(tmp), tmp);
    if (tl && tl < sizeof(tmp) - 32) {
        sprintf(path, "%sr3_evt_empty_%lu.evtx", tmp, (unsigned long)GetCurrentProcessId());
        tf = CreateFileA(path, GENERIC_WRITE, 0, NULL, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, NULL);
        if (tf != INVALID_HANDLE_VALUE) CloseHandle(tf);
        MultiByteToWideChar(CP_ACP, 0, path, -1, wpath, MAX_PATH);
        cases[11].file = wpath;
    }

    for (i = 0; i < (int)(sizeof(cases) / sizeof(cases[0])); i++) {
        if (!cases[i].file && i == 11) continue;
        SetLastError(0xdeadbeef);
        h = p_EvtOpenPublisherMetadata(NULL, cases[i].id, cases[i].file, cases[i].loc, cases[i].flags);
        printf("EvtOpenPublisherMetadata: %s -> ", cases[i].desc);
        if (h) printf("valid handle\n");
        else printf("NULL, error %lu\n", (unsigned long)GetLastError());
        closeh(h);
    }

    if (tl && tl < sizeof(tmp) - 32) DeleteFileA(path);
}

static void test_publisher_property(void)
{
    EVT_HANDLE pm;
    struct sigset sigs;
    DWORD prop, used, flags, size;
    BOOL ok;
    if (!CAN("EvtGetPublisherMetadataProperty", p_EvtGetPublisherMetadataProperty)) return;
    pm = get_pm();
    if (!pm) return;

    memset(&sigs, 0, sizeof(sigs));
    for (prop = 0; prop <= 40; prop++) {
        memset(&vb, 0, sizeof(vb));
        used = 0;
        SetLastError(0xdeadbeef);
        ok = p_EvtGetPublisherMetadataProperty(pm, prop, 0, sizeof(vb), &vb.v, &used);
        if (ok)
            sig_add(&sigs, 1, 0, vb.v.Type, vb.v.UInt64Val != 0, NOEXTRA, prop);
        else
            sig_add(&sigs, 0, GetLastError(), NOTYPE, -1, NOEXTRA, prop);
        if (ok && vb.v.Type == VT_EvtHandle && vb.v.EvtHandleVal) closeh(vb.v.EvtHandleVal);
    }
    sig_print("EvtGetPublisherMetadataProperty", "property", &sigs);

    memset(&sigs, 0, sizeof(sigs));
    for (flags = 0; flags <= 3; flags++) {
        memset(&vb, 0, sizeof(vb));
        used = 0;
        SetLastError(0xdeadbeef);
        ok = p_EvtGetPublisherMetadataProperty(pm, 0, flags, sizeof(vb), &vb.v, &used);
        sig_add(&sigs, ok, ok ? 0 : GetLastError(), ok ? vb.v.Type : NOTYPE, -1, NOEXTRA, flags);
    }
    sig_print("EvtGetPublisherMetadataProperty", "flags", &sigs);

    SetLastError(0xdeadbeef);
    ok = p_EvtGetPublisherMetadataProperty(NULL, 0, 0, sizeof(vb), &vb.v, &used);
    report("EvtGetPublisherMetadataProperty", "NULL metadata handle, property 0", ok, GetLastError());

    /* Buffer sizes for property 0 */
    memset(&vb, 0, sizeof(vb));
    used = 0;
    SetLastError(0xdeadbeef);
    ok = p_EvtGetPublisherMetadataProperty(pm, 0, 0, 0, NULL, &used);
    size = used;
    printf("EvtGetPublisherMetadataProperty: property 0, size 0 and NULL buffer -> %s", ok ? "TRUE" : "FALSE");
    if (!ok) printf(", error %lu, used nonzero: %s", (unsigned long)GetLastError(), used ? "yes" : "no");
    printf("\n");
    if (size) {
        memset(&vb, 0, sizeof(vb));
        SetLastError(0xdeadbeef);
        ok = p_EvtGetPublisherMetadataProperty(pm, 0, 0, size - 1, &vb.v, &used);
        printf("EvtGetPublisherMetadataProperty: property 0, one byte short -> %s", ok ? "TRUE" : "FALSE");
        if (!ok) printf(", error %lu, used equals exact size: %s", (unsigned long)GetLastError(), used == size ? "yes" : "no");
        printf("\n");
        memset(&vb, 0, sizeof(vb));
        SetLastError(0xdeadbeef);
        ok = p_EvtGetPublisherMetadataProperty(pm, 0, 0, size, &vb.v, &used);
        printf("EvtGetPublisherMetadataProperty: property 0, exact size -> %s, type %s\n",
               ok ? "TRUE" : "FALSE", ok ? vt_name(vb.v.Type) : "none");
    }

    closeh(pm);
}

/* ---- object arrays ---- */

static void test_object_array(void)
{
    EVT_HANDLE pm, arr = NULL;
    DWORD size = 0, prop, used, flags;
    struct sigset sigs;
    BOOL ok;
    if (!CAN("EvtGetObjectArraySize", p_EvtGetObjectArraySize)) return;
    pm = get_pm();
    if (!pm) return;
    if (!get_array(pm, &arr, &size)) {
        closeh(pm);
        return;
    }

    SetLastError(0xdeadbeef);
    ok = p_EvtGetObjectArraySize(NULL, &used);
    report("EvtGetObjectArraySize", "NULL array", ok, GetLastError());
    ok = p_EvtGetObjectArraySize(arr, &used);
    printf("EvtGetObjectArraySize: array with items -> %s, size nonzero: %s\n",
           ok ? "TRUE" : "FALSE", used ? "yes" : "no");

    memset(&sigs, 0, sizeof(sigs));
    for (prop = 0; prop <= 12; prop++) {
        memset(&vb, 0, sizeof(vb));
        used = 0;
        SetLastError(0xdeadbeef);
        ok = p_EvtGetObjectArrayProperty(arr, prop, 0, 0, sizeof(vb), &vb.v, &used);
        if (ok)
            sig_add(&sigs, 1, 0, vb.v.Type, vb.v.UInt64Val != 0, NOEXTRA, prop);
        else
            sig_add(&sigs, 0, GetLastError(), NOTYPE, -1, NOEXTRA, prop);
    }
    sig_print("EvtGetObjectArrayProperty", "property", &sigs);

    memset(&sigs, 0, sizeof(sigs));
    for (flags = 0; flags <= 2; flags++) {
        memset(&vb, 0, sizeof(vb));
        used = 0;
        SetLastError(0xdeadbeef);
        ok = p_EvtGetObjectArrayProperty(arr, 7, 0, flags, sizeof(vb), &vb.v, &used);
        sig_add(&sigs, ok, ok ? 0 : GetLastError(), NOTYPE, -1, NOEXTRA, flags);
    }
    sig_print("EvtGetObjectArrayProperty", "flags", &sigs);

    /* Index at the size, one below it; property 7 is a string for this array */
    memset(&vb, 0, sizeof(vb));
    used = 0;
    SetLastError(0xdeadbeef);
    ok = p_EvtGetObjectArrayProperty(arr, 7, size, 0, sizeof(vb), &vb.v, &used);
    printf("EvtGetObjectArrayProperty: property 7, index equal to array size -> %s", ok ? "TRUE" : "FALSE");
    if (!ok) printf(", error %lu", (unsigned long)GetLastError());
    printf("\n");
    memset(&vb, 0, sizeof(vb));
    SetLastError(0xdeadbeef);
    ok = p_EvtGetObjectArrayProperty(arr, 7, size - 1, 0, sizeof(vb), &vb.v, &used);
    printf("EvtGetObjectArrayProperty: property 7, index one below array size -> %s\n", ok ? "TRUE" : "FALSE");

    /* Buffer sizes for property 7 at index 0 */
    used = 0;
    SetLastError(0xdeadbeef);
    ok = p_EvtGetObjectArrayProperty(arr, 7, 0, 0, 0, NULL, &used);
    printf("EvtGetObjectArrayProperty: property 7, size 0 and NULL buffer -> %s", ok ? "TRUE" : "FALSE");
    if (!ok) printf(", error %lu, used nonzero: %s", (unsigned long)GetLastError(), used ? "yes" : "no");
    printf("\n");
    if (used) {
        DWORD need = used;
        memset(&vb, 0, sizeof(vb));
        SetLastError(0xdeadbeef);
        ok = p_EvtGetObjectArrayProperty(arr, 7, 0, 0, need - 1, &vb.v, &used);
        printf("EvtGetObjectArrayProperty: property 7, one byte short -> %s", ok ? "TRUE" : "FALSE");
        if (!ok) printf(", error %lu, used equals exact size: %s", (unsigned long)GetLastError(), used == need ? "yes" : "no");
        printf("\n");
    }

    SetLastError(0xdeadbeef);
    ok = p_EvtGetObjectArrayProperty(NULL, 0, 0, 0, sizeof(vb), &vb.v, &used);
    report("EvtGetObjectArrayProperty", "NULL array, property 0", ok, GetLastError());

    closeh(arr);
    closeh(pm);
}

/* ---- EvtFormatMessage ---- */

static void test_format_message(void)
{
    EVT_HANDLE pm;
    struct sigset sigs;
    DWORD flags, id, ret, used, found = 0xffffffffUL;
    if (!CAN("EvtFormatMessage", p_EvtFormatMessage)) return;
    pm = get_pm();
    if (!pm) return;

    memset(&sigs, 0, sizeof(sigs));
    for (flags = 0; flags <= 12; flags++) {
        SetLastError(0xdeadbeef);
        used = 0;
        ret = p_EvtFormatMessage(pm, NULL, 1, 0, NULL, flags, 2048, fbuf, &used);
        sig_add(&sigs, ret != 0, ret != 0 ? 0 : GetLastError(), NOTYPE, -1, NOEXTRA, flags);
    }
    sig_print("EvtFormatMessage", "flags", &sigs);

    memset(&sigs, 0, sizeof(sigs));
    for (id = 0; id <= 15; id++) {
        SetLastError(0xdeadbeef);
        used = 0;
        ret = p_EvtFormatMessage(pm, NULL, id, 0, NULL, 8, 2048, fbuf, &used);
        sig_add(&sigs, ret != 0, ret != 0 ? 0 : GetLastError(), NOTYPE, -1, NOEXTRA, id);
        if (ret != 0 && found == 0xffffffffUL) found = id;
    }
    sig_print("EvtFormatMessage", "message id (flag 8)", &sigs);

    SetLastError(0xdeadbeef);
    used = 0;
    ret = p_EvtFormatMessage(NULL, NULL, 1, 0, NULL, 8, 2048, fbuf, &used);
    printf("EvtFormatMessage: NULL metadata, message id 1 -> %s", ret ? "text" : "0");
    if (!ret) printf(", error %lu", (unsigned long)GetLastError());
    printf("\n");

    SetLastError(0xdeadbeef);
    used = 0;
    ret = p_EvtFormatMessage(pm, NULL, 1, 0, NULL, 1, 2048, fbuf, &used);
    printf("EvtFormatMessage: event flag with NULL event -> %s", ret ? "text" : "0");
    if (!ret) printf(", error %lu", (unsigned long)GetLastError());
    printf("\n");

    /* Sizes with the system message 1 (no publisher needed), counted in characters. */
    {
        DWORD need = 0;
        used = 0;
        SetLastError(0xdeadbeef);
        ret = p_EvtFormatMessage(NULL, NULL, 1, 0, NULL, 8, 0, NULL, &used);
        printf("EvtFormatMessage: NULL metadata, message id 1, size 0 and NULL buffer -> %s", ret ? "text" : "0");
        if (!ret) printf(", error %lu, used nonzero: %s", (unsigned long)GetLastError(), used ? "yes" : "no");
        printf("\n");
        need = used;
        if (need) {
            SetLastError(0xdeadbeef);
            ret = p_EvtFormatMessage(NULL, NULL, 1, 0, NULL, 8, need - 1, fbuf, &used);
            printf("EvtFormatMessage: NULL metadata, message id 1, one below needed size -> %s", ret ? "text" : "0");
            if (!ret) printf(", error %lu, used equals needed size: %s", (unsigned long)GetLastError(), used == need ? "yes" : "no");
            printf("\n");
            SetLastError(0xdeadbeef);
            ret = p_EvtFormatMessage(NULL, NULL, 1, 0, NULL, 8, need, fbuf, &used);
            printf("EvtFormatMessage: NULL metadata, message id 1, needed size -> %s", ret ? "text" : "0");
            if (ret) printf(", text nonempty: %s", fbuf[0] ? "yes" : "no");
            printf("\n");
        }
    }
    (void)found;

    closeh(pm);
}

/* ---- channel enumeration ---- */

static void test_open_channel_enum(void)
{
    EVT_HANDLE e;
    struct sigset sigs;
    DWORD flags;
    BOOL ok;
    if (!CAN("EvtOpenChannelEnum", p_EvtOpenChannelEnum)) return;

    e = p_EvtOpenChannelEnum(NULL, 0);
    printf("EvtOpenChannelEnum: NULL session, flags 0 -> %s\n", e ? "valid handle" : "NULL");
    closeh(e);

    memset(&sigs, 0, sizeof(sigs));
    for (flags = 1; flags <= 8; flags++) {
        SetLastError(0xdeadbeef);
        e = p_EvtOpenChannelEnum(NULL, flags);
        ok = e != NULL;
        sig_add(&sigs, ok, ok ? 0 : GetLastError(), NOTYPE, -1, NOEXTRA, flags);
        closeh(e);
    }
    sig_print("EvtOpenChannelEnum", "flags", &sigs);
}

static EVT_HANDLE open_chan_enum(void)
{
    if (skip("EvtOpenChannelEnum") || !p_EvtOpenChannelEnum) return NULL;
    return p_EvtOpenChannelEnum(NULL, 0);
}

static void test_next_channel(void)
{
    EVT_HANDLE e;
    WCHAR first[512], buf[512];
    DWORD used = 0, len = 0, n = 0;
    int app = 0;
    BOOL ok;
    if (!CAN("EvtNextChannelPath", p_EvtNextChannelPath)) return;

    SetLastError(0xdeadbeef);
    ok = p_EvtNextChannelPath(NULL, 512, buf, &used);
    report("EvtNextChannelPath", "NULL enumerator", ok, GetLastError());

    e = open_chan_enum();
    if (!e) return;
    ok = p_EvtNextChannelPath(e, 512, first, &used);
    if (!ok) {
        report("EvtNextChannelPath", "first path", ok, GetLastError());
        closeh(e);
        return;
    }
    len = (DWORD)wcslen(first);
    printf("EvtNextChannelPath: first path nonempty: %s, used equals length plus one: %s\n",
           len ? "yes" : "no", used == len + 1 ? "yes" : "no");

    if (wcscmp(first, L"Application") == 0) app = 1;
    while (n < 5000 && p_EvtNextChannelPath(e, 512, buf, &used)) {
        if (wcscmp(buf, L"Application") == 0) app = 1;
        if (wcslen(buf) == 0) break;
        n++;
    }
    printf("EvtNextChannelPath: Application channel listed: %s\n", app ? "yes" : "no");
    SetLastError(0xdeadbeef);
    ok = p_EvtNextChannelPath(e, 512, buf, &used);
    report("EvtNextChannelPath", "after the last path", ok, GetLastError());
    closeh(e);

    e = open_chan_enum();
    if (!e) return;
    ok = p_EvtNextChannelPath(e, 0, NULL, &used);
    printf("EvtNextChannelPath: size 0, NULL buffer -> %s", ok ? "TRUE" : "FALSE");
    if (!ok) printf(", error %lu, used equals length plus one: %s",
                    (unsigned long)GetLastError(), used == len + 1 ? "yes" : "no");
    printf("\n");
    closeh(e);

    e = open_chan_enum();
    if (!e) return;
    SetLastError(0xdeadbeef);
    ok = p_EvtNextChannelPath(e, len, buf, &used);
    printf("EvtNextChannelPath: size equal to length (one short) -> %s", ok ? "TRUE" : "FALSE");
    if (!ok) printf(", error %lu, used equals length plus one: %s",
                    (unsigned long)GetLastError(), used == len + 1 ? "yes" : "no");
    printf("\n");
    closeh(e);

    e = open_chan_enum();
    if (!e) return;
    ok = p_EvtNextChannelPath(e, len + 1, buf, &used);
    printf("EvtNextChannelPath: size length plus one -> %s", ok ? "TRUE" : "FALSE");
    if (ok) printf(", same first path: %s", wcscmp(buf, first) == 0 ? "yes" : "no");
    printf("\n");
    closeh(e);

    e = open_chan_enum();
    if (!e) return;
    ok = p_EvtNextChannelPath(e, 1, buf, &used);
    printf("EvtNextChannelPath: size 1 first call -> %s\n", ok ? "TRUE" : "FALSE");
    ok = p_EvtNextChannelPath(e, 512, buf, &used);
    printf("EvtNextChannelPath: call after a failed small call -> %s, same first path: %s\n",
           ok ? "TRUE" : "FALSE", wcscmp(buf, first) == 0 ? "yes" : "no");
    closeh(e);
}

/* ---- main ---- */

int main(void)
{
    setvbuf(stdout, NULL, _IONBF, 0);

    wevt = LoadLibraryA("wevtapi.dll");
    if (!wevt) {
        printf("wevtapi.dll: not loaded\n");
        return 1;
    }

    load_fn((void **)&p_EvtOpenLog, "EvtOpenLog", 0);
    load_fn((void **)&p_EvtQuery, "EvtQuery", 0);
    load_fn((void **)&p_EvtNext, "EvtNext", 0);
    load_fn((void **)&p_EvtClose, "EvtClose", 0);

    load_fn((void **)&p_EvtCreateBookmark, "EvtCreateBookmark", 1);
    load_fn((void **)&p_EvtUpdateBookmark, "EvtUpdateBookmark", 1);
    load_fn((void **)&p_EvtRender, "EvtRender", 1);
    load_fn((void **)&p_EvtGetLogInfo, "EvtGetLogInfo", 1);
    load_fn((void **)&p_EvtOpenPublisherEnum, "EvtOpenPublisherEnum", 1);
    load_fn((void **)&p_EvtNextPublisherId, "EvtNextPublisherId", 1);
    load_fn((void **)&p_EvtOpenPublisherMetadata, "EvtOpenPublisherMetadata", 1);
    load_fn((void **)&p_EvtGetPublisherMetadataProperty, "EvtGetPublisherMetadataProperty", 1);
    load_fn((void **)&p_EvtGetObjectArraySize, "EvtGetObjectArraySize", 1);
    load_fn((void **)&p_EvtGetObjectArrayProperty, "EvtGetObjectArrayProperty", 1);
    load_fn((void **)&p_EvtFormatMessage, "EvtFormatMessage", 1);
    load_fn((void **)&p_EvtOpenChannelEnum, "EvtOpenChannelEnum", 1);
    load_fn((void **)&p_EvtNextChannelPath, "EvtNextChannelPath", 1);

    find_publisher();

    test_create_bookmark();
    test_update_bookmark();
    test_render_bookmark();
    test_log_info();
    test_open_publisher_enum();
    test_next_publisher();
    test_open_publisher_metadata();
    test_publisher_property();
    test_object_array();
    test_format_message();
    test_open_channel_enum();
    test_next_channel();

    FreeLibrary(wevt);
    return 0;
}
