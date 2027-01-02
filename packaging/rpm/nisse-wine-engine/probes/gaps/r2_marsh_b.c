/* SPDX-License-Identifier: LGPL-2.1-or-later */
#define COBJMACROS
#include <windows.h>
#include <stdio.h>
#include <objbase.h>
#include <rpcndr.h>
#include <rpcproxy.h>
typedef ULONG (__RPC_USER *S)(ULONG*,ULONG,void*); typedef BYTE *(__RPC_USER *M)(ULONG*,BYTE*,void*); typedef void (__RPC_USER *R)(ULONG*,void*);
static void WINAPI ini(MIDL_STUB_MESSAGE *m){ memset(m,0,sizeof *m); }
static LONG WINAPI flt(EXCEPTION_POINTERS*p){ printf("  exception %08lx\n",p->ExceptionRecord->ExceptionCode); fflush(stdout); ExitProcess(0); }
static UINT reg;
static void dump(BYTE*b,unsigned n){unsigned i;if(reg)for(i=0;i+4<=n;i+=4)if(*(UINT*)(b+i)==reg){printf("[the format at %u] ",i);}
  for(i=0;i<n;i++)printf(reg&&*(UINT*)(b+i/4*4)==reg?"##":"%02x",b[i]);}
static void run(const char*name,const char*dll,int sfx,void*val,void*out,ULONG cbsize,int ctx)
{
    char n[80]; S s; M m,u; R f; USER_MARSHAL_CB cb; MIDL_STUB_MESSAGE msg; RPC_MESSAGE rm; BYTE buf[256],*e; ULONG sz; HMODULE h=LoadLibraryA(dll); int i; const char*t=sfx?"64":"";
    sprintf(n,"%s_UserSize%s",name,t); s=(S)GetProcAddress(h,n); sprintf(n,"%s_UserMarshal%s",name,t); m=(M)GetProcAddress(h,n);
    sprintf(n,"%s_UserUnmarshal%s",name,t); u=(M)GetProcAddress(h,n); sprintf(n,"%s_UserFree%s",name,t); f=(R)GetProcAddress(h,n);
    printf("%s%s ctx %d: ",name,t,ctx); if(!s||!m||!u||!f){printf("missing\n");return;}
    for(i=0;i<1;i++){
    ini(&msg); memset(&rm,0,sizeof rm); memset(buf,0xcc,sizeof buf); rm.DataRepresentation=0x10; msg.RpcMsg=&rm; msg.dwDestContext=ctx; msg.pfnAllocate=(void*)CoTaskMemAlloc; msg.pfnFree=(void*)CoTaskMemFree; msg.Buffer=buf; msg.BufferStart=buf; msg.BufferEnd=buf+sizeof buf; msg.BufferLength=sizeof buf; rm.Buffer=buf; rm.BufferLength=sizeof buf;
    memset(&cb,0,sizeof cb); cb.Flags=MAKELONG(ctx,0x10); cb.pStubMsg=&msg; cb.Signature=USER_MARSHAL_CB_SIGNATURE; cb.CBType=USER_MARSHAL_CB_BUFFER_SIZE;
    sz=s(&cb.Flags,0,val); printf("size %lu, at 4 %lu; ",sz,s(&cb.Flags,4,val)); fflush(stdout);
    cb.CBType=USER_MARSHAL_CB_MARSHALL; e=m(&cb.Flags,buf,val); printf("wrote %d ",(int)(e-buf)); dump(buf,(unsigned)(e-buf)); fflush(stdout);
    cb.CBType=USER_MARSHAL_CB_UNMARSHALL; memset(out,0,cbsize); e=u(&cb.Flags,buf,out); printf("; read %d",(int)(e-buf)); fflush(stdout);
    }
    (void)f; 
}
int main(int c,char**v)
{
    if(c<2) printf("HSTRING64, CLIPFORMAT64: with the context a proxy has\n");
    HMODULE cb=LoadLibraryA("combase.dll"); HRESULT (WINAPI *mk)(PCWSTR,UINT,void**)=(void*)GetProcAddress(cb,"WindowsCreateString"); PCWSTR (WINAPI *raw)(void*,UINT*)=(void*)GetProcAddress(cb,"WindowsGetStringRawBuffer");
    void *hs=NULL,*out=NULL; CLIPFORMAT cf,o; int ctx,k; 
    if(c<2){ char p[MAX_PATH],cmd[400]; int i; GetModuleFileNameA(NULL,p,MAX_PATH); for(i=0;i<16;i++){ STARTUPINFOA si={sizeof si}; PROCESS_INFORMATION pi; si.dwFlags=STARTF_USESTDHANDLES; si.hStdOutput=GetStdHandle(STD_OUTPUT_HANDLE); si.hStdError=si.hStdOutput; SetHandleInformation(si.hStdOutput,1,1); sprintf(cmd,"\"%s\" %d",p,i); fflush(stdout); if(CreateProcessA(NULL,cmd,NULL,NULL,TRUE,0,NULL,NULL,&si,&pi)){WaitForSingleObject(pi.hProcess,8000);CloseHandle(pi.hProcess);CloseHandle(pi.hThread);} } return 0; }
    k=atoi(v[1]); if(!(k&1)) return 0; SetUnhandledExceptionFilter(flt); CoInitializeEx(NULL,COINIT_MULTITHREADED); ctx=(k&2)?0:2;
#ifndef _WIN64
    if(k&1) return 0;
#endif
    if(k<4){ mk(L"abc",3,&hs); run("HSTRING","combase.dll",k&1,&hs,&out,sizeof out,ctx); printf(" \"%ls\"\n",raw(out,NULL)); }
    else if(k<8){ cf=CF_TEXT; run("CLIPFORMAT","ole32.dll",k&1,&cf,&o,sizeof o,ctx); printf(" %04x\n",o); }
    else if(k<12){ cf=RegisterClipboardFormatA("nisse test"); reg=cf; run("CLIPFORMAT","ole32.dll",k&1,&cf,&o,sizeof o,ctx); printf(" same %d\n",o==cf); }
    else { hs=NULL; run("HSTRING","combase.dll",k&1,&hs,&out,sizeof out,ctx); printf(" null %d\n",out==NULL); }
    return 0;
}
