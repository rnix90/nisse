/* SPDX-License-Identifier: LGPL-2.1-or-later */
/*
 * Tests MFCreateMediaBufferWrapper, MFCreatePropertiesFromMediaType,
 * MFCreateMediaTypeFromProperties, MFGetSupportedSchemes and
 * MFGetSupportedMimeTypes. Prints only results that do not depend on the machine.
 */

#define COBJMACROS
#include <windows.h>
#include <mfapi.h>
#include <mfidl.h>
#include <mferror.h>
#include <propidl.h>
#include <propsys.h>
#include <stdio.h>
#include <wchar.h>

typedef HRESULT (WINAPI *PFN_MFStartup)(ULONG version, DWORD flags);
typedef HRESULT (WINAPI *PFN_MFShutdown)(void);
typedef HRESULT (WINAPI *PFN_MFCreateMemoryBuffer)(DWORD max_length, IMFMediaBuffer **buffer);
typedef HRESULT (WINAPI *PFN_MFCreateMediaType)(IMFMediaType **type);
typedef HRESULT (WINAPI *PFN_MFCreateAttributes)(IMFAttributes **attributes, UINT32 size);
typedef HRESULT (WINAPI *PFN_MFCreateMediaBufferWrapper)(IMFMediaBuffer *buffer, DWORD offset,
        DWORD length, IMFMediaBuffer **wrapper);
typedef HRESULT (WINAPI *PFN_MFCreatePropertiesFromMediaType)(IMFMediaType *type, REFIID riid, void **ppv);
typedef HRESULT (WINAPI *PFN_MFCreateMediaTypeFromProperties)(IUnknown *punk, IMFMediaType **type);
typedef HRESULT (WINAPI *PFN_MFGetSupportedSchemes)(PROPVARIANT *schemes);
typedef HRESULT (WINAPI *PFN_MFGetSupportedMimeTypes)(PROPVARIANT *mime_types);

static PFN_MFStartup pMFStartup;
static PFN_MFShutdown pMFShutdown;
static PFN_MFCreateMemoryBuffer pMFCreateMemoryBuffer;
static PFN_MFCreateMediaType pMFCreateMediaType;
static PFN_MFCreateAttributes pMFCreateAttributes;
static PFN_MFCreateMediaBufferWrapper pMFCreateMediaBufferWrapper;
static PFN_MFCreatePropertiesFromMediaType pMFCreatePropertiesFromMediaType;
static PFN_MFCreateMediaTypeFromProperties pMFCreateMediaTypeFromProperties;
static PFN_MFGetSupportedSchemes pMFGetSupportedSchemes;
static PFN_MFGetSupportedMimeTypes pMFGetSupportedMimeTypes;

/* Marks an output pointer that the function must overwrite. */
#define SENTINEL ((void *)(ULONG_PTR)1)

static const char *hrs(HRESULT hr)
{
    static char buf[32];

    switch (hr)
    {
    case S_OK: return "S_OK";
    case E_POINTER: return "E_POINTER";
    case E_INVALIDARG: return "E_INVALIDARG";
    case E_NOINTERFACE: return "E_NOINTERFACE";
    case E_NOTIMPL: return "E_NOTIMPL";
    case MF_E_INVALIDREQUEST: return "MF_E_INVALIDREQUEST";
    case MF_E_ATTRIBUTENOTFOUND: return "MF_E_ATTRIBUTENOTFOUND";
    default: break;
    }
    sprintf(buf, "0x%08lX", (unsigned long)hr);
    return buf;
}

/* Describes an output pointer left by a call: untouched, NULL or set. */
static const char *outstate(void *p)
{
    if (p == SENTINEL) return "unchanged";
    if (!p) return "NULL";
    return "set";
}

/* Checks that count bytes at p hold the pattern value base+i. */
static BOOL bytes_match(const BYTE *p, DWORD count, DWORD base)
{
    DWORD i;

    for (i = 0; i < count; i++)
        if (p[i] != (BYTE)(base + i))
            return FALSE;
    return TRUE;
}

/* Returns the reference count of an object, leaving it unchanged. */
static LONG refs(IUnknown *obj)
{
    ULONG n = IUnknown_AddRef(obj);

    IUnknown_Release(obj);
    return (LONG)n - 1;
}

