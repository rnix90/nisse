/* SPDX-License-Identifier: LGPL-2.1-or-later */

/* Tests the transcode profile, transcode topology, aggregate source,
 * transcode sink activation and the Restart Manager filter calls. */

#define COBJMACROS
#include <windows.h>
#include <mfapi.h>
#include <mfidl.h>
#include <mferror.h>
#include <restartmanager.h>
#include <stdarg.h>
#include <stdio.h>
#include <string.h>
#include <wchar.h>

#define PROFILE_NAME   "MFCreateTranscodeProfile"
#define AGGREGATE_NAME "MFCreateAggregateSource"
#define TOPOLOGY_NAME  "MFCreateTranscodeTopology"
#define SINK_NAME      "MFCreateTranscodeSinkActivate"
#define JOIN_NAME      "RmJoinSession"
#define GETLIST_NAME   "RmGetFilterList"
#define ADDFILTER_NAME "RmAddFilter"
#define REMOVE_NAME    "RmRemoveFilter"
#define CANCEL_NAME    "RmCancelCurrentTask"

#define ARRAY_SIZE(a) (sizeof(a) / sizeof((a)[0]))

/* Release an interface pointer and clear it. */
#define RELEASE(p) do { if (p) { ((IUnknown *)(p))->lpVtbl->Release((IUnknown *)(p)); (p) = NULL; } } while (0)

typedef HRESULT (WINAPI *fn_MFStartup)(ULONG version, DWORD flags);
typedef HRESULT (WINAPI *fn_MFShutdown)(void);
typedef HRESULT (WINAPI *fn_MFCreateAttributes)(IMFAttributes **attributes, UINT32 initial_size);
typedef HRESULT (WINAPI *fn_MFCreateCollection)(IMFCollection **collection);
typedef HRESULT (WINAPI *fn_MFCreateSourceResolver)(IMFSourceResolver **resolver);
typedef HRESULT (WINAPI *fn_MFCreateTranscodeProfile)(IMFTranscodeProfile **profile);
typedef HRESULT (WINAPI *fn_MFCreateAggregateSource)(IMFCollection *collection, IMFMediaSource **source);
typedef HRESULT (WINAPI *fn_MFCreateTranscodeTopology)(IMFMediaSource *source, LPCWSTR output,
    IMFTranscodeProfile *profile, IMFTopology **topology);
typedef HRESULT (WINAPI *fn_MFCreateTranscodeSinkActivate)(IMFActivate **activate);
typedef DWORD (WINAPI *fn_RmStartSession)(DWORD *handle, DWORD flags, WCHAR *key);
typedef DWORD (WINAPI *fn_RmEndSession)(DWORD handle);
typedef DWORD (WINAPI *fn_RmJoinSession)(DWORD *handle, const WCHAR *key);
typedef DWORD (WINAPI *fn_RmGetFilterList)(DWORD handle, BYTE *buf, DWORD size, DWORD *needed);
typedef DWORD (WINAPI *fn_RmAddFilter)(DWORD handle, LPCWSTR module, RM_UNIQUE_PROCESS *process,
    LPCWSTR service, RM_FILTER_ACTION action);
typedef DWORD (WINAPI *fn_RmRemoveFilter)(DWORD handle, LPCWSTR module, RM_UNIQUE_PROCESS *process,
    LPCWSTR service);
typedef DWORD (WINAPI *fn_RmCancelCurrentTask)(DWORD handle);

static fn_MFStartup pMFStartup;
static fn_MFShutdown pMFShutdown;
static fn_MFCreateAttributes pMFCreateAttributes;
static fn_MFCreateCollection pMFCreateCollection;
static fn_MFCreateSourceResolver pMFCreateSourceResolver;
static fn_MFCreateTranscodeProfile pMFCreateTranscodeProfile;
static fn_MFCreateAggregateSource pMFCreateAggregateSource;
static fn_MFCreateTranscodeTopology pMFCreateTranscodeTopology;
static fn_MFCreateTranscodeSinkActivate pMFCreateTranscodeSinkActivate;
static fn_RmStartSession pRmStartSession;
static fn_RmEndSession pRmEndSession;
static fn_RmJoinSession pRmJoinSession;
static fn_RmGetFilterList pRmGetFilterList;
static fn_RmAddFilter pRmAddFilter;
static fn_RmRemoveFilter pRmRemoveFilter;
static fn_RmCancelCurrentTask pRmCancelCurrentTask;

static WCHAR in_path[MAX_PATH], out_path[MAX_PATH], module_path[MAX_PATH];
static int dummy_target;      /* sentinel for output parameters */
static BYTE list_buf[4096];

static DWORD primary, joined, second_join;
static WCHAR primary_key[CCH_RM_SESSION_KEY + 1];

