/* SPDX-License-Identifier: LGPL-2.1-or-later */
/* Lane r2_shell, round 2: unread mail value details, folder path values, drive paths. */

#define WINVER 0x0A00
#define _WIN32_WINNT 0x0A00
#define _WIN32_IE 0x0A00
#define NTDDI_VERSION 0x0A000008

#include <windows.h>
#include <objbase.h>
#include <shlobj.h>
#include <shlguid.h>
#include <shellapi.h>
#include <shobjidl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <wchar.h>

#define SENTINEL 0xdeadbeefUL
#define REG_BASE L"Software\\R2ShellTestB"
#define ICON_K1 REG_BASE L"\\K1"
#define ICON_K2 REG_BASE L"\\K2"
#define ICON_K3 REG_BASE L"\\K3"
#define UNREAD L"Software\\Microsoft\\Windows\\CurrentVersion\\UnreadMail\\"
#define USF L"Software\\Microsoft\\Windows\\CurrentVersion\\Explorer\\User Shell Folders"
#define SHF L"Software\\Microsoft\\Windows\\CurrentVersion\\Explorer\\Shell Folders"
#define MA L"r2shell-b@example.invalid"
#define MB L"r2shell-b2@example.invalid"
#define MC L"r2shell-b3@example.invalid"
#define CMD_TXT L"r2shell.exe \"%1\""

typedef HRESULT (WINAPI *fn_KSET)(REFKNOWNFOLDERID, DWORD, HANDLE, PCWSTR);
typedef HRESULT (WINAPI *fn_KGET)(REFKNOWNFOLDERID, DWORD, HANDLE, PWSTR *);
typedef HRESULT (WINAPI *fn_GDM)(PCWSTR, DWORD *);
typedef HRESULT (WINAPI *fn_MGET)(HKEY, LPCWSTR, DWORD *, FILETIME *, LPWSTR, int);
typedef HRESULT (WINAPI *fn_MSET)(LPCWSTR, DWORD, LPCWSTR);

#define REL(p) do { if (p) ((IUnknown *)(p))->lpVtbl->Release((IUnknown *)(p)); (p) = NULL; } while (0)

/* Short text for an HRESULT, the raw hex value when it is not a known one. */
static const char *hrname(HRESULT hr, char *buf)
{
    switch ((unsigned long)hr) {
    case 0x00000000UL: return "S_OK";
    case 0x00000001UL: return "S_FALSE";
    case 0x80004001UL: return "E_NOTIMPL";
    case 0x80004002UL: return "E_NOINTERFACE";
    case 0x80004003UL: return "E_POINTER";
    case 0x80004005UL: return "E_FAIL";
    case 0x80070057UL: return "E_INVALIDARG";
    }
    sprintf(buf, "0x%08lx", (unsigned long)hr);
    return buf;
}

static void put_value(const wchar_t *sub, const wchar_t *name, DWORD type, const void *data, DWORD size)
{
    HKEY key;
    if (RegCreateKeyExW(HKEY_CURRENT_USER, sub, 0, NULL, 0, KEY_WRITE, NULL, &key, NULL) != ERROR_SUCCESS)
        return;
    RegSetValueExW(key, name, 0, type, (const BYTE *)data, size);
    RegCloseKey(key);
}

static void put_sz(const wchar_t *sub, const wchar_t *name, const wchar_t *value, DWORD type)
{
    put_value(sub, name, type, value, (DWORD)((wcslen(value) + 1) * sizeof(wchar_t)));
}

/* Key of an UnreadMail account. */
static void mail_path(wchar_t *out, const wchar_t *addr)
{
    wcscpy(out, UNREAD);
    wcscat(out, addr);
}

static void cleanup_mail(void)
{
    wchar_t p[256];
    mail_path(p, MA);
    RegDeleteTreeW(HKEY_CURRENT_USER, p);
    mail_path(p, MB);
    RegDeleteTreeW(HKEY_CURRENT_USER, p);
    mail_path(p, MC);
    RegDeleteTreeW(HKEY_CURRENT_USER, p);
}

