/* SPDX-License-Identifier: LGPL-2.1-or-later */
/* Copyright 2027 the nisse project */
/* ImageList_Create with a start size or growth that is zero, negative or odd, and pictures added to such a list (comctl32 version 5) */
#include <stdio.h>
#include <windows.h>
#include <commctrl.h>
static HIMAGELIST (WINAPI *pCreate)(int, int, UINT, int, int);
static int (WINAPI *pAdd)(HIMAGELIST, HBITMAP, HBITMAP);
static int (WINAPI *pAddMasked)(HIMAGELIST, HBITMAP, COLORREF);
static int (WINAPI *pReplaceIcon)(HIMAGELIST, int, HICON);
static int (WINAPI *pCount)(HIMAGELIST);
static BOOL (WINAPI *pSetCount)(HIMAGELIST, UINT);
static BOOL (WINAPI *pInfo)(HIMAGELIST, int, IMAGEINFO *);
static BOOL (WINAPI *pDestroy)(HIMAGELIST);
static HBITMAP strip(int n, int bpp)
{
    BITMAPINFO bi = {{ sizeof(BITMAPINFOHEADER), 16 * n, 16, 1, bpp, BI_RGB }}; void *bits; HBITMAP b = CreateDIBSection(0, &bi, DIB_RGB_COLORS, &bits, 0, 0);
    memset(bits, 0x40, 16 * n * 16 * bpp / 8); if (bpp == 32) { DWORD *p = bits; int i; for (i = 0; i < 256 * n; i++) p[i] &= 0xffffff; } return b;
}
static void bounds(HIMAGELIST h)
{
    IMAGEINFO ii; BITMAP bm; memset(&ii, 0, sizeof(ii));
    if (!pInfo(h, 0, &ii)) { printf(" info fails"); return; }
    memset(&bm, 0, sizeof(bm)); GetObjectA(ii.hbmImage, sizeof(bm), &bm); printf(" strip %ldx%ld rect %ld,%ld,%ld,%ld", bm.bmWidth, bm.bmHeight, ii.rcImage.left, ii.rcImage.top, ii.rcImage.right, ii.rcImage.bottom);
}
int main(void)
{
    static const int inits[] = { 0, 1, 4, 8, -1, -2, -3, -4, -5, -8, -143, -1000, -32768 }, grows[] = { 2, 0, -1, -5, -143, 300 };
    static const UINT flags[] = { ILC_COLOR32 | ILC_MASK, ILC_COLOR32, ILC_COLOR24 | ILC_MASK, ILC_COLOR8 };
    HMODULE m = LoadLibraryA("comctl32.dll"); int i, f, g; HBITMAP a = strip(8, 32), b = strip(5, 24); HICON icon = LoadIconA(0, (char *)IDI_ERROR);
    setvbuf(stdout, NULL, _IONBF, 0);
#define G(x, n) *(void **)&x = (void *)GetProcAddress(m, n)
    G(pCreate, "ImageList_Create"); G(pAdd, "ImageList_Add"); G(pAddMasked, "ImageList_AddMasked"); G(pReplaceIcon, "ImageList_ReplaceIcon");
    G(pCount, "ImageList_GetImageCount"); G(pSetCount, "ImageList_SetImageCount"); G(pInfo, "ImageList_GetImageInfo"); G(pDestroy, "ImageList_Destroy");
    for (f = 0; f < 4; f++) for (i = 0; i < 13; i++)
    {
        HIMAGELIST h = pCreate(16, 16, flags[f], inits[i], 2);
        printf("ImageList_Create: flags %x start %d: %s", flags[f], inits[i], h ? "list" : "none"); if (!h) { printf("\n"); continue; }
        printf(" count %d, add %d", pCount(h), pAdd(h, a, 0)); printf(" count %d, masked %d", pCount(h), pAddMasked(h, b, RGB(1, 2, 3)));
        printf(" count %d, icon %d count %d", pCount(h), pReplaceIcon(h, -1, icon), pCount(h));
        if (!f) bounds(h);
        printf("\n"); pDestroy(h);
    }
    for (g = 0; g < 6; g++) for (i = 0; i < 13; i += 5)
    {
        HIMAGELIST h = pCreate(16, 16, ILC_COLOR32 | ILC_MASK, inits[i], grows[g]);
        printf("ImageList_Create: grow %d start %d: %s", grows[g], inits[i], h ? "list" : "none"); if (!h) { printf("\n"); continue; }
        printf(" add %d", pAdd(h, a, 0)); printf(" %d", pAdd(h, b, 0)); printf(" set 20 %d", pSetCount(h, 20)); printf(" count %d", pCount(h)); bounds(h); printf("\n"); pDestroy(h);
    }
    return 0;
}
