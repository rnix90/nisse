/* SPDX-License-Identifier: LGPL-2.1-or-later */

/* Second round for OfferVirtualMemory / ReclaimVirtualMemory: freed offers, partial reclaim, odd sizes. */

#define _WIN32_WINNT 0x0A00
#define WINVER 0x0A00
#include <windows.h>
#include <stdio.h>

typedef DWORD (WINAPI *fn_Offer)(PVOID, SIZE_T, DWORD);
typedef DWORD (WINAPI *fn_Reclaim)(const void *, SIZE_T);

static fn_Offer pOffer;
static fn_Reclaim pReclaim;

static void show(const char *label, DWORD r)
{
    printf("%s -> %lu\n", label, (unsigned long)r);
}

int main(void)
{
    HMODULE k = GetModuleHandleA("kernel32.dll");
    const SIZE_T pg = 0x1000;
    MEMORY_BASIC_INFORMATION mbi;
    char *q, *again, *r, *s;

    pOffer = (fn_Offer)GetProcAddress(k, "OfferVirtualMemory");
    pReclaim = (fn_Reclaim)GetProcAddress(k, "ReclaimVirtualMemory");
    if (!pOffer || !pReclaim)
    {
        printf("functions missing\n");
        return 0;
    }

    /* case 1: offered page is freed, then committed again at the same address */
    q = VirtualAlloc(NULL, 4 * pg, MEM_RESERVE | MEM_COMMIT, PAGE_READWRITE);
    if (!q)
    {
        printf("VirtualAlloc failed\n");
        return 0;
    }
    show("case1 offer page 0", pOffer(q, pg, 4));
    VirtualFree(q, 0, MEM_RELEASE);
    again = VirtualAlloc(q, 4 * pg, MEM_RESERVE | MEM_COMMIT, PAGE_READWRITE);
    if (again)
    {
        show("case1 reclaim page 0 of new, never offered memory", pReclaim(again, pg));
        VirtualFree(again, 0, MEM_RELEASE);
    }
    else printf("case1 address not reused\n");

    /* case 2: reclaim over an offered pair plus one page that was never offered */
    r = VirtualAlloc(NULL, 3 * pg, MEM_RESERVE | MEM_COMMIT, PAGE_READWRITE);
    if (r)
    {
        show("case2 offer pages 0-1", pOffer(r, 2 * pg, 4));
        show("case2 reclaim pages 0-2", pReclaim(r, 3 * pg));
        if (VirtualQuery(r, &mbi, sizeof(mbi)))
            printf("case2 page 0 protect after failed reclaim: 0x%lx\n", (unsigned long)mbi.Protect);
        show("case2 reclaim pages 0-1", pReclaim(r, 2 * pg));
        VirtualFree(r, 0, MEM_RELEASE);
    }

    /* case 3: reclaim with a size that is not a whole number of pages */
    s = VirtualAlloc(NULL, 2 * pg, MEM_RESERVE | MEM_COMMIT, PAGE_READWRITE);
    if (s)
    {
        show("case3 offer page 0", pOffer(s, pg, 4));
        show("case3 reclaim 100 bytes of page 0", pReclaim(s, 100));
        show("case3 reclaim page 0", pReclaim(s, pg));
        VirtualFree(s, 0, MEM_RELEASE);
    }

    return 0;
}
