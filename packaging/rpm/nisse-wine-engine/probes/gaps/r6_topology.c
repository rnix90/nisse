/* SPDX-License-Identifier: LGPL-2.1-or-later */

/* Probe of the Media Foundation topology loader (IMFTopoLoader::Load).
 * One row = one topology built from the same set-up as Wine's topology test:
 * a source node with a mock media source and real stream descriptors, and an
 * output node holding a real sample grabber sink activate. */

#define COBJMACROS
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <windows.h>
#include <mfapi.h>
#include <mfidl.h>
#include <mferror.h>

static const GUID custom_attr = {0x5f2c9a10, 0x7b1e, 0x4c3d, {0x8a, 0x61, 0x2e, 0x9d, 0x4f, 0x01, 0x23, 0x45}};

static const GUID enumerate_attr = {0x6248c36d, 0x5d0b, 0x4f40, {0xa0, 0xbb, 0xb0, 0xb3, 0x05, 0xf7, 0x76, 0x98}};
static const GUID xvp_attr = {0x1967731f, 0xcd78, 0x42fc, {0xb0, 0x26, 0x09, 0x92, 0xa5, 0x6e, 0x56, 0x93}};

static IMFTopoLoader *loader;

/* Ring of text buffers, so one printf can show several results. */
static char ring[32][256];
static unsigned int ring_pos;

static char *tmp(void)
{
    ring_pos = (ring_pos + 1) % 32;
    return ring[ring_pos];
}

static const char *hr_name(HRESULT hr)
{
    switch (hr)
    {
        case S_OK: return "S_OK";
        case S_FALSE: return "S_FALSE";
        case E_FAIL: return "E_FAIL";
        case E_INVALIDARG: return "E_INVALIDARG";
        case E_POINTER: return "E_POINTER";
        case E_NOTIMPL: return "E_NOTIMPL";
        case E_NOINTERFACE: return "E_NOINTERFACE";
        case MF_E_INVALIDMEDIATYPE: return "MF_E_INVALIDMEDIATYPE";
        case MF_E_ATTRIBUTENOTFOUND: return "MF_E_ATTRIBUTENOTFOUND";
        case MF_E_NO_MORE_TYPES: return "MF_E_NO_MORE_TYPES";
        case MF_E_TOPO_CODEC_NOT_FOUND: return "MF_E_TOPO_CODEC_NOT_FOUND";
        case MF_E_TOPO_UNSUPPORTED: return "MF_E_TOPO_UNSUPPORTED";
        case MF_E_TOPO_SINK_ACTIVATES_UNSUPPORTED: return "MF_E_TOPO_SINK_ACTIVATES_UNSUPPORTED";
        case MF_E_TRANSFORM_NOT_POSSIBLE_FOR_CURRENT_MEDIATYPE_COMBINATION:
            return "MF_E_TRANSFORM_NOT_POSSIBLE_FOR_CURRENT_MEDIATYPE_COMBINATION";
        default: return "other";
    }
}

static char *hrs(HRESULT hr)
{
    char *s = tmp();
    sprintf(s, "%s", hr_name(hr));
    return s;
}

/* ---- mock media source: only what the loader needs ---- */

struct mock_source
{
    IMFMediaSource IMFMediaSource_iface;
    LONG refcount;
    IMFPresentationDescriptor *pd;
};

static struct mock_source *mock_from_iface(IMFMediaSource *iface)
{
    return CONTAINING_RECORD(iface, struct mock_source, IMFMediaSource_iface);
}

static HRESULT STDMETHODCALLTYPE mock_QueryInterface(IMFMediaSource *iface, REFIID riid, void **obj)
{
    if (IsEqualGUID(riid, &IID_IUnknown) || IsEqualGUID(riid, &IID_IMFMediaSource)
            || IsEqualGUID(riid, &IID_IMFMediaEventGenerator))
    {
        *obj = iface;
        IMFMediaSource_AddRef(iface);
        return S_OK;
    }
    *obj = NULL;
    return E_NOINTERFACE;
}

static ULONG STDMETHODCALLTYPE mock_AddRef(IMFMediaSource *iface)
{
    return InterlockedIncrement(&mock_from_iface(iface)->refcount);
}

static ULONG STDMETHODCALLTYPE mock_Release(IMFMediaSource *iface)
{
    struct mock_source *s = mock_from_iface(iface);
    ULONG ref = InterlockedDecrement(&s->refcount);

    if (!ref)
    {
        if (s->pd) IMFPresentationDescriptor_Release(s->pd);
        free(s);
    }
    return ref;
}

static HRESULT STDMETHODCALLTYPE mock_GetEvent(IMFMediaSource *iface, DWORD flags, IMFMediaEvent **event)
{
    return E_NOTIMPL;
}

static HRESULT STDMETHODCALLTYPE mock_BeginGetEvent(IMFMediaSource *iface, IMFAsyncCallback *callback, IUnknown *state)
{
    return E_NOTIMPL;
}

