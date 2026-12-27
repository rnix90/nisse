/* SPDX-License-Identifier: GPL-2.0-or-later
 * What Office does with the schema of its App-V package, without Office: a pattern that spells characters as \uXXXX (N-927l).
 * Runs on Windows and on Wine; the answers of Windows 11 are what the patch is written to. */
#define COBJMACROS
#include <stdio.h>
#include <windows.h>
#include <ole2.h>
#include <msxml6.h>
#include <initguid.h>
DEFINE_GUID(CLSID_Doc60, 0x88d96a05,0xf192,0x11d4,0xa6,0x5f,0x00,0x40,0x96,0x32,0x51,0xe5);
DEFINE_GUID(CLSID_Cache60, 0x88d96a07,0xf192,0x11d4,0xa6,0x5f,0x00,0x40,0x96,0x32,0x51,0xe5);
DEFINE_GUID(IID_Doc2, 0x2933bf95,0x7b36,0x11d2,0xb2,0x0e,0x00,0xc0,0x4f,0x98,0x3e,0x60);
DEFINE_GUID(IID_Cache, 0x373984c8,0xb845,0x449b,0x91,0xe7,0x45,0xac,0x83,0x03,0x6a,0xde);

static IXMLDOMDocument2 *load(const WCHAR *xml)
{
    IXMLDOMDocument2 *d; VARIANT_BOOL ok; BSTR s = SysAllocString(xml);
    if (CoCreateInstance(&CLSID_Doc60, NULL, CLSCTX_INPROC_SERVER, &IID_Doc2, (void **)&d)) return NULL;
    IXMLDOMDocument2_put_async(d, VARIANT_FALSE);
    IXMLDOMDocument2_put_validateOnParse(d, VARIANT_FALSE);
    IXMLDOMDocument2_loadXML(d, s, &ok);
    SysFreeString(s);
    if (!ok) printf("(does not load) ");
    return d;
}

static void try(const char *name, const WCHAR *pattern, const WCHAR **values)
{
    WCHAR xml[1000]; IXMLDOMDocument2 *d, *x; IXMLDOMSchemaCollection *c; IXMLDOMParseError *e; VARIANT v; HRESULT hr; LONG code; BSTR ns = SysAllocString(L"urn:t");
    swprintf(xml, 1000, L"<xs:schema xmlns:xs='http://www.w3.org/2001/XMLSchema' targetNamespace='urn:t' xmlns='urn:t' elementFormDefault='qualified'><xs:element name='a'><xs:simpleType>"
             L"<xs:restriction base='xs:string'><xs:pattern value='%ls'/></xs:restriction></xs:simpleType></xs:element></xs:schema>", pattern);
    printf("%-10s", name);
    d = load(xml);
    if (CoCreateInstance(&CLSID_Cache60, NULL, CLSCTX_INPROC_SERVER, &IID_Cache, (void **)&c)) { printf("no cache\n"); return; }
    V_VT(&v) = VT_DISPATCH; V_DISPATCH(&v) = (IDispatch *)d;
    hr = IXMLDOMSchemaCollection_add(c, ns, v);
    printf("add %08lx", hr);
    for (; SUCCEEDED(hr) && *values; values++)
    {
        swprintf(xml, 1000, L"<a xmlns='urn:t'>%ls</a>", *values);
        x = load(xml);
        V_VT(&v) = VT_DISPATCH; V_DISPATCH(&v) = (IDispatch *)c;
        IXMLDOMDocument2_putref_schemas(x, v);
        code = 0;
        hr = IXMLDOMDocument2_validate(x, &e);
        if (SUCCEEDED(hr)) { IXMLDOMParseError_get_errorCode(e, &code); IXMLDOMParseError_Release(e); hr = S_OK; }
        printf(" %s", code ? "no" : "yes");
        IXMLDOMDocument2_Release(x);
    }
    printf("\n");
}

int main(void)
{
    const WCHAR *mixed[] = { L"A", L"\xfdd0", L"B7", L"\xe000", NULL };
    const WCHAR *brackets[] = { L"[", L"\\", L"]", L"u", L"0041", NULL };
    const WCHAR *literal[] = { L"A", L"\\u0041", L"\\A", NULL };
    CoInitialize(NULL);
    try("plain", L"[A-Z]+", mixed);
    try("office", L"[^\\uFDD0-\\uFDEF\\uFFF9-\\uFFFF\\p{IsPrivateUse}]+", mixed);
    try("one", L"\\u0041", mixed);
    try("literal", L"\\\\u0041", literal);
    try("bracket", L"[\\u005B-\\u005D]", brackets);
    try("alone", L"\\u005B", brackets);
    try("dot", L"\\u002E", mixed);
    try("nul", L"[^\\u0000-\\u001F]+", mixed);
    try("short", L"\\u41", mixed);
    try("lower", L"\\u004a", mixed);
    return 0;
}
