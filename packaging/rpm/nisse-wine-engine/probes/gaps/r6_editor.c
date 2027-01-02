/* SPDX-License-Identifier: LGPL-2.1-or-later */
/* Rules of riched20 for three causes: RTF-looking text given to
   EM_REPLACESEL and EM_SETTEXTEX, EM_FORMATRANGE paging, and the
   default word break for WB_ISDELIMITER. Windows set-up as in Wine's test. */
#include <windows.h>
#include <richedit.h>
#include <stdio.h>
#include <string.h>

/* Class names of RichEdit 2.0; the header of the toolchain may lack them. */
#define RICHEDIT_CLASS20A "RichEdit20A"
#define RICHEDIT_CLASS20W L"RichEdit20W"

static HMODULE hmod;

/* Print s; CR, LF, TAB and backslash as two-character escapes, other
   bytes outside printable ASCII as \xHH. */
static void put_escaped(const char *s)
{
    const unsigned char *p = (const unsigned char *)s;
    for (; *p; p++)
    {
        if (*p == '\r') fputs("\\r", stdout);
        else if (*p == '\n') fputs("\\n", stdout);
        else if (*p == '\t') fputs("\\t", stdout);
        else if (*p == '\\') fputs("\\\\", stdout);
        else if (*p >= 0x20 && *p < 0x7f) putchar(*p);
        else printf("\\x%02x", *p);
    }
}

/* Print the code units of a wide string as hex, four digits each. */
static void put_wide_hex(const WCHAR *s)
{
    for (; *s; s++)
        printf("%04x", (unsigned int)*s);
}

/* A RichEdit 2.0 control as Wine's test makes it, with no parent window. */
static HWND new_richedit(void)
{
    return CreateWindowA(RICHEDIT_CLASS20A, NULL,
                         ES_MULTILINE | WS_POPUP | WS_HSCROLL | WS_VSCROLL | WS_VISIBLE,
                         0, 0, 200, 60, NULL, NULL, hmod, NULL);
}

/* Print the selection, the text length and the text, without a newline. */
static void put_state(HWND h)
{
    CHARRANGE cr;
    char buf[512];
    LRESULT len;

    cr.cpMin = -9;
    cr.cpMax = -9;
    SendMessageA(h, EM_EXGETSEL, 0, (LPARAM)&cr);
    len = SendMessageA(h, WM_GETTEXTLENGTH, 0, 0);
    buf[0] = 0;
    SendMessageA(h, WM_GETTEXT, sizeof(buf), (LPARAM)buf);
    printf(" sel=%ld-%ld len=%ld text=\"", (long)cr.cpMin, (long)cr.cpMax, (long)len);
    put_escaped(buf);
    printf("\"");
}

/* EM_REPLACESEL on a control that holds pre, with sel selected. */
static void row_replacesel(const char *pre, LONG selmin, LONG selmax, const char *text)
{
    HWND h = new_richedit();
    LRESULT r;

    printf("EM_REPLACESEL: pre=\"");
    put_escaped(pre);
    printf("\" sel=%ld-%ld in=\"", selmin, selmax);
    put_escaped(text);
    printf("\" ->");

    SendMessageA(h, WM_SETTEXT, 0, (LPARAM)pre);
    SendMessageA(h, EM_SETSEL, (WPARAM)selmin, (LPARAM)selmax);
    r = SendMessageA(h, EM_REPLACESEL, 0, (LPARAM)text);
    printf(" %ld", (long)r);
    put_state(h);
    printf("\n");
    DestroyWindow(h);
}

