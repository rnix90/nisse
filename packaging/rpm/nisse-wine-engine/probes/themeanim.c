/* SPDX-License-Identifier: LGPL-2.1-or-later */
/* A theme's animations: the three functions are there, and without a theme, or for what a theme does not know, they say so. Toolkits ask for them whenever something
 * appears or moves; without the functions such a program ends. */
#include <stdio.h>
#include <windows.h>
#include <uxtheme.h>

typedef HRESULT (WINAPI *property)( HTHEME, int, int, int, void *, DWORD, DWORD * );
typedef HRESULT (WINAPI *transform)( HTHEME, int, int, DWORD, void *, DWORD, DWORD * );
typedef HRESULT (WINAPI *timing)( HTHEME, int, void *, DWORD, DWORD * );

int main( void )
{
    HMODULE dll = LoadLibraryA( "uxtheme.dll" );
    property p = (property)GetProcAddress( dll, "GetThemeAnimationProperty" );
    transform t = (transform)GetProcAddress( dll, "GetThemeAnimationTransform" );
    timing f = (timing)GetProcAddress( dll, "GetThemeTimingFunction" );
    BYTE room[64]; DWORD size = 0; HWND window; HTHEME button;

    printf( "there: %d %d %d\n", p != NULL, t != NULL, f != NULL ); fflush( stdout );
    if (!p || !t || !f) return 1;
    printf( "no theme: %08lx", p( NULL, 1, 1, 0, room, 4, &size ) );
    printf( " %08lx", t( NULL, 1, 1, 0, room, sizeof(room), &size ) );
    printf( " %08lx\n", f( NULL, 1, room, sizeof(room), &size ) );
    window = CreateWindowA( "STATIC", "", WS_POPUP, 0, 0, 9, 9, NULL, NULL, NULL, NULL );
    button = OpenThemeData( window, L"Button" );
    if (!button) { printf( "buttons have no theme\n" ); return 0; }
    printf( "a button's theme: %08lx", p( button, 999, 1, 0, room, 4, &size ) );
    printf( " %08lx", t( button, 999, 1, 0, room, sizeof(room), &size ) );
    printf( " %08lx\n", f( button, 999, room, sizeof(room), &size ) );
    return 0;
}
