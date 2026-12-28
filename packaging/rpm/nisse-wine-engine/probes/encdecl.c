/* SPDX-License-Identifier: GPL-2.0-or-later
 * A schema that says it is UTF-16, given to the schema cache as a document (N-927l): Office does that with the schema of its App-V package.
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

#define SCHEMA L"<xs:schema xmlns:xs='http://www.w3.org/2001/XMLSchema' targetNamespace='urn:t' xmlns='urn:t' elementFormDefault='qualified'><xs:element name='a' type='xs:string'/></xs:schema>"

static void try(const char *name, const WCHAR *head, const WCHAR *body)
{
    IXMLDOMDocument2 *d; IXMLDOMSchemaCollection *c; IXMLDOMElement *e = NULL; VARIANT v; VARIANT_BOOL ok; WCHAR xml[1000]; BSTR s, ns = SysAllocString(L"urn:t"), out = NULL;
    HRESULT hr, el; WCHAR *p;
    swprintf(xml, 1000, L"%ls%ls", head, body); s = SysAllocString(xml);
    CoCreateInstance(&CLSID_Doc60, NULL, CLSCTX_INPROC_SERVER, &IID_Doc2, (void **)&d);
    IXMLDOMDocument2_put_async(d, VARIANT_FALSE);
    hr = IXMLDOMDocument2_loadXML(d, s, &ok);
    printf("%-8s load %08lx", name, hr);
    IXMLDOMDocument2_get_xml(d, &out);
    for (p = out; p && *p; p++) if (*p == '\r' || *p == '\n') { *p = 0; break; }
    printf(" xml '%.45ls'", out ? out : L"");
    CoCreateInstance(&CLSID_Cache60, NULL, CLSCTX_INPROC_SERVER, &IID_Cache, (void **)&c);
    V_VT(&v) = VT_DISPATCH; V_DISPATCH(&v) = (IDispatch *)d;
    hr = IXMLDOMSchemaCollection_add(c, ns, v);
    IXMLDOMDocument2_get_documentElement(d, &e);
    el = E_FAIL;
    if (e)
    {
        IXMLDOMSchemaCollection_Release(c);
        CoCreateInstance(&CLSID_Cache60, NULL, CLSCTX_INPROC_SERVER, &IID_Cache, (void **)&c);
        V_DISPATCH(&v) = (IDispatch *)e;
        el = IXMLDOMSchemaCollection_add(c, ns, v);
    }
    printf(" add %08lx its element %08lx\n", hr, el);
}

int main(void)
{
    CoInitialize(NULL);
    try("none", L"", SCHEMA);
    try("version", L"<?xml version='1.0'?>", SCHEMA);
    try("utf-16", L"<?xml version='1.0' encoding='utf-16'?>", SCHEMA);
    try("UTF-16", L"<?xml version=\"1.0\" encoding=\"UTF-16\" ?>\r\n<!-- a note -->\r\n", SCHEMA);
    try("utf-8", L"<?xml version='1.0' encoding='utf-8'?>", SCHEMA);
    try("comment", L"<?xml version='1.0'?>\r\n<!-- a note -->\r\n", SCHEMA);
    return 0;
}
