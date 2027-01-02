/* SPDX-License-Identifier: LGPL-2.1-or-later */

/* Rules of CLSIDFromProgID/CLSIDFromString (CurVer chains) and of
 * CoGetInstanceFromFile (pre-filled MULTI_QI items). */

#include <stdio.h>
#include <string.h>
#include <wchar.h>
#include <initguid.h>
#include <windows.h>
#include <objbase.h>

static DWORD pid;
static GUID guid_of[4];          /* class ids A, B, C, D of the ProgID rows */
static WCHAR text_of[4][40];
static GUID reg_clsid;           /* registered for CoGetInstanceFromFile */
static GUID unreg_clsid;         /* never registered */
static HRESULT g_load_hr = S_OK; /* what IPersistFile::Load returns */

enum { QK_A, QK_UPPER, QK_EMPTY, QK_NULL, QK_LONG, QK_Z };

/* ---- registry set-up for the ProgID rows ---- */

static void member_name(WCHAR *buf, int row, WCHAR c)
{
    _snwprintf(buf, 64, L"R8_%lu_%02d_%c", (unsigned long)pid, row, c);
}

/* Creates HKCU\Software\Classes\<member>[\<sub>]; sets the default value if val is not NULL. */
static void put_key(int row, WCHAR c, const WCHAR *sub, const WCHAR *val)
{
    WCHAR name[64], path[256];
    HKEY key;
    LONG ret;

    member_name(name, row, c);
    if (sub)
        _snwprintf(path, 256, L"Software\\Classes\\%s\\%s", name, sub);
    else
        _snwprintf(path, 256, L"Software\\Classes\\%s", name);
    ret = RegCreateKeyExW(HKEY_CURRENT_USER, path, 0, NULL, 0, KEY_WRITE, NULL, &key, NULL);
    if (ret)
    {
        printf("setup failed: RegCreateKeyExW %ld\n", ret);
        return;
    }
    if (val)
        RegSetValueExW(key, NULL, 0, REG_SZ, (const BYTE *)val, (DWORD)((wcslen(val) + 1) * sizeof(WCHAR)));
    RegCloseKey(key);
}

static void put_clsid(int row, WCHAR c, int idx)
{
    put_key(row, c, L"CLSID", text_of[idx]);
}

static void put_curver(int row, WCHAR from, WCHAR to)
{
    WCHAR tgt[64];

    member_name(tgt, row, to);
    put_key(row, from, L"CurVer", tgt);
}

static void clean_row(int row)
{
    WCHAR name[64], path[256];
    WCHAR c;

    for (c = 'a'; c <= 'i'; c++)
    {
        member_name(name, row, c);
        _snwprintf(path, 256, L"Software\\Classes\\%s", name);
        RegDeleteTreeW(HKEY_CURRENT_USER, path);
    }
}

