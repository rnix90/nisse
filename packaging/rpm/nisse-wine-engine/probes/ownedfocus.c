// SPDX-License-Identifier: LGPL-2.1-or-later
/* A window that gets the focus stays under the pop-ups it owns: "an owned window is always above its owner in the z-order" (Microsoft's
 * "Window Features").  What is seen on the screen is asked for, as the order of the windows alone may be right while the picture is not.
 * The windows are of the kind a window manager leaves alone, which are the ones Wine raises itself. */
#include <windows.h>
#include <stdio.h>

static COLORREF color(HWND w) { return (COLORREF)GetWindowLongPtrW(w, GWLP_USERDATA); }
static LRESULT CALLBACK proc(HWND w, UINT m, WPARAM wp, LPARAM lp)
{
    if (m == WM_ERASEBKGND) { RECT r; HBRUSH b = CreateSolidBrush(color(w)); GetClientRect(w, &r); FillRect((HDC)wp, &r, b); DeleteObject(b); return 1; }
    return DefWindowProcW(w, m, wp, lp);
}
static void pump(int ms) { MSG m; DWORD end = GetTickCount() + ms; while ((int)(end - GetTickCount()) > 0) { while (PeekMessageW(&m, 0, 0, 0, PM_REMOVE)) DispatchMessageW(&m); Sleep(10); } }
static HWND make(HWND owner, int x, int size, COLORREF c)
{
    HWND w = CreateWindowExW(WS_EX_NOACTIVATE | WS_EX_TOOLWINDOW, L"nisse owned", L"", WS_POPUP, x, x, size, size, owner, NULL, NULL, NULL);
    SetWindowLongPtrW(w, GWLP_USERDATA, c); ShowWindow(w, SW_SHOWNOACTIVATE); return w;
}
static const char *seen(int x)
{
    HDC dc = GetDC(NULL); COLORREF c = GetPixel(dc, x, x); ReleaseDC(NULL, dc);
    return c == RGB(255, 0, 0) ? "the owner" : c == RGB(0, 255, 0) ? "its pop-up" : c == RGB(0, 0, 255) ? "the pop-up's pop-up" : "something else";
}
static void look(const char *when) { pump(400); printf("%s: %s, %s, %s\n", when, seen(110), seen(140), seen(170)); fflush(stdout); }

int main(void)
{
    WNDCLASSW c = {0}; HWND a, b, d;
    c.lpfnWndProc = proc; c.lpszClassName = L"nisse owned"; RegisterClassW(&c);
    a = make(NULL, 100, 200, RGB(255, 0, 0)); b = make(a, 130, 120, RGB(0, 255, 0)); d = make(b, 160, 60, RGB(0, 0, 255));
    look("shown");
    SetForegroundWindow(a); look("the owner has the focus"); printf("it has it: %d\n", GetForegroundWindow() == a);
    SetForegroundWindow(b); look("its pop-up has the focus");
    SetForegroundWindow(a); look("the owner again");
    ShowWindow(b, SW_HIDE); SetForegroundWindow(d); SetForegroundWindow(a); look("one hidden");
    return 0;
}