static HRESULT STDMETHODCALLTYPE mock_EndGetEvent(IMFMediaSource *iface, IMFAsyncResult *result, IMFMediaEvent **event)
{
    return E_NOTIMPL;
}

static HRESULT STDMETHODCALLTYPE mock_QueueEvent(IMFMediaSource *iface, MediaEventType type, REFGUID ext_type,
        HRESULT status, const PROPVARIANT *value)
{
    return E_NOTIMPL;
}

static HRESULT STDMETHODCALLTYPE mock_GetCharacteristics(IMFMediaSource *iface, DWORD *flags)
{
    return E_NOTIMPL;
}

static HRESULT STDMETHODCALLTYPE mock_CreatePresentationDescriptor(IMFMediaSource *iface,
        IMFPresentationDescriptor **pd)
{
    struct mock_source *s = mock_from_iface(iface);

    if (!s->pd)
    {
        *pd = NULL;
        return MF_E_NOT_INITIALIZED;
    }
    *pd = s->pd;
    IMFPresentationDescriptor_AddRef(s->pd);
    return S_OK;
}

static HRESULT STDMETHODCALLTYPE mock_Start(IMFMediaSource *iface, IMFPresentationDescriptor *pd,
        const GUID *time_format, const PROPVARIANT *start_position)
{
    return E_NOTIMPL;
}

static HRESULT STDMETHODCALLTYPE mock_Stop(IMFMediaSource *iface)
{
    return E_NOTIMPL;
}

static HRESULT STDMETHODCALLTYPE mock_Pause(IMFMediaSource *iface)
{
    return E_NOTIMPL;
}

static HRESULT STDMETHODCALLTYPE mock_Shutdown(IMFMediaSource *iface)
{
    return E_NOTIMPL;
}

static IMFMediaSourceVtbl mock_source_vtbl =
{
    .QueryInterface = mock_QueryInterface,
    .AddRef = mock_AddRef,
    .Release = mock_Release,
    .GetEvent = mock_GetEvent,
    .BeginGetEvent = mock_BeginGetEvent,
    .EndGetEvent = mock_EndGetEvent,
    .QueueEvent = mock_QueueEvent,
    .GetCharacteristics = mock_GetCharacteristics,
    .CreatePresentationDescriptor = mock_CreatePresentationDescriptor,
    .Start = mock_Start,
    .Stop = mock_Stop,
    .Pause = mock_Pause,
    .Shutdown = mock_Shutdown,
};

static IMFMediaSource *mock_create(IMFPresentationDescriptor *pd)
{
    struct mock_source *s = calloc(1, sizeof(*s));

    s->IMFMediaSource_iface.lpVtbl = &mock_source_vtbl;
    s->refcount = 1;
    s->pd = pd;
    if (pd) IMFPresentationDescriptor_AddRef(pd);
    return &s->IMFMediaSource_iface;
}

/* ---- sample grabber callback: a static object, never called by the loader ---- */

static IMFSampleGrabberSinkCallback grabber_cb;
static LONG grabber_refs = 1;

static HRESULT STDMETHODCALLTYPE cb_QueryInterface(IMFSampleGrabberSinkCallback *iface, REFIID riid, void **obj)
{
    if (IsEqualGUID(riid, &IID_IUnknown) || IsEqualGUID(riid, &IID_IMFSampleGrabberSinkCallback)
            || IsEqualGUID(riid, &IID_IMFClockStateSink))
    {
        *obj = iface;
        return S_OK;
    }
    *obj = NULL;
    return E_NOINTERFACE;
}

static ULONG STDMETHODCALLTYPE cb_AddRef(IMFSampleGrabberSinkCallback *iface)
{
    return InterlockedIncrement(&grabber_refs);
}

static ULONG STDMETHODCALLTYPE cb_Release(IMFSampleGrabberSinkCallback *iface)
{
    return InterlockedDecrement(&grabber_refs);
}

static HRESULT STDMETHODCALLTYPE cb_OnClockStart(IMFSampleGrabberSinkCallback *iface, MFTIME time, LONGLONG offset)
{
    return E_NOTIMPL;
}

static HRESULT STDMETHODCALLTYPE cb_OnClockStop(IMFSampleGrabberSinkCallback *iface, MFTIME time)
{
    return E_NOTIMPL;
}

static HRESULT STDMETHODCALLTYPE cb_OnClockPause(IMFSampleGrabberSinkCallback *iface, MFTIME time)
{
    return E_NOTIMPL;
}

static HRESULT STDMETHODCALLTYPE cb_OnClockRestart(IMFSampleGrabberSinkCallback *iface, MFTIME time)
{
    return E_NOTIMPL;
}

static HRESULT STDMETHODCALLTYPE cb_OnClockSetRate(IMFSampleGrabberSinkCallback *iface, MFTIME time, float rate)
{
    return E_NOTIMPL;
}

static HRESULT STDMETHODCALLTYPE cb_OnSetPresentationClock(IMFSampleGrabberSinkCallback *iface,
        IMFPresentationClock *clock)
{
    return E_NOTIMPL;
}

