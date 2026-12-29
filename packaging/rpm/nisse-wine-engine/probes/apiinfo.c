/* SPDX-License-Identifier: LGPL-2.1-or-later */
/* What Windows.Foundation.Metadata.ApiInformation says about a property: one that is there, one that is
 * not, a class nobody has, other spelling, and names left out. */
#include <stdio.h>
#include <windows.h>
#include <roapi.h>
#include <winstring.h>
#include <inspectable.h>

typedef struct info info;
typedef HRESULT (WINAPI *two)( info *, HSTRING, HSTRING, BOOLEAN * );
typedef struct
{
    HRESULT (WINAPI *QueryInterface)( info *, REFIID, void ** );
    ULONG (WINAPI *AddRef)( info * );
    ULONG (WINAPI *Release)( info * );
    void *inspectable[3];
    HRESULT (WINAPI *IsTypePresent)( info *, HSTRING, BOOLEAN * );
    two IsMethodPresent;
    HRESULT (WINAPI *IsMethodPresentWithArity)( info *, HSTRING, HSTRING, UINT32, BOOLEAN * );
    two IsEventPresent, IsPropertyPresent, IsReadOnlyPropertyPresent, IsWriteablePropertyPresent;
} info_vtbl;
struct info { const info_vtbl *v; };

static const GUID IID_info = {0x997439fe,0xf681,0x4a11,{0xb4,0x16,0xc1,0x3a,0x47,0xe8,0xba,0x36}};

static HSTRING str( const WCHAR *s )
{
    HSTRING h = NULL;
    if (s) WindowsCreateString( s, lstrlenW( s ), &h );
    return h;
}

static void ask( info *i, const WCHAR *type, const WCHAR *name )
{
    BOOLEAN value = 7;
    HRESULT hr = i->v->IsPropertyPresent( i, str( type ), str( name ), &value );
    printf( "%ls.%ls: %08lx %d\n", type ? type : L"(none)", name ? name : L"(none)", hr, value );
}

int main(void)
{
    static const WCHAR brush[] = L"Windows.UI.Composition.CompositionSurfaceBrush";
    info *i;
    HRESULT hr;

    RoInitialize( RO_INIT_MULTITHREADED );
    hr = RoGetActivationFactory( str( L"Windows.Foundation.Metadata.ApiInformation" ), &IID_info, (void **)&i );
    if (hr) { printf( "factory %08lx\n", hr ); return 1; }
    ask( i, brush, L"SnapToPixels" );
    ask( i, brush, L"Scale" );
    ask( i, brush, L"NoSuchThing" );
    ask( i, brush, L"snaptopixels" );
    ask( i, L"windows.ui.composition.compositionsurfacebrush", L"SnapToPixels" );
    ask( i, L"Windows.UI.Composition.NoSuchBrush", L"SnapToPixels" );
    ask( i, L"NoSuchThing", L"SnapToPixels" );
    ask( i, brush, NULL );
    ask( i, NULL, L"SnapToPixels" );
    return 0;
}
