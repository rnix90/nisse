/* SPDX-License-Identifier: LGPL-2.1-or-later */
/* Classes that are registered for one user only (HKCU\Software\Classes): what COM finds of them. */
#define COBJMACROS
#include <initguid.h>
#include <windows.h>
#include <ole2.h>
#include <comcat.h>
#include <stdio.h>

/* the 64- and the 32-bit program may run at the same time */
#ifdef _WIN64
#define BITS 0x64
#define PRE L"R64"
#define EXT L".r64ext"
#else
#define BITS 0x32
#define PRE L"R32"
#define EXT L".r32ext"
#endif
DEFINE_GUID(A, 0x6a1f0c01,0x7d2e,0x4b55,0x9a,0x10,0x3c,0x5e,0x7f,0x91,BITS,0x01); /* user only */
DEFINE_GUID(B, 0x6a1f0c02,0x7d2e,0x4b55,0x9a,0x10,0x3c,0x5e,0x7f,0x91,BITS,0x02); /* user only, TreatAs A */
DEFINE_GUID(C, 0x6a1f0c03,0x7d2e,0x4b55,0x9a,0x10,0x3c,0x5e,0x7f,0x91,BITS,0x03); /* both, other names */
DEFINE_GUID(D, 0x6a1f0c04,0x7d2e,0x4b55,0x9a,0x10,0x3c,0x5e,0x7f,0x91,BITS,0x04); /* machine only */
DEFINE_GUID(E, 0x6a1f0c05,0x7d2e,0x4b55,0x9a,0x10,0x3c,0x5e,0x7f,0x91,BITS,0x05); /* nowhere */
DEFINE_GUID(I, 0x6a1f0c06,0x7d2e,0x4b55,0x9a,0x10,0x3c,0x5e,0x7f,0x91,BITS,0x06); /* interface */
DEFINE_GUID(K, 0x6a1f0c07,0x7d2e,0x4b55,0x9a,0x10,0x3c,0x5e,0x7f,0x91,BITS,0x07); /* category */
DEFINE_GUID(CLSID_Cat, 0x0002e005,0,0,0xc0,0,0,0,0,0,0,0x46);

static const GUID none;
static const GUID *all[] = { &A, &B, &C, &D, &E, &I, &K };
static const char *name(const GUID *g)
{
    int i; for (i = 0; i < 7; i++) if (IsEqualGUID(g, all[i])) return &"A\0B\0C\0D\0E\0I\0K"[i * 2];
    return IsEqualGUID(g, &none) ? "null" : "other";
}
static void set(HKEY root, const WCHAR *fmt, const GUID *g, const WCHAR *value)
{
    WCHAR path[300], id[40]; HKEY key; LONG r;
    StringFromGUID2(g, id, 40); swprintf(path, 300, L"Software\\Classes\\"); swprintf(path + lstrlenW(path), 250, fmt, id);
    r = RegCreateKeyExW(root, path, 0, NULL, 0, KEY_ALL_ACCESS, NULL, &key, NULL);
    if (!r) { r = RegSetValueExW(key, NULL, 0, REG_SZ, (const BYTE *)value, (lstrlenW(value) + 1) * 2); RegCloseKey(key); }
    if (r) printf("set-up failed: %ld\n", r);
}
static void del(HKEY root, const WCHAR *fmt, const GUID *g)
{
    WCHAR path[300], id[40];
    StringFromGUID2(g, id, 40); swprintf(path, 300, L"Software\\Classes\\"); swprintf(path + lstrlenW(path), 250, fmt, id);
    RegDeleteTreeW(root, path);
}
static void create(const GUID *g, DWORD ctx)
{
    IUnknown *unk = NULL; HRESULT hr = CoCreateInstance(g, NULL, ctx, &IID_IUnknown, (void **)&unk);
    printf("CoCreateInstance: %s ctx %lx: %08lx\n", name(g), ctx, hr); if (unk) IUnknown_Release(unk);
}
static void user(const GUID *g, DWORD form)
{
    WCHAR *s = NULL; HRESULT hr = OleRegGetUserType(g, form, &s);
    printf("OleRegGetUserType: %s %lu: %08lx %ls\n", name(g), form, hr, s ? s : L"-"); CoTaskMemFree(s);
}
static void prog(const GUID *g)
{
    WCHAR *s = NULL; HRESULT hr = ProgIDFromCLSID(g, &s);
    printf("ProgIDFromCLSID: %s: %08lx %ls\n", name(g), hr, s ? s : L"-"); CoTaskMemFree(s);
}
static void fromprog(const WCHAR *p)
{
    GUID g = none; HRESULT hr = CLSIDFromProgID(p, &g); printf("CLSIDFromProgID: %ls: %08lx %s\n", p, hr, name(&g));
}