/* Runs MFCreateMediaBufferWrapper on src and prints the result and the wrapper's behavior. */
static void wrap_case(IMFMediaBuffer *src, DWORD base, DWORD off, DWORD len, int do_lock)
{
    IMFMediaBuffer *w = (IMFMediaBuffer *)SENTINEL;
    HRESULT hr = pMFCreateMediaBufferWrapper(src, off, len, &w);
    HRESULT hc, hm, hl, hu;
    DWORD cur = 0, max = 0, lmax = 0, lcur = 0;
    BYTE *p = NULL;

    printf("MFCreateMediaBufferWrapper offset %lu length %lu: %s", (unsigned long)off,
            (unsigned long)len, hrs(hr));
    if (FAILED(hr))
    {
        printf(", ppBuffer %s\n", outstate(w));
        return;
    }

    hc = IMFMediaBuffer_GetCurrentLength(w, &cur);
    hm = IMFMediaBuffer_GetMaxLength(w, &max);
    printf(", GetCurrentLength %lu %s, GetMaxLength %lu %s", (unsigned long)cur, hrs(hc),
            (unsigned long)max, hrs(hm));

    if (!do_lock)
    {
        printf(", Lock not called\n");
        IMFMediaBuffer_Release(w);
        return;
    }
    hl = IMFMediaBuffer_Lock(w, &p, &lmax, &lcur);
    if (SUCCEEDED(hl))
    {
        printf(", Lock %s max %lu current %lu bytes %s", hrs(hl), (unsigned long)lmax,
                (unsigned long)lcur, (lcur == 0 || bytes_match(p, lcur, base + off)) ? "match" : "differ");
        hu = IMFMediaBuffer_Unlock(w);
        printf(", Unlock %s", hrs(hu));
    }
    else
        printf(", Lock %s", hrs(hl));
    printf("\n");

    IMFMediaBuffer_Release(w);
}

/* Queries one interface and releases it on success. */
static HRESULT qi(IUnknown *obj, REFIID iid)
{
    void *p = NULL;
    HRESULT hr = IUnknown_QueryInterface(obj, iid, &p);

    if (SUCCEEDED(hr) && p)
        IUnknown_Release((IUnknown *)p);
    return hr;
}

