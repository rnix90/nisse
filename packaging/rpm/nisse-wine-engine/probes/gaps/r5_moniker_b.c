/* SPDX-License-Identifier: LGPL-2.1-or-later */

#define COBJMACROS
#define INITGUID
#include <stdio.h>
#include <windows.h>
#include <initguid.h>
#include <ole2.h>
#include <moniker.h>

static IBindCtx *bc;
/* class IDs as listed in the Microsoft docs for these monikers */
static const GUID clsid_file = {0x00000303, 0, 0, {0xC0, 0, 0, 0, 0, 0, 0, 0x46}};
static const GUID clsid_comp = {0x00000309, 0, 0, {0xC0, 0, 0, 0, 0, 0, 0, 0x46}};

/* print the display name of a moniker, or "none" */
static void show_name(const char *label, IMoniker *m)
{
    LPOLESTR s = NULL;
    HRESULT hr;

    if (!m)
    {
        printf("%s name=none\n", label);
        return;
    }
    hr = IMoniker_GetDisplayName(m, bc, NULL, &s);
    if (FAILED(hr))
    {
        printf("%s name=error %08lx\n", label, hr);
        return;
    }
    printf("%s name=%ls\n", label, s);
    CoTaskMemFree(s);
}

int main(void)
{
    static const WCHAR *names[] = {
        L"r5_no_such_dir\\r5_file.txt",
        L"C:\\r5_no_such_dir\\r5_file.txt",
        L".\\r5_no_such_file.txt",
        L"C:\\",
        L"\\r5_no_such_dir",
    };
    static const char *labels[] = {
        "relative-missing-folder",
        "drive-missing-folder",
        "dot-missing-file",
        "drive-root-directory",
        "leading-backslash",
    };
    IMoniker *m, *p, *item1, *item2, *fa, *fb, *cls, *anti, *comp, *prefix;
    IUnknown *unk;
    ULONG eaten;
    HRESULT hr;
    unsigned int i;

    setvbuf(stdout, NULL, _IONBF, 0);
    CoInitialize(NULL);
    CreateBindCtx(0, &bc);

    for (i = 0; i < sizeof(names) / sizeof(names[0]); i++)
    {
        eaten = 0xdeadbeef;
        m = NULL;
        hr = MkParseDisplayName(bc, names[i], &eaten, &m);
        printf("MkParseDisplayName: %s hr=%08lx eaten=%lu\n", labels[i], hr, eaten);
        if (m)
        {
            show_name("MkParseDisplayName:   ", m);
            IMoniker_Release(m);
        }
    }

    /* MonikerCommonPrefixWith with NULL arguments */
    prefix = (void *)0xdeadbeef;
    hr = MonikerCommonPrefixWith(NULL, NULL, &prefix);
    printf("MonikerCommonPrefixWith: null-null hr=%08lx out=%s\n", hr, prefix ? "set" : "null");

    CreateItemMoniker(L"!", L"r5item", &item1);
    CreateItemMoniker(L"!", L"r5item", &item2);
    prefix = NULL;
    hr = MonikerCommonPrefixWith(item1, item2, &prefix);
    printf("MonikerCommonPrefixWith: same-item hr=%08lx\n", hr);
    show_name("MonikerCommonPrefixWith: same-item", prefix);
    if (prefix) IMoniker_Release(prefix);

    CreateFileMoniker(L"C:\\r5_dir_a\\one.txt", &fa);
    CreateFileMoniker(L"C:\\r5_dir_a\\two.txt", &fb);
    prefix = NULL;
    hr = MonikerCommonPrefixWith(fa, fb, &prefix);
    printf("MonikerCommonPrefixWith: file-pair hr=%08lx\n", hr);
    show_name("MonikerCommonPrefixWith: file-pair", prefix);
    if (prefix) IMoniker_Release(prefix);

    /* IMoniker::Enum with a NULL output pointer */
    CreateFileMoniker(L"C:\\r5_enum.txt", &m);
    hr = IMoniker_Enum(m, FALSE, NULL);
    printf("IMoniker::Enum: file-null hr=%08lx\n", hr);
    IMoniker_Release(m);

    IMoniker_Enum(item1, FALSE, NULL);
    hr = IMoniker_Enum(item1, FALSE, NULL);
    printf("IMoniker::Enum: item-null hr=%08lx\n", hr);

    CreateClassMoniker(&clsid_file, &cls);
    hr = IMoniker_Enum(cls, FALSE, NULL);
    printf("IMoniker::Enum: class-null hr=%08lx\n", hr);
    IMoniker_Release(cls);

    CreateAntiMoniker(&anti);
    hr = IMoniker_Enum(anti, FALSE, NULL);
    printf("IMoniker::Enum: anti-null hr=%08lx\n", hr);
    IMoniker_Release(anti);

    /* IPersist from the moniker classes */
    CreateFileMoniker(L"C:\\r5_qi.txt", &m);
    unk = NULL;
    hr = IMoniker_QueryInterface(m, &IID_IPersist, (void **)&unk);
    printf("IMoniker::QueryInterface: file IPersist hr=%08lx\n", hr);
    if (unk) IUnknown_Release(unk);
    IMoniker_Release(m);

    CreateClassMoniker(&clsid_file, &cls);
    unk = NULL;
    hr = IMoniker_QueryInterface(cls, &IID_IPersist, (void **)&unk);
    printf("IMoniker::QueryInterface: class IPersist hr=%08lx\n", hr);
    if (unk) IUnknown_Release(unk);
    IMoniker_Release(cls);

    /* composite made by ComposeWith, and QueryInterface on its own class ID */
    hr = IMoniker_ComposeWith(item1, item2, FALSE, &comp);
    printf("IMoniker::ComposeWith: hr=%08lx\n", hr);
    if (SUCCEEDED(hr))
    {
        unk = NULL;
        hr = IMoniker_QueryInterface(comp, &clsid_comp, (void **)&unk);
        printf("IMoniker::QueryInterface: composite CLSID hr=%08lx\n", hr);
        if (SUCCEEDED(hr) && unk)
        {
            printf("IMoniker::QueryInterface: composite CLSID same=%d\n", unk == (IUnknown *)comp);
            IUnknown_Release(unk);
        }
        unk = NULL;
        hr = IMoniker_QueryInterface(comp, &IID_IPersist, (void **)&unk);
        printf("IMoniker::QueryInterface: composite IPersist hr=%08lx\n", hr);
        if (unk) IUnknown_Release(unk);
        IMoniker_Release(comp);
    }

    IMoniker_Release(item1);
    IMoniker_Release(item2);
    IMoniker_Release(fa);
    IMoniker_Release(fb);
    IBindCtx_Release(bc);
    CoUninitialize();
    return 0;
}
