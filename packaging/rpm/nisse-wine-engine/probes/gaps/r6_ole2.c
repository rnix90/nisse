/* SPDX-License-Identifier: LGPL-2.1-or-later */
/* Rules of OleDraw on a loaded presentation, of default handler user types and
   of data cache saves. Every row prints one line. */
#define COBJMACROS
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <windows.h>
#include <ole2.h>

static const GUID unreg_clsid = { 0x5e0d7c21, 0x3a4b, 0x4f6e, { 0x8b, 0x12, 0x07, 0xd9, 0x44, 0xa1, 0x6c, 0x3e } };
static const WCHAR olepres[] = { 2, 'O', 'l', 'e', 'P', 'r', 'e', 's', '0', '0', '0', 0 };
static const WCHAR hostname[] = { 'r', '6', 'h', 'o', 's', 't', 0 };
/* Class registered for this run only under HKCU, removed at the end */
static const GUID reg_clsid = { 0x2b7e9f10, 0x5c1d, 0x4a8e, { 0x9f, 0x3b, 0x6d, 0x0c, 0x4e, 0x7a, 0x1b, 0x22 } };
static const WCHAR reg_name[] = L"r6 test object";

typedef struct {
    DWORD tdSize;
    DWORD dvAspect;
    LONG lindex;
    DWORD advf;
    DWORD unknown7;
    DWORD dwObjectExtentX;
    DWORD dwObjectExtentY;
    DWORD dwSize;
} PresHdr;

/* Writes a storage with one presentation stream, loads it and draws it.
   kind 0 = valid data (metafile for 3, enhanced metafile for 14, filler otherwise), 1 = no data. */
static void draw_row(DWORD cf, DWORD stream_aspect, DWORD advf, int kind)
{
    IStorage *stg = NULL;
    IStream *stm = NULL;
    IUnknown *obj = NULL;
    BYTE buf[512];
    DWORD size = 0, w;
    PresHdr h;
    HRESULT hr, hl, hd = 0;
    HDC hdc;
    RECT rc;
    BOOL drawn = FALSE;

    memset(buf, 'A', sizeof(buf));
    if (kind == 0 && (cf == CF_METAFILEPICT || cf == CF_ENHMETAFILE))
    {
        /* Same data as Wine's test: a plain metafile for both formats */
        HDC mf = CreateMetaFileA(NULL);
        HMETAFILE hm = CloseMetaFile(mf);
        size = GetMetaFileBitsEx(hm, sizeof(buf), buf);
        DeleteMetaFile(hm);
    }
    else if (kind == 0)
        size = 256;

    hr = StgCreateDocfile(NULL, STGM_READWRITE | STGM_CREATE | STGM_SHARE_EXCLUSIVE | STGM_DELETEONRELEASE, 0, &stg);
    IStorage_SetClass(stg, &unreg_clsid);
    IStorage_CreateStream(stg, olepres, STGM_READWRITE | STGM_SHARE_EXCLUSIVE | STGM_CREATE, 0, 0, &stm);
    w = 0xffffffff;
    IStream_Write(stm, &w, sizeof(w), NULL);
    w = cf;
    IStream_Write(stm, &w, sizeof(w), NULL);
    h.tdSize = sizeof(h.tdSize);
    h.dvAspect = stream_aspect;
    h.lindex = -1;
    h.advf = advf;
    h.unknown7 = 0;
    h.dwObjectExtentX = 1;
    h.dwObjectExtentY = 1;
    h.dwSize = size;
    IStream_Write(stm, &h, sizeof(h), NULL);
    if (size)
        IStream_Write(stm, buf, size, NULL);
    IStream_Release(stm);

    hl = OleLoad(stg, &IID_IUnknown, NULL, (void **)&obj);
    hdc = CreateCompatibleDC(0);
    SetRect(&rc, 0, 0, 100, 100);
    if (obj)
    {
        hd = OleDraw(obj, DVASPECT_CONTENT, hdc, &rc);
        drawn = TRUE;
        IUnknown_Release(obj);
    }
    DeleteDC(hdc);
    if (drawn)
        printf("OleDraw: cf=%lu asp=%lu advf=%lx %s: load=%08lx draw=%08lx\n",
               cf, stream_aspect, advf, kind ? "empty" : "valid", hl, hd);
    else
        printf("OleDraw: cf=%lu asp=%lu advf=%lx %s: load=%08lx draw=none\n",
               cf, stream_aspect, advf, kind ? "empty" : "valid", hl);
    IStorage_Release(stg);
}

