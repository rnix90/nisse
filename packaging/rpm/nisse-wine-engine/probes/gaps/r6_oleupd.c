/* SPDX-License-Identifier: LGPL-2.1-or-later */
/* IOleObject::Update of the default handler when a server for the class can be started: what the handler does. */
#define COBJMACROS
#include <initguid.h>
#include <windows.h>
#include <ole2.h>
#include <stdio.h>
#include <stdlib.h>

static GUID A = { 0x6a1f0d01,0x7d2e,0x4b55,{ 0x9a,0x10,0x3c,0x5e,0x7f,0x91,0xa2,0x01 } }; /* one for each run */
static HANDLE fail; static LONG refs;
static IOleObject obj; static IPersistStorage stg; static IDataObject data;
static HRESULT qi(REFIID r, void **p)
{
    *p = NULL;
    if (IsEqualIID(r, &IID_IUnknown) || IsEqualIID(r, &IID_IOleObject)) *p = &obj;
    else if (IsEqualIID(r, &IID_IPersistStorage)) *p = &stg; else if (IsEqualIID(r, &IID_IDataObject)) *p = &data;
    if (*p) { refs++; return S_OK; } return E_NOINTERFACE;
}
#define SAY(...) printf("   server: " __VA_ARGS__)
static ULONG WINAPI add(void *i) { return ++refs; }
static ULONG WINAPI rel(void *i) { return --refs; }
static HRESULT WINAPI oqi(IOleObject *i, REFIID r, void **p) { return qi(r, p); }
static HRESULT WINAPI o_setsite(IOleObject *i, IOleClientSite *s) { SAY("SetClientSite\n"); return S_OK; }
static HRESULT WINAPI o_getsite(IOleObject *i, IOleClientSite **s) { *s = NULL; return E_NOTIMPL; }
static HRESULT WINAPI o_names(IOleObject *i, LPCOLESTR a, LPCOLESTR b) { SAY("SetHostNames\n"); return S_OK; }
static HRESULT WINAPI o_close(IOleObject *i, DWORD s) { SAY("Close %lu\n", s); return S_OK; }
static HRESULT WINAPI o_setmk(IOleObject *i, DWORD w, IMoniker *m) { return S_OK; }
static HRESULT WINAPI o_getmk(IOleObject *i, DWORD a, DWORD w, IMoniker **m) { return E_NOTIMPL; }
static HRESULT WINAPI o_init(IOleObject *i, IDataObject *d, BOOL c, DWORD r) { return E_NOTIMPL; }
static HRESULT WINAPI o_clip(IOleObject *i, DWORD r, IDataObject **d) { return E_NOTIMPL; }
static HRESULT WINAPI o_verb(IOleObject *i, LONG v, LPMSG m, IOleClientSite *s, LONG x, HWND h, LPCRECT r) { SAY("DoVerb\n"); return S_OK; }
static HRESULT WINAPI o_verbs(IOleObject *i, IEnumOLEVERB **e) { return E_NOTIMPL; }
static HRESULT WINAPI o_update(IOleObject *i) { SAY("Update\n"); return WaitForSingleObject(fail, 0) ? S_OK : E_ACCESSDENIED; }
static HRESULT WINAPI o_uptodate(IOleObject *i) { SAY("IsUpToDate\n"); return S_OK; }
static HRESULT WINAPI o_id(IOleObject *i, CLSID *c) { *c = A; return S_OK; }
static HRESULT WINAPI o_type(IOleObject *i, DWORD f, LPOLESTR *t) { return E_NOTIMPL; }
static HRESULT WINAPI o_setext(IOleObject *i, DWORD a, SIZEL *s) { return S_OK; }
static HRESULT WINAPI o_getext(IOleObject *i, DWORD a, SIZEL *s) { return E_NOTIMPL; }
static HRESULT WINAPI o_adv(IOleObject *i, IAdviseSink *s, DWORD *c) { *c = 1; return S_OK; }
static HRESULT WINAPI o_unadv(IOleObject *i, DWORD c) { return S_OK; }
static HRESULT WINAPI o_enum(IOleObject *i, IEnumSTATDATA **e) { return E_NOTIMPL; }
static HRESULT WINAPI o_misc(IOleObject *i, DWORD a, DWORD *s) { *s = 0; return S_OK; }
static HRESULT WINAPI o_scheme(IOleObject *i, LOGPALETTE *p) { return E_NOTIMPL; }
static IOleObjectVtbl ov = { oqi, (void *)add, (void *)rel, o_setsite, o_getsite, o_names, o_close, o_setmk, o_getmk, o_init, o_clip, o_verb, o_verbs, o_update,
    o_uptodate, o_id, o_type, o_setext, o_getext, o_adv, o_unadv, o_enum, o_misc, o_scheme };
