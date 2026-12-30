/* reorder.c: which events Windows gives when windows are put into another order (N-927q). nisse's own probe; SPDX-License-Identifier: LGPL-2.1-or-later
 * x86_64-w64-mingw32-gcc reorder.c -o reorder.exe */
#define _WIN32_WINNT 0x0a00
#include <windows.h>
#include <stdio.h>
static HWND top, a, b, c, other;
static const char *name(HWND h) { return h == top ? "top" : h == a ? "a" : h == b ? "b" : h == c ? "c" : h == other ? "other" : h == GetDesktopWindow() ? "desktop" : "?"; }
static void CALLBACK event(HWINEVENTHOOK k, DWORD e, HWND h, LONG object, LONG child, DWORD thread, DWORD time)
{
    if (!strcmp(name(h), "?") || (object != OBJID_WINDOW && object != OBJID_CLIENT)) return;
    if (h == GetDesktopWindow() && thread != GetCurrentThreadId()) return;
    printf("    %s of %s, object %ld child %ld\n", e == EVENT_OBJECT_REORDER ? "reorder" : e == EVENT_OBJECT_SHOW ? "show" : e == EVENT_OBJECT_HIDE ? "hide" : e == EVENT_OBJECT_LOCATIONCHANGE ? "location" : "?", name(h), object, child);
}
static void move(const char *what, HWND h, HWND after, UINT flags) { printf("%s\n", what); SetWindowPos(h, after, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE | flags); }
int main(void)
{
    WNDCLASSA wc = {0}; setvbuf(stdout, NULL, _IONBF, 0);
    wc.lpfnWndProc = DefWindowProcA; wc.lpszClassName = "nisse reorder"; RegisterClassA(&wc);
#define NEW(p, s, x) CreateWindowExA(WS_EX_NOACTIVATE | WS_EX_TOOLWINDOW, "nisse reorder", "", s | WS_VISIBLE, x, 10, 50, 50, p, NULL, NULL, NULL)
    top = NEW(NULL, WS_POPUP, 10); other = NEW(NULL, WS_POPUP, 80); a = NEW(top, WS_CHILD, 0); b = NEW(top, WS_CHILD, 0); c = NEW(b, WS_CHILD, 0);
    SetWinEventHook(EVENT_OBJECT_SHOW, EVENT_OBJECT_REORDER, GetModuleHandleA(NULL), event, GetCurrentProcessId(), GetCurrentThreadId(), WINEVENT_INCONTEXT);
    SetWinEventHook(EVENT_OBJECT_LOCATIONCHANGE, EVENT_OBJECT_LOCATIONCHANGE, GetModuleHandleA(NULL), event, GetCurrentProcessId(), GetCurrentThreadId(), WINEVENT_INCONTEXT);
    move("b to the top", b, HWND_TOP, 0); move("b to the top, where it is", b, HWND_TOP, 0); move("b to the bottom", b, HWND_BOTTOM, 0); move("a behind b", a, b, 0); move("nothing asked", a, HWND_TOP, SWP_NOZORDER);
    move("b, without redraw", b, HWND_BOTTOM, SWP_NOREDRAW); move("b hidden", b, 0, SWP_NOZORDER | SWP_HIDEWINDOW); move("b to the top, hidden", b, HWND_TOP, 0); move("b shown", b, 0, SWP_NOZORDER | SWP_SHOWWINDOW); move("c alone", c, HWND_TOP, 0);
    printf("b to the bottom and moved\n"); SetWindowPos(b, HWND_BOTTOM, 5, 5, 60, 60, SWP_NOACTIVATE); printf("b with BringWindowToTop\n"); BringWindowToTop(b);
    return 0;
}
