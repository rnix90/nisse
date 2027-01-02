/* SPDX-License-Identifier: LGPL-2.1-or-later */
/*
 * Second bookmark test for the wevtapi group: rendering without a record id,
 * several bookmarks, and XML the reader may take differently.
 * Only results that are the same on every computer are printed.
 */

#include <windows.h>
#include <stdio.h>
#include <stdlib.h>
#include <wchar.h>

typedef void *EVT_HANDLE;

typedef EVT_HANDLE (WINAPI *PFN_EvtCreateBookmark)(LPCWSTR);
typedef BOOL (WINAPI *PFN_EvtRender)(EVT_HANDLE, EVT_HANDLE, DWORD, DWORD, void *, DWORD *, DWORD *);
typedef BOOL (WINAPI *PFN_EvtClose)(EVT_HANDLE);

#define RENDER_BOOKMARK 2

static PFN_EvtCreateBookmark p_EvtCreateBookmark;
static PFN_EvtRender p_EvtRender;
static PFN_EvtClose p_EvtClose;

/* Prints the text with line breaks and non-ASCII characters made visible. */
static void show_text(const WCHAR *s)
{
    for (; *s; s++)
    {
        if (*s == '\r') printf("\\r");
        else if (*s == '\n') printf("\\n");
        else if (*s < 128) putchar(*s);
        else putchar('?');
    }
}

static void create_case(const char *desc, const WCHAR *xml)
{
    EVT_HANDLE h;

    SetLastError(0);
    h = p_EvtCreateBookmark(xml);
    if (h)
    {
        printf("EvtCreateBookmark: %s -> valid handle\n", desc);
        p_EvtClose(h);
    }
    else
        printf("EvtCreateBookmark: %s -> NULL, error %lu\n", desc, GetLastError());
}

/* Renders the bookmark with a buffer made for the size asked for by Windows. */
static void render_text(const char *desc, EVT_HANDLE bm)
{
    DWORD used = 0, pc = 0;
    WCHAR *text;
    BOOL ok;

    p_EvtRender(NULL, bm, RENDER_BOOKMARK, 0, NULL, &used, &pc);
    text = malloc((used + sizeof(WCHAR)) * 2);
    if (!text)
    {
        printf("EvtRender: %s -> out of memory\n", desc);
        return;
    }
    ok = p_EvtRender(NULL, bm, RENDER_BOOKMARK, used, text, &used, &pc);
    printf("EvtRender: %s -> %s, text: \"", desc, ok ? "TRUE" : "FALSE");
    show_text(text);
    printf("\"\n");
    free(text);
}

static void bookmark_cases(void)
{
    EVT_HANDLE bm;

    create_case("RecordId with trailing text",
                L"<BookmarkList><Bookmark Channel='Application' RecordId='5x' IsCurrent='true'/></BookmarkList>");
    create_case("RecordId with spaces inside quotes",
                L"<BookmarkList><Bookmark Channel='Application' RecordId=' 5 ' IsCurrent='true'/></BookmarkList>");
    create_case("two bookmarks both current",
                L"<BookmarkList><Bookmark Channel='Application' RecordId='1' IsCurrent='true'/>"
                L"<Bookmark Channel='System' RecordId='2' IsCurrent='true'/></BookmarkList>");
    create_case("first bookmark without RecordId, second with",
                L"<BookmarkList><Bookmark Channel='Application'/>"
                L"<Bookmark Channel='System' RecordId='2' IsCurrent='false'/></BookmarkList>");
    create_case("unknown attribute",
                L"<BookmarkList><Bookmark Channel='Application' RecordId='1' Foo='1' IsCurrent='true'/></BookmarkList>");
    create_case("text inside Bookmark",
                L"<BookmarkList><Bookmark Channel='Application' RecordId='1'>x</Bookmark></BookmarkList>");
    create_case("Channel with amp entity",
                L"<BookmarkList><Bookmark Channel='Sys&amp;tem' RecordId='1' IsCurrent='true'/></BookmarkList>");
    create_case("open and close tags",
                L"<BookmarkList><Bookmark Channel='Application' RecordId='1' IsCurrent='true'></Bookmark></BookmarkList>");
    create_case("IsCurrent True",
                L"<BookmarkList><Bookmark Channel='Application' RecordId='1' IsCurrent='True'/></BookmarkList>");
    create_case("IsCurrent 1",
                L"<BookmarkList><Bookmark Channel='Application' RecordId='1' IsCurrent='1'/></BookmarkList>");
    create_case("XML declaration first",
                L"<?xml version='1.0'?><BookmarkList><Bookmark Channel='Application' RecordId='1' IsCurrent='true'/></BookmarkList>");

    /* Rendering: sizes, NULL arguments and bookmarks without a record id. */
    bm = p_EvtCreateBookmark(L"<BookmarkList><Bookmark Channel='Application' RecordId='1' IsCurrent='true'/></BookmarkList>");
    if (bm)
    {
        p_EvtClose(bm);
    }

    bm = p_EvtCreateBookmark(L"<BookmarkList><Bookmark Channel='Application'/></BookmarkList>");
    if (bm)
    {
        render_text("bookmark without RecordId", bm);
        p_EvtClose(bm);
    }

    bm = p_EvtCreateBookmark(L"<BookmarkList><Bookmark Channel='Application' RecordId='1' IsCurrent='true'/>"
                             L"<Bookmark Channel='System' RecordId='2' IsCurrent='false'/></BookmarkList>");
    if (bm)
    {
        render_text("two bookmarks", bm);
        p_EvtClose(bm);
    }
}

int main(void)
{
    HMODULE wevt = LoadLibraryA("wevtapi.dll");

    if (!wevt)
    {
        printf("wevtapi.dll: not loaded\n");
        return 1;
    }
    p_EvtCreateBookmark = (PFN_EvtCreateBookmark)GetProcAddress(wevt, "EvtCreateBookmark");
    p_EvtRender = (PFN_EvtRender)GetProcAddress(wevt, "EvtRender");
    p_EvtClose = (PFN_EvtClose)GetProcAddress(wevt, "EvtClose");
    if (!p_EvtCreateBookmark || !p_EvtRender || !p_EvtClose)
    {
        printf("bookmark functions: not found\n");
        FreeLibrary(wevt);
        return 1;
    }

    setvbuf(stdout, NULL, _IONBF, 0);
    bookmark_cases();

    FreeLibrary(wevt);
    return 0;
}