/* Print one output line that starts with the name of the function it is about. */
static void say(const char *name, const char *fmt, ...)
{
    va_list args;

    printf("%s: ", name);
    va_start(args, fmt);
    vprintf(fmt, args);
    va_end(args);
    printf("\n");
}

/* Name of an HRESULT, or its hex value when it has no name here. */
static const char *hr_str(HRESULT hr)
{
    static char ring[4][16];
    static unsigned int next;
    char *buf = ring[next++ % 4];

    switch (hr)
    {
    case S_OK: return "S_OK";
    case E_INVALIDARG: return "E_INVALIDARG";
    case E_POINTER: return "E_POINTER";
    case E_NOINTERFACE: return "E_NOINTERFACE";
    case E_FAIL: return "E_FAIL";
    case E_NOTIMPL: return "E_NOTIMPL";
    case E_UNEXPECTED: return "E_UNEXPECTED";
    case MF_E_TRANSCODE_NO_CONTAINERTYPE: return "MF_E_TRANSCODE_NO_CONTAINERTYPE";
    case MF_E_TRANSCODE_PROFILE_NO_MATCHING_STREAMS: return "MF_E_TRANSCODE_PROFILE_NO_MATCHING_STREAMS";
    case MF_E_TRANSCODE_NO_MATCHING_ENCODER: return "MF_E_TRANSCODE_NO_MATCHING_ENCODER";
    default:
        sprintf(buf, "0x%08lX", (unsigned long)hr);
        return buf;
    }
}

static const char *out_state(const void *value, const void *sentinel)
{
    if (value == sentinel) return "unchanged";
    return value ? "valid" : "NULL";
}

static const char *dword_state(DWORD value, DWORD before)
{
    if (value == before) return "unchanged";
    return value ? "set" : "zero";
}

static FARPROC load_fn(HMODULE module, const char *name)
{
    FARPROC fn = module ? GetProcAddress(module, name) : NULL;

    if (!fn) say(name, "missing");
    return fn;
}

static void close_source(IMFMediaSource **src)
{
    if (*src) IMFMediaSource_Shutdown(*src);
    RELEASE(*src);
}

/* Transcode profile: creation, reference counts and the IUnknown interfaces. */
static void test_profile(void)
{
    IMFTranscodeProfile *prof = NULL;
    IUnknown *unk = NULL;
    HRESULT hr;
    ULONG refs;

    if (!pMFCreateTranscodeProfile) return;

    hr = pMFCreateTranscodeProfile(&prof);
    say(PROFILE_NAME, "create: %s, profile %s", hr_str(hr), prof ? "valid" : "NULL");
    if (FAILED(hr) || !prof) return;

    refs = IUnknown_AddRef((IUnknown *)prof);
    say(PROFILE_NAME, "AddRef on new profile: %lu", (unsigned long)refs);
    refs = IUnknown_Release((IUnknown *)prof);
    say(PROFILE_NAME, "Release after that: %lu", (unsigned long)refs);

    hr = IUnknown_QueryInterface((IUnknown *)prof, &IID_IUnknown, (void **)&unk);
    say(PROFILE_NAME, "QueryInterface IUnknown: %s", hr_str(hr));
    if (SUCCEEDED(hr)) say(PROFILE_NAME, "Release of that reference: %lu", (unsigned long)IUnknown_Release(unk));
    unk = NULL;

    hr = IUnknown_QueryInterface((IUnknown *)prof, &IID_IMFAttributes, (void **)&unk);
    say(PROFILE_NAME, "QueryInterface IMFAttributes: %s", hr_str(hr));
    RELEASE(unk);

    refs = IUnknown_Release((IUnknown *)prof);
    say(PROFILE_NAME, "final Release of the profile: %lu", (unsigned long)refs);
}

static void count_streams(const char *name, IMFMediaSource *src)
{
    IMFPresentationDescriptor *pd = NULL;
    DWORD count = 0;
    HRESULT hr;

    hr = IMFMediaSource_CreatePresentationDescriptor(src, &pd);
    if (FAILED(hr) || !pd)
    {
        say(name, "presentation descriptor: %s", hr_str(hr));
        return;
    }
    hr = IMFPresentationDescriptor_GetStreamDescriptorCount(pd, &count);
    say(name, "presentation descriptor: %s, streams %lu", hr_str(hr), (unsigned long)count);
    RELEASE(pd);
}

static IMFCollection *make_collection(IUnknown **items, int count)
{
    IMFCollection *coll = NULL;
    int i;

    if (!pMFCreateCollection || FAILED(pMFCreateCollection(&coll)) || !coll) return NULL;
    for (i = 0; i < count; i++)
        IMFCollection_AddElement(coll, items[i]);
    return coll;
}

