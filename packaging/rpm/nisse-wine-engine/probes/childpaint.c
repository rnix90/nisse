/* SPDX-License-Identifier: LGPL-2.1-or-later */
/* childpaint.c: a child window that hands WM_PAINT to DefWindowProc for its parent, and so never paints itself (N-927t).
 * How often is it asked, and does a timer still come?
 * x86_64-w64-mingw32-gcc -O2 -o childpaint.exe childpaint.c -lgdi32 -luser32
 */
#define _WIN32_WINNT 0x0a00
#include <windows.h>
#include <stdio.h>

static int paints, parent_paints, timers, mode;
enum { TO_PARENT, NOTHING, BEGIN_PARENT, VALIDATE_PARENT, REDRAW_PARENT };

static LRESULT CALLBACK child_proc( HWND w, UINT m, WPARAM wp, LPARAM lp )
{
    PAINTSTRUCT ps; HWND p = GetParent( w );
    if (m == WM_PAINT)
    {
        paints++;
        switch (mode)
        {
        case TO_PARENT: return DefWindowProcW( p, m, wp, lp );
        case NOTHING: return 0;
        case BEGIN_PARENT: BeginPaint( p, &ps ); EndPaint( p, &ps ); return 0;
        case VALIDATE_PARENT: ValidateRect( p, NULL ); return 0;
        case REDRAW_PARENT: RedrawWindow( p, NULL, 0, RDW_VALIDATE ); return 0;
        }
    }
    return DefWindowProcW( w, m, wp, lp );
}
static LRESULT CALLBACK parent_proc( HWND w, UINT m, WPARAM wp, LPARAM lp )
{
    if (m == WM_PAINT) parent_paints++;
    if (m == WM_TIMER) timers++;
    return DefWindowProcW( w, m, wp, lp );
}
static const char *many( int n ) { static char b[4][16]; static int i; if (n > 5) return "without end"; i = (i + 1) & 3; sprintf( b[i], "%d", n ); return b[i]; }

static void test( const char *name, DWORD parent_style, DWORD parent_ex, DWORD child_ex, int alpha, int what )
{
    HWND p, c; MSG msg; DWORD end; BOOL left;
    mode = what; paints = parent_paints = timers = 0;
    p = CreateWindowExW( WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE | parent_ex, L"paint parent", L"", WS_POPUP | parent_style, 60, 60, 200, 120, NULL, NULL, NULL, NULL );
    c = CreateWindowExW( child_ex, L"paint child", L"", WS_CHILD | WS_VISIBLE, 0, 0, 200, 40, p, NULL, NULL, NULL );
    if (alpha) SetLayeredWindowAttributes( c, 0, 255, LWA_ALPHA );
    ShowWindow( p, SW_SHOWNOACTIVATE ); SetTimer( p, 1, 50, NULL );
    for (end = GetTickCount() + 200; (int)(end - GetTickCount()) > 0;) { if (PeekMessageW( &msg, NULL, 0, 0, PM_REMOVE )) DispatchMessageW( &msg ); else Sleep( 1 ); }
    left = GetUpdateRect( c, NULL, FALSE );
    printf( "%s: layered %d, child asked %s, still to paint %d, timer %s\n", name, !!(GetWindowLongW( c, GWL_EXSTYLE ) & WS_EX_LAYERED), many( paints ), left, timers ? "comes" : "never comes" );
    DestroyWindow( p );
}

