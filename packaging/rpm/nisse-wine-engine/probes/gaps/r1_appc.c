/* SPDX-License-Identifier: LGPL-2.1-or-later */
/* Tests the userenv AppContainer profile functions. */
#include <windows.h>
#include <objbase.h>
#include <sddl.h>
#include <bcrypt.h>
#include <stdio.h>
#include <string.h>
#include <wchar.h>

typedef HRESULT (WINAPI *derive_fn)(PCWSTR, PSID *);
typedef HRESULT (WINAPI *create_fn)(PCWSTR, PCWSTR, PCWSTR, PSID_AND_ATTRIBUTES, DWORD, PSID *);
typedef HRESULT (WINAPI *delete_fn)(PCWSTR);
typedef HRESULT (WINAPI *folder_fn)(PCWSTR, PWSTR *);

static derive_fn p_derive;
static create_fn p_create;
static delete_fn p_delete;
static folder_fn p_folder;

/* Marker values that show whether a call touched an output pointer. */
#define SENT_SID  ((PSID)(ULONG_PTR)1)
#define SENT_PATH ((PWSTR)(ULONG_PTR)1)

static wchar_t name64[65], name65[66];
static wchar_t disp256[257], disp511[512], disp512[513], disp513[514];
static wchar_t desc1024[1025], desc2047[2048], desc2048[2049], desc2049[2050];



/* Short name for an HRESULT, or "other" when not in this list. */
static wchar_t run_tag[24];
#define NM_MAX 256
#define NM_LEN 128
static wchar_t nm_buf[NM_MAX][NM_LEN];
static size_t nm_count;

/* Makes the run tag from the tick count, so names never repeat between runs. */
static void make_tag(void)
{
    DWORD v = GetTickCount();
    wchar_t digits[16];
    int k = 0, j = 0;

    do { digits[k++] = L'0' + (wchar_t)(v % 10); v /= 10; } while (v);
    run_tag[j++] = L't';
    while (k) run_tag[j++] = digits[--k];
    run_tag[j] = 0;
}

/* Returns base with the run tag in front; every returned name is remembered for cleanup. */
static const wchar_t *tagged(const wchar_t *base)
{
    wchar_t *b = nm_buf[nm_count % NM_MAX];

    nm_count++;
    wcscpy(b, run_tag);
    wcscat(b, L"_");
    wcscat(b, base);
    return b;
}

/* Fills dst with the run tag, an underscore and b up to total characters. */
static void build_long(wchar_t *dst, size_t total)
{
    size_t i, p;

    wcscpy(dst, run_tag);
    wcscat(dst, L"_");
    p = wcslen(dst);
    for (i = p; i < total; i++) dst[i] = L'b';
    dst[total] = 0;
}

static const char *hr_name(HRESULT hr)
{
    switch ((unsigned long)hr)
    {
    case 0x00000000UL: return "S_OK";
    case 0x80070057UL: return "E_INVALIDARG";
    case 0x80070005UL: return "E_ACCESSDENIED";
    case 0x80004003UL: return "E_POINTER";
    case 0x80004001UL: return "E_NOTIMPL";
    case 0x800700B7UL: return "ERROR_ALREADY_EXISTS";
    case 0x80070002UL: return "ERROR_FILE_NOT_FOUND";
    case 0x80070032UL: return "ERROR_NOT_SUPPORTED";
    default: return "other";
    }
}

static const char *out_state(const void *v, const void *sentinel)
{
    if (v == sentinel) return "unchanged";
    if (!v) return "NULL";
    return "set";
}

static void fill(wchar_t *dst, size_t len, wchar_t c)
{
    size_t i;
    for (i = 0; i < len; i++) dst[i] = c;
    dst[len] = 0;
}

static void print_sid(const char *label, PSID sid)
{
    wchar_t *str = NULL;
    if (ConvertSidToStringSidW(sid, &str))
    {
        printf("%s%ls\n", label, str);
        LocalFree(str);
    }
}

static void lower_copy(const wchar_t *src, wchar_t *dst)
{
    for (; *src; src++, dst++)
        *dst = (*src >= L'A' && *src <= L'Z') ? *src + 32 : *src;
    *dst = 0;
}

