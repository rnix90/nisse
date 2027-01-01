/* SPDX-License-Identifier: LGPL-2.1-or-later */
/* What values in a box (Windows.Foundation.PropertyValue) say about themselves: their class, whether they are a number, and how far they are trusted; and that a letter
 * comes out of its box by the number Windows has for IReference<Char16>. A toolkit asks for the class when it gets an object and has to show it. */
#include <stdio.h>
#include <windows.h>
#include <roapi.h>
#include <winstring.h>
#include <inspectable.h>

template <typename... A> static HRESULT call( void *on, int place, A... with )
{
    return ((HRESULT (STDMETHODCALLTYPE *)( void *, A... ))(*(void ***)on)[place])( on, with... );
}

static void say( const char *what, HRESULT hr, IInspectable *box )
{
    static const IID IID_value = {0x4bd682dd,0x7554,0x40e9,{0x9a,0x9b,0x82,0x65,0x4e,0xde,0x7e,0x62}};
    HSTRING name = NULL; IUnknown *value = NULL; int type = -1, trust = -1; BOOLEAN number = 9;

    printf( "%s: %08lx", what, hr );
    if (FAILED(hr) || !box) { printf( " %s\n", box ? "box" : "nothing" ); return; }
    hr = call( box, 4, &name ); printf( " class %08lx %ls", hr, WindowsGetStringRawBuffer( name, NULL ) );
    hr = call( box, 5, &trust ); printf( ", trust %08lx %d", hr, trust );
    if (FAILED(box->QueryInterface( IID_value, (void **)&value ))) { printf( ", no value\n" ); return; }
    call( value, 6, &type ); call( value, 7, &number ); printf( ", type %d, number %d\n", type, number );
}

int main()
{
    static const IID IID_statics = {0x629bdbc8,0xd932,0x4ff4,{0x96,0xb9,0x8d,0x96,0xc5,0xc1,0xe8,0x58}};
    static const IID IID_letter = {0xfb393ef3,0xbbac,0x5bd5,{0x91,0x44,0x84,0xf2,0x35,0x76,0xf4,0x15}};
    static const IID IID_short = {0x5ab7d2c3,0x6b62,0x5e71,{0xa4,0xb6,0x2d,0x49,0xc4,0xf2,0x38,0xfd}};
    static const char *const lists[] = {"UInt8","Int16","UInt16","Int32","UInt32","Int64","UInt64","Single","Double","Char16","Boolean","String","Inspectable","Guid","DateTime","TimeSpan","Point","Size","Rect"};
    HSTRING name, text; void *s; IInspectable *box; BYTE zero[64] = {0}; char what[40]; IUnknown *letter; WCHAR got = 0; int i;

    RoInitialize( RO_INIT_MULTITHREADED );
    WindowsCreateString( L"Windows.Foundation.PropertyValue", 32, &name ); WindowsCreateString( L"word", 4, &text );
    if (FAILED(RoGetActivationFactory( name, IID_statics, &s ))) { printf( "no PropertyValue\n" ); return 1; }
#define SCALAR(what, place, ...) box = NULL; { HRESULT hr = call( s, place, __VA_ARGS__, &box ); say( what, hr, box ); }
    box = NULL; { HRESULT hr = call( s, 6, &box ); say( "Empty", hr, box ); }
    SCALAR( "UInt8", 7, (BYTE)1 ) SCALAR( "Int16", 8, (INT16)2 ) SCALAR( "UInt16", 9, (UINT16)3 )
    letter = NULL; if (box) { HRESULT hr = box->QueryInterface( IID_short, (void **)&letter ); printf( "as a short number %08lx", hr ); if (letter) { hr = call( letter, 6, &got ); printf( " %08lx %d", hr, got ); } printf( "\n" ); }
    SCALAR( "Int32", 10, (INT32)4 ) SCALAR( "UInt32", 11, (UINT32)5 )
    SCALAR( "Int64", 12, (INT64)6 ) SCALAR( "UInt64", 13, (UINT64)7 ) SCALAR( "Single", 14, 1.5f ) SCALAR( "Double", 15, 2.5 ) SCALAR( "Char16", 16, (WCHAR)'x' )
    letter = NULL; if (box) { HRESULT hr = box->QueryInterface( IID_letter, (void **)&letter ); printf( "as a letter %08lx", hr ); if (letter) { hr = call( letter, 6, &got ); printf( " %08lx %c", hr, got ); } printf( "\n" ); }
    SCALAR( "Boolean", 17, (BOOLEAN)1 ) SCALAR( "String", 18, text ) SCALAR( "Guid", 20, (const GUID *)zero ) SCALAR( "DateTime", 21, (INT64)9 ) SCALAR( "TimeSpan", 22, (INT64)9 )
    SCALAR( "Point", 23, (INT64)0 ) SCALAR( "Size", 24, (INT64)0 ) SCALAR( "Rect", 25, (const void *)zero )
    for (i = 0; i < 19; i++) { HRESULT hr; box = NULL; hr = call( s, 26 + i, (UINT32)1, (void *)zero, &box ); sprintf( what, "list of %s", lists[i] ); say( what, hr, box ); }
    /* who owns a list that comes out of its box: the one who asked */
    { UINT32 n = 0; INT32 numbers[2] = {7, 8}, *a = NULL, *b = NULL; HSTRING words[1] = {text}, *c = NULL; IInspectable *things[2], *list = NULL, **d = NULL; IUnknown *value; ULONG before, after; HRESULT hr;
      static const IID IID_value = {0x4bd682dd,0x7554,0x40e9,{0x9a,0x9b,0x82,0x65,0x4e,0xde,0x7e,0x62}};
      call( s, 29, (UINT32)2, numbers, &list ); list->QueryInterface( IID_value, (void **)&value );
      hr = call( value, 29, &n, &a ); printf( "numbers %08lx %u: %d %d", hr, n, a[0], a[1] ); call( value, 29, &n, &b ); printf( ", again %s\n", a == b ? "the same" : "another list" );
      call( s, 37, (UINT32)1, words, &list ); list->QueryInterface( IID_value, (void **)&value ); hr = call( value, 37, &n, &c ); printf( "words %08lx %u: %ls\n", hr, n, WindowsGetStringRawBuffer( c[0], NULL ) );
      call( s, 10, (INT32)4, &things[0] ); things[1] = NULL; before = things[0]->AddRef(); call( s, 38, (UINT32)2, things, &list ); list->QueryInterface( IID_value, (void **)&value );
      after = things[0]->AddRef(); printf( "things in the box are held %ld time(s) more", after - before - 1 ); hr = call( value, 38, &n, &d ); printf( ", out %08lx %u: %s %s", hr, n, d && d[0] == things[0] ? "the thing" : "another", d && d[1] ? "something" : "nothing" );
      printf( ", held %ld more\n", things[0]->AddRef() - after - 1 ); value->Release(); list->Release(); printf( "box gone: held %ld less\n", after + 2 - things[0]->AddRef() + 1 );
      /* a wrong question */
      call( s, 10, (INT32)4, &list ); list->QueryInterface( IID_value, (void **)&value ); n = 5; a = (INT32 *)1; hr = call( value, 29, &n, &a ); printf( "a list out of a number: %08lx %u %s\n", hr, n, a ? "as before" : "nothing" ); }
    return 0;
}