/* Default handler for an unregistered class: pre-step, then GetUserType and Update. */
static void usertype_row(const CLSID *clsid, const char *clsname, int pre, DWORD flag)
{
    IOleObject *obj = NULL;
    IMoniker *mk = NULL;
    SIZEL sz = { 0, 0 };
    DWORD st = 0;
    LPOLESTR ut = NULL;
    char text[128] = "";
    HRESULT hr, hp = 0, hu, hup;
    const char *pname = "none";

    hr = OleCreateDefaultHandler(clsid, NULL, &IID_IOleObject, (void **)&obj);
    if (FAILED(hr))
    {
        printf("OleCreateDefaultHandler: clsid=%s: %08lx\n", clsname, hr);
        return;
    }
    switch (pre)
    {
    case 1: pname = "SetHostNames";
        hp = IOleObject_SetHostNames(obj, hostname, NULL); break;
    case 2: pname = "Close";
        hp = IOleObject_Close(obj, OLECLOSE_NOSAVE); break;
    case 3: pname = "SetMoniker";
        hp = CreateItemMoniker(L"!", hostname, &mk);
        if (SUCCEEDED(hp))
        {
            hp = IOleObject_SetMoniker(obj, OLEWHICHMK_CONTAINER, mk);
            IMoniker_Release(mk);
        }
        break;
    case 4: pname = "SetExtent";
        hp = IOleObject_SetExtent(obj, DVASPECT_CONTENT, &sz); break;
    case 5: pname = "SetClientSite";
        hp = IOleObject_SetClientSite(obj, NULL); break;
    case 6: pname = "GetMiscStatus";
        hp = IOleObject_GetMiscStatus(obj, DVASPECT_CONTENT, &st); break;
    case 7: pname = "GetExtent";
        hp = IOleObject_GetExtent(obj, DVASPECT_CONTENT, &sz); break;
    case 8: pname = "Update";
        hp = IOleObject_Update(obj); break;
    case 9: pname = "Close+Update";
        IOleObject_Close(obj, OLECLOSE_NOSAVE);
        hp = IOleObject_Update(obj); break;
    default: break;
    }
    hu = IOleObject_GetUserType(obj, flag, &ut);
    if (SUCCEEDED(hu) && ut)
        WideCharToMultiByte(CP_ACP, 0, ut, -1, text, sizeof(text), NULL, NULL);
    if (ut)
        CoTaskMemFree(ut);
    hup = IOleObject_Update(obj);
    printf("UserType: %s pre=%s/%08lx flag=%lu: GetUserType=%08lx [%s] Update=%08lx\n",
           clsname, pname, hp, flag, hu, text, hup);
    IOleObject_Release(obj);
}

/* Sorted stream and storage names of a storage, with non-printables escaped. */
static void list_names(IStorage *stg, char *out, size_t size)
{
    IEnumSTATSTG *en = NULL;
    STATSTG st;
    ULONG got;
    char *names[64];
    int n = 0, i;
    char tmp[256];

    out[0] = 0;
    if (FAILED(IStorage_EnumElements(stg, 0, NULL, 0, &en)))
    {
        strcpy(out, "enum-failed");
        return;
    }
    while (n < 64 && IEnumSTATSTG_Next(en, 1, &st, &got) == S_OK && got == 1)
    {
        size_t k = 0;
        const WCHAR *p = st.pwcsName;
        tmp[k++] = '{';
        for (; p && *p && k < 200; p++)
        {
            if (*p >= 0x21 && *p < 0x7f && *p != '\\')
                tmp[k++] = (char)*p;
            else
                k += sprintf(tmp + k, "\\x%x", (unsigned)*p);
        }
        k += sprintf(tmp + k, "}%s", st.type == STGTY_STREAM ? "s" : "S");
        tmp[k] = 0;
        names[n++] = _strdup(tmp);
        if (st.pwcsName)
            CoTaskMemFree(st.pwcsName);
    }
    IEnumSTATSTG_Release(en);
    for (i = 0; i < n; i++)
        for (int j = i + 1; j < n; j++)
            if (strcmp(names[j], names[i]) < 0)
            {
                char *t = names[i];
                names[i] = names[j];
                names[j] = t;
            }
    for (i = 0; i < n; i++)
    {
        if (strlen(out) + strlen(names[i]) + 2 < size)
        {
            if (i)
                strcat(out, ",");
            strcat(out, names[i]);
        }
        free(names[i]);
    }
}

