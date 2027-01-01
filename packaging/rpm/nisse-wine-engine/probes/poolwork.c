/* SPDX-License-Identifier: LGPL-2.1-or-later */
/* poolwork.c: Windows.System.Threading: work given to the thread pool and its timers (N-927t).
 * x86_64-w64-mingw32-gcc -O2 -o poolwork.exe poolwork.c -lruntimeobject -lole32
 */
#include <initguid.h>
#include <windows.h>
#include <roapi.h>
#include <winstring.h>
#include <stdio.h>

typedef struct obj { const void *const *v; } obj;
#define CALL(o, n, types, ...) (((HRESULT (WINAPI *) types)(((obj *)(o))->v[n]))( (void *)(o), ##__VA_ARGS__ ))
#define GET(o, n, p) CALL( o, n, (void *, void *), p )
#define RELEASE(o) CALL( o, 2, (void *) )
DEFINE_GUID( IID_PoolStatics, 0xb6bf67dd, 0x84bd, 0x44f8, 0xac, 0x1c, 0x93, 0xeb, 0xcb, 0x9d, 0xba, 0x91 );
DEFINE_GUID( IID_TimerStatics, 0x1a8a9d02, 0xe482, 0x461b, 0xb8, 0xc7, 0x8e, 0xfa, 0xd1, 0xcc, 0xe5, 0x90 );
DEFINE_GUID( IID_Timer, 0x594ebe78, 0x55ea, 0x4a88, 0xa5, 0x0d, 0x34, 0x02, 0xae, 0x1f, 0x9c, 0xf2 );
DEFINE_GUID( IID_Info, 0x00000036, 0, 0, 0xc0, 0, 0, 0, 0, 0, 0, 0x46 );
DEFINE_GUID( IID_Agile, 0x94ea2b94, 0xe9cc, 0x49e0, 0xc0, 0xff, 0xee, 0x64, 0xca, 0x8f, 0x5b, 0x90 );
DEFINE_GUID( IID_Action, 0x5a648006, 0x843a, 0x4da9, 0x86, 0x5b, 0x9d, 0x26, 0xe5, 0xdf, 0xad, 0x7b );

/* one handler for everything; what it does when called is in it */
typedef struct handler { const void *const *v; LONG refs, calls; const char *name; HRESULT answer; HANDLE wait, done; void *from; int status, apartment, priority; BOOL quiet; } handler;
static HRESULT WINAPI h_query( handler *h, REFIID iid, void **out ) { *out = NULL; if (IsEqualGUID( iid, &IID_IUnknown ) || IsEqualGUID( iid, &IID_Agile )) { *out = h; InterlockedIncrement( &h->refs ); return S_OK; } return E_NOINTERFACE; }
static ULONG WINAPI h_addref( handler *h ) { return InterlockedIncrement( &h->refs ); }
static ULONG WINAPI h_release( handler *h ) { return InterlockedDecrement( &h->refs ); }
static HRESULT WINAPI h_invoke( handler *h, void *from, int status )
{
    APTTYPE type = -1; APTTYPEQUALIFIER more;
    h->from = from; h->status = status; CoGetApartmentType( &type, &more ); h->apartment = type; h->priority = GetThreadPriority( GetCurrentThread() );
    if (h->wait) WaitForSingleObject( h->wait, 5000 );
    InterlockedIncrement( &h->calls ); SetEvent( h->done ); return h->answer;
}
static const void *const h_vtbl[] = { h_query, h_addref, h_release, h_invoke };
static handler *make( const char *name ) { handler *h = calloc( 1, sizeof(*h) ); h->v = h_vtbl; h->refs = 1; h->name = name; h->done = CreateEventW( NULL, FALSE, FALSE, NULL ); return h; }
static const char *came( handler *h, int ms ) { return WaitForSingleObject( h->done, ms ) == WAIT_OBJECT_0 ? "came" : "did not come"; }

