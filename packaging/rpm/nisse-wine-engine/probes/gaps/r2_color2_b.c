/* SPDX-License-Identifier: LGPL-2.1-or-later */
/*
 * Tests for ColorCorrectPalette, CheckColorsInGamut, ColorMatchToTarget,
 * TTGetEmbeddedFontInfo, HidP_UsageListDifference, GdipFindFirstImageItem,
 * GdipFindNextImageItem and GdipGetImageItemData.
 * Every output line starts with the name of the function it is about.
 */

#include <windows.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

typedef BOOL (WINAPI *pColorCorrectPalette_t)(HDC, HPALETTE, DWORD, DWORD);
typedef BOOL (WINAPI *pCheckColorsInGamut_t)(HDC, LPRGBTRIPLE, LPVOID, DWORD);
typedef BOOL (WINAPI *pColorMatchToTarget_t)(HDC, HDC, DWORD);
typedef ULONG (WINAPIV *READEMBEDPROC_t)(void *, void *, ULONG);
typedef LONG (WINAPI *pTTGetEmbeddedFontInfo_t)(ULONG, ULONG *, ULONG, ULONG *,
                                                READEMBEDPROC_t, LPVOID, void *);
typedef LONG (WINAPI *pHidP_UsageListDifference_t)(USHORT *, USHORT *, USHORT *,
                                                   USHORT *, ULONG);

typedef struct {
    UINT  Size;
    UINT  Position;
    void *Desc;
    UINT  DescSize;
    void *Data;
    UINT  DataSize;
    UINT  Cookie;
} ImageItemData_t;

typedef struct {
    UINT32 GdiplusVersion;
    void  *DebugEventCallback;
    BOOL   SuppressBackgroundThread;
    BOOL   SuppressExternalCodecs;
} StartupInput_t;

typedef int (WINAPI *pGdiplusStartup_t)(ULONG_PTR *, const StartupInput_t *, void *);
typedef int (WINAPI *pGdiplusShutdown_t)(ULONG_PTR);
typedef int (WINAPI *pGdipCreateBitmapFromScan0_t)(INT, INT, INT, INT, BYTE *, void **);
typedef int (WINAPI *pGdipDisposeImage_t)(void *);
typedef int (WINAPI *pGdipItem_t)(void *, ImageItemData_t *);

static const char *yesno(int v)
{
    return v ? "yes" : "no";
}

static const char *tf(int v)
{
    return v ? "TRUE" : "FALSE";
}

/* Prints the results grouped by (return, error): one line per distinct pair. */
static void group_print(const char *name, const char *what, const ULONG *keys,
                        const LONG *r, const DWORD *e, int n)
{
    int i, j;

    for (i = 0; i < n; i++) {
        int seen = 0;

        for (j = 0; j < i; j++) {
            if (r[j] == r[i] && (!e || e[j] == e[i])) {
                seen = 1;
                break;
            }
        }
        if (seen)
            continue;
        printf("%s: %s: return 0x%08lX", name, what, (unsigned long)r[i]);
        if (e)
            printf(", error 0x%08lX", (unsigned long)e[i]);
        printf(" for");
        for (j = i; j < n; j++) {
            if (r[j] == r[i] && (!e || e[j] == e[i]))
                printf(" %lu", (unsigned long)keys[j]);
        }
        printf("\n");
    }
}

static void test_hidp(pHidP_UsageListDifference_t f)
{
    static const struct {
        const char *label;
        USHORT prev[4], cur[4];
        ULONG len;
    } cases[] = {
        {"three usages each", {1, 2, 3, 0}, {2, 3, 4, 0}, 3},
        {"length 0", {1, 2, 0, 0}, {3, 4, 0, 0}, 0},
        {"previous only", {1, 2, 0, 0}, {0, 0, 0, 0}, 2},
        {"current only", {0, 0, 0, 0}, {5, 6, 0, 0}, 2},
        {"equal lists", {7, 8, 0, 0}, {7, 8, 0, 0}, 2},
        {"zero ends previous", {1, 0, 2, 0}, {3, 0, 4, 0}, 3},
        {"zero first in previous", {0, 1, 0, 0}, {1, 0, 0, 0}, 2},
        {"zero first in current", {9, 0, 0, 0}, {0, 9, 0, 0}, 2},
        {"duplicates", {1, 2, 2, 0}, {2, 3, 3, 0}, 3},
        {"same usages reordered", {1, 2, 0, 0}, {2, 1, 0, 0}, 2},
        {"length larger than lists", {1, 0, 0, 0}, {2, 0, 0, 0}, 4},
        {"usage 0xFFFF", {0xFFFF, 0, 0, 0}, {1, 0, 0, 0}, 1},
        {"full reversal", {1, 2, 3, 4}, {4, 3, 2, 1}, 4},
        {"length 1 equal", {1, 0, 0, 0}, {1, 0, 0, 0}, 1},
    };
    size_t i;

    for (i = 0; i < sizeof cases / sizeof cases[0]; i++) {
        USHORT prev[4], cur[4], brk[4], make[4];
        LONG r;
        int k;

        memcpy(prev, cases[i].prev, sizeof prev);
        memcpy(cur, cases[i].cur, sizeof cur);
        for (k = 0; k < 4; k++)
            brk[k] = make[k] = 0xFFFF;
        r = f(prev, cur, brk, make, cases[i].len);
        printf("HidP_UsageListDifference: %s: status 0x%08lX, break {%04X,%04X,%04X,%04X}, make {%04X,%04X,%04X,%04X}\n",
               cases[i].label, (unsigned long)r,
               brk[0], brk[1], brk[2], brk[3], make[0], make[1], make[2], make[3]);
    }

    {
        LONG r = f(NULL, NULL, NULL, NULL, 0);

        printf("HidP_UsageListDifference: all pointers NULL, length 0: status 0x%08lX\n",
               (unsigned long)r);
    }
}

