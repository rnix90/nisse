/* SPDX-License-Identifier: LGPL-2.1-or-later */
#define COBJMACROS
#define INITGUID
#include <stdio.h>
#include <windows.h>
#include <ole2.h>
#include <richedit.h>
#include <richole.h>
#include <tom.h>

static const GUID my_iid_text_document = {0x8cc497c0, 0xa1df, 0x11ce, {0x80, 0x98, 0x00, 0xaa, 0x00, 0x47, 0xbe, 0x5d}};

static HWND make_edit(IRichEditOle **reole, ITextDocument **doc)
{
    HWND w;
    LoadLibraryA("riched20.dll");
    w = CreateWindowExW(0, L"RichEdit20W", L"", ES_MULTILINE | WS_POPUP,
                        0, 0, 200, 100, NULL, NULL, GetModuleHandleW(NULL), NULL);
    SendMessageW(w, EM_GETOLEINTERFACE, 0, (LPARAM)reole);
    (*reole)->lpVtbl->QueryInterface(*reole, &my_iid_text_document, (void **)doc);
    return w;
}

static void write_bytes(const void *data, DWORD size)
{
    HANDLE h = CreateFileA("r5probe.txt", GENERIC_WRITE, 0, NULL, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, NULL);
    DWORD written;
    WriteFile(h, data, size, &written, NULL);
    CloseHandle(h);
}

static void open_show(const char *label, const void *data, DWORD size, LONG flags, LONG cp)
{
    IRichEditOle *reole = NULL;
    ITextDocument *doc = NULL;
    WCHAR buf[64] = {0};
    VARIANT v;
    HRESULT hr;
    LRESULT n;
    DWORD i;
    HWND w;

    write_bytes(data, size);
    w = make_edit(&reole, &doc);
    VariantInit(&v);
    V_VT(&v) = VT_BSTR;
    V_BSTR(&v) = SysAllocString(L"r5probe.txt");
    hr = ITextDocument_Open(doc, &v, flags, cp);
    n = SendMessageW(w, WM_GETTEXT, 64, (LPARAM)buf);
    printf("%s: hr=0x%lx text=", label, hr);
    for (i = 0; i < (DWORD)n; i++) printf("%04x ", buf[i]);
    printf("\n");
    VariantClear(&v);
    ITextDocument_Release(doc);
    reole->lpVtbl->Release(reole);
    DestroyWindow(w);
    DeleteFileA("r5probe.txt");
}

static void probe_share(const char *label, LONG flags)
{
    IRichEditOle *reole = NULL;
    ITextDocument *doc = NULL;
    VARIANT v;
    HANDLE h;
    HWND w;

    write_bytes("abc", 3);
    w = make_edit(&reole, &doc);
    VariantInit(&v);
    V_VT(&v) = VT_BSTR;
    V_BSTR(&v) = SysAllocString(L"r5probe.txt");
    ITextDocument_Open(doc, &v, flags, CP_ACP);

    h = CreateFileA("r5probe.txt", GENERIC_READ, 0, NULL, OPEN_EXISTING, 0, NULL);
    printf("%s: R share0 %s", label, h == INVALID_HANDLE_VALUE ? "fail" : "ok");
    if (h != INVALID_HANDLE_VALUE) CloseHandle(h);

    h = CreateFileA("r5probe.txt", GENERIC_READ | GENERIC_WRITE, FILE_SHARE_READ | FILE_SHARE_WRITE, NULL, OPEN_EXISTING, 0, NULL);
    printf(" | RW shareRW %s", h == INVALID_HANDLE_VALUE ? "fail" : "ok");
    if (h != INVALID_HANDLE_VALUE) CloseHandle(h);

    h = CreateFileA("r5probe.txt", GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE, NULL, OPEN_EXISTING, 0, NULL);
    printf(" | R shareRW %s\n", h == INVALID_HANDLE_VALUE ? "fail" : "ok");
    if (h != INVALID_HANDLE_VALUE) CloseHandle(h);

    VariantClear(&v);
    ITextDocument_Release(doc);
    reole->lpVtbl->Release(reole);
    DestroyWindow(w);
    DeleteFileA("r5probe.txt");
}

static void twice(const char *label, LONG flags, LONG again)
{
    IRichEditOle *reole = NULL;
    ITextDocument *doc = NULL;
    VARIANT v;
    HRESULT a, b;
    HWND w;

    write_bytes("abc", 3);
    w = make_edit(&reole, &doc);
    V_VT(&v) = VT_BSTR;
    V_BSTR(&v) = SysAllocString(L"r5probe.txt");
    a = ITextDocument_Open(doc, &v, flags, CP_ACP);
    b = ITextDocument_Open(doc, &v, again, CP_ACP);
    printf("%s: first %08lx, again %08lx\n", label, a, b);
    VariantClear(&v);
    ITextDocument_Release(doc);
    reole->lpVtbl->Release(reole);
    DestroyWindow(w);
    DeleteFileA("r5probe.txt");
}

