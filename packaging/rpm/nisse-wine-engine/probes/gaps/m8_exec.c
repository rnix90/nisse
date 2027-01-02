/* SPDX-License-Identifier: LGPL-2.1-or-later */
/* Copyright 2027 the nisse project */
/* Verb commands with %0, without parameters, and stored as other value types than a plain string */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <windows.h>
#include <shellapi.h>

static char exe[MAX_PATH];
static char tmpdir[MAX_PATH];   /* temp folder without the last backslash */
static char classname[64];      /* per process, so parallel runs do not clash */
static char extname[64];
static DWORD pid;
static const char *class_path(void) { static char b[200]; sprintf(b, "Software\\Classes\\%s", classname); return b; }
static char cwd[MAX_PATH], shown[MAX_PATH * 2];

typedef struct
{
    const char *id;       /* row name, also part of the verb name */
    const char *tmpl;     /* text after the verb in the verb command line */
    const char *params;   /* lpParameters of ShellExecuteEx */
    DWORD flags;          /* extra SEE_MASK_ flags */
    int form;             /* how the file name is written, see make_file */
} row_t;

static const char *form_name[] =
{
    "plain", "quoted", "env", "quoted env", "undefined env", "quoted undefined env"
};

static const row_t rows[] =
{
    {"M01", " %0", "p2 p3", 0, 0},
    {"M02", " %0", "\"p two\" p3", 0, 0},
    {"M03", " %0", NULL, 0, 0},
    {"M04", " %2", NULL, 0, 0},
    {"M05", " %*", NULL, 0, 0},
    {"M06", " %~2", NULL, 0, 0},
    {"M07", " %~3", NULL, 0, 0},
    {"M08", " %1", NULL, 0, 0},
    {"M09", "", NULL, 0, 0},
    {"M10", "", "p2 p3", 0, 0},
    {"M11", " %", NULL, 0, 0},
    {"M12", " 50%% %", "p2", 0, 0},
    {"M13", " \"%0\" %1 %2", "p2 p3", 0, 0},
    {"M14", " %2 %3 %4", "p2", 0, 0},
    {"M15", " %L", "p2", 0, 0},
    {"M16", " %l %*", "p2 p3", 0, 0},
    {"M17", " %1 %*", "", 0, 0},
    {"M18", " %2", "", 0, 0},
    {"M19", " %0", "", 0, 0},
    {"L1", " %a|%b|%c|%d|%e|%f|%g|%j|%k|%l|%m|%n|%o|%p|%q|%r|%t|%u|%v|%w|%x|%y|%z", "p2", 0, 0},
    {"L2", " %A|%B|%C|%D|%E|%F|%G|%J|%K|%M|%N|%O|%P|%Q|%R|%T|%U|%V|%W|%X|%Y|%Z", "p2", 0, 0},
    {"L4", " %h|%s|%H|%S", "p2", 0, 10},
    {"L5", " %h|%s", "p2", SEE_MASK_HOTKEY, 11},
    {"L6", " %i", "p2", 0, 0},
    {"W1", " %w|%W", "p2", 0, 12},
    {"W2", " %w", NULL, 0, 13},
    {"L3", " \"%w\" \"%v\" %. %1.bak", "p2", 0, 0},
    {"X1", "", "p2 p3", SEE_MASK_CLASSNAME, 0},
    {"X2", " %1", "p2 p3", SEE_MASK_CLASSNAME, 0},
    {"X3", " %*", "p2 p3", SEE_MASK_CLASSNAME, 0},
    {"X4", " \"%1\" %2", "p2 p3", SEE_MASK_CLASSNAME, 0},
    {"X5", " %*", NULL, SEE_MASK_CLASSNAME, 0},
    {"X6", "", NULL, SEE_MASK_CLASSNAME, 0},
    {"X7", " %2", NULL, SEE_MASK_CLASSNAME, 0},
    {"K1", "", "p2 p3", SEE_MASK_CLASSKEY, 0},
    {"K2", " %1", "p2 p3", SEE_MASK_CLASSKEY, 0},
    {"K3", " %*", "p2 p3", SEE_MASK_CLASSKEY, 0},
    {"K4", " \"%1\" %2", "p2 p3", SEE_MASK_CLASSKEY, 0},
    {"K5", " %*", NULL, SEE_MASK_CLASSKEY, 0},
    {"K6", " %0", "p2 p3", SEE_MASK_CLASSKEY, 0},
    {"E01", " %R8E% %2", "p2", 0, 100},
    {"E02", " %1", "p2", 0, 100},
    {"E03", " %R8NO% %1", "p2", 0, 100},
    {"E04", " %windir% %*", "p2", 0, 100},
    {"E05", " %windir% %*", "p2", 0, 0},
    {"E06", " %2", "p2", 0, 200},
    {"E07", " %1", "p2", 0, 300},
};