/* Aggregate source: the collection rules and the streams of the result. */
static void test_aggregate(IMFMediaSource *src1, IMFMediaSource *src2)
{
    IMFMediaSource *sentinel = (IMFMediaSource *)(void *)&dummy_target;
    IMFCollection *coll = NULL;
    IMFMediaSource *agg = sentinel;
    IMFAttributes *plain = NULL;
    IUnknown *items[2];
    HRESULT hr;

    if (!pMFCreateAggregateSource) return;
    if (!pMFCreateCollection || !src1 || !src2)
    {
        say(AGGREGATE_NAME, "skipped, collection or test source missing");
        return;
    }

    coll = make_collection(NULL, 0);
    hr = pMFCreateAggregateSource(coll, &agg);
    say(AGGREGATE_NAME, "empty collection: %s, output %s", hr_str(hr), out_state(agg, sentinel));
    if (agg != sentinel) RELEASE(agg);
    agg = sentinel;
    RELEASE(coll);

    items[0] = (IUnknown *)src1;
    coll = make_collection(items, 1);
    hr = pMFCreateAggregateSource(coll, &agg);
    say(AGGREGATE_NAME, "one source: %s, output %s", hr_str(hr), out_state(agg, sentinel));
    if (SUCCEEDED(hr) && agg && agg != sentinel) count_streams(AGGREGATE_NAME, agg);
    if (agg != sentinel) RELEASE(agg);
    agg = sentinel;
    RELEASE(coll);

    items[0] = (IUnknown *)src1;
    items[1] = (IUnknown *)src2;
    coll = make_collection(items, 2);
    hr = pMFCreateAggregateSource(coll, &agg);
    say(AGGREGATE_NAME, "two sources: %s, output %s", hr_str(hr), out_state(agg, sentinel));
    if (SUCCEEDED(hr) && agg && agg != sentinel) count_streams(AGGREGATE_NAME, agg);
    if (agg != sentinel) RELEASE(agg);
    agg = sentinel;
    RELEASE(coll);

    items[0] = (IUnknown *)src1;
    items[1] = (IUnknown *)src1;
    coll = make_collection(items, 2);
    hr = pMFCreateAggregateSource(coll, &agg);
    say(AGGREGATE_NAME, "same source twice: %s, output %s", hr_str(hr), out_state(agg, sentinel));
    if (agg != sentinel) RELEASE(agg);
    agg = sentinel;
    RELEASE(coll);

    if (pMFCreateAttributes && SUCCEEDED(pMFCreateAttributes(&plain, 0)) && plain)
    {
        items[0] = (IUnknown *)plain;
        coll = make_collection(items, 1);
        hr = pMFCreateAggregateSource(coll, &agg);
        say(AGGREGATE_NAME, "element that is no source: %s, output %s", hr_str(hr), out_state(agg, sentinel));
        if (agg != sentinel) RELEASE(agg);
        agg = sentinel;
        RELEASE(coll);
    }
    RELEASE(plain);
}

/* Media source of the test WAV file, or NULL. */
static IMFMediaSource *open_source(void)
{
    IMFSourceResolver *resolver = NULL;
    IMFMediaSource *src = NULL;
    IUnknown *unk = NULL;
    MF_OBJECT_TYPE type = MF_OBJECT_INVALID;
    HRESULT hr;

    if (!pMFCreateSourceResolver) return NULL;
    hr = pMFCreateSourceResolver(&resolver);
    if (FAILED(hr) || !resolver)
    {
        say("MFCreateSourceResolver", "failed: %s", hr_str(hr));
        return NULL;
    }
    hr = IMFSourceResolver_CreateObjectFromURL(resolver, in_path, MF_RESOLUTION_MEDIASOURCE, NULL,
        &type, &unk);
    if (SUCCEEDED(hr) && unk)
    {
        hr = IUnknown_QueryInterface(unk, &IID_IMFMediaSource, (void **)&src);
        RELEASE(unk);
    }
    RELEASE(resolver);
    if (FAILED(hr) || !src)
    {
        say("MFCreateSourceResolver", "test WAV file not opened: %s", hr_str(hr));
        return NULL;
    }
    return src;
}

static void put16(unsigned char *p, unsigned int v)
{
    p[0] = v & 0xff;
    p[1] = (v >> 8) & 0xff;
}

static void put32(unsigned char *p, unsigned long v)
{
    p[0] = v & 0xff;
    p[1] = (v >> 8) & 0xff;
    p[2] = (v >> 16) & 0xff;
    p[3] = (v >> 24) & 0xff;
}

/* Write a short silent 44.1 kHz stereo 16-bit WAV file for the source tests. */
static BOOL make_wav(void)
{
    static unsigned char wav[44 + 17640];
    HANDLE file;
    DWORD written = 0;
    BOOL ok;

    memset(wav, 0, sizeof(wav));
    memcpy(wav, "RIFF", 4);
    put32(wav + 4, 36 + 17640);
    memcpy(wav + 8, "WAVE", 4);
    memcpy(wav + 12, "fmt ", 4);
    put32(wav + 16, 16);
    put16(wav + 20, 1);
    put16(wav + 22, 2);
    put32(wav + 24, 44100);
    put32(wav + 28, 176400);
    put16(wav + 32, 4);
    put16(wav + 34, 16);
    memcpy(wav + 36, "data", 4);
    put32(wav + 40, 17640);

    file = CreateFileW(in_path, GENERIC_WRITE, 0, NULL, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, NULL);
    if (file == INVALID_HANDLE_VALUE) return FALSE;
    ok = WriteFile(file, wav, sizeof(wav), &written, NULL);
    CloseHandle(file);
    return ok && written == sizeof(wav);
}

