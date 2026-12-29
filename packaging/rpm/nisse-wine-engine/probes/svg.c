/* SPDX-License-Identifier: LGPL-2.1-or-later */
/* Direct2D draws SVG documents made of paths: icons as large as they fit into the viewport, printed as letters.
 * Built with the headers Wine makes (d2d1_3.h, d2d1svg.h). */
#define COBJMACROS
#include <stdio.h>
#include <initguid.h>
#include <windows.h>
#include <d3d11.h>
#include <d2d1_3.h>
#include <d2d1svg.h>

#define SIZE 24

static ID2D1DeviceContext5 *context;
static ID2D1Bitmap1 *target, *read;

static IStream *stream_of( const void *data, ULONG size )
{
    LARGE_INTEGER zero = {{0}};
    IStream *stream;

    CreateStreamOnHGlobal( NULL, TRUE, &stream );
    IStream_Write( stream, data, size, NULL );
    IStream_Seek( stream, zero, STREAM_SEEK_SET, NULL );
    return stream;
}

static void draw( const char *what, const void *data, ULONG bytes, float width, float height )
{
    static const D2D1_COLOR_F clear = {0.0f, 0.0f, 0.0f, 0.0f};
    D2D1_SIZE_F one = {1.0f, 1.0f}, size = {width, height};
    ID2D1SvgDocument *document = NULL;
    D2D1_MAPPED_RECT map;
    HRESULT hr;
    int x, y;

    hr = ID2D1DeviceContext5_CreateSvgDocument( context, stream_of( data, bytes ), one, &document );
    printf( "%s: %08lx\n", what, hr );
    if (hr) return;
    ID2D1SvgDocument_SetViewportSize( document, size );
    ID2D1DeviceContext5_SetTarget( context, (ID2D1Image *)target );
    ID2D1DeviceContext5_BeginDraw( context );
    ID2D1DeviceContext5_Clear( context, &clear );
    ID2D1DeviceContext5_DrawSvgDocument( context, document );
    hr = ID2D1DeviceContext5_EndDraw( context, NULL, NULL );
    if (hr) printf( "drawing %08lx\n", hr );
    ID2D1Bitmap1_CopyFromBitmap( read, NULL, (ID2D1Bitmap *)target, NULL );
    ID2D1Bitmap1_Map( read, D2D1_MAP_OPTIONS_READ, &map );
    for (y = 0; y < SIZE; y++)
    {
        printf( "|" );
        for (x = 0; x < SIZE; x++)
        {
            BYTE *p = map.bits + y * map.pitch + x * 4;
            /* the edges are smoothed a little differently, so only what is clearly in or out is told apart */
            printf( "%c", p[3] < 40 ? ' ' : p[3] < 215 ? '?' : p[2] > 128 ? 'R' : p[1] > 128 ? 'G' : '#' );
        }
        printf( "|\n" );
    }
    ID2D1Bitmap1_Unmap( read );
    ID2D1SvgDocument_Release( document );
}

#define A( what, text, w, h ) draw( what, text, sizeof(text) - 1, w, h )
#define W( what, text, w, h ) draw( what, text, sizeof(text) - 2, w, h )

int main(void)
{
    D2D1_BITMAP_PROPERTIES1 props = {{DXGI_FORMAT_B8G8R8A8_UNORM, D2D1_ALPHA_MODE_PREMULTIPLIED}, 96.0f, 96.0f, D2D1_BITMAP_OPTIONS_TARGET};
    D2D1_SIZE_U size = {SIZE, SIZE};
    ID2D1DeviceContext *base;
    ID2D1Factory1 *factory;
    ID3D11Device *d3d;
    IDXGIDevice *dxgi;
    ID2D1Device *d2d;
    HRESULT hr;

    CoInitialize( NULL );
    if (FAILED(hr = D3D11CreateDevice( NULL, D3D_DRIVER_TYPE_HARDWARE, NULL, D3D11_CREATE_DEVICE_BGRA_SUPPORT, NULL, 0, D3D11_SDK_VERSION, &d3d, NULL, NULL )))
        hr = D3D11CreateDevice( NULL, D3D_DRIVER_TYPE_WARP, NULL, D3D11_CREATE_DEVICE_BGRA_SUPPORT, NULL, 0, D3D11_SDK_VERSION, &d3d, NULL, NULL );
    if (hr) { printf( "no device %08lx\n", hr ); return 1; }
    ID3D11Device_QueryInterface( d3d, &IID_IDXGIDevice, (void **)&dxgi );
    D2D1CreateFactory( D2D1_FACTORY_TYPE_SINGLE_THREADED, &IID_ID2D1Factory1, NULL, (void **)&factory );
    ID2D1Factory1_CreateDevice( factory, dxgi, &d2d );
    ID2D1Device_CreateDeviceContext( d2d, D2D1_DEVICE_CONTEXT_OPTIONS_NONE, &base );
    hr = ID2D1DeviceContext_QueryInterface( base, &IID_ID2D1DeviceContext5, (void **)&context );
    if (hr) { printf( "no ID2D1DeviceContext5 %08lx\n", hr ); return 1; }
    ID2D1DeviceContext5_CreateBitmap( context, size, NULL, 0, &props, &target );
    props.bitmapOptions = D2D1_BITMAP_OPTIONS_CPU_READ | D2D1_BITMAP_OPTIONS_CANNOT_DRAW;
    ID2D1DeviceContext5_CreateBitmap( context, size, NULL, 0, &props, &read );

    W( "a line in UTF-16", L"<svg viewBox='0 0 16 16'><path d='M2 7h12v2H2z'></path></svg>", 24, 24 );
    A( "round corners, a hole", "<svg viewBox='0 0 24 24'><path d='M6 3A3 3 0 003 6v12a3 3 0 003 3h12a3 3 0 003-3V6a3 3 0 00-3-3H6zm1 4h10v10H7z' fill-rule='evenodd'/></svg>", 24, 24 );
    A( "the hole filled", "<svg viewBox='0 0 24 24'><path d='M3 3h18v18H3zM7 7h10v10H7z'/></svg>", 24, 24 );
    A( "a drop by curves", "<svg viewBox='0 0 24 24'><path d='M12 1c1 4 7 8 7 13s-3 8-7 8Q5 22 5 15T12 1z'/></svg>", 24, 24 );
    A( "wide in the middle", "<svg viewBox='0 0 10 10'><path fill='#f00' d='M0 0H10V10H0z'/></svg>", 24, 12 );
    A( "two colors", "<svg viewBox='0 0 24 24'><path fill='#00ff00' d='M2 2h8v8h-8z'/><path fill='none' d='M0 0h24v24z'/><path fill='#f00' d='M12 12l8 0 0 8-8 0z'/></svg>", 24, 24 );
    A( "until the mistake", "<svg viewBox='0 0 24 24'><path d='M2 2h10v10H2z M14 14h8v8h-8z X 3'/></svg>", 24, 24 );
    A( "without a viewBox", "<svg><path d='M2 2h8v8H2z'/></svg>", 24, 24 );
    fflush( stdout );
    ExitProcess( 0 );
}
