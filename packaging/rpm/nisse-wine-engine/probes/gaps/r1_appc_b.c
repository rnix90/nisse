/* SPDX-License-Identifier: LGPL-2.1-or-later */

#include <windows.h>
#include <sddl.h>
#include <stdio.h>
#include <wchar.h>

#define N1 L"R1AppcOne"
#define N2 L"R1AppcTwo"
#define N4 L"R1AppcFour"
#define N5 L"R1AppcFive"
#define N6 L"R1AppcNever"

typedef HRESULT (WINAPI *create_fn)(PCWSTR, PCWSTR, PCWSTR, SID_AND_ATTRIBUTES *, DWORD, PSID *);
typedef HRESULT (WINAPI *derive_fn)(PCWSTR, PSID *);
typedef HRESULT (WINAPI *delete_fn)(PCWSTR);
typedef HRESULT (WINAPI *folder_fn)(PCWSTR, PWSTR *);

static create_fn p_create;
static derive_fn p_derive;
static delete_fn p_delete;
static folder_fn p_folder;

static void show(const char *label, HRESULT hr)
{
    printf("%s: %08lx\n", label, (unsigned long)hr);
}

/* Prints the result of deriving a SID from a name, and the SID string. */
static void show_sid(const char *label, PCWSTR name)
{
    PSID sid = NULL;
    WCHAR *str = NULL;
    HRESULT hr = p_derive(name, &sid);

    printf("%s: %08lx", label, (unsigned long)hr);
    if (SUCCEEDED(hr))
    {
        if (ConvertSidToStringSidW(sid, &str))
        {
            printf(" %ls", str);
            LocalFree(str);
        }
        FreeSid(sid);
    }
    printf("\n");
}

/* Prints whether two names derive the same SID. */
static void same_sid(const char *label, PCWSTR a, PCWSTR b)
{
    PSID sa = NULL, sb = NULL;
    HRESULT ha = p_derive(a, &sa);
    HRESULT hb = p_derive(b, &sb);
    BOOL eq = FALSE;

    if (SUCCEEDED(ha) && SUCCEEDED(hb)) eq = EqualSid(sa, sb);
    printf("%s: %08lx %08lx %s\n", label, (unsigned long)ha, (unsigned long)hb,
           SUCCEEDED(ha) && SUCCEEDED(hb) ? (eq ? "same" : "different") : "n/a");
    if (SUCCEEDED(ha)) FreeSid(sa);
    if (SUCCEEDED(hb)) FreeSid(sb);
}

/* Prints the result of creating a profile; on success, whether its SID is the derived one. */
static void show_create(const char *label, PCWSTR name, PCWSTR display, PCWSTR desc,
                        SID_AND_ATTRIBUTES *caps, DWORD count)
{
    PSID out = NULL, want = NULL;
    HRESULT hr = p_create(name, display, desc, caps, count, &out);

    printf("%s: %08lx", label, (unsigned long)hr);
    if (SUCCEEDED(hr))
    {
        if (SUCCEEDED(p_derive(name, &want)))
        {
            printf(" %s", EqualSid(out, want) ? "match-derived" : "mismatch");
            FreeSid(want);
        }
        else
            printf(" no-derive");
        FreeSid(out);
    }
    printf("\n");
}

/* Prints the folder result for a SID string; for a path, whether it ends in AC and exists. */
static void show_folder(const char *label, PCWSTR sid_str)
{
    PWSTR path = NULL;
    HRESULT hr = p_folder(sid_str, &path);
    size_t len;

    printf("%s: %08lx", label, (unsigned long)hr);
    if (SUCCEEDED(hr))
    {
        len = wcslen(path);
        printf(" ends-ac:%s", len >= 3 && lstrcmpiW(path + len - 3, L"\\AC") == 0 ? "yes" : "no");
        printf(" exists:%s", GetFileAttributesW(path) != INVALID_FILE_ATTRIBUTES ? "yes" : "no");
        CoTaskMemFree(path);
    }
    printf("\n");
}

/* Gets the SID string of a name; the caller frees it with LocalFree. */
static BOOL name_sid_string(PCWSTR name, WCHAR **str)
{
    PSID sid = NULL;
    HRESULT hr = p_derive(name, &sid);
    BOOL ok = SUCCEEDED(hr) && ConvertSidToStringSidW(sid, str);

    if (SUCCEEDED(hr)) FreeSid(sid);
    return ok;
}

/* Prints the folder result for the SID of a name. */
static void show_folder_name(const char *label, PCWSTR name)
{
    WCHAR *str = NULL;

    if (!name_sid_string(name, &str))
    {
        printf("%s: setup failed\n", label);
        return;
    }
    show_folder(label, str);
    LocalFree(str);
}