static IMFTranscodeProfile *new_profile(void)
{
    IMFTranscodeProfile *prof = NULL;

    if (!pMFCreateTranscodeProfile || FAILED(pMFCreateTranscodeProfile(&prof))) return NULL;
    return prof;
}

static void topo_case(const char *label, IMFMediaSource *src, LPCWSTR path, IMFTranscodeProfile *prof)
{
    IMFTopology *sentinel = (IMFTopology *)(void *)&dummy_target;
    IMFTopology *topo = sentinel;
    WORD nodes = 0;
    HRESULT hr;

    hr = pMFCreateTranscodeTopology(src, path, prof, &topo);
    say(TOPOLOGY_NAME, "%s: %s, output %s", label, hr_str(hr), out_state(topo, sentinel));
    if (SUCCEEDED(hr) && topo && topo != sentinel)
    {
        IMFTopology_GetNodeCount(topo, &nodes);
        say(TOPOLOGY_NAME, "%s: topology nodes %u", label, (unsigned int)nodes);
    }
    if (topo != sentinel) RELEASE(topo);
}

/* Transcode topology with a profile that has no settings: the checks that do not need them. */
static void test_topology(IMFMediaSource *src)
{
    IMFTranscodeProfile *prof;

    if (!pMFCreateTranscodeTopology) return;
    if (!src)
    {
        say(TOPOLOGY_NAME, "skipped, no test source");
        return;
    }
    prof = new_profile();
    if (!prof)
    {
        say(TOPOLOGY_NAME, "skipped, no profile");
        return;
    }

    topo_case("empty profile, valid output path", src, out_path, prof);
    topo_case("empty profile, empty output path", src, L"", prof);
    topo_case("empty profile, output path with invalid characters", src, L"bad<name>.wma", prof);
    topo_case("empty profile, relative output name", src, L"r2_mf_relative.wma", prof);
    topo_case("empty profile, output folder missing", src, L"r2_mf_no_such_dir\\out.wma", prof);
    RELEASE(prof);
}

/* Transcode sink activation: interfaces, reference counts and activation without setup. */
static void test_sink(void)
{
    IMFActivate *act = NULL;
    IMFMediaSink *sink = NULL;
    IUnknown *unk = NULL;
    HRESULT hr;
    ULONG refs;

    if (!pMFCreateTranscodeSinkActivate) return;

    hr = pMFCreateTranscodeSinkActivate(&act);
    say(SINK_NAME, "create: %s, activate %s", hr_str(hr), act ? "valid" : "NULL");
    if (FAILED(hr) || !act) return;

    refs = IUnknown_AddRef((IUnknown *)act);
    say(SINK_NAME, "AddRef on new activate: %lu", (unsigned long)refs);
    refs = IUnknown_Release((IUnknown *)act);
    say(SINK_NAME, "Release after that: %lu", (unsigned long)refs);

    hr = IUnknown_QueryInterface((IUnknown *)act, &IID_IMFActivate, (void **)&unk);
    say(SINK_NAME, "QueryInterface IMFActivate: %s", hr_str(hr));
    RELEASE(unk);
    hr = IUnknown_QueryInterface((IUnknown *)act, &IID_IMFAttributes, (void **)&unk);
    say(SINK_NAME, "QueryInterface IMFAttributes: %s", hr_str(hr));
    RELEASE(unk);
    hr = IUnknown_QueryInterface((IUnknown *)act, &IID_IMFMediaSink, (void **)&unk);
    say(SINK_NAME, "QueryInterface IMFMediaSink: %s", hr_str(hr));
    RELEASE(unk);

    hr = IMFActivate_ShutdownObject(act);
    say(SINK_NAME, "ShutdownObject before any activation: %s", hr_str(hr));

    hr = IMFActivate_ActivateObject(act, &IID_IMFMediaSink, (void **)&sink);
    say(SINK_NAME, "ActivateObject before any setup: %s, sink %s", hr_str(hr), sink ? "valid" : "NULL");
    if (sink)
    {
        IMFMediaSink_Shutdown(sink);
        RELEASE(sink);
    }
    if (SUCCEEDED(hr))
    {
        hr = IMFActivate_ShutdownObject(act);
        say(SINK_NAME, "ShutdownObject after activation: %s", hr_str(hr));
    }

    refs = IUnknown_Release((IUnknown *)act);
    say(SINK_NAME, "final Release of the activate: %lu", (unsigned long)refs);
}

