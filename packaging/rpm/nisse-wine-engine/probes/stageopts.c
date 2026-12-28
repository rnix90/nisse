/* SPDX-License-Identifier: GPL-2.0-or-later
 * Windows.Management.Deployment.StagePackageOptions (N-927l): Office's installer makes one, and crashed when there was none.
 * Runs on Windows and on Wine; the answers of Windows 11 are what the patch is written to. Nothing is installed. */
#define COBJMACROS
#include <stdio.h>
#include <windows.h>
#include <roapi.h>
#include <winstring.h>
typedef HRESULT (WINAPI *GETB)(void *, BYTE *); typedef HRESULT (WINAPI *PUTB)(void *, BYTE);
typedef HRESULT (WINAPI *GETI)(void *, int *); typedef HRESULT (WINAPI *PUTI)(void *, int); typedef HRESULT (WINAPI *GETP)(void *, void **);
static const IID IID_Stage = {0x0b110c9c,0xb95d,0x4c56,{0xbd,0x36,0x6d,0x65,0x68,0x00,0xd0,0x6b}};
static const IID IID_Pm9 = {0x1aa79035,0xcc71,0x4b2e,{0x80,0xa6,0xc7,0x04,0x1d,0x85,0x79,0xa7}};
#define M(o, i, t) ((t)(*(void ***)(o))[i])
static HRESULT make(const WCHAR *name, IInspectable **o) { HSTRING s; HRESULT hr; *o = NULL; WindowsCreateString(name, wcslen(name), &s); hr = RoActivateInstance(s, o); WindowsDeleteString(s); return hr; }
int main(void)
{
    static const char *bools[] = {"DeveloperMode","ForceUpdateFromAnyVersion","InstallAllResources","RequiredContentGroupOnly","StageInPlace","AllowUnsigned"};
    static const struct { int i; const char *n; } objs[] = {{6,"DependencyPackageUris"},{7,"TargetVolume"},{9,"OptionalPackageFamilyNames"},{10,"OptionalPackageUris"},{11,"RelatedPackageUris"},{12,"ExternalLocationUri"}};
    IInspectable *o, *pm; void *st = NULL, *p; HRESULT hr; BYTE b; int i, n; HSTRING s; 
    RoInitialize(RO_INIT_MULTITHREADED);
    printf("options %08lx\n", hr = make(L"Windows.Management.Deployment.StagePackageOptions", &o)); if (FAILED(hr)) return 1;
    IUnknown_QueryInterface((IUnknown *)o, &IID_Stage, &st); printf("interface %d\n", !!st); if (!st) return 1;
    if (o->lpVtbl->GetRuntimeClassName(o, &s) == S_OK) printf("name %ls\n", WindowsGetStringRawBuffer(s, NULL));
    for (i = 0; i < 6; i++) { p = (void *)1; hr = M(st, objs[i].i, GETP)(st, &p); printf("%-28s %08lx %s\n", objs[i].n, hr, p == (void *)1 ? "untouched" : p ? "object" : "null"); }
    n = 77; hr = M(st, 14, GETI)(st, &n); printf("%-28s %08lx %d\n", "StubPackageOption", hr, n);
    hr = M(st, 15, PUTI)(st, 2); n = 77; M(st, 14, GETI)(st, &n); printf("%-28s %08lx %d\n", "  set to 2", hr, n);
    hr = M(st, 15, PUTI)(st, 9); n = 77; M(st, 14, GETI)(st, &n); printf("%-28s %08lx %d\n", "  set to 9", hr, n);
    for (i = 0; i < 6; i++) { b = 77; hr = M(st, 16 + 2 * i, GETB)(st, &b); printf("%-28s %08lx %d", bools[i], hr, b); hr = M(st, 17 + 2 * i, PUTB)(st, 1); b = 77; M(st, 16 + 2 * i, GETB)(st, &b); printf(" set %08lx %d\n", hr, b); }
    printf("manager %08lx", make(L"Windows.Management.Deployment.PackageManager", &pm)); p = NULL; if (pm) IUnknown_QueryInterface((IUnknown *)pm, &IID_Pm9, &p); printf(" version 9 %d\n", !!p);
    return 0;
}
