/* vissurf.cpp: pictures of a part of the tree: CompositionVisualSurface (N-927t). nisse's own probe; SPDX-License-Identifier: LGPL-2.1-or-later
 * x86_64-w64-mingw32-g++ -static vissurf.cpp -o vissurf.exe -lruntimeobject -lole32 -lgdi32 (Wine's headers if the compiler's are older)
 * WinUI moves things between pages and gives them shadows with these. */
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
static void look(const char *what, int y = 24) // a row of the 160 x 48 picture, one letter for each 8 pixels
{
    HDC s = GetDC(NULL), m = CreateCompatibleDC(s); HBITMAP b = CreateCompatibleBitmap(s, 160, 48); RECT r; SelectObject(m, b); wait(200); GetWindowRect(top, &r); BitBlt(m, 0, 0, 160, 48, s, r.left, r.top, SRCCOPY); printf("  %-34s", what);
    for (int x = 4; x < 160; x += 8) { COLORREF c = GetPixel(m, x, y); int R = GetRValue(c), G = GetGValue(c), B = GetBValue(c); putchar(R > 240 && G > 240 && B > 240 ? '.' : R > 240 && G < 15 && B < 15 ? 'r' : G > 240 && R < 15 && B < 15 ? 'g' : B > 240 && R < 15 && G < 15 ? 'b' : R > 240 && G > 110 && G < 145 && B > 110 && B < 145 ? 'p' : '?'); }
    putchar('\n'); DeleteDC(m); DeleteObject(b); ReleaseDC(NULL, s);
}
static wuc::IVisual *block(BYTE r, BYTE g, BYTE b, float x, float y, float w, float h)
{
    wuc::ICompositionColorBrush *c; wuc::ISpriteVisual *s; comp->CreateColorBrushWithColor({255, r, g, b}, &c); comp->CreateSpriteVisual(&s); s->put_Brush(as<wuc::ICompositionBrush>(c)); wuc::IVisual *v = as<wuc::IVisual>(s); v->put_Size({w, h}); v->put_Offset({x, y, 0}); return v;
}
static wuc::IVisual *group(wuc::IVisual *a, wuc::IVisual *b = nullptr) { wuc::IContainerVisual *c; wuc::IVisualCollection *l; comp->CreateContainerVisual(&c); c->get_Children(&l); l->InsertAtTop(a); if (b) l->InsertAtTop(b); return as<wuc::IVisual>(c); }
static wuc::ICompositionVisualSurface *picture(wuc::IVisual *of, float w = 0, float h = 0, float x = 0, float y = 0) { wuc::ICompositionVisualSurface *s = nullptr; maker->CreateVisualSurface(&s); if (of) s->put_SourceVisual(of); if (w || h) s->put_SourceSize({w, h}); if (x || y) s->put_SourceOffset({x, y}); return s; }
static wuc::ICompositionSurfaceBrush *paint; static wuc::IVisual *shower;
static void show(wuc::ICompositionVisualSurface *s, float w = 80, float h = 48, wuc::CompositionStretch stretch = wuc::CompositionStretch_None, bool topleft = true)
{
    wuc::ISpriteVisual *v; shown->RemoveAll(); wuc::ICompositionSurface *cs = as<wuc::ICompositionSurface>(s); HRESULT hr = comp->CreateSurfaceBrushWithSurface(cs, &paint); if (hr) printf("  brush %08lx\n", hr); paint->put_Stretch(stretch); if (topleft) { paint->put_HorizontalAlignmentRatio(0); paint->put_VerticalAlignmentRatio(0); }
    comp->CreateSpriteVisual(&v); v->put_Brush(as<wuc::ICompositionBrush>(paint)); shower = as<wuc::IVisual>(v); shower->put_Size({w, h}); shown->InsertAtTop(shower);
}
static void tell(wuc::ICompositionVisualSurface *s) { wuc::IVisual *v = (wuc::IVisual *)1; num::Vector2 o = {9, 9}, z = {9, 9}; HRESULT a = s->get_SourceVisual(&v), b = s->get_SourceOffset(&o), c = s->get_SourceSize(&z); printf("  %08lx %s, %08lx %g %g, %08lx %g %g\n", a, v ? "a visual" : "no visual", b, o.X, o.Y, c, z.X, z.Y); }

