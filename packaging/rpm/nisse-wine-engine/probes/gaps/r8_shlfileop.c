/* SPDX-License-Identifier: LGPL-2.1-or-later */

/*
 * Measures three rules of Windows behind known faults in Wine's shell32:
 *   A - SHFileOperation over a list: an invalid entry and its effect on the others.
 *   B - SHFileOperation rename: what happens when the target already exists.
 *   C - SHGetFileInfo: which output fields a failed call leaves untouched.
 * Every row works in its own folder below the temporary folder of this run.
 */

#include <stdio.h>
#include <string.h>
#include <windows.h>
#include <shellapi.h>

static char base[MAX_PATH * 2];

/* Makes the path of a row entry; "@" alone stands for the empty string. */
static void full_path(char *out, const char *row, const char *rel)
{
    if (rel[0] == '@')
    {
        strcpy(out, rel + 1);
        return;
    }
    sprintf(out, "%s\\%s\\%s", base, row, rel);
}

/* Joins the entries into a double null terminated list of full paths. */
static void build_list(char *buf, const char *row, const char **items)
{
    char *p = buf;
    int i;

    for (i = 0; items[i]; i++)
    {
        char tmp[MAX_PATH * 2];

        full_path(tmp, row, items[i]);
        strcpy(p, tmp);
        p += strlen(tmp) + 1;
    }
    *p = 0;
}

/* "d:rel" makes a folder; "c:X:rel" makes a file whose text is the letter X. */
static void make_entry(const char *row, const char *spec)
{
    char p[MAX_PATH * 2];
    HANDLE h;
    DWORD written;

    if (spec[0] == 'd')
    {
        full_path(p, row, spec + 2);
        if (!CreateDirectoryA(p, NULL))
            printf("setup failed %s\n", spec);
        return;
    }
    full_path(p, row, spec + 4);
    h = CreateFileA(p, GENERIC_WRITE, 0, NULL, CREATE_ALWAYS, 0, NULL);
    if (h == INVALID_HANDLE_VALUE)
    {
        printf("setup failed %s\n", spec);
        return;
    }
    WriteFile(h, &spec[2], 1, &written, NULL);
    WriteFile(h, "\n", 1, &written, NULL);
    CloseHandle(h);
}

/* Reports "no", "dir" or "file:X" where X is the first letter of the file. */
static void entry_state(char *out, const char *row, const char *rel)
{
    char p[MAX_PATH * 2];
    DWORD attr, got = 0;
    HANDLE h;
    char c = '-';

    full_path(p, row, rel);
    attr = GetFileAttributesA(p);
    if (attr == INVALID_FILE_ATTRIBUTES)
    {
        strcpy(out, "no");
        return;
    }
    if (attr & FILE_ATTRIBUTE_DIRECTORY)
    {
        strcpy(out, "dir");
        return;
    }
    h = CreateFileA(p, GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE,
                    NULL, OPEN_EXISTING, 0, NULL);
    if (h != INVALID_HANDLE_VALUE)
    {
        ReadFile(h, &c, 1, &got, NULL);
        CloseHandle(h);
    }
    sprintf(out, "file:%c", got ? c : '-');
}

/* One SHFileOperation call in a new folder: prints the result and the watched entries. */
static void fo_row(const char *label, UINT func, FILEOP_FLAGS flags, const char **setup,
                   const char **from, const char **to, const char **watch)
{
    static int seq;
    char row[16], row_path[MAX_PATH * 2], fb[2048], tb[2048], st[64];
    SHFILEOPSTRUCTA op;
    DWORD ret;
    int i;

    sprintf(row, "r%02d", ++seq);
    sprintf(row_path, "%s\\%s", base, row);
    if (!CreateDirectoryA(row_path, NULL))
    {
        printf("%s row folder failed\n", label);
        return;
    }
    for (i = 0; setup && setup[i]; i++)
        make_entry(row, setup[i]);

    build_list(fb, row, from);
    if (to)
        build_list(tb, row, to);

    memset(&op, 0, sizeof(op));
    op.wFunc = func;
    op.fFlags = flags;
    op.pFrom = fb;
    op.pTo = to ? tb : NULL;
    ret = SHFileOperationA(&op);

    printf("%s ret=%lu abort=%d", label, (unsigned long)ret, op.fAnyOperationsAborted);
    for (i = 0; watch && watch[i]; i++)
    {
        entry_state(st, row, watch[i]);
        printf(" %s=%s", watch[i], st);
    }
    printf("\n");
}

