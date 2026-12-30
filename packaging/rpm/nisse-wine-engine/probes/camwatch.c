/* camwatch.c: who uses the cameras? MFCreateSensorActivityMonitor() of mfsensorgroup.dll (N-927p): Logitech G Hub does not start without that library.
 * nisse's own probe; SPDX-License-Identifier: LGPL-2.1-or-later
 * x86_64-w64-mingw32-gcc camwatch.c -o camwatch.exe -lole32 -luuid
 * It only listens and opens no camera. What cameras there are is not told: that depends on the computer. */
#define COBJMACROS
#include <initguid.h>
#include <windows.h>
#include <objbase.h>
#include <stdio.h>

/* from Microsoft's public documentation of mfidl.h */
DEFINE_GUID(IID_Monitor, 0xd0cef145,0xb3f4,0x4340,0xa2,0xe5,0x7a,0x50,0x80,0xca,0x05,0xcb);
DEFINE_GUID(IID_Callback, 0xde5072ee,0xdbe3,0x46dc,0x8a,0x87,0xb6,0xf6,0x31,0x19,0x47,0x51);
DEFINE_GUID(IID_Reports, 0x683f7a5e,0x4a19,0x43cd,0xb1,0xa9,0xdb,0xf4,0xab,0x3f,0x77,0x77);
typedef struct Monitor Monitor; typedef struct Reports Reports; typedef struct Callback Callback;
struct Monitor { struct { HRESULT (WINAPI *QueryInterface)(Monitor *, REFIID, void **); ULONG (WINAPI *AddRef)(Monitor *); ULONG (WINAPI *Release)(Monitor *); HRESULT (WINAPI *Start)(Monitor *); HRESULT (WINAPI *Stop)(Monitor *); } *v; };
struct Reports { struct { HRESULT (WINAPI *QueryInterface)(Reports *, REFIID, void **); ULONG (WINAPI *AddRef)(Reports *); ULONG (WINAPI *Release)(Reports *); HRESULT (WINAPI *GetCount)(Reports *, ULONG *); HRESULT (WINAPI *GetReport)(Reports *, ULONG, IUnknown **); HRESULT (WINAPI *ByName)(Reports *, LPCWSTR, IUnknown **); } *v; };
struct Callback { struct { HRESULT (WINAPI *QueryInterface)(Callback *, REFIID, void **); ULONG (WINAPI *AddRef)(Callback *); ULONG (WINAPI *Release)(Callback *); HRESULT (WINAPI *OnReport)(Callback *, Reports *); } *v; };
static volatile LONG refs = 1, calls, same_thread, cameras = -1; static DWORD me; static HRESULT beyond, noname;
static HRESULT WINAPI qi(Callback *c, REFIID iid, void **out) { if (IsEqualGUID(iid, &IID_IUnknown) || IsEqualGUID(iid, &IID_Callback)) { *out = c; InterlockedIncrement(&refs); return S_OK; } *out = NULL; return E_NOINTERFACE; }
static ULONG WINAPI addref(Callback *c) { return InterlockedIncrement(&refs); }
static ULONG WINAPI release(Callback *c) { return InterlockedDecrement(&refs); }
static HRESULT WINAPI on_report(Callback *c, Reports *r)
{
    ULONG n = 99; IUnknown *u = NULL; void *p = NULL; HRESULT hr = r->v->GetCount(r, &n); if (!calls) { cameras = hr ? -2 : (LONG)n; beyond = r->v->GetReport(r, n, &u); u = NULL; noname = r->v->ByName(r, L"no such camera", &u); if (r->v->QueryInterface(r, &IID_Reports, &p)) cameras = -3; else ((IUnknown *)p)->lpVtbl->Release(p); }
    if (GetCurrentThreadId() == me) same_thread = 1; InterlockedIncrement(&calls); return S_OK;
}
int main(void)
{
    static void *vt[] = { qi, addref, release, on_report }; Callback cb = { (void *)vt }; Monitor *m = (void *)0x55; HRESULT hr; void *p; LONG n; int i;
    HRESULT (WINAPI *create)(Callback *, Monitor **) = (void *)GetProcAddress(LoadLibraryA("mfsensorgroup.dll"), "MFCreateSensorActivityMonitor");
    HRESULT (WINAPI *startup)(ULONG, DWORD) = (void *)GetProcAddress(LoadLibraryA("mfplat.dll"), "MFStartup"); HRESULT (WINAPI *shutdown)(void) = (void *)GetProcAddress(LoadLibraryA("mfplat.dll"), "MFShutdown");
    if (!create) { printf("no such function\n"); return 1; }
    setvbuf(stdout, NULL, _IONBF, 0); me = GetCurrentThreadId();
    for (i = 0; i < 4; i++)
    {
        static const char *when[] = { "nothing started", "COM started", "Media Foundation started too", "and again" };
        if (i == 1) CoInitializeEx(NULL, COINIT_MULTITHREADED); if (i == 2) startup(0x20070, 1); printf("%s:\n", when[i]); m = (void *)0x55; calls = same_thread = 0;
        hr = create(&cb, &m); printf("  create %08lx %s, callback held %d\n", hr, m == (void *)0x55 ? "untouched" : m ? "object" : "none", refs > 1); if (hr) continue;
        hr = m->v->QueryInterface(m, &IID_Monitor, &p); printf("  its own interface %08lx\n", hr); if (!hr) ((IUnknown *)p)->lpVtbl->Release(p);
        hr = m->v->Stop(m); printf("  stop before start %08lx\n", hr); hr = m->v->Start(m); printf("  start %08lx\n", hr); Sleep(1500); printf("  a report at once: %s, on another thread: %s\n", calls ? "yes" : "no", calls ? same_thread ? "no" : "yes" : "-");
        if (calls) printf("  number of cameras %s, one beyond them %08lx, one nobody has %08lx\n", cameras >= 0 ? "told" : "not told", beyond, noname);
        n = calls; hr = m->v->Start(m); printf("  start again %08lx\n", hr); Sleep(500); printf("  another report: %s\n", calls > n ? "yes" : "no"); hr = m->v->Stop(m); printf("  stop %08lx\n", hr); hr = m->v->Stop(m); printf("  stop again %08lx\n", hr);
        n = calls; hr = m->v->Start(m); Sleep(700); printf("  start after stop %08lx, a report: %s\n", hr, calls > n ? "yes" : "no"); m->v->Stop(m); printf("  released, %lu left\n", m->v->Release(m)); Sleep(300); printf("  callback held %d\n", refs > 1);
    }
    m = (void *)0x55; hr = create(NULL, &m); printf("no callback %08lx %s\n", hr, m == (void *)0x55 ? "untouched" : m ? "object" : "none"); hr = create(&cb, NULL); printf("no place %08lx\n", hr);
    m = NULL; create(&cb, &m); shutdown(); if (m) { hr = m->v->Start(m); printf("start after Media Foundation is shut down %08lx\n", hr); m->v->Release(m); }
    fprintf(stderr, "cameras here: %ld\n", cameras); return 0;
}