static HRESULT STDMETHODCALLTYPE cb_OnProcessSample(IMFSampleGrabberSinkCallback *iface, REFGUID major,
        DWORD flags, LONGLONG time, LONGLONG duration, const BYTE *buffer, DWORD size)
{
    return E_NOTIMPL;
}

static HRESULT STDMETHODCALLTYPE cb_OnShutdown(IMFSampleGrabberSinkCallback *iface)
{
    return E_NOTIMPL;
}

static IMFSampleGrabberSinkCallbackVtbl cb_vtbl =
{
    .QueryInterface = cb_QueryInterface,
    .AddRef = cb_AddRef,
    .Release = cb_Release,
    .OnClockStart = cb_OnClockStart,
    .OnClockStop = cb_OnClockStop,
    .OnClockPause = cb_OnClockPause,
    .OnClockRestart = cb_OnClockRestart,
    .OnClockSetRate = cb_OnClockSetRate,
    .OnSetPresentationClock = cb_OnSetPresentationClock,
    .OnProcessSample = cb_OnProcessSample,
    .OnShutdown = cb_OnShutdown,
};

/* ---- media types ---- */

enum { T_PCM44, T_PCM48, T_F44, T_PCM44S, T_PCM48S };

struct tdesc
{
    const GUID *sub;
    UINT32 ch, sps, bits, block;
};

static const struct tdesc tdescs[] =
{
    {&MFAudioFormat_PCM, 1, 44100, 8, 1},
    {&MFAudioFormat_PCM, 1, 48000, 8, 1},
    {&MFAudioFormat_Float, 1, 44100, 32, 4},
    {&MFAudioFormat_PCM, 2, 44100, 16, 4},
    {&MFAudioFormat_PCM, 2, 48000, 16, 4},
};

static const char *tdesc_names[] = {"pcm44", "pcm48", "float44", "pcm44s", "pcm48s"};

static IMFMediaType *make_type(int t)
{
    const struct tdesc *d = &tdescs[t];
    IMFMediaType *mt = NULL;

    MFCreateMediaType(&mt);
    IMFMediaType_SetGUID(mt, &MF_MT_MAJOR_TYPE, &MFMediaType_Audio);
    IMFMediaType_SetGUID(mt, &MF_MT_SUBTYPE, d->sub);
    IMFMediaType_SetUINT32(mt, &MF_MT_AUDIO_NUM_CHANNELS, d->ch);
    IMFMediaType_SetUINT32(mt, &MF_MT_AUDIO_SAMPLES_PER_SECOND, d->sps);
    IMFMediaType_SetUINT32(mt, &MF_MT_AUDIO_BITS_PER_SAMPLE, d->bits);
    IMFMediaType_SetUINT32(mt, &MF_MT_AUDIO_BLOCK_ALIGNMENT, d->block);
    IMFMediaType_SetUINT32(mt, &MF_MT_AUDIO_AVG_BYTES_PER_SECOND, d->sps * d->block);
    return mt;
}

/* Short text for a media type: subtype, channels, samples per second. */
static char *describe_type(IMFMediaType *mt)
{
    GUID sub = GUID_NULL;
    UINT32 ch = 0, sps = 0;
    const char *name = "other";
    char *s = tmp();

    IMFMediaType_GetGUID(mt, &MF_MT_SUBTYPE, &sub);
    IMFMediaType_GetUINT32(mt, &MF_MT_AUDIO_NUM_CHANNELS, &ch);
    IMFMediaType_GetUINT32(mt, &MF_MT_AUDIO_SAMPLES_PER_SECOND, &sps);
    if (IsEqualGUID(&sub, &MFAudioFormat_PCM)) name = "pcm";
    else if (IsEqualGUID(&sub, &MFAudioFormat_Float)) name = "float";
    sprintf(s, "%s/%u/%u", name, ch, sps);
    return s;
}

/* Preferred type of input 0 or output 0 of a node, with the result code. */
static char *pref(IMFTopologyNode *node, BOOL output)
{
    IMFMediaType *mt = NULL;
    HRESULT hr;
    char *s = tmp();

    if (!node) return "no-node";
    hr = output ? IMFTopologyNode_GetOutputPrefType(node, 0, &mt)
            : IMFTopologyNode_GetInputPrefType(node, 0, &mt);
    if (hr == S_OK)
    {
        sprintf(s, "S_OK:%s", describe_type(mt));
        IMFMediaType_Release(mt);
    }
    else
        sprintf(s, "%s", hrs(hr));
    return s;
}

/* Attribute of a topology as a number, or the result code when missing. */
static char *topo_u32(IMFTopology *t, REFGUID key)
{
    UINT32 v = 0xdeadbeef;
    HRESULT hr = IMFTopology_GetUINT32(t, key, &v);
    char *s = tmp();

    if (hr == S_OK) sprintf(s, "%u", v);
    else if (hr == MF_E_ATTRIBUTENOTFOUND) sprintf(s, "-");
    else sprintf(s, "E%lx", (unsigned long)hr);
    return s;
}

/* ---- mock stream sink with its media type handler ---- */