/* The handle is "kept" when it still holds the fill pattern, "null" when zero. */
static const char *icon_state(HICON h)
{
    if (h == NULL)
        return "null";
    if ((ULONG_PTR)h == (ULONG_PTR)0xcfcfcfcfcfcfcfcfull || (ULONG_PTR)h == (ULONG_PTR)0xcfcfcfcfu)
        return "kept";
    return "set";
}

static const char *field_state(const char *s)
{
    if (s[0] == 0)
        return "empty";
    if ((unsigned char)s[0] == 0xcf)
        return "kept";
    return "set";
}

/* One SHGetFileInfoA call on a folder with the usual entries; rel NULL passes a NULL path. */
static void gfi_row(const char *label, const char *rel, DWORD flags, DWORD attr)
{
    static int seq;
    char row[16], row_path[MAX_PATH * 2], p[MAX_PATH * 2];
    const char *path = NULL;
    SHFILEINFOA s;
    DWORD_PTR rc;
    int i;
    const char *specs[] = {"c:A:a", "c:B:b", "d:d1", "c:O:d1\\one", "c:X:x.exe", NULL};

    sprintf(row, "g%02d", ++seq);
    sprintf(row_path, "%s\\%s", base, row);
    CreateDirectoryA(row_path, NULL);
    for (i = 0; specs[i]; i++)
        make_entry(row, specs[i]);

    if (rel)
    {
        full_path(p, row, rel);
        path = p;
    }
    memset(&s, 0xcf, sizeof(s));
    rc = SHGetFileInfoA(path, attr, &s, sizeof(s), flags);

    printf("%s ret=%s", label, rc ? "nonzero" : "zero");
    if (flags & SHGFI_EXETYPE)
        printf(" exetype=%lu", (unsigned long)rc);
    printf(" hIcon=%s name=%s type=%s iIcon=%s attr=%s\n",
           icon_state(s.hIcon),
           field_state(s.szDisplayName),
           field_state(s.szTypeName),
           (unsigned int)s.iIcon == 0xcfcfcfcfu ? "kept" : "set",
           (unsigned long)s.dwAttributes == 0xcfcfcfcful ? "kept" : "set");
    if (s.hIcon && (ULONG_PTR)s.hIcon != (ULONG_PTR)0xcfcfcfcfcfcfcfcfull)
        DestroyIcon(s.hIcon);
}

#define LIST(...) ((const char *[]){__VA_ARGS__, NULL})

#define SETUP_A LIST("c:A:a", "c:B:b", "d:d1", "c:O:d1\\one", "d:e1")
#define SETUP_B LIST("c:A:a", "c:B:b", "d:d1", "c:O:d1\\one", "d:e1", "d:d2", "c:T:d2\\two")
#define SETUP_C LIST("c:A:a", "c:B:b", "d:d1", "c:O:d1\\one", "d:e1", "d:d2", "c:T:d2\\two", "c:P:d2\\one")

#define NOFLAGS FOF_NO_UI