int main(void)
{
    static const GUID *const list[] = { &A, &B, &C, &D, &E }; WCHAR a[40], impl[200], file[MAX_PATH]; HANDLE h; GUID g; HRESULT hr; DWORD v; int i;
    ICatInformation *cat; IEnumCLSID *en; CATID k = K; int seen = 0;

    setvbuf(stdout, NULL, _IONBF, 0);
    CoInitialize(NULL); StringFromGUID2(&A, a, 40);
    set(HKEY_CURRENT_USER, L"CLSID\\%ls", &A, L"user A"); set(HKEY_CURRENT_USER, L"CLSID\\%ls\\InprocServer32", &A, L"C:\\windows\\system32\\msxml3.dll");
    set(HKEY_CURRENT_USER, L"CLSID\\%ls\\ProgID", &A, PRE L".PerUser.1"); set(HKEY_CURRENT_USER, L"CLSID\\%ls\\AuxUserType\\2", &A, L"short A");
    set(HKEY_CURRENT_USER, L"CLSID\\%ls\\MiscStatus", &A, L"5"); set(HKEY_CURRENT_USER, L"CLSID\\%ls\\MiscStatus\\1", &A, L"7");
    StringFromGUID2(&K, file, 40); swprintf(impl, 200, L"CLSID\\%%ls\\Implemented Categories\\%ls", file); set(HKEY_CURRENT_USER, impl, &A, L"");
    set(HKEY_CURRENT_USER, PRE L".PerUser.1\\CLSID", &A, a); set(HKEY_CURRENT_USER, EXT, &A, PRE L".PerUser.1");
    set(HKEY_CURRENT_USER, L"CLSID\\%ls", &B, L"user B"); set(HKEY_CURRENT_USER, L"CLSID\\%ls\\TreatAs", &B, a);
    set(HKEY_CURRENT_USER, L"Interface\\%ls\\ProxyStubClsid32", &I, a);
    set(HKEY_LOCAL_MACHINE, L"CLSID\\%ls", &C, L"machine C"); set(HKEY_LOCAL_MACHINE, L"CLSID\\%ls\\ProgID", &C, PRE L".Machine.1");
    set(HKEY_LOCAL_MACHINE, L"CLSID\\%ls\\InprocServer32", &C, L"C:\\windows\\system32\\msxml3.dll"); set(HKEY_CURRENT_USER, L"CLSID\\%ls", &C, L"user C");
    set(HKEY_LOCAL_MACHINE, L"CLSID\\%ls", &D, L"machine D"); set(HKEY_LOCAL_MACHINE, L"CLSID\\%ls\\InprocServer32", &D, L"C:\\windows\\system32\\msxml3.dll");

    GetTempPathW(MAX_PATH, file); swprintf(file + lstrlenW(file), 60, L"r6-%lu" EXT, GetCurrentProcessId());
    h = CreateFileW(file, GENERIC_WRITE, 0, NULL, CREATE_ALWAYS, 0, NULL); WriteFile(h, "some text", 9, &v, NULL); CloseHandle(h);

    for (i = 0; i < 5; i++) create(list[i], CLSCTX_INPROC_SERVER);
    create(&A, CLSCTX_INPROC_HANDLER); create(&A, CLSCTX_LOCAL_SERVER);
    for (i = 0; i < 5; i++) user(list[i], USERCLASSTYPE_FULL);
    user(&A, USERCLASSTYPE_SHORT); user(&C, USERCLASSTYPE_SHORT);
    for (i = 0; i < 5; i++) prog(list[i]);
    set(HKEY_CURRENT_USER, L"CLSID\\%ls\\ProgID", &B, PRE L".Own.1"); printf("ProgIDFromCLSID: B with its own: "); prog(&B);
    { WCHAR idc[40]; StringFromGUID2(&C, idc, 40); set(HKEY_CURRENT_USER, L"CLSID\\%ls\\TreatAs", &A, idc); printf("ProgIDFromCLSID: A treated as C: "); prog(&A); del(HKEY_CURRENT_USER, L"CLSID\\%ls\\TreatAs", &A); }
    fromprog(PRE L".PerUser.1"); fromprog(PRE L".Machine.1"); fromprog(PRE L".Nothing");
    for (i = 0; i < 5; i++) { g = none; hr = CoGetTreatAsClass(list[i], &g); printf("CoGetTreatAsClass: %s: %08lx %s\n", name(list[i]), hr, name(&g)); }
    g = none; hr = CoGetPSClsid(&I, &g); printf("CoGetPSClsid: I: %08lx %s\n", hr, name(&g));
    g = none; hr = CoGetPSClsid(&E, &g); printf("CoGetPSClsid: E: %08lx %s\n", hr, name(&g));
    for (i = 0; i < 5; i++) { v = 0xdead; hr = OleRegGetMiscStatus(list[i], DVASPECT_CONTENT, &v); printf("OleRegGetMiscStatus: %s content: %08lx %lx\n", name(list[i]), hr, v); }
    v = 0xdead; hr = OleRegGetMiscStatus(&A, DVASPECT_ICON, &v); printf("OleRegGetMiscStatus: A icon: %08lx %lx\n", hr, v);
    g = none; hr = GetClassFile(file, &g); printf("GetClassFile: .r6ext: %08lx %s\n", hr, name(&g)); DeleteFileW(file);
    hr = CoCreateInstance(&CLSID_Cat, NULL, CLSCTX_INPROC_SERVER, &IID_ICatInformation, (void **)&cat); printf("ICatInformation: %08lx\n", hr);
    if (hr == S_OK)
    {
        for (i = 0; i < 5; i++) { hr = ICatInformation_IsClassOfCategories(cat, list[i], 1, &k, ~0u, NULL); printf("IsClassOfCategories: %s: %08lx\n", name(list[i]), hr); }
        hr = ICatInformation_IsClassOfCategories(cat, &A, ~0u, NULL, ~0u, NULL); printf("IsClassOfCategories: nothing asked: %08lx\n", hr);
        hr = ICatInformation_IsClassOfCategories(cat, &A, 1, NULL, ~0u, NULL); printf("IsClassOfCategories: no list of implemented: %08lx\n", hr);
        hr = ICatInformation_IsClassOfCategories(cat, &A, 1, &k, 1, NULL); printf("IsClassOfCategories: no list of required: %08lx\n", hr);
        hr = ICatInformation_IsClassOfCategories(cat, &A, 0, &k, 0, NULL); printf("IsClassOfCategories: none implemented: %08lx\n", hr);
        hr = ICatInformation_EnumClassesOfCategories(cat, 1, &k, ~0u, NULL, &en);
        if (hr == S_OK) { while (IEnumGUID_Next(en, 1, &g, NULL) == S_OK) { seen++; printf("EnumClassesOfCategories: has %s\n", name(&g)); } IEnumGUID_Release(en); }
        printf("EnumClassesOfCategories: %08lx %d\n", hr, seen);
        /* D has the category too, and requires another */
        set(HKEY_LOCAL_MACHINE, impl, &D, L""); StringFromGUID2(&I, file, 40); swprintf(impl, 200, L"CLSID\\%%ls\\Required Categories\\%ls", file); set(HKEY_LOCAL_MACHINE, impl, &D, L"");
        for (i = 0; i < 3; i++)
        {
            static const ULONG counts[] = { ~0u, 0, 1 }; CATID req = I;
            hr = ICatInformation_IsClassOfCategories(cat, &D, 1, &k, counts[i], &req); printf("IsClassOfCategories: one is required, count %ld: %08lx\n", (long)counts[i], hr);
            hr = ICatInformation_EnumClassesOfCategories(cat, 1, &k, counts[i], &req, &en); printf("EnumClassesOfCategories: one is required, count %ld: %08lx:", (long)counts[i], hr);
            if (hr == S_OK) { int na = 0, nd = 0; while (IEnumGUID_Next(en, 1, &g, NULL) == S_OK) { na += IsEqualGUID(&g, &A); nd += IsEqualGUID(&g, &D); } printf(" A %d, D %d", na, nd); IEnumGUID_Release(en); }
            printf("\n");
        }
        hr = ICatInformation_EnumClassesOfCategories(cat, 0, NULL, ~0u, NULL, &en); printf("EnumClassesOfCategories: none implemented: %08lx\n", hr); if (hr == S_OK) IEnumGUID_Release(en);
        ICatInformation_Release(cat);
    }
    del(HKEY_CURRENT_USER, L"CLSID\\%ls", &A); del(HKEY_CURRENT_USER, L"CLSID\\%ls", &B); del(HKEY_CURRENT_USER, L"CLSID\\%ls", &C);
    user(&A, USERCLASSTYPE_FULL); user(&C, USERCLASSTYPE_FULL);
    del(HKEY_LOCAL_MACHINE, L"CLSID\\%ls", &C); del(HKEY_LOCAL_MACHINE, L"CLSID\\%ls", &D);
    del(HKEY_CURRENT_USER, PRE L".PerUser.1", &A); del(HKEY_CURRENT_USER, EXT, &A); del(HKEY_CURRENT_USER, L"Interface\\%ls", &I);
    return 0;
}