static void setup_row(int row)
{
    WCHAR buf[40], c;

    switch (row)
    {
    case 1:  put_clsid(row, 'a', 0); break;
    case 2:  put_key(row, 'a', NULL, NULL); break;
    case 3:  break;
    case 4:  put_clsid(row, 'a', 0); put_curver(row, 'a', 'b'); put_clsid(row, 'b', 1); break;
    case 5:  put_curver(row, 'a', 'b'); put_clsid(row, 'b', 1); break;
    case 6:  put_curver(row, 'a', 'b'); put_curver(row, 'b', 'c'); put_clsid(row, 'c', 2); break;
    case 7:  put_curver(row, 'a', 'b'); put_curver(row, 'b', 'c'); put_curver(row, 'c', 'd');
             put_clsid(row, 'd', 3); break;
    case 8:  for (c = 'a'; c < 'h'; c++) put_curver(row, c, c + 1);
             put_clsid(row, 'i', 2); break;
    case 9:  put_curver(row, 'a', 'a'); break;
    case 10: put_curver(row, 'a', 'b'); put_curver(row, 'b', 'a'); break;
    case 11: put_curver(row, 'a', 'b'); put_curver(row, 'b', 'c'); put_curver(row, 'c', 'b'); break;
    case 12: put_curver(row, 'a', 'b'); put_curver(row, 'b', 'c'); put_curver(row, 'c', 'b');
             put_clsid(row, 'c', 2); break;
    case 13: put_curver(row, 'a', 'b'); put_curver(row, 'b', 'c'); put_curver(row, 'c', 'b');
             put_clsid(row, 'b', 1); break;
    case 14: put_curver(row, 'a', 'b'); break;
    case 15: put_curver(row, 'a', 'b'); put_key(row, 'b', NULL, NULL); break;
    case 16: put_curver(row, 'a', 'b'); put_key(row, 'b', L"CLSID", L""); break;
    case 17: put_curver(row, 'a', 'b'); put_key(row, 'b', L"CLSID", L"not-a-guid"); break;
    case 18: put_key(row, 'a', L"CurVer", L""); break;
    case 19: put_key(row, 'a', L"CurVer", NULL); break;
    case 20: put_key(row, 'a', L"CLSID", L"not-a-guid"); break;
    case 21: put_key(row, 'a', L"CLSID", L"not-a-guid"); put_curver(row, 'a', 'b');
             put_clsid(row, 'b', 1); break;
    case 22: wcsncpy(buf, text_of[0] + 1, 36); buf[36] = 0;
             put_key(row, 'a', L"CLSID", buf); break;
    case 23: put_key(row, 'a', L"CLSID", L""); break;
    case 24: wcscpy(buf, text_of[0]); _wcslwr(buf); put_key(row, 'a', L"CLSID", buf); break;
    case 25: put_clsid(row, 'a', 0); put_curver(row, 'a', 'b'); put_key(row, 'b', NULL, NULL); break;
    case 26: put_clsid(row, 'a', 0); break;
    case 30: put_clsid(row, 'a', 0); put_curver(row, 'a', 'b'); put_curver(row, 'b', 'c');
             put_curver(row, 'c', 'b'); break;
    case 31: put_clsid(row, 'a', 0); put_curver(row, 'a', 'b'); break;
    case 32: for (c = 'a'; c < 'e'; c++) put_curver(row, c, c + 1);
             put_clsid(row, 'e', 2); break;
    case 33: for (c = 'a'; c < 'f'; c++) put_curver(row, c, c + 1);
             put_clsid(row, 'f', 2); break;
    case 34: for (c = 'a'; c < 'g'; c++) put_curver(row, c, c + 1);
             put_clsid(row, 'g', 2); break;
    case 35: for (c = 'a'; c < 'h'; c++) put_curver(row, c, c + 1);
             put_clsid(row, 'h', 2); break;
    case 36: put_curver(row, 'a', 'b'); put_curver(row, 'b', 'b'); break;
    case 37: put_curver(row, 'a', 'b'); put_curver(row, 'b', 'c'); put_curver(row, 'c', 'a'); break;
    case 38: put_curver(row, 'a', 'b'); put_curver(row, 'b', 'c'); put_curver(row, 'c', 'c'); break;
    case 39: put_key(row, 'a', L"CLSID", NULL); break;
    case 40: put_curver(row, 'a', 'b'); put_key(row, 'b', L"CLSID", NULL); break;
    case 41: put_curver(row, 'a', 'b'); put_curver(row, 'b', 'a'); put_clsid(row, 'b', 1); break;
    default: break;
    }
}

/* ---- printing ---- */

static const char *name_clsid(const GUID *g)
{
    static const char *letters[4] = { "A", "B", "C", "D" };
    const unsigned char *p = (const unsigned char *)g;
    int i, untouched = 1;

    for (i = 0; i < (int)sizeof(GUID); i++)
        if (p[i] != 0xcc) untouched = 0;
    if (untouched) return "UNCHANGED";
    if (g->Data1 == 0 && g->Data2 == 0 && g->Data3 == 0 && p[8] == 0 && p[9] == 0 && p[10] == 0 && p[11] == 0
            && p[12] == 0 && p[13] == 0 && p[14] == 0 && p[15] == 0) return "NULL";
    for (i = 0; i < 4; i++)
        if (IsEqualGUID(g, &guid_of[i])) return letters[i];
    return "OTHER";
}

static void run_progid(int row, const char *label, const WCHAR *q)
{
    CLSID clsid;
    HRESULT hr;

    memset(&clsid, 0xcc, sizeof(clsid));
    hr = CLSIDFromProgID(q, &clsid);
    printf("CLSIDFromProgID: %s: 0x%08lx %s\n", label, (unsigned long)hr, name_clsid(&clsid));

    memset(&clsid, 0xcc, sizeof(clsid));
    hr = CLSIDFromString(q, &clsid);
    /* Row 19: 32-bit and 64-bit processes disagree on the output, so print the code only. */
    if (row == 19)
        printf("CLSIDFromString: %s: 0x%08lx\n", label, (unsigned long)hr);
    else
        printf("CLSIDFromString: %s: 0x%08lx %s\n", label, (unsigned long)hr, name_clsid(&clsid));
}