static void section_a(void)
{
    fo_row("A01 del a", FO_DELETE, NOFLAGS, SETUP_A, LIST("a"), NULL, LIST("a"));
    fo_row("A02 del m", FO_DELETE, NOFLAGS, SETUP_A, LIST("m"), NULL, NULL);
    fo_row("A03 del a,m", FO_DELETE, NOFLAGS, SETUP_A, LIST("a", "m"), NULL, LIST("a"));
    fo_row("A04 del m,a", FO_DELETE, NOFLAGS, SETUP_A, LIST("m", "a"), NULL, LIST("a"));
    fo_row("A05 del a,m,b", FO_DELETE, NOFLAGS, SETUP_A, LIST("a", "m", "b"), NULL, LIST("a", "b"));
    fo_row("A06 del m,a,b", FO_DELETE, NOFLAGS, SETUP_A, LIST("m", "a", "b"), NULL, LIST("a", "b"));
    fo_row("A07 del a,b,m", FO_DELETE, NOFLAGS, SETUP_A, LIST("a", "b", "m"), NULL, LIST("a", "b"));
    fo_row("A08 del m,n", FO_DELETE, NOFLAGS, SETUP_A, LIST("m", "n"), NULL, NULL);
    fo_row("A09 del a,a", FO_DELETE, NOFLAGS, SETUP_A, LIST("a", "a"), NULL, LIST("a"));
    fo_row("A10 del empty dir", FO_DELETE, NOFLAGS, SETUP_A, LIST("e1"), NULL, LIST("e1"));
    fo_row("A11 del dir+file", FO_DELETE, NOFLAGS, SETUP_A, LIST("d1"), NULL, LIST("d1", "d1\\one"));
    fo_row("A12 del dir,dir\\one", FO_DELETE, NOFLAGS, SETUP_A, LIST("d1", "d1\\one"), NULL,
           LIST("d1", "d1\\one"));
    fo_row("A13 del dir\\one,dir", FO_DELETE, NOFLAGS, SETUP_A, LIST("d1\\one", "d1"), NULL,
           LIST("d1", "d1\\one"));
    fo_row("A14 del dir\\one,m", FO_DELETE, NOFLAGS, SETUP_A, LIST("d1\\one", "m"), NULL,
           LIST("d1\\one"));
    fo_row("A15 del m,dir", FO_DELETE, NOFLAGS, SETUP_A, LIST("m", "d1"), NULL, LIST("d1"));
    fo_row("A16 del empty dir,m", FO_DELETE, NOFLAGS, SETUP_A, LIST("e1", "m"), NULL, LIST("e1"));
    fo_row("A17 del empty entry", FO_DELETE, NOFLAGS, SETUP_A, LIST("@"), NULL, LIST("a"));
    fo_row("A18 del a,empty", FO_DELETE, NOFLAGS, SETUP_A, LIST("a", "@"), NULL, LIST("a"));
    fo_row("A19 del dir,a FILESONLY", FO_DELETE, NOFLAGS | FOF_FILESONLY, SETUP_A,
           LIST("d1", "a"), NULL, LIST("d1", "a"));
    fo_row("A20 ren a,m to x,y", FO_RENAME, NOFLAGS, SETUP_A, LIST("a", "m"), LIST("x", "y"),
           LIST("a", "x", "y"));
    fo_row("A21 ren m,a to x,y", FO_RENAME, NOFLAGS, SETUP_A, LIST("m", "a"), LIST("x", "y"),
           LIST("a", "x", "y"));
    fo_row("A22 copy a,m to e1", FO_COPY, NOFLAGS, SETUP_A, LIST("a", "m"), LIST("e1"),
           LIST("e1\\a"));
    fo_row("A23 copy m,a to e1", FO_COPY, NOFLAGS, SETUP_A, LIST("m", "a"), LIST("e1"),
           LIST("e1\\a"));
    fo_row("A24 copy a,b to e1", FO_COPY, NOFLAGS, SETUP_A, LIST("a", "b"), LIST("e1"),
           LIST("e1\\a", "e1\\b"));
    fo_row("A25 del a,b", FO_DELETE, NOFLAGS, SETUP_A, LIST("a", "b"), NULL, LIST("a", "b"));
    fo_row("A26 del a,a,b", FO_DELETE, NOFLAGS, SETUP_A, LIST("a", "a", "b"), NULL,
           LIST("a", "b"));
    fo_row("A27 del d1,d1\\one,a", FO_DELETE, NOFLAGS, SETUP_A, LIST("d1", "d1\\one", "a"), NULL,
           LIST("d1", "d1\\one", "a"));
    fo_row("A28 del missing in dir", FO_DELETE, NOFLAGS, SETUP_A, LIST("d1\\m"), NULL,
           LIST("d1\\one"));
    fo_row("A29 del missing dir", FO_DELETE, NOFLAGS, SETUP_A, LIST("zd\\m"), NULL, NULL);
    fo_row("A30 del zd\\m,a", FO_DELETE, NOFLAGS, SETUP_A, LIST("zd\\m", "a"), NULL, LIST("a"));
    fo_row("A31 del a,d1\\one,m", FO_DELETE, NOFLAGS, SETUP_A, LIST("a", "d1\\one", "m"), NULL,
           LIST("a", "d1\\one"));
}

