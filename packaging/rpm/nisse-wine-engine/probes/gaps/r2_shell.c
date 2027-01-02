/* SPDX-License-Identifier: LGPL-2.1-or-later */
/* Lane r2_shell: AssocCreateForClasses, SHGetDriveMedia, SHSetKnownFolderPath,
   SHCreateDefaultExtractIcon and the unread mail functions of shell32. */

#define WINVER 0x0A00
#define _WIN32_WINNT 0x0A00
#define _WIN32_IE 0x0A00
#define NTDDI_VERSION 0x0A000008

#include <windows.h>
#include <objbase.h>
#include <shlobj.h>
#include <shlguid.h>
#include <shlwapi.h>
#include <shellapi.h>
#include <shobjidl.h>
#include <stdio.h>
#include <string.h>
#include <wchar.h>

#define SENTINEL 0xdeadbeefUL

#define MAIL_ADDR L"r2shell-test@example.invalid"
#define MAIL_KEY  L"Software\\Microsoft\\Windows\\CurrentVersion\\UnreadMail\\r2shell-test@example.invalid"
#define CLSID_TXT L"{7A1C2E40-5B3D-4F6A-9C21-0D8E4B7F3A15}"
#define CMD_TXT   L"r2shell.exe \"%1\""

typedef HRESULT (WINAPI *fn_ACFC)(const ASSOCIATIONELEMENT *, ULONG, REFIID, void **);
typedef HRESULT (WINAPI *fn_GDM)(PCWSTR, DWORD *);
typedef HRESULT (WINAPI *fn_KSET)(REFKNOWNFOLDERID, DWORD, HANDLE, PCWSTR);
typedef HRESULT (WINAPI *fn_KGET)(REFKNOWNFOLDERID, DWORD, HANDLE, PWSTR *);
typedef HRESULT (WINAPI *fn_SCDEI)(REFIID, void **);
typedef HRESULT (WINAPI *fn_MGET)(HKEY, LPCWSTR, DWORD *, FILETIME *, LPWSTR, int);
typedef HRESULT (WINAPI *fn_MSET)(LPCWSTR, DWORD, LPCWSTR);
typedef HRESULT (WINAPI *fn_MENUM)(HKEY, DWORD, LPWSTR, int);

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
    case 0x8000FFFFUL: return "E_UNEXPECTED";
    case 0x80070005UL: return "E_ACCESSDENIED";
    case 0x8007000EUL: return "E_OUTOFMEMORY";
    case 0x80070057UL: return "E_INVALIDARG";
    }
    sprintf(buf, "0x%08lx", (unsigned long)hr);
    return buf;
}

/* ARCONTENT bits named, for the media value of SHGetDriveMedia. */
static void print_media_flags(DWORD v)
{
    static const struct { DWORD bit; const char *name; } t[] = {
        {0x00000002, "AUTORUNINF"}, {0x00000004, "AUDIOCD"}, {0x00000008, "DVDMOVIE"},
        {0x00000010, "BLANKCD"}, {0x00000020, "BLANKDVD"}, {0x00000040, "UNKNOWNCONTENT"},
        {0x00000080, "AUTOPLAYPIX"}, {0x00000100, "AUTOPLAYMUSIC"}, {0x00000200, "AUTOPLAYVIDEO"},
        {0x00000400, "VCD"}, {0x00000800, "SVCD"}, {0x00001000, "DVDAUDIO"},
        {0x00002000, "BLANKBD"}, {0x00004000, "BLURAY"}, {0x00008000, "CAMERASTORAGE"},
        {0x00010000, "CUSTOMEVENT"}, {0x10000000, "PHASE_PRESNIFF"},
        {0x20000000, "PHASE_SNIFFING"}, {0x40000000, "PHASE_FINAL"}
    };
    size_t i;
    int first = 1;
    printf(" [");
    for (i = 0; i < sizeof t / sizeof t[0]; i++) {
        if (v & t[i].bit) {
            printf(first ? "%s" : " %s", t[i].name);
            first = 0;
        }
    }
    printf("]");
}

static void reg_put(HKEY root, const wchar_t *sub, const wchar_t *name, const wchar_t *value)
{
    HKEY key;
    if (RegCreateKeyExW(root, sub, 0, NULL, 0, KEY_WRITE, NULL, &key, NULL) != ERROR_SUCCESS)
        return;
    RegSetValueExW(key, name, 0, REG_SZ, (const BYTE *)value,
                   (DWORD)((wcslen(value) + 1) * sizeof(wchar_t)));
    RegCloseKey(key);
}

