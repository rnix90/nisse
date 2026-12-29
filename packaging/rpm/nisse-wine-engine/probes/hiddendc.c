/* SPDX-License-Identifier: LGPL-2.1-or-later */
/* A window whose parent is hidden paints nothing, whether it got its device context before or after. */
#include <stdio.h>
#include <windows.h>

/* without WS_CLIPCHILDREN, so that a pixel of a child can be read */
static COLORREF seen( HWND top ) { HDC dc = GetDCEx( top, 0, DCX_CACHE ); COLORREF c; GdiFlush(); c = GetPixel( dc, 20, 20 ); ReleaseDC( top, dc ); return c; }
static const char *box_of( HDC dc ) { static char text[64]; RECT r = {1, 2, 3, 4}; int kind = GetClipBox( dc, &r ); sprintf( text, "%d %ldx%ld", kind, r.right - r.left, r.bottom - r.top ); return text; }

static void fill( HDC dc, COLORREF color )
{
    RECT rect = {0, 0, 100, 100};
    HBRUSH brush = CreateSolidBrush( color );
    FillRect( dc, &rect, brush );
    DeleteObject( brush );
    GdiFlush();
}

static void pump( void ) { MSG msg; DWORD end = GetTickCount() + 300; while (GetTickCount() < end) { while (PeekMessageW( &msg, NULL, 0, 0, PM_REMOVE )) DispatchMessageW( &msg ); Sleep( 10 ); } }

static void test( const char *name, UINT style, BOOL sibling )
{
    WCHAR class_name[32];
    WNDCLASSW wc = {0};
    HWND top, middle, child, other = 0;
    HDC before, after;

    wsprintfW( class_name, L"hiddendc%d%d", style, sibling );
    wc.lpfnWndProc = DefWindowProcW; wc.style = style; wc.lpszClassName = class_name; wc.hbrBackground = GetStockObject( WHITE_BRUSH );
    RegisterClassW( &wc );
    top = CreateWindowExW( WS_EX_TOPMOST, class_name, L"hiddendc", WS_POPUP | WS_VISIBLE | WS_CLIPCHILDREN, 50, 50, 200, 200, 0, 0, 0, 0 );
    if (sibling) other = CreateWindowExW( 0, class_name, NULL, WS_CHILD | WS_VISIBLE | WS_CLIPSIBLINGS, 0, 0, 200, 200, top, 0, 0, 0 );
    middle = CreateWindowExW( 0, class_name, NULL, WS_CHILD | WS_VISIBLE, 0, 0, 200, 200, top, 0, 0, 0 );
    child = CreateWindowExW( 0, class_name, NULL, WS_CHILD | WS_VISIBLE | WS_CLIPSIBLINGS | WS_CLIPCHILDREN, 0, 0, 200, 200, middle, 0, 0, 0 );
    BringWindowToTop( middle );
    pump();
    before = GetDC( child );
    fill( before, RGB(255, 0, 0) );
    printf( "%s: shown %06lx\n", name, seen( top ) );
    ShowWindow( middle, SW_HIDE );
    pump();
    fill( before, RGB(0, 255, 0) );
    printf( "%s: hidden, the context of before %s, box %s\n", name, seen( top ) == RGB(0, 255, 0) ? "paints" : "does not paint", box_of( before ) );
    after = GetDC( child );
    fill( after, RGB(0, 0, 255) );
    printf( "%s: hidden, a new context %s, box %s\n", name, seen( top ) == RGB(0, 0, 255) ? "paints" : "does not paint", box_of( after ) );
    ReleaseDC( child, after );
    after = GetDCEx( child, 0, DCX_CACHE | DCX_CLIPSIBLINGS | DCX_CLIPCHILDREN );
    fill( after, RGB(0, 0, 255) );
    printf( "%s: hidden, one from the cache %s, box %s\n", name, seen( top ) == RGB(0, 0, 255) ? "paints" : "does not paint", box_of( after ) );
    ReleaseDC( child, after );
    printf( "%s: the child is visible %d\n", name, IsWindowVisible( child ) );
    ReleaseDC( child, before );
    DestroyWindow( top );
    (void)other;
}

int main(void)
{
    test( "plain", 0, FALSE );
    test( "own", CS_OWNDC, FALSE );
    test( "plain beside another", 0, TRUE );
    test( "own beside another", CS_OWNDC, TRUE );
    return 0;
}