static void *factory( const WCHAR *name, REFIID iid )
{
    HSTRING s; void *out = NULL; HRESULT hr;
    WindowsCreateString( name, wcslen( name ), &s ); hr = RoGetActivationFactory( s, iid, &out ); WindowsDeleteString( s );
    printf( "%ls %08lx\n", name, (long)hr ); return out;
}
static void describe( void *o )
{
    HSTRING s = NULL; ULONG n = 0; IID *iids = NULL; int trust = -1, i; HRESULT hr; void *p;
    hr = CALL( o, 4, (void *, HSTRING *), &s ); printf( "  class %08lx %ls", (long)hr, WindowsGetStringRawBuffer( s, NULL ) ); WindowsDeleteString( s );
    hr = CALL( o, 3, (void *, ULONG *, IID **), &n, &iids ); printf( ", ids %08lx %lu", (long)hr, n ); for (i = 0; i < (int)n; i++) printf( " %08lx", iids[i].Data1 ); CoTaskMemFree( iids );
    hr = GET( o, 5, &trust ); printf( ", trust %08lx %d", (long)hr, trust );
    hr = CALL( o, 0, (void *, REFIID, void **), &IID_Agile, &p ); printf( ", agile %08lx\n", (long)hr ); if (hr == S_OK) RELEASE( p );
}
static void state( const char *when, void *action, void *info )
{
    int status = -1; HRESULT error = 0x12345678, hr, hr2, hr3; hr = GET( info, 7, &status ); hr2 = GET( info, 8, &error ); hr3 = CALL( action, 8, (void *) );
    printf( "  %s: status %08lx %d, error %08lx %08lx, results %08lx\n", when, (long)hr, status, (long)hr2, (long)error, (long)hr3 );
}