static int reg_exists(const wchar_t *sub)
{
    HKEY key;
    if (RegOpenKeyExW(HKEY_CURRENT_USER, sub, 0, KEY_READ, &key) != ERROR_SUCCESS)
        return 0;
    RegCloseKey(key);
    return 1;
}

static int apps_made;

/* Own ProgID, application, CLSID and protocol keys under HKCU\Software\Classes. */
static void classes_setup(void)
{
    apps_made = !reg_exists(L"Software\\Classes\\Applications");
    reg_put(HKEY_CURRENT_USER, L"Software\\Classes\\R2ShellTest.Doc", NULL, L"R2 shell test document");
    reg_put(HKEY_CURRENT_USER, L"Software\\Classes\\R2ShellTest.Doc\\shell\\open\\command", NULL, CMD_TXT);
    reg_put(HKEY_CURRENT_USER, L"Software\\Classes\\R2ShellTest.Doc\\DefaultIcon", NULL, L"r2shell.dll,-3");
    reg_put(HKEY_CURRENT_USER, L"Software\\Classes\\Applications\\r2shelltest.exe", L"FriendlyAppName", L"R2 shell test app");
    reg_put(HKEY_CURRENT_USER, L"Software\\Classes\\Applications\\r2shelltest.exe\\shell\\open\\command", NULL, L"r2shelltest.exe \"%1\"");
    reg_put(HKEY_CURRENT_USER, L"Software\\Classes\\CLSID\\" CLSID_TXT, NULL, L"R2 shell test class");
    reg_put(HKEY_CURRENT_USER, L"Software\\Classes\\r2shelltest", NULL, L"URL:R2 shell test protocol");
    reg_put(HKEY_CURRENT_USER, L"Software\\Classes\\r2shelltest", L"URL Protocol", L"");
    reg_put(HKEY_CURRENT_USER, L"Software\\Classes\\r2shelltest\\shell\\open\\command", NULL, L"r2shelltest.exe \"%1\"");
}

static void classes_cleanup(void)
{
    RegDeleteTreeW(HKEY_CURRENT_USER, L"Software\\Classes\\R2ShellTest.Doc");
    RegDeleteTreeW(HKEY_CURRENT_USER, L"Software\\Classes\\Applications\\r2shelltest.exe");
    if (apps_made)
        RegDeleteKeyW(HKEY_CURRENT_USER, L"Software\\Classes\\Applications");
    RegDeleteTreeW(HKEY_CURRENT_USER, L"Software\\Classes\\CLSID\\" CLSID_TXT);
    RegDeleteTreeW(HKEY_CURRENT_USER, L"Software\\Classes\\r2shelltest");
}

static const char *assocstr_name[] = {
    "value 0", "ASSOCSTR_COMMAND", "ASSOCSTR_EXECUTABLE", "ASSOCSTR_FRIENDLYDOCNAME",
    "ASSOCSTR_FRIENDLYAPPNAME", "ASSOCSTR_NOOPEN", "ASSOCSTR_SHELLNEWVALUE",
    "ASSOCSTR_DDECOMMAND", "ASSOCSTR_DDEIFEXEC", "ASSOCSTR_DDEAPPLICATION",
    "ASSOCSTR_DDETOPIC", "ASSOCSTR_INFOTIP", "ASSOCSTR_QUICKTIP", "ASSOCSTR_TILEINFO",
    "ASSOCSTR_CONTENTTYPE", "ASSOCSTR_DEFAULTICON", "ASSOCSTR_SHELLEXTENSION",
    "ASSOCSTR_DROPTARGET", "ASSOCSTR_DELEGATEEXECUTE", "ASSOCSTR_SUPPORTED_URI_PROTOCOLS",
    "ASSOCSTR_PROGID", "ASSOCSTR_APPID", "ASSOCSTR_APPPUBLISHER", "ASSOCSTR_APPICONREFERENCE",
    "value 24"
};

static const char *assockey_name[] = {
    "value 0", "ASSOCKEY_SHELLEXECCLASS", "ASSOCKEY_APP", "ASSOCKEY_CLASS",
    "ASSOCKEY_BASECLASS", "value 5"
};

static const char *assocclass_name[] = {
    "ASSOCCLASS_SHELL_KEY", "ASSOCCLASS_PROGID_KEY", "ASSOCCLASS_PROGID_STR",
    "ASSOCCLASS_CLSID_KEY", "ASSOCCLASS_CLSID_STR", "ASSOCCLASS_APP_KEY",
    "ASSOCCLASS_APP_STR", "ASSOCCLASS_SYSTEM_STR", "ASSOCCLASS_FOLDER",
    "ASSOCCLASS_STAR", "ASSOCCLASS_FIXED_PROGID_STR", "ASSOCCLASS_PROTOCOL_STR",
    "value 12"
};

