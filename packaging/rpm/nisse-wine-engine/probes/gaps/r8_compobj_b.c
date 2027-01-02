/* SPDX-License-Identifier: LGPL-2.1-or-later */

/* Probes of CLSIDFromProgID/CLSIDFromString with long CurVer chains and
 * unbraced text, and of CoGetInstanceFromFile with a locked, empty or
 * directory path and CLSID NULL. */

#include <stdio.h>
#include <wchar.h>
#include <initguid.h>
#include <windows.h>
#include <objbase.h>

DEFINE_GUID(TEST_CLSID, 0x7a1b2c3d, 0x1111, 0x2222, 0xc0, 0, 0, 0, 0, 0, 0, 0x46);

static DWORD pid;
static const GUID zero_guid;
static const WCHAR clsid_text[] = L"{7A1B2C3D-1111-2222-C000-000000000046}";

static const char *name_clsid(const GUID *g)
{
    const unsigned char *p = (const unsigned char *)g;
    int i, untouched = 1;

    for (i = 0; i < (int)sizeof(GUID); i++)
        if (p[i] != 0xcc) untouched = 0;
    if (untouched) return "UNCHANGED";
    if (IsEqualGUID(g, &TEST_CLSID)) return "TEST";
    if (IsEqualGUID(g, &zero_guid)) return "NULL";
    return "OTHER";
}

/* Name of link idx of chain root: R8B_<pid>_<root>_<idx> */
static void link_name(WCHAR *buf, WCHAR root, int idx)
{
    _snwprintf(buf, 64, L"R8B_%lu_%c_%02d", (unsigned long)pid, root, idx);
}

/* Sets the default value of HKCU\Software\Classes\<name>\<sub>; val NULL sets nothing */
static void put_key(const WCHAR *name, const WCHAR *sub, const WCHAR *val)
{
    WCHAR path[256];
    HKEY key;

    _snwprintf(path, 256, L"Software\\Classes\\%s\\%s", name, sub);
    if (RegCreateKeyExW(HKEY_CURRENT_USER, path, 0, NULL, 0, KEY_WRITE, NULL, &key, NULL))
    {
        printf("setup failed\n");
        return;
    }
    if (val)
        RegSetValueExW(key, NULL, 0, REG_SZ, (const BYTE *)val, (DWORD)((wcslen(val) + 1) * sizeof(WCHAR)));
    RegCloseKey(key);
}

/* Builds a chain of links CurVer hops long, from root, the class on the last link if clsid is set */
static void build_chain(WCHAR root, int hops, int clsid)
{
    WCHAR from[64], to[64];
    int i;

    for (i = 0; i < hops; i++)
    {
        link_name(from, root, i);
        link_name(to, root, i + 1);
        put_key(from, L"CurVer", to);
    }
    if (clsid)
    {
        link_name(from, root, hops);
        put_key(from, L"CLSID", clsid_text);
    }
}

static void clean_root(WCHAR root)
{
    WCHAR name[64], path[256];
    int i;

    for (i = 0; i < 12; i++)
    {
        link_name(name, root, i);
        _snwprintf(path, 256, L"Software\\Classes\\%s", name);
        RegDeleteTreeW(HKEY_CURRENT_USER, path);
    }
}

static void run_progid(const char *label, const WCHAR *q)
{
    CLSID clsid;
    HRESULT hr;

    memset(&clsid, 0xcc, sizeof(clsid));
    hr = CLSIDFromProgID(q, &clsid);
    printf("CLSIDFromProgID: %s: 0x%08lx %s\n", label, (unsigned long)hr, name_clsid(&clsid));

    memset(&clsid, 0xcc, sizeof(clsid));
    hr = CLSIDFromString(q, &clsid);
    printf("CLSIDFromString: %s: 0x%08lx %s\n", label, (unsigned long)hr, name_clsid(&clsid));
}

static void run_cgif(const char *label, const WCHAR *path)
{
    MULTI_QI mqi[1];
    HRESULT hr;

    memset(mqi, 0, sizeof(mqi));
    mqi[0].pIID = &IID_IUnknown;
    mqi[0].hr = E_NOTIMPL;
    hr = CoGetInstanceFromFile(NULL, NULL, NULL, CLSCTX_INPROC_SERVER, STGM_READ,
            (OLECHAR *)path, 1, mqi);
    printf("CoGetInstanceFromFile: %s: 0x%08lx item 0x%08lx pItf %s\n", label,
            (unsigned long)hr, (unsigned long)mqi[0].hr, mqi[0].pItf ? "set" : "null");
}

int main(void)
{
    WCHAR path[MAX_PATH], tmp[MAX_PATH], dir[MAX_PATH];
    WCHAR progid[64], unbraced[40];
    HANDLE file;
    HRESULT hr;

    setvbuf(stdout, NULL, _IONBF, 0);
    pid = GetCurrentProcessId();

    hr = CoInitialize(NULL);
    if (FAILED(hr))
    {
        printf("CoInitialize failed: 0x%08lx\n", (unsigned long)hr);
        return 1;
    }

    /* CurVer chains: 8 hops (9 names) and 7 hops (8 names), class on the last name */
    build_chain(L'p', 8, 1);
    link_name(progid, L'p', 0);
    run_progid("chain 8 hops, class at end", progid);

    build_chain(L'q', 7, 1);
    link_name(progid, L'q', 0);
    run_progid("chain 7 hops, class at end", progid);

    clean_root(L'p');
    clean_root(L'q');

    /* a GUID without braces as the text to convert */
    wcscpy(unbraced, clsid_text + 1);
    unbraced[wcslen(unbraced) - 1] = 0;
    {
        CLSID clsid;
        memset(&clsid, 0xcc, sizeof(clsid));
        hr = CLSIDFromString(unbraced, &clsid);
        printf("CLSIDFromString: unbraced GUID: 0x%08lx %s\n", (unsigned long)hr, name_clsid(&clsid));

        memset(&clsid, 0xcc, sizeof(clsid));
        hr = CLSIDFromString(clsid_text, &clsid);
        printf("CLSIDFromString: braced GUID: 0x%08lx %s\n", (unsigned long)hr, name_clsid(&clsid));
    }

    /* files that exist but hold nothing, locked, and a directory, with CLSID NULL */
    GetTempPathW(MAX_PATH, tmp);
    _snwprintf(path, MAX_PATH, L"%sr8b_%lu_empty.tmp", tmp, (unsigned long)pid);
    file = CreateFileW(path, GENERIC_READ | GENERIC_WRITE, FILE_SHARE_READ | FILE_SHARE_WRITE,
            NULL, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, NULL);
    if (file != INVALID_HANDLE_VALUE)
    {
        CloseHandle(file);
        run_cgif("empty file, CLSID NULL", path);
    }
    else printf("setup failed: empty file\n");

    file = CreateFileW(path, GENERIC_READ | GENERIC_WRITE, 0, NULL, OPEN_EXISTING,
            FILE_ATTRIBUTE_NORMAL, NULL);
    if (file != INVALID_HANDLE_VALUE)
    {
        run_cgif("file open exclusively, CLSID NULL", path);
        CloseHandle(file);
    }
    else printf("setup failed: lock\n");
    DeleteFileW(path);

    _snwprintf(dir, MAX_PATH, L"%sr8b_%lu_dir", tmp, (unsigned long)pid);
    if (CreateDirectoryW(dir, NULL))
    {
        run_cgif("directory, CLSID NULL", dir);
        RemoveDirectoryW(dir);
    }
    else printf("setup failed: directory\n");

    CoUninitialize();
    return 0;
}
