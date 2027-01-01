/* tilt.cpp: visuals seen in perspective (N-927t). nisse's own probe; SPDX-License-Identifier: LGPL-2.1-or-later
 * x86_64-w64-mingw32-g++ -static tilt.cpp -o tilt.exe -lruntimeobject -lole32 -lgdi32 (Wine's headers if the compiler's are older)
 * WinUI tilts what is pressed, and turns pages over, with matrices whose last column divides. */
#define _WIN32_WINNT 0x0a00
#define NTDDI_VERSION 0x0a00000c
#define WIDL_using_Windows_UI_Composition
#include <stdio.h>
#include <initguid.h>
#include <windows.h>
#include <roapi.h>
#include <winstring.h>
#include <dispatcherqueue.h>
#include <windows.ui.composition.h>
#include <windows.ui.composition.interop.h>
namespace wuc = ABI::Windows::UI::Composition; namespace wf = ABI::Windows::Foundation; namespace num = ABI::Windows::Foundation::Numerics;
static wuc::ICompositor *comp; static wuc::ICompositorWithVisualSurface *maker; static wuc::IVisualCollection *shown; static HWND top;
template <class T, class F> static T *as(F *from) { T *to = nullptr; if (from) from->QueryInterface(__uuidof(T), (void **)&to); return to; }
static void wait(int ms) { DWORD end = GetTickCount() + ms; MSG m; while ((int)(end - GetTickCount()) > 0) { while (PeekMessageA(&m, NULL, 0, 0, PM_REMOVE)) DispatchMessageA(&m); Sleep(5); } }
static void look(const char *what) // four rows of the 320 x 96 picture, one letter for each 8 pixels
{
    HDC s = GetDC(NULL), m = CreateCompatibleDC(s); HBITMAP b = CreateCompatibleBitmap(s, 320, 96); RECT r; SelectObject(m, b); wait(200); GetWindowRect(top, &r); BitBlt(m, 0, 0, 320, 96, s, r.left, r.top, SRCCOPY); printf("  %s\n", what);
    for (int y = 12; y < 96; y += 24) { printf("    "); for (int x = 4; x < 320; x += 8) { COLORREF c = GetPixel(m, x, y); int R = GetRValue(c), G = GetGValue(c), B = GetBValue(c); putchar(R > 240 && G > 240 && B > 240 ? '.' : R > 240 && G < 15 && B < 15 ? 'r' : G > 240 && R < 15 && B < 15 ? 'g' : B > 240 && R < 15 && G < 15 ? 'b' : R > 240 && G > 110 && G < 145 && B > 110 && B < 145 ? 'p' : '?'); } putchar('\n'); }
    DeleteDC(m); DeleteObject(b); ReleaseDC(NULL, s);
}
static wuc::IVisual *block(BYTE r, BYTE g, BYTE b, float x, float y, float w, float h)
{
    wuc::ICompositionColorBrush *c; wuc::ISpriteVisual *s; comp->CreateColorBrushWithColor({255, r, g, b}, &c); comp->CreateSpriteVisual(&s); s->put_Brush(as<wuc::ICompositionBrush>(c)); wuc::IVisual *v = as<wuc::IVisual>(s); v->put_Size({w, h}); v->put_Offset({x, y, 0}); return v;
}
static num::Matrix4x4 flat() { num::Matrix4x4 m = {}; m.M11 = m.M22 = m.M33 = m.M44 = 1; return m; }
static void show(wuc::IVisual *v) { shown->RemoveAll(); shown->InsertAtTop(v); }
static void put(wuc::IVisual *v, num::Matrix4x4 m, const char *what) { HRESULT hr = v->put_TransformMatrix(m); if (hr) printf("  %08lx\n", hr); look(what); }
static wuc::IVisual *painted(wuc::IVisual *of, float w, float h) // the same as a picture, through a surface brush
{
    wuc::ICompositionVisualSurface *s; wuc::ICompositionSurfaceBrush *p; wuc::ISpriteVisual *v; maker->CreateVisualSurface(&s); s->put_SourceVisual(of); s->put_SourceSize({w, h}); comp->CreateSurfaceBrushWithSurface(as<wuc::ICompositionSurface>(s), &p); p->put_Stretch(wuc::CompositionStretch_Fill); comp->CreateSpriteVisual(&v); v->put_Brush(as<wuc::ICompositionBrush>(p)); wuc::IVisual *r = as<wuc::IVisual>(v); r->put_Size({w, h}); return r;
}