/* Returns the COMMAND string of an IQueryAssociations object into out. */
static HRESULT get_command(IQueryAssociations *q, wchar_t *out, DWORD n)
{
    DWORD cch = n;
    out[0] = 0;
    return q->lpVtbl->GetString(q, 0, ASSOCSTR_COMMAND, L"open", out, &cch);
}

static void test_assoc(fn_ACFC f)
{
    HKEY hdoc = NULL, hclsid = NULL, happ = NULL;
    ASSOCIATIONELEMENT e, el[2];
    IUnknown *obj = NULL;
    IQueryAssociations *q = NULL, *qdoc = NULL;
    wchar_t out[1024];
    DWORD cch;
    HRESULT hr;
    char b[32];
    int ac, s, k;
    void *ppv;

    classes_setup();
    RegOpenKeyExW(HKEY_CURRENT_USER, L"Software\\Classes\\R2ShellTest.Doc", 0, KEY_READ, &hdoc);
    RegOpenKeyExW(HKEY_CURRENT_USER, L"Software\\Classes\\CLSID\\" CLSID_TXT, 0, KEY_READ, &hclsid);
    RegOpenKeyExW(HKEY_CURRENT_USER, L"Software\\Classes\\Applications\\r2shelltest.exe", 0, KEY_READ, &happ);

    /* Each ASSOCCLASS value, with its own key or name. */
    for (ac = 0; ac <= 12; ac++) {
        memset(&e, 0, sizeof e);
        e.ac = (ASSOCCLASS)ac;
        switch (ac) {
        case 0: case 1: e.hkClass = hdoc; break;
        case 2: e.pszClass = L"R2ShellTest.Doc"; break;
        case 3: e.hkClass = hclsid; break;
        case 4: e.pszClass = CLSID_TXT; break;
        case 5: e.hkClass = happ; break;
        case 6: e.pszClass = L"r2shelltest.exe"; break;
        case 7: e.pszClass = L"R2ShellTest.Doc"; break;
        case 8: case 9: break;
        case 10: e.pszClass = L"R2ShellTest.Doc"; break;
        case 11: e.pszClass = L"r2shelltest"; break;
        default: e.pszClass = L"R2ShellTest.Doc"; break;
        }
        obj = NULL;
        hr = f(&e, 1, &IID_IQueryAssociations, (void **)&obj);
        if (FAILED(hr) || !obj) {
            printf("AssocCreateForClasses: %s -> %s, object %s\n", assocclass_name[ac],
                   hrname(hr, b), obj ? "present" : "absent");
            continue;
        }
        q = (IQueryAssociations *)obj;
        if (ac == 8 || ac == 9) {
            /* FOLDER and STAR read machine-wide data: only the result is printed. */
            printf("AssocCreateForClasses: %s -> %s, object present\n", assocclass_name[ac], hrname(hr, b));
        } else {
            hr = get_command(q, out, 1024);
            printf("AssocCreateForClasses: %s -> %s, command ", assocclass_name[ac], hrname(S_OK, b));
            printf("\"%ls\" (GetString %s)\n", out, hrname(hr, b));
        }
        q->lpVtbl->Release(q);
        q = NULL;
    }

    /* A ProgID object for the string and key loops. */
    e.ac = ASSOCCLASS_PROGID_STR;
    e.hkClass = NULL;
    e.pszClass = L"R2ShellTest.Doc";
    obj = NULL;
    hr = f(&e, 1, &IID_IQueryAssociations, (void **)&obj);
    printf("AssocCreateForClasses: ProgID object -> %s\n", hrname(hr, b));
    if (SUCCEEDED(hr) && obj) {
        qdoc = (IQueryAssociations *)obj;
        for (s = 0; s <= 24; s++) {
            cch = 1024;
            out[0] = 0;
            hr = qdoc->lpVtbl->GetString(qdoc, 0, (ASSOCSTR)s, L"open", out, &cch);
            if (hr == S_OK)
                printf("AssocCreateForClasses: %s -> S_OK, \"%ls\"\n", assocstr_name[s], out);
            else
                printf("AssocCreateForClasses: %s -> %s\n", assocstr_name[s], hrname(hr, b));
        }
        /* Too small buffer: required length written back, buffer check. */
        cch = 4;
        out[0] = L'#';
        hr = qdoc->lpVtbl->GetString(qdoc, 0, ASSOCSTR_COMMAND, L"open", out, &cch);
        printf("AssocCreateForClasses: ASSOCSTR_COMMAND with 4 chars -> %s, cch after %lu\n",
               hrname(hr, b), (unsigned long)cch);
        cch = 0;
        hr = qdoc->lpVtbl->GetString(qdoc, 0, ASSOCSTR_COMMAND, L"open", NULL, &cch);
        printf("AssocCreateForClasses: ASSOCSTR_COMMAND with NULL buffer -> %s\n", hrname(hr, b));
        /* GetKey over every ASSOCKEY value. */
        for (k = 0; k <= 5; k++) {
            HKEY hk = NULL;
            hr = qdoc->lpVtbl->GetKey(qdoc, 0, (ASSOCKEY)k, L"open", &hk);
            if (SUCCEEDED(hr) && hk)
                printf("AssocCreateForClasses: %s -> %s, key present\n", assockey_name[k], hrname(hr, b));
            else
                printf("AssocCreateForClasses: %s -> %s, key %s\n", assockey_name[k], hrname(hr, b),
                       hk ? "present" : "absent");
            if (hk)
                RegCloseKey(hk);
        }
        qdoc->lpVtbl->Release(qdoc);
        qdoc = NULL;
    }

    /* Array handling: one or two elements, fallback order, count zero. */
    memset(el, 0, sizeof el);
    el[0].ac = ASSOCCLASS_PROGID_STR;
    el[0].pszClass = L"R2ShellTest.Missing";
    el[1].ac = ASSOCCLASS_PROGID_STR;
    el[1].pszClass = L"R2ShellTest.Doc";
    obj = NULL;
    hr = f(el, 2, &IID_IQueryAssociations, (void **)&obj);
    printf("AssocCreateForClasses: missing then real ProgID -> %s", hrname(hr, b));
    if (SUCCEEDED(hr) && obj) {
        q = (IQueryAssociations *)obj;
        hr = get_command(q, out, 1024);
        printf(", command \"%ls\" (%s)\n", out, hrname(hr, b));
        q->lpVtbl->Release(q);
        q = NULL;
    } else {
        printf("\n");
    }
    obj = NULL;
    hr = f(el, 0, &IID_IQueryAssociations, (void **)&obj);
    printf("AssocCreateForClasses: count zero -> %s, object %s\n", hrname(hr, b), obj ? "present" : "absent");
    if (obj) {
        ((IUnknown *)obj)->lpVtbl->Release((IUnknown *)obj);
        obj = NULL;
    }
    obj = NULL;
    hr = f(el, 2, &IID_IUnknown, (void **)&obj);
    printf("AssocCreateForClasses: riid IUnknown -> %s, object %s\n", hrname(hr, b), obj ? "present" : "absent");
    if (obj)
        ((IUnknown *)obj)->lpVtbl->Release((IUnknown *)obj);

    /* Wrong interface: the output must be left alone or cleared by the call. */
    ppv = (void *)(ULONG_PTR)SENTINEL;
    hr = f(el, 2, &IID_IDefaultExtractIconInit, &ppv);
    printf("AssocCreateForClasses: riid IDefaultExtractIconInit -> %s, ppv %s\n", hrname(hr, b),
           ppv == NULL ? "NULL" : (ppv == (void *)(ULONG_PTR)SENTINEL ? "unchanged" : "other"));

    if (hdoc) RegCloseKey(hdoc);
    if (hclsid) RegCloseKey(hclsid);
    if (happ) RegCloseKey(happ);
    classes_cleanup();
}