int main()
{
    setvbuf(stdout, NULL, _IONBF, 0); RoInitialize(RO_INIT_SINGLETHREADED); ((BOOL (WINAPI *)(HANDLE))GetProcAddress(GetModuleHandleA("user32"), "SetProcessDpiAwarenessContext"))((HANDLE)-4);
    DispatcherQueueOptions o = {sizeof(o), DQTYPE_THREAD_CURRENT, DQTAT_COM_NONE}; void *queue = NULL; ((HRESULT (WINAPI *)(DispatcherQueueOptions, void **))GetProcAddress(LoadLibraryA("coremessaging"), "CreateDispatcherQueueController"))(o, &queue);
    HSTRING n; IInspectable *made = NULL; WindowsCreateString(L"Windows.UI.Composition.Compositor", 33, &n); HRESULT hr = RoActivateInstance(n, &made); comp = as<wuc::ICompositor>(made); if (!comp) { printf("no compositor %08lx\n", hr); return 1; }
    hr = comp->QueryInterface(__uuidof(wuc::ICompositorWithVisualSurface), (void **)&maker); printf("maker %08lx\n", hr); if (hr) return 1;
    WNDCLASSA wc = {}; wc.lpfnWndProc = DefWindowProcA; wc.hInstance = GetModuleHandleA(NULL); wc.lpszClassName = "nisse vissurf"; RegisterClassA(&wc);
    top = CreateWindowExA(WS_EX_TOPMOST | WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE | WS_EX_NOREDIRECTIONBITMAP, wc.lpszClassName, "", WS_POPUP, 40, 40, 160, 48, NULL, NULL, wc.hInstance, NULL); ShowWindow(top, SW_SHOWNOACTIVATE);
    wuc::Desktop::IDesktopWindowTarget *target; wuc::IContainerVisual *root, *front; as<wuc::ICompositorDesktopInterop>(comp)->CreateDesktopWindowTarget(top, TRUE, &target); comp->CreateContainerVisual(&root); comp->CreateContainerVisual(&front); as<wuc::ICompositionTarget>(target)->put_Root(as<wuc::IVisual>(root));
    wuc::IVisualCollection *all; root->get_Children(&all); all->InsertAtTop(block(255, 255, 255, 0, 0, 160, 48)); all->InsertAtTop(as<wuc::IVisual>(front)); front->get_Children(&shown); look("nothing");

    printf("as it comes\n"); wuc::ICompositionVisualSurface *s = picture(NULL); tell(s); HSTRING name; as<IInspectable>(s)->GetRuntimeClassName(&name); printf("  %ls\n", WindowsGetStringRawBuffer(name, NULL)); printf("  a surface %d, an object %d\n", !!as<wuc::ICompositionSurface>(s), !!as<wuc::ICompositionObject>(s));
    show(s); look("of nothing");
    wuc::IVisual *red = block(255, 0, 0, 0, 0, 40, 48); printf("  set %08lx, ", s->put_SourceVisual(red)); printf("%08lx, %08lx\n", s->put_SourceOffset({4, 5}), s->put_SourceSize({30, 20})); tell(s); printf("  taken away %08lx\n", s->put_SourceVisual(NULL)); tell(s);
    printf("  odd sizes %08lx", s->put_SourceSize({-5, 3})); printf(" %08lx\n", s->put_SourceSize({1e9f, 3})); tell(s);

    printf("what is shown\n"); show(picture(red)); look("no size"); show(picture(red, 40, 48)); look("its size"); show(picture(red, 24, 48)); look("smaller"); show(picture(red, 24, 48), 80, 48, wuc::CompositionStretch_Fill); look("smaller, stretched"); show(picture(red, 64, 48), 80, 48, wuc::CompositionStretch_Fill); look("bigger, stretched"); show(picture(red, 64, 48), 80, 48, wuc::CompositionStretch_Uniform, false); look("bigger, uniform, in the middle");
    show(picture(red, 40, 48, 16, 0)); look("from 16"); show(picture(red, 40, 48, -16, 0)); look("from -16"); show(picture(red, 40, 20, 0, -8)); look("from -8 down, below", 4); look("from -8 down, above", 14); look("from -8 down, the end", 22);
    wuc::IVisual *away = block(0, 255, 0, 24, 0, 40, 48); show(picture(away, 80, 48)); look("a visual with an offset"); wuc::IVisual *both = group(block(255, 0, 0, 0, 0, 16, 48), block(0, 0, 255, 32, 0, 16, 48)); show(picture(both, 80, 48)); look("a group"); both->put_Offset({40, 0, 0}); look("a group with an offset"); both->put_Offset({0, 0, 0});
    both->put_Scale({2, 1, 1}); look("a group twice as wide"); both->put_Scale({1, 1, 1}); both->put_Opacity(.5f); wuc::IVisual *half = block(255, 0, 0, 0, 0, 40, 48); half->put_Opacity(.5f); show(picture(half, 40, 48)); look("half seen"); wuc::IVisual *in = group(half); show(picture(in, 40, 48)); look("half seen, in a group");
    half->put_Opacity(1); shower->put_Opacity(.5f); look("whole, shown half"); wuc::IVisual *gone = block(255, 0, 0, 0, 0, 40, 48); gone->put_IsVisible(FALSE); show(picture(gone, 40, 48)); look("not visible"); gone->put_IsVisible(TRUE); look("visible again");
    wuc::IVisual *clipped = block(255, 0, 0, 0, 0, 40, 48); wuc::IInsetClip *clip; comp->CreateInsetClipWithInsets(8, 0, 8, 0, &clip); clipped->put_Clip(as<wuc::ICompositionClip>(clip)); show(picture(clipped, 40, 48)); look("with a clip");

    printf("changes\n"); wuc::IVisual *lively = block(0, 255, 0, 0, 0, 40, 48); wuc::ICompositionVisualSurface *t = picture(lively, 40, 48); show(t); look("before"); as<wuc::ISpriteVisual>(lively)->put_Brush(NULL); wuc::ICompositionColorBrush *blue; comp->CreateColorBrushWithColor({255, 0, 0, 255}, &blue); as<wuc::ISpriteVisual>(lively)->put_Brush(as<wuc::ICompositionBrush>(blue)); look("another color");
    lively->put_Size({16, 48}); look("narrower"); t->put_SourceSize({8, 48}); look("a smaller part"); t->put_SourceSize({40, 48}); t->put_SourceOffset({8, 0}); look("another place"); t->put_SourceVisual(red); t->put_SourceOffset({0, 0}); look("another visual"); t->put_SourceVisual(NULL); look("none");

    printf("both there and in a picture\n"); wuc::IVisual *there = block(0, 255, 0, 96, 0, 40, 48), *grand = group(there); show(picture(there, 40, 48)); shown->InsertAtTop(grand); look("the visual itself"); show(picture(there, 160, 48), 160); shown->InsertAtBottom(grand); look("the visual, the wide part"); grand->put_Offset({-8, 0, 0}); look("what it is in moves");
    show(picture(grand, 160, 48), 160); look("what it is in"); wuc::IVisual *paper = as<wuc::IVisual>(front); show(picture(paper, 160, 48, -16, 0), 160); shown->InsertAtBottom(block(255, 0, 0, 0, 0, 16, 48)); look("a picture of itself");

    printf("pictures of pictures\n"); show(picture(red, 40, 48)); wuc::IVisual *inner = shower; shown->RemoveAll(); show(picture(inner, 24, 48)); look("one of another"); wuc::ICompositionMaskBrush *mask; as<wuc::ICompositor2>(comp)->CreateMaskBrush(&mask); show(picture(group(block(255, 0, 0, 0, 0, 16, 48), block(255, 0, 0, 32, 0, 16, 48)), 80, 48)); wuc::ICompositionSurfaceBrush *holes = paint; mask->put_Mask(as<wuc::ICompositionBrush>(holes)); mask->put_Source(as<wuc::ICompositionBrush>(blue)); as<wuc::ISpriteVisual>(shower)->put_Brush(as<wuc::ICompositionBrush>(mask)); look("as a mask");
    printf("closed\n"); wuc::ICompositionVisualSurface *c = picture(red, 40, 48); show(c); look("open"); wf::IClosable *close = as<wf::IClosable>(c); printf("  closing %08lx\n", close ? close->Close() : E_NOINTERFACE); look("closed"); { num::Vector2 z; wuc::IVisual *v = NULL; printf("  then %08lx %08lx\n", c->get_SourceSize(&z), c->get_SourceVisual(&v)); }
    wuc::IVisual *dead = block(0, 255, 0, 0, 0, 40, 48); show(picture(dead, 40, 48)); look("its visual open"); close = as<wf::IClosable>(dead); printf("  closing %08lx\n", close ? close->Close() : E_NOINTERFACE); look("its visual closed");
    fflush(stdout); TerminateProcess(GetCurrentProcess(), 0);
}
