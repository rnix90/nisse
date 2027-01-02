/* SPDX-License-Identifier: LGPL-2.1-or-later */
/*
 * Measures how ShellExecuteEx expands verb command lines and how it
 * splits lpParameters into arguments (table 1), and how it treats percent
 * directives and environment variables in the verb, the parameters and
 * the file name (table 2).
 *
 * A registered verb runs this program again with "child". The child
 * writes its raw command line to a file; the parent prints the part of
 * that line that follows the verb.
 */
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
    /* Table 1: splitting of the parameters into arguments. */
    {"A01", " %2", "p2 p3", SEE_MASK_DOENVSUBST, 0},
    {"A02", " %3", "p2 p3", SEE_MASK_DOENVSUBST, 0},
    {"A07", " \"%2\"", "p2 p3", SEE_MASK_DOENVSUBST, 0},
    {"A08", " %2", "\"p two\" p3", SEE_MASK_DOENVSUBST, 0},
    {"A09", " \"%2\"", "\"p two\" p3", SEE_MASK_DOENVSUBST, 0},
    {"A10", " %2", "p\"q p3", SEE_MASK_DOENVSUBST, 0},
    {"C01", " %3", "p\"q p3", SEE_MASK_DOENVSUBST, 0},
    {"C02", " %2 %3", "p\"q p3 p4", SEE_MASK_DOENVSUBST, 0},
    {"C03", " %2", "\"p2 p3\" p4", SEE_MASK_DOENVSUBST, 0},
    {"C04", " %3", "\"p2 p3\" p4", SEE_MASK_DOENVSUBST, 0},
    {"C05", " %2", "p2\"p3 p4", SEE_MASK_DOENVSUBST, 0},
    {"C06", " %3", "p2\"p3 p4", SEE_MASK_DOENVSUBST, 0},
    {"C07", " %2", "\"\"p2\" p3", SEE_MASK_DOENVSUBST, 0},
    {"C08", " %3", "p2  p3", SEE_MASK_DOENVSUBST, 0},
    {"C09", " %~3", "p2  p3", SEE_MASK_DOENVSUBST, 0},
    {"C10", " %2", "  p2 p3", SEE_MASK_DOENVSUBST, 0},
    {"C11", " %2", "p2\tp3", SEE_MASK_DOENVSUBST, 0},
    {"C12", " %3", "p2\tp3", SEE_MASK_DOENVSUBST, 0},
    {"C13", " %2", "\"\" p3", SEE_MASK_DOENVSUBST, 0},
    {"C15", " %2", "p2\"\" p3", SEE_MASK_DOENVSUBST, 0},
    {"C16", " %*", "p2 \"p3 p4\" p5", SEE_MASK_DOENVSUBST, 0},
    {"C17", " %~3", "p2 \"p3 p4\"", SEE_MASK_DOENVSUBST, 0},
    {"C18", " %~2", "  p2 p3", SEE_MASK_DOENVSUBST, 0},
    {"C19", " %2", "\"p\"\"2\" p3", SEE_MASK_DOENVSUBST, 0},
    {"C20", " \"%2\"", "p\"\"2 p3", SEE_MASK_DOENVSUBST, 0},

    /* Table 2: percent directives, environment variables, file name. */
    {"A19", " %~1", "p2 p3", SEE_MASK_DOENVSUBST, 0},
    {"A20", " %~0", "p2 p3", SEE_MASK_DOENVSUBST, 0},
    {"A21", " %~*", "p2 p3", SEE_MASK_DOENVSUBST, 0},
    {"A22", " %%", "p2", SEE_MASK_DOENVSUBST, 0},
    {"A23", " %-", "p2", SEE_MASK_DOENVSUBST, 0},
    {"A24", " %~", "p2", SEE_MASK_DOENVSUBST, 0},
    {"A25", " %~a", "p2", SEE_MASK_DOENVSUBST, 0},
    {"A26", " %a", "p2", SEE_MASK_DOENVSUBST, 0},
    {"A27", " %20", "p", SEE_MASK_DOENVSUBST, 0},
    {"A30", " \"%2\" %~3 %* \"%%\" %-", "\"p two\" p3 \"p4  \"", SEE_MASK_DOENVSUBST, 0},
    {"B01", " %2", "p2", 0, 0},
    {"B02", " %2", "p2", 0, 2},
    {"B03", " %2", "p2", SEE_MASK_DOENVSUBST, 2},
    {"B04", " %2", "p2", 0, 3},
    {"B05", " %2", "p2", SEE_MASK_DOENVSUBST, 3},
    {"B06", " %2", "p2", 0, 4},
    {"B07", " %2", "p2", SEE_MASK_DOENVSUBST, 4},
    {"B08", " %2", "p2", SEE_MASK_DOENVSUBST, 5},
    {"B09", " %2", "p2", SEE_MASK_DOENVSUBST, 0},
    {"B12", " %R8E%", "p2", 0, 0},
    {"B13", " %R8E%", "p2", SEE_MASK_DOENVSUBST, 0},
    {"B14", " %2", "%R8E%", 0, 0},
    {"B15", " %2", "%R8E%", SEE_MASK_DOENVSUBST, 0},
    {"B16", " %R8NO%", "p2", SEE_MASK_DOENVSUBST, 0},
    {"B17", " %R8E%", "p2", SEE_MASK_DOENVSUBST, 2},
};

/* Prints a string: control bytes as \xNN, the temp folder as <tmp>. */
static void show(const char *s)
{
    size_t n = strlen(tmpdir);

    while (*s)
    {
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
    sprintf(path, "%s\\r8_%s.out", tmpdir, rid);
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
    sprintf(real, "%s\\%s", tmpdir, name);
    sprintf(outp, "%s\\r8_%s.out", tmpdir, rid);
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
        RegSetValueExA(key, NULL, 0, REG_SZ, (const BYTE *)cmd, (DWORD)strlen(cmd) + 1);
        RegCloseKey(key);
    }

    h = CreateFileA(real, GENERIC_WRITE, 0, NULL, CREATE_NEW, 0, NULL);
    if (h != INVALID_HANDLE_VALUE)
        CloseHandle(h);
    make_file(r->form, name, file);

    memset(&sei, 0, sizeof(sei));
    sei.cbSize = sizeof(sei);
    sei.fMask = r->flags | SEE_MASK_NOCLOSEPROCESS | SEE_MASK_FLAG_NO_UI
                | SEE_MASK_NOZONECHECKS;
    sei.lpVerb = verb;
    sei.lpFile = file;
    sei.lpParameters = r->params;
    sei.nShow = SW_HIDE;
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
    show(r->params);
    printf("] flags=0x%lx file=%s -> rc=", (unsigned long)r->flags, form_name[r->form]);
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

    init_paths();
    sprintf(classname, "r8sx%lu", (unsigned long)pid);
    sprintf(extname, "r8x%lu", (unsigned long)pid);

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