static void upper_copy(const wchar_t *src, wchar_t *dst)
{
    for (; *src; src++, dst++)
        *dst = (*src >= L'a' && *src <= L'z') ? *src - 32 : *src;
    *dst = 0;
}

/* One-shot SHA-256 of a buffer. */
static BOOL sha256(const void *in, ULONG len, BYTE *out)
{
    BCRYPT_ALG_HANDLE alg = NULL;
    NTSTATUS st;

    if (BCryptOpenAlgorithmProvider(&alg, BCRYPT_SHA256_ALGORITHM, NULL, 0))
        return FALSE;
    st = BCryptHash(alg, NULL, 0, (PUCHAR)in, len, out, 32);
    BCryptCloseAlgorithmProvider(alg, 0);
    return st == 0;
}

/* Do the RIDs after the leading 2 equal little-endian DWORDs of the digest? */
static int digest_matches(PSID sid, const BYTE *dig)
{
    UCHAR *cnt = GetSidSubAuthorityCount(sid);
    DWORD n, m, i, v;

    if (!cnt) return 0;
    n = *cnt;
    if (n < 2 || *GetSidSubAuthority(sid, 0) != 2) return 0;
    m = n - 1;
    if (m > 8) return 0;
    for (i = 0; i < m; i++)
    {
        memcpy(&v, dig + 4 * i, 4);
        if (*GetSidSubAuthority(sid, 1 + i) != v) return 0;
    }
    return 1;
}

static void try_candidate(const char *label, PSID sid, const void *in, ULONG len, int *found)
{
    BYTE dig[32];
    int ok = sha256(in, len, dig) && digest_matches(sid, dig);

    printf("  hash candidate %s: %s\n", label, ok ? "match" : "no match");
    if (ok) *found = 1;
}

/* Tries a few plain SHA-256 encodings of the name against the derived SID. */
static void check_hash(PSID sid, const wchar_t *name)
{
    wchar_t lo[80], up[80];
    char utf8[256];
    size_t len = wcslen(name);
    int n, found = 0;
    UCHAR *cnt = GetSidSubAuthorityCount(sid);

    printf("  RIDs after the leading 2: %u\n", cnt ? (unsigned)*cnt - 1 : 0u);
    lower_copy(name, lo);
    upper_copy(name, up);
    try_candidate("utf16-lower", sid, lo, (ULONG)(len * 2), &found);
    try_candidate("utf16-lower-nul", sid, lo, (ULONG)((len + 1) * 2), &found);
    try_candidate("utf16-as-given", sid, name, (ULONG)(len * 2), &found);
    try_candidate("utf16-upper", sid, up, (ULONG)(len * 2), &found);
    n = WideCharToMultiByte(CP_UTF8, 0, lo, -1, utf8, sizeof(utf8), NULL, NULL);
    if (n > 0) try_candidate("utf8-lower", sid, utf8, (ULONG)(n - 1), &found);
    n = WideCharToMultiByte(CP_UTF8, 0, name, -1, utf8, sizeof(utf8), NULL, NULL);
    if (n > 0) try_candidate("utf8-as-given", sid, utf8, (ULONG)(n - 1), &found);
    printf("  hash: %s\n", found ? "one candidate matched" : "no candidate matched");
}

/* Calls DeriveAppContainerSidFromAppContainerName and prints one line; keeps the SID if asked. */
static void derive_case(const char *label, const wchar_t *name, PSID *keep)
{
    PSID out = SENT_SID;
    HRESULT hr = p_derive(name, &out);
    int ok = SUCCEEDED(hr) && out && out != SENT_SID;

    printf("Derive %s: %s (0x%08lX), out %s", label, hr_name(hr), (unsigned long)hr,
           out_state(out, SENT_SID));
    if (ok) printf(", sid %s", IsValidSid(out) ? "valid" : "invalid");
    printf("\n");

    if (keep) *keep = ok ? out : NULL;
    else if (ok) FreeSid(out);
}

/* Deletes a profile used only for setup and cleanup; retries while its folder is still busy. */
static HRESULT drop_profile(const wchar_t *name, int tries)
{
    HRESULT hr = S_OK;
    int n;

    for (n = 0; n < tries; n++)
    {
        hr = p_delete(name);
        if (hr != HRESULT_FROM_WIN32(ERROR_DIR_NOT_EMPTY)) break;
        Sleep(200);
    }
    return hr;
}