static void test_drive_media(fn_GDM f)
{
    static const wchar_t *const drives[] = { L"C:\\", L"c:\\", L"C:", L"C", L"", L"ZZ:\\" };
    DWORD media, first = 0;
    HRESULT hr;
    char b[32];
    size_t i;

    for (i = 0; i < sizeof drives / sizeof drives[0]; i++) {
        media = SENTINEL;
        hr = f(drives[i], &media);
        if (SUCCEEDED(hr)) {
            printf("SHGetDriveMedia: \"%ls\" -> %s, media 0x%08lx", drives[i], hrname(hr, b), (unsigned long)media);
            print_media_flags(media);
            printf("\n");
        } else if (media == SENTINEL) {
            printf("SHGetDriveMedia: \"%ls\" -> %s, media unchanged\n", drives[i], hrname(hr, b));
        } else {
            printf("SHGetDriveMedia: \"%ls\" -> %s, media set to 0x%08lx\n", drives[i], hrname(hr, b),
                   (unsigned long)media);
        }
    }
    /* Same drive asked again gives the same answer. */
    media = SENTINEL;
    hr = f(L"C:\\", &media);
    first = media;
    hr = f(L"C:\\", &media);
    printf("SHGetDriveMedia: repeat call on \"C:\\\" -> %s, %s\n", hrname(hr, b),
           media == first ? "same value" : "different value");
}