static void wrapper_tests(void)
{
    IMFMediaBuffer *orig = NULL, *orig0 = NULL, *w = NULL, *w2 = NULL;
    BYTE *p = NULL;
    DWORD max = 0, cur = 0, i;
    LONG before, after;
    ULONG n1, n2;
    HRESULT hr;

    hr = pMFCreateMemoryBuffer(16, &orig);
    if (FAILED(hr))
    {
        printf("MFCreateMemoryBuffer(16): %s\n", hrs(hr));
        return;
    }
    /* Pattern: byte i holds i, valid data 12 bytes. */
    IMFMediaBuffer_Lock(orig, &p, &max, &cur);
    for (i = 0; i < 16; i++)
        p[i] = (BYTE)i;
    IMFMediaBuffer_Unlock(orig);
    IMFMediaBuffer_SetCurrentLength(orig, 12);

    hr = pMFCreateMemoryBuffer(8, &orig0);
    if (FAILED(hr))
    {
        printf("MFCreateMemoryBuffer(8): %s\n", hrs(hr));
        return;
    }

    wrap_case(orig, 0, 0, 12, 1);
    wrap_case(orig, 0, 4, 8, 1);
    wrap_case(orig, 0, 5, 7, 1);
    wrap_case(orig, 0, 0, 0, 1);
    wrap_case(orig, 0, 12, 0, 1);
    wrap_case(orig, 0, 0, 13, 1);
    wrap_case(orig, 0, 12, 1, 1);
    wrap_case(orig, 0, 13, 0, 1);
    /* Lock on this wrapper crashes Windows, so only creation and lengths are tested. */
    wrap_case(orig, 0, 0xFFFFFFFF, 1, 0);
    wrap_case(orig0, 0, 0, 0, 1);
    wrap_case(orig0, 0, 0, 1, 1);

    /* Operations on one wrapper of bytes 4 to 11. */
    hr = pMFCreateMediaBufferWrapper(orig, 4, 8, &w);
    printf("wrapper offset 4 length 8 for the operations: %s\n", hrs(hr));
    if (FAILED(hr))
        goto done;

    hr = IMFMediaBuffer_SetCurrentLength(w, 3);
    IMFMediaBuffer_GetCurrentLength(w, &cur);
    printf("SetCurrentLength 3 on wrapper: %s, wrapper current %lu\n", hrs(hr), (unsigned long)cur);
    IMFMediaBuffer_GetCurrentLength(orig, &cur);
    printf("  original current length after that: %lu\n", (unsigned long)cur);

    hr = IMFMediaBuffer_SetCurrentLength(w, 9);
    IMFMediaBuffer_GetCurrentLength(w, &cur);
    printf("SetCurrentLength 9 (max 8) on wrapper: %s, wrapper current %lu\n", hrs(hr), (unsigned long)cur);

    hr = IMFMediaBuffer_SetCurrentLength(w, 0);
    IMFMediaBuffer_GetCurrentLength(w, &cur);
    printf("SetCurrentLength 0 on wrapper: %s, wrapper current %lu\n", hrs(hr), (unsigned long)cur);
    IMFMediaBuffer_SetCurrentLength(w, 8);

    hr = IMFMediaBuffer_Unlock(w);
    printf("Unlock without Lock on wrapper: %s\n", hrs(hr));

    {
        HRESULT hr1, hr2, hu1, hu2;
        BYTE *q1 = NULL, *q2 = NULL;
        DWORD m1 = 0, c1 = 0, m2 = 0, c2 = 0;

        hr1 = IMFMediaBuffer_Lock(w, &q1, &m1, &c1);
        hr2 = IMFMediaBuffer_Lock(w, &q2, &m2, &c2);
        printf("Lock twice on wrapper: first %s, second %s\n", hrs(hr1), hrs(hr2));
        hu1 = IMFMediaBuffer_Unlock(w);
        hu2 = IMFMediaBuffer_Unlock(w);
        printf("Unlock twice on wrapper: first %s, second %s\n", hrs(hu1), hrs(hu2));
    }

    /* A write through the wrapper must be seen in the original. */
    IMFMediaBuffer_SetCurrentLength(w, 8);
    if (SUCCEEDED(IMFMediaBuffer_Lock(w, &p, &max, &cur)))
    {
        p[0] = 0xAA;
        IMFMediaBuffer_Unlock(w);
    }
    if (SUCCEEDED(IMFMediaBuffer_Lock(orig, &p, &max, &cur)))
    {
        printf("write through wrapper seen in original: %s\n", p[4] == 0xAA ? "yes" : "no");
        p[4] = 4;
        IMFMediaBuffer_Unlock(orig);
    }

    n1 = IMFMediaBuffer_AddRef(w);
    n2 = IMFMediaBuffer_Release(w);
    printf("AddRef on wrapper returns %lu, Release returns %lu\n", (unsigned long)n1, (unsigned long)n2);

    before = refs((IUnknown *)orig);
    hr = pMFCreateMediaBufferWrapper(orig, 0, 4, &w2);
    after = refs((IUnknown *)orig);
    printf("second wrapper: %s, original refcount change from wrapping: %ld\n", hrs(hr), after - before);

    printf("QueryInterface on wrapper: IUnknown %s, IMFMediaBuffer %s, IMF2DBuffer %s, "
            "IMF2DBuffer2 %s, IMFGetService %s, IMFAttributes %s\n",
            hrs(qi((IUnknown *)w, &IID_IUnknown)), hrs(qi((IUnknown *)w, &IID_IMFMediaBuffer)),
            hrs(qi((IUnknown *)w, &IID_IMF2DBuffer)), hrs(qi((IUnknown *)w, &IID_IMF2DBuffer2)),
            hrs(qi((IUnknown *)w, &IID_IMFGetService)), hrs(qi((IUnknown *)w, &IID_IMFAttributes)));

    /* A wrapper of a wrapper: bytes 6 to 9 of the original. */
    wrap_case(w, 4, 2, 4, 1);

    if (w2)
        IMFMediaBuffer_Release(w2);
    printf("Release wrapper of bytes 4 to 11: %lu\n", (unsigned long)IMFMediaBuffer_Release(w));
    w = NULL;

    if (SUCCEEDED(IMFMediaBuffer_Lock(orig, &p, &max, &cur)))
    {
        printf("original usable after wrapper released, bytes 0 to 11 match: %s\n",
                bytes_match(p, 12, 0) ? "yes" : "no");
        IMFMediaBuffer_Unlock(orig);
    }

done:
    if (w)
        IMFMediaBuffer_Release(w);
    IMFMediaBuffer_Release(orig0);
    IMFMediaBuffer_Release(orig);
}