/* Restart Manager: primary session, joined session and the handles left behind. */
static void rm_start(void)
{
    DWORD rc;

    memset(primary_key, 0, sizeof(primary_key));
    primary = 0;
    if (!pRmStartSession) return;
    rc = pRmStartSession(&primary, 0, primary_key);
    say("RmStartSession", "rc %lu, handle %s, key length %lu", (unsigned long)rc,
        primary ? "valid" : "zero", (unsigned long)wcslen(primary_key));
}

static void rm_join_tests(void)
{
    WCHAR wrong[CCH_RM_SESSION_KEY + 1];
    DWORD handle, rc, i;

    if (!pRmJoinSession) return;

    handle = 0;
    rc = pRmJoinSession(&handle, primary_key);
    say(JOIN_NAME, "valid key: rc %lu, handle %s", (unsigned long)rc, handle ? "valid" : "zero");
    joined = rc == 0 ? handle : 0;

    handle = 0x55;
    rc = pRmJoinSession(NULL, primary_key);
    say(JOIN_NAME, "NULL handle pointer: rc %lu", (unsigned long)rc);

    handle = 0x55;
    rc = pRmJoinSession(&handle, NULL);
    say(JOIN_NAME, "NULL key: rc %lu, handle %s", (unsigned long)rc, dword_state(handle, 0x55));

    handle = 0x55;
    rc = pRmJoinSession(&handle, L"");
    say(JOIN_NAME, "empty key: rc %lu, handle %s", (unsigned long)rc, dword_state(handle, 0x55));

    for (i = 0; i < CCH_RM_SESSION_KEY; i++) wrong[i] = L'0';
    wrong[CCH_RM_SESSION_KEY] = 0;
    handle = 0x55;
    rc = pRmJoinSession(&handle, wrong);
    say(JOIN_NAME, "key of right length, wrong value: rc %lu, handle %s", (unsigned long)rc,
        dword_state(handle, 0x55));

    handle = 0x55;
    rc = pRmJoinSession(&handle, L"abc");
    say(JOIN_NAME, "short key: rc %lu, handle %s", (unsigned long)rc, dword_state(handle, 0x55));

    second_join = 0;
    rc = pRmJoinSession(&second_join, primary_key);
    say(JOIN_NAME, "second valid join: rc %lu, handle %s", (unsigned long)rc,
        second_join ? "valid" : "zero");
}

static void fill_process(RM_UNIQUE_PROCESS *proc)
{
    FILETIME create, exit_time, kernel, user;

    proc->dwProcessId = GetCurrentProcessId();
    GetProcessTimes(GetCurrentProcess(), &create, &exit_time, &kernel, &user);
    proc->ProcessStartTime = create;
}

/* Print the filter entries of the primary session, or that the list is empty. */
static void list_now(const char *label)
{
    DWORD needed = 0, needed2 = 0, rc;

    rc = pRmGetFilterList(primary, NULL, 0, &needed);
    if (rc != 0 && rc != ERROR_MORE_DATA)
    {
        say(GETLIST_NAME, "%s: rc %lu", label, (unsigned long)rc);
        return;
    }
    if (!needed)
    {
        say(GETLIST_NAME, "%s: rc %lu, no entries", label, (unsigned long)rc);
        return;
    }
    rc = pRmGetFilterList(primary, list_buf, needed, &needed2);
    say(GETLIST_NAME, "%s: rc %lu, needed %s", label, (unsigned long)rc,
        needed2 == needed ? "same" : "different");
    if (rc == 0)
    {
        const BYTE *p = list_buf;
        unsigned int n = 0;

        for (;;)
        {
            const RM_FILTER_INFO *info = (const RM_FILTER_INFO *)p;
            const char *target = "none";

            if (info->FilterTrigger == RmFilterTriggerFile)
                target = lstrcmpiW(info->strFilename, module_path) ? "file differs" : "file matches";
            else if (info->FilterTrigger == RmFilterTriggerProcess)
                target = info->Process.dwProcessId == GetCurrentProcessId() ? "process matches" : "process differs";
            else if (info->FilterTrigger == RmFilterTriggerService)
                target = lstrcmpW(info->strServiceShortName, L"r2mf_no_such_service") ? "service differs" : "service matches";
            say(GETLIST_NAME, "entry %u: action %ld, trigger %ld, %s", n + 1,
                (long)info->FilterAction, (long)info->FilterTrigger, target);
            n++;
            if (!info->cbNextOffset || n >= 16) break;
            p += info->cbNextOffset;
        }
    }
}