static void mail_b(fn_MGET g, fn_MSET s)
{
    static const wchar_t *const names[3] = { L"MessageCount", L"TimeStamp", L"Application" };
    wchar_t p[256], cmd[512];
    FILETIME ft, ft2000, before;
    SYSTEMTIME st;
    DWORD count, total0, total1, filt0, filt1, total2, filt2, v, tot, cb, type, size;
    DWORD sentinel_lo = 0x11111111UL, sentinel_hi = 0x22222222UL;
    HKEY key;
    HRESULT hr;
    char b[32];
    int i;

    cleanup_mail();
    memset(&st, 0, sizeof st);
    st.wYear = 2000;
    st.wMonth = 1;
    st.wDay = 1;
    SystemTimeToFileTime(&st, &ft2000);

    /* Totals before and after an account with only a count (no time stamp). */
    total0 = 0;
    g(HKEY_CURRENT_USER, NULL, &total0, NULL, NULL, 0);
    filt0 = 0;
    g(HKEY_CURRENT_USER, NULL, &filt0, &ft2000, NULL, 0);
    v = 4;
    mail_path(p, MB);
    put_value(p, L"MessageCount", REG_DWORD, &v, sizeof v);
    total1 = 0;
    g(HKEY_CURRENT_USER, NULL, &total1, NULL, NULL, 0);
    filt1 = 0;
    g(HKEY_CURRENT_USER, NULL, &filt1, &ft2000, NULL, 0);
    printf("SHGetUnreadMailCountW: count-only account adds %ld to the total, %ld to the filtered total\n",
           (long)(total1 - total0), (long)(filt1 - filt0));

    /* Per-address read of that account: no time stamp, no command. */
    count = SENTINEL;
    ft.dwLowDateTime = sentinel_lo;
    ft.dwHighDateTime = sentinel_hi;
    wcscpy(cmd, L"#");
    hr = g(HKEY_CURRENT_USER, MB, &count, &ft, cmd, 512);
    printf("SHGetUnreadMailCountW: count-only account -> %s, count %s, timestamp %s, command \"%ls\"\n",
           hrname(hr, b), count == SENTINEL ? "unchanged" : (count == 4 ? "4" : "other"),
           (ft.dwLowDateTime == sentinel_lo && ft.dwHighDateTime == sentinel_hi) ? "unchanged"
           : ((ft.dwLowDateTime || ft.dwHighDateTime) ? "set" : "zero"), cmd);

    /* Account with only a command, no count. */
    mail_path(p, MC);
    put_sz(p, L"Application", L"cmd3.exe", REG_SZ);
    count = SENTINEL;
    wcscpy(cmd, L"#");
    hr = g(HKEY_CURRENT_USER, MC, &count, NULL, cmd, 512);
    printf("SHGetUnreadMailCountW: command-only account -> %s, count %s, command \"%ls\"\n", hrname(hr, b),
           count == SENTINEL ? "unchanged" : "changed", cmd);

    /* A new account: the registry types of the values it gets. */
    total1 = 0;
    g(HKEY_CURRENT_USER, NULL, &total1, NULL, NULL, 0);
    filt1 = 0;
    g(HKEY_CURRENT_USER, NULL, &filt1, &ft2000, NULL, 0);
    hr = s(MA, 2, CMD_TXT);
    printf("SHSetUnreadMailCountW: count 2 for a new account -> %s\n", hrname(hr, b));
    total2 = 0;
    g(HKEY_CURRENT_USER, NULL, &total2, NULL, NULL, 0);
    filt2 = 0;
    g(HKEY_CURRENT_USER, NULL, &filt2, &ft2000, NULL, 0);
    printf("SHGetUnreadMailCountW: new account adds %ld to the total, %ld to the filtered total\n",
           (long)(total2 - total1), (long)(filt2 - filt1));
    mail_path(p, MA);
    if (RegOpenKeyExW(HKEY_CURRENT_USER, p, 0, KEY_READ, &key) == ERROR_SUCCESS) {
        for (i = 0; i < 3; i++) {
            type = 0;
            size = 0;
            if (RegQueryValueExW(key, names[i], NULL, &type, NULL, &size) == ERROR_SUCCESS)
                printf("SHSetUnreadMailCountW: value %ls has registry type %lu\n", names[i], (unsigned long)type);
            else
                printf("SHSetUnreadMailCountW: value %ls absent\n", names[i]);
        }
        RegCloseKey(key);
    } else {
        printf("SHSetUnreadMailCountW: account key absent\n");
    }

    /* A total with a filter leaves the filter's time alone. */
    ft = ft2000;
    before = ft2000;
    tot = 0;
    g(HKEY_CURRENT_USER, NULL, &tot, &ft, NULL, 0);
    printf("SHGetUnreadMailCountW: total with filter leaves filetime %s\n",
           memcmp(&ft, &before, sizeof ft) == 0 ? "unchanged" : "changed");

    /* Command buffer of exactly the right size, then one character short. */
    cb = (DWORD)wcslen(CMD_TXT) + 1;
    wcscpy(cmd, L"#");
    count = SENTINEL;
    hr = g(HKEY_CURRENT_USER, MA, &count, NULL, cmd, (int)cb);
    printf("SHGetUnreadMailCountW: command buffer of exact size -> %s, command %s\n", hrname(hr, b),
           wcscmp(cmd, CMD_TXT) == 0 ? "same" : "different");
    wcscpy(cmd, L"#");
    hr = g(HKEY_CURRENT_USER, MA, NULL, NULL, cmd, (int)cb - 1);
    printf("SHGetUnreadMailCountW: command buffer one char short -> %s, buffer %s\n", hrname(hr, b),
           cmd[0] == L'#' ? "unchanged" : (cmd[0] == 0 ? "empty" : "written"));

    cleanup_mail();
}

