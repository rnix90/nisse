/* SPDX-License-Identifier: GPL-2.0-or-later
 * CoRegisterActivationFilter() (N-927l): Office puts a filter there that can refuse a component, and does not run without it.
 * Runs on Windows and on Wine; the answers of Windows 11 are what the patch is written to. */
#define COBJMACROS
#define INITGUID
#include <stdio.h>
#include <windows.h>
#include <ole2.h>
#include <initguid.h>
DEFINE_GUID(IID_Filter, 0x00000017,0,0,0xc0,0,0,0,0,0,0,0x46);
DEFINE_GUID(CLSID_Doc60, 0x88d96a05,0xf192,0x11d4,0xa6,0x5f,0x00,0x40,0x96,0x32,0x51,0xe5);
DEFINE_GUID(CLSID_Doc30, 0xf5078f32,0xc551,0x11d3,0x89,0xb9,0x00,0x00,0xf8,0x1f,0xe2,0x21);
DEFINE_GUID(CLSID_Nobody, 0x6e697373,0x6500,0x4e6f,0x62,0x6f,0x64,0x79,0,0,0,2);
static const GUID zero;
DEFINE_GUID(CLSID_Own, 0x6e697373,0x6500,0x4e6f,0x62,0x6f,0x64,0x79,0,0,0,3);
DEFINE_GUID(CLSID_Git, 0x00000323,0,0,0xc0,0,0,0,0,0,0,0x46);
DEFINE_GUID(CLSID_Options, 0x0000034b,0,0,0xc0,0,0,0,0,0,0,0x46);
DEFINE_GUID(CLSID_Proxy, 0x00020420,0,0,0xc0,0,0,0,0,0,0,0x46);
DEFINE_GUID(CLSID_Ftm, 0x0000033a,0,0,0xc0,0,0,0,0,0,0,0x46);
typedef struct F F;
typedef struct { HRESULT (WINAPI *QI)(F *, REFIID, void **); ULONG (WINAPI *AddRef)(F *); ULONG (WINAPI *Release)(F *); HRESULT (WINAPI *Handle)(F *, DWORD, REFCLSID, CLSID *); } V;
struct F { V *v; LONG ref; };
static HRESULT answer; static const CLSID *instead; static int calls; static char seen[800]; static DWORD main_thread;
static HRESULT WINAPI f_qi(F *f, REFIID i, void **o) { if (IsEqualGUID(i, &IID_IUnknown) || IsEqualGUID(i, &IID_Filter)) { *o = f; f->ref++; return S_OK; } *o = NULL; return E_NOINTERFACE; }
static ULONG WINAPI f_add(F *f) { return ++f->ref; }
static ULONG WINAPI f_rel(F *f) { return --f->ref; }
static const char *who(REFCLSID c) { return IsEqualGUID(c, &CLSID_Doc60) ? "doc60" : IsEqualGUID(c, &CLSID_Doc30) ? "doc30" : IsEqualGUID(c, &CLSID_Nobody) ? "nobody" : IsEqualGUID(c, &CLSID_Own) ? "own" : IsEqualGUID(c, &zero) ? "null" : IsEqualGUID(c, &CLSID_Git) ? "table" : IsEqualGUID(c, &CLSID_Options) ? "options" : IsEqualGUID(c, &CLSID_Ftm) ? "marshaler" : IsEqualGUID(c, &CLSID_Proxy) ? "proxy" : NULL; }
static HRESULT WINAPI f_handle(F *f, DWORD t, REFCLSID c, CLSID *r)
{
    /* Windows makes helpers of its own on the way, which nobody asked for */
    calls++; if (who(c) && strlen(seen) < 700) sprintf(seen + strlen(seen), " [type %#lx %s, instead %s%s]", t, who(c), who(r), GetCurrentThreadId() == main_thread ? "" : ", another thread");
    if (instead && who(c)) *r = *instead;
    return answer;
}
static V vt = { f_qi, f_add, f_rel, f_handle };
static F f1 = { &vt, 1 }, f2 = { &vt, 1 };
static void show(const char *what, HRESULT hr, IUnknown *u)
{
    char got[40] = "nothing"; IPersist *p; CLSID c;
    if (u) { strcpy(got, "something"); if (IUnknown_QueryInterface(u, &IID_IPersist, (void **)&p) == S_OK) { if (IPersist_GetClassID(p, &c) == S_OK) strcpy(got, who(&c) ? who(&c) : "another"); IPersist_Release(p); } IUnknown_Release(u); }
    printf("%-34s %08lx %-9s%s\n", what, hr, got, seen); *seen = 0;
}
static void all(void)
{
    IUnknown *u = NULL; HRESULT hr; MULTI_QI q = { &IID_IUnknown }; IStorage *s; IStream *st; ILockBytes *lb; IMoniker *m; ULONG n; IBindCtx *b; 
    hr = CoCreateInstance(&CLSID_Doc60, NULL, CLSCTX_INPROC_SERVER, &IID_IUnknown, (void **)&u); show("CoCreateInstance", hr, SUCCEEDED(hr) ? u : NULL);
    hr = CoCreateInstanceEx(&CLSID_Doc60, NULL, CLSCTX_INPROC_SERVER, NULL, 1, &q); show("CoCreateInstanceEx", hr, q.pItf);
    u = NULL; hr = CoGetClassObject(&CLSID_Doc60, CLSCTX_INPROC_SERVER, NULL, &IID_IUnknown, (void **)&u); show("CoGetClassObject", hr, SUCCEEDED(hr) ? u : NULL);
    u = NULL; hr = CoCreateInstance(&CLSID_Nobody, NULL, CLSCTX_INPROC_SERVER, &IID_IUnknown, (void **)&u); show("CoCreateInstance, not there", hr, SUCCEEDED(hr) ? u : NULL);
    u = NULL; hr = CoCreateInstance(&CLSID_Doc60, NULL, CLSCTX_INPROC_SERVER, &CLSID_Nobody, (void **)&u); show("CoCreateInstance, no interface", hr, SUCCEEDED(hr) ? u : NULL);
    CreateILockBytesOnHGlobal(NULL, TRUE, &lb); StgCreateDocfileOnILockBytes(lb, STGM_CREATE | STGM_READWRITE | STGM_SHARE_EXCLUSIVE, 0, &s); WriteClassStg(s, &CLSID_Doc60);
    u = NULL; hr = OleLoad(s, &IID_IUnknown, NULL, (void **)&u); show("OleLoad", hr, NULL);
    CreateStreamOnHGlobal(NULL, TRUE, &st); IStream_Write(st, &CLSID_Doc60, 16, &n); { LARGE_INTEGER z = { 0 }; IStream_Seek(st, z, 0, NULL); }
    u = NULL; hr = OleLoadFromStream(st, &IID_IUnknown, (void **)&u); show("OleLoadFromStream", hr, NULL);
    CreateClassMoniker(&CLSID_Doc60, &m); CreateBindCtx(0, &b); u = NULL; hr = IMoniker_BindToObject(m, b, NULL, &IID_IUnknown, (void **)&u); show("a class moniker", hr, SUCCEEDED(hr) ? u : NULL);
}
/* a class of the program itself */
static HRESULT WINAPI o_qi(IClassFactory *f, REFIID i, void **o) { if (IsEqualGUID(i, &IID_IUnknown) || IsEqualGUID(i, &IID_IClassFactory)) { *o = f; return S_OK; } *o = NULL; return E_NOINTERFACE; }
static ULONG WINAPI o_ref(IClassFactory *f) { return 2; }
static HRESULT WINAPI o_make(IClassFactory *f, IUnknown *u, REFIID i, void **o) { return o_qi(f, i, o); }
static HRESULT WINAPI o_lock(IClassFactory *f, BOOL l) { return S_OK; }
static IClassFactoryVtbl ovt = { o_qi, o_ref, o_ref, o_make, o_lock }; static IClassFactory own = { &ovt };
static DWORD WINAPI other(void *x) { IUnknown *u = NULL; HRESULT hr; CoInitializeEx(NULL, COINIT_MULTITHREADED); hr = CoCreateInstance(&CLSID_Doc60, NULL, CLSCTX_INPROC_SERVER, &IID_IUnknown, (void **)&u); show("from another thread", hr, u); CoUninitialize(); return 0; }
/* the program's own object used from another apartment: the calls go through a proxy, which COM makes from a class too */
static IStream *way; static HRESULT over_hr;
static DWORD WINAPI over(void *x) { IDispatch *d = NULL; UINT n; CoInitializeEx(NULL, COINIT_MULTITHREADED); over_hr = CoGetInterfaceAndReleaseStream(way, &IID_IDispatch, (void **)&d); if (d) { IDispatch_GetTypeInfoCount(d, &n); IDispatch_Release(d); } CoUninitialize(); return 0; }
static HRESULT WINAPI d_qi(IDispatch *f, REFIID i, void **o) { if (IsEqualGUID(i, &IID_IUnknown) || IsEqualGUID(i, &IID_IDispatch)) { *o = f; return S_OK; } *o = NULL; return E_NOINTERFACE; }
static ULONG WINAPI d_ref(IDispatch *f) { return 2; }
static HRESULT WINAPI d_count(IDispatch *f, UINT *n) { *n = 0; return S_OK; }
static IDispatchVtbl dvt = { d_qi, d_ref, d_ref, d_count }; static IDispatch disp = { &dvt };
static void apartments(void)
{
    HANDLE t; DWORD w; MSG m; HRESULT hr = CoMarshalInterThreadInterfaceInStream(&IID_IDispatch, (IUnknown *)&disp, &way);
    if (hr == S_OK) { t = CreateThread(NULL, 0, over, NULL, 0, NULL); while ((w = MsgWaitForMultipleObjects(1, &t, FALSE, 20000, QS_ALLINPUT)) == WAIT_OBJECT_0 + 1) while (PeekMessageA(&m, NULL, 0, 0, PM_REMOVE)) DispatchMessageA(&m); hr = w ? HRESULT_FROM_WIN32(w) : over_hr; }
    show("to another apartment", hr, NULL);
}
static void more(void)
{
    IUnknown *u; HRESULT hr; DWORD c; WCHAR dir[MAX_PATH], file[MAX_PATH]; HANDLE h; IMoniker *m; IBindCtx *b; ULONG n; MULTI_QI q = { &IID_IUnknown }; IStorage *s; ILockBytes *lb; CLSID xml = CLSID_Doc60; IDataObject *data = NULL;
#define ONE(what, call) u = NULL; hr = call; show(what, hr, SUCCEEDED(hr) ? u : NULL)
    ONE("the interface table", CoCreateInstance(&CLSID_Git, NULL, CLSCTX_INPROC_SERVER, &IID_IUnknown, (void **)&u));
    ONE("the global options", CoCreateInstance(&CLSID_Options, NULL, CLSCTX_INPROC_SERVER, &IID_IUnknown, (void **)&u));
    ONE("the free-threaded marshaler", CoGetClassObject(&CLSID_Ftm, CLSCTX_INPROC_SERVER, NULL, &IID_IUnknown, (void **)&u));
    CoRegisterClassObject(&CLSID_Own, (IUnknown *)&own, CLSCTX_INPROC_SERVER, REGCLS_MULTIPLEUSE, &c);
    ONE("a class of the program itself", CoCreateInstance(&CLSID_Own, NULL, CLSCTX_INPROC_SERVER, &IID_IUnknown, (void **)&u)); CoRevokeClassObject(c);
    GetTempPathW(MAX_PATH, dir); swprintf(file, MAX_PATH, L"%lsnisse-filter.xml", dir); h = CreateFileW(file, GENERIC_WRITE, 0, NULL, CREATE_ALWAYS, 0, NULL); WriteFile(h, "<a/>", 4, &n, NULL); CloseHandle(h);
    CreateFileMoniker(file, &m); CreateBindCtx(0, &b); u = NULL; GetClassFile(file, &xml);
    q.pItf = NULL; hr = CoGetInstanceFromFile(NULL, (CLSID *)&CLSID_Doc60, NULL, CLSCTX_INPROC_SERVER, STGM_READ, file, 1, &q); show("CoGetInstanceFromFile", hr, q.pItf);
    CreateILockBytesOnHGlobal(NULL, TRUE, &lb); StgCreateDocfileOnILockBytes(lb, STGM_CREATE | STGM_READWRITE | STGM_SHARE_EXCLUSIVE, 0, &s); WriteClassStg(s, &CLSID_Doc60);
    q.pItf = NULL; hr = CoGetInstanceFromIStorage(NULL, NULL, NULL, CLSCTX_INPROC_SERVER, s, 1, &q); show("CoGetInstanceFromIStorage", hr, q.pItf);
    ONE("OleCreate in a storage", OleCreate(&CLSID_Doc60, &IID_IUnknown, OLERENDER_NONE, NULL, NULL, s, (void **)&u));
    ONE("OleCreateDefaultHandler", OleCreateDefaultHandler(&CLSID_Doc60, NULL, &IID_IUnknown, (void **)&u));
    DeleteFileW(file); IMoniker_Release(m); (void)data;
    WaitForSingleObject(CreateThread(NULL, 0, other, NULL, 0, NULL), INFINITE);
    if (!instead) apartments();
}
int main(void)
{
    HRESULT (WINAPI *reg)(void *) = (void *)GetProcAddress(GetModuleHandleA("ole32"), "CoRegisterActivationFilter"); if (!reg) reg = (void *)GetProcAddress(LoadLibraryA("combase"), "CoRegisterActivationFilter");
    main_thread = GetCurrentThreadId();
    if (getenv("BEFORE")) printf("before CoInitialize %08lx\n", reg(&f1));
    CoInitialize(NULL);
    printf("nothing %08lx\n", reg(NULL));
    printf("a filter %08lx", reg(&f1)); printf(" references %ld\n", f1.ref);
    printf("the same again %08lx", reg(&f1)); printf(" references %ld\n", f1.ref);
    printf("another %08lx", reg(&f2)); printf(" references %ld\n", f2.ref);
    printf("nothing after that %08lx\n", reg(NULL));
    puts("--- it agrees"); answer = S_OK; all(); more();
    puts("--- it agrees with S_FALSE"); answer = S_FALSE; all();
    puts("--- it wants another class"); answer = S_OK; instead = &CLSID_Doc30; all(); more(); instead = NULL;
    puts("--- it refuses"); answer = 0x80040111; all(); more();
    answer = S_OK; CoUninitialize(); printf("after CoUninitialize references %ld\n", f1.ref); CoInitialize(NULL); *seen = 0; all();
    return 0;
}