static void rm_add_tests(void)
{
    static const DWORD extra[] = { 0x7fffffff, 0xffffffff };
    RM_UNIQUE_PROCESS proc;
    DWORD rc, ref, v, value;

    if (!pRmAddFilter) return;
    fill_process(&proc);

    rc = pRmAddFilter(primary, module_path, NULL, NULL, RmNoRestart);
    say(ADDFILTER_NAME, "file name, RmNoRestart: rc %lu", (unsigned long)rc);
    rc = pRmAddFilter(primary, module_path, NULL, NULL, RmNoShutdown);
    say(ADDFILTER_NAME, "file name, RmNoShutdown (replaces the previous): rc %lu", (unsigned long)rc);
    rc = pRmAddFilter(primary, NULL, NULL, NULL, RmNoRestart);
    say(ADDFILTER_NAME, "no file, process or service: rc %lu", (unsigned long)rc);
    rc = pRmAddFilter(primary, module_path, NULL, L"r2mf_no_such_service", RmNoRestart);
    say(ADDFILTER_NAME, "file name and service: rc %lu", (unsigned long)rc);
    rc = pRmAddFilter(primary, module_path, &proc, NULL, RmNoRestart);
    say(ADDFILTER_NAME, "file name and process: rc %lu", (unsigned long)rc);
    rc = pRmAddFilter(primary, NULL, &proc, NULL, RmNoRestart);
    say(ADDFILTER_NAME, "process only: rc %lu", (unsigned long)rc);
    rc = pRmAddFilter(primary, NULL, NULL, L"r2mf_no_such_service", RmNoRestart);
    say(ADDFILTER_NAME, "service only: rc %lu", (unsigned long)rc);
    rc = pRmAddFilter(primary, L"r2_mf_relative.exe", NULL, NULL, RmNoRestart);
    say(ADDFILTER_NAME, "relative file name: rc %lu", (unsigned long)rc);
    rc = pRmAddFilter(primary, L"", NULL, NULL, RmNoRestart);
    say(ADDFILTER_NAME, "empty file name: rc %lu", (unsigned long)rc);
    rc = pRmAddFilter(0, module_path, NULL, NULL, RmNoRestart);
    say(ADDFILTER_NAME, "session handle zero: rc %lu", (unsigned long)rc);
    rc = pRmAddFilter(0xffffffff, module_path, NULL, NULL, RmNoRestart);
    say(ADDFILTER_NAME, "session handle 0xffffffff: rc %lu", (unsigned long)rc);
    rc = pRmAddFilter(joined, module_path, NULL, NULL, RmNoRestart);
    say(ADDFILTER_NAME, "joined session handle: rc %lu", (unsigned long)rc);

    /* Every action value: 0 to 255 and two extremes; the answer of 0 is the usual one. */
    ref = pRmAddFilter(primary, module_path, NULL, NULL, (RM_FILTER_ACTION)0);
    say(ADDFILTER_NAME, "usual answer for action values other than 1 and 2: rc %lu", (unsigned long)ref);
    for (v = 0; v < 256 + ARRAY_SIZE(extra); v++)
    {
        value = v < 256 ? v : extra[v - 256];
        rc = pRmAddFilter(primary, module_path, NULL, NULL, (RM_FILTER_ACTION)value);
        if (value == RmNoRestart || value == RmNoShutdown || rc != ref)
            say(ADDFILTER_NAME, "action 0x%lx: rc %lu", (unsigned long)value, (unsigned long)rc);
    }
}

static void rm_remove_tests(void)
{
    RM_UNIQUE_PROCESS proc;
    DWORD rc;

    if (!pRmRemoveFilter) return;
    fill_process(&proc);

    rc = pRmRemoveFilter(primary, L"r2_mf_never_added.exe", NULL, NULL);
    say(REMOVE_NAME, "file name never added: rc %lu", (unsigned long)rc);
    rc = pRmRemoveFilter(primary, L"r2_mf_relative.exe", NULL, NULL);
    say(REMOVE_NAME, "relative file name added before: rc %lu", (unsigned long)rc);
    rc = pRmRemoveFilter(primary, L"", NULL, NULL);
    say(REMOVE_NAME, "empty file name: rc %lu", (unsigned long)rc);
    rc = pRmRemoveFilter(primary, NULL, NULL, L"r2mf_no_such_service");
    say(REMOVE_NAME, "service added before: rc %lu", (unsigned long)rc);
    rc = pRmRemoveFilter(primary, NULL, &proc, NULL);
    say(REMOVE_NAME, "process added before: rc %lu", (unsigned long)rc);
    rc = pRmRemoveFilter(primary, module_path, NULL, NULL);
    say(REMOVE_NAME, "file name added before: rc %lu", (unsigned long)rc);
    rc = pRmRemoveFilter(primary, module_path, NULL, NULL);
    say(REMOVE_NAME, "file name removed twice: rc %lu", (unsigned long)rc);
    rc = pRmRemoveFilter(primary, NULL, NULL, NULL);
    say(REMOVE_NAME, "no file, process or service: rc %lu", (unsigned long)rc);
    rc = pRmRemoveFilter(primary, module_path, &proc, NULL);
    say(REMOVE_NAME, "file name and process: rc %lu", (unsigned long)rc);
    rc = pRmRemoveFilter(0, module_path, NULL, NULL);
    say(REMOVE_NAME, "session handle zero: rc %lu", (unsigned long)rc);
    rc = pRmRemoveFilter(0xffffffff, module_path, NULL, NULL);
    say(REMOVE_NAME, "session handle 0xffffffff: rc %lu", (unsigned long)rc);
    rc = pRmRemoveFilter(joined, module_path, NULL, NULL);
    say(REMOVE_NAME, "joined session handle: rc %lu", (unsigned long)rc);
}