static void section_b(void)
{
    fo_row("B01 ren a to x", FO_RENAME, NOFLAGS, SETUP_B, LIST("a"), LIST("x"), LIST("a", "x"));
    fo_row("B02 ren a to b(file)", FO_RENAME, NOFLAGS, SETUP_B, LIST("a"), LIST("b"),
           LIST("a", "b"));
    fo_row("B03 ren dir to x", FO_RENAME, NOFLAGS, SETUP_B, LIST("d1"), LIST("x"),
           LIST("d1", "x", "x\\one"));
    fo_row("B04 ren dir to e1(empty)", FO_RENAME, NOFLAGS, SETUP_B, LIST("d1"), LIST("e1"),
           LIST("d1", "e1\\one"));
    fo_row("B05 ren dir to d2(has two)", FO_RENAME, NOFLAGS, SETUP_B, LIST("d1"), LIST("d2"),
           LIST("d1", "d2\\one", "d2\\two"));
    fo_row("B06 ren dir to d2(one+two)", FO_RENAME, NOFLAGS, SETUP_C, LIST("d1"), LIST("d2"),
           LIST("d1", "d2\\one", "d2\\two"));
    fo_row("B07 ren a to d2(dir)", FO_RENAME, NOFLAGS, SETUP_B, LIST("a"), LIST("d2"),
           LIST("a", "d2"));
    fo_row("B08 ren dir to b(file)", FO_RENAME, NOFLAGS, SETUP_B, LIST("d1"), LIST("b"),
           LIST("d1", "b"));
    fo_row("B09 ren a to a", FO_RENAME, NOFLAGS, SETUP_B, LIST("a"), LIST("a"), LIST("a"));
    fo_row("B10 ren dir into itself", FO_RENAME, NOFLAGS, SETUP_B, LIST("d1"), LIST("d1\\sub"),
           LIST("d1"));
    fo_row("B11 ren a to zz\\new", FO_RENAME, NOFLAGS, SETUP_B, LIST("a"), LIST("zz\\new"),
           LIST("a"));
    fo_row("B12 ren a to b COLLIDE", FO_RENAME, NOFLAGS | FOF_RENAMEONCOLLISION, SETUP_B,
           LIST("a"), LIST("b"), LIST("a", "b", "b (2)"));
    fo_row("B13 ren dir to d2 COLLIDE", FO_RENAME, NOFLAGS | FOF_RENAMEONCOLLISION, SETUP_B,
           LIST("d1"), LIST("d2"), LIST("d1", "d2", "d2 (2)"));
    fo_row("B14 ren a to x,y", FO_RENAME, NOFLAGS, SETUP_B, LIST("a"), LIST("x", "y"),
           LIST("x", "y"));
    fo_row("B15 ren a,b to x", FO_RENAME, NOFLAGS, SETUP_B, LIST("a", "b"), LIST("x"),
           LIST("a", "b", "x"));
    fo_row("B16 ren a to empty", FO_RENAME, NOFLAGS, SETUP_B, LIST("a"), LIST("@"), LIST("a"));
    fo_row("B17 ren dir to itself", FO_RENAME, NOFLAGS, SETUP_B, LIST("d1"), LIST("d1"),
           LIST("d1"));
    fo_row("B18 ren a to x,y MULTIDEST", FO_RENAME, NOFLAGS | FOF_MULTIDESTFILES, SETUP_B,
           LIST("a"), LIST("x", "y"), LIST("a", "x", "y"));
    fo_row("B19 ren a,b to x,y MULTIDEST", FO_RENAME, NOFLAGS | FOF_MULTIDESTFILES, SETUP_B,
           LIST("a", "b"), LIST("x", "y"), LIST("a", "b", "x", "y"));
    fo_row("B20 ren dir to e1 COLLIDE", FO_RENAME, NOFLAGS | FOF_RENAMEONCOLLISION, SETUP_B,
           LIST("d1"), LIST("e1"), LIST("d1", "e1", "e1 (2)"));
    fo_row("B21 ren a,b to x,y", FO_RENAME, NOFLAGS, SETUP_B, LIST("a", "b"), LIST("x", "y"),
           LIST("a", "b", "x", "y"));
    fo_row("B22 ren a to x,y,z MULTIDEST", FO_RENAME, NOFLAGS | FOF_MULTIDESTFILES, SETUP_B,
           LIST("a"), LIST("x", "y", "z"), LIST("a", "x", "y", "z"));
    fo_row("B23 ren a to x(miss dir)", FO_RENAME, NOFLAGS, SETUP_B, LIST("a"), LIST("x\\y"),
           LIST("a"));
}