static const char *progid_label[42] = {
    "",
    "own A",
    "key only",
    "not registered",
    "own A, CurVer b (B)",
    "CurVer b (B)",
    "CurVer 2 links (C)",
    "CurVer 3 links (D)",
    "CurVer 8 links (C)",
    "CurVer to itself",
    "CurVer cycle a-b",
    "CurVer a-b-c-b",
    "as 11, C on c",
    "as 11, B on b",
    "CurVer to missing",
    "CurVer b key only",
    "CurVer b CLSID empty",
    "CurVer b CLSID bad",
    "CurVer default empty",
    "CurVer key only",
    "own CLSID bad",
    "own CLSID bad, CurVer b",
    "own CLSID no braces",
    "own CLSID empty",
    "own CLSID lower case",
    "own A, CurVer b key only",
    "query upper case",
    "query empty string",
    "query NULL",
    "query 300 chars",
    "own A, CurVer cycle b-c",
    "own A, CurVer missing",
    "CurVer 4 links (C)",
    "CurVer 5 links (C)",
    "CurVer 6 links (C)",
    "CurVer 7 links (C)",
    "CurVer self cycle b",
    "CurVer 3-cycle",
    "CurVer to c, self at c",
    "CLSID key only",
    "CurVer b, CLSID key only",
    "CurVer 2-cycle, B on b"
};

static void run_progid_rows(void)
{
    int row;

    for (row = 1; row <= 41; row++)
    {
        WCHAR name[64], q[320];
        int qk = QK_A;

        if (row == 3) qk = QK_Z;
        if (row == 26) qk = QK_UPPER;
        if (row == 27) qk = QK_EMPTY;
        if (row == 28) qk = QK_NULL;
        if (row == 29) qk = QK_LONG;

        setup_row(row);
        switch (qk)
        {
        case QK_A:
            member_name(q, row, 'a');
            run_progid(row, progid_label[row], q);
            break;
        case QK_Z:
            member_name(q, row, 'z');
            run_progid(row, progid_label[row], q);
            break;
        case QK_UPPER:
            member_name(name, row, 'a');
            wcscpy(q, name);
            _wcsupr(q);
            run_progid(row, progid_label[row], q);
            break;
        case QK_EMPTY:
            run_progid(row, progid_label[row], L"");
            break;
        case QK_NULL:
            run_progid(row, progid_label[row], NULL);
            break;
        case QK_LONG:
        {
            int i;
            for (i = 0; i < 300; i++) q[i] = 'Q';
            q[300] = 0;
            run_progid(row, progid_label[row], q);
            break;
        }
        }
        clean_row(row);
    }
}

/* ---- IPersistFile and IClassFactory returned by the registered class ---- */

static HRESULT STDMETHODCALLTYPE pf_QueryInterface(IPersistFile *This, REFIID riid, void **obj)
{
    if (IsEqualIID(riid, &IID_IUnknown) || IsEqualIID(riid, &IID_IPersist)
            || IsEqualIID(riid, &IID_IPersistFile))
    {
        *obj = This;
        return S_OK;
    }
    *obj = NULL;
    return E_NOINTERFACE;
}

static ULONG STDMETHODCALLTYPE pf_AddRef(IPersistFile *This) { return 2; }
static ULONG STDMETHODCALLTYPE pf_Release(IPersistFile *This) { return 1; }

static HRESULT STDMETHODCALLTYPE pf_GetClassID(IPersistFile *This, CLSID *clsid)
{
    return E_NOTIMPL;
}

static HRESULT STDMETHODCALLTYPE pf_IsDirty(IPersistFile *This) { return S_FALSE; }

static HRESULT STDMETHODCALLTYPE pf_Load(IPersistFile *This, LPCOLESTR file, DWORD mode)
{
    return g_load_hr;
}

static HRESULT STDMETHODCALLTYPE pf_Save(IPersistFile *This, LPCOLESTR file, BOOL remember)
{
    return E_NOTIMPL;
}

static HRESULT STDMETHODCALLTYPE pf_SaveCompleted(IPersistFile *This, LPCOLESTR file)
{
    return E_NOTIMPL;
}

static HRESULT STDMETHODCALLTYPE pf_GetCurFile(IPersistFile *This, LPOLESTR *file)
{
    return E_NOTIMPL;
}

