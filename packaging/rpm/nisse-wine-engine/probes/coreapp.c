/* SPDX-License-Identifier: LGPL-2.1-or-later */
/* Windows.ApplicationModel.Core.CoreApplication in a program without a package: its id, its property set, and the
 * events nobody has asked for. */
#include <stdio.h>
#include <windows.h>
#include <roapi.h>
#include <winstring.h>
#include <inspectable.h>

typedef struct core core;
typedef struct
{
    HRESULT (WINAPI *QueryInterface)( core *, REFIID, void ** );
    ULONG (WINAPI *AddRef)( core * );
    ULONG (WINAPI *Release)( core * );
    void *inspectable[3];
    HRESULT (WINAPI *get_Id)( core *, HSTRING * );
    HRESULT (WINAPI *add_Suspending)( core *, void *, INT64 * );
    HRESULT (WINAPI *remove_Suspending)( core *, INT64 );
    HRESULT (WINAPI *add_Resuming)( core *, void *, INT64 * );
    HRESULT (WINAPI *remove_Resuming)( core *, INT64 );
    HRESULT (WINAPI *get_Properties)( core *, IInspectable ** );
    HRESULT (WINAPI *GetCurrentView)( core *, void ** );
} core_vtbl;
struct core { const core_vtbl *v; };

static const GUID IID_core = {0x0aacf7a4,0x5e1d,0x49df,{0x80,0x34,0xfb,0x6a,0x68,0xbc,0x5e,0xd1}};

int main(void)
{
    static const WCHAR class_name[] = L"Windows.ApplicationModel.Core.CoreApplication";
    IInspectable *first = NULL, *second = NULL;
    HSTRING name, text = NULL;
    void *view = NULL;
    HRESULT hr;
    core *app;

    RoInitialize( RO_INIT_MULTITHREADED );
    WindowsCreateString( class_name, lstrlenW( class_name ), &name );
    printf( "factory %08lx\n", hr = RoGetActivationFactory( name, &IID_core, (void **)&app ) );
    if (hr) return 1;
    hr = app->v->get_Id( app, &text ); printf( "id %08lx '%ls'\n", hr, hr ? L"" : WindowsGetStringRawBuffer( text, NULL ) );
    hr = app->v->get_Properties( app, &first ); printf( "properties %08lx %d\n", hr, !!first );
    hr = app->v->get_Properties( app, &second ); printf( "again %08lx the same %d\n", hr, first == second );
    printf( "remove what was not added %08lx %08lx\n", app->v->remove_Suspending( app, 5 ), app->v->remove_Resuming( app, 5 ) );
    hr = app->v->GetCurrentView( app, &view ); printf( "view %08lx %d\n", hr, !!view );
    return 0;
}