static void section_c(void)
{
    gfi_row("C01 empty flags0", "@", 0, 0);
    gfi_row("C02 empty ICON", "@", SHGFI_ICON, 0);
    gfi_row("C03 empty DISPLAY|TYPE", "@", SHGFI_DISPLAYNAME | SHGFI_TYPENAME, 0);
    gfi_row("C04 NULL flags0", NULL, 0, 0);
    gfi_row("C05 miss flags0", "m", 0, 0);
    gfi_row("C06 miss ICON", "m", SHGFI_ICON, 0);
    gfi_row("C07 miss DISPLAY", "m", SHGFI_DISPLAYNAME, 0);
    gfi_row("C08 miss TYPE", "m", SHGFI_TYPENAME, 0);
    gfi_row("C09 miss SYSICON|SMALL", "m", SHGFI_SYSICONINDEX | SHGFI_SMALLICON, 0);
    gfi_row("C10 miss ATTR", "m", SHGFI_ATTRIBUTES, FILE_ATTRIBUTE_NORMAL);
    gfi_row("C11 miss ATTR|USEFILE dir", "m", SHGFI_ATTRIBUTES | SHGFI_USEFILEATTRIBUTES,
            FILE_ATTRIBUTE_DIRECTORY);
    gfi_row("C12 miss EXE|USEFILE dir", "m", SHGFI_EXETYPE | SHGFI_USEFILEATTRIBUTES,
            FILE_ATTRIBUTE_DIRECTORY);
    gfi_row("C13 miss EXE", "m", SHGFI_EXETYPE, 0);
    gfi_row("C14 miss.exe EXE|USEFILE", "m.exe", SHGFI_EXETYPE | SHGFI_USEFILEATTRIBUTES,
            FILE_ATTRIBUTE_NORMAL);
    gfi_row("C15 miss.exe EXE", "m.exe", SHGFI_EXETYPE, 0);
    gfi_row("C16 miss.exe ATTR|USEFILE", "m.exe", SHGFI_ATTRIBUTES | SHGFI_USEFILEATTRIBUTES,
            FILE_ATTRIBUTE_NORMAL);
    gfi_row("C17 miss in no dir flags0", "zd\\m", 0, 0);
    gfi_row("C18 miss in no dir TYPE|ICON", "zd\\m", SHGFI_TYPENAME | SHGFI_ICON, 0);
    gfi_row("C19 file flags0", "a", 0, 0);
    gfi_row("C20 file ICON", "a", SHGFI_ICON, 0);
    gfi_row("C21 file TYPE|DISPLAY", "a", SHGFI_TYPENAME | SHGFI_DISPLAYNAME, 0);
    gfi_row("C22 file EXE", "a", SHGFI_EXETYPE, 0);
    gfi_row("C23 dir ATTR", "d1", SHGFI_ATTRIBUTES, 0);
    gfi_row("C24 dir ICON", "d1", SHGFI_ICON, 0);
    gfi_row("C25 miss USEFILE|ICON", "m", SHGFI_USEFILEATTRIBUTES | SHGFI_ICON, 0);
    gfi_row("C26 file ATTR no USEFILE", "a", SHGFI_ATTRIBUTES, FILE_ATTRIBUTE_NORMAL);
    gfi_row("C27 file USEFILE|TYPE", "a", SHGFI_USEFILEATTRIBUTES | SHGFI_TYPENAME,
            FILE_ATTRIBUTE_NORMAL);
    gfi_row("C28 x.exe EXE", "x.exe", SHGFI_EXETYPE, 0);
    gfi_row("C29 x.exe EXE|USEFILE", "x.exe", SHGFI_EXETYPE | SHGFI_USEFILEATTRIBUTES,
            FILE_ATTRIBUTE_NORMAL);
    gfi_row("C30 miss ICON|TYPE|USEFILE", "m", SHGFI_ICON | SHGFI_TYPENAME | SHGFI_USEFILEATTRIBUTES,
            FILE_ATTRIBUTE_NORMAL);
    gfi_row("C31 file DISPLAY", "a", SHGFI_DISPLAYNAME, 0);
    gfi_row("C32 file TYPE", "a", SHGFI_TYPENAME, 0);
    gfi_row("C33 file SYSICON|SMALL", "a", SHGFI_SYSICONINDEX | SHGFI_SMALLICON, 0);
    gfi_row("C34 file ICONLOCATION", "a", SHGFI_ICONLOCATION, 0);
    gfi_row("C35 file USEFILE only", "a", SHGFI_USEFILEATTRIBUTES, FILE_ATTRIBUTE_NORMAL);
    gfi_row("C36 file USE|DISPLAY", "a", SHGFI_USEFILEATTRIBUTES | SHGFI_DISPLAYNAME,
            FILE_ATTRIBUTE_NORMAL);
    gfi_row("C37 miss ICONLOCATION", "m", SHGFI_ICONLOCATION, 0);
    gfi_row("C38 miss USEFILE only", "m", SHGFI_USEFILEATTRIBUTES, FILE_ATTRIBUTE_NORMAL);
    gfi_row("C39 miss USE|SYSICON", "m", SHGFI_USEFILEATTRIBUTES | SHGFI_SYSICONINDEX, FILE_ATTRIBUTE_NORMAL);
    gfi_row("C40 file ATTR|USE dir", "a", SHGFI_ATTRIBUTES | SHGFI_USEFILEATTRIBUTES,
            FILE_ATTRIBUTE_DIRECTORY);
    gfi_row("C41 miss DISPLAY|USE", "m", SHGFI_DISPLAYNAME | SHGFI_USEFILEATTRIBUTES, FILE_ATTRIBUTE_NORMAL);
}