/* EM_SETTEXTEX with flags (codepage CP_ACP), then the vertical scroll. */
static void row_settextex(const char *pre, LONG selmin, LONG selmax, DWORD flags, const char *text)
{
    HWND h = new_richedit();
    SETTEXTEX st;
    SCROLLINFO si;
    LRESULT r;

    printf("EM_SETTEXTEX: pre=\"");
    put_escaped(pre);
    printf("\" sel=%ld-%ld flags=%lu in=\"", selmin, selmax, (unsigned long)flags);
    put_escaped(text);
    printf("\" ->");

    SendMessageA(h, WM_SETTEXT, 0, (LPARAM)pre);
    SendMessageA(h, EM_SETSEL, (WPARAM)selmin, (LPARAM)selmax);
    st.flags = flags;
    st.codepage = CP_ACP;
    r = SendMessageA(h, EM_SETTEXTEX, (WPARAM)&st, (LPARAM)text);
    si.cbSize = sizeof(si);
    si.fMask = SIF_ALL;
    GetScrollInfo(h, SB_VERT, &si);
    printf(" %ld vpos=%d vmax=%d", (long)r, si.nPos, si.nMax);
    put_state(h);
    printf("\n");
    DestroyWindow(h);
}

/* EM_FORMATRANGE on text in a window of width_px by height_px pixels
   (rc values are twips), optionally a second page from the first page's end. */
static void row_formatrange(const char *text, LONG width_px, LONG height_px, BOOL display,
                            LONG cpmin, LONG cpmax, BOOL two_pages, BOOL use_hdc)
{
    HWND h = new_richedit();
    HDC hdc = GetDC(h);
    int tpp_x = 1440 / GetDeviceCaps(hdc, LOGPIXELSX);
    int tpp_y = 1440 / GetDeviceCaps(hdc, LOGPIXELSY);
    FORMATRANGE fr;
    LRESULT r1, r2 = -1, reset;
    long bottom1, bottom2 = -1;

    SendMessageA(h, WM_SETTEXT, 0, (LPARAM)text);

    memset(&fr, 0, sizeof(fr));
    fr.hdc = use_hdc ? hdc : NULL;
    fr.hdcTarget = use_hdc ? hdc : NULL;
    fr.rc.left = fr.rcPage.left = 0;
    fr.rc.top = fr.rcPage.top = 0;
    fr.rc.right = fr.rcPage.right = width_px * tpp_x;
    fr.rc.bottom = fr.rcPage.bottom = height_px * tpp_y;
    fr.chrg.cpMin = cpmin;
    fr.chrg.cpMax = cpmax;

    r1 = SendMessageA(h, EM_FORMATRANGE, display, (LPARAM)&fr);
    bottom1 = fr.rc.bottom;
    if (two_pages)
    {
        fr.chrg.cpMin = r1;
        r2 = SendMessageA(h, EM_FORMATRANGE, display, (LPARAM)&fr);
        bottom2 = fr.rc.bottom;
    }
    reset = SendMessageA(h, EM_FORMATRANGE, FALSE, 0);

    printf("EM_FORMATRANGE: text=\"");
    put_escaped(text);
    printf("\" w=%ld h=%ld d=%d cp=%ld,%ld%s ->",
           width_px, height_px, display ? 1 : 0, cpmin, cpmax, use_hdc ? "" : " hdc=null");
    printf(" %ld bottom=%ld", (long)r1, bottom1);
    if (two_pages)
        printf(" 2nd=%ld bottom=%ld", (long)r2, bottom2);
    printf(" reset=%ld\n", (long)reset);

    ReleaseDC(h, hdc);
    DestroyWindow(h);
}

/* EM_FORMATRANGE reset call on a fresh control, with no text and no page. */
static void row_formatrange_reset(void)
{
    HWND h = new_richedit();
    LRESULT r;

    r = SendMessageA(h, EM_FORMATRANGE, FALSE, 0);
    printf("EM_FORMATRANGE: reset, fresh control -> %ld\n", (long)r);
    DestroyWindow(h);
}

/* WB_ISDELIMITER on a Unicode control holding the wide text. */
static void row_delim_w(const WCHAR *text, LPARAM start)
{
    HWND h = CreateWindowW(RICHEDIT_CLASS20W, NULL,
                           ES_MULTILINE | WS_POPUP | WS_HSCROLL | WS_VSCROLL | WS_VISIBLE,
                           0, 0, 200, 60, NULL, NULL, hmod, NULL);
    LRESULT r;

    SendMessageW(h, WM_SETTEXT, 0, (LPARAM)text);
    r = SendMessageW(h, EM_FINDWORDBREAK, WB_ISDELIMITER, start);
    printf("EM_FINDWORDBREAK(W): text=");
    put_wide_hex(text);
    printf(" start=%ld -> %ld\n", (long)start, (long)r);
    DestroyWindow(h);
}