static void props_case(const char *label, IMFMediaType *mt, REFIID iid, const char *iidname, int is_ps)
{
    void *out = SENTINEL;
    HRESULT hr = pMFCreatePropertiesFromMediaType(mt, iid, &out);

    printf("MFCreatePropertiesFromMediaType %s riid %s: %s", label, iidname, hrs(hr));
    if (SUCCEEDED(hr) && out)
    {
        if (is_ps)
        {
            DWORD cnt = 0;
            HRESULT hc = IPropertyStore_GetCount((IPropertyStore *)out, &cnt);

            printf(", GetCount %s %lu", hrs(hc), (unsigned long)cnt);
        }
        IUnknown_Release((IUnknown *)out);
    }
    else
        printf(", ppv %s", outstate(out));
    printf("\n");
}

static void mtp_case(const char *label, IUnknown *unk)
{
    IMFMediaType *out = (IMFMediaType *)SENTINEL;
    HRESULT hr = pMFCreateMediaTypeFromProperties(unk, &out);
    HRESULT hm, hs, hc;
    GUID g;
    UINT32 n = 0;

    printf("MFCreateMediaTypeFromProperties %s: %s", label, hrs(hr));
    if (FAILED(hr))
    {
        printf(", ppMediaType %s\n", outstate(out));
        return;
    }

    hm = IMFMediaType_GetGUID(out, &MF_MT_MAJOR_TYPE, &g);
    if (SUCCEEDED(hm))
        printf(", major %s", IsEqualGUID(&g, &MFMediaType_Video) ? "video" : "other");
    else
        printf(", major %s", hrs(hm));

    hs = IMFMediaType_GetGUID(out, &MF_MT_SUBTYPE, &g);
    if (SUCCEEDED(hs))
        printf(", subtype %s", IsEqualGUID(&g, &MFVideoFormat_RGB32) ? "RGB32" : "other");
    else
        printf(", subtype %s", hrs(hs));

    hc = IMFMediaType_GetCount(out, &n);
    printf(", GetCount %s %lu\n", hrs(hc), (unsigned long)n);
    IMFMediaType_Release(out);
}

static void props_tests(void)
{
    IMFMediaType *mt = NULL, *empty = NULL;
    IPropertyStore *ps_mt = NULL, *ps_empty = NULL;
    IMFAttributes *attr = NULL;
    HRESULT hr;
    void *out;

    hr = pMFCreateMediaType(&mt);
    if (FAILED(hr))
    {
        printf("MFCreateMediaType: %s\n", hrs(hr));
        return;
    }
    hr = IMFMediaType_SetGUID(mt, &MF_MT_MAJOR_TYPE, &MFMediaType_Video);
    printf("SetGUID major type video on media type: %s\n", hrs(hr));
    hr = IMFMediaType_SetGUID(mt, &MF_MT_SUBTYPE, &MFVideoFormat_RGB32);
    printf("SetGUID subtype RGB32 on media type: %s\n", hrs(hr));

    hr = pMFCreateMediaType(&empty);
    if (FAILED(hr))
    {
        printf("MFCreateMediaType (empty): %s\n", hrs(hr));
        goto done;
    }

    props_case("video type", mt, &IID_IPropertyStore, "IPropertyStore", 1);
    props_case("empty type", empty, &IID_IPropertyStore, "IPropertyStore", 1);
    props_case("video type", mt, &IID_IUnknown, "IUnknown", 0);
    props_case("video type", mt, &IID_IMFAttributes, "IMFAttributes", 0);
    props_case("video type", mt, &IID_IMFMediaBuffer, "IMFMediaBuffer", 0);

    props_case("empty type", empty, &IID_IUnknown, "IUnknown", 0);

    /* Objects for the reverse call, made through IUnknown. */
    out = SENTINEL;
    if (SUCCEEDED(pMFCreatePropertiesFromMediaType(mt, &IID_IUnknown, &out)))
        ps_mt = (IPropertyStore *)out;
    out = SENTINEL;
    if (SUCCEEDED(pMFCreatePropertiesFromMediaType(empty, &IID_IUnknown, &out)))
        ps_empty = (IPropertyStore *)out;

    if (pMFCreateAttributes && SUCCEEDED(pMFCreateAttributes(&attr, 0)))
    {
        if (ps_mt)
            mtp_case("from properties of video type", (IUnknown *)ps_mt);
        if (ps_empty)
            mtp_case("from properties of empty type", (IUnknown *)ps_empty);
        mtp_case("from IMFAttributes", (IUnknown *)attr);
        mtp_case("from IMFMediaType", (IUnknown *)mt);
    }
    else
        printf("MFCreateAttributes: missing or failed\n");

    if (ps_mt)
        IPropertyStore_Release(ps_mt);
    if (ps_empty)
        IPropertyStore_Release(ps_empty);
    if (attr)
        IMFAttributes_Release(attr);
    IMFMediaType_Release(empty);

done:
    IMFMediaType_Release(mt);
}