/* Caches one entry (Cache or SetData), saves it, loads the copy and saves again. */
static void cache_row(const char *how, const FORMATETC *fmt, DWORD advf, BOOL same)
{
    IUnknown *cache = NULL, *cache2 = NULL;
    IOleCache *oc = NULL;
    IOleCache2 *oc2 = NULL;
    IPersistStorage *ps = NULL, *ps2 = NULL;
    IStorage *s1 = NULL, *s2 = NULL, *s3 = NULL;
    STGMEDIUM med;
    HGLOBAL hg;
    DWORD conn = 0;
    HRESULT hc = 0, hs, hl, hs2;
    char names1[1024], names2[1024];
    const DWORD sflags = STGM_READWRITE | STGM_CREATE | STGM_SHARE_EXCLUSIVE | STGM_DELETEONRELEASE;

    StgCreateDocfile(NULL, sflags, 0, &s1);
    StgCreateDocfile(NULL, sflags, 0, &s2);
    StgCreateDocfile(NULL, sflags, 0, &s3);

    CreateDataCache(NULL, &CLSID_NULL, &IID_IUnknown, (void **)&cache);
    IUnknown_QueryInterface(cache, &IID_IOleCache, (void **)&oc);
    IUnknown_QueryInterface(cache, &IID_IOleCache2, (void **)&oc2);
    IUnknown_QueryInterface(cache, &IID_IPersistStorage, (void **)&ps);
    IPersistStorage_InitNew(ps, s1);

    if (!strcmp(how, "Cache"))
        hc = IOleCache_Cache(oc, (FORMATETC *)fmt, advf, &conn);
    else
    {
        hg = GlobalAlloc(GMEM_MOVEABLE, 16);
        memset(&med, 0, sizeof(med));
        med.tymed = TYMED_HGLOBAL;
        med.hGlobal = hg;
        hc = IOleCache2_SetData(oc2, (FORMATETC *)fmt, &med, FALSE);
    }
    hs = IPersistStorage_Save(ps, s2, same);
    list_names(s2, names1, sizeof(names1));

    /* A fresh cache loads what was saved and saves it again */
    CreateDataCache(NULL, &CLSID_NULL, &IID_IUnknown, (void **)&cache2);
    IUnknown_QueryInterface(cache2, &IID_IPersistStorage, (void **)&ps2);
    hl = IPersistStorage_Load(ps2, s2);
    hs2 = IPersistStorage_Save(ps2, s3, FALSE);
    list_names(s3, names2, sizeof(names2));

    printf("%s: cf=%u asp=%ld advf=%lx same=%d: %s=%08lx save=%08lx [%s] reload=%08lx/%08lx [%s]\n",
           how, fmt->cfFormat, (long)fmt->dwAspect, advf, same ? 1 : 0,
           how, hc, hs, names1, hl, hs2, names2);

    IPersistStorage_Release(ps2);
    IUnknown_Release(cache2);
    IPersistStorage_Release(ps);
    IOleCache_Release(oc);
    IOleCache2_Release(oc2);
    IUnknown_Release(cache);
    IStorage_Release(s1);
    IStorage_Release(s2);
    IStorage_Release(s3);
}

/* Storage with preset streams (bit 1 CompObj, 2 Ole, 4 OlePres000, 8 Foo), then
   Load or InitNew, Save, and Load + Save again. */