struct mock_sink
{
    IMFStreamSink IMFStreamSink_iface;
    IMFMediaTypeHandler handler_iface;
    LONG refcount;
    IMFMediaType *type;     /* the only type the sink accepts */
    IMFMediaType *current;  /* set by SetCurrentMediaType, or NULL */
};

static struct mock_sink *sink_from_stream(IMFStreamSink *iface)
{
    return CONTAINING_RECORD(iface, struct mock_sink, IMFStreamSink_iface);
}

static struct mock_sink *sink_from_handler(IMFMediaTypeHandler *iface)
{
    return CONTAINING_RECORD(iface, struct mock_sink, handler_iface);
}

static HRESULT STDMETHODCALLTYPE sink_QueryInterface(IMFStreamSink *iface, REFIID riid, void **obj)
{
    if (IsEqualGUID(riid, &IID_IUnknown) || IsEqualGUID(riid, &IID_IMFStreamSink)
            || IsEqualGUID(riid, &IID_IMFMediaEventGenerator))
    {
        *obj = iface;
        IMFStreamSink_AddRef(iface);
        return S_OK;
    }
    *obj = NULL;
    return E_NOINTERFACE;
}

static ULONG STDMETHODCALLTYPE sink_AddRef(IMFStreamSink *iface)
{
    return InterlockedIncrement(&sink_from_stream(iface)->refcount);
}

static ULONG STDMETHODCALLTYPE sink_Release(IMFStreamSink *iface)
{
    struct mock_sink *s = sink_from_stream(iface);
    ULONG ref = InterlockedDecrement(&s->refcount);

    if (!ref)
    {
        if (s->current) IMFMediaType_Release(s->current);
        IMFMediaType_Release(s->type);
        free(s);
    }
    return ref;
}

static HRESULT STDMETHODCALLTYPE sink_GetEvent(IMFStreamSink *iface, DWORD flags, IMFMediaEvent **event)
{
    return E_NOTIMPL;
}

static HRESULT STDMETHODCALLTYPE sink_BeginGetEvent(IMFStreamSink *iface, IMFAsyncCallback *callback, IUnknown *state)
{
    return E_NOTIMPL;
}

static HRESULT STDMETHODCALLTYPE sink_EndGetEvent(IMFStreamSink *iface, IMFAsyncResult *result, IMFMediaEvent **event)
{
    return E_NOTIMPL;
}

static HRESULT STDMETHODCALLTYPE sink_QueueEvent(IMFStreamSink *iface, MediaEventType type, REFGUID ext_type,
        HRESULT status, const PROPVARIANT *value)
{
    return E_NOTIMPL;
}

static HRESULT STDMETHODCALLTYPE sink_GetMediaTypeHandler(IMFStreamSink *iface, IMFMediaTypeHandler **handler)
{
    struct mock_sink *s = sink_from_stream(iface);

    *handler = &s->handler_iface;
    IMFMediaTypeHandler_AddRef(*handler);
    return S_OK;
}

static HRESULT STDMETHODCALLTYPE sink_ProcessSample(IMFStreamSink *iface, IMFSample *sample)
{
    return E_NOTIMPL;
}

static HRESULT STDMETHODCALLTYPE sink_PlaceMarker(IMFStreamSink *iface, MFSTREAMSINK_MARKER_TYPE type,
        const PROPVARIANT *value, const PROPVARIANT *context)
{
    return E_NOTIMPL;
}

static HRESULT STDMETHODCALLTYPE sink_Flush(IMFStreamSink *iface)
{
    return E_NOTIMPL;
}

static IMFStreamSinkVtbl mock_stream_sink_vtbl =
{
    .QueryInterface = sink_QueryInterface,
    .AddRef = sink_AddRef,
    .Release = sink_Release,
    .GetEvent = sink_GetEvent,
    .BeginGetEvent = sink_BeginGetEvent,
    .EndGetEvent = sink_EndGetEvent,
    .QueueEvent = sink_QueueEvent,
    .GetMediaTypeHandler = sink_GetMediaTypeHandler,
    .ProcessSample = sink_ProcessSample,
    .PlaceMarker = sink_PlaceMarker,
    .Flush = sink_Flush,
};

static HRESULT STDMETHODCALLTYPE handler_QueryInterface(IMFMediaTypeHandler *iface, REFIID riid, void **obj)
{
    struct mock_sink *s = sink_from_handler(iface);

    if (IsEqualGUID(riid, &IID_IUnknown) || IsEqualGUID(riid, &IID_IMFMediaTypeHandler))
    {
        *obj = iface;
        InterlockedIncrement(&s->refcount);
        return S_OK;
    }
    *obj = NULL;
    return E_NOINTERFACE;
}

static ULONG STDMETHODCALLTYPE handler_AddRef(IMFMediaTypeHandler *iface)
{
    return InterlockedIncrement(&sink_from_handler(iface)->refcount);
}

static ULONG STDMETHODCALLTYPE handler_Release(IMFMediaTypeHandler *iface)
{
    return sink_Release(&sink_from_handler(iface)->IMFStreamSink_iface);
}