int main()
{
    setvbuf(stdout, NULL, _IONBF, 0); RoInitialize(RO_INIT_SINGLETHREADED); ((BOOL (WINAPI *)(HANDLE))GetProcAddress(GetModuleHandleA("user32"), "SetProcessDpiAwarenessContext"))((HANDLE)-4);
    DispatcherQueueOptions o = {sizeof(o), DQTYPE_THREAD_CURRENT, DQTAT_COM_NONE}; void *queue = NULL; ((HRESULT (WINAPI *)(DispatcherQueueOptions, void **))GetProcAddress(LoadLibraryA("coremessaging"), "CreateDispatcherQueueController"))(o, &queue);
    HSTRING n; IInspectable *made = NULL; WindowsCreateString(L"Windows.UI.Composition.Compositor", 33, &n); HRESULT hr = RoActivateInstance(n, &made); comp = as<wuc::ICompositor>(made); if (!comp) { printf("no compositor %08lx\n", hr); return 1; }
    hr = comp->QueryInterface(__uuidof(wuc::ICompositorWithVisualSurface), (void **)&maker); printf("maker %08lx\n", hr); if (hr) return 1;
    WNDCLASSA wc = {}; wc.lpfnWndProc = DefWindowProcA; wc.hInstance = GetModuleHandleA(NULL); wc.lpszClassName = "nisse tilt"; RegisterClassA(&wc);
    top = CreateWindowExA(WS_EX_TOPMOST | WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE | WS_EX_NOREDIRECTIONBITMAP, wc.lpszClassName, "", WS_POPUP, 40, 40, 320, 96, NULL, NULL, wc.hInstance, NULL); ShowWindow(top, SW_SHOWNOACTIVATE);
    wuc::Desktop::IDesktopWindowTarget *target; wuc::IContainerVisual *root, *front; as<wuc::ICompositorDesktopInterop>(comp)->CreateDesktopWindowTarget(top, TRUE, &target); comp->CreateContainerVisual(&root); comp->CreateContainerVisual(&front); as<wuc::ICompositionTarget>(target)->put_Root(as<wuc::IVisual>(root));
    wuc::IVisualCollection *all; root->get_Children(&all); all->InsertAtTop(block(255, 255, 255, 0, 0, 320, 96)); all->InsertAtTop(as<wuc::IVisual>(front)); front->get_Children(&shown);
    num::Matrix4x4 m;
    printf("divided by one number\n"); wuc::IVisual *red = block(255, 0, 0, 0, 0, 160, 96); show(red); wait(500); look("as it is");
    m = flat(); m.M44 = 2; put(red, m, "by 2"); m = flat(); m.M11 = m.M22 = m.M33 = m.M44 = 500; put(red, m, "all 500"); m.M41 = 40000; put(red, m, "and 80 to the right"); red->put_Offset({80, 0, 0}); m = flat(); m.M44 = 2; put(red, m, "by 2, its offset 80"); red->put_Offset({0, 0, 0}); m = flat(); m.M44 = -2; put(red, m, "by -2");

    printf("in perspective\n"); m = flat(); m.M14 = 1 / 160.f; put(red, m, "the right side twice as far"); m = flat(); m.M14 = -1 / 320.f; put(red, m, "the right side twice as near"); m = flat(); m.M24 = 1 / 96.f; put(red, m, "the lower side twice as far"); m = flat(); m.M14 = -1 / 80.f; put(red, m, "partly behind the eye");
    m = flat(); m.M34 = 1 / 100.f; put(red, m, "only from the depth"); red->put_Offset({0, 0, 100}); put(red, m, "and its offset deep"); red->put_Offset({0, 0, 0});
    wuc::IVisual *group; { wuc::IContainerVisual *c; comp->CreateContainerVisual(&c); group = as<wuc::IVisual>(c); group->put_Size({160, 96}); } wuc::IVisualCollection *in; as<wuc::IContainerVisual>(group)->get_Children(&in); wuc::IVisual *left = block(255, 0, 0, 0, 0, 80, 96), *right = block(0, 0, 255, 80, 0, 80, 96); in->InsertAtTop(left); in->InsertAtTop(right); show(group);
    m = flat(); m.M14 = 1 / 160.f; put(group, m, "two in a group"); m = flat(); m.M34 = 1 / 100.f; put(group, m, "a group, depth"); right->put_Offset({80, 0, 100}); look("one of the two deep"); right->put_Offset({80, 0, 0});
    right->put_RotationAxis({0, 1, 0}); right->put_RotationAngleInDegrees(60); look("one of the two turned one way"); right->put_RotationAngleInDegrees(-60); look("and the other way"); right->put_RotationAngleInDegrees(0); right->put_RotationAxis({0, 0, 1});

    printf("pictures\n"); wuc::IVisual *p = painted(group, 160, 96); group->put_TransformMatrix(flat()); show(p); look("as it is"); m = flat(); m.M44 = 2; put(p, m, "by 2"); m = flat(); m.M14 = 1 / 160.f; put(p, m, "the right side twice as far"); m = flat(); m.M14 = -1 / 320.f; put(p, m, "the right side twice as near"); m = flat(); m.M24 = 1 / 96.f; put(p, m, "the lower side twice as far");

    printf("clips\n"); wuc::IInsetClip *clip; comp->CreateInsetClipWithInsets(40, 24, 40, 24, &clip); red->put_TransformMatrix(flat()); red->put_Clip(as<wuc::ICompositionClip>(clip)); show(red); look("as it is"); m = flat(); m.M44 = 2; put(red, m, "by 2"); m = flat(); m.M14 = 1 / 160.f; put(red, m, "the right side twice as far"); m = flat(); m.M24 = 1 / 96.f; put(red, m, "the lower side twice as far");
    group->put_Clip(as<wuc::ICompositionClip>(clip)); show(group); m = flat(); m.M14 = 1 / 160.f; put(group, m, "a group"); group->put_Clip(NULL); group->put_TransformMatrix(flat()); p->put_Clip(as<wuc::ICompositionClip>(clip)); show(p); put(p, m, "a picture");
    printf("half seen\n"); red->put_Clip(NULL); red->put_Opacity(.5f); show(red); put(red, m, "the right side twice as far");
    fflush(stdout); TerminateProcess(GetCurrentProcess(), 0);
}