/* Deletes every profile this run may have created. */
static void drop_all(int tries)
{
    size_t i, n = nm_count < NM_MAX ? nm_count : NM_MAX;

    for (i = 0; i < n; i++)
        drop_profile(nm_buf[i], tries);
}

static void test_derive(void)
{
    PSID a = NULL, same = NULL, upper = NULL, other = NULL;
    PSID out = SENT_SID;
    HRESULT hr;

    if (!p_derive) return;

    derive_case("normal name", L"r1_appc_test_a", &a);
    if (a)
    {
        print_sid("  sid: ", a);
        check_hash(a, L"r1_appc_test_a");
    }
    derive_case("same name again", L"r1_appc_test_a", &same);
    if (a && same) printf("  same sid as first: %s\n", EqualSid(a, same) ? "yes" : "no");
    derive_case("upper-case name", L"R1_APPC_TEST_A", &upper);
    if (a && upper) printf("  same sid as lower-case: %s\n", EqualSid(a, upper) ? "yes" : "no");
    derive_case("other name", L"r1_appc_test_b", &other);
    if (a && other) printf("  same sid as first: %s\n", EqualSid(a, other) ? "yes" : "no");

    derive_case("empty name", L"", NULL);
    derive_case("NULL name", NULL, NULL);

    hr = p_derive(L"r1_appc_test_a", NULL);
    printf("Derive NULL out pointer: %s (0x%08lX)\n", hr_name(hr), (unsigned long)hr);

    derive_case("name with space", L"r1 appc", NULL);
    derive_case("name with slash", L"r1/appc", NULL);
    derive_case("name with non-ASCII", L"r1_\x00e9", NULL);
    derive_case("name with dash and dot", L"r1-appc.test", NULL);
    derive_case("64-character name", name64, NULL);
    derive_case("65-character name", name65, NULL);

    /* Output stays unchanged after a failure: check one failing call directly. */
    out = SENT_SID;
    hr = p_derive(name65, &out);
    printf("Derive 65-character name output: %s\n", out_state(out, SENT_SID));
    (void)hr;

    if (a) FreeSid(a);
    if (same) FreeSid(same);
    if (upper) FreeSid(upper);
    if (other) FreeSid(other);
}

/* Calls CreateAppContainerProfile, prints one line, and frees any SID returned. */
static void create_case(const char *label, const wchar_t *name, const wchar_t *disp,
                        const wchar_t *desc, SID_AND_ATTRIBUTES *caps, DWORD count)
{
    PSID out = SENT_SID;
    HRESULT hr = p_create(name, disp, desc, caps, count, &out);
    int ok = SUCCEEDED(hr) && out && out != SENT_SID;

    printf("Create %s: %s (0x%08lX), out %s", label, hr_name(hr), (unsigned long)hr,
           out_state(out, SENT_SID));
    if (ok) printf(", sid %s", IsValidSid(out) ? "valid" : "invalid");
    printf("\n");
    if (ok) FreeSid(out);
}