static HRESULT STDMETHODCALLTYPE handler_IsMediaTypeSupported(IMFMediaTypeHandler *iface, IMFMediaType *type,
        IMFMediaType **type_out)
{
    struct mock_sink *s = sink_from_handler(iface);
    DWORD flags = 0;

    if (type_out) *type_out = NULL;
    if (IMFMediaType_IsEqual(type, s->type, &flags) == S_OK)
        return S_OK;
    return MF_E_INVALIDMEDIATYPE;
}

static HRESULT STDMETHODCALLTYPE handler_GetMediaTypeCount(IMFMediaTypeHandler *iface, DWORD *count)
{
    *count = 1;
    return S_OK;
}

static HRESULT STDMETHODCALLTYPE handler_GetMediaTypeByIndex(IMFMediaTypeHandler *iface, DWORD index,
        IMFMediaType **type)
{
    struct mock_sink *s = sink_from_handler(iface);

    if (index)
    {
        *type = NULL;
        return MF_E_NO_MORE_TYPES;
    }
    *type = s->type;
    IMFMediaType_AddRef(s->type);
    return S_OK;
}

static HRESULT STDMETHODCALLTYPE handler_SetCurrentMediaType(IMFMediaTypeHandler *iface, IMFMediaType *type)
{
    struct mock_sink *s = sink_from_handler(iface);
    DWORD flags = 0;

    if (IMFMediaType_IsEqual(type, s->type, &flags) != S_OK)
        return MF_E_INVALIDMEDIATYPE;
    if (s->current) IMFMediaType_Release(s->current);
    s->current = type;
    IMFMediaType_AddRef(type);
    return S_OK;
}

static HRESULT STDMETHODCALLTYPE handler_GetCurrentMediaType(IMFMediaTypeHandler *iface, IMFMediaType **type)
{
    struct mock_sink *s = sink_from_handler(iface);

    if (!s->current)
    {
        *type = NULL;
        return MF_E_NOT_INITIALIZED;
    }
    *type = s->current;
    IMFMediaType_AddRef(s->current);
    return S_OK;
}

static HRESULT STDMETHODCALLTYPE handler_GetMajorType(IMFMediaTypeHandler *iface, GUID *major)
{
    *major = MFMediaType_Audio;
    return S_OK;
}

static IMFMediaTypeHandlerVtbl mock_handler_vtbl =
{
    .QueryInterface = handler_QueryInterface,
    .AddRef = handler_AddRef,
    .Release = handler_Release,
    .IsMediaTypeSupported = handler_IsMediaTypeSupported,
    .GetMediaTypeCount = handler_GetMediaTypeCount,
    .GetMediaTypeByIndex = handler_GetMediaTypeByIndex,
    .SetCurrentMediaType = handler_SetCurrentMediaType,
    .GetCurrentMediaType = handler_GetCurrentMediaType,
    .GetMajorType = handler_GetMajorType,
};

/* Takes its own reference to type. */
static IMFStreamSink *mock_sink_create(IMFMediaType *type)
{
    struct mock_sink *s = calloc(1, sizeof(*s));

    s->IMFStreamSink_iface.lpVtbl = &mock_stream_sink_vtbl;
    s->handler_iface.lpVtbl = &mock_handler_vtbl;
    s->refcount = 1;
    s->type = type;
    IMFMediaType_AddRef(type);
    return &s->IMFStreamSink_iface;
}

/* ---- one row ---- */

struct cfg
{
    int src_types[2];
    int src_count;
    int current;      /* current type of the source stream, or -1 */
    int src_node;     /* 1: add the source node */
    int src_source;   /* 1: MF_TOPONODE_SOURCE set */
    int src_pd;       /* 1: MF_TOPONODE_PRESENTATION_DESCRIPTOR set */
    int src_sd;       /* 1: MF_TOPONODE_STREAM_DESCRIPTOR set */
    int src_method;   /* MF_TOPONODE_CONNECT_METHOD of the source node, or -1 */
    int sink_node;    /* 1: add the output node */
    int sink_type;    /* media type of the sink object on the output node, or -1 for no object */
    int sink_kind;    /* 0: mock stream sink, 1: sample grabber sink activate */
    int sink_method;  /* MF_TOPONODE_CONNECT_METHOD of the output node, or -1 */
    int connect;      /* 1: connect source output 0 to sink input 0 */
    int enumerate;    /* MF_TOPOLOGY_ENUMERATE_SOURCE_TYPES set before load, or -1 */
    int xvp;          /* MF_TOPOLOGY_ENABLE_XVP_FOR_PLAYBACK set before load, or -1 */
    int custom;       /* private UINT32 attribute on the topology, or -1 */
    int preset;       /* MF_TOPOLOGY_RESOLUTION_STATUS set before load, or -1 */
    int reload;       /* 1: load the same topology a second time */
};