static void read_only(const char *label, LONG flags)
{
    IRichEditOle *reole = NULL;
    ITextDocument *doc = NULL;
    WCHAR buf[16] = {0};
    VARIANT v;
    HRESULT hr;
    HWND w;

    write_bytes("abc", 3);
    SetFileAttributesA("r5probe.txt", FILE_ATTRIBUTE_READONLY);
    w = make_edit(&reole, &doc);
    V_VT(&v) = VT_BSTR;
    V_BSTR(&v) = SysAllocString(L"r5probe.txt");
    hr = ITextDocument_Open(doc, &v, flags, CP_ACP);
    SendMessageW(w, WM_GETTEXT, 16, (LPARAM)buf);
    printf("%s: %08lx text %ls\n", label, hr, buf);
    VariantClear(&v);
    ITextDocument_Release(doc);
    reole->lpVtbl->Release(reole);
    DestroyWindow(w);
    SetFileAttributesA("r5probe.txt", FILE_ATTRIBUTE_NORMAL);
    DeleteFileA("r5probe.txt");
}

int main(void)
{
    LONG f;
    char name[64];
    setvbuf(stdout, NULL, _IONBF, 0);
    CoInitialize(NULL);
    open_show("ITextDocument_Open: text", "a\r\nb", 4, tomText, CP_ACP);
    open_show("ITextDocument_Open: utf-8", "\xc3\xa9", 2, tomText, CP_UTF8);
    open_show("ITextDocument_Open: utf-8 mark, 1252", "\xef\xbb\xbf\xc3\xa9", 5, tomText, 1252);
    open_show("ITextDocument_Open: utf-16", L"ab", 4, tomText, 1200);
    open_show("ITextDocument_Open: utf-16 mark", L"\xfeff" L"ab", 6, tomText, 1200);
    open_show("ITextDocument_Open: utf-16 mark, no code page", L"\xfeff" L"ab", 6, tomText, CP_ACP);
    open_show("ITextDocument_Open: rtf", "{\\rtf1 abc}", 11, tomRTF, CP_ACP);
    open_show("ITextDocument_Open: rtf, format not given", "{\\rtf1 abc}", 11, 0, CP_ACP);
    open_show("ITextDocument_Open: rtf as text", "{\\rtf1 abc}", 11, tomText, CP_ACP);
    open_show("ITextDocument_Open: text as rtf", "abc", 3, tomRTF, CP_ACP);
    open_show("ITextDocument_Open: empty as rtf", "", 0, tomRTF, CP_ACP);
    open_show("ITextDocument_Open: ansi rtf head, none", "{\\rtf abc}", 10, 0, CP_ACP);
    open_show("ITextDocument_Open: {\\rt none", "{\\rt abc}", 9, 0, CP_ACP);
    open_show("ITextDocument_Open: {\\urtf none", "{\\urtf1 abc}", 12, 0, CP_ACP);
    open_show("ITextDocument_Open: space rtf none", " {\\rtf1 abc}", 12, 0, CP_ACP);
    open_show("ITextDocument_Open: utf16 mark rtf none", L"\xfeff{\\rtf1 abc}", 24, 0, CP_ACP);
    open_show("ITextDocument_Open: utf8 mark rtf none", "\xef\xbb\xbf{\\rtf1 abc}", 14, 0, CP_ACP);
    open_show("ITextDocument_Open: utf16 mark odd", "\xff\xfe" "a\0b\0c", 7, tomText, CP_ACP);
    open_show("ITextDocument_Open: utf16 mark, utf8", L"\xfeff" L"ab", 6, tomText, CP_UTF8);
    open_show("ITextDocument_Open: be mark", "\xfe\xff\0a\0b", 6, tomText, CP_ACP);
    open_show("ITextDocument_Open: utf8 mark, 1200", "\xef\xbb\xbf" "abc", 6, tomText, 1200);
    open_show("ITextDocument_Open: utf16 no mark acp", L"ab", 4, tomText, CP_ACP);
    open_show("ITextDocument_Open: mark only", "\xff\xfe", 2, tomText, CP_ACP);
    open_show("ITextDocument_Open: bad code page", "abc", 3, tomText, 12345);
    for (f = 0; f < 0x100; f += 0x10)
    {
        sprintf(name, "ITextDocument_Open: flags %02lx", f);
        open_show(name, "abc", 3, f | tomText, CP_ACP);
    }
    probe_share("ITextDocument_Open: shared", tomText);
    probe_share("ITextDocument_Open: deny read", tomText | tomShareDenyRead);
    probe_share("ITextDocument_Open: deny write", tomText | tomShareDenyWrite);
    twice("ITextDocument_Open: twice", tomText, tomText);
    twice("ITextDocument_Open: twice, deny write", tomText | tomShareDenyWrite, tomText | tomShareDenyWrite);
    twice("ITextDocument_Open: twice, deny both, then shared", tomText | tomShareDenyRead | tomShareDenyWrite, tomText);
    read_only("ITextDocument_Open: read-only file", tomText);
    read_only("ITextDocument_Open: read-only file, tomReadOnly", tomText | tomReadOnly);
    CoUninitialize();
    return 0;
}