static void supported_case(const char *name, PFN_MFGetSupportedSchemes fn, int mime)
{
    PROPVARIANT pv;
    HRESULT hr;
    ULONG i, n = 0;
    int valid = 1;

    PropVariantInit(&pv);
    hr = fn(&pv);
    printf("%s: %s", name, hrs(hr));
    if (SUCCEEDED(hr))
    {
        printf(", vt %s", pv.vt == (VT_VECTOR | VT_LPWSTR) ? "VT_VECTOR|VT_LPWSTR" : "other");
        n = pv.calpwstr.cElems;
        printf(", count>0 %s", n > 0 ? "yes" : "no");
        for (i = 0; i < n; i++)
        {
            const WCHAR *s = pv.calpwstr.pElems[i];

            if (!s || !*s || (mime && !wcschr(s, L'/')))
                valid = 0;
        }
        printf(", entries valid %s", valid ? "yes" : "no");
    }
    printf("\n");
    PropVariantClear(&pv);
}

int main(void)
{
    HMODULE mfplat = LoadLibraryA("mfplat.dll");
    HMODULE mf = LoadLibraryA("mf.dll");

    setvbuf(stdout, NULL, _IONBF, 0);

    pMFStartup = (PFN_MFStartup)GetProcAddress(mfplat, "MFStartup");
    if (!pMFStartup) printf("MFStartup: missing\n");
    pMFShutdown = (PFN_MFShutdown)GetProcAddress(mfplat, "MFShutdown");
    if (!pMFShutdown) printf("MFShutdown: missing\n");
    pMFCreateMemoryBuffer = (PFN_MFCreateMemoryBuffer)GetProcAddress(mfplat, "MFCreateMemoryBuffer");
    if (!pMFCreateMemoryBuffer) printf("MFCreateMemoryBuffer: missing\n");
    pMFCreateMediaType = (PFN_MFCreateMediaType)GetProcAddress(mfplat, "MFCreateMediaType");
    if (!pMFCreateMediaType) printf("MFCreateMediaType: missing\n");
    pMFCreateAttributes = (PFN_MFCreateAttributes)GetProcAddress(mfplat, "MFCreateAttributes");
    if (!pMFCreateAttributes) printf("MFCreateAttributes: missing\n");

    pMFCreateMediaBufferWrapper = (PFN_MFCreateMediaBufferWrapper)GetProcAddress(mfplat,
            "MFCreateMediaBufferWrapper");
    if (!pMFCreateMediaBufferWrapper) printf("MFCreateMediaBufferWrapper: missing\n");
    pMFCreatePropertiesFromMediaType = (PFN_MFCreatePropertiesFromMediaType)GetProcAddress(mfplat,
            "MFCreatePropertiesFromMediaType");
    if (!pMFCreatePropertiesFromMediaType) printf("MFCreatePropertiesFromMediaType: missing\n");
    pMFCreateMediaTypeFromProperties = (PFN_MFCreateMediaTypeFromProperties)GetProcAddress(mfplat,
            "MFCreateMediaTypeFromProperties");
    if (!pMFCreateMediaTypeFromProperties) printf("MFCreateMediaTypeFromProperties: missing\n");
    pMFGetSupportedSchemes = (PFN_MFGetSupportedSchemes)GetProcAddress(mf, "MFGetSupportedSchemes");
    if (!pMFGetSupportedSchemes) printf("MFGetSupportedSchemes: missing\n");
    pMFGetSupportedMimeTypes = (PFN_MFGetSupportedMimeTypes)GetProcAddress(mf, "MFGetSupportedMimeTypes");
    if (!pMFGetSupportedMimeTypes) printf("MFGetSupportedMimeTypes: missing\n");

    if (pMFStartup)
        pMFStartup(MF_VERSION, MFSTARTUP_FULL);

    if (pMFCreateMemoryBuffer && pMFCreateMediaBufferWrapper)
        wrapper_tests();
    if (pMFCreateMediaType && pMFCreatePropertiesFromMediaType && pMFCreateMediaTypeFromProperties)
        props_tests();
    if (pMFGetSupportedSchemes)
        supported_case("MFGetSupportedSchemes", pMFGetSupportedSchemes, 0);
    if (pMFGetSupportedMimeTypes)
        supported_case("MFGetSupportedMimeTypes", pMFGetSupportedMimeTypes, 1);

    if (pMFShutdown)
        pMFShutdown();
    return 0;
}