static void test_create(void)
{
    PSID made = SENT_SID, derived = NULL;
    HRESULT hr;
    PSID capsid = NULL;
    SID_AND_ATTRIBUTES cap[1];

    if (!p_create) return;

    hr = p_create(tagged(L"r1_appc_test_create"), L"Display", L"Description", NULL, 0, &made);
    printf("Create normal: %s (0x%08lX), out %s\n", hr_name(hr), (unsigned long)hr,
           out_state(made, SENT_SID));
    if (SUCCEEDED(hr) && made && made != SENT_SID)
    {
        if (p_derive && SUCCEEDED(p_derive(tagged(L"r1_appc_test_create"), &derived)) && derived)
        {
            printf("  sid equals derived sid: %s\n", EqualSid(made, derived) ? "yes" : "no");
            FreeSid(derived);
        }
        FreeSid(made);
    }

    create_case("same name again", tagged(L"r1_appc_test_create"), L"Display", L"Description", NULL, 0);
    create_case("upper-case of existing name", tagged(L"R1_APPC_TEST_CREATE"), L"Display", L"Description", NULL, 0);
    create_case("NULL display and description", tagged(L"r1_appc_test_nodisp"), NULL, NULL, NULL, 0);

    if (ConvertStringSidToSidW(L"S-1-15-3-1", &capsid))
    {
        cap[0].Sid = capsid;
        cap[0].Attributes = SE_GROUP_ENABLED;
        create_case("one capability", tagged(L"r1_appc_test_cap"), L"Display", L"Description", cap, 1);
        create_case("zero count with capability array", tagged(L"r1_appc_test_cap0"), L"Display", L"Description", cap, 0);
        LocalFree(capsid);
    }
    create_case("count 1 with NULL capabilities", tagged(L"r1_appc_test_capnull"), L"Display", L"Description", NULL, 1);

    create_case("64-character name", name64, L"Display", L"Description", NULL, 0);
    create_case("65-character name", name65, L"Display", L"Description", NULL, 0);
    create_case("name with space", tagged(L"r1 appc bad"), L"Display", L"Description", NULL, 0);
    create_case("NULL name", NULL, L"Display", L"Description", NULL, 0);
    create_case("empty name", L"", L"Display", L"Description", NULL, 0);
    create_case("display name 1 character", tagged(L"r1_appc_test_d1"), L"x", L"Description", NULL, 0);
    create_case("empty display name", tagged(L"r1_appc_test_dempty"), L"", L"Description", NULL, 0);
    create_case("display name 256 characters", tagged(L"r1_appc_test_d256"), disp256, L"Description", NULL, 0);
    create_case("display name 511 characters", tagged(L"r1_appc_test_d511"), disp511, L"Description", NULL, 0);
    create_case("display name 512 characters", tagged(L"r1_appc_test_disp512"), disp512, L"Description", NULL, 0);
    create_case("description 1 character", tagged(L"r1_appc_test_dd1"), L"Display", L"x", NULL, 0);
    create_case("description 1024 characters", tagged(L"r1_appc_test_desc1024"), L"Display", desc1024, NULL, 0);
    create_case("display name 513 characters", tagged(L"r1_appc_test_disp513"), disp513, L"Description", NULL, 0);
    create_case("description 2047 characters", tagged(L"r1_appc_test_desc2047"), L"Display", desc2047, NULL, 0);
    create_case("description 2048 characters", tagged(L"r1_appc_test_desc2048"), L"Display", desc2048, NULL, 0);
    create_case("description 2049 characters", tagged(L"r1_appc_test_desc2049"), L"Display", desc2049, NULL, 0);

    hr = p_create(tagged(L"r1_appc_test_nullout"), L"Display", L"Description", NULL, 0, NULL);
    printf("Create NULL out pointer: %s (0x%08lX)\n", hr_name(hr), (unsigned long)hr);
}

static HRESULT make_profile(const wchar_t *name)
{
    PSID s = SENT_SID;
    HRESULT hr = p_create(name, L"Display", L"Description", NULL, 0, &s);
    if (SUCCEEDED(hr) && s && s != SENT_SID) FreeSid(s);
    return hr;
}

static void test_delete(void)
{
    HRESULT hr;
    PSID sid = NULL;

    if (!p_delete) return;

    hr = p_delete(NULL);
    printf("Delete NULL name: %s (0x%08lX)\n", hr_name(hr), (unsigned long)hr);

    hr = p_delete(tagged(L"r1_appc_test_never"));
    printf("Delete never-created name: %s (0x%08lX)\n", hr_name(hr), (unsigned long)hr);

    if (p_create)
    {
        hr = make_profile(tagged(L"r1_appc_test_del"));
        printf("Delete setup create: %s (0x%08lX)\n", hr_name(hr), (unsigned long)hr);
    }
    hr = p_delete(tagged(L"r1_appc_test_del"));
    printf("Delete existing name: %s (0x%08lX)\n", hr_name(hr), (unsigned long)hr);
    hr = p_delete(tagged(L"r1_appc_test_del"));
    printf("Delete same name again: %s (0x%08lX)\n", hr_name(hr), (unsigned long)hr);

    hr = p_delete(name65);
    printf("Delete 65-character name: %s (0x%08lX)\n", hr_name(hr), (unsigned long)hr);
    hr = p_delete(L"");
    printf("Delete empty name: %s (0x%08lX)\n", hr_name(hr), (unsigned long)hr);
    hr = p_delete(tagged(L"r1 appc never"));
    printf("Delete never-created name with space: %s (0x%08lX)\n", hr_name(hr), (unsigned long)hr);

    if (p_derive && SUCCEEDED(p_derive(tagged(L"r1_appc_test_del"), &sid)) && sid)
    {
        printf("Derive after delete: sid %s\n", IsValidSid(sid) ? "valid" : "invalid");
        FreeSid(sid);
    }
}

