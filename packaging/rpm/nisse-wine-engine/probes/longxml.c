/* SPDX-License-Identifier: LGPL-2.1-or-later */
/* longxml.c: read XML documents that do not fit into one piece of the reader's memory, in UTF-16 and in UTF-8 (N-927t).
 * iCUE's installer gives its look to the toolkit as 20 kB of UTF-16; Wine's reader took the first piece twice and the tags no longer matched.
 * x86_64-w64-mingw32-gcc -O2 -o longxml.exe longxml.c -lxmllite -lshlwapi -lole32 -luuid
 */
#define COBJMACROS
#define INITGUID
#include <windows.h>
#include <xmllite.h>
#include <shlwapi.h>
#include <stdio.h>

static WCHAR text[200000];

static void look( const char *name, UINT items, const WCHAR *word, UINT cp, BOOL mark )
{
    static char bytes[800000];
    UINT elements = 0, attributes = 0, chars = 0, line = 0, pos = 0, len, size = 0, i, value_len;
    IXmlReader *reader;
    XmlNodeType type;
    const WCHAR *value;
    IStream *stream;
    HRESULT hr;

    len = wsprintfW( text, L"<all>\r\n" );
    for (i = 0; i < items; i++) len += wsprintfW( text + len, L"\t<item number=\"%u\">%s</item>\r\n", i, word );
    len += wsprintfW( text + len, L"</all>" );
    if (cp == 1200)
    {
        if (mark) { bytes[0] = (char)0xff; bytes[1] = (char)0xfe; size = 2; }
        memcpy( bytes + size, text, len * 2 ); size += len * 2;
    }
    else size = WideCharToMultiByte( cp, 0, text, len, bytes, sizeof(bytes), NULL, NULL );

    stream = SHCreateMemStream( (BYTE *)bytes, size );
    CreateXmlReader( &IID_IXmlReader, (void **)&reader, NULL );
    if (cp == 1200 && !mark)
    {
        IXmlReaderInput *input;
        CreateXmlReaderInputWithEncodingName( (IUnknown *)stream, NULL, L"utf-16", FALSE, NULL, &input );
        IXmlReader_SetInput( reader, (IUnknown *)input ); IUnknown_Release( (IUnknown *)input );
    }
    else IXmlReader_SetInput( reader, (IUnknown *)stream );
    while ((hr = IXmlReader_Read( reader, &type )) == S_OK)
    {
        if (type == XmlNodeType_Element)
        {
            elements++;
            for (hr = IXmlReader_MoveToFirstAttribute( reader ); hr == S_OK; hr = IXmlReader_MoveToNextAttribute( reader )) attributes++;
        }
        else if (type == XmlNodeType_Text) { IXmlReader_GetValue( reader, &value, &value_len ); if (value_len == lstrlenW( word ) && !memcmp( value, word, value_len * 2 )) chars += value_len; }
        IXmlReader_GetLineNumber( reader, &line ); IXmlReader_GetLinePosition( reader, &pos );
    }
    printf( "%s: %#lx, %u elements, %u attributes, %u right characters, line %u, %u\n", name, (long)hr, elements, attributes, chars, line, pos );
    IXmlReader_Release( reader ); IStream_Release( stream );
}

int main(void)
{
    setvbuf( stdout, NULL, _IONBF, 0 );
    CoInitialize( NULL );
    look( "utf-16, short", 10, L"word", 1200, TRUE );
    look( "utf-16, long", 400, L"word", 1200, TRUE );
    look( "utf-16, very long", 3000, L"word", 1200, TRUE );
    look( "utf-16 without a mark, long", 400, L"word", 1200, FALSE );
    look( "utf-8, long", 400, L"word", CP_UTF8, FALSE );
    look( "utf-8, two bytes each", 1000, L"\x00e9\x00e8\x00ea\x00e9\x00e8", CP_UTF8, FALSE );
    look( "utf-8, three bytes each", 1000, L"\x4e00\x4e8c\x4e09\x56db", CP_UTF8, FALSE );
    look( "utf-8, four bytes each", 1000, L"\xd83d\xde00\xd83d\xde01\xd83d\xde02", CP_UTF8, FALSE );
    return 0;
}
