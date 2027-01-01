// SPDX-License-Identifier: MIT
// makexbf.exe LIBRARY FROM.xaml TO.xbf [FROM TO ...]: has the toolkit turn its looks into the form it reads fast.
#include <windows.h>
#include <stdio.h>
typedef HRESULT(WINAPI *MAKE)(const BYTE *, UINT32, BYTE **, UINT32 *, UINT32 *, UINT32 *);
int wmain(int argc, wchar_t **argv)
{
    HMODULE lib = argc > 3 ? LoadLibraryExW(argv[1], nullptr, LOAD_WITH_ALTERED_SEARCH_PATH) : nullptr; MAKE make = lib ? (MAKE)GetProcAddress(lib, "NisseMakeXbf") : nullptr;
    if (!make) { printf("no library: %lu\n", GetLastError()); return 1; }
    CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED); int bad = 0;
    for (int i = 2; i + 1 < argc; i += 2) {
        FILE *f = _wfopen(argv[i], L"rb"); if (!f) { printf("no %ls\n", argv[i]); return 1; } fseek(f, 0, SEEK_END); long n = ftell(f); rewind(f); BYTE *text = new BYTE[n]; fread(text, 1, n, f); fclose(f);
        BYTE *out; UINT32 made, line, column; HRESULT hr = make(text, n, &out, &made, &line, &column); printf("%ls %08lx %lu bytes, line %lu:%lu\n", argv[i], hr, (unsigned long)made, (unsigned long)line, (unsigned long)column); fflush(stdout);
        if (FAILED(hr)) { bad = 1; continue; }
        f = _wfopen(argv[i + 1], L"wb"); fwrite(out, 1, made, f); fclose(f);
    }
    fflush(stdout); ExitProcess(bad);
}
