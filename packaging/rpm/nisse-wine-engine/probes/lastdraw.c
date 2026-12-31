/* lastdraw.c: a window whose program draws a few pictures and then waits shows the last one (N-927p: the installer of LabVIEW seemed to hang). nisse's own probe; SPDX-License-Identifier: LGPL-2.1-or-later
 * x86_64-w64-mingw32-gcc lastdraw.c -o lastdraw.exe -ld3d9 -lopengl32 -lgdi32
 * Another process looks at the screen: the one that draws would bring its own picture there by looking. */
#define COBJMACROS
#include <initguid.h>
#include <windows.h>
#include <d3d9.h>
#include <GL/gl.h>
#include <stdio.h>
enum { W = 600, H = 400 };
static const DWORD colors[] = {0xffff0000, 0xff00ff00, 0xff0000ff, 0xffffff00};
static HANDLE ask, answer;

static int looker(int argc, char **argv)
{
    HANDLE in = (HANDLE)_strtoui64(argv[2], 0, 16), out = (HANDLE)_strtoui64(argv[3], 0, 16); POINT p; DWORD n; BOOL (WINAPI *aware)(HANDLE) = (void *)GetProcAddress(GetModuleHandleA("user32"), "SetProcessDpiAwarenessContext"); if (aware) aware((HANDLE)-4);
    while (ReadFile(in, &p, sizeof(p), &n, NULL) && n == sizeof(p)) { HDC d = GetDC(NULL); COLORREF c = GetPixel(d, p.x, p.y); ReleaseDC(NULL, d); WriteFile(out, &c, sizeof(c), &n, NULL); }
    return 0;
}
static void start_looker(void)
{
    SECURITY_ATTRIBUTES sa = {sizeof(sa), NULL, TRUE}; HANDLE r1, w2; STARTUPINFOA si = {sizeof(si)}; PROCESS_INFORMATION pi; char self[MAX_PATH], line[MAX_PATH + 80]; POINT p = {0, 0}; DWORD n; COLORREF c;
    CreatePipe(&r1, &ask, &sa, 0); CreatePipe(&answer, &w2, &sa, 0); SetHandleInformation(ask, HANDLE_FLAG_INHERIT, 0); SetHandleInformation(answer, HANDLE_FLAG_INHERIT, 0);
    GetModuleFileNameA(NULL, self, MAX_PATH); sprintf(line, "\"%s\" look %llx %llx", self, (unsigned long long)(ULONG_PTR)r1, (unsigned long long)(ULONG_PTR)w2); CreateProcessA(NULL, line, NULL, NULL, TRUE, 0, NULL, NULL, &si, &pi); CloseHandle(r1); CloseHandle(w2);
    WriteFile(ask, &p, sizeof(p), &n, NULL); ReadFile(answer, &c, sizeof(c), &n, NULL);   /* it is ready */
}
static const char *seen(int x, int y) { POINT p = {x, y}; DWORD n; COLORREF c = 0; static char b[8][12]; static int k; char *s = b[k++ & 7]; WriteFile(ask, &p, sizeof(p), &n, NULL); ReadFile(answer, &c, sizeof(c), &n, NULL); sprintf(s, "%c%c%c", GetRValue(c) > 240 ? 'r' : '-', GetGValue(c) > 240 ? 'g' : '-', GetBValue(c) > 240 ? 'b' : '-'); return s; }
static const char *wanted(DWORD c) { static char s[4]; sprintf(s, "%c%c%c", c & 0xff0000 ? 'r' : '-', c & 0xff00 ? 'g' : '-', c & 0xff ? 'b' : '-'); return s; }
/* like a program with nothing to do: it waits for messages and asks for nothing */
static void idle(int ms) { DWORD end = GetTickCount() + ms; MSG m; while ((int)(end - GetTickCount()) > 0) { while (PeekMessageA(&m, NULL, 0, 0, PM_REMOVE)) DispatchMessageA(&m); MsgWaitForMultipleObjects(0, NULL, FALSE, 50, QS_ALLINPUT); } }

struct test { const char *name; enum {GDI, GDI_KEPT, GDI_ON_GL, ON_TWO, ON_ONE, D3D9} kind; int part; HWND h; DWORD main; BOOL other; };
static void pause_(const struct test *t) { if (t->other) Sleep(400); else idle(400); }