static void work( void *statics )
{
    static const char *names[] = { "quick", "fails", "canceled while it runs", "asked for the answer while it runs", "closed while it runs" }; int i;
    for (i = 0; i < 5; i++)
    {
        handler *h = make( "work" ), *c = make( "completed" ), *second = make( "second" ); void *action = NULL, *info = NULL, *p = (void *)1; UINT32 id = 0; HRESULT hr;
        printf( "%s\n", names[i] ); h->wait = CreateEventW( NULL, TRUE, FALSE, NULL ); h->answer = i == 1 ? 0x80040007 : S_OK;
        hr = CALL( statics, 6, (void *, void *, void **), h, &action ); printf( "  RunAsync %08lx\n", (long)hr ); if (hr) continue;
        CALL( action, 0, (void *, REFIID, void **), &IID_Info, &info ); if (!i) describe( action );
        hr = GET( info, 6, &id ); printf( "  id %08lx, one %d\n", (long)hr, id != 0 ); state( "running", action, info );
        hr = GET( action, 7, &p ); printf( "  completed handler %08lx %s\n", (long)hr, p ? p == (void *)1 ? "untouched" : "some" : "none" );
        if (i == 2) { hr = CALL( info, 9, (void *) ); printf( "  Cancel %08lx\n", (long)hr ); state( "canceled", action, info ); }
        if (i == 4) { hr = CALL( info, 10, (void *) ); printf( "  Close %08lx\n", (long)hr ); }
        if (i == 3) { hr = CALL( action, 6, (void *, void *), c ); printf( "  put_Completed %08lx\n", (long)hr ); p = NULL; hr = GET( action, 7, &p ); printf( "  completed handler %08lx %d\n", (long)hr, p == c ); if (p) RELEASE( p );
            hr = CALL( action, 6, (void *, void *), second ); printf( "  put_Completed again %08lx\n", (long)hr ); }
        SetEvent( h->wait ); printf( "  work %s", came( h, 2000 ) ); printf( ", given the action %d, apartment %d, priority %d\n", h->from == action, h->apartment, h->priority );
        if (i == 3) { printf( "  completed %s", came( c, 2000 ) ); printf( ", given the action %d, status %d, apartment %d\n", c->from == action, c->status, c->apartment ); } else Sleep( 50 );
        state( "after", action, info );
        if (i != 3) { hr = CALL( action, 6, (void *, void *), c ); printf( "  put_Completed %08lx", (long)hr ); printf( ", it %s", came( c, 500 ) ); printf( ", status %d, here %d\n", c->status, c->apartment ); }
        p = NULL; hr = GET( action, 7, &p ); printf( "  completed handler %08lx %s\n", (long)hr, p ? "some" : "none" ); if (p) RELEASE( p );
        hr = CALL( info, 9, (void *) ); printf( "  Cancel %08lx\n", (long)hr ); state( "after that", action, info );
        hr = CALL( info, 10, (void *) ); printf( "  Close %08lx\n", (long)hr ); state( "closed", action, info ); hr = CALL( info, 10, (void *) ); printf( "  Close %08lx\n", (long)hr );
        RELEASE( info ); RELEASE( action ); Sleep( 20 ); printf( "  left: work %ld, completed %ld, second %ld\n", h->refs, c->refs, second->refs );
    }
}
static void more_work( void *statics )
{
    handler *h = make( "work" ), *c = make( "completed" ), *d = make( "second" ); void *action, *info, *ref = NULL, *source = NULL, *back; HRESULT hr; static const GUID iid_source = { 0x38, 0, 0, { 0xc0, 0, 0, 0, 0, 0, 0, 0x46 } };
    printf( "canceled with somebody waiting\n" ); h->wait = CreateEventW( NULL, TRUE, FALSE, NULL ); CALL( statics, 6, (void *, void *, void **), h, &action ); CALL( action, 0, (void *, REFIID, void **), &IID_Info, &info );
    hr = CALL( action, 6, (void *, void *), NULL ); printf( "  put_Completed with nothing %08lx\n", (long)hr );
    hr = CALL( action, 6, (void *, void *), c ); Sleep( 50 ); hr = CALL( info, 9, (void *) ); printf( "  Cancel %08lx", (long)hr ); printf( ", completed %s before the work is over", came( c, 200 ) ); printf( ", status %d\n", c->status );
    hr = CALL( info, 10, (void *) ); printf( "  Close %08lx\n", (long)hr );
    SetEvent( h->wait ); printf( "  work %s", came( h, 500 ) ); printf( ", completed %s\n", came( c, 200 ) ); printf( "  called %ld, status %d\n", c->calls, c->status );
    hr = CALL( action, 6, (void *, void *), d ); printf( "  put_Completed again %08lx, it %s\n", (long)hr, came( d, 100 ) ); CALL( info, 10, (void *) ); hr = CALL( action, 6, (void *, void *), d ); printf( "  put_Completed on a closed one %08lx\n", (long)hr );
    back = NULL; hr = GET( action, 7, &back ); printf( "  get_Completed on a closed one %08lx\n", (long)hr ); { UINT32 id = 0; hr = GET( info, 6, &id ); printf( "  id of a closed one %08lx %d\n", (long)hr, !!id ); } hr = CALL( info, 9, (void *) ); printf( "  Cancel on a closed one %08lx\n", (long)hr );
    hr = CALL( action, 0, (void *, REFIID, void **), &iid_source, &source ); printf( "  weak source %08lx", (long)hr ); hr = GET( source, 3, &ref ); printf( ", reference %08lx", (long)hr ); RELEASE( source );
    hr = CALL( ref, 3, (void *, REFIID, void **), &IID_Action, &back ); printf( ", resolved %08lx %d\n", (long)hr, back == action ); if (back) RELEASE( back );
    RELEASE( info ); printf( "  last reference %lu", RELEASE( action ) ); back = (void *)1; hr = CALL( ref, 3, (void *, REFIID, void **), &IID_Action, &back ); printf( ", resolved %08lx %s\n", (long)hr, back ? "something" : "nothing" ); RELEASE( ref );
}
static void priorities( void *statics )
{
    int p, o; void *action; HRESULT hr;
    for (p = -2; p < 3; p++) for (o = 0; o < 3; o++)
    {
        handler *h = make( "work" ); action = (void *)1; hr = CALL( statics, 8, (void *, void *, int, UINT, void **), h, p, o, &action ); printf( "priority %d, options %d: %08lx", p, o, (long)hr );
        if (hr == S_OK) { printf( " %s", came( h, 2000 ) ); printf( ", thread's %d\n", h->priority ); RELEASE( action ); } else printf( " %s\n", action ? "untouched" : "none" );
    }
    action = (void *)1; hr = CALL( statics, 6, (void *, void *, void **), NULL, &action ); printf( "no handler: %08lx %s\n", (long)hr, action ? "untouched" : "none" );
}

