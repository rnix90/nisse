/* SPDX-License-Identifier: LGPL-2.1-or-later */
#include <windows.h>
#include <stdio.h>
#include <evntcons.h>
#include <tdh.h>
typedef ULONG (WINAPI *F)(void*,void*,ULONG,USHORT,USHORT,USHORT,USHORT,BYTE*,ULONG*,WCHAR*,USHORT*);
static F f; static ULONG info[200];
static void one(const char *what, void *map, USHORT in, USHORT out, USHORT len, void *data)
{
    WCHAR buf[600]; ULONG size = sizeof(buf), r, i; USHORT used = 0xaaaa; 
    memset(buf, 0, sizeof(buf));
    r = f(info, map, 8, in, out, len, len, data, &size, buf, &used);
    printf("TdhFormatProperty: %s %u>%u: %lu %lu %u \"", what, in, out, r, r ? 0 : size, r ? 0 : used);
    if (!r) for (i = 0; buf[i]; i++) { if (buf[i] < 32 || buf[i] > 126) printf("\\x%04x", buf[i]); else putchar(buf[i]); }
    printf("\"\n");
}
int main(void)
{
    static const ULONG st[] = {0,5,0xC0009999};
    static const ULONG vals[] = {0,1,2,3,4,5,8,9,0xffffffff};
    struct { ULONG NameOffset; ULONG Flag; ULONG EntryCount; ULONG Type; struct {ULONG out; ULONG value;} e[3]; WCHAR s[64]; } m;
    unsigned i, k, fl; char w[40];
    f = (F)GetProcAddress(LoadLibraryA("tdh.dll"), "TdhFormatProperty");
    for (i = 0; i < ARRAYSIZE(st); i++) {
        ULONG v = st[i]; sprintf(w, "status %08lx", v);
        one(w, NULL, 8, 31, 4, &v); one(w, NULL, 20, 31, 4, &v);
    }
    for (fl = 1; fl <= 64; fl <<= 1) {
        memset(&m, 0, sizeof(m));
        m.Flag = fl; m.EntryCount = 3; m.Type = 0;
        memcpy(m.s, L"Name\0One \0Two \0Eight \0", 46);
        m.NameOffset = (char*)m.s - (char*)&m;
        m.e[0].out = m.NameOffset + 10; m.e[0].value = 1;
        m.e[1].out = m.NameOffset + 20; m.e[1].value = 2;
        m.e[2].out = m.NameOffset + 30; m.e[2].value = 8;
        for (k = 0; k < ARRAYSIZE(vals); k++) {
            ULONG v = vals[k]; sprintf(w, "map flag %u value %lx", fl, v);
            one(w, &m, 8, 8, 4, &v); 
            if (fl <= 2 && (k == 1 || k == 3 || k == 5)) { one(w, &m, 20, 18, 4, &v); one(w, &m, 4, 4, 1, &v); one(w, &m, 6, 6, 2, &v); one(w, &m, 7, 7, 4, &v); one(w, &m, 13, 13, 4, &v); one(w, &m, 8, 0, 4, &v); one(w, &m, 8, 30, 4, &v);}
        }
    }
    { ULONG v=1,sz,r; USHORT u; WCHAR b[40]; m.Flag=1;
      for(sz=0;sz<=12;sz+=2){ ULONG n=sz; u=7; b[0]='#'; b[1]=0; r=f(info,&m,8,8,8,4,4,(BYTE*)&v,&n,b,&u); printf("TdhFormatProperty: map room %lu: %lu need %lu used %u\n",sz,r,n,u);}
      m.Flag=2; v=0x10; one("bit unknown",&m,8,8,4,&v); v=0x11; one("bits part known",&m,8,8,4,&v); v=0xb; one("bits all",&m,8,8,4,&v); }
    { ULONGLONG v = 1; one("map 64", &m, 10, 10, 8, &v); m.Flag = 1; one("map 64", &m, 10, 10, 8, &v); }
    { WCHAR t[] = L"abc"; one("map text", &m, 1, 1, 0, t); one("map text", &m, 1, 1, 3, t); }
    { ULONG v=1,n=600; USHORT u; WCHAR b2[300]; printf("TdhFormatProperty: no event info: %lu\n", f(NULL,NULL,8,8,8,4,4,(BYTE*)&v,&n,b2,&u)); m.Flag=1; one("map short length",&m,8,8,2,&v); }
    return 0;
}