/* Prints a string: control bytes as \xNN, the temp folder as <tmp>. */
static void show(const char *s)
{
    size_t n = strlen(tmpdir);

    while (*s)
    {
        if (shown[0] && !_strnicmp(s, shown, strlen(shown))) { printf("FILE"); s += strlen(shown); continue; }
        if (cwd[0] && !_strnicmp(s, cwd, strlen(cwd))) { printf("CWD"); s += strlen(cwd); continue; }
        if (!_strnicmp(s, ":", 1)) { const char *q = s + 1; if (*q == '-') q++; while (*q >= '0' && *q <= '9') q++; if (*q == ':' && q > s + 1) { const char *z = ++q; if (*q == '-') q++; while (*q >= '0' && *q <= '9') q++; if (q > z) { printf(":N:N"); s = q; continue; } } }
        if (n && !_strnicmp(s, tmpdir, n))
        {
            fputs("<tmp>", stdout);
            s += n;
        }
        else if ((unsigned char)*s < 32 || (unsigned char)*s > 126)
        {
            printf("\\x%02x", (unsigned char)*s);
            s++;
        }
        else
            putchar(*s++);
    }
}

static void init_paths(void)
{
    DWORD n = GetTempPathA(sizeof(tmpdir), tmpdir);

    if (n && n < sizeof(tmpdir) && tmpdir[n - 1] == '\\')
        tmpdir[n - 1] = 0;
    GetModuleFileNameA(NULL, exe, sizeof(exe));
    pid = GetCurrentProcessId();
}

/* Child mode: save the raw command line, then end. */
static int run_child(const char *rid)
{
    char path[MAX_PATH * 2];
    FILE *f;

    init_paths();
    sprintf(path, "%s\\m8_%s.out", tmpdir, rid);
    f = fopen(path, "wb");
    if (f)
    {
        fputs(GetCommandLineA(), f);
        fclose(f);
    }
    return 0;
}

/* Writes the file name of a row in one of the forms of form_name. */
static void make_file(int form, const char *name, char *out)
{
    switch (form)
    {
    case 1: sprintf(out, "\"%s\\%s\"", tmpdir, name); break;
    case 2: sprintf(out, "%%R8E%%\\%s", name); break;
    case 3: sprintf(out, "\"%%R8E%%\\%s\"", name); break;
    case 4: sprintf(out, "%%R8NO%%\\%s", name); break;
    case 5: sprintf(out, "\"%%R8NO%%\\%s\"", name); break;
    default: sprintf(out, "%s\\%s", tmpdir, name); break;
    }
}

