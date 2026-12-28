/* SPDX-License-Identifier: GPL-2.0-or-later
 * ms:string-compare() in a selectNodes() of MSXML (N-927l): Office's App-V looks for a folder in its list that way.
 * Runs on Windows and on Wine; the answers of Windows 11 are what the patch is written to. */
#define COBJMACROS
#include <stdio.h>
#include <windows.h>
#include <ole2.h>
#include <msxml6.h>
#include <initguid.h>
DEFINE_GUID(CLSID_Doc60, 0x88d96a05,0xf192,0x11d4,0xa6,0x5f,0x00,0x40,0x96,0x32,0x51,0xe5);
DEFINE_GUID(CLSID_Doc30, 0xf5078f32,0xc551,0x11d3,0x89,0xb9,0x00,0x00,0xf8,0x1f,0xe2,0x21);
DEFINE_GUID(IID_Doc2, 0x2933bf95,0x7b36,0x11d2,0xb2,0x0e,0x00,0xc0,0x4f,0x98,0x3e,0x60);
static IXMLDOMDocument2 *d;
static void ask(const WCHAR *what)
{
    BSTR s; IXMLDOMNode *n = NULL; IXMLDOMNodeList *l = NULL; HRESULT hr; long len = -1; WCHAR q[600];
    /* a number is learned by asking which of these it is */
    static const WCHAR *is[] = { L"= 0", L"< 0", L"> 0" }; static const char *names[] = { "0", "less", "more" }; int i;
    { WCHAR w[100]; for (i = 0; what[i] && i < 99; i++) w[i] = what[i] < 128 ? what[i] : '~'; w[i] = 0; printf("%-62ls", w); }
    for (i = 0; i < 3; i++)
    {
        swprintf(q, 600, L"/r/a[%ls %ls]", what, is[i]); s = SysAllocString(q); l = NULL;
        hr = IXMLDOMDocument2_selectNodes(d, s, &l); SysFreeString(s);
        if (hr == S_OK) { hr = IXMLDOMNodeList_get_length(l, (LONG *)&len); IXMLDOMNodeList_Release(l); }
        if (hr != S_OK) { printf(" %08lx", hr); break; }
        if ((int)len > 0) { printf(" %s", names[i]); break; }
    }
    if (i == 3) printf(" none of them");
    puts(""); (void)n;
}
static void run(const char *name, const CLSID *c)
{
    static const WCHAR ns[] = L"xmlns:ms='urn:schemas-microsoft-com:xslt' xmlns:o='urn:other'"; VARIANT v; VARIANT_BOOL ok; BSTR p, x; HRESULT hr;
    printf("--- %s\n", name); if (FAILED(CoCreateInstance(c, NULL, CLSCTX_INPROC_SERVER, &IID_Doc2, (void **)&d))) { puts("not there"); return; }
    IXMLDOMDocument2_put_async(d, VARIANT_FALSE); x = SysAllocString(L"<r><a v='Root'>text</a></r>"); IXMLDOMDocument2_loadXML(d, x, &ok);
    p = SysAllocString(L"SelectionLanguage"); V_VT(&v) = VT_BSTR; V_BSTR(&v) = SysAllocString(L"XPath"); IXMLDOMDocument2_setProperty(d, p, v);
    p = SysAllocString(L"SelectionNamespaces"); V_BSTR(&v) = SysAllocString(ns); hr = IXMLDOMDocument2_setProperty(d, p, v); printf("namespaces %08lx\n", hr);
    ask(L"ms:string-compare('a', 'a')"); ask(L"ms:string-compare('a', 'b')"); ask(L"ms:string-compare('b', 'a')"); ask(L"ms:string-compare('a', 'A')"); ask(L"ms:string-compare('A', 'a')"); ask(L"ms:string-compare('A', 'b')"); ask(L"ms:string-compare('a', 'B')");
    ask(L"ms:string-compare('a', 'A', '')"); ask(L"ms:string-compare('a', 'A', 'en-US')"); ask(L"ms:string-compare('a', 'A', 'xx-nothing')");
    ask(L"ms:string-compare('a', 'A', '', 'i')"); ask(L"ms:string-compare('A', 'a', '', 'i')"); ask(L"ms:string-compare('a', 'B', '', 'i')"); ask(L"ms:string-compare('B', 'a', '', 'i')"); ask(L"ms:string-compare('a', 'A', 'en-US', 'i')");
    ask(L"ms:string-compare('a', 'A', '', 'u')"); ask(L"ms:string-compare('A', 'a', '', 'u')"); ask(L"ms:string-compare('a', 'B', '', 'u')"); ask(L"ms:string-compare('b', 'A', '', 'u')"); ask(L"ms:string-compare('a', 'A', '', 'iu')"); ask(L"ms:string-compare('a', 'A', '', 'ui')");
    ask(L"ms:string-compare('a', 'A', '', '')"); ask(L"ms:string-compare('a', 'A', '', 'x')"); ask(L"ms:string-compare('a', 'A', '', 'I')");
    ask(L"ms:string-compare(@v, 'ROOT', '', 'i')"); ask(L"ms:string-compare(@none, '', '', 'i')"); ask(L"ms:string-compare(@none, 'x', '', 'i')"); ask(L"ms:string-compare(., 'text')"); ask(L"ms:string-compare(1, '1')");
    ask(L"ms:string-compare('', '')"); ask(L"ms:string-compare('', 'a')"); ask(L"ms:string-compare('co-op', 'coop')"); ask(L"ms:string-compare('a b', 'ab')"); ask(L"ms:string-compare('a\\b', 'a-b')"); ask(L"ms:string-compare('\x00e4', 'a')"); ask(L"ms:string-compare('\x00e4', 'z')"); ask(L"ms:string-compare('\x00e4', 'z', 'sv-SE')"); ask(L"ms:string-compare('\x00c4', '\x00e4', '', 'i')");
    { static const WCHAR *lang[] = { L"en", L"en-GB", L"EN-us", L"de-DE", L"de", L"fr-FR", L"sv-SE", L"ja-JP", L"zh-CN", L" ", L"en_US" }; WCHAR t[100]; int i; for (i = 0; i < 11; i++) { swprintf(t, 100, L"ms:string-compare('a', 'B', '%ls')", lang[i]); ask(t); } }
    ask(L"ms:string-compare('a')"); ask(L"ms:string-compare('a','a','','i','x')"); ask(L"ms:nothing('a')"); ask(L"o:string-compare('a','a')"); ask(L"string-compare('a','a')");
}
int main(void) { CoInitialize(NULL); run("MSXML 6", &CLSID_Doc60); run("MSXML 3", &CLSID_Doc30); return 0; }