/* a child that is prepared before its parent is shown, as a title bar over an island is; all it is sent goes to DefWindowProc, for it or its parent */
static BOOL for_parent;
static LRESULT CALLBACK bar_proc( HWND w, UINT m, WPARAM wp, LPARAM lp )
{
    if (m == WM_PAINT) paints++;
    return DefWindowProcW( for_parent ? GetParent( w ) : w, m, wp, lp );
}
static void bar( const char *name, DWORD ex, BOOL framed, BOOL to_parent, int alpha, BOOL sized, BOOL early )
{
    HWND p, c; MSG msg; DWORD end; BOOL left; RECT r;
    for_parent = FALSE; paints = timers = 0;
    p = CreateWindowExW( WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE, L"paint parent", L"", framed ? WS_POPUP | WS_CAPTION | WS_THICKFRAME : WS_POPUP, 60, 60, 300, 160, NULL, NULL, NULL, NULL );
    if (!early) ShowWindow( p, SW_SHOWNOACTIVATE );
    c = CreateWindowExW( ex, L"paint bar", L"", WS_CHILD, 0, 0, sized ? 200 : 0, sized ? 40 : 0, p, NULL, NULL, NULL );
    for_parent = to_parent;
    if (alpha) SetLayeredWindowAttributes( c, 0, alpha, LWA_ALPHA );
    SetWindowPos( c, NULL, 0, 0, 200, 40, SWP_NOACTIVATE | SWP_SHOWWINDOW );
    if (early) ShowWindow( p, SW_SHOWNOACTIVATE );
    SetTimer( p, 1, 20, NULL );
    for (end = GetTickCount() + 120; (int)(end - GetTickCount()) > 0;) { if (PeekMessageW( &msg, NULL, 0, 0, PM_REMOVE )) DispatchMessageW( &msg ); else Sleep( 1 ); }
    left = GetUpdateRect( c, &r, FALSE ); printf( "%s: asked %s, still to paint %d, timer %s", name, many( paints ), left, timers ? "comes" : "never comes" );
    GetClientRect( c, &r ); printf( ", client %ldx%ld\n", r.right, r.bottom ); DestroyWindow( p );
}
static void bars(void)
{
    int i; char name[200];
    for (i = 0; i < 64; i++)
    {
        DWORD ex = (i & 1) ? WS_EX_LAYERED | WS_EX_NOREDIRECTIONBITMAP : (i & 2) ? WS_EX_LAYERED : 0;
        if ((i & 1) && (i & 2)) continue;
        sprintf( name, "bar, %s, %s frame, %s, %s, %s", (i & 1) ? "layered without a bitmap" : ex ? "layered" : "plain", (i & 4) ? "a" : "no", (i & 8) ? "answers for its parent" : "answers for itself", (i & 16) ? "sized first" : "no size first", (i & 32) ? "parent shown after" : "parent shown before" );
        bar( name, ex, !!(i & 4), !!(i & 8), ex ? 1 : 0, !!(i & 16), !!(i & 32) );
    }
}

