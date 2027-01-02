/* SPDX-License-Identifier: LGPL-2.1-or-later */
/* Property descriptions by canonical name for the system properties a document program asks for */
#define COBJMACROS
#define INITGUID
#include <windows.h>
#include <objbase.h>
#include <propsys.h>
#include <propkey.h>
#include <propidl.h>
#include <stdio.h>
#include <wchar.h>

typedef HRESULT (WINAPI *t_getdescbyname)(LPCWSTR, REFIID, void **);

static const WCHAR *names[] = {
    L"System.Title", L"System.Subject", L"System.Author", L"System.Comment",
    L"System.Keywords", L"System.ApplicationName", L"System.Document.Template",
    L"System.Document.LastAuthor", L"System.Document.RevisionNumber",
    L"System.Document.TotalEditingTime", L"System.Document.DatePrinted",
    L"System.Document.DateCreated", L"System.Document.DateSaved",
    L"System.Document.PageCount", L"System.Document.WordCount",
    L"System.Document.CharacterCount", L"System.Document.Security",
    L"System.Thumbnail", L"System.ThumbnailStream", L"System.HighKeywords",
    L"System.LowKeywords", L"System.MediumKeywords", L"System.Size",
    L"System.DateModified", L"System.Rating", L"System.Music.Genre",
    L"System.Photo.ISOSpeed"
};

int main(void)
{
    HMODULE ps;
    t_getdescbyname p_getdescbyname;
    unsigned i;
    HRESULT hr;

    CoInitialize(NULL);
    ps = LoadLibraryA("propsys.dll");
    if (!ps) { printf("no propsys\n"); fflush(stdout); return 1; }
    p_getdescbyname = (t_getdescbyname)GetProcAddress(ps, "PSGetPropertyDescriptionByName");
    if (!p_getdescbyname) { printf("no PSGetPropertyDescriptionByName\n"); fflush(stdout); return 1; }

    for (i = 0; i < sizeof(names) / sizeof(names[0]); i++) {
        IPropertyDescription *d = NULL;
        LPWSTR canon = NULL;
        VARTYPE vt = 0;
        HRESULT h1, h2;

        hr = p_getdescbyname(names[i], &IID_IPropertyDescription, (void **)&d);
        if (FAILED(hr)) {
            printf("ByName: %ls hr=%08lx\n", names[i], (unsigned long)hr);
            fflush(stdout);
            continue;
        }
        h1 = IPropertyDescription_GetCanonicalName(d, &canon);
        h2 = IPropertyDescription_GetPropertyType(d, &vt);
        printf("ByName: %ls hr=%08lx canonical=%ls h1=%08lx vt=0x%04x h2=%08lx\n",
               names[i], (unsigned long)hr, h1 == S_OK ? canon : L"?",
               (unsigned long)h1, (unsigned)vt, (unsigned long)h2);
        fflush(stdout);
        if (canon) CoTaskMemFree(canon);
        IPropertyDescription_Release(d);
    }

    FreeLibrary(ps);
    CoUninitialize();
    return 0;
}
