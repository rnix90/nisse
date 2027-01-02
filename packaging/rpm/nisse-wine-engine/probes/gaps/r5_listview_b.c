/* SPDX-License-Identifier: LGPL-2.1-or-later */
#include <stdio.h>
#include <string.h>
#include <windows.h>
#include <commctrl.h>

#define SIZE 200

static HWND parent_wnd, lv;

/* Make a memory DC of SIZE x SIZE filled with one color; the bitmap is returned too. */
static HDC make_dc(HBITMAP *bmp, COLORREF fill)
{
    RECT r = { 0, 0, SIZE, SIZE };
    HDC screen = GetDC(NULL);
    HDC dc = CreateCompatibleDC(screen);
    HBRUSH brush = CreateSolidBrush(fill);
    *bmp = CreateCompatibleBitmap(screen, SIZE, SIZE);
    ReleaseDC(NULL, screen);
    SelectObject(dc, *bmp);
    FillRect(dc, &r, brush);
    DeleteObject(brush);
    return dc;
}

static void show_pixel(const char *name, HDC dc, int x, int y)
{
    printf("%s pixel(%d,%d)=%06lX\n", name, x, y, (unsigned long)(GetPixel(dc, x, y) & 0xFFFFFF));
}

static void reset_lv(COLORREF bk)
{
    LVBKIMAGEW none;

    memset(&none, 0, sizeof(none));
    none.ulFlags = LVBKIF_SOURCE_NONE;
    SendMessageW(lv, LVM_SETBKIMAGEW, 0, (LPARAM)&none);
    SendMessageW(lv, LVM_SETBKCOLOR, 0, bk);
}

int main(void)
{
    INITCOMMONCONTROLSEX icc;
    HBITMAP bmp, blue_bmp;
    HDC dc;
    HRGN rgn, rgn2;
    LVBKIMAGEW bk;
    LRESULT r;

    setvbuf(stdout, NULL, _IONBF, 0);

    icc.dwSize = sizeof(icc);
    icc.dwICC = ICC_LISTVIEW_CLASSES;
    InitCommonControlsEx(&icc);

    parent_wnd = CreateWindowExW(0, L"STATIC", L"", WS_POPUP, 0, 0, SIZE, SIZE,
                                 NULL, NULL, GetModuleHandleW(NULL), NULL);
    lv = CreateWindowExW(0, WC_LISTVIEWW, L"", WS_CHILD | LVS_REPORT, 0, 0, SIZE, SIZE,
                         parent_wnd, NULL, GetModuleHandleW(NULL), NULL);
    SendMessageW(lv, LVM_SETEXTENDEDLISTVIEWSTYLE, LVS_EX_DOUBLEBUFFER, LVS_EX_DOUBLEBUFFER);

    /* solid background, whole memory DC */
    reset_lv(RGB(255, 0, 0));
    dc = make_dc(&bmp, RGB(255, 255, 255));
    r = SendMessageW(lv, WM_ERASEBKGND, (WPARAM)dc, 0);
    printf("WM_ERASEBKGND: double buffered solid reply=%d\n", (int)r);
    show_pixel("WM_ERASEBKGND: double buffered solid", dc, 5, 5);
    DeleteDC(dc);
    DeleteObject(bmp);

    /* clip box limited to a small rectangle */
    dc = make_dc(&bmp, RGB(255, 255, 255));
    rgn = CreateRectRgn(10, 10, 20, 20);
    SelectClipRgn(dc, rgn);
    r = SendMessageW(lv, WM_ERASEBKGND, (WPARAM)dc, 0);
    printf("WM_ERASEBKGND: clip rectangle reply=%d\n", (int)r);
    SelectClipRgn(dc, NULL);
    show_pixel("WM_ERASEBKGND: clip rectangle inside", dc, 15, 15);
    show_pixel("WM_ERASEBKGND: clip rectangle outside", dc, 5, 5);
    show_pixel("WM_ERASEBKGND: clip rectangle far outside", dc, 50, 50);
    DeleteObject(rgn);
    DeleteDC(dc);
    DeleteObject(bmp);

    /* two separate rectangles as the clip region, gap between them */
    dc = make_dc(&bmp, RGB(255, 255, 255));
    rgn = CreateRectRgn(0, 0, 10, 10);
    rgn2 = CreateRectRgn(30, 30, 40, 40);
    CombineRgn(rgn, rgn, rgn2, RGN_OR);
    SelectClipRgn(dc, rgn);
    r = SendMessageW(lv, WM_ERASEBKGND, (WPARAM)dc, 0);
    printf("WM_ERASEBKGND: two rectangles reply=%d\n", (int)r);
    SelectClipRgn(dc, NULL);
    show_pixel("WM_ERASEBKGND: two rectangles first", dc, 5, 5);
    show_pixel("WM_ERASEBKGND: two rectangles gap", dc, 20, 20);
    show_pixel("WM_ERASEBKGND: two rectangles second", dc, 35, 35);
    DeleteObject(rgn);
    DeleteObject(rgn2);
    DeleteDC(dc);
    DeleteObject(bmp);

    /* background bitmap, tiled, with the same solid color under it */
    reset_lv(RGB(255, 0, 0));
    blue_bmp = CreateCompatibleBitmap(GetDC(NULL), 10, 10);
    dc = CreateCompatibleDC(NULL);
    SelectObject(dc, blue_bmp);
    {
        RECT r10 = { 0, 0, 10, 10 };
        HBRUSH b = CreateSolidBrush(RGB(0, 0, 255));
        FillRect(dc, &r10, b);
        DeleteObject(b);
    }
    DeleteDC(dc);
    memset(&bk, 0, sizeof(bk));
    bk.ulFlags = LVBKIF_SOURCE_HBITMAP | LVBKIF_STYLE_TILE;
    bk.hbm = blue_bmp;
    SendMessageW(lv, LVM_SETBKIMAGEW, 0, (LPARAM)&bk);
    dc = make_dc(&bmp, RGB(255, 255, 255));
    r = SendMessageW(lv, WM_ERASEBKGND, (WPARAM)dc, 0);
    printf("WM_ERASEBKGND: tiled bitmap reply=%d\n", (int)r);
    show_pixel("WM_ERASEBKGND: tiled bitmap", dc, 5, 5);
    DeleteDC(dc);
    DeleteObject(bmp);
    reset_lv(RGB(255, 0, 0));
    DeleteObject(blue_bmp);

    /* WM_PRINT into a memory DC that is green beforehand */
    reset_lv(RGB(255, 0, 0));
    dc = make_dc(&bmp, RGB(0, 255, 0));
    SendMessageW(lv, WM_PRINT, (WPARAM)dc, PRF_CLIENT | PRF_ERASEBKGND);
    show_pixel("WM_PRINT: client and erase background", dc, 5, 5);
    DeleteDC(dc);
    DeleteObject(bmp);

    dc = make_dc(&bmp, RGB(0, 255, 0));
    SendMessageW(lv, WM_PRINT, (WPARAM)dc, PRF_CLIENT);
    show_pixel("WM_PRINT: client only", dc, 5, 5);
    DeleteDC(dc);
    DeleteObject(bmp);

    DestroyWindow(lv);
    DestroyWindow(parent_wnd);
    return 0;
}