/* Text of the Documents known folder, as SHGetKnownFolderPath gives it. */
static HRESULT read_docs(fn_KGET g, wchar_t *dst, size_t n)
{
    PWSTR p = NULL;
    HRESULT hr = g(&FOLDERID_Documents, 0, NULL, &p);

    dst[0] = 0;
    if (SUCCEEDED(hr) && p) {
        wcsncpy(dst, p, n - 1);
        dst[n - 1] = 0;
    }
    if (p)
        CoTaskMemFree(p);
    return hr;
}

/* Registry type of a value, and whether its data has a percent sign in it. */
static void raw_value(const wchar_t *sub, const wchar_t *name, const char *label)
{
    HKEY key;
    DWORD type = 0, size = 0;
    wchar_t *buf;

    if (RegOpenKeyExW(HKEY_CURRENT_USER, sub, 0, KEY_READ, &key) != ERROR_SUCCESS) {
        printf("%s: key absent\n", label);
        return;
    }
    if (RegQueryValueExW(key, name, NULL, &type, NULL, &size) != ERROR_SUCCESS) {
        printf("%s: value absent\n", label);
        RegCloseKey(key);
        return;
    }
    buf = malloc(size + sizeof(wchar_t));
    if (buf) {
        if (RegQueryValueExW(key, name, NULL, &type, (BYTE *)buf, &size) == ERROR_SUCCESS) {
            buf[size / sizeof(wchar_t)] = 0;
            printf("%s: type %lu, %s\n", label, (unsigned long)type,
                   wcschr(buf, L'%') ? "has percent" : "no percent");
        }
        free(buf);
    }
    RegCloseKey(key);
}