/* Removes the contents of a folder, depth first. */
static void remove_tree(const char *dir)
{
    WIN32_FIND_DATAA fd;
    char pat[MAX_PATH * 2], p[MAX_PATH * 2];
    HANDLE h;

    sprintf(pat, "%s\\*", dir);
    h = FindFirstFileA(pat, &fd);
    if (h == INVALID_HANDLE_VALUE)
        return;
    do
    {
        if (!strcmp(fd.cFileName, ".") || !strcmp(fd.cFileName, ".."))
            continue;
        sprintf(p, "%s\\%s", dir, fd.cFileName);
        if (fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY)
        {
            remove_tree(p);
            RemoveDirectoryA(p);
        }
        else
            DeleteFileA(p);
    } while (FindNextFileA(h, &fd));
    FindClose(h);
}

int main(void)
{
    char tmp[MAX_PATH];

    setvbuf(stdout, NULL, _IONBF, 0);

    if (!GetTempPathA(MAX_PATH, tmp))
    {
        printf("no temp folder\n");
        return 1;
    }
    sprintf(base, "%sr8_shlfileop_%lu", tmp, (unsigned long)GetCurrentProcessId());
    if (!CreateDirectoryA(base, NULL))
    {
        printf("own folder failed\n");
        return 1;
    }

    printf("== A: SHFileOperation list with an invalid entry\n");
    section_a();
    printf("== B: SHFileOperation rename onto an existing target\n");
    section_b();
    printf("== C: SHGetFileInfo failure and output fields\n");
    section_c();

    remove_tree(base);
    RemoveDirectoryA(base);
    return 0;
}
