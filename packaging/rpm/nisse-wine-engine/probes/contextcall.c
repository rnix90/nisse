/* SPDX-License-Identifier: LGPL-2.1-or-later */
/* contextcall.c: a worker goes back to the thread it came from through that thread's context, as C++/WinRT does after every co_await (N-927t).
 * The thread has marshaled nothing before, so nothing else has made it reachable.
 * x86_64-w64-mingw32-gcc -O2 -o contextcall.exe contextcall.c -lole32 -luuid -luser32
 */
#define COBJMACROS
#include <initguid.h>
#include <windows.h>
#include <objbase.h>
#include <ctxtcall.h>
#include <stdio.h>

DEFINE_GUID( no_reentry, 0x0a299774, 0x3e4e, 0xfc42, 0x1d, 0x9d, 0x72, 0xce, 0xe1, 0x05, 0xca, 0x57 );

static DWORD home;
static IContextCallback *context;
static IUnknown *plain;
static BOOL mta;

static HRESULT CALLBACK back( ComCallData *data )
{
    APTTYPE type = -1; APTTYPEQUALIFIER more = -1;
    CoGetApartmentType( &type, &more );
    printf( "  back at home %d, apartment %d, what was given %d\n", GetCurrentThreadId() == home, type, *(int *)data->pUserDefined );
    return *(int *)data->pUserDefined == 7 ? S_OK : 0x80040007;
}

static DWORD WINAPI worker( void *arg )
{
    ComCallData data = { 0 }; int given = 7; HRESULT hr; IContextCallback *late;
    CoInitializeEx( NULL, COINIT_MULTITHREADED ); data.pUserDefined = &given;
    hr = IContextCallback_ContextCallback( context, back, &data, &no_reentry, 5, NULL ); printf( "  no reentry %08lx\n", (long)hr );
    hr = IContextCallback_ContextCallback( context, back, &data, &IID_IContextCallback, 5, NULL ); printf( "  callback %08lx\n", (long)hr );
    given = 8; hr = IContextCallback_ContextCallback( context, back, &data, &no_reentry, 5, NULL ); printf( "  an error of its own %08lx\n", (long)hr );
    given = 7; hr = IUnknown_QueryInterface( plain, &IID_IContextCallback, (void **)&late );
    if (hr == S_OK) { hr = IContextCallback_ContextCallback( late, back, &data, &no_reentry, 5, NULL ); IContextCallback_Release( late ); } printf( "  asked for here %08lx\n", (long)hr );
    CoUninitialize(); return 0;
}

static DWORD WINAPI owner( void *arg )
{
    HANDLE thread; MSG msg;
    CoInitializeEx( NULL, mta ? COINIT_MULTITHREADED : COINIT_APARTMENTTHREADED ); home = GetCurrentThreadId();
    printf( "%s\n", mta ? "from the multithreaded apartment" : "from an apartment of one thread" );
    CoGetObjectContext( &IID_IUnknown, (void **)&plain ); CoGetObjectContext( &IID_IContextCallback, (void **)&context );
    thread = CreateThread( NULL, 0, worker, NULL, 0, NULL );
    while (MsgWaitForMultipleObjects( 1, &thread, FALSE, 10000, QS_ALLINPUT ) == WAIT_OBJECT_0 + 1) while (PeekMessageW( &msg, NULL, 0, 0, PM_REMOVE )) DispatchMessageW( &msg );
    printf( "  worker done %d\n", WaitForSingleObject( thread, 0 ) == WAIT_OBJECT_0 );
    IContextCallback_Release( context ); IUnknown_Release( plain ); CoUninitialize(); return 0;
}

int main(void)
{
    setvbuf( stdout, NULL, _IONBF, 0 );
    for (mta = 0; mta < 2; mta++) { HANDLE t = CreateThread( NULL, 0, owner, NULL, 0, NULL ); WaitForSingleObject( t, 20000 ); }
    return 0;
}
