/* SPDX-License-Identifier: LGPL-2.1-or-later */
/* A dispatcher queue on this thread: found again, a timer started and stopped from another thread, and what is left
 * of it when another thread drops the last reference. Built with the headers Wine makes. */
#define COBJMACROS
#define WIDL_using_Windows_System
#define WIDL_using_Windows_Foundation
#include <stdio.h>
#include <initguid.h>
#include <windows.h>
#include <roapi.h>
#include <winstring.h>
#include "windows.system.h"
/* from Microsoft's dispatcherqueue.h; Fedora's copy of that header is for C++ only */
typedef enum { DQTAT_COM_NONE, DQTAT_COM_ASTA, DQTAT_COM_STA } DISPATCHERQUEUE_THREAD_APARTMENTTYPE;
typedef enum { DQTYPE_THREAD_DEDICATED = 1, DQTYPE_THREAD_CURRENT } DISPATCHERQUEUE_THREAD_TYPE;
typedef struct { DWORD dwSize; DISPATCHERQUEUE_THREAD_TYPE threadType; DISPATCHERQUEUE_THREAD_APARTMENTTYPE apartmentType; } DispatcherQueueOptions;

static IDispatcherQueueTimer *timer;
static IDispatcherQueue *queue;
static LONG ticks;

typedef ITypedEventHandler_DispatcherQueueTimer_IInspectable Handler;
static HRESULT WINAPI QueryInterface( Handler *iface, REFIID iid, void **out )
{
    *out = NULL;
    if (!IsEqualGUID( iid, &IID_IUnknown ) && !IsEqualGUID( iid, &IID_IAgileObject ) &&
        !IsEqualGUID( iid, &IID_ITypedEventHandler_DispatcherQueueTimer_IInspectable )) return E_NOINTERFACE;
    *out = iface;
    return S_OK;
}
static ULONG WINAPI AddRef( Handler *iface ) { return 2; }
static ULONG WINAPI Release( Handler *iface ) { return 1; }
static HRESULT WINAPI Invoke( Handler *iface, IDispatcherQueueTimer *sender, IInspectable *args ) { InterlockedIncrement( &ticks ); return S_OK; }
static ITypedEventHandler_DispatcherQueueTimer_IInspectableVtbl vtbl = { QueryInterface, AddRef, Release, Invoke };
static Handler handler = { &vtbl };

static void pump( DWORD ms )
{
    DWORD end = GetTickCount() + ms;
    MSG msg;

    while ((int)(end - GetTickCount()) > 0)
    {
        MsgWaitForMultipleObjects( 0, NULL, FALSE, 10, QS_ALLINPUT );
        while (PeekMessageW( &msg, NULL, 0, 0, PM_REMOVE )) DispatchMessageW( &msg );
    }
}

static DWORD WINAPI start( void *arg ) { return IDispatcherQueueTimer_Start( timer ); }
static DWORD WINAPI stop( void *arg ) { return IDispatcherQueueTimer_Stop( timer ); }

static DWORD elsewhere( LPTHREAD_START_ROUTINE proc )
{
    HANDLE thread = CreateThread( NULL, 0, proc, NULL, 0, NULL );
    DWORD ret = 0;

    WaitForSingleObject( thread, 5000 );
    GetExitCodeThread( thread, &ret );
    return ret;
}

int main(void)
{
    HRESULT (WINAPI *create)( DispatcherQueueOptions, IDispatcherQueueController ** );
    DispatcherQueueOptions options = {sizeof(options), DQTYPE_THREAD_CURRENT, DQTAT_COM_STA};
    IDispatcherQueueController *controller, *second = NULL;
    IDispatcherQueueStatics *statics;
    IDispatcherQueue *found = NULL;
    EventRegistrationToken token;
    TimeSpan interval = {200000};
    boolean running;
    HSTRING name;
    HRESULT hr;
    LONG seen;

    RoInitialize( RO_INIT_SINGLETHREADED );
    create = (void *)GetProcAddress( LoadLibraryW( L"coremessaging.dll" ), "CreateDispatcherQueueController" );
    WindowsCreateString( L"Windows.System.DispatcherQueue", 30, &name );
    printf( "statics %08lx\n", RoGetActivationFactory( name, &IID_IDispatcherQueueStatics, (void **)&statics ) );
    hr = IDispatcherQueueStatics_GetForCurrentThread( statics, &found ); printf( "before: %08lx %d\n", hr, !!found );
    printf( "create %08lx\n", create( options, &controller ) );
    printf( "again %08lx\n", create( options, &second ) );
    IDispatcherQueueController_get_DispatcherQueue( controller, &queue );
    hr = IDispatcherQueueStatics_GetForCurrentThread( statics, &found ); printf( "now: %08lx the same %d\n", hr, found == queue );

    IDispatcherQueue_CreateTimer( queue, &timer );
    IDispatcherQueueTimer_put_Interval( timer, interval );
    IDispatcherQueueTimer_add_Tick( timer, &handler, &token );
    printf( "start elsewhere %08lx\n", elsewhere( start ) );
    pump( 400 );
    printf( "ticked %d\n", ticks > 3 );
    printf( "stop elsewhere %08lx\n", elsewhere( stop ) );
    IDispatcherQueueTimer_get_IsRunning( timer, &running ); printf( "running %d\n", running );
    pump( 100 ); seen = ticks; pump( 400 );
    printf( "ticks after the stop %ld\n", ticks - seen );
    printf( "start again %08lx\n", elsewhere( start ) );
    pump( 400 ); printf( "ticked %d\n", ticks > seen + 3 );
    IDispatcherQueueTimer_Release( timer );
    pump( 100 ); seen = ticks; pump( 400 );
    printf( "ticks after the release %ld\n", ticks - seen );
    fflush( stdout );
    ExitProcess( 0 );
}