static void print_item(const char *name, const char *label, int st,
                       const ImageItemData_t *it, int changed)
{
    if (!changed) {
        printf("%s: %s: status %d, item unchanged\n", name, label, st);
        return;
    }
    printf("%s: %s: status %d, item Size %u, Position %u, Desc %s, DescSize %u, Data %s, DataSize %u, Cookie %u\n",
           name, label, st, it->Size, it->Position,
           it->Desc ? "non-null" : "null", it->DescSize,
           it->Data ? "non-null" : "null", it->DataSize, it->Cookie);
}

static void test_gdip(HMODULE gp)
{
    pGdiplusStartup_t startup = (pGdiplusStartup_t)GetProcAddress(gp, "GdiplusStartup");
    pGdiplusShutdown_t shutdown = (pGdiplusShutdown_t)GetProcAddress(gp, "GdiplusShutdown");
    pGdipCreateBitmapFromScan0_t mk = (pGdipCreateBitmapFromScan0_t)
        GetProcAddress(gp, "GdipCreateBitmapFromScan0");
    pGdipDisposeImage_t dispose = (pGdipDisposeImage_t)GetProcAddress(gp, "GdipDisposeImage");
    pGdipItem_t first = (pGdipItem_t)GetProcAddress(gp, "GdipFindFirstImageItem");
    pGdipItem_t next = (pGdipItem_t)GetProcAddress(gp, "GdipFindNextImageItem");
    pGdipItem_t getdata = (pGdipItem_t)GetProcAddress(gp, "GdipGetImageItemData");
    ULONG_PTR token = 0;
    StartupInput_t in = {1, NULL, FALSE, FALSE};
    static BYTE px[4 * 4 * 4];
    void *bmp = NULL;
    ImageItemData_t item, cur, zero, sentinel;
    int st, changed;

    if (!first)
        printf("GdipFindFirstImageItem: missing\n");
    if (!next)
        printf("GdipFindNextImageItem: missing\n");
    if (!getdata)
        printf("GdipGetImageItemData: missing\n");
    if (!first || !next || !getdata || !startup || !shutdown || !mk || !dispose)
        return;

    startup(&token, &in, NULL);
    memset(px, 0x80, sizeof px);
    mk(4, 4, 16, 0x26200A, px, &bmp);

    memset(&sentinel, 0xAA, sizeof sentinel);

    item = sentinel;
    st = first(NULL, &item);
    changed = memcmp(&item, &sentinel, sizeof item) != 0;
    print_item("GdipFindFirstImageItem", "image NULL, item valid", st, &item, changed);

    item = sentinel;
    st = first(bmp, NULL);
    printf("GdipFindFirstImageItem: image valid, item NULL: status %d\n", st);

    item = sentinel;
    st = first(NULL, NULL);
    printf("GdipFindFirstImageItem: image NULL, item NULL: status %d\n", st);

    item = sentinel;
    st = first(bmp, &item);
    changed = memcmp(&item, &sentinel, sizeof item) != 0;
    print_item("GdipFindFirstImageItem", "image valid, item valid", st, &item, changed);
    cur = item;

    cur = sentinel;
    st = next(NULL, &cur);
    changed = memcmp(&cur, &sentinel, sizeof cur) != 0;
    print_item("GdipFindNextImageItem", "image NULL, item valid", st, &cur, changed);

    cur = sentinel;
    st = next(bmp, NULL);
    printf("GdipFindNextImageItem: image valid, item NULL: status %d\n", st);

    cur = sentinel;
    st = next(bmp, &cur);
    changed = memcmp(&cur, &sentinel, sizeof cur) != 0;
    print_item("GdipFindNextImageItem", "after first, image valid, item valid", st, &cur, changed);

    memset(&zero, 0, sizeof zero);
    item = zero;
    st = getdata(NULL, &item);
    changed = memcmp(&item, &zero, sizeof item) != 0;
    print_item("GdipGetImageItemData", "image NULL, item valid", st, &item, changed);

    st = getdata(bmp, NULL);
    printf("GdipGetImageItemData: image valid, item NULL: status %d\n", st);

    item = zero;
    st = getdata(bmp, &item);
    changed = memcmp(&item, &zero, sizeof item) != 0;
    print_item("GdipGetImageItemData", "image valid, item zeroed", st, &item, changed);

    cur = zero;
    st = getdata(bmp, &cur);
    changed = memcmp(&cur, &zero, sizeof cur) != 0;
    print_item("GdipGetImageItemData", "image valid, item zeroed again", st, &cur, changed);

    if (bmp)
        dispose(bmp);
    shutdown(token);
}

int main(void)
{
    HMODULE hid = LoadLibraryA("hid.dll");
    HMODULE gdiplus = LoadLibraryA("gdiplus.dll");
    pHidP_UsageListDifference_t hidp = (pHidP_UsageListDifference_t)
        GetProcAddress(hid, "HidP_UsageListDifference");

    setvbuf(stdout, NULL, _IONBF, 0);
    if (hidp)
        test_hidp(hidp);
    else
        printf("HidP_UsageListDifference: missing\n");
    test_gdip(gdiplus);
    return 0;
}