static void folder_b(fn_KSET set, fn_KGET get)
{
    wchar_t saved[1024], now[1024], up[MAX_PATH], path[512], longp[400];
    HRESULT hr;
    char b[32];
    DWORD n;
    size_t k, len, target;

    if (FAILED(read_docs(get, saved, 1024))) {
        printf("SHSetKnownFolderPath: Documents cannot be read, skipped\n");
        return;
    }
    n = GetEnvironmentVariableW(L"USERPROFILE", up, MAX_PATH);
    if (n == 0 || n > MAX_PATH - 32) {
        printf("SHSetKnownFolderPath: profile path unusable, skipped\n");
        return;
    }
    wcscat(up, L"\\r2shell_kf_b");

    /* Stored value type and form, with and without DONT_UNEXPAND. */
    hr = set(&FOLDERID_Documents, 0, NULL, up);
    printf("SHSetKnownFolderPath: profile path, flags 0 -> %s\n", hrname(hr, b));
    raw_value(USF, L"Personal", "SHSetKnownFolderPath: User Shell Folders after flags 0");
    raw_value(SHF, L"Personal", "SHSetKnownFolderPath: Shell Folders after flags 0");
    hr = set(&FOLDERID_Documents, KF_FLAG_DONT_UNEXPAND, NULL, up);
    printf("SHSetKnownFolderPath: profile path, DONT_UNEXPAND -> %s\n", hrname(hr, b));
    raw_value(USF, L"Personal", "SHSetKnownFolderPath: User Shell Folders after DONT_UNEXPAND");
    raw_value(SHF, L"Personal", "SHSetKnownFolderPath: Shell Folders after DONT_UNEXPAND");
    hr = read_docs(get, now, 1024);
    printf("SHGetKnownFolderPath: read back profile path -> %s, %s\n", hrname(hr, b),
           wcscmp(now, up) == 0 ? "same" : "different");

    /* A folder that does not exist. */
    wcscpy(path, up);
    wcscat(path, L"\\missing");
    hr = set(&FOLDERID_Documents, 0, NULL, path);
    printf("SHSetKnownFolderPath: missing folder -> %s\n", hrname(hr, b));
    hr = read_docs(get, now, 1024);
    printf("SHGetKnownFolderPath: missing folder read -> %s, %s\n", hrname(hr, b),
           wcscmp(now, path) == 0 ? "same" : "different");

    /* Path lengths around the limit of MAX_PATH. */
    for (k = 0; k < 2; k++) {
        target = k ? 260 : 259;
        wcscpy(longp, up);
        wcscat(longp, L"\\");
        len = wcslen(longp);
        while (len < target)
            longp[len++] = L'a';
        longp[len] = 0;
        hr = set(&FOLDERID_Documents, 0, NULL, longp);
        printf("SHSetKnownFolderPath: path of %u characters -> %s\n", (unsigned)wcslen(longp), hrname(hr, b));
    }

    hr = set(&FOLDERID_Documents, 0, NULL, saved);
    hr = read_docs(get, now, 1024);
    printf("SHSetKnownFolderPath: restore Documents -> %s, %s\n", hrname(hr, b),
           wcscmp(now, saved) == 0 ? "restored" : "not restored");
}

static void drive_b(fn_GDM f)
{
    static const wchar_t *const d[] = { L"C:\\x", L"C:/", L"C:\\\\", L"C:\\\\x" };
    DWORD media;
    HRESULT hr;
    char b[32];
    size_t i;

    for (i = 0; i < sizeof d / sizeof d[0]; i++) {
        media = SENTINEL;
        hr = f(d[i], &media);
        printf("SHGetDriveMedia: \"%ls\" -> %s, media %s\n", d[i], hrname(hr, b),
               media == SENTINEL ? "unchanged" : (media == 0 ? "0" : "not 0"));
    }
}

int main(void)
{
    HMODULE shell;
    HANDLE lock;
    DWORD wait;
    HRESULT co;
    fn_KSET kset;
    fn_KGET kget;
    fn_GDM gdm;
    fn_MGET mget;
    fn_MSET mset;

    setvbuf(stdout, NULL, _IONBF, 0);
    /* One run at a time: the 32 and 64 bit runs share the user's registry and folders. */
    lock = CreateMutexW(NULL, FALSE, L"Local\\r2shell_lane21_testb");
    wait = lock ? WaitForSingleObject(lock, 25000) : WAIT_FAILED;
    if (wait != WAIT_OBJECT_0 && wait != WAIT_ABANDONED) {
        printf("r2shell_b: test lock not taken, nothing run\n");
        return 1;
    }
    co = CoInitializeEx(NULL, COINIT_APARTMENTTHREADED);
    shell = LoadLibraryA("shell32.dll");
    if (!shell) {
        printf("shell32: missing\n");
        return 1;
    }

    mget = (fn_MGET)GetProcAddress(shell, "SHGetUnreadMailCountW");
    mset = (fn_MSET)GetProcAddress(shell, "SHSetUnreadMailCountW");
    if (!mget || !mset) printf("unread mail: missing\n");
    else mail_b(mget, mset);

    kset = (fn_KSET)GetProcAddress(shell, "SHSetKnownFolderPath");
    kget = (fn_KGET)GetProcAddress(shell, "SHGetKnownFolderPath");
    if (!kset || !kget) printf("SHSetKnownFolderPath: missing\n");
    else folder_b(kset, kget);

    gdm = (fn_GDM)GetProcAddress(shell, "SHGetDriveMedia");
    if (!gdm) printf("SHGetDriveMedia: missing\n");
    else drive_b(gdm);

    RegDeleteTreeW(HKEY_CURRENT_USER, REG_BASE);
    cleanup_mail();
    if (SUCCEEDED(co))
        CoUninitialize();
    ReleaseMutex(lock);
    CloseHandle(lock);
    return 0;
}
