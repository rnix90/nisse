/* SPDX-License-Identifier: LGPL-2.1-or-later */
/* Windows.UI.Composition without a window: what may be put into what, a mask brush, and which expressions are taken.
 * A visual put into itself, or into what it holds, is not asked for: Windows takes it, nisse refuses it on purpose.
 * Built with the headers Wine makes (windows.ui.composition.h and what it includes). */
#define COBJMACROS
#define WIDL_using_Windows_UI_Composition
#define WIDL_using_Windows_UI
#define WIDL_using_Windows_System
#include <stdio.h>
#include <initguid.h>
#include <windows.h>
#include <roapi.h>
#include <winstring.h>
#include "windows.ui.composition.h"
#include "windows.system.h"
/* from Microsoft's dispatcherqueue.h; Fedora's copy of that header is for C++ only */
typedef enum { DQTAT_COM_NONE, DQTAT_COM_ASTA, DQTAT_COM_STA } DISPATCHERQUEUE_THREAD_APARTMENTTYPE;
typedef enum { DQTYPE_THREAD_DEDICATED = 1, DQTYPE_THREAD_CURRENT } DISPATCHERQUEUE_THREAD_TYPE;
typedef struct { DWORD dwSize; DISPATCHERQUEUE_THREAD_TYPE threadType; DISPATCHERQUEUE_THREAD_APARTMENTTYPE apartmentType; } DispatcherQueueOptions;

static HSTRING str( const WCHAR *s )
{
    HSTRING h = NULL;
    WindowsCreateString( s, lstrlenW( s ), &h );
    return h;
}

static const char *name_of( void *object )
{
    static char text[128];
    HSTRING name = NULL;

    if (!object) return "(none)";
    if (FAILED(IInspectable_GetRuntimeClassName( (IInspectable *)object, &name ))) return "?";
    snprintf( text, sizeof(text), "%ls", WindowsGetStringRawBuffer( name, NULL ) );
    return text;
}

static IVisualCollection *children_of( IContainerVisual *visual )
{
    IVisualCollection *children = NULL;
    IContainerVisual_get_Children( visual, &children );
    return children;
}

static HRESULT insert( IContainerVisual *parent, IContainerVisual *child )
{
    IVisual *visual;
    IContainerVisual_QueryInterface( child, &IID_IVisual, (void **)&visual );
    return IVisualCollection_InsertAtTop( children_of( parent ), visual );
}

static ICompositor *compositor;

static HRESULT start( const WCHAR *text )
{
    IExpressionAnimation *expression;
    ICompositionAnimation *animation;
    ICompositionObject *object;
    IContainerVisual *visual;
    HRESULT hr;

    ICompositor_CreateContainerVisual( compositor, &visual );
    IContainerVisual_QueryInterface( visual, &IID_ICompositionObject, (void **)&object );
    if (FAILED(hr = ICompositor_CreateExpressionAnimationWithExpression( compositor, str( text ), &expression ))) return hr;
    IExpressionAnimation_QueryInterface( expression, &IID_ICompositionAnimation, (void **)&animation );
    ICompositionAnimation_SetReferenceParameter( animation, str( L"v" ), object );
    ICompositionAnimation_SetReferenceParameter( animation, str( L"w" ), object );
    return ICompositionObject_StartAnimation( object, str( L"Opacity" ), animation );
}

static void nested( const WCHAR *open, const WCHAR *middle, const WCHAR *close, unsigned int count )
{
    WCHAR *text = calloc( count * (lstrlenW( open ) + lstrlenW( close )) + lstrlenW( middle ) + 1, sizeof(WCHAR) );
    unsigned int i;

    for (i = 0; i < count; i++) lstrcatW( text, open );
    lstrcatW( text, middle );
    for (i = 0; i < count; i++) lstrcatW( text, close );
    printf( "%ls%ls%ls times %u: %08lx\n", open, middle, close, count, start( text ) );
    free( text );
}