static HRESULT WINAPI sqi(IPersistStorage *i, REFIID r, void **p) { return qi(r, p); }
static HRESULT WINAPI s_id(IPersistStorage *i, CLSID *c) { *c = A; return S_OK; }
static HRESULT WINAPI s_dirty(IPersistStorage *i) { return S_FALSE; }
static HRESULT WINAPI s_init(IPersistStorage *i, IStorage *s) { SAY("InitNew\n"); return S_OK; }
static HRESULT WINAPI s_load(IPersistStorage *i, IStorage *s) { SAY("Load\n"); return S_OK; }
static HRESULT WINAPI s_save(IPersistStorage *i, IStorage *s, BOOL b) { SAY("Save\n"); return S_OK; }
static HRESULT WINAPI s_done(IPersistStorage *i, IStorage *s) { return S_OK; }
static HRESULT WINAPI s_hands(IPersistStorage *i) { return S_OK; }
static IPersistStorageVtbl sv = { sqi, (void *)add, (void *)rel, s_id, s_dirty, s_init, s_load, s_save, s_done, s_hands };
static HRESULT WINAPI dqi(IDataObject *i, REFIID r, void **p) { return qi(r, p); }
static HRESULT WINAPI d_get(IDataObject *i, FORMATETC *f, STGMEDIUM *m) { return DV_E_FORMATETC; }
static HRESULT WINAPI d_here(IDataObject *i, FORMATETC *f, STGMEDIUM *m) { return DV_E_FORMATETC; }
static HRESULT WINAPI d_query(IDataObject *i, FORMATETC *f) { return DV_E_FORMATETC; }
static HRESULT WINAPI d_canon(IDataObject *i, FORMATETC *f, FORMATETC *g) { return E_NOTIMPL; }
static HRESULT WINAPI d_set(IDataObject *i, FORMATETC *f, STGMEDIUM *m, BOOL b) { return E_NOTIMPL; }
static HRESULT WINAPI d_enum(IDataObject *i, DWORD d, IEnumFORMATETC **e) { return E_NOTIMPL; }
static HRESULT WINAPI d_adv(IDataObject *i, FORMATETC *f, DWORD a, IAdviseSink *s, DWORD *c) { return OLE_E_ADVISENOTSUPPORTED; }
static HRESULT WINAPI d_unadv(IDataObject *i, DWORD c) { return S_OK; }
static HRESULT WINAPI d_enumadv(IDataObject *i, IEnumSTATDATA **e) { return E_NOTIMPL; }
static IDataObjectVtbl dv = { dqi, (void *)add, (void *)rel, d_get, d_here, d_query, d_canon, d_set, d_enum, d_adv, d_unadv, d_enumadv };
static HRESULT WINAPI cqi(IClassFactory *i, REFIID r, void **p)
{
    if (IsEqualIID(r, &IID_IUnknown) || IsEqualIID(r, &IID_IClassFactory)) { *p = i; return S_OK; } *p = NULL; return E_NOINTERFACE;
}
static ULONG WINAPI cadd(IClassFactory *i) { return 2; }
static ULONG WINAPI crel(IClassFactory *i) { return 1; }
static HRESULT WINAPI ccreate(IClassFactory *i, IUnknown *o, REFIID r, void **p) { SAY("created\n"); return qi(r, p); }
static HRESULT WINAPI clock(IClassFactory *i, BOOL b) { return S_OK; }
static IClassFactoryVtbl cv = { cqi, cadd, crel, ccreate, clock };
static IClassFactory factory = { &cv };