static void test_folder(void)
{
    PWSTR path;
    HRESULT hr;
    PSID sid = NULL;
    wchar_t *sidstr = NULL;
    wchar_t *sidstr2 = NULL;
    wchar_t saved[MAX_PATH * 2];
    wchar_t second[MAX_PATH * 2];
    size_t len;
    int has_path = 0;

    if (!p_folder) return;
    saved[0] = 0;

    path = SENT_PATH;
    hr = p_folder(NULL, &path);
    printf("Folder NULL sid: %s (0x%08lX), out %s\n", hr_name(hr), (unsigned long)hr, out_state(path, SENT_PATH));

    path = SENT_PATH;
    hr = p_folder(L"S-1-15-2-1", NULL);
    printf("Folder NULL out pointer: %s (0x%08lX)\n", hr_name(hr), (unsigned long)hr);

    path = SENT_PATH;
    hr = p_folder(L"not a sid", &path);
    printf("Folder invalid string: %s (0x%08lX), out %s\n", hr_name(hr), (unsigned long)hr, out_state(path, SENT_PATH));

    path = SENT_PATH;
    hr = p_folder(L"", &path);
    printf("Folder empty string: %s (0x%08lX), out %s\n", hr_name(hr), (unsigned long)hr, out_state(path, SENT_PATH));

    path = SENT_PATH;
    hr = p_folder(L"S-1-5-18", &path);
    printf("Folder non-AppContainer SID: %s (0x%08lX), out %s\n", hr_name(hr), (unsigned long)hr, out_state(path, SENT_PATH));
    if (SUCCEEDED(hr) && path && path != SENT_PATH) CoTaskMemFree(path);

    path = SENT_PATH;
    hr = p_folder(L"S-1-15-2-1", &path);
    printf("Folder SID with too few subauthorities: %s (0x%08lX), out %s\n", hr_name(hr), (unsigned long)hr, out_state(path, SENT_PATH));
    if (SUCCEEDED(hr) && path && path != SENT_PATH) CoTaskMemFree(path);

    /* Existing container: create it, then ask for its folder. */
    if (p_create && p_derive)
    {
        hr = make_profile(tagged(L"r1_appc_test_folder"));
        printf("Folder setup create: %s (0x%08lX)\n", hr_name(hr), (unsigned long)hr);
        if (SUCCEEDED(hr) && SUCCEEDED(p_derive(tagged(L"r1_appc_test_folder"), &sid)) && sid)
        {
            ConvertSidToStringSidW(sid, &sidstr);
            if (sidstr)
            {
                path = SENT_PATH;
                hr = p_folder(sidstr, &path);
                printf("Folder existing container: %s (0x%08lX), out %s\n", hr_name(hr), (unsigned long)hr, out_state(path, SENT_PATH));
                if (SUCCEEDED(hr) && path && path != SENT_PATH)
                {
                    len = wcslen(path);
                    printf("  path is absolute: %s\n", (len > 2 && path[1] == L':') ? "yes" : "no");
                    printf("  path ends with AC folder: %s\n", (len >= 3 && wcscmp(path + len - 3, L"\\AC") == 0) ? "yes" : "no");
                    printf("  folder exists: %s\n", GetFileAttributesW(path) != INVALID_FILE_ATTRIBUTES ? "yes" : "no");
                    wcsncpy(saved, path, MAX_PATH * 2 - 1);
                    saved[MAX_PATH * 2 - 1] = 0;
                    has_path = 1;
                    CoTaskMemFree(path);
                }

                path = SENT_PATH;
                hr = p_folder(sidstr, &path);
                if (SUCCEEDED(hr) && path && path != SENT_PATH)
                {
                    wcsncpy(second, path, MAX_PATH * 2 - 1);
                    second[MAX_PATH * 2 - 1] = 0;
                    printf("Folder second call: %s, same path: %s\n", hr_name(hr), wcscmp(second, saved) == 0 ? "yes" : "no");
                    CoTaskMemFree(path);
                }
                else
                    printf("Folder second call: %s (0x%08lX)\n", hr_name(hr), (unsigned long)hr);
            }
        }
        if (sid) FreeSid(sid);
        sid = NULL;

        hr = p_delete(tagged(L"r1_appc_test_folder"));
        printf("Folder container delete: %s (0x%08lX)\n", hr_name(hr), (unsigned long)hr);
        if (has_path)
            printf("Folder after delete: %s\n", GetFileAttributesW(saved) != INVALID_FILE_ATTRIBUTES ? "still exists" : "gone");
        if (sidstr)
        {
            path = SENT_PATH;
            hr = p_folder(sidstr, &path);
            printf("Folder after delete call: %s (0x%08lX), out %s\n", hr_name(hr), (unsigned long)hr, out_state(path, SENT_PATH));
            if (SUCCEEDED(hr) && path && path != SENT_PATH) CoTaskMemFree(path);
            LocalFree(sidstr);
            sidstr = NULL;
        }
    }

    /* Folder for a name that was never created. */
    if (p_derive && SUCCEEDED(p_derive(tagged(L"r1_appc_test_nocreate"), &sid)) && sid)
    {
        ConvertSidToStringSidW(sid, &sidstr2);
        if (sidstr2)
        {
            path = SENT_PATH;
            hr = p_folder(sidstr2, &path);
            printf("Folder never-created container: %s (0x%08lX), out %s\n", hr_name(hr), (unsigned long)hr, out_state(path, SENT_PATH));
            if (SUCCEEDED(hr) && path && path != SENT_PATH)
            {
                printf("  folder exists: %s\n", GetFileAttributesW(path) != INVALID_FILE_ATTRIBUTES ? "yes" : "no");
                CoTaskMemFree(path);
            }
            LocalFree(sidstr2);
        }
        FreeSid(sid);
    }
}