static const char *short_method(int m)
{
    switch (m)
    {
        case -1: return "-";
        case MF_CONNECT_DIRECT: return "d";
        case MF_CONNECT_ALLOW_CONVERTER: return "c";
        case MF_CONNECT_ALLOW_DECODER: return "x";
        case MF_CONNECT_RESOLVE_INDEPENDENT_OUTPUTTYPES: return "i";
        default: return "?";
    }
}

static char *describe(const struct cfg *c)
{
    char *s = tmp();
    char *p = s;
    int i;

    p += sprintf(p, "s=");
    for (i = 0; i < c->src_count; ++i)
        p += sprintf(p, "%s%s", i ? "+" : "", tdesc_names[c->src_types[i]]);
    p += sprintf(p, " cur=%s", c->current < 0 ? "-" : tdesc_names[c->current]);
    p += sprintf(p, " f=%d%d%d%d sm=%s", c->src_node, c->src_source, c->src_pd, c->src_sd,
            short_method(c->src_method));
    p += sprintf(p, " k=%s%s sk=%s cn=%d", c->sink_node ? "o" : "-",
            c->sink_type < 0 ? "-" : tdesc_names[c->sink_type], short_method(c->sink_method), c->connect);
    p += sprintf(p, " en=%d xv=%d cu=%d pr=%d", c->enumerate, c->xvp, c->custom, c->preset);
    return s;
}

static void run(const char *id, const struct cfg *c)
{
    IMFTopology *topo = NULL, *full = NULL, *full2 = NULL;
    IMFTopologyNode *src = NULL, *sink = NULL, *rsrc = NULL, *rsink = NULL;
    IMFPresentationDescriptor *pd = NULL;
    IMFStreamDescriptor *sd = NULL;
    IMFMediaSource *source = NULL;
    IMFActivate *act = NULL;
    IMFStreamSink *stream_sink = NULL;
    IMFMediaType *enum_types[2] = {NULL, NULL};
    IMFMediaType *grab_type = NULL, *cur = NULL;
    IMFMediaTypeHandler *handler = NULL;
    TOPOID src_id = 0, sink_id = 0;
    UINT32 in_count = 0, in_after = 0, full_count = 0;
    WORD full_nodes = 0;
    HRESULT hr = E_FAIL, hr2 = S_OK;
    char *out_state = "-";
    char *full2_state = "-";
    int i;

    MFCreateTopology(&topo);

    for (i = 0; i < c->src_count; ++i)
        enum_types[i] = make_type(c->src_types[i]);

    if (c->src_node)
    {
        MFCreateStreamDescriptor(0, c->src_count, enum_types, &sd);
        if (c->current >= 0)
        {
            cur = make_type(c->current);
            IMFStreamDescriptor_GetMediaTypeHandler(sd, &handler);
            IMFMediaTypeHandler_SetCurrentMediaType(handler, cur);
            IMFMediaTypeHandler_Release(handler);
            handler = NULL;
        }
        MFCreatePresentationDescriptor(1, &sd, &pd);
        if (c->src_source) source = mock_create(pd);

        MFCreateTopologyNode(MF_TOPOLOGY_SOURCESTREAM_NODE, &src);
        if (source) IMFTopologyNode_SetUnknown(src, &MF_TOPONODE_SOURCE, (IUnknown *)source);
        if (c->src_sd) IMFTopologyNode_SetUnknown(src, &MF_TOPONODE_STREAM_DESCRIPTOR, (IUnknown *)sd);
        if (c->src_pd) IMFTopologyNode_SetUnknown(src, &MF_TOPONODE_PRESENTATION_DESCRIPTOR, (IUnknown *)pd);
        if (c->src_method >= 0) IMFTopologyNode_SetUINT32(src, &MF_TOPONODE_CONNECT_METHOD, c->src_method);
        IMFTopology_AddNode(topo, src);
        IMFTopologyNode_GetTopoNodeID(src, &src_id);
    }

    if (c->sink_node)
    {
        MFCreateTopologyNode(MF_TOPOLOGY_OUTPUT_NODE, &sink);
        if (c->sink_type >= 0)
        {
            grab_type = make_type(c->sink_type);
            if (c->sink_kind == 1)
            {
                MFCreateSampleGrabberSinkActivate(grab_type, &grabber_cb, &act);
                IMFTopologyNode_SetObject(sink, (IUnknown *)act);
            }
            else
            {
                stream_sink = mock_sink_create(grab_type);
                IMFTopologyNode_SetObject(sink, (IUnknown *)stream_sink);
            }
        }
        if (c->sink_method >= 0) IMFTopologyNode_SetUINT32(sink, &MF_TOPONODE_CONNECT_METHOD, c->sink_method);
        IMFTopology_AddNode(topo, sink);
        IMFTopologyNode_GetTopoNodeID(sink, &sink_id);
    }

    if (c->connect && src && sink)
        IMFTopologyNode_ConnectOutput(src, 0, sink, 0);

    if (c->enumerate >= 0) IMFTopology_SetUINT32(topo, &enumerate_attr, c->enumerate);
    if (c->xvp >= 0) IMFTopology_SetUINT32(topo, &xvp_attr, c->xvp);
    if (c->custom >= 0) IMFTopology_SetUINT32(topo, &custom_attr, c->custom);
    if (c->preset >= 0) IMFTopology_SetUINT32(topo, &MF_TOPOLOGY_RESOLUTION_STATUS, c->preset);

    IMFTopology_GetCount(topo, &in_count);
    hr = IMFTopoLoader_Load(loader, topo, &full, NULL);
    IMFTopology_GetCount(topo, &in_after);

    if (!full) out_state = "null";
    else if (full == topo) out_state = "same";
    else out_state = "new";

    if (full && hr == S_OK)
    {
        IMFTopology_GetCount(full, &full_count);
        IMFTopology_GetNodeCount(full, &full_nodes);
        if (src) IMFTopology_GetNodeByID(full, src_id, &rsrc);
        if (sink) IMFTopology_GetNodeByID(full, sink_id, &rsink);
    }

    if (c->reload)
    {
        hr2 = IMFTopoLoader_Load(loader, topo, &full2, NULL);
        if (!full2) full2_state = "null";
        else full2_state = "new";
    }

    {
        char *status = topo_u32(full ? full : topo, &MF_TOPOLOGY_RESOLUTION_STATUS);
        char *enumerate = topo_u32(full ? full : topo, &enumerate_attr);
        char *xvp = topo_u32(full ? full : topo, &xvp_attr);
        char *custom = topo_u32(full ? full : topo, &custom_attr);
        char *sp_out = "-";
        char *orig_sk = "-";
        char *res_sp = "-";
        char *res_sk = "-";
        char *r2 = "-";

        if (rsrc) res_sp = pref(rsrc, TRUE);
        if (rsink) res_sk = pref(rsink, FALSE);
        if (sink) orig_sk = pref(sink, FALSE);
        if (src) sp_out = pref(src, TRUE);
        if (c->reload)
        {
            char *t = tmp();
            if (hr2 == S_OK && full2) sprintf(t, "%s/count=%u/status=%s", hrs(hr2), 0u, topo_u32(full2, &MF_TOPOLOGY_RESOLUTION_STATUS));
            else sprintf(t, "%s/%s", hrs(hr2), full2_state);
            r2 = t;
        }

        (void)sp_out; (void)res_sp; (void)orig_sk;
        printf("%s %s -> %s %s in=%u/%u full=%u/%u st=%s en=%s xv=%s cu=%s sk=%s%s\n",
               id, describe(c), hrs(hr), out_state, in_count, in_after, full_count, full_nodes,
               status, enumerate, xvp, custom, res_sk, c->reload ? r2 : "");
    }

    if (full2) IMFTopology_Release(full2);
    if (rsrc) IMFTopologyNode_Release(rsrc);
    if (rsink) IMFTopologyNode_Release(rsink);
    if (full) IMFTopology_Release(full);
    if (act) IMFActivate_Release(act);
    if (stream_sink) IMFStreamSink_Release(stream_sink);
    if (grab_type) IMFMediaType_Release(grab_type);
    if (cur) IMFMediaType_Release(cur);
    if (sink) IMFTopologyNode_Release(sink);
    if (src) IMFTopologyNode_Release(src);
    if (sd) IMFStreamDescriptor_Release(sd);
    if (pd) IMFPresentationDescriptor_Release(pd);
    if (source) IMFMediaSource_Release(source);
    for (i = 0; i < c->src_count; ++i)
        if (enum_types[i]) IMFMediaType_Release(enum_types[i]);
    if (topo) IMFTopology_Release(topo);
}