static void test_extract_icon(fn_SCDEI f)
{
    IDefaultExtractIconInit *dxi = NULL;
    IExtractIconW *ei = NULL;
    IUnknown *obj = NULL;
    void *ppv;
    HRESULT hr;
    char b[32];
    unsigned int bits;
    int bad = 0;

    hr = f(&IID_IDefaultExtractIconInit, (void **)&dxi);
    printf("SHCreateDefaultExtractIcon: IDefaultExtractIconInit -> %s, object %s\n", hrname(hr, b),
           dxi ? "present" : "absent");
    if (SUCCEEDED(hr) && dxi) {
        /* Every single flag value of the 8-bit range; only the unusual answers are printed. */
        for (bits = 0; bits < 256; bits++) {
            hr = dxi->lpVtbl->SetFlags(dxi, bits);
            if (hr != S_OK) {
                bad++;
                printf("SHCreateDefaultExtractIcon: SetFlags 0x%02x -> %s\n", bits, hrname(hr, b));
            }
        }
        printf("SHCreateDefaultExtractIcon: SetFlags loop done, %d unusual results\n", bad);
        hr = dxi->lpVtbl->SetNormalIcon(dxi, L"r2shell.dll", 1);
        printf("SHCreateDefaultExtractIcon: SetNormalIcon -> %s\n", hrname(hr, b));
        hr = dxi->lpVtbl->QueryInterface(dxi, &IID_IExtractIconW, (void **)&ei);
        printf("SHCreateDefaultExtractIcon: QueryInterface IExtractIconW -> %s, object %s\n", hrname(hr, b),
               ei ? "present" : "absent");
        if (ei)
            ((IUnknown *)ei)->lpVtbl->Release((IUnknown *)ei);
        dxi->lpVtbl->Release(dxi);
        dxi = NULL;
    }

    obj = NULL;
    hr = f(&IID_IUnknown, (void **)&obj);
    printf("SHCreateDefaultExtractIcon: riid IUnknown -> %s, object %s\n", hrname(hr, b), obj ? "present" : "absent");
    if (obj)
        obj->lpVtbl->Release(obj);

    obj = NULL;
    hr = f(&IID_IExtractIconW, (void **)&obj);
    printf("SHCreateDefaultExtractIcon: riid IExtractIconW -> %s, object %s\n", hrname(hr, b), obj ? "present" : "absent");
    if (obj)
        obj->lpVtbl->Release(obj);

    ppv = (void *)(ULONG_PTR)SENTINEL;
    hr = f(&IID_IShellFolder, &ppv);
    printf("SHCreateDefaultExtractIcon: riid IShellFolder -> %s, ppv %s\n", hrname(hr, b),
           ppv == NULL ? "NULL" : (ppv == (void *)(ULONG_PTR)SENTINEL ? "unchanged" : "other"));
}

static void mail_cleanup(void)
{
    RegDeleteTreeW(HKEY_CURRENT_USER, MAIL_KEY);
}

