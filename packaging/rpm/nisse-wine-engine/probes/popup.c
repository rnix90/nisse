/* SPDX-License-Identifier: GPL-2.0-or-later
 * CalculatePopupWindowPosition() (N-927l): Microsoft's sign-in page inside Outlook asks it, and Outlook ended the sign-in with "The file USER32.dll is incompatible".
 * model() is what the patch does. It was changed until none of a quarter of a million positions differed from Windows 11; the rules are in Microsoft's documentation,
 * but for these two: past the exclude rectangle the window goes to the side it is aligned to first, and there the work area counts even for a point outside it.
 * Runs on Windows and on Wine. With a number N it prints every Nth difference. */
#include <stdio.h>
#include <windows.h>
#ifndef TPM_WORKAREA
#define TPM_WORKAREA 0x10000
#endif
typedef BOOL (WINAPI *CALC)(const POINT *, const SIZE *, UINT, RECT *, RECT *);
static BOOL hits(LONG x, LONG y, const SIZE *s, const RECT *ex) { RECT c, o; SetRect(&c, x, y, x + s->cx, y + s->cy); return IntersectRect(&o, &c, ex); }
static BOOL beside(LONG *x, LONG size, LONG before, LONG after, LONG low, LONG high, BOOL first)
{
    int i;
    for (i = 0; i < 2; i++, first = !first) {
        if (first && before - size >= low) { *x = before - size; return TRUE; }
        if (!first && after + size <= high) { *x = after; return TRUE; }
    }
    return FALSE;
}
static BOOL model(const POINT *a, const SIZE *s, UINT flags, RECT *ex, RECT *pos)
{
    MONITORINFO mi = { sizeof(mi) }; RECT b, w; LONG x, y;
    GetMonitorInfoW(MonitorFromPoint(*a, MONITOR_DEFAULTTONEAREST), &mi); w = mi.rcWork;
    b = flags & TPM_WORKAREA || PtInRect(&w, *a) ? w : mi.rcMonitor;
    x = flags & TPM_CENTERALIGN ? a->x - s->cx / 2 : flags & TPM_RIGHTALIGN ? a->x - s->cx : a->x;
    y = flags & TPM_VCENTERALIGN ? a->y - s->cy / 2 : flags & TPM_BOTTOMALIGN ? a->y - s->cy : a->y;
    if (x + s->cx > b.right) x = b.right - s->cx; if (x < b.left) x = b.left;
    if (y + s->cy > b.bottom) y = b.bottom - s->cy; if (y < b.top) y = b.top;
    if (ex && hits(x, y, s, ex)) {
        if (flags & TPM_VERTICAL) { if (!beside(&y, s->cy, ex->top, ex->bottom, w.top, w.bottom, flags & TPM_BOTTOMALIGN)) beside(&x, s->cx, ex->left, ex->right, w.left, w.right, flags & TPM_RIGHTALIGN); }
        else if (!beside(&x, s->cx, ex->left, ex->right, w.left, w.right, flags & TPM_RIGHTALIGN)) beside(&y, s->cy, ex->top, ex->bottom, w.top, w.bottom, flags & TPM_BOTTOMALIGN);
    }
    SetRect(pos, x, y, x + s->cx, y + s->cy); return TRUE;
}
static void refused(CALC calc, const char *what, const POINT *a, const SIZE *s, UINT f, RECT *ex, RECT *pos)
{
    BOOL ok; SetLastError(0xdeadbeef); ok = calc(a, s, f, ex, pos); printf("%-18s %d %lu\n", what, ok, ok ? 0 : GetLastError());
}
int main(int argc, char **argv)
{
    static const int at[] = { -40, 0, 5, 150, 500, 960, 1500, 1780, 1836, 1839, 1840, 1880, 1915, 1960 }; static const int sizes[][2] = { { 100, 60 }, { 301, 201 }, { 900, 700 }, { 2500, 40 }, { 0, 0 } };
    static const int around[][4] = { { 0,0,0,0 }, { -10,-10,10,10 }, { 0,0,120,30 }, { -200,-20,0,0 }, { -300,-300,300,300 }, { 20,20,60,60 } };
    CALC calc = (CALC)GetProcAddress(GetModuleHandleA("user32"), "CalculatePopupWindowPosition"); MONITORINFO mi = { sizeof(mi) }; POINT zero = { 0, 0 };
    int ax, ay, s, e, h, v, m, n = 0, bad[2][7] = { { 0 } }, shown = 0; UINT hs[] = { 0, TPM_CENTERALIGN, TPM_RIGHTALIGN, TPM_CENTERALIGN | TPM_RIGHTALIGN }, vs[] = { 0, TPM_VCENTERALIGN, TPM_BOTTOMALIGN, TPM_VCENTERALIGN | TPM_BOTTOMALIGN }, ms[] = { 0, TPM_VERTICAL, TPM_WORKAREA, TPM_LAYOUTRTL };
    if (!calc) { printf("no such function\n"); return 1; } SetProcessDPIAware(); GetMonitorInfoW(MonitorFromPoint(zero, MONITOR_DEFAULTTOPRIMARY), &mi);
    if (argc > 1) printf("monitor %ld %ld work %ld %ld %ld %ld\n", mi.rcMonitor.right, mi.rcMonitor.bottom, mi.rcWork.left, mi.rcWork.top, mi.rcWork.right, mi.rcWork.bottom);
    for (ax = 0; ax < 14; ax++) for (ay = 0; ay < 14; ay++) for (s = 0; s < 5; s++) for (e = -1; e < 6; e++) for (h = 0; h < 4; h++) for (v = 0; v < 4; v++) for (m = 0; m < 4; m++) {
        POINT a = { at[ax] * mi.rcMonitor.right / 1920, at[ay] * mi.rcMonitor.bottom / 1920 }; SIZE z = { sizes[s][0], sizes[s][1] }; RECT ex, r1 = { 1,1,1,1 }, r2 = { 2,2,2,2 }; UINT f = hs[h] | vs[v] | ms[m]; BOOL ok1, ok2;
        if (MonitorFromPoint(a, MONITOR_DEFAULTTONEAREST) != MonitorFromPoint(zero, MONITOR_DEFAULTTOPRIMARY)) continue;
        if (e >= 0) SetRect(&ex, a.x + around[e][0], a.y + around[e][1], a.x + around[e][2], a.y + around[e][3]);
        ok1 = calc(&a, &z, f, e < 0 ? NULL : &ex, &r1); ok2 = model(&a, &z, f, e < 0 ? NULL : &ex, &r2); n++;
        if (ok1 != ok2 || !EqualRect(&r1, &r2)) { bad[0][e + 1]++; if (argc > 1 && shown++ % atoi(argv[1]) == 0) printf("anchor %ld,%ld size %ld,%ld flags %05x exclude %d: %d %ld,%ld %ldx%ld model %ld,%ld\n", a.x, a.y, z.cx, z.cy, f, e, ok1, r1.left, r1.top, r1.right - r1.left, r1.bottom - r1.top, r2.left, r2.top); }
        else bad[1][e + 1]++;
    }
    for (e = 0; e < 7; e++) printf("exclude rectangle %d: %s, %d differ from the model\n", e, bad[1][e] > 1000 ? "tried" : "not tried", bad[0][e]);
    { POINT p = { 100, 100 }; SIZE z = { 50, 50 }, neg = { -5, 50 }, neg2 = { 50, -5 }; RECT r, odd = { 200, 200, 100, 100 };
      refused(calc, "all well", &p, &z, 0, NULL, &r); refused(calc, "no point", NULL, &z, 0, NULL, &r); refused(calc, "no size", &p, NULL, 0, NULL, &r); refused(calc, "no result", &p, &z, 0, NULL, NULL);
      refused(calc, "negative width", &p, &neg, 0, NULL, &r); refused(calc, "negative height", &p, &neg2, 0, NULL, &r); refused(calc, "exclude inside out", &p, &z, 0, &odd, &r);
      for (n = 0; n < 32; n++) { char t[32]; sprintf(t, "flag %08x", 1u << n); refused(calc, t, &p, &z, 1u << n, NULL, &r); }
      refused(calc, "center and right", &p, &z, TPM_CENTERALIGN | TPM_RIGHTALIGN, NULL, &r); refused(calc, "middle and bottom", &p, &z, TPM_VCENTERALIGN | TPM_BOTTOMALIGN, NULL, &r); }
    return 0;
}