/* paints and looks; the window's own thread does nothing in the meantime but wait for a message, when another one paints */
static DWORD WINAPI paint(void *arg)
{
    struct test *t = arg; IDirect3D9Ex *d = NULL; IDirect3DDevice9Ex *dev = NULL; HDC dc = GetDC(t->h); HGLRC rc = NULL; int k, i, right = 0; RECT all = {0, 0, W, H}, r = {100, 100, 200, 200};
    if (t->kind == GDI_ON_GL || t->kind == ON_TWO || t->kind == ON_ONE)
    {
        PIXELFORMATDESCRIPTOR p = {sizeof(p), 1, PFD_DRAW_TO_WINDOW | PFD_SUPPORT_OPENGL | PFD_SUPPORT_GDI | (t->kind == ON_TWO ? PFD_DOUBLEBUFFER : 0), PFD_TYPE_RGBA, 24}; if (t->kind == ON_TWO) p.dwFlags &= ~PFD_SUPPORT_GDI; SetPixelFormat(dc, ChoosePixelFormat(dc, &p), &p); pause_(t);   /* WINDOWS-BUGS.md 9: at the same moment is another matter */
        if (t->kind != GDI_ON_GL) { rc = wglCreateContext(dc); wglMakeCurrent(dc, rc); }
    }
    if (t->kind == D3D9)
    {
        D3DPRESENT_PARAMETERS pp = {0}; pp.Windowed = TRUE; pp.SwapEffect = D3DSWAPEFFECT_COPY; pp.hDeviceWindow = t->h; pp.BackBufferWidth = W; pp.BackBufferHeight = H; pp.BackBufferFormat = D3DFMT_X8R8G8B8; pp.PresentationInterval = D3DPRESENT_INTERVAL_IMMEDIATE;   /* as WPF does it */
        UINT card = 0; if (SUCCEEDED(Direct3DCreate9Ex(D3D_SDK_VERSION, &d))) for (card = IDirect3D9Ex_GetAdapterCount(d) - 1; card && IDirect3D9Ex_GetAdapterMonitor(d, card) != MonitorFromWindow(t->h, MONITOR_DEFAULTTOPRIMARY); card--) ;
        if (!d || FAILED(IDirect3D9Ex_CreateDeviceEx(d, card, D3DDEVTYPE_HAL, t->h, D3DCREATE_HARDWARE_VERTEXPROCESSING | D3DCREATE_FPU_PRESERVE | D3DCREATE_MULTITHREADED, &pp, NULL, &dev))) { printf("%s: no device\n", t->name); goto done; }
        if (t->part) { IDirect3DDevice9Ex_Clear(dev, 0, NULL, D3DCLEAR_TARGET, 0xffffffff, 1, 0); IDirect3DDevice9Ex_Present(dev, NULL, NULL, NULL, NULL); pause_(t); }
    }
    for (k = 0; k < 8; k++)
    {
        DWORD c = colors[k & 3];
        if (t->kind == D3D9) for (i = k & 1; i >= 0; i--) { IDirect3DDevice9Ex_Clear(dev, 0, NULL, D3DCLEAR_TARGET, i ? 0xffffffff : c, 1, 0); IDirect3DDevice9Ex_Present(dev, t->part ? &r : NULL, t->part ? &r : NULL, NULL, NULL); }
        else if (rc) { glClearColor(!!(c & 0xff0000), !!(c & 0xff00), !!(c & 0xff), 1); glClear(GL_COLOR_BUFFER_BIT); if (t->kind == ON_TWO) SwapBuffers(dc); else glFlush(); }
        else { HDC to = t->kind == GDI_KEPT ? dc : GetDC(t->h); HBRUSH b = CreateSolidBrush(RGB((c >> 16) & 255, (c >> 8) & 255, c & 255)); FillRect(to, t->part ? &r : &all, b); DeleteObject(b); if (to != dc) ReleaseDC(t->h, to); }
        pause_(t); right += !strcmp(seen(40 + 150, 40 + 150), wanted(c));
    }
    printf("  %-40s the last picture is seen %d of 8 times\n", t->name, right);
done:
    if (rc) { wglMakeCurrent(NULL, NULL); wglDeleteContext(rc); } ReleaseDC(t->h, dc);
    if (dev) IDirect3DDevice9Ex_Release(dev); if (d) IDirect3D9Ex_Release(d); if (t->other) PostThreadMessageA(t->main, WM_APP, 0, 0); return 0;
}
static void run(struct test t, BOOL other)
{
    HANDLE th; MSG m; t.other = other; t.main = GetCurrentThreadId();
    t.h = CreateWindowExA(WS_EX_TOPMOST | WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE, "nisse lastdraw", "", WS_POPUP, 40, 40, W, H, NULL, NULL, GetModuleHandleA(NULL), NULL); ShowWindow(t.h, SW_SHOWNOACTIVATE); idle(400);
    if (!other) paint(&t);
    else { th = CreateThread(NULL, 0, paint, &t, 0, NULL); while (GetMessageA(&m, NULL, 0, 0) && m.message != WM_APP) DispatchMessageA(&m); WaitForSingleObject(th, INFINITE); CloseHandle(th); }
    DestroyWindow(t.h); idle(100);
}
int main(int argc, char **argv)
{
    WNDCLASSA wc = {0}; BOOL (WINAPI *aware)(HANDLE) = (void *)GetProcAddress(GetModuleHandleA("user32"), "SetProcessDpiAwarenessContext");
    if (argc > 3) return looker(argc, argv);
    if (aware) aware((HANDLE)-4);
    setvbuf(stdout, NULL, _IONBF, 0); start_looker(); wc.lpfnWndProc = DefWindowProcA; wc.hInstance = GetModuleHandleA(NULL); wc.lpszClassName = "nisse lastdraw"; RegisterClassA(&wc);
    static const struct test tests[] = {{"GDI", GDI}, {"GDI, a part, with one DC for all", GDI_KEPT, 1}, {"GDI in a window for OpenGL", GDI_ON_GL}, {"OpenGL with two buffers", ON_TWO}, {"OpenGL with one buffer", ON_ONE}, {"Direct3D 9", D3D9}, {"Direct3D 9, a part", D3D9, 1}}; int i, other;
    for (other = 0; other < 2; other++) { printf(other ? "another thread paints, and the one of the window waits for a message\n" : "the thread of the window paints, and then waits for messages\n"); for (i = 0; i < 7; i++) run(tests[i], other); }
    return 0;
}
