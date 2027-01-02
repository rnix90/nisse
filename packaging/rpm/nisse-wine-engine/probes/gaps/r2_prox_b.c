/* SPDX-License-Identifier: LGPL-2.1-or-later */
#include <windows.h>
#include <stdio.h>
typedef struct { UINT32 id; POINT p; RECT b, n; UINT32 o; } IN_;
typedef struct { UINT16 score; POINT p; } OUT_;
static BOOL (WINAPI *ev)(const RECT*,const IN_*,OUT_*);
static void t(const char*w,int l,int tp,int r,int b,int x,int y,int cl,int ct,int cr,int cb){ RECT box={l,tp,r,b}; IN_ in; OUT_ o; BOOL k; memset(&in,0,sizeof in); memset(&o,0x55,sizeof o); in.p.x=x; in.p.y=y; SetRect(&in.b,cl,ct,cr,cb); in.n=in.b; k=ev(&box,&in,&o); printf("EvaluateProximityToRect: %s box %dx%d contact %dx%d ov %dx%d: %d %u at %ld,%ld\n",w,r-l,b-tp,cr-cl,cb-ct,min(r,cr)-max(l,cl),min(b,cb)-max(tp,ct),k,o.score,o.p.x,o.p.y); }
int main(void)
{
    static const int ws[]={1,2,5,10,14,15,16,19,20,21,25,30,35,40,60,100,200};
    int i,j; ev=(void*)GetProcAddress(LoadLibraryA("user32.dll"),"EvaluateProximityToRect");
    for(i=1;i<17;i++) for(j=0;j<17;j+=4) t("size",0,0,ws[i],ws[j],-1,0,-10,-10,20,20);
    for(i=1;i<17;i++) t("above",0,0,ws[i],50,0,-3,-10,-10,20,20);
    for(i=1;i<17;i++) t("above, low box",0,0,100,ws[i],0,-3,-10,-10,20,20);
    for(i=1;i<5000;i=i*3/2+1) t("far",0,0,30,30,-i,-i,-i-5,-i-5,20,20);
    return 0;
}