static void preset_row(DWORD preset, BOOL load, BOOL same)
{
    static const WCHAR compobj[] = { 1, 'C', 'o', 'm', 'p', 'O', 'b', 'j', 0 };
    static const WCHAR ole[] = { 1, 'O', 'l', 'e', 0 };
    static const WCHAR foo[] = { 'F', 'o', 'o', 0 };
    const WCHAR *names[5] = { compobj, ole, olepres, foo, olepres };
    const DWORD bits[5] = { 1, 2, 4, 8, 16 };
    const DWORD sflags = STGM_READWRITE | STGM_CREATE | STGM_SHARE_EXCLUSIVE | STGM_DELETEONRELEASE;
    IStorage *pre = NULL, *out = NULL, *out2 = NULL;
    IUnknown *cache = NULL, *cache2 = NULL;
    IPersistStorage *ps = NULL, *ps2 = NULL;
    IStream *st = NULL;
    HRESULT hi, hs, hl, hs2;
    char n1[1024], n2[1024];
    DWORD zero = 0;
    PresHdr h;
    DWORD w;
    int k;

    StgCreateDocfile(NULL, sflags, 0, &pre);
    for (k = 0; k < 5; k++)
        if (preset & bits[k])
        {
            IStorage_CreateStream(pre, names[k], STGM_READWRITE | STGM_SHARE_EXCLUSIVE | STGM_CREATE, 0, 0, &st);
            if (bits[k] == 16)
            {
                /* Well-formed presentation stream: clipboard format 3, no data */
                w = 0xffffffff;
                IStream_Write(st, &w, sizeof(w), NULL);
                w = CF_METAFILEPICT;
                IStream_Write(st, &w, sizeof(w), NULL);
                memset(&h, 0, sizeof(h));
                h.tdSize = sizeof(h.tdSize);
                h.dvAspect = DVASPECT_CONTENT;
                h.lindex = -1;
                IStream_Write(st, &h, sizeof(h), NULL);
            }
            else
                IStream_Write(st, &zero, sizeof(zero), NULL);
            IStream_Release(st);
        }
    StgCreateDocfile(NULL, sflags, 0, &out);
    StgCreateDocfile(NULL, sflags, 0, &out2);

    CreateDataCache(NULL, &CLSID_NULL, &IID_IUnknown, (void **)&cache);
    IUnknown_QueryInterface(cache, &IID_IPersistStorage, (void **)&ps);
    if (load)
        hi = IPersistStorage_Load(ps, pre);
    else
        hi = IPersistStorage_InitNew(ps, pre);
    hs = IPersistStorage_Save(ps, out, same);
    list_names(out, n1, sizeof(n1));

    CreateDataCache(NULL, &CLSID_NULL, &IID_IUnknown, (void **)&cache2);
    IUnknown_QueryInterface(cache2, &IID_IPersistStorage, (void **)&ps2);
    hl = IPersistStorage_Load(ps2, out);
    hs2 = IPersistStorage_Save(ps2, out2, FALSE);
    list_names(out2, n2, sizeof(n2));

    printf("Save: preset=%lu %s same=%d: %s=%08lx save=%08lx [%s] reload=%08lx/%08lx [%s]\n",
           preset, load ? "Load" : "InitNew", same ? 1 : 0,
           load ? "Load" : "InitNew", hi, hs, n1, hl, hs2, n2);

    IPersistStorage_Release(ps2);
    IUnknown_Release(cache2);
    IPersistStorage_Release(ps);
    IUnknown_Release(cache);
    IStorage_Release(out2);
    IStorage_Release(out);
    IStorage_Release(pre);
}

static void fmt_set(FORMATETC *f, CLIPFORMAT cf, DWORD aspect, DWORD tymed)
{
    memset(f, 0, sizeof(*f));
    f->cfFormat = cf;
    f->dwAspect = aspect;
    f->lindex = -1;
    f->tymed = tymed;
}