static IPersistFileVtbl pf_vtbl = {
    pf_QueryInterface, pf_AddRef, pf_Release, pf_GetClassID, pf_IsDirty,
    pf_Load, pf_Save, pf_SaveCompleted, pf_GetCurFile
};
static IPersistFile pf_obj = { &pf_vtbl };

static HRESULT STDMETHODCALLTYPE cf_QueryInterface(IClassFactory *This, REFIID riid, void **obj)
{
    if (IsEqualIID(riid, &IID_IUnknown) || IsEqualIID(riid, &IID_IClassFactory))
    {
        *obj = This;
        return S_OK;
    }
    *obj = NULL;
    return E_NOINTERFACE;
}

static ULONG STDMETHODCALLTYPE cf_AddRef(IClassFactory *This) { return 2; }
static ULONG STDMETHODCALLTYPE cf_Release(IClassFactory *This) { return 1; }

static HRESULT STDMETHODCALLTYPE cf_CreateInstance(IClassFactory *This, IUnknown *outer,
        REFIID riid, void **obj)
{
    if (IsEqualIID(riid, &IID_IUnknown) || IsEqualIID(riid, &IID_IPersistFile))
    {
        *obj = &pf_obj;
        return S_OK;
    }
    *obj = NULL;
    return E_NOINTERFACE;
}

static HRESULT STDMETHODCALLTYPE cf_LockServer(IClassFactory *This, BOOL lock)
{
    return S_OK;
}

static IClassFactoryVtbl cf_vtbl = {
    cf_QueryInterface, cf_AddRef, cf_Release, cf_CreateInstance, cf_LockServer
};
static IClassFactory cf_obj = { &cf_vtbl };

/* ---- CoGetInstanceFromFile rows ---- */

struct cgif_row {
    const char *label;
    int sel;     /* 0 CLSID NULL, 1 registered, 2 unregistered */
    int exists;  /* file is created before the call */
    int count;   /* number of MULTI_QI items, 0 to 3 */
    int pre;     /* bit i: item i has pItf preset */
    int hrp;     /* hr preset in every item: 1 E_NOTIMPL, 0 S_OK */
    int fail;    /* Load returns 0x8000efef */
};

static const struct cgif_row cgif_rows[] = {
    { "1 reg, exists, 1 item NULL", 1, 1, 1, 0, 0, 0 },
    { "2 reg, missing, 1 item NULL", 1, 0, 1, 0, 0, 0 },
    { "3 reg, exists, 1 item preset", 1, 1, 1, 1, 0, 0 },
    { "4 as 3, hr E_NOTIMPL", 1, 1, 1, 1, 1, 0 },
    { "5 reg, exists, item NULL, hr E_NOTIMPL", 1, 1, 1, 0, 1, 0 },
    { "6 reg, missing, item preset, hr E_NOTIMPL", 1, 0, 1, 1, 1, 0 },
    { "7 reg, exists, 2 items NULL", 1, 1, 2, 0, 0, 0 },
    { "8 reg, 2 items, item0 preset", 1, 1, 2, 1, 0, 0 },
    { "9 reg, 2 items, item1 preset", 1, 1, 2, 2, 0, 0 },
    { "10 reg, 2 items both preset", 1, 1, 2, 3, 0, 0 },
    { "11 reg, 0 items", 1, 1, 0, 0, 0, 0 },
    { "12 unreg, exists, item NULL", 2, 1, 1, 0, 0, 0 },
    { "13 unreg, exists, item preset", 2, 1, 1, 1, 0, 0 },
    { "14 unreg, missing, item NULL", 2, 0, 1, 0, 0, 0 },
    { "15 CLSID NULL, missing, item NULL", 0, 0, 1, 0, 0, 0 },
    { "16 CLSID NULL, missing, item preset", 0, 0, 1, 1, 0, 0 },
    { "17 reg, missing, 2 items, item0 preset", 1, 0, 2, 1, 0, 0 },
    { "18 Load fails, exists, item NULL", 1, 1, 1, 0, 0, 1 },
    { "19 Load fails, exists, item preset", 1, 1, 1, 1, 0, 1 },
    { "20 Load fails, 2 items, item0 preset", 1, 1, 2, 1, 0, 1 },
    { "21 Load fails, 2 items NULL", 1, 1, 2, 0, 0, 1 },
    { "22 Load fails, item NULL, hr E_NOTIMPL", 1, 1, 1, 0, 1, 1 },
    { "23 reg, exists, 3 items, item1 preset", 1, 1, 3, 2, 0, 0 },
    { "24 reg, 2 items, item1 preset, hr E_NOTIMPL", 1, 1, 2, 2, 1, 0 },
    { "25 reg, missing, 2 items, item1 preset", 1, 0, 2, 2, 0, 0 },
    { "26 unreg, 2 items, item1 preset", 2, 1, 2, 2, 0, 0 },
    { "27 Load fails, 2 items, item1 preset", 1, 1, 2, 2, 0, 1 },
    { "28 reg, exists, 3 items NULL", 1, 1, 3, 0, 0, 0 },
    { "29 reg, 3 items, item2 preset", 1, 1, 3, 4, 0, 0 },
    { "30 Load fails, 2 items, item1 preset, hr E_NOTIMPL", 1, 1, 2, 2, 1, 1 },
    { "31 reg, exists, 0 items, results NULL", 1, 1, 0, 8, 0, 0 },
    { "32 reg, exists, 1 item, results NULL", 1, 1, 1, 8, 0, 0 },
};