static void run_row(const row_t *r)
{
    char rid[128], verb[32], name[300], real[MAX_PATH * 2], file[MAX_PATH * 4];
    char keyname[400], cmd[1024], outp[MAX_PATH * 2], needle[300];
    char buf[16384], *p = NULL;
    HKEY key;
    LONG rc;
    HANDLE h;
    SHELLEXECUTEINFOA sei;
    INT_PTR code;
    FILE *f;
    size_t got = 0;

    sprintf(rid, "%lu_%s", (unsigned long)pid, r->id);
    sprintf(verb, "V%s", r->id);
    sprintf(name, "r8_%s.%s", rid, extname);
    lstrcpyA(shown, tmpdir); lstrcatA(shown, "\\"); lstrcatA(shown, name);
    sprintf(real, "%s\\%s", tmpdir, name);
    sprintf(outp, "%s\\m8_%s.out", tmpdir, rid);
    sprintf(needle, "%s %s", rid, verb);

    /* The verb runs this program in child mode, then the row's own tail. */
    sprintf(cmd, "\"%s\" child %s %s%s", exe, rid, verb, r->tmpl);
    sprintf(keyname, "Software\\Classes\\%s\\shell\\%s\\command", classname, verb);
    rc = RegCreateKeyExA(HKEY_CURRENT_USER, keyname, 0, NULL, 0,
                         KEY_SET_VALUE, NULL, &key, NULL);
    if (rc != ERROR_SUCCESS)
        printf("setup: RegCreateKeyEx %s code=%ld\n", r->id, rc);
    else
    {
        RegSetValueExA(key, NULL, 0, r->form == 100 ? REG_EXPAND_SZ : r->form == 200 ? REG_BINARY : r->form == 300 ? REG_MULTI_SZ : REG_SZ, (const BYTE *)cmd, (DWORD)strlen(cmd) + 1);
        RegCloseKey(key);
    }

    h = CreateFileA(real, GENERIC_WRITE, 0, NULL, CREATE_NEW, 0, NULL);
    if (h != INVALID_HANDLE_VALUE)
        CloseHandle(h);
    make_file(r->form >= 10 && r->form < 20 ? 0 : r->form % 100, name, file);

    memset(&sei, 0, sizeof(sei));
    sei.cbSize = sizeof(sei);
    sei.fMask = r->flags | SEE_MASK_NOCLOSEPROCESS | SEE_MASK_FLAG_NO_UI
                | SEE_MASK_NOZONECHECKS;
    sei.lpVerb = verb;
    sei.lpFile = file;
    if (r->flags == SEE_MASK_CLASSNAME) sei.lpClass = classname;
    if (r->flags == SEE_MASK_CLASSKEY) { RegOpenKeyExA(HKEY_CURRENT_USER, class_path(), 0, KEY_READ, &sei.hkeyClass); }
    sei.dwHotKey = 0x41;
    sei.lpParameters = r->params;
    sei.nShow = r->form == 10 ? SW_SHOWNOACTIVATE : r->form == 11 ? SW_SHOWMINNOACTIVE : SW_HIDE;
    if (r->form == 12) sei.lpDirectory = "C:\\Windows\\System32"; if (r->form == 13) sei.lpDirectory = "%windir%";
    ShellExecuteExA(&sei);
    code = (INT_PTR)sei.hInstApp;
    if (sei.hProcess)
    {
        WaitForSingleObject(sei.hProcess, 10000);
        CloseHandle(sei.hProcess);
    }

    buf[0] = 0;
    f = fopen(outp, "rb");
    if (f)
    {
        got = fread(buf, 1, sizeof(buf) - 1, f);
        fclose(f);
        buf[got] = 0;
        DeleteFileA(outp);
    }
    if (got)
        p = strstr(buf, needle);

    printf("ShellExecuteEx: %s tmpl=[", r->id);
    show(r->tmpl);
    printf("] params=[");
    show(r->params ? r->params : "NULL");
    printf("] flags=0x%lx file=%s -> rc=", (unsigned long)r->flags, form_name[r->form >= 10 && r->form < 20 ? 0 : r->form % 100]);
    if (code > 32)
        printf("ok");
    else
        printf("%lld", (long long)code);
    if (p)
    {
        printf(" child=yes tail=[");
        show(p + strlen(needle));
        printf("]\n");
    }
    else
        printf(" child=no\n");

    DeleteFileA(real);
}

int main(int argc, char **argv)
{
    HKEY key;
    char keyname[128];
    size_t i;

    setvbuf(stdout, NULL, _IONBF, 0);
    if (argc >= 3 && !strcmp(argv[1], "child"))
        return run_child(argv[2]);

    init_paths(); GetCurrentDirectoryA(sizeof(cwd), cwd);
    sprintf(classname, "m8sx%lu", (unsigned long)pid);
    sprintf(extname, "m8x%lu", (unsigned long)pid);

    /* The class and the extension live in HKCU and are removed at the end. */
    sprintf(keyname, "Software\\Classes\\.%s", extname);
    if (RegCreateKeyExA(HKEY_CURRENT_USER, keyname, 0, NULL, 0,
                        KEY_SET_VALUE, NULL, &key, NULL) == ERROR_SUCCESS)
    {
        RegSetValueExA(key, NULL, 0, REG_SZ, (const BYTE *)classname,
                       (DWORD)strlen(classname) + 1);
        RegCloseKey(key);
    }

    SetEnvironmentVariableA("R8E", tmpdir);
    SetEnvironmentVariableA("R8NO", NULL);

    for (i = 0; i < sizeof(rows) / sizeof(rows[0]); i++)
        run_row(&rows[i]);

    sprintf(keyname, "Software\\Classes\\%s", classname);
    RegDeleteTreeA(HKEY_CURRENT_USER, keyname);
    sprintf(keyname, "Software\\Classes\\.%s", extname);
    RegDeleteTreeA(HKEY_CURRENT_USER, keyname);
    return 0;
}
