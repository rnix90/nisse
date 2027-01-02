/* SPDX-License-Identifier: LGPL-2.1-or-later */

#define COBJMACROS
#define INITGUID
#include <initguid.h>
#include <stdio.h>
#include <string.h>
#include <windows.h>
#include <ole2.h>
#include <msdadc.h>
#include <oledberr.h>

static IDataConvert *convert;

/* Class id of the OLE DB conversion library (msdadc) */
static const CLSID clsid_conversion_library =
    {0xc8b522d1, 0x5cf3, 0x11ce, {0xad, 0xe5, 0x00, 0xaa, 0x00, 0x44, 0x77, 0x3d}};

/* Convert one value and print the status, the length and the written bytes */
static void run(const char *label, DBTYPE src_type, DBTYPE dst_type, const void *src, DBLENGTH dst_size)
{
    unsigned char dst[8];
    DBLENGTH dst_len = 0x12;
    DBSTATUS status = 0x12345678;
    HRESULT hr;
    DBLENGTH i;

    memset(dst, 0x55, sizeof(dst));
    hr = IDataConvert_DataConvert(convert, src_type, dst_type, 0, &dst_len, (void *)src, dst,
                                  dst_size, 0, &status, 0, 0, 0);
    printf("IDataConvert_DataConvert: %s: hr=%08lx status=%08lx len=%u dst=", label,
           (unsigned long)hr, (unsigned long)status, (unsigned int)dst_len);
    for(i = 0; i < dst_size; i++) printf("%02x", dst[i]);
    printf("\n");
}

int main(void)
{
    LONGLONG i8_neg1 = -1;
    LONGLONG i8_big = 0x100000000;
    ULONGLONG ui8_big = 0x100000000;
    short i2_neg5 = -5;
    signed char i1_neg1 = -1;
    DWORD ui4_big = 0x80000000;
    WORD ui2_max = 0xffff;
    HRESULT hr;

    setvbuf(stdout, NULL, _IONBF, 0);

    CoInitialize(NULL);
    hr = CoCreateInstance(&clsid_conversion_library, NULL, CLSCTX_INPROC_SERVER,
                          &IID_IDataConvert, (void **)&convert);
    if(FAILED(hr))
    {
        printf("IDataConvert_DataConvert: create failed hr=%08lx\n", (unsigned long)hr);
        return 1;
    }

    run("I8 -1 to UI4", DBTYPE_I8, DBTYPE_UI4, &i8_neg1, sizeof(DWORD));
    run("I8 -1 to UI2", DBTYPE_I8, DBTYPE_UI2, &i8_neg1, sizeof(WORD));
    run("I8 -1 to I1", DBTYPE_I8, DBTYPE_I1, &i8_neg1, sizeof(signed char));
    run("I8 4294967296 to I4", DBTYPE_I8, DBTYPE_I4, &i8_big, sizeof(LONG));
    run("UI8 4294967296 to I4", DBTYPE_UI8, DBTYPE_I4, &ui8_big, sizeof(LONG));
    run("I2 -5 to UI1", DBTYPE_I2, DBTYPE_UI1, &i2_neg5, sizeof(BYTE));
    run("I2 -5 to UI4", DBTYPE_I2, DBTYPE_UI4, &i2_neg5, sizeof(DWORD));
    run("I1 -1 to UI1", DBTYPE_I1, DBTYPE_UI1, &i1_neg1, sizeof(BYTE));
    run("UI4 2147483648 to I2", DBTYPE_UI4, DBTYPE_I2, &ui4_big, sizeof(short));
    run("UI2 65535 to I2", DBTYPE_UI2, DBTYPE_I2, &ui2_max, sizeof(short));

    IDataConvert_Release(convert);
    CoUninitialize();
    return 0;
}