/* the life of a layered window: who is asked to paint, and when */
static int asked; static BOOL answer;
static LRESULT CALLBACK life_proc( HWND w, UINT m, WPARAM wp, LPARAM lp )
{
    if (m == WM_PAINT) { asked++; if (answer) { PAINTSTRUCT ps; BeginPaint( w, &ps ); printf( " [%ld,%ld %ldx%ld]", ps.rcPaint.left, ps.rcPaint.top, ps.rcPaint.right, ps.rcPaint.bottom ); EndPaint( w, &ps ); return 0; } }
    if (m == WM_ERASEBKGND) { printf( " erase" ); return 1; }
    if (m == WM_NCPAINT) printf( " frame" );
    return DefWindowProcW( w, m, wp, lp );
}
static void step( const char *what, HWND w )
{
    MSG msg; RECT r; BOOL left = GetUpdateRect( w, &r, FALSE ); DWORD end = GetTickCount() + 30; int i = 0;
    printf( "  %s: to paint %d,", what, left ); asked = 0;
    while ((int)(end - GetTickCount()) > 0) { if (i < 50 && PeekMessageW( &msg, NULL, 0, 0, PM_REMOVE )) { DispatchMessageW( &msg ); i++; } else Sleep( 1 ); }
    printf( " asked %d\n", asked );
}
static void life( BOOL child )
{
    HWND p = NULL, w; HDC dc, screen; HBITMAP bmp; SIZE size = { 100, 60 }; POINT zero = { 0, 0 }; BLENDFUNCTION blend = { AC_SRC_OVER, 0, 255, 0 }; RECT r; BOOL ret;
    printf( "a layered %s\n", child ? "child" : "window of its own" ); answer = TRUE;
    if (child) { p = CreateWindowExW( WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE, L"paint parent", L"", WS_POPUP, 60, 60, 200, 120, NULL, NULL, NULL, NULL ); ShowWindow( p, SW_SHOWNOACTIVATE ); }
    w = CreateWindowExW( WS_EX_LAYERED | (child ? 0 : WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE), L"paint life", L"", child ? WS_CHILD : WS_POPUP, 10, 10, 100, 60, p, NULL, NULL, NULL );
    ShowWindow( w, SW_SHOWNOACTIVATE ); step( "shown", w );
    InvalidateRect( w, NULL, TRUE ); step( "invalidated", w );
    ret = UpdateWindow( w ); printf( "  UpdateWindow %d", ret ); step( "", w );
    ret = RedrawWindow( w, NULL, 0, RDW_INVALIDATE | RDW_ERASE | RDW_FRAME | RDW_UPDATENOW ); printf( "  RedrawWindow %d", ret ); step( "", w );
    ret = RedrawWindow( w, NULL, 0, RDW_INTERNALPAINT ); printf( "  RedrawWindow internal %d", ret ); step( "", w );
    SetWindowPos( w, NULL, 0, 0, 120, 70, SWP_NOMOVE | SWP_NOZORDER | SWP_NOACTIVATE ); step( "larger", w );
    ret = SetLayeredWindowAttributes( w, 0, 255, LWA_ALPHA ); printf( "  attributes %d", ret ); step( "", w );
    InvalidateRect( w, NULL, TRUE ); step( "invalidated", w );
    SetWindowLongW( w, GWL_EXSTYLE, GetWindowLongW( w, GWL_EXSTYLE ) & ~WS_EX_LAYERED ); step( "no longer layered", w );
    InvalidateRect( w, NULL, TRUE ); step( "invalidated", w );
    SetWindowLongW( w, GWL_EXSTYLE, GetWindowLongW( w, GWL_EXSTYLE ) | WS_EX_LAYERED ); step( "layered again", w );
    InvalidateRect( w, NULL, TRUE ); step( "invalidated", w );
    screen = GetDC( NULL ); dc = CreateCompatibleDC( screen ); bmp = CreateCompatibleBitmap( screen, 100, 60 ); SelectObject( dc, bmp );
    ret = UpdateLayeredWindow( w, screen, NULL, &size, dc, &zero, 0, &blend, ULW_ALPHA ); printf( "  UpdateLayeredWindow %d", ret ); step( "", w );
    InvalidateRect( w, NULL, TRUE ); step( "invalidated", w );
    DestroyWindow( w );
    w = CreateWindowExW( child ? 0 : WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE, L"paint life", L"", child ? WS_CHILD : WS_POPUP, 10, 10, 100, 60, p, NULL, NULL, NULL );
    ShowWindow( w, SW_SHOWNOACTIVATE ); printf( "  plain, painting left" );
    SetWindowLongW( w, GWL_EXSTYLE, GetWindowLongW( w, GWL_EXSTYLE ) | WS_EX_LAYERED ); step( ", then layered", w );
    if (child) { InvalidateRect( p, NULL, TRUE ); step( "its parent invalidated", w ); }
    else
    {
        HWND c = CreateWindowExW( 0, L"paint life", L"", WS_CHILD | WS_VISIBLE, 0, 0, 40, 40, w, NULL, NULL, NULL ); step( "a child in it", c );
        InvalidateRect( c, NULL, TRUE ); step( "the child invalidated", c );
    }
    DestroyWindow( w );
    w = CreateWindowExW( child ? 0 : WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE, L"paint life", L"", child ? WS_CHILD : WS_POPUP, 10, 10, 100, 60, p, NULL, NULL, NULL );
    SetWindowLongW( w, GWL_EXSTYLE, GetWindowLongW( w, GWL_EXSTYLE ) | WS_EX_LAYERED ); step( "made layered before it is shown", w );
    ShowWindow( w, SW_SHOWNOACTIVATE ); step( "shown", w ); InvalidateRect( w, NULL, TRUE ); step( "invalidated", w );
    SetLayeredWindowAttributes( w, 0, 255, LWA_ALPHA ); step( "attributes", w );
    ShowWindow( w, SW_HIDE ); step( "hidden", w ); ShowWindow( w, SW_SHOWNOACTIVATE ); step( "shown again", w );
    if (child)
    {
        HWND s;
        InvalidateRect( p, NULL, TRUE ); step( "its parent invalidated", w );
        RedrawWindow( p, NULL, 0, RDW_INVALIDATE | RDW_ERASE | RDW_ALLCHILDREN ); step( "its parent and all children", w );
        s = CreateWindowExW( 0, L"paint parent", L"", WS_CHILD | WS_VISIBLE, 0, 0, 60, 60, p, NULL, NULL, NULL ); BringWindowToTop( s ); step( "a neighbor over it", w );
        DestroyWindow( s ); step( "the neighbor gone", w );
        SetWindowPos( w, NULL, 20, 20, 0, 0, SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE ); step( "moved", w );
    }
    DestroyWindow( w ); DeleteDC( dc ); DeleteObject( bmp ); ReleaseDC( NULL, screen ); if (p) DestroyWindow( p ); (void)r;
}