static const char *pitf_text(void *p)
{
    if (!p) return "NULL";
    if (p == (void *)0xdeadbeef) return "KEPT";
    return "SET";
}

static void run_cgif(int row)
{
    const struct cgif_row *r = &cgif_rows[row];
    MULTI_QI mq[3];
    WCHAR dir[MAX_PATH], file[MAX_PATH + 64];
    HANDLE h;
    CLSID *clsid;
    HRESULT hr;
    int i;

    g_load_hr = r->fail ? 0x8000efef : S_OK;

    GetTempPathW(MAX_PATH, dir);
    _snwprintf(file, MAX_PATH + 64, L"%sr8_%lu_ci%02d.txt", dir, (unsigned long)pid, row + 1);
    if (r->exists)
    {
        h = CreateFileW(file, GENERIC_WRITE, 0, NULL, CREATE_NEW, FILE_ATTRIBUTE_NORMAL, NULL);
        if (h != INVALID_HANDLE_VALUE) CloseHandle(h);
    }

    for (i = 0; i < r->count; i++)
    {
        mq[i].pIID = &IID_IUnknown;
        mq[i].pItf = (r->pre >> i) & 1 ? (void *)0xdeadbeef : NULL;
        mq[i].hr = r->hrp ? E_NOTIMPL : S_OK;
    }

    clsid = r->sel == 0 ? NULL : (r->sel == 1 ? &reg_clsid : &unreg_clsid);
    hr = CoGetInstanceFromFile(NULL, clsid, NULL, CLSCTX_INPROC_SERVER, STGM_READ,
            (OLECHAR *)file, r->count, (r->pre & 8) ? NULL : mq);

    printf("CoGetInstanceFromFile: %s: hr=0x%08lx", r->label, (unsigned long)hr);
    for (i = 0; i < r->count && !(r->pre & 8); i++)
        printf(" i%d:%s:0x%08lx", i, pitf_text(mq[i].pItf), (unsigned long)mq[i].hr);
    printf("\n");

    for (i = 0; i < r->count && !(r->pre & 8); i++)
        if (mq[i].pItf && mq[i].pItf != (void *)0xdeadbeef)
            ((IUnknown *)mq[i].pItf)->lpVtbl->Release((IUnknown *)mq[i].pItf);

    if (r->exists) DeleteFileW(file);
}

int main(void)
{
    HRESULT hr;
    DWORD cookie = 0;
    int i, row;

    setvbuf(stdout, NULL, _IONBF, 0);

    pid = GetCurrentProcessId();
    CoInitializeEx(NULL, COINIT_APARTMENTTHREADED);

    for (i = 0; i < 4; i++)
    {
        CoCreateGuid(&guid_of[i]);
        StringFromGUID2(&guid_of[i], text_of[i], 40);
    }
    CoCreateGuid(&reg_clsid);
    CoCreateGuid(&unreg_clsid);

    printf("table 1: ProgID and CurVer\n");
    run_progid_rows();

    printf("table 2: CoGetInstanceFromFile\n");
    hr = CoRegisterClassObject(&reg_clsid, (IUnknown *)&cf_obj, CLSCTX_INPROC_SERVER,
            REGCLS_MULTIPLEUSE, &cookie);
    if (hr) printf("setup failed: CoRegisterClassObject 0x%08lx\n", (unsigned long)hr);
    for (row = 0; row < (int)(sizeof(cgif_rows) / sizeof(cgif_rows[0])); row++)
        run_cgif(row);
    if (cookie) CoRevokeClassObject(cookie);

    CoUninitialize();
    return 0;
}
