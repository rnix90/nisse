/* SPDX-License-Identifier: LGPL-2.1-or-later */
/* What GetStorageDependencyInformation says about an ordinary drive, which is no mounted disk image: every version and size, with each way to ask. Office asks this for a file it opens. */
#include <stdio.h>
#include <string.h>
#include <windows.h>

typedef DWORD (WINAPI *ask)( HANDLE, DWORD, ULONG, void *, ULONG * );

int main( void )
{
    static const DWORD sizes[] = { 0, 8, 71, 72, 1024 }, flags[] = { 0, 1, 2, 4 };
    ask f = (ask)GetProcAddress( LoadLibraryA( "virtdisk.dll" ), "GetStorageDependencyInformation" );
    HANDLE h = CreateFileA( "C:\\", 0, 7, NULL, OPEN_EXISTING, FILE_FLAG_BACKUP_SEMANTICS, NULL );
    unsigned int v, s, i;
    DWORD buf[256];
    ULONG used;

    printf( "handle %d\n", h != INVALID_HANDLE_VALUE );
    for (i = 0; i < 4; i++) for (v = 0; v < 4; v++) for (s = 0; s < 5; s++)
    {
        DWORD ret;
        memset( buf, 0xaa, sizeof(buf) );
        buf[0] = v;
        used = 0x55;
        ret = f( h, flags[i], sizes[s], buf, &used );
        printf( "flags %lu version %u size %lu: %#lx used %#lx entries %#lx after %#lx\n", flags[i], v, sizes[s], ret, used, buf[1], buf[2] );
    }
    for (i = 0; i < 2; i++)
    {
        static const char *names[] = { "no handle", "a wrong handle" };
        HANDLE handles[] = { NULL, (HANDLE)0x12344 };
        printf( "flags %u no place to answer: %#lx\n", i, f( h, i, 1024, NULL, &used ) );
        memset( buf, 0, sizeof(buf) ); buf[0] = 1;
        printf( "flags %u no size wanted: %#lx\n", i, f( h, i, 1024, buf, NULL ) );
        for (v = 0; v < 2; v++)
        {
            memset( buf, 0, sizeof(buf) ); buf[0] = 1;
            printf( "flags %u %s: %#lx\n", i, names[v], f( handles[v], i, 1024, buf, NULL ) );
        }
    }
    return 0;
}