static void test_mail(fn_MGET g, fn_MSET s, fn_MENUM e)
{
    DWORD count = 0;
    FILETIME ft, future;
    SYSTEMTIME st;
    wchar_t cmd[512], addr[256], buf[8];
    DWORD total = 0;
    HRESULT hr;
    char b[32];
    int i, idx = -1;

    mail_cleanup();

    /* Setting: bad arguments, then a good value. */
    hr = s(NULL, 5, CMD_TXT);
    printf("SHSetUnreadMailCountW: NULL address -> %s\n", hrname(hr, b));
    hr = s(L"", 5, CMD_TXT);
    printf("SHSetUnreadMailCountW: empty address -> %s\n", hrname(hr, b));
    hr = s(MAIL_ADDR, 5, NULL);
    printf("SHSetUnreadMailCountW: NULL command -> %s\n", hrname(hr, b));
    hr = s(MAIL_ADDR, 5, CMD_TXT);
    printf("SHSetUnreadMailCountW: count 5 -> %s\n", hrname(hr, b));

    /* Read back: count, timestamp and command. */
    cmd[0] = 0;
    ft.dwLowDateTime = 0;
    ft.dwHighDateTime = 0;
    count = SENTINEL;
    hr = g(HKEY_CURRENT_USER, MAIL_ADDR, &count, &ft, cmd, 512);
    printf("SHGetUnreadMailCountW: read address -> %s, count %lu, timestamp %s, command %s\n",
           hrname(hr, b), (unsigned long)count,
           (ft.dwLowDateTime || ft.dwHighDateTime) ? "set" : "zero",
           wcscmp(cmd, CMD_TXT) == 0 ? "same" : "different");

    /* Failed set leaves the stored count alone. */
    hr = s(MAIL_ADDR, 9, NULL);
    count = SENTINEL;
    g(HKEY_CURRENT_USER, MAIL_ADDR, &count, NULL, NULL, 0);
    printf("SHSetUnreadMailCountW: failed set with NULL command, stored count now %lu\n", (unsigned long)count);

    /* Zero, all ones and empty command. */
    s(MAIL_ADDR, 0, CMD_TXT);
    count = SENTINEL;
    hr = g(HKEY_CURRENT_USER, MAIL_ADDR, &count, NULL, NULL, 0);
    printf("SHGetUnreadMailCountW: after count 0 -> %s, count %lu\n", hrname(hr, b), (unsigned long)count);
    s(MAIL_ADDR, 0xFFFFFFFFUL, CMD_TXT);
    count = SENTINEL;
    hr = g(HKEY_CURRENT_USER, MAIL_ADDR, &count, NULL, NULL, 0);
    printf("SHGetUnreadMailCountW: after count 0xffffffff -> %s, count 0x%08lx\n", hrname(hr, b), (unsigned long)count);
    hr = s(MAIL_ADDR, 7, L"");
    printf("SHSetUnreadMailCountW: empty command -> %s\n", hrname(hr, b));
    cmd[0] = L'x';
    cmd[1] = 0;
    hr = g(HKEY_CURRENT_USER, MAIL_ADDR, NULL, NULL, cmd, 512);
    printf("SHGetUnreadMailCountW: command only, NULL count -> %s, command \"%ls\"\n", hrname(hr, b), cmd);
    s(MAIL_ADDR, 5, CMD_TXT);

    /* Get: unknown address, bad buffers, NULL count. */
    count = SENTINEL;
    hr = g(HKEY_CURRENT_USER, L"r2shell-unknown@example.invalid", &count, NULL, NULL, 0);
    printf("SHGetUnreadMailCountW: unknown address -> %s, count %s\n", hrname(hr, b),
           count == SENTINEL ? "unchanged" : "changed");
    hr = g(HKEY_CURRENT_USER, MAIL_ADDR, NULL, NULL, NULL, 0);
    printf("SHGetUnreadMailCountW: NULL count pointer -> %s\n", hrname(hr, b));
    buf[0] = L'#';
    buf[1] = 0;
    hr = g(HKEY_CURRENT_USER, MAIL_ADDR, &count, NULL, buf, 1);
    printf("SHGetUnreadMailCountW: command buffer of one char -> %s, buffer %s\n", hrname(hr, b),
           buf[0] == L'#' ? "unchanged" : (buf[0] == 0 ? "empty" : "written"));
    buf[0] = L'#';
    hr = g(HKEY_CURRENT_USER, MAIL_ADDR, &count, NULL, buf, 0);
    printf("SHGetUnreadMailCountW: command buffer length zero -> %s, buffer %s\n", hrname(hr, b),
           buf[0] == L'#' ? "unchanged" : "written");
    hr = g(NULL, MAIL_ADDR, &count, NULL, NULL, 0);
    printf("SHGetUnreadMailCountW: NULL hKeyUser with address -> %s, count %s\n", hrname(hr, b),
           count == SENTINEL ? "unchanged" : "read");

    /* Total: NULL address, filter from a far future date must count nothing. */
    hr = g(HKEY_CURRENT_USER, NULL, &total, NULL, NULL, 0);
    printf("SHGetUnreadMailCountW: total of all accounts -> %s\n", hrname(hr, b));
    memset(&st, 0, sizeof st);
    st.wYear = 2099;
    st.wMonth = 1;
    st.wDay = 1;
    SystemTimeToFileTime(&st, &future);
    total = SENTINEL;
    hr = g(HKEY_CURRENT_USER, NULL, &total, &future, NULL, 0);
    printf("SHGetUnreadMailCountW: filter in 2099 -> %s, total %s\n", hrname(hr, b),
           total == 0 ? "zero" : (total == SENTINEL ? "unchanged" : "not zero"));
    hr = g(HKEY_CURRENT_USER, NULL, &total, NULL, cmd, 512);
    printf("SHGetUnreadMailCountW: total with command buffer -> %s\n", hrname(hr, b));

    /* Enumerate: our own address must be listed; past the end is an error. */
    for (i = 0; i < 4096; i++) {
        addr[0] = 0;
        hr = e(HKEY_CURRENT_USER, (DWORD)i, addr, 256);
        if (FAILED(hr))
            break;
        if (wcscmp(addr, MAIL_ADDR) == 0)
            idx = i;
    }
    printf("SHEnumerateUnreadMailAccountsW: test account listed -> %s\n", idx >= 0 ? "yes" : "no");
    printf("SHEnumerateUnreadMailAccountsW: first failing index -> %s\n", hrname(hr, b));
    hr = e(NULL, 0, addr, 256);
    printf("SHEnumerateUnreadMailAccountsW: NULL hKeyUser -> %s\n", hrname(hr, b));
    hr = e(HKEY_CURRENT_USER, 0xFFFFFFFFUL, addr, 256);
    printf("SHEnumerateUnreadMailAccountsW: index 0xffffffff -> %s\n", hrname(hr, b));
    if (idx >= 0) {
        buf[0] = L'#';
        buf[1] = 0;
        hr = e(HKEY_CURRENT_USER, (DWORD)idx, buf, 1);
        printf("SHEnumerateUnreadMailAccountsW: buffer of one char -> %s, buffer %s\n", hrname(hr, b),
               buf[0] == L'#' ? "unchanged" : (buf[0] == 0 ? "empty" : "written"));
        hr = e(HKEY_CURRENT_USER, (DWORD)idx, addr, 0);
        printf("SHEnumerateUnreadMailAccountsW: buffer length zero -> %s\n", hrname(hr, b));
    }

    {
        HKEY hk = NULL;
        int there = RegOpenKeyExW(HKEY_CURRENT_USER, MAIL_KEY, 0, KEY_READ, &hk) == ERROR_SUCCESS;
        if (hk)
            RegCloseKey(hk);
        printf("SHSetUnreadMailCountW: test entry at the expected registry place -> %s\n", there ? "yes" : "no");
    }
    mail_cleanup();
}