/* WB_ISDELIMITER on an ANSI control holding the text. */
static void row_delim_a(const char *text, LPARAM start)
{
    HWND h = new_richedit();
    LRESULT r;

    SendMessageA(h, WM_SETTEXT, 0, (LPARAM)text);
    r = SendMessageA(h, EM_FINDWORDBREAK, WB_ISDELIMITER, start);
    printf("EM_FINDWORDBREAK(A): text=\"");
    put_escaped(text);
    printf("\" start=%ld -> %ld\n", (long)start, (long)r);
    DestroyWindow(h);
}

int main(void)
{
    static const WCHAR w_tab[] = {0x0009, 0};
    static const WCHAR w_lf[] = {0x000a, 0};
    static const WCHAR w_vt[] = {0x000b, 0};
    static const WCHAR w_ff[] = {0x000c, 0};
    static const WCHAR w_cr[] = {0x000d, 0};
    static const WCHAR w_sp[] = {0x0020, 0};
    static const WCHAR w_bang[] = {0x0021, 0};
    static const WCHAR w_comma[] = {0x002c, 0};
    static const WCHAR w_minus[] = {0x002d, 0};
    static const WCHAR w_dot[] = {0x002e, 0};
    static const WCHAR w_zero[] = {0x0030, 0};
    static const WCHAR w_a[] = {0x0041, 0};
    static const WCHAR w_del[] = {0x007f, 0};
    static const WCHAR w_nbsp[] = {0x00a0, 0};
    static const WCHAR w_ideo[] = {0x3000, 0};
    static const WCHAR w_pua[] = {0xf020, 0};
    static const WCHAR w_euro[] = {0x20ac, 0};
    static const WCHAR w_han[] = {0x4e00, 0};
    static const WCHAR w_en[] = {0x2002, 0};
    static const WCHAR w_em[] = {0x2003, 0};
    static const WCHAR w_fwat[] = {0xff20, 0};
    static const WCHAR w_ab_sp[] = {'a', ' ', 'b', 0};

    setvbuf(stdout, NULL, _IONBF, 0);

    hmod = LoadLibraryA("riched20.dll");
    if (!hmod)
    {
        printf("LoadLibrary(riched20.dll) failed\n");
        return 1;
    }

    /* Cause 1: RTF-looking text in EM_REPLACESEL, on an empty control. */
    row_replacesel("", 0, 0, "abc");
    row_replacesel("", 0, 0, "{\\rtf1 TestSomeText}");
    row_replacesel("", 0, 0, "{\\urtf1 TestSomeText}");
    row_replacesel("", 0, 0, "{\\rtf1 A\\par B}");
    row_replacesel("", 0, 0, "{\\rtf1 A\\line B}");
    row_replacesel("", 0, 0, "{\\rtf1 A\\par}");
    row_replacesel("", 0, 0, "{\\rtf1 A}");
    row_replacesel("", 0, 0, "{\\rtf1 A");
    row_replacesel("", 0, 0, "{\\rtf1 A\\par B");
    row_replacesel("", 0, 0, "{\\rtf");
    row_replacesel("", 0, 0, "{\\rtfx A}");
    row_replacesel("", 0, 0, "{\\xyz A}");
    row_replacesel("", 0, 0, "{rtf1 A}");
    row_replacesel("", 0, 0, " {\\rtf1 A}");
    row_replacesel("", 0, 0, "\\rtf1 A");
    row_replacesel("", 0, 0, "{\\rtf1 A}{\\rtf1 B}");
    row_replacesel("", 0, 0, "{\\rtf1 A}B");
    row_replacesel("", 0, 0, "a\nb");
    row_replacesel("", 0, 0, "a\r\nb");
    row_replacesel("", 0, 0, "a\rb");
    row_replacesel("", 0, 0, "a\tb");
    row_replacesel("", 0, 0, "");
    /* Cause 1: the same with the word "Wine" in the control and sel 1-2 selected. */
    row_replacesel("Wine", 1, 2, "{\\rtf1 TestSomeText}");
    row_replacesel("Wine", 1, 2, "abc");
    row_replacesel("Wine", 1, 2, "{\\rtf1 A\\par B}");

    /* Cause 1: EM_SETTEXTEX, every flag value, on an empty control. */
    row_settextex("", 0, 0, 0, "{\\rtf 1\\par 2\\par 3\\par 4\\par 5\\par 6\\par 7\\par 8\\par 9\\par}");
    row_settextex("", 0, 0, 2, "{\\rtf 1\\par 2\\par 3\\par 4\\par 5\\par 6\\par 7\\par 8\\par 9\\par}");
    row_settextex("", 0, 0, 0, "{\\rtf1 A\\par}");
    row_settextex("", 0, 0, 2, "{\\rtf1 A\\par}");
    row_settextex("", 0, 0, 3, "{\\rtf 1\\par 2\\par 3\\par 4\\par 5\\par 6\\par 7\\par 8\\par 9\\par}");
    row_settextex("", 0, 0, 0, "{\\rtf1 TestSomeText}");
    row_settextex("", 0, 0, 1, "{\\rtf1 TestSomeText}");
    row_settextex("", 0, 0, 2, "{\\rtf1 TestSomeText}");
    row_settextex("", 0, 0, 4, "{\\rtf1 TestSomeText}");
    row_settextex("", 0, 0, 8, "{\\rtf1 TestSomeText}");
    row_settextex("", 0, 0, 0, "a\r\nb");
    row_settextex("", 0, 0, 2, "a\r\nb");
    row_settextex("", 0, 0, 0, "a\r\n");
    /* Cause 1: EM_SETTEXTEX on the selected word of "Wine". */
    row_settextex("Wine", 1, 2, 0, "{\\rtf 1\\par 2\\par 3\\par 4\\par 5\\par 6\\par 7\\par 8\\par 9\\par}");
    row_settextex("Wine", 1, 2, 2, "{\\rtf 1\\par 2\\par 3\\par 4\\par 5\\par 6\\par 7\\par 8\\par 9\\par}");
    row_settextex("Wine", 1, 2, 0, "a\r\nb");

    /* Cause 2: EM_FORMATRANGE, text by width, height and display flag. */
    row_formatrange("a", 400, 500, TRUE, 0, -1, FALSE, TRUE);
    row_formatrange("a", 60, 500, TRUE, 0, -1, FALSE, TRUE);
    row_formatrange("a", 20, 500, TRUE, 0, -1, FALSE, TRUE);
    row_formatrange("ab", 400, 500, TRUE, 0, -1, FALSE, TRUE);
    row_formatrange("ab", 60, 500, TRUE, 0, -1, FALSE, TRUE);
    row_formatrange("ab", 20, 500, TRUE, 0, -1, FALSE, TRUE);
    row_formatrange("aaaa bbbb cccc", 400, 500, TRUE, 0, -1, FALSE, TRUE);
    row_formatrange("aaaa bbbb cccc", 60, 500, TRUE, 0, -1, FALSE, TRUE);
    row_formatrange("aaaa bbbb cccc", 20, 500, TRUE, 0, -1, FALSE, TRUE);
    row_formatrange("line1\r\nline2", 400, 500, TRUE, 0, -1, FALSE, TRUE);
    row_formatrange("line1\r\nline2", 60, 500, TRUE, 0, -1, FALSE, TRUE);
    row_formatrange("line1\r\nline2", 20, 500, TRUE, 0, -1, FALSE, TRUE);
    row_formatrange("aaaa bbbb cccc", 60, 30, TRUE, 0, -1, FALSE, TRUE);
    row_formatrange("aaaa bbbb cccc", 60, 10, TRUE, 0, -1, FALSE, TRUE);
    row_formatrange("aaaa bbbb cccc", 60, 0, TRUE, 0, -1, FALSE, TRUE);
    row_formatrange("aaaa bbbb cccc", 1, 500, TRUE, 0, -1, FALSE, TRUE);
    row_formatrange("a", 60, 500, FALSE, 0, -1, FALSE, TRUE);
    row_formatrange("ab", 60, 500, FALSE, 0, -1, FALSE, TRUE);
    row_formatrange("aaaa bbbb cccc", 60, 500, FALSE, 0, -1, FALSE, TRUE);
    row_formatrange("line1\r\nline2", 60, 500, FALSE, 0, -1, FALSE, TRUE);
    /* Cause 2: EM_FORMATRANGE, character range and second page. */
    row_formatrange("aaaa bbbb cccc", 60, 500, TRUE, 0, 5, FALSE, TRUE);
    row_formatrange("aaaa bbbb cccc", 60, 500, TRUE, 5, -1, FALSE, TRUE);
    row_formatrange("aaaa bbbb cccc", 60, 500, TRUE, 13, -1, FALSE, TRUE);
    row_formatrange("aaaa bbbb cccc", 60, 500, TRUE, 14, -1, FALSE, TRUE);
    row_formatrange("aaaa bbbb cccc", 60, 500, TRUE, 100, -1, FALSE, TRUE);
    row_formatrange("aaaa bbbb cccc", 60, 500, TRUE, 0, 0, FALSE, TRUE);
    row_formatrange("aaaa bbbb cccc", 60, 500, TRUE, 0, 14, FALSE, TRUE);
    row_formatrange("aaaa bbbb cccc", 60, 500, TRUE, 0, 13, FALSE, TRUE);
    row_formatrange("aaaa bbbb cccc", 60, 500, TRUE, 0, 12, FALSE, TRUE);
    row_formatrange("aaaa bbbb cccc", 60, 500, TRUE, 0, 10, FALSE, TRUE);
    row_formatrange("aaaa bbbb cccc", 60, 500, TRUE, 0, -1, TRUE, TRUE);
    row_formatrange("aaaa bbbb cccc", 60, 10, TRUE, 0, -1, TRUE, TRUE);
    row_formatrange("line1\r\nline2", 60, 500, TRUE, 0, -1, TRUE, TRUE);
    row_formatrange("aaaa bbbb cccc", 60, 500, TRUE, 0, -1, FALSE, FALSE);
    row_formatrange_reset();

    /* Cause 3: WB_ISDELIMITER on the wide control, one character at a time. */
    row_delim_w(w_tab, 0);
    row_delim_w(w_lf, 0);
    row_delim_w(w_vt, 0);
    row_delim_w(w_ff, 0);
    row_delim_w(w_cr, 0);
    row_delim_w(w_sp, 0);
    row_delim_w(w_bang, 0);
    row_delim_w(w_comma, 0);
    row_delim_w(w_minus, 0);
    row_delim_w(w_dot, 0);
    row_delim_w(w_zero, 0);
    row_delim_w(w_a, 0);
    row_delim_w(w_del, 0);
    row_delim_w(w_nbsp, 0);
    row_delim_w(w_ideo, 0);
    row_delim_w(w_pua, 0);
    row_delim_w(w_euro, 0);
    row_delim_w(w_han, 0);
    row_delim_w(w_en, 0);
    row_delim_w(w_em, 0);
    row_delim_w(w_fwat, 0);
    /* Cause 3: WB_ISDELIMITER on the ANSI control, one character at a time. */
    row_delim_a("\t", 0);
    row_delim_a("\n", 0);
    row_delim_a("\v", 0);
    row_delim_a("\f", 0);
    row_delim_a("\r", 0);
    row_delim_a(" ", 0);
    row_delim_a("!", 0);
    row_delim_a(",", 0);
    row_delim_a("-", 0);
    row_delim_a(".", 0);
    row_delim_a("\x7f", 0);
    /* Cause 3: the start argument, on "a b" with the space at index 1. */
    row_delim_w(w_ab_sp, 0);
    row_delim_w(w_ab_sp, 1);
    row_delim_w(w_ab_sp, 2);
    row_delim_a("a b", 0);
    row_delim_a("a b", 1);
    row_delim_a("a b", 2);
    row_delim_w(w_ab_sp, 3);
    row_delim_a("a b", 3);

    FreeLibrary(hmod);
    return 0;
}
