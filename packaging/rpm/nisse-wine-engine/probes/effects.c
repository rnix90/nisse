/* SPDX-License-Identifier: GPL-2.0-or-later
 * Windows.UI.Composition.CompositionCapabilities (N-927m): Teams asks whether effects are fast before it draws its title bar, and ended because there was no such class.
 * Runs on Windows and on Wine. What the two questions are answered with depends on the computer (Windows says no in a remote session, or with a weak graphics card), so
 * only their kind is printed. */
#define COBJMACROS
#include <stdio.h>
#include <windows.h>
#include <roapi.h>
#include <winstring.h>
#include <inspectable.h>
typedef struct cap cap; typedef struct { HRESULT (WINAPI *qi)(cap *, REFIID, void **); ULONG (WINAPI *add)(cap *); ULONG (WINAPI *rel)(cap *); HRESULT (WINAPI *iids)(cap *, ULONG *, IID **); HRESULT (WINAPI *name)(cap *, HSTRING *); HRESULT (WINAPI *trust)(cap *, TrustLevel *);
    HRESULT (WINAPI *supported)(cap *, BYTE *); HRESULT (WINAPI *fast)(cap *, BYTE *); HRESULT (WINAPI *add_changed)(cap *, void *, INT64 *); HRESULT (WINAPI *remove_changed)(cap *, INT64); } capv; struct cap { capv *v; };
typedef struct fac fac; typedef struct { HRESULT (WINAPI *qi)(fac *, REFIID, void **); ULONG (WINAPI *add)(fac *); ULONG (WINAPI *rel)(fac *); void *insp[3]; HRESULT (WINAPI *for_window)(fac *, HWND, cap **); } facv; struct fac { facv *v; };
typedef struct st st; typedef struct { HRESULT (WINAPI *qi)(st *, REFIID, void **); ULONG (WINAPI *add)(st *); ULONG (WINAPI *rel)(st *); void *insp[3]; HRESULT (WINAPI *for_view)(st *, cap **); } stv; struct st { stv *v; };
static const GUID IInterop = { 0x2c9db356, 0xe70d, 0x4642, { 0x82, 0x98, 0xbc, 0x4a, 0xa5, 0xb4, 0x86, 0x5c } }, IStatics = { 0xf7b7a86e, 0x6416, 0x49e5, { 0x8d, 0xdf, 0xaf, 0xe9, 0x49, 0xe2, 0x05, 0x62 } };
int main(void)
{
    static const WCHAR name[] = L"Windows.UI.Composition.CompositionCapabilities"; HSTRING s; fac *f = NULL; st *t = NULL; cap *c = NULL, *d = NULL; HRESULT hr; HWND w; BYTE b; HSTRING n;
    RoInitialize(RO_INIT_SINGLETHREADED); WindowsCreateString(name, wcslen(name), &s); hr = RoGetActivationFactory(s, &IInterop, (void **)&f); printf("for windows          %08lx\n", hr); if (FAILED(hr)) return 1;
    w = CreateWindowA("STATIC", "x", WS_OVERLAPPEDWINDOW, 0, 0, 90, 90, 0, 0, 0, 0);
    hr = f->v->for_window(f, w, &c); printf("before there is a queue %08lx %s\n", hr, c ? "an object" : "nothing");
    { typedef struct { DWORD size; int thread, apartment; } OPT; OPT o = { 12, 2, 0 }; void *q; hr = ((HRESULT (WINAPI *)(OPT, void **))GetProcAddress(LoadLibraryA("coremessaging"), "CreateDispatcherQueueController"))(o, &q); printf("a dispatcher queue   %08lx\n", hr); }
    hr = f->v->for_window(f, w, &c); printf("a window             %08lx %s\n", hr, c ? "an object" : "nothing"); hr = f->v->for_window(f, w, &d); printf("the same window      %08lx %s\n", hr, c == d ? "the same object" : "another object");
    d = (cap *)1; hr = f->v->for_window(f, NULL, &d); printf("no window            %08lx %s\n", hr, d ? "touched or not" : "nothing"); d = (cap *)1; hr = f->v->for_window(f, (HWND)0x12345678, &d); printf("a bad window         %08lx %s\n", hr, d ? "touched or not" : "nothing");
    if (!c) return 1;
    b = 7; hr = c->v->supported(c, &b); printf("supported            %08lx %s\n", hr, b <= 1 ? "yes or no" : "?"); b = 7; hr = c->v->fast(c, &b); printf("fast                 %08lx %s\n", hr, b <= 1 ? "yes or no" : "?");
    hr = c->v->name(c, &n); printf("its name             %08lx %ls\n", hr, SUCCEEDED(hr) ? WindowsGetStringRawBuffer(n, NULL) : L"");
    hr = RoGetActivationFactory(s, &IStatics, (void **)&t); printf("for views            %08lx\n", hr); if (t) { d = NULL; hr = t->v->for_view(t, &d); printf("without a view       %08lx\n", hr); }
    return 0;
}