static void read_videos_path(fn_KGET g, const GUID *fid, wchar_t *dst, size_t n, HRESULT *phr)
{
    PWSTR p = NULL;
    HRESULT hr = g(fid, 0, NULL, &p);
    dst[0] = 0;
    if (SUCCEEDED(hr) && p) {
        wcsncpy(dst, p, n - 1);
        dst[n - 1] = 0;
    }
    if (p)
        CoTaskMemFree(p);
    *phr = hr;
}

static void test_known_folder(fn_KSET set, fn_KGET get)
{
    static const GUID bogus = {0x6F0C4A5E, 0x1B2D, 0x4C3E, {0x8F, 0x90, 0xA1, 0xB2, 0xC3, 0xD4, 0xE5, 0xF6}};
    wchar_t saved[1024], now[1024], tmp[MAX_PATH], base[MAX_PATH], missing[MAX_PATH + 16];
    wchar_t longp[420];
    static const GUID *const cands[] = { &FOLDERID_Documents, &FOLDERID_Desktop, &FOLDERID_Music, &FOLDERID_Videos };
    static const char *const cand_name[] = { "Documents", "Desktop", "Music", "Videos" };
    const GUID *fid = NULL;
    HRESULT hr, rd = E_FAIL;
    char b[32];
    DWORD bits;
    int same, k, bad = 0;
    size_t c;

    /* The first per-user known folder that can be read is the test folder. */
    for (c = 0; c < sizeof cands / sizeof cands[0]; c++) {
        read_videos_path(get, cands[c], saved, 1024, &rd);
        if (SUCCEEDED(rd)) {
            fid = cands[c];
            break;
        }
    }
    if (!fid) {
        printf("SHSetKnownFolderPath: no candidate folder can be read -> %s, test skipped\n", hrname(rd, b));
        return;
    }
    printf("SHSetKnownFolderPath: test folder is the %s known folder\n", cand_name[c]);

    GetTempPathW(MAX_PATH, tmp);
    wcscpy(base, tmp);
    wcscat(base, L"r2shell_kf_test");
    CreateDirectoryW(base, NULL);
    wcscpy(missing, base);
    wcscat(missing, L"\\missing");

    hr = set(&bogus, 0, NULL, base);
    printf("SHSetKnownFolderPath: unknown folder ID -> %s\n", hrname(hr, b));

    hr = set(fid, 0, NULL, L"");
    printf("SHSetKnownFolderPath: test folder, empty path -> %s\n", hrname(hr, b));

    hr = set(fid, 0, NULL, base);
    read_videos_path(get, fid, now, 1024, &rd);
    printf("SHSetKnownFolderPath: test folder, existing folder -> %s, read back %s\n", hrname(hr, b),
           wcscmp(now, base) == 0 ? "same" : "different");

    hr = set(fid, KF_FLAG_DONT_UNEXPAND, NULL, base);
    printf("SHSetKnownFolderPath: test folder, KF_FLAG_DONT_UNEXPAND -> %s\n", hrname(hr, b));

    hr = set(fid, 0, NULL, missing);
    read_videos_path(get, fid, now, 1024, &rd);
    printf("SHSetKnownFolderPath: test folder, folder that does not exist -> %s, read back %s\n", hrname(hr, b),
           wcscmp(now, missing) == 0 ? "same" : "different");
    RemoveDirectoryW(missing);

    hr = set(fid, 0, NULL, base);
    wcscpy(now, base);
    wcscat(now, L"\\");
    hr = set(fid, 0, NULL, now);
    printf("SHSetKnownFolderPath: test folder, trailing backslash -> %s\n", hrname(hr, b));

    wcscpy(longp, base);
    wcscat(longp, L"\\");
    for (k = 0; k < 300; k++)
        wcscat(longp, L"a");
    hr = set(fid, 0, NULL, longp);
    printf("SHSetKnownFolderPath: test folder, path longer than MAX_PATH -> %s\n", hrname(hr, b));

    hr = set(fid, 0, NULL, base);
    for (bits = 0; bits < 32; bits++) {
        hr = set(fid, 1UL << bits, NULL, base);
        if (hr != S_OK) {
            bad++;
            printf("SHSetKnownFolderPath: test folder, flag 0x%08lx -> %s\n", (unsigned long)(1UL << bits), hrname(hr, b));
        }
    }
    hr = set(fid, 0xFFFFFFFFUL, NULL, base);
    printf("SHSetKnownFolderPath: test folder, all flag bits -> %s\n", hrname(hr, b));
    printf("SHSetKnownFolderPath: single flag loop done, %d unusual results\n", bad);

    /* Put the original path back and check it. */
    hr = set(fid, 0, NULL, saved);
    read_videos_path(get, fid, now, 1024, &rd);
    same = wcscmp(now, saved) == 0;
    printf("SHSetKnownFolderPath: restore original test folder path -> %s, restored %s\n", hrname(hr, b),
           same ? "yes" : "no");

    RemoveDirectoryW(base);
}

