/* SPDX-License-Identifier: LGPL-2.1-or-later */
#define COBJMACROS
#include <initguid.h>
#include <stdio.h>
#include <windows.h>
#include <shlobj.h>
static WCHAR win[MAX_PATH], tmp[MAX_PATH];
static void show(const char *what, IShellLinkW *sl)
{
    IShellLinkDataList *dl; IShellLinkA *a; WCHAR b[MAX_PATH], r[MAX_PATH], *p; char c[MAX_PATH] = "-", d[MAX_PATH] = "-"; HRESULT h0, h1, h2, h3, hf, hc; DWORD fl = 0; EXP_SZ_LINK *e = NULL; WIN32_FIND_DATAW fd;
    wcscpy(b, L"-"); wcscpy(r, L"-"); h0 = IShellLinkW_GetPath(sl, b, MAX_PATH, &fd, 0); h1 = IShellLinkW_GetPath(sl, r, MAX_PATH, NULL, SLGP_RAWPATH);
    IShellLinkW_QueryInterface(sl, &IID_IShellLinkA, (void **)&a); h2 = IShellLinkA_GetPath(a, c, MAX_PATH, NULL, 0); h3 = IShellLinkA_GetPath(a, d, MAX_PATH, NULL, SLGP_RAWPATH); IShellLinkA_Release(a);
    IShellLinkW_QueryInterface(sl, &IID_IShellLinkDataList, (void **)&dl); hf = IShellLinkDataList_GetFlags(dl, &fl); hc = IShellLinkDataList_CopyDataBlock(dl, EXP_SZ_LINK_SIG, (void **)&e); IShellLinkDataList_Release(dl);
    if (h0 == S_OK) CharLowerW(fd.cFileName); CharLowerW(b); if (!_wcsnicmp(r, win, wcslen(win))) CharLowerW(r);
    CharLowerA(c); CharLowerA(d);
    p = _wcsnicmp(b, win, wcslen(win)) ? b : b + wcslen(win);
    printf("IShellLinkW: %s: %08lx %s%ls find %ls | raw %08lx %ls | A %08lx %s raw %08lx %s | flags %lx exp %d | block %08lx", what, h0, p != b ? "WIN" : "", p, h0 == S_OK ? fd.cFileName : L"-", h1, r, h2, strlen(c) > 3 ? strrchr(c, '\\') : c, h3, d, hf, !!(fl & SLDF_HAS_EXP_SZ), hc);
    if (hc == S_OK) { printf(" size %lx sig %lx %s %ls", e->cbSize, e->dwSignature, e->szTarget, e->swzTarget); LocalFree(e); }
    printf("\n");
}
static void file(const char *what, IShellLinkW *sl)
{
    static int files; IPersistFile *pf; HANDLE h; static BYTE b[65536]; DWORD n = 0, i, f; IShellLinkW *l2;
    GetTempPathW(MAX_PATH, tmp); wsprintfW(tmp + wcslen(tmp), L"r5f%d.lnk", files++);
    IShellLinkW_QueryInterface(sl, &IID_IPersistFile, (void **)&pf); IPersistFile_Save(pf, tmp, FALSE); IPersistFile_Release(pf);
    for (i = 0; i < 50 && (h = CreateFileW(tmp, GENERIC_READ, FILE_SHARE_READ, 0, OPEN_EXISTING, 0, 0)) == INVALID_HANDLE_VALUE; i++) Sleep(100);
    CloseHandle(h); h = CreateFileW(tmp, GENERIC_READ, FILE_SHARE_READ, 0, OPEN_EXISTING, 0, 0); ReadFile(h, b, sizeof(b), &n, 0); CloseHandle(h); memcpy(&f, b + 20, 4);
    printf("IShellLinkW: %s: in the file: exp flag %d", what, !!(f & 0x200));
    for (i = 0x4c; i + 8 < n; i++) { DWORD sz, sig; memcpy(&sz, b + i, 4); memcpy(&sig, b + i + 4, 4); if (sig == 0xa0000001 && sz == 0x314) printf(", block %s %ls", b + i + 8, (WCHAR *)(b + i + 8 + 260)); }
    printf("\n"); CoCreateInstance(&CLSID_ShellLink, NULL, CLSCTX_INPROC_SERVER, &IID_IShellLinkW, (void **)&l2); IShellLinkW_SetPath(l2, L"%windir%\\old.txt");
    IShellLinkW_QueryInterface(l2, &IID_IPersistFile, (void **)&pf); { int k; for (k = 0; k < 50; k++) { WCHAR t[MAX_PATH]; if (IPersistFile_Load(pf, tmp, 0) == S_OK && IShellLinkW_GetPath(l2, t, MAX_PATH, NULL, 0) == S_OK) break; Sleep(100); } } IPersistFile_Release(pf); show(what, l2); IShellLinkW_Release(l2); DeleteFileW(tmp);
}
int main(void)
{
    IShellLinkW *sl; HRESULT hr; ITEMIDLIST *pidl; WCHAR w[MAX_PATH];
    setvbuf(stdout, NULL, _IONBF, 0); CoInitialize(NULL); GetWindowsDirectoryW(win, MAX_PATH);
    CoCreateInstance(&CLSID_ShellLink, NULL, CLSCTX_INPROC_SERVER, &IID_IShellLinkW, (void **)&sl);
    show("new", sl);
    hr = IShellLinkW_SetPath(sl, L"%windir%\\r5.txt"); printf("IShellLinkW: set %08lx\n", hr); show("variable", sl); file("variable", sl);
    hr = IShellLinkW_SetPath(sl, L"r5?.txt"); printf("IShellLinkW: set %08lx\n", hr); show("variable, then refused", sl);
    hr = IShellLinkW_SetPath(sl, L"%windir%\\r5?.txt"); printf("IShellLinkW: set %08lx\n", hr); show("variable, then refused variable", sl);
    hr = IShellLinkW_SetPath(sl, L"c:\\r5plain.txt"); printf("IShellLinkW: set %08lx\n", hr); show("then plain", sl); file("plain", sl);
    hr = IShellLinkW_SetPath(sl, L"%windir%\\r5.txt"); wcscpy(w, win); wcscat(w, L"\\system32"); SHParseDisplayName(w, NULL, &pidl, 0, NULL); hr = IShellLinkW_SetIDList(sl, pidl); printf("IShellLinkW: id list %08lx\n", hr); show("variable, then id list", sl);
    hr = IShellLinkW_SetPath(sl, L"%windir%\\r5.txt"); hr = IShellLinkW_SetPath(sl, L""); printf("IShellLinkW: set %08lx\n", hr); show("variable, then empty", sl);
    hr = IShellLinkW_SetPath(sl, L"\"%windir%\\r5 a.txt\""); printf("IShellLinkW: set %08lx\n", hr); show("quoted variable", sl);
    hr = IShellLinkW_SetPath(sl, L"\"%windir%\\r5.txt"); printf("IShellLinkW: set %08lx\n", hr); show("one quote", sl);
    hr = IShellLinkW_SetPath(sl, NULL); printf("IShellLinkW: set %08lx\n", hr); show("null", sl);
    return 0;
}
