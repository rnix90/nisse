/* SPDX-License-Identifier: GPL-2.0-or-later
 * What the licensing functions answer about a program they know nothing of (N-927l). It only asks, with ids nobody uses.
 * Runs on Windows and on Wine; the answers of Windows 11 are what the patch is written to. */
#include <stdio.h>
#include <windows.h>
typedef void *HSLC;
static const GUID nobody = {0x6e697373,0x6500,0x4e6f,{0x62,0x6f,0x64,0x79,0,0,0,1}};
static HMODULE m; static HSLC h;
#define F(ret, name, args) ret (WINAPI *p##name) args = (void *)GetProcAddress(m, #name)
#define OUT(what, hr) printf("%-44s %08lx", what, (unsigned long)(hr))
int main(void)
{
    UINT n, size, type, i, j; void *p; BYTE *b; DWORD d; HRESULT hr; GUID g; char what[100];
    m = LoadLibraryA("sppc.dll");
    {
    F(HRESULT, SLOpen, (HSLC *)); F(HRESULT, SLClose, (HSLC));
    F(HRESULT, SLGetSLIDList, (HSLC, UINT, const GUID *, UINT, UINT *, void **));
    F(HRESULT, SLGetLicensingStatusInformation, (HSLC, const GUID *, const GUID *, const WCHAR *, UINT *, void **));
    F(HRESULT, SLGetProductSkuInformation, (HSLC, const GUID *, const WCHAR *, UINT *, UINT *, BYTE **));
    F(HRESULT, SLGetPKeyInformation, (HSLC, const GUID *, const WCHAR *, UINT *, UINT *, BYTE **));
    F(HRESULT, SLGetLicenseInformation, (HSLC, const GUID *, const WCHAR *, UINT *, UINT *, BYTE **));
    F(HRESULT, SLGetLicense, (HSLC, const GUID *, UINT *, BYTE **));
    F(HRESULT, SLGetServiceInformation, (HSLC, const WCHAR *, UINT *, UINT *, BYTE **));
    F(HRESULT, SLGetPolicyInformation, (HSLC, const WCHAR *, UINT *, UINT *, BYTE **));
    F(HRESULT, SLGetPolicyInformationDWORD, (HSLC, const WCHAR *, DWORD *));
    F(HRESULT, SLGetApplicationInformation, (HSLC, const GUID *, const WCHAR *, UINT *, UINT *, BYTE **));
    F(HRESULT, SLGetInstalledProductKeyIds, (HSLC, const GUID *, UINT *, void **));
    F(HRESULT, SLConsumeRight, (HSLC, const GUID *, const GUID *, const WCHAR *, void *));
    F(HRESULT, SLLoadApplicationPolicies, (const GUID *, const GUID *, DWORD, void **));
    hr = pSLOpen(&h); OUT("open", hr); puts("");
    for (i = 0; i < 9; i++) for (j = 0; j < 9; j++)
    {
        n = 77; p = (void *)1; hr = pSLGetSLIDList(h, i, &nobody, j, &n, &p);
        snprintf(what, 100, "list %u of %u", j, i); OUT(what, hr); if (hr == S_OK) puts(" a list of what is there"); else printf(" count %u %s\n", n, p == (void *)1 ? "untouched" : p ? "list" : "null");
        if (p != (void *)1 && p) LocalFree(p);
    }
    hr = pSLGetSLIDList(h, 0, &nobody, 1, NULL, &p); OUT("list, no count", hr); puts("");
    hr = pSLGetSLIDList(h, 0, &nobody, 1, &n, NULL); OUT("list, no result", hr); puts("");
#define ST(what, a, s) n = 77; p = (void *)1; hr = pSLGetLicensingStatusInformation(h, a, s, NULL, &n, &p); OUT(what, hr); printf(" count %u %s\n", n, p == (void *)1 ? "untouched" : p ? "list" : "null")
    ST("status of the program", &nobody, NULL); ST("status of the product", NULL, &nobody); ST("status of both", &nobody, &nobody); ST("status of neither", NULL, NULL);
#define V(what, call) type = 77; size = 77; b = (BYTE *)1; hr = call; OUT(what, hr); printf(" type %u size %u %s\n", type, size, b == (BYTE *)1 ? "untouched" : b ? "value" : "null")
    V("product value", pSLGetProductSkuInformation(h, &nobody, L"Name", &type, &size, &b));
    V("key value", pSLGetPKeyInformation(h, &nobody, L"PartialProductKey", &type, &size, &b));
    V("license value", pSLGetLicenseInformation(h, &nobody, L"Name", &type, &size, &b));
    V("license", pSLGetLicense(h, &nobody, &size, &b));
    V("service value nobody has", pSLGetServiceInformation(h, L"nisse-nothing", &type, &size, &b));
    V("policy nobody has", pSLGetPolicyInformation(h, L"nisse-nothing", &type, &size, &b));
    d = 77; hr = pSLGetPolicyInformationDWORD(h, L"nisse-nothing", &d); OUT("policy number nobody has", hr); printf(" %lu\n", d);
    V("program value", pSLGetApplicationInformation(h, &nobody, L"Name", &type, &size, &b));
    n = 77; p = (void *)1; hr = pSLGetInstalledProductKeyIds(h, &nobody, &n, &p); OUT("keys of the product", hr); printf(" count %u %s\n", n, p == (void *)1 ? "untouched" : p ? "list" : "null");
    hr = pSLConsumeRight(h, &nobody, NULL, NULL, NULL); OUT("use the program", hr); puts("");
    ST("status after that", NULL, NULL);
    p = (void *)1; hr = pSLLoadApplicationPolicies(&nobody, NULL, 0, &p); OUT("policies of the program", hr); printf(" %s\n", p == (void *)1 ? "untouched" : p ? "handle" : "null");
    pSLClose(h);
    }
    (void)g; return 0;
}