static void rm_list_tests(void)
{
    RM_UNIQUE_PROCESS proc;
    DWORD needed = 0, needed2 = 0, rc, want;

    if (!pRmGetFilterList) return;
    fill_process(&proc);

    rc = pRmGetFilterList(primary, NULL, 0, NULL);
    say(GETLIST_NAME, "NULL needed pointer: rc %lu", (unsigned long)rc);
    rc = pRmGetFilterList(primary, NULL, 0, &needed);
    say(GETLIST_NAME, "no filters, no buffer: rc %lu, needed %s", (unsigned long)rc,
        needed ? "nonzero" : "zero");

    if (pRmAddFilter) pRmAddFilter(primary, module_path, NULL, NULL, RmNoRestart);
    needed = 0;
    rc = pRmGetFilterList(primary, NULL, 0, &needed);
    say(GETLIST_NAME, "one file filter, no buffer: rc %lu, needed %s", (unsigned long)rc,
        needed ? "nonzero" : "zero");
    want = needed;
    if (want > 1)
    {
        memset(list_buf, 0xaa, sizeof(list_buf));
        rc = pRmGetFilterList(primary, list_buf, want - 1, &needed2);
        say(GETLIST_NAME, "buffer one byte short: rc %lu, needed %s, first byte %s", (unsigned long)rc,
            needed2 == want ? "same" : "different", list_buf[0] == 0xaa ? "untouched" : "written");
    }
    list_now("one file filter, exact buffer");

    if (pRmAddFilter) pRmAddFilter(primary, module_path, NULL, NULL, RmNoShutdown);
    list_now("file filter replaced by RmNoShutdown");

    if (pRmAddFilter) pRmAddFilter(primary, NULL, &proc, NULL, RmNoRestart);
    list_now("file and process filters");

    rc = pRmGetFilterList(joined, NULL, 0, &needed);
    say(GETLIST_NAME, "joined session handle: rc %lu", (unsigned long)rc);
    rc = pRmGetFilterList(0, NULL, 0, &needed);
    say(GETLIST_NAME, "session handle zero: rc %lu", (unsigned long)rc);
    rc = pRmGetFilterList(0xffffffff, NULL, 0, &needed);
    say(GETLIST_NAME, "session handle 0xffffffff: rc %lu", (unsigned long)rc);

    if (pRmRemoveFilter)
    {
        pRmRemoveFilter(primary, module_path, NULL, NULL);
        pRmRemoveFilter(primary, NULL, &proc, NULL);
    }
    list_now("after removing both");
}

static void rm_cancel_tests(void)
{
    DWORD rc;

    if (!pRmCancelCurrentTask) return;
    rc = pRmCancelCurrentTask(primary);
    say(CANCEL_NAME, "primary session: rc %lu", (unsigned long)rc);
    rc = pRmCancelCurrentTask(joined);
    say(CANCEL_NAME, "joined session: rc %lu", (unsigned long)rc);
    rc = pRmCancelCurrentTask(0);
    say(CANCEL_NAME, "session handle zero: rc %lu", (unsigned long)rc);
    rc = pRmCancelCurrentTask(0xffffffff);
    say(CANCEL_NAME, "session handle 0xffffffff: rc %lu", (unsigned long)rc);
}