/* Puts a subfolder and a file in the profile folder of a name; prints whether that worked. */
static void fill_profile(const char *label, PCWSTR name)
{
    WCHAR *str = NULL;
    PWSTR path = NULL;
    WCHAR dir[MAX_PATH], file[MAX_PATH];
    HANDLE h;
    BOOL ok = FALSE;

    if (name_sid_string(name, &str) && SUCCEEDED(p_folder(str, &path)))
    {
        lstrcpyW(dir, path);
        lstrcatW(dir, L"\\sub");
        lstrcpyW(file, dir);
        lstrcatW(file, L"\\f.txt");
        CreateDirectoryW(dir, NULL);
        h = CreateFileW(file, GENERIC_WRITE, 0, NULL, CREATE_NEW, 0, NULL);
        if (h != INVALID_HANDLE_VALUE)
        {
            CloseHandle(h);
            ok = TRUE;
        }
        CoTaskMemFree(path);
    }
    if (str) LocalFree(str);
    printf("%s: %s\n", label, ok ? "yes" : "no");
}

int main(void)
{
    static WCHAR long64[65], long65[66], long512[513], desc2048[2049];
    HMODULE ue = LoadLibraryW(L"userenv.dll");
    SID_AND_ATTRIBUTES cap;
    PSID capsid = NULL;

    if (!ue)
    {
        printf("no userenv\n");
        return 1;
    }
    p_create = (create_fn)GetProcAddress(ue, "CreateAppContainerProfile");
    p_derive = (derive_fn)GetProcAddress(ue, "DeriveAppContainerSidFromAppContainerName");
    p_delete = (delete_fn)GetProcAddress(ue, "DeleteAppContainerProfile");
    p_folder = (folder_fn)GetProcAddress(ue, "GetAppContainerFolderPath");
    if (!p_create || !p_derive || !p_delete || !p_folder)
    {
        printf("missing export\n");
        return 1;
    }

    wmemset(long64, L'a', 64);
    long64[64] = 0;
    wmemset(long65, L'a', 65);
    long65[65] = 0;
    wmemset(long512, L'd', 512);
    long512[512] = 0;
    wmemset(desc2048, L'd', 2048);
    desc2048[2048] = 0;

    /* A real capability SID (internetClient), to pass in the capabilities array. */
    if (!ConvertStringSidToSidW(L"S-1-15-3-1", &capsid))
    {
        printf("no capability sid\n");
        return 1;
    }
    cap.Sid = capsid;
    cap.Attributes = SE_GROUP_ENABLED;

    /* Leftovers of an earlier run. */
    p_delete(N1);
    p_delete(N2);
    p_delete(N4);
    p_delete(N5);

    show_sid("derive null", NULL);
    show_sid("derive empty", L"");
    show_sid("derive 64", long64);
    show_sid("derive 65", long65);
    show_sid("derive space", L"r1 appc");
    show_sid("derive backslash", L"r1\\appc");
    same_sid("derive case", L"R1Appc", L"r1appc");
    same_sid("derive latin1 case", L"\x00C4pp", L"\x00E4pp");

    show_create("create null display", N1, NULL, NULL, NULL, 0);
    show_create("create empty display", N1, L"", NULL, NULL, 0);
    show_create("create null name", NULL, L"Disp", NULL, NULL, 0);
    show_create("create name 65", long65, L"Disp", NULL, NULL, 0);
    show_create("create display 512", N1, long512, NULL, NULL, 0);
    show_create("create desc 2048", N2, L"Disp", desc2048, NULL, 0);
    show_create("create empty desc", N4, L"Disp", L"", NULL, 0);
    show_create("create caps no count", N5, L"Disp", NULL, &cap, 0);
    show_create("create count no caps", N5, L"Disp", NULL, NULL, 1);
    show_create("create", N1, L"Disp", NULL, &cap, 1);
    show_create("create again", N1, L"Disp", NULL, NULL, 0);

    show_folder_name("folder after create", N1);
    fill_profile("fill", N1);
    show("delete", p_delete(N1));
    show_folder_name("folder after delete", N1);
    show("delete again", p_delete(N1));
    show("delete never", p_delete(N6));
    show_folder_name("folder never created", N6);

    show_create("create 4", N4, L"Disp", NULL, NULL, 0);
    fill_profile("fill 4", N4);
    show("delete 4", p_delete(N4));
    show_folder_name("folder after delete 4", N4);

    show_folder("folder null", NULL);
    show_folder("folder not sid", L"not-a-sid");
    show_folder("folder system sid", L"S-1-5-18");
    show_folder("folder capability sid", L"S-1-15-3-1");
    show_folder("folder short container sid", L"S-1-15-2-1");

    /* Clean up what is left. */
    p_delete(N1);
    p_delete(N2);
    p_delete(N4);
    p_delete(N5);
    LocalFree(capsid);
    FreeLibrary(ue);
    return 0;
}
