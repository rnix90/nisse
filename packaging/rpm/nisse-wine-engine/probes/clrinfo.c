/* clrinfo.c: what the .NET hosting interfaces answer about a runtime, before and after it is started.
 * nisse's own probe; SPDX-License-Identifier: LGPL-2.1-or-later
 * x86_64-w64-mingw32-gcc clrinfo.c -o clrinfo.exe -lole32 -luuid (with metahost.h from Wine's build)
 * The answers of Windows are in clrinfo.windows. The analysis engine of Power BI Desktop asks IsLoadable and ends when that is not answered. */
#define COBJMACROS
#define INITGUID
#include <windows.h>
#include <stdio.h>
#include <metahost.h>

static void ask(ICLRRuntimeInfo *info, const char *when)
{
    BOOL loadable = 7, loaded = 7, started = 7; DWORD flags = 7, len; WCHAR file[MAX_PATH]; HRESULT hr;

    hr = ICLRRuntimeInfo_IsLoadable(info, &loadable); printf("%s: IsLoadable %08lx %d\n", when, hr, loadable);
    hr = ICLRRuntimeInfo_IsLoaded(info, GetCurrentProcess(), &loaded); printf("%s: IsLoaded %08lx %d\n", when, hr, loaded);
    hr = ICLRRuntimeInfo_IsStarted(info, &started, &flags); printf("%s: IsStarted %08lx %d %lx\n", when, hr, started, flags);
    flags = 7; len = MAX_PATH; file[0] = 'x'; file[1] = 0;
    hr = ICLRRuntimeInfo_GetDefaultStartupFlags(info, &flags, file, &len); printf("%s: GetDefaultStartupFlags %08lx %lx '%ls' %lu\n", when, hr, flags, file, len);
}

int main(void)
{
    ICLRMetaHost *meta; ICLRRuntimeInfo *info; ICLRRuntimeHost *host; HRESULT hr;
    HRESULT (WINAPI *create)(REFCLSID, REFIID, void **) = (void *)GetProcAddress(LoadLibraryA("mscoree.dll"), "CLRCreateInstance");

    hr = create(&CLSID_CLRMetaHost, &IID_ICLRMetaHost, (void **)&meta); printf("CLRCreateInstance %08lx\n", hr);
    hr = ICLRMetaHost_GetRuntime(meta, L"v4.0.30319", &IID_ICLRRuntimeInfo, (void **)&info); printf("GetRuntime %08lx\n", hr);
    if (FAILED(hr)) return 1;
    ask(info, "before");
    hr = ICLRRuntimeInfo_IsLoadable(info, NULL); printf("IsLoadable(NULL) %08lx\n", hr);
    hr = ICLRRuntimeInfo_SetDefaultStartupFlags(info, 0x2, NULL); printf("SetDefaultStartupFlags %08lx\n", hr);
    hr = ICLRRuntimeInfo_GetInterface(info, &CLSID_CLRRuntimeHost, &IID_ICLRRuntimeHost, (void **)&host); printf("GetInterface %08lx\n", hr);
    if (FAILED(hr)) return 1;
    ask(info, "host");
    hr = ICLRRuntimeHost_Start(host); printf("Start %08lx\n", hr);
    ask(info, "started");
    hr = ICLRRuntimeHost_Start(host); printf("Start again %08lx\n", hr);
    fflush(stdout);
    return 0;
}