int main(void)
{
    static const WCHAR *expressions[] = { L"0.5", L"v.Opacity * 0.5", L"v.Size.x", L"v == w", L"v.Size.", L"v == w ? 0.5 : 1", L"(0.5", L"" };
    HRESULT (WINAPI *create)( DispatcherQueueOptions, IDispatcherQueueController ** );
    DispatcherQueueOptions options = {sizeof(options), DQTYPE_THREAD_CURRENT, DQTAT_COM_STA};
    ICompositionMaskBrush *mask, *mask2;
    ICompositionBrush *brush, *back;
    IDispatcherQueueController *queue;
    ICompositionColorBrush *color;
    IContainerVisual *a, *b, *c;
    ICompositor2 *compositor2;
    IInspectable *object;
    ICompositionSurfaceBrush *surface;
    ICompositionNineGridBrush *grid;
    unsigned int i;
    HRESULT hr;

    RoInitialize( RO_INIT_SINGLETHREADED );
    create = (void *)GetProcAddress( LoadLibraryW( L"coremessaging.dll" ), "CreateDispatcherQueueController" );
    if (!create || (hr = create( options, &queue ))) { printf( "no queue\n" ); return 1; }
    if ((hr = RoActivateInstance( str( L"Windows.UI.Composition.Compositor" ), &object ))) { printf( "compositor %08lx\n", hr ); return 1; }
    IInspectable_QueryInterface( object, &IID_ICompositor, (void **)&compositor );
    IInspectable_QueryInterface( object, &IID_ICompositor2, (void **)&compositor2 );

    ICompositor_CreateContainerVisual( compositor, &a );
    ICompositor_CreateContainerVisual( compositor, &b );
    ICompositor_CreateContainerVisual( compositor, &c );
    printf( "b into a: %08lx\n", insert( a, b ) );
    printf( "c into b: %08lx\n", insert( b, c ) );
    printf( "b, which has a parent, into c: %08lx\n", insert( c, b ) );
    printf( "mask brush: %08lx\n", ICompositor2_CreateMaskBrush( compositor2, &mask ) );
    printf( "class %s\n", name_of( mask ) );
    back = (void *)1; hr = ICompositionMaskBrush_get_Mask( mask, &back ); printf( "mask at first: %08lx %s\n", hr, name_of( back ) );
    back = (void *)1; hr = ICompositionMaskBrush_get_Source( mask, &back ); printf( "source at first: %08lx %s\n", hr, name_of( back ) );
    ICompositor_CreateColorBrush( compositor, &color );
    ICompositionColorBrush_QueryInterface( color, &IID_ICompositionBrush, (void **)&brush );
    printf( "a color as mask: %08lx\n", ICompositionMaskBrush_put_Mask( mask, brush ) );
    hr = ICompositionMaskBrush_get_Mask( mask, &back ); printf( "mask: %08lx %s\n", hr, name_of( back ) );
    printf( "a color as source: %08lx\n", ICompositionMaskBrush_put_Source( mask, brush ) );
    printf( "no source: %08lx\n", ICompositionMaskBrush_put_Source( mask, NULL ) );
    ICompositor_CreateSurfaceBrush( compositor, &surface );
    ICompositionSurfaceBrush_QueryInterface( surface, &IID_ICompositionBrush, (void **)&brush );
    printf( "a surface as mask: %08lx\n", ICompositionMaskBrush_put_Mask( mask, brush ) );
    hr = ICompositionMaskBrush_get_Mask( mask, &back ); printf( "mask: %08lx %s\n", hr, name_of( back ) );
    printf( "a surface as source: %08lx\n", ICompositionMaskBrush_put_Source( mask, brush ) );
    ICompositor2_CreateNineGridBrush( compositor2, &grid );
    ICompositionNineGridBrush_QueryInterface( grid, &IID_ICompositionBrush, (void **)&brush );
    printf( "a nine-grid as mask: %08lx\n", ICompositionMaskBrush_put_Mask( mask, brush ) );
    printf( "a nine-grid as source: %08lx\n", ICompositionMaskBrush_put_Source( mask, brush ) );
    printf( "no mask: %08lx\n", ICompositionMaskBrush_put_Mask( mask, NULL ) );
    ICompositionMaskBrush_QueryInterface( mask, &IID_ICompositionBrush, (void **)&brush );
    printf( "a mask brush in a nine-grid: %08lx\n", ICompositionNineGridBrush_put_Source( grid, brush ) );
    ICompositor2_CreateMaskBrush( compositor2, &mask2 );
    ICompositionMaskBrush_QueryInterface( mask, &IID_ICompositionBrush, (void **)&brush );
    printf( "a mask brush as source of another: %08lx\n", ICompositionMaskBrush_put_Source( mask2, brush ) );
    printf( "a mask brush as mask of itself: %08lx\n", ICompositionMaskBrush_put_Mask( mask, brush ) );

    for (i = 0; i < ARRAYSIZE(expressions); i++) printf( "'%ls': %08lx\n", expressions[i], start( expressions[i] ) );
    nested( L"(", L"0.5", L")", 30 );
    nested( L"(", L"0.5", L")", 5000 );
    nested( L"-", L"0.5", L"", 20001 );
    nested( L"0.1+", L"0.1", L"", 60 );
    nested( L"", L"v.Opacity", L".x", 60 );
    fflush( stdout );
    ExitProcess( 0 );
}
