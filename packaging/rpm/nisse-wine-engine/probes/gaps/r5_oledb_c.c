/* SPDX-License-Identifier: LGPL-2.1-or-later */
#define COBJMACROS
#include <initguid.h>
#include <stdio.h>
#include <windows.h>
#include <oledb.h>
#include <msdadc.h>
#include <oledberr.h>

static const CLSID clsid_conv = {0xc8b522d1, 0x5cf3, 0x11ce, {0xad, 0xe5, 0x00, 0xaa, 0x00, 0x44, 0x77, 0x3d}};
static void num(IDataConvert *c, const char *n, DBTYPE t, void *src, BYTE prec, BYTE scale)
{
    DB_NUMERIC d; DBSTATUS st = 0xdead; DBLENGTH len = 0x1234; HRESULT hr; int i;
    memset(&d, 0xcc, sizeof(d));
    hr = IDataConvert_DataConvert(c, t, DBTYPE_NUMERIC, 0, &len, src, &d, sizeof(d), 0, &st, prec, scale, 0);
    printf("IDataConvert: numeric %s: %08lx status %lx len %x prec %u scale %u sign %u val ", n, hr, (long)st, (int)len, d.precision, d.scale, d.sign);
    for (i = 0; i < 16; i++) printf("%02x", d.val[i]);
    printf("\n");
}
int main(void)
{
    LONGLONG q; IDataConvert *c; HRESULT hr; double r; BSTR s; VARIANT v;
    setvbuf(stdout, NULL, _IONBF, 0);
    CoInitialize(NULL);
    hr = CoCreateInstance(&clsid_conv, NULL, CLSCTX_INPROC_SERVER, &IID_IDataConvert, (void **)&c);
    printf("IDataConvert: create %08lx\n", hr);
    if (hr) return 0;
    r = 1e30; num(c, "r8 1e30", DBTYPE_R8, &r, 38, 0);
    r = 1e300; num(c, "r8 1e300", DBTYPE_R8, &r, 38, 0);
    s = SysAllocString(L"hello"); num(c, "bstr text", DBTYPE_BSTR, &s, 10, 0);
    V_VT(&v) = VT_NULL; num(c, "variant null", DBTYPE_VARIANT, &v, 10, 0);
    r = -12.75; num(c, "r8 -12.75", DBTYPE_R8, &r, 10, 1);
    q = -9223372036854775807LL; num(c, "i8 low", DBTYPE_I8, &q, 19, 0); num(c, "i8 low, small precision", DBTYPE_I8, &q, 5, 0);
    s = SysAllocString(L"1234567890123456789012345678"); num(c, "bstr 28 digits", DBTYPE_BSTR, &s, 30, 2);
    s = SysAllocString(L""); num(c, "bstr empty", DBTYPE_BSTR, &s, 10, 0);
    return 0;
}