/* Base row: one PCM 44100 mono source, connected direct to a grabber of the same type. */
#define ROW(id, ...) run(id, &(const struct cfg){ \
        .src_types = {T_PCM44, T_PCM44}, .src_count = 1, .current = -1, \
        .src_node = 1, .src_source = 1, .src_pd = 1, .src_sd = 1, .src_method = -1, \
        .sink_node = 1, .sink_type = T_PCM44, .sink_kind = 0, .sink_method = -1, .connect = 1, \
        .enumerate = -1, .xvp = -1, .custom = -1, .preset = -1, .reload = 0, \
        __VA_ARGS__ })

int main(void)
{
    HRESULT hr;

    setvbuf(stdout, NULL, _IONBF, 0);

    grabber_cb.lpVtbl = &cb_vtbl;

    hr = MFStartup(MF_VERSION, MFSTARTUP_FULL);
    if (FAILED(hr))
    {
        printf("MFStartup: hr=%s\n", hrs(hr));
        return 1;
    }
    hr = MFCreateTopoLoader(&loader);
    if (FAILED(hr))
    {
        printf("MFCreateTopoLoader: hr=%s\n", hrs(hr));
        MFShutdown();
        return 1;
    }

    /* Cause A rows: attributes and status of the resolved topology. */
    ROW("A01", .sink_method = MF_CONNECT_DIRECT);
    ROW("A02", .src_method = MF_CONNECT_DIRECT, .sink_method = MF_CONNECT_DIRECT);
    ROW("A03", .enumerate = 0);
    ROW("A04", .enumerate = 1);
    ROW("A05", .xvp = 0);
    ROW("A06", .xvp = 1);
    ROW("A07", .enumerate = 1, .xvp = 1);
    ROW("A08", .custom = 7);
    ROW("A09", .preset = 0);
    ROW("A10", .preset = 5);
    ROW("A11", .preset = 5, .enumerate = 1);
    ROW("A12", .src_method = MF_CONNECT_ALLOW_CONVERTER);
    ROW("A13", .sink_method = MF_CONNECT_ALLOW_CONVERTER);
    ROW("A14", .sink_method = MF_CONNECT_ALLOW_DECODER);
    ROW("A15", .src_count = 2, .src_types = {T_PCM44, T_F44});
    ROW("A16", .current = T_PCM44);
    ROW("A17", .current = T_F44);
    ROW("A18", .src_count = 1, .src_types = {T_PCM48}, .sink_type = T_PCM44, .sink_method = MF_CONNECT_ALLOW_CONVERTER);
    ROW("A19", .src_count = 1, .src_types = {T_PCM48}, .sink_type = T_PCM44, .sink_method = MF_CONNECT_ALLOW_CONVERTER,
            .enumerate = 1);
    ROW("A20", .reload = 1);
    ROW("A21", .sink_type = T_PCM48);
    ROW("A25", .connect = 0);
    ROW("A27", .custom = 7, .preset = 5, .enumerate = 1, .xvp = 1);

    /* Cause B rows: preferred types on the resolved sink and source. */
    ROW("B01", .sink_method = MF_CONNECT_DIRECT);
    ROW("B02", .src_types = {T_F44}, .sink_type = T_F44, .sink_method = MF_CONNECT_DIRECT);
    ROW("B03", .src_types = {T_PCM48}, .sink_type = T_PCM48, .sink_method = MF_CONNECT_DIRECT);
    ROW("B04", .src_types = {T_PCM48}, .sink_type = T_PCM44, .sink_method = MF_CONNECT_ALLOW_CONVERTER);
    ROW("B05", .src_count = 2, .src_types = {T_PCM44, T_PCM48}, .sink_type = T_PCM48);
    ROW("B06", .src_count = 2, .src_types = {T_PCM48, T_PCM44}, .sink_type = T_PCM44);
    ROW("B07", .src_count = 2, .src_types = {T_PCM44, T_PCM48}, .sink_type = T_PCM48, .current = T_PCM48, .enumerate = 1);
    ROW("B08", .enumerate = 1);
    ROW("B09", .sink_method = MF_CONNECT_ALLOW_CONVERTER);
    ROW("B10", .src_method = MF_CONNECT_DIRECT, .sink_method = MF_CONNECT_DIRECT);
    ROW("B11", .src_method = MF_CONNECT_ALLOW_CONVERTER, .sink_type = T_PCM48, .sink_method = MF_CONNECT_DIRECT);
    ROW("B12", .src_types = {T_PCM44S}, .sink_type = T_PCM44S, .sink_method = MF_CONNECT_DIRECT);
    ROW("B13", .src_types = {T_PCM48S}, .sink_type = T_PCM44S, .sink_method = MF_CONNECT_ALLOW_CONVERTER);
    ROW("B14", .sink_type = T_F44, .sink_method = MF_CONNECT_ALLOW_CONVERTER);
    ROW("B15", .src_types = {T_F44}, .sink_type = T_PCM44, .sink_method = MF_CONNECT_ALLOW_CONVERTER);
    ROW("B16", .sink_type = -1, .sink_method = MF_CONNECT_DIRECT);
    ROW("B17", .sink_type = T_PCM48, .sink_method = MF_CONNECT_DIRECT);
    ROW("B18", .src_types = {T_PCM48}, .current = T_PCM44, .enumerate = 0);
    ROW("B19", .current = T_PCM48, .sink_type = T_PCM48, .enumerate = 1);
    ROW("B20", .reload = 1, .sink_method = MF_CONNECT_DIRECT);
    ROW("B22", .src_method = MF_CONNECT_ALLOW_DECODER, .sink_method = MF_CONNECT_DIRECT);
    ROW("B23", .src_count = 2, .src_types = {T_PCM48, T_PCM44}, .sink_type = T_PCM44, .sink_method = MF_CONNECT_ALLOW_CONVERTER);
    ROW("B24", .src_count = 2, .src_types = {T_F44, T_PCM44}, .sink_type = T_PCM44, .sink_method = MF_CONNECT_ALLOW_CONVERTER);

    /* Cause C rows: sink objects that are not connected, and empty topologies. */

    /* Cause C rows, sample grabber sink activates. */

    ROW("A28", .src_count = 1, .src_types = {T_PCM48}, .sink_method = MF_CONNECT_ALLOW_CONVERTER, .preset = 5, .custom = 7);
    ROW("B25", .sink_type = -1, .src_types = {T_PCM48}, .sink_method = MF_CONNECT_ALLOW_CONVERTER);
    if (loader) IMFTopoLoader_Release(loader);
    MFShutdown();
    return 0;
}