int main(void)
{
    HMODULE shell;
    HANDLE lock;
    DWORD wait;
    HRESULT co;
    fn_ACFC acfc;
    fn_GDM gdm;
    fn_KSET kset;
    fn_KGET kget;
    fn_SCDEI scdei;
    fn_MGET mget;
    fn_MSET mset;
    fn_MENUM menum;

    setvbuf(stdout, NULL, _IONBF, 0);
    /* One run at a time: the 32 and 64 bit runs share the user's registry and folders. */
    lock = CreateMutexW(NULL, FALSE, L"Local\\r2shell_lane21_test");
    wait = lock ? WaitForSingleObject(lock, 25000) : WAIT_FAILED;
    if (wait != WAIT_OBJECT_0 && wait != WAIT_ABANDONED) {
        printf("SHGetDriveMedia: test lock not taken, nothing run\n");
        return 1;
    }
    co = CoInitializeEx(NULL, COINIT_APARTMENTTHREADED);
    shell = LoadLibraryA("shell32.dll");
    if (!shell) {
        printf("shell32: missing\n");
        return 1;
    }

    acfc = (fn_ACFC)GetProcAddress(shell, "AssocCreateForClasses");
    if (!acfc) printf("AssocCreateForClasses: missing\n");
    else test_assoc(acfc);

    gdm = (fn_GDM)GetProcAddress(shell, "SHGetDriveMedia");
    if (!gdm) printf("SHGetDriveMedia: missing\n");
    else test_drive_media(gdm);

    kset = (fn_KSET)GetProcAddress(shell, "SHSetKnownFolderPath");
    kget = (fn_KGET)GetProcAddress(shell, "SHGetKnownFolderPath");
    if (!kset) printf("SHSetKnownFolderPath: missing\n");
    else if (!kget) printf("SHSetKnownFolderPath: missing reader\n");
    else test_known_folder(kset, kget);

    scdei = (fn_SCDEI)GetProcAddress(shell, "SHCreateDefaultExtractIcon");
    if (!scdei) printf("SHCreateDefaultExtractIcon: missing\n");
    else test_extract_icon(scdei);

    mget = (fn_MGET)GetProcAddress(shell, "SHGetUnreadMailCountW");
    mset = (fn_MSET)GetProcAddress(shell, "SHSetUnreadMailCountW");
    menum = (fn_MENUM)GetProcAddress(shell, "SHEnumerateUnreadMailAccountsW");
    if (!mget) printf("SHGetUnreadMailCountW: missing\n");
    if (!mset) printf("SHSetUnreadMailCountW: missing\n");
    if (!menum) printf("SHEnumerateUnreadMailAccountsW: missing\n");
    if (mget && mset && menum)
        test_mail(mget, mset, menum);

    classes_cleanup();
    mail_cleanup();
    if (SUCCEEDED(co))
        CoUninitialize();
    ReleaseMutex(lock);
    CloseHandle(lock);
    return 0;
}
