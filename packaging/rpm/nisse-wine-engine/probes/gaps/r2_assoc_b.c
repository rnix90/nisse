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
    int i;
    CoInitializeEx(NULL, COINIT_MULTITHREADED);
    { HRESULT (WINAPI *ac)(const EL*,ULONG,REFIID,void**)=(void*)GetProcAddress(LoadLibraryA("shell32.dll"),"AssocCreateForClasses");
      EL e={2,0,L"rvtest.prog"}; IQueryAssociations *q=NULL; WCHAR buf[300]; DWORD n; HRESULT h; static const int strs[]={1,2,3,15,13};
      setk(L"Software\\Classes\\rvtest.prog",L"%SystemRoot% doc",REG_EXPAND_SZ);
      setk(L"Software\\Classes\\rvtest.prog\\shell\\open\\command",L"%SystemRoot%\\system32\\cmd.exe /c \"%1\"",REG_EXPAND_SZ);
      setk(L"Software\\Classes\\rvtest.prog\\DefaultIcon",L"%SystemRoot%\\system32\\cmd.exe,3",REG_EXPAND_SZ);
      h=ac(&e,1,&IID_QA,(void**)&q); printf("AssocCreateForClasses: %08lx\n",h);
      for(i=0;i<5 && q;i++){ n=300; buf[0]=0; h=q->lpVtbl->GetString(q,0,strs[i],NULL,buf,&n); if(wcsstr(buf,L"SysWow64")||wcsstr(buf,L"syswow64")||wcsstr(buf,L"system32")) *wcschr(buf+3,'\\')='|'; CharLowerW(buf); for(DWORD z=0;buf[z];z++) if(!wcsncmp(buf+z,L"syswow64",8)) memcpy(buf+z,L"system32",16); printf("AssocCreateForClasses: expand string %d: %08lx \"%ls\"\n",strs[i],h,buf); }
      if(q) q->lpVtbl->Release(q);
      RegDeleteTreeW(HKEY_CURRENT_USER,L"Software\\Classes\\rvtest.prog"); }
    return 0;
}