/* End the sessions, then call every Restart Manager function on the ended primary handle. */
static void rm_end_tests(void)
{
    RM_UNIQUE_PROCESS proc;
    DWORD rc, needed = 0;

    fill_process(&proc);
    if (pRmEndSession)
    {
        rc = pRmEndSession(second_join);
        say("RmEndSession", "second joined session: rc %lu", (unsigned long)rc);
        rc = pRmEndSession(joined);
        say("RmEndSession", "joined session: rc %lu", (unsigned long)rc);
        rc = pRmEndSession(joined);
        say("RmEndSession", "joined session ended again: rc %lu", (unsigned long)rc);
    }
    if (pRmCancelCurrentTask)
    {
        rc = pRmCancelCurrentTask(joined);
        say(CANCEL_NAME, "ended joined session: rc %lu", (unsigned long)rc);
    }
    if (pRmEndSession)
    {
        rc = pRmEndSession(primary);
        say("RmEndSession", "primary session: rc %lu", (unsigned long)rc);
    }
    if (pRmAddFilter)
    {
        rc = pRmAddFilter(primary, module_path, NULL, NULL, RmNoRestart);
        say(ADDFILTER_NAME, "ended primary session: rc %lu", (unsigned long)rc);
    }
    if (pRmRemoveFilter)
    {
        rc = pRmRemoveFilter(primary, module_path, NULL, NULL);
        say(REMOVE_NAME, "ended primary session: rc %lu", (unsigned long)rc);
    }
    if (pRmGetFilterList)
    {
        rc = pRmGetFilterList(primary, NULL, 0, &needed);
        say(GETLIST_NAME, "ended primary session: rc %lu", (unsigned long)rc);
    }
    if (pRmCancelCurrentTask)
    {
        rc = pRmCancelCurrentTask(primary);
        say(CANCEL_NAME, "ended primary session: rc %lu", (unsigned long)rc);
    }
    if (pRmJoinSession)
    {
        DWORD handle = 0x55;

        rc = pRmJoinSession(&handle, primary_key);
        say(JOIN_NAME, "ended primary session key: rc %lu, handle %s", (unsigned long)rc,
            dword_state(handle, 0x55));
    }
}

int main(void)
{
    HMODULE mfplat, mf, rstrtmgr;
    IMFMediaSource *src1 = NULL, *src2 = NULL;
    WCHAR temp_dir[MAX_PATH];
    HRESULT hr;

    setvbuf(stdout, NULL, _IONBF, 0);

    mfplat = LoadLibraryA("mfplat.dll");
    mf = LoadLibraryA("mf.dll");
    rstrtmgr = LoadLibraryA("rstrtmgr.dll");

    pMFStartup = (fn_MFStartup)load_fn(mfplat, "MFStartup");
    pMFShutdown = (fn_MFShutdown)load_fn(mfplat, "MFShutdown");
    pMFCreateAttributes = (fn_MFCreateAttributes)load_fn(mfplat, "MFCreateAttributes");
    pMFCreateCollection = (fn_MFCreateCollection)load_fn(mfplat, "MFCreateCollection");
    pMFCreateSourceResolver = (fn_MFCreateSourceResolver)load_fn(mfplat, "MFCreateSourceResolver");
    pMFCreateTranscodeProfile = (fn_MFCreateTranscodeProfile)load_fn(mf, "MFCreateTranscodeProfile");
    pMFCreateAggregateSource = (fn_MFCreateAggregateSource)load_fn(mf, "MFCreateAggregateSource");
    pMFCreateTranscodeTopology = (fn_MFCreateTranscodeTopology)load_fn(mf, "MFCreateTranscodeTopology");
    pMFCreateTranscodeSinkActivate = (fn_MFCreateTranscodeSinkActivate)load_fn(mf, "MFCreateTranscodeSinkActivate");
    pRmStartSession = (fn_RmStartSession)load_fn(rstrtmgr, "RmStartSession");
    pRmEndSession = (fn_RmEndSession)load_fn(rstrtmgr, "RmEndSession");
    pRmJoinSession = (fn_RmJoinSession)load_fn(rstrtmgr, "RmJoinSession");
    pRmGetFilterList = (fn_RmGetFilterList)load_fn(rstrtmgr, "RmGetFilterList");
    pRmAddFilter = (fn_RmAddFilter)load_fn(rstrtmgr, "RmAddFilter");
    pRmRemoveFilter = (fn_RmRemoveFilter)load_fn(rstrtmgr, "RmRemoveFilter");
    pRmCancelCurrentTask = (fn_RmCancelCurrentTask)load_fn(rstrtmgr, "RmCancelCurrentTask");

    hr = pMFStartup ? pMFStartup(MF_VERSION, MFSTARTUP_FULL) : E_FAIL;
    say("MFStartup", "%s", hr_str(hr));

    GetTempPathW(MAX_PATH, temp_dir);
    lstrcpyW(in_path, temp_dir);
    lstrcatW(in_path, L"r2_mf_test_in.wav");
    lstrcpyW(out_path, temp_dir);
    lstrcatW(out_path, L"r2_mf_test_out.wma");
    GetModuleFileNameW(NULL, module_path, MAX_PATH);

    if (make_wav())
    {
        src1 = open_source();
        src2 = open_source();
    }
    else
    {
        say(TOPOLOGY_NAME, "test WAV file not written");
    }

    test_profile();
    test_aggregate(src1, src2);
    test_topology(src1);
    test_sink();

    rm_start();
    rm_join_tests();
    rm_add_tests();
    rm_remove_tests();
    rm_list_tests();
    rm_cancel_tests();
    rm_end_tests();

    close_source(&src1);
    close_source(&src2);
    DeleteFileW(in_path);
    if (pMFShutdown) pMFShutdown();
    return 0;
}
