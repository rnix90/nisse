// SPDX-License-Identifier: MIT
// rest.cpp: what the toolkit links against and no free library has (N-927t).
#include <windows.h>
#include <initguid.h>
#include <activation.h>
DEFINE_GUID(IID_IActivationFactory, 0x00000035, 0x0000, 0x0000, 0xc0, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x46);
DEFINE_GUID(IID_IInspectable, 0xaf86e2e0, 0xb12d, 0x4c6a, 0x9c, 0x5a, 0xd7, 0xaa, 0x65, 0x10, 0x1e, 0x90);

// the file with a program's texts in the language of its user; without one, the program's own file
extern "C" HINSTANCE WINAPI LoadMUILibrary(LPCWSTR file, DWORD names, LANGID)
{
    wchar_t language[85], path[MAX_PATH]; ULONG have = ARRAYSIZE(language), room = ARRAYSIZE(path); ULONGLONG at = 0; HINSTANCE dll = nullptr;
    const DWORD how = LOAD_LIBRARY_AS_DATAFILE | LOAD_LIBRARY_AS_IMAGE_RESOURCE;
    language[0] = 0;
    if (GetFileMUIPath(names | MUI_USER_PREFERRED_UI_LANGUAGES, file, language, &have, path, &room, &at)) dll = LoadLibraryExW(path, nullptr, how);
    return dll ? dll : LoadLibraryExW(file, nullptr, how);
}
extern "C" BOOL WINAPI FreeMUILibrary(HMODULE dll) { return FreeLibrary(dll); }

// A page that XamlReader could not read, line by line, to whoever watches the program (fixes.py puts the call in)
extern "C" void NisseReportPage(const WCHAR* page)
{
    OutputDebugStringW(L"XamlReader could not read this page:");
    for (unsigned number = 1; page && *page; number++)
    {
        size_t length = wcscspn(page, L"\n"); WCHAR line[260];
        swprintf_s(line, 260, L"%4u %.240ls", number, std::wstring(page, length && page[length - 1] == L'\r' ? length - 1 : length).c_str());
        OutputDebugStringW(line); page += length + (page[length] != 0);
    }
}