int main(void)
{
    HRESULT hr;
    FORMATETC f;
    HKEY regkey = NULL;
    static const DWORD cfs[] = { 0, 1, 2, 3, 8, 14, 0xC001 };
    static const DWORD advfs[] = { 0, 1, 2, 4, 8, 0x10, 0x20, 0x40, 0x80, 0x100, 0x8000, 0x80000000, 0xffffffff };
    static const DWORD flags[] = { 0, 1, 2, 3, 4, 0xffffffff };
    size_t i;

    setvbuf(stdout, NULL, _IONBF, 0);
    hr = OleInitialize(NULL);
    printf("OleInitialize: %08lx\n", hr);

    /* Cause 1: OleDraw on a loaded presentation stream */
    for (i = 0; i < sizeof(cfs) / sizeof(cfs[0]); i++)
        draw_row(cfs[i], 1, 1, 0);
    for (i = 0; i < sizeof(advfs) / sizeof(advfs[0]); i++)
        draw_row(14, 1, advfs[i], 0);
    for (i = 0; i < 5; i++)
        draw_row(3, 1, advfs[i], 0);
    draw_row(14, 1, 0, 1);
    draw_row(14, 1, 1, 1);
    draw_row(3, 1, 0, 1);
    draw_row(3, 1, 1, 1);
    draw_row(14, 2, 1, 0);
    draw_row(14, 4, 1, 0);
    draw_row(14, 8, 1, 0);
    draw_row(3, 2, 1, 0);
    draw_row(3, 4, 1, 0);
    draw_row(3, 8, 1, 0);

    /* Cause 2: default handler user type and Update, unregistered and registered class */
    for (i = 0; i <= 9; i++)
        usertype_row(&unreg_clsid, "unreg", (int)i, 1);
    for (i = 0; i < sizeof(flags) / sizeof(flags[0]); i++)
        usertype_row(&unreg_clsid, "unreg", 0, flags[i]);
    usertype_row(&CLSID_NULL, "null", 0, 1);
    usertype_row(&CLSID_NULL, "null", 0, 2);
    usertype_row(&CLSID_NULL, "null", 0, 3);
    if (RegCreateKeyExW(HKEY_CURRENT_USER, L"Software\\Classes\\CLSID\\{2b7e9f10-5c1d-4a8e-9f3b-6d0c4e7a1b22}",
                        0, NULL, 0, KEY_WRITE, NULL, &regkey, NULL) == ERROR_SUCCESS)
    {
        RegSetValueExW(regkey, NULL, 0, REG_SZ, (const BYTE *)reg_name, sizeof(reg_name));
        RegCloseKey(regkey);
        for (i = 0; i <= 9; i += 1)
            if (i == 0 || i == 2 || i == 8 || i == 9)
                usertype_row(&reg_clsid, "reg", (int)i, 1);
        for (i = 1; i <= 3; i++)
            usertype_row(&reg_clsid, "reg", 0, (DWORD)i);
    }
    RegDeleteTreeW(HKEY_CURRENT_USER, L"Software\\Classes\\CLSID\\{2b7e9f10-5c1d-4a8e-9f3b-6d0c4e7a1b22}");

    /* Cause 3: data cache entries and what Save writes */
    {
        static const DWORD presets[] = { 0, 1, 2, 4, 8, 3, 15, 16, 17, 18, 24 };
        for (i = 0; i < sizeof(presets) / sizeof(presets[0]); i++)
        {
            if (presets[i] == 0 || presets[i] == 16)
                preset_row(presets[i], FALSE, FALSE);
            preset_row(presets[i], TRUE, FALSE);
            preset_row(presets[i], TRUE, TRUE);
        }
    }
    {
        static const DWORD mf_advfs[] = { 0 };
        for (i = 0; i < sizeof(mf_advfs) / sizeof(mf_advfs[0]); i++)
        {
            fmt_set(&f, CF_METAFILEPICT, DVASPECT_CONTENT, TYMED_MFPICT);
            cache_row("Cache", &f, mf_advfs[i], FALSE);
        }
    }
    fmt_set(&f, CF_TEXT, DVASPECT_CONTENT, TYMED_HGLOBAL);
    cache_row("Cache", &f, 0, FALSE);
    fmt_set(&f, CF_TEXT, DVASPECT_CONTENT, TYMED_HGLOBAL);
    cache_row("SetData", &f, 0, FALSE);
    fmt_set(&f, CF_TEXT, DVASPECT_THUMBNAIL, TYMED_HGLOBAL);
    cache_row("SetData", &f, 0, FALSE);
    fmt_set(&f, CF_TEXT, DVASPECT_ICON, TYMED_HGLOBAL);
    cache_row("SetData", &f, 0, FALSE);
    fmt_set(&f, CF_TEXT, DVASPECT_DOCPRINT, TYMED_HGLOBAL);
    cache_row("SetData", &f, 0, FALSE);

    OleUninitialize();
    return 0;
}