static void timers( void *statics )
{
    static const struct { const char *name; int method; LONGLONG span; int cancel; BOOL drop; } k[] = {
        { "once", 7, 200000, 0 }, { "once, with an end", 9, 200000, 0 }, { "again and again", 6, 200000, 1 }, { "again and again, with an end", 8, 200000, 1 }, { "once, canceled before", 9, 50000000, 1 },
        { "at once", 9, 0, 0 }, { "before now", 9, -200000, 0 }, { "a tenth of a millisecond", 9, 1000, 0 }, { "again, without a period", 8, 0, 1 }, { "again, before now", 8, -200000, 1 }, { "again, every tenth of a millisecond", 8, 1000, 1 }, { "once, let go of", 9, 200000, 0, TRUE } };
    int i;
    for (i = 0; i < ARRAYSIZE(k); i++)
    {
        handler *h = make( "elapsed" ), *d = make( "destroyed" ); void *timer = (void *)1; HRESULT hr; LONGLONG v; BOOL end = k[i].method >= 8, again = !(k[i].method & 1); LONG calls; void *given;
        if (end) hr = CALL( statics, k[i].method, (void *, void *, LONGLONG, void *, void **), h, k[i].span, d, &timer ); else hr = CALL( statics, k[i].method, (void *, void *, LONGLONG, void **), h, k[i].span, &timer );
        printf( "%s: %08lx %s\n", k[i].name, (long)hr, !timer ? "none" : timer == (void *)1 ? "untouched" : "a timer" ); if (hr) continue;
        given = timer; if (!i) describe( timer );
        v = -1; hr = GET( timer, 6, &v ); printf( "  period %08lx %I64d", (long)hr, v ); v = -1; hr = GET( timer, 7, &v ); printf( ", delay %08lx %I64d\n", (long)hr, v );
        if (k[i].drop) { RELEASE( timer ); timer = NULL; }
        if (k[i].span < 50000000) { printf( "  elapsed %s", came( h, 1000 ) ); printf( ", given the timer %d, apartment %d\n", h->from == given, h->apartment ); if (again) { came( h, 200 ); came( h, 200 ); printf( "  more than once %d\n", h->calls > 1 ); } }
        if (end && !k[i].cancel) { printf( "  ended %s", came( d, 300 ) ); printf( ", given the timer %d\n", d->from == given ); }
        if (timer)
        {
            hr = CALL( timer, 8, (void *) ); printf( "  Cancel %08lx", (long)hr ); if (end && k[i].cancel) { printf( ", ended %s", came( d, 500 ) ); printf( ", given the timer %d", d->from == given ); } printf( "\n" );
            hr = CALL( timer, 8, (void *) ); Sleep( 60 ); printf( "  Cancel %08lx, ended %ld time(s)\n", (long)hr, d->calls ); calls = h->calls; Sleep( 60 ); printf( "  quiet after it %d\n", h->calls == calls );
            v = -1; hr = GET( timer, 6, &v ); printf( "  period %08lx %I64d", (long)hr, v ); v = -1; hr = GET( timer, 7, &v ); printf( ", delay %08lx %I64d\n", (long)hr, v ); RELEASE( timer );
        }
        Sleep( 30 ); printf( "  left: elapsed %ld, destroyed %ld\n", h->refs, d->refs );
    }
    {
        handler *h = make( "elapsed" ); void *timer = (void *)1; HRESULT hr = CALL( statics, 7, (void *, void *, LONGLONG, void **), NULL, 1000, &timer ); printf( "no handler: %08lx %s\n", (long)hr, timer ? "untouched" : "none" );
        timer = (void *)1; hr = CALL( statics, 9, (void *, void *, LONGLONG, void *, void **), h, 1000, NULL, &timer ); printf( "no handler for the end: %08lx %s\n", (long)hr, timer ? timer == (void *)1 ? "untouched" : "a timer" : "none" );
    }
}

int main(void)
{
    void *s, *p; HRESULT hr; setvbuf( stdout, NULL, _IONBF, 0 ); RoInitialize( RO_INIT_MULTITHREADED );
    if ((s = factory( L"Windows.System.Threading.ThreadPool", &IID_PoolStatics ))) { describe( s ); work( s ); more_work( s ); priorities( s ); }
    if ((s = factory( L"Windows.System.Threading.ThreadPoolTimer", &IID_TimerStatics )))
    {
        describe( s ); hr = CALL( s, 0, (void *, REFIID, void **), &IID_IActivationFactory, &p ); printf( "  factory %08lx", (long)hr ); if (!hr) { void *o = (void *)1; hr = GET( p, 6, &o ); printf( ", ActivateInstance %08lx %s", (long)hr, o ? "untouched" : "none" ); } printf( "\n" ); timers( s );
    }
    return 0;
}
