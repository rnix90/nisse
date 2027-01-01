// SPDX-License-Identifier: LGPL-2.1-or-later
// xmlrefs.c: white space written as a character reference stays what it is, written plainly in an attribute it becomes a space (XML 1.0, 3.3.3), as xmllite reads it. N-927t: a tab in a XAML text.
// Build: x86_64-w64-mingw32-gcc -static xmlrefs.c -o xmlrefs.exe -lxmllite -lshlwapi -lole32 -luuid
#define COBJMACROS
#include <initguid.h>
#include <windows.h>
#include <xmllite.h>
#include <shlwapi.h>
#include <stdio.h>
DEFINE_GUID(my_reader, 0x7279fc81, 0x709d, 0x4095, 0xb6, 0x3d, 0x69, 0xfe, 0x4b, 0x0d, 0x90, 0x30);
static void show(const WCHAR *s) { for (; *s; s++) printf(*s > 32 && *s < 127 ? "%c" : "<%x>", *s); }
static void read(const char *xml)
{
    IXmlReader *r; XmlNodeType type; HRESULT hr; const WCHAR *v; IStream *in = SHCreateMemStream((const BYTE *)xml, strlen(xml));
    CreateXmlReader(&my_reader, (void **)&r, NULL); IXmlReader_SetInput(r, (IUnknown *)in);
    printf("case\n"); while ((hr = IXmlReader_Read(r, &type)) == S_OK) {
        IXmlReader_GetValue(r, &v, NULL); printf("  type %d value ", type); show(v); printf("\n");
        if (type == XmlNodeType_Element) { HRESULT h2; for (h2 = IXmlReader_MoveToFirstAttribute(r); h2 == S_OK; h2 = IXmlReader_MoveToNextAttribute(r)) { IXmlReader_GetValue(r, &v, NULL); printf("  attribute "); show(v); printf("\n"); } }
    }
    printf("  end %08lx\n", hr); IXmlReader_Release(r); IStream_Release(in);
}
int main(void)
{
    read("<a b='x&#9;y'/>"); read("<a b='x&#xA;y&#xD;&#x20;z'/>"); read("<a b='x\ty\nz\r\nw'/>"); read("<a b='&#9;&#10;'/>"); read("<a>x&#9;y</a>"); read("<a>x&#xA;y&#xD;z</a>"); read("<a>&#9;</a>"); read("<a> &#10; </a>"); read("<a>x\ty\r\nz</a>"); read("<a b='&#65;&#x42;&#x20AC;'>&#65;</a>"); read("<a b='x&#0;'/>"); read("<a b='x&#x1;'/>"); read("<a b='&#x1F600;'/>"); read("<a>&#x1F600;</a>"); read("<a b='&#xFFFF;'/>"); read("<a b='&#x110000;'/>"); read("<a b='&#xD800;'/>");
    return 0;
}
