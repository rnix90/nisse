/* SPDX-License-Identifier: LGPL-2.1-or-later */
/* xmlclassic.c: what the classic XML document (MSXML 6) does in cases Windows.Data.Xml.Dom builds on (N-927t): what it refuses, what stays after a
 * load that failed, line ends between the top nodes, names with a prefix, IDs, copies from other documents.
 * x86_64-w64-mingw32-gcc -O2 -o xmlclassic.exe xmlclassic.c -lole32 -loleaut32 -luuid
 */
#define COBJMACROS
#include <initguid.h>
#include <windows.h>
#include <msxml2.h>
#include <stdio.h>

DEFINE_GUID( dom60, 0x88d96a05, 0xf192, 0x11d4, 0xa6, 0x5f, 0x00, 0x40, 0x96, 0x32, 0x51, 0xe5 );
DEFINE_GUID( doc2, 0x2933bf95, 0x7b36, 0x11d2, 0xb2, 0x0e, 0x00, 0xc0, 0x4f, 0x98, 0x3e, 0x60 );

static void show( const WCHAR *s )
{
    if (!s) { printf( "(none)" ); return; }
    for (putchar( '\'' ); *s; s++) if (*s == '\n') printf( "\\n" ); else if (*s == '\r') printf( "\\r" ); else if (*s < 32 || *s > 126) printf( "\\x%04x", *s ); else putchar( *s );
    putchar( '\'' );
}
static void xml( void *node ) { BSTR s = NULL; HRESULT hr = node ? IXMLDOMNode_get_xml( (IXMLDOMNode *)node, &s ) : 1; if (hr) printf( "%08lx ", (long)hr ); show( s ); SysFreeString( s ); }
static IXMLDOMDocument2 *fresh( BOOL space )
{
    IXMLDOMDocument2 *doc; VARIANT v; BSTR name = SysAllocString( L"ProhibitDTD" );
    CoCreateInstance( &dom60, NULL, CLSCTX_INPROC_SERVER, &doc2, (void **)&doc ); IXMLDOMDocument2_put_async( doc, VARIANT_FALSE ); IXMLDOMDocument2_put_preserveWhiteSpace( doc, space ? VARIANT_TRUE : VARIANT_FALSE );
    IXMLDOMDocument2_put_validateOnParse( doc, VARIANT_FALSE ); V_VT( &v ) = VT_BOOL; V_BOOL( &v ) = VARIANT_FALSE; IXMLDOMDocument2_setProperty( doc, name, v ); SysFreeString( name ); return doc;
}
static HRESULT load( IXMLDOMDocument2 *doc, const WCHAR *text, LONG *code )
{
    VARIANT_BOOL ok; BSTR s = SysAllocString( text ); IXMLDOMParseError *e; HRESULT hr = IXMLDOMDocument2_loadXML( doc, s, &ok ); SysFreeString( s );
    *code = 0; IXMLDOMDocument2_get_parseError( doc, &e ); IXMLDOMParseError_get_errorCode( e, code ); IXMLDOMParseError_Release( e ); return hr;
}

int main(void)
{
    static const WCHAR *texts[] = { L"", L" ", L"<a>", L"<a></b>", L"text", L"<a/><b/>", L"<a/>text", L"<a b=1/>", L"<a>&what;</a>", L"<a>\x1</a>", L"<p:a/>", L"\xfeff<a/>", L" <a/>", L"<a  b = 'x\ty\nz'  />", L"<a b='&#10;'/>", L"<a>x\ny</a>",
        L"<?xml version='1.0'?>\n<!--c-->\n<a/>\n<!--d-->", L"<a b='1' b='2'/>", L"<a><!-- a--b --></a>", L"<a>]]></a>", L"<a b='<'/>" };
    IXMLDOMDocument2 *doc, *other; IXMLDOMNodeList *list; IXMLDOMNode *node; IXMLDOMElement *root, *from; LONG code, n; HRESULT hr; int i, space; BSTR s; VARIANT v;
    static const WCHAR *tags[] = { L"k", L"*", L"p:k", L"zz", L"", L"p:*" };

    setvbuf( stdout, NULL, _IONBF, 0 ); CoInitialize( NULL );
    for (space = 0; space < 2; space++) for (i = 0; i < ARRAYSIZE(texts); i++)
    {
        doc = fresh( space ); load( doc, L"<old/>", &code ); hr = load( doc, texts[i], &code );
        printf( "%s ", space ? "keep space" : "plain" ); show( texts[i] ); printf( ": %lx %08lx ", (long)hr, (long)code ); xml( doc ); printf( "\n" ); IXMLDOMDocument2_Release( doc );
    }
    doc = fresh( FALSE ); load( doc, L"<r xmlns:p='urn:p'><k n='1'/><k n='2'><k n='3'/></k><p:k n='4'/><j/></r>", &code ); IXMLDOMDocument2_get_documentElement( doc, &root );
    for (i = 0; i < ARRAYSIZE(tags); i++) { n = -1; s = SysAllocString( tags[i] ); list = NULL; hr = IXMLDOMDocument2_getElementsByTagName( doc, s, &list ); if (list) IXMLDOMNodeList_get_length( list, &n ); printf( "by name " ); show( tags[i] ); printf( " %08lx %ld", (long)hr, n ); n = -1; list = NULL; hr = IXMLDOMElement_getElementsByTagName( root, s, &list ); if (list) IXMLDOMNodeList_get_length( list, &n ); printf( ", below the root %08lx %ld\n", (long)hr, n ); SysFreeString( s ); }
    IXMLDOMElement_cloneNode( root, VARIANT_FALSE, &node ); printf( "clone: " ); xml( node ); printf( "\n" );
    hr = IXMLDOMElement_normalize( root ); printf( "normalize %08lx\n", (long)hr );
    other = fresh( FALSE ); load( other, L"<o><t/></o>", &code ); IXMLDOMDocument2_get_documentElement( other, &from ); hr = IXMLDOMElement_appendChild( root, (IXMLDOMNode *)from, &node ); printf( "a stranger %08lx ", (long)hr ); xml( root ); printf( "\n" );
    V_VT( &v ) = VT_BSTR; V_BSTR( &v ) = SysAllocString( L"a\nb" ); s = SysAllocString( L"x" ); IXMLDOMElement_setAttribute( root, s, v ); printf( "line end in an attribute: " ); xml( root ); printf( "\n" );
    hr = load( doc, L"<!DOCTYPE a [<!ELEMENT a (b*)><!ELEMENT b (#PCDATA)><!ATTLIST b id ID #IMPLIED more CDATA 'given'><!ENTITY e 'x'>]><a><b id='q'>&e;</b><b id='w'/></a>", &code ); printf( "with a dtd %lx %08lx ", (long)hr, (long)code ); xml( doc ); printf( "\n" );
    SysFreeString( s ); s = SysAllocString( L"w" ); node = NULL; hr = IXMLDOMDocument2_nodeFromID( doc, s, &node ); printf( "by id %08lx ", (long)hr ); xml( node ); printf( "\n" );
    V_VT( &v ) = VT_BOOL; V_BOOL( &v ) = VARIANT_TRUE; SysFreeString( s ); s = SysAllocString( L"ProhibitDTD" ); IXMLDOMDocument2_setProperty( doc, s, v ); hr = load( doc, L"<!DOCTYPE a><a/>", &code ); printf( "a dtd that is not allowed %lx %08lx\n", (long)hr, (long)code );
    return 0;
}