static void serve(DWORD id)
{
    char n[40]; DWORD cookie; MSG msg; HANDLE up, stop;
    A.Data1 = id; sprintf(n, "r6-up-%lx", id); up = OpenEventA(EVENT_MODIFY_STATE, FALSE, n); sprintf(n, "r6-stop-%lx", id); stop = OpenEventA(SYNCHRONIZE, FALSE, n);
    sprintf(n, "r6-fail-%lx", id); fail = OpenEventA(SYNCHRONIZE, FALSE, n);
    CoRegisterClassObject(&A, (IUnknown *)&factory, CLSCTX_LOCAL_SERVER, REGCLS_MULTIPLEUSE, &cookie); SetEvent(up);
    while (MsgWaitForMultipleObjects(1, &stop, FALSE, 20000, QS_ALLINPUT) == 1) while (PeekMessageA(&msg, NULL, 0, 0, PM_REMOVE)) DispatchMessageA(&msg);
    CoRevokeClassObject(cookie);
}
static void run(const char *what, BOOL first)
{
    IUnknown *unk; IOleObject *o; IRunnableObject *ro; IPersistStorage *ps; IStorage *st; HRESULT hr;
    hr = OleCreateDefaultHandler(&A, NULL, &IID_IUnknown, (void **)&unk); if (hr) { printf("%s: no handler %08lx\n", what, hr); return; }
    IUnknown_QueryInterface(unk, &IID_IOleObject, (void **)&o); IUnknown_QueryInterface(unk, &IID_IRunnableObject, (void **)&ro);
    IUnknown_QueryInterface(unk, &IID_IPersistStorage, (void **)&ps);
    StgCreateDocfile(NULL, STGM_READWRITE | STGM_SHARE_EXCLUSIVE | STGM_DELETEONRELEASE, 0, &st); hr = IPersistStorage_InitNew(ps, st);
    printf("%s: InitNew %08lx running %d\n", what, hr, IRunnableObject_IsRunning(ro));
    if (first) { hr = IRunnableObject_Run(ro, NULL); printf("%s: Run %08lx running %d\n", what, hr, IRunnableObject_IsRunning(ro)); }
    hr = IOleObject_Update(o); printf("%s: Update %08lx running %d\n", what, hr, IRunnableObject_IsRunning(ro));
    hr = IOleObject_Update(o); printf("%s: Update again %08lx running %d\n", what, hr, IRunnableObject_IsRunning(ro));
    hr = IOleObject_IsUpToDate(o); printf("%s: IsUpToDate %08lx\n", what, hr);
    hr = IOleObject_Close(o, OLECLOSE_NOSAVE); printf("%s: Close %08lx running %d\n", what, hr, IRunnableObject_IsRunning(ro));
    IPersistStorage_Release(ps); IStorage_Release(st); IRunnableObject_Release(ro); IOleObject_Release(o); IUnknown_Release(unk);
}
int main(int argc, char **argv)
{
    char n[40], cmd[400]; HANDLE up, stop; STARTUPINFOA si = { sizeof(si) }; PROCESS_INFORMATION pi;
    setvbuf(stdout, NULL, _IONBF, 0); obj.lpVtbl = &ov; stg.lpVtbl = &sv; data.lpVtbl = &dv; OleInitialize(NULL);
    if (argc > 1) { serve(strtoul(argv[1], NULL, 16)); return 0; }
    A.Data1 = GetCurrentProcessId(); sprintf(n, "r6-up-%lx", A.Data1); up = CreateEventA(NULL, FALSE, FALSE, n); sprintf(n, "r6-stop-%lx", A.Data1); stop = CreateEventA(NULL, TRUE, FALSE, n);
    sprintf(n, "r6-fail-%lx", A.Data1); fail = CreateEventA(NULL, TRUE, FALSE, n);
    run("no server", FALSE);
    sprintf(cmd, "\"%s\" %lx", argv[0], A.Data1); si.dwFlags = STARTF_USESTDHANDLES; si.hStdOutput = GetStdHandle(STD_OUTPUT_HANDLE); si.hStdError = GetStdHandle(STD_ERROR_HANDLE);
    SetHandleInformation(si.hStdOutput, HANDLE_FLAG_INHERIT, HANDLE_FLAG_INHERIT);
    if (!CreateProcessA(NULL, cmd, NULL, NULL, TRUE, 0, NULL, NULL, &si, &pi)) { printf("no process %lu\n", GetLastError()); return 1; }
    printf("server starts: %lu\n", WaitForSingleObject(up, 15000));
    run("server", FALSE); run("server that is running", TRUE);
    SetEvent(fail); run("server that fails", FALSE); run("server that is running and fails", TRUE);
    SetEvent(stop); printf("server ends: %lu\n", WaitForSingleObject(pi.hProcess, 15000));
    return 0;
}