int main(void)
{
    static const char *modes[] = { "default for the parent", "nothing", "begins on the parent", "validates the parent", "redraws the parent as valid" };
    WNDCLASSW c = { 0 }; char name[200]; int m, s;
    c.hbrBackground = (HBRUSH)(COLOR_WINDOW + 1); c.lpfnWndProc = parent_proc; c.lpszClassName = L"paint parent"; RegisterClassW( &c );
    c.lpfnWndProc = child_proc; c.lpszClassName = L"paint child"; c.hbrBackground = NULL; RegisterClassW( &c );
    setvbuf( stdout, NULL, _IONBF, 0 );
    for (m = 0; m < 5; m++) for (s = 0; s < 9; s++)
    {
        static const struct { const char *n; DWORD ps, pe, ce; int a; } k[] = { { "plain", 0, 0, 0 }, { "parent clips children", WS_CLIPCHILDREN, 0, 0 }, { "layered child", 0, 0, WS_EX_LAYERED, 1 }, { "layered child without attributes", 0, 0, WS_EX_LAYERED, 0 },
            { "child without a bitmap", 0, 0, WS_EX_NOREDIRECTIONBITMAP }, { "both without a bitmap", 0, WS_EX_NOREDIRECTIONBITMAP, WS_EX_NOREDIRECTIONBITMAP }, { "layered, both without, clips", WS_CLIPCHILDREN, WS_EX_NOREDIRECTIONBITMAP, WS_EX_LAYERED | WS_EX_NOREDIRECTIONBITMAP, 1 },
            { "layered and without a bitmap", 0, 0, WS_EX_LAYERED | WS_EX_NOREDIRECTIONBITMAP, 1 }, { "the same without attributes", 0, 0, WS_EX_LAYERED | WS_EX_NOREDIRECTIONBITMAP, 0 } };
        sprintf( name, "%s, %s", modes[m], k[s].n ); test( name, k[s].ps, k[s].pe, k[s].ce, k[s].a, m );
    }
    c.lpfnWndProc = bar_proc; c.lpszClassName = L"paint bar"; RegisterClassW( &c ); bars();
    c.lpfnWndProc = life_proc; c.lpszClassName = L"paint life"; RegisterClassW( &c );
    life( TRUE ); life( FALSE );
    return 0;
}
