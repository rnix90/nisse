/* SPDX-License-Identifier: LGPL-2.1-or-later */
#define COBJMACROS
#define _WIN32_WINNT 0x0A00
#include <initguid.h>
#include <windows.h>
#include <shlwapi.h>
#include <stdio.h>
#include <objbase.h>
typedef struct { UINT32 id; POINT p; RECT b, n; UINT32 o; } IN_;
typedef struct { UINT16 score; POINT p; } OUT_;
typedef struct { int ac; HKEY k; PCWSTR s; } EL;
DEFINE_GUID(IID_QA, 0xc46ca590,0x3c3f,0x11d2,0xbe,0xe6,0x00,0x00,0xf8,0x05,0xca,0x57);
typedef struct REI REI;
typedef struct { HRESULT (WINAPI *qi)(REI*,REFIID,void**); ULONG (WINAPI *a)(REI*); ULONG (WINAPI *r)(REI*); HRESULT (WINAPI *d)(REI*,BSTR*,HRESULT*,BSTR*,BSTR*); HRESULT (WINAPI *ref)(REI*,BSTR*);} REIV;
struct REI { REIV *v; };
static void setk(const WCHAR *k, const WCHAR *v, DWORD t){ RegSetKeyValueW(HKEY_CURRENT_USER, k, NULL, t, v, (lstrlenW(v)+1)*2); }
static void show(const char *n, REI *i){ BSTR a=0,b=0,c=0; HRESULT e=0,h; if(!i){printf("%s: no info\n",n);return;} h=i->v->d(i,&a,&e,&b,&c); printf("%s: details %08lx error %08lx \"%ls\" \"%ls\"\n",n,h,e,a?a:L"(null)",b?b:L"(null)"); }
int main(void)
{
    HMODULE c=LoadLibraryA("combase.dll"); HRESULT (WINAPI *gm)(HRESULT,REI**)=(void*)GetProcAddress(c,"RoGetMatchingRestrictedErrorInfo");
    static const HRESULT hs[]={E_FAIL,E_ACCESSDENIED,E_OUTOFMEMORY,0x80040154,0x80070002,0x8badf00d}; int i;
    CoInitializeEx(NULL, COINIT_MULTITHREADED);
    for(i=0;i<6;i++){ REI*p=NULL; BSTR a=0,b=0,s=0; HRESULT e=0,h=gm(hs[i],&p); if(!p){printf("RoGetMatchingRestrictedErrorInfo: %08lx: %08lx\n",hs[i],h);continue;} h=p->v->d(p,&a,&e,&b,&s);
      printf("RoGetMatchingRestrictedErrorInfo: %08lx: %08lx %08lx text %d, both the same %d, ends with a line break %d, sid %d\n",hs[i],h,e,a&&*a,a&&b&&!wcscmp(a,b),a&&*a&&a[wcslen(a)-1]=='\n',!!s); }
    return 0;
}
