/* SPDX-License-Identifier: GPL-2.0-or-later
 * The tree of devices can be walked and has an end (N-927t): iCUE goes through it, and overflowed its stack in Wine, where CM_Get_Child said yes and gave nothing.
 * It prints only what holds for every computer, and no device. */
#define WIN32_LEAN_AND_MEAN
#include <stdio.h>
#include <string.h>
#include <windows.h>
#include <cfgmgr32.h>
static DEVINST root; static int seen, wrong_parent, wrong_depth, deepest, devices_only, twice; static DEVINST all[8192];
static CONFIGRET (WINAPI *depth_of)(ULONG *, DEVINST, ULONG);
static void walk(DEVINST node, int depth)
{
    DEVINST next, up; ULONG d; CONFIGRET ret; int i;
    if (seen >= 8192 || depth > 100) return;
    if (depth > deepest) deepest = depth;
    for (ret = CM_Get_Child(&next, node, 0); !ret && seen < 8192; ret = CM_Get_Sibling(&next, next, 0)) {
        for (i = 0; i < seen; i++) twice += all[i] == next;
        all[seen++] = next; if (CM_Get_Parent(&up, next, 0) || up != node) wrong_parent++;
        if (depth_of(&d, next, 0) || d != depth + 1) wrong_depth++;
        walk(next, depth + 1);
    }
    if (ret != CR_NO_SUCH_DEVNODE) printf("a list ends with %lu\n", ret);
}
int main(void)
{
    static WCHAR list[200000]; WCHAR id[400], *p; DEVINST node, n = 0x1234; ULONG d = 99; int missing = 0, present = 0, i; DEVINST leaf = 0;
    depth_of = (void *)GetProcAddress(GetModuleHandleA("cfgmgr32"), "CM_Get_Depth");
    printf("root %lu", CM_Locate_DevNodeW(&root, NULL, 0)); printf(", %lu", CM_Get_Device_IDW(root, id, 400, 0)); printf(" %ls\n", id);
    d = 99; printf("depth of the root %lu", depth_of(&d, root, 0)); printf(", %lu\n", d);
    printf("parent of the root %lu", CM_Get_Parent(&n, root, 0)); printf(", sibling %lu\n", CM_Get_Sibling(&n, root, 0));
    walk(root, 0);
    fprintf(stderr, "devices %d, deepest %d\n", seen, deepest);
    printf("there are devices %d\nwrong parents %d, wrong depths %d, twice %d\n", seen > 3, wrong_parent, wrong_depth, twice);
    printf("list %lu\n", CM_Get_Device_ID_ListW(NULL, list, 200000, CM_GETIDLIST_FILTER_PRESENT));
    for (p = list; *p; p += wcslen(p) + 1) {
        present++; if (CM_Locate_DevNodeW(&node, p, 0) || node == root) continue;
        for (i = 0; i < seen && all[i] != node; i++) ; missing += i == seen;
    }
    printf("present devices that are not in the tree %d\n", missing);
    for (i = 0; i < seen && !leaf; i++) if (CM_Get_Child(&n, all[i], 0)) leaf = all[i];
    n = 0x1234; printf("no child %lu", CM_Get_Child(&n, leaf, 0)); printf(", and what was there %s\n", n == 0x1234 ? "stays" : n ? "is something else" : "is 0");
    printf("no place for it %lu %lu %lu %lu\n", CM_Get_Child(NULL, root, 0), CM_Get_Sibling(NULL, root, 0), CM_Get_Parent(NULL, leaf, 0), depth_of(NULL, root, 0));
    printf("no such device %lu %lu %lu %lu\n", CM_Get_Child(&n, 0, 0), CM_Get_Sibling(&n, 0, 0), CM_Get_Parent(&n, 0, 0), depth_of(&d, 0, 0));
    printf("flags %lu %lu %lu %lu\n", CM_Get_Child(&n, root, 1), CM_Get_Sibling(&n, leaf, 1), CM_Get_Parent(&n, leaf, 1), depth_of(&d, root, 1)); return 0;
}