int main(void)
{
    HMODULE m;

    make_tag();
    build_long(name64, 64);
    build_long(name65, 65);
    fill(disp256, 256, L'd');
    fill(disp511, 511, L'd');
    fill(disp512, 512, L'd');
    fill(disp513, 513, L'd');
    fill(desc1024, 1024, L'e');
    fill(desc2047, 2047, L'e');
    fill(desc2048, 2048, L'e');
    fill(desc2049, 2049, L'e');

    m = LoadLibraryA("userenv.dll");
    if (!m)
    {
        printf("userenv.dll: missing\n");
        return 1;
    }

    p_derive = (derive_fn)GetProcAddress(m, "DeriveAppContainerSidFromAppContainerName");
    p_create = (create_fn)GetProcAddress(m, "CreateAppContainerProfile");
    p_delete = (delete_fn)GetProcAddress(m, "DeleteAppContainerProfile");
    p_folder = (folder_fn)GetProcAddress(m, "GetAppContainerFolderPath");
    if (!p_derive) printf("DeriveAppContainerSidFromAppContainerName: missing\n");
    if (!p_create) printf("CreateAppContainerProfile: missing\n");
    if (!p_delete) printf("DeleteAppContainerProfile: missing\n");
    if (!p_folder) printf("GetAppContainerFolderPath: missing\n");

    /* Warm-up: the first profile use in a session sets up per-user storage.
       Its result is not printed, so later answers do not depend on that setup. */
    if (p_create && p_delete)
    {
        make_profile(tagged(L"r1_appc_test_warm"));
        drop_profile(tagged(L"r1_appc_test_warm"), 20);
    }


    test_derive();
    test_create();
    test_delete();
    test_folder();

    /* Remove every profile this test may have created. */
    if (p_delete) drop_all(5);

    printf("done\n");
    return 0;
}
