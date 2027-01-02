/* SPDX-License-Identifier: LGPL-2.1-or-later */

/* Rules of RegGetValue, RegQueryInfoKey and the key security length.
   One printed line per call. Outputs are preset to sentinels. */

#define _WIN32_WINNT 0x0601
#define WINVER 0x0601
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <windows.h>

#define SENT 0xdeadbeefUL   /* preset value of an output */
#define BUFN 256            /* size of every test buffer */
#define DUMPN 96            /* most bytes printed from a buffer */

static int nkeys;          /* counter for new key names */

static void put_dword(DWORD v)
{
    if (v == SENT) printf("untouched");
    else printf("%lu", (unsigned long)v);
}

/* Print bytes: printable ones as they are, the rest as \xNN;
   a run of untouched 0xa5 bytes as <a5xN>. */
static void put_bytes(const unsigned char *p, DWORD n)
{
    DWORD i = 0, run;

    if (n > DUMPN) n = DUMPN;
    printf("\"");
    while (i < n)
    {
        if (p[i] == 0xa5)
        {
            run = 0;
            while (i < n && p[i] == 0xa5) { run++; i++; }
            printf("<a5x%lu>", (unsigned long)run);
        }
        else if (p[i] >= 0x20 && p[i] <= 0x7e && p[i] != '"' && p[i] != '\\')
            printf("%c", p[i++]);
        else
            printf("\\x%02x", p[i++]);
    }
    printf("\"");
}

static void must(LONG ret, const char *what)
{
    if (ret != ERROR_SUCCESS)
    {
        printf("setup failed: %s: %ld\n", what, (long)ret);
        exit(1);
    }
}

/* Base of this run's keys: Software\r6\p<pid>. Each process has its own
   base, so two runs at once never delete each other's keys. */
static char base[64];

/* New key <base>\<prefix>_<n>, with class cls (NULL for none). */
static HKEY make_key(const char *prefix, const char *cls, SECURITY_ATTRIBUTES *sa, char *path)
{
    HKEY key = NULL;
    DWORD disp = 0;

    sprintf(path, "%s\\%s_%d", base, prefix, nkeys++);
    must(RegCreateKeyExA(HKEY_CURRENT_USER, path, 0, (char *)cls, 0, KEY_ALL_ACCESS, sa, &key, &disp),
         "RegCreateKeyExA");
    return key;
}

static void set_val(HKEY key, const char *name, DWORD type, const void *data, DWORD size)
{
    must(RegSetValueExA(key, name, 0, type, (const BYTE *)data, size), name);
}

static void setup_env(void)
{
    char longv[48];

    memset(longv, 'a', 40);
    longv[40] = 0;
    SetEnvironmentVariableA("R6SHORT", "ab");
    SetEnvironmentVariableA("R6LONG", longv);
    SetEnvironmentVariableA("R6UNDEF", NULL);
}

/* kind: 0 RegGetValueA, 1 RegGetValueW, 2 RegQueryValueExA, 3 RegQueryValueExW.
   buf_given: data buffer passed or NULL; size_null: size pointer NULL;
   type_given: type pointer passed or NULL. */
static void row_get(const char *label, int kind, HKEY key, const char *name, DWORD flags,
                    int buf_given, DWORD size_in, int size_null, int type_given)
{
    static const char *names[4] = {"RegGetValueA", "RegGetValueW", "RegQueryValueExA", "RegQueryValueExW"};
    unsigned char buf[BUFN];
    WCHAR wname[128];
    DWORD size = size_in, type = SENT, n;
    DWORD *tp = type_given ? &type : NULL;
    BYTE *bp = buf_given ? buf : NULL;
    DWORD *sp = size_null ? NULL : &size;
    LONG ret = ERROR_SUCCESS;

    memset(buf, 0xa5, sizeof(buf));
    MultiByteToWideChar(CP_ACP, 0, name, -1, wname, 128);
    switch (kind)
    {
    case 0: ret = RegGetValueA(key, NULL, name, flags, tp, bp, sp); break;
    case 1: ret = RegGetValueW(key, NULL, wname, flags, tp, bp, sp); break;
    case 2: ret = RegQueryValueExA(key, name, NULL, tp, bp, sp); break;
    default: ret = RegQueryValueExW(key, wname, NULL, tp, bp, sp); break;
    }
    printf("%s: %s: ret=%ld type=", names[kind], label, (long)ret);
    if (type_given) put_dword(type);
    else printf("none");
    printf(" size=");
    if (size_null) printf("nosize");
    else printf("%lu", (unsigned long)size);
    printf(" buf=");
    if (buf_given)
    {
        n = size_null ? 8 : size_in + 2;
        put_bytes(buf, n);
    }
    else printf("nobuf");
    printf("\n");
}

/* RegQueryInfoKeyA/W with a class buffer (cls_given) and a class length (len_null: pointer NULL). */
static void row_qik(const char *label, HKEY key, int wide, int cls_given, DWORD len_in, int len_null)
{
    unsigned char cls[BUFN];
    DWORD len = len_in, n;
    LONG ret;

    memset(cls, 0xa5, sizeof(cls));
    if (wide)
        ret = RegQueryInfoKeyW(key, cls_given ? (LPWSTR)cls : NULL, len_null ? NULL : &len,
                               NULL, NULL, NULL, NULL, NULL, NULL, NULL, NULL, NULL);
    else
        ret = RegQueryInfoKeyA(key, cls_given ? (LPSTR)cls : NULL, len_null ? NULL : &len,
                               NULL, NULL, NULL, NULL, NULL, NULL, NULL, NULL, NULL);
    printf("%s: %s: ret=%ld classlen=", wide ? "RegQueryInfoKeyW" : "RegQueryInfoKeyA", label, (long)ret);
    if (len_null) printf("nolen");
    else printf("%lu", (unsigned long)len);
    printf(" class=");
    if (cls_given)
    {
        n = len_null ? 8 : (wide ? 2 * len_in : len_in) + 2;
        put_bytes(cls, n);
    }
    else printf("noclass");
    printf("\n");
}

/* RegEnumKeyExA on a parent with one child that has a class. */
static void row_enum(const char *label, int cls_given, DWORD len_in, int len_null)
{
    static char childcls[] = "abcdefghijklmnopqrstuvwxyz0123456789";
    char path[64], name[64];
    unsigned char cls[BUFN];
    HKEY parent, child;
    DWORD len = len_in, nl = sizeof(name), n;
    LONG ret;

    memset(cls, 0xa5, sizeof(cls));
    parent = make_key("ep", NULL, NULL, path);
    must(RegCreateKeyExA(parent, "c", 0, childcls, 0, KEY_ALL_ACCESS, NULL, &child, NULL), "child key");
    RegCloseKey(child);
    ret = RegEnumKeyExA(parent, 0, name, &nl, NULL, cls_given ? (LPSTR)cls : NULL,
                        len_null ? NULL : &len, NULL);
    printf("RegEnumKeyExA: %s: ret=%ld classlen=", label, (long)ret);
    if (len_null) printf("nolen");
    else printf("%lu", (unsigned long)len);
    printf(" class=");
    if (cls_given)
    {
        n = len_null ? 8 : len_in + 2;
        put_bytes(cls, n);
    }
    else printf("noclass");
    printf("\n");
    RegCloseKey(parent);
}

/* RegGetKeySecurity size query (buf_given 0) or read into a 4096-byte buffer.
   Prints whether the size comes back zero, unchanged from the input, or changed:
   the needed sizes depend on the machine, the rule does not. */
static void row_gks(const char *label, HKEY key, SECURITY_INFORMATION info, int buf_given, DWORD size_in)
{
    unsigned char sd[4096];
    DWORD size = size_in;
    LONG ret;

    memset(sd, 0xa5, sizeof(sd));
    ret = RegGetKeySecurity(key, info, buf_given ? sd : NULL, &size);
    printf("RegGetKeySecurity: %s: ret=%ld size=", label, (long)ret);
    if (size == size_in) printf("unchanged");
    else if (size == 0) printf("zero");
    else printf("changed");
    printf("\n");
}

/* Which RegGetKeySecurity size (owner, group, DACL combinations) equals sdlen. */
static void put_sd_match(HKEY key, DWORD sdlen)
{
    static const char *names[7] = {"O", "G", "D", "OG", "OD", "GD", "OGD"};
    static const SECURITY_INFORMATION infos[7] = {
        OWNER_SECURITY_INFORMATION,
        GROUP_SECURITY_INFORMATION,
        DACL_SECURITY_INFORMATION,
        OWNER_SECURITY_INFORMATION | GROUP_SECURITY_INFORMATION,
        OWNER_SECURITY_INFORMATION | DACL_SECURITY_INFORMATION,
        GROUP_SECURITY_INFORMATION | DACL_SECURITY_INFORMATION,
        OWNER_SECURITY_INFORMATION | GROUP_SECURITY_INFORMATION | DACL_SECURITY_INFORMATION};
    DWORD i, n, found = 0;
    LONG ret;

    for (i = 0; i < 7; i++)
    {
        /* size query: the needed size comes back with ERROR_INSUFFICIENT_BUFFER */
        n = 0;
        ret = RegGetKeySecurity(key, infos[i], NULL, &n);
        if (ret != ERROR_INSUFFICIENT_BUFFER)
        {
            printf(" match=err%ld", (long)ret);
            return;
        }
        if (n == sdlen)
        {
            printf(" match=%s", names[i]);
            found = 1;
        }
    }
    if (!found) printf(" match=none");
}

/* RegQueryInfoKeyA/W with the counts, the class and the security length outputs as chosen. */
static void row_sd(const char *label, HKEY key, int wide, int counts, int cls, int sd_given)
{
    unsigned char cbuf[BUFN];
    DWORD clen = 100, sdlen = SENT, subkeys = SENT, maxsub = SENT, maxcls = SENT;
    DWORD values = SENT, maxvn = SENT, maxvd = SENT;
    LONG ret;

    memset(cbuf, 0xa5, sizeof(cbuf));
    if (wide)
        ret = RegQueryInfoKeyW(key, cls ? (LPWSTR)cbuf : NULL, cls ? &clen : NULL, NULL,
                               counts ? &subkeys : NULL, counts ? &maxsub : NULL, counts ? &maxcls : NULL,
                               counts ? &values : NULL, counts ? &maxvn : NULL, counts ? &maxvd : NULL,
                               sd_given ? &sdlen : NULL, NULL);
    else
        ret = RegQueryInfoKeyA(key, cls ? (LPSTR)cbuf : NULL, cls ? &clen : NULL, NULL,
                               counts ? &subkeys : NULL, counts ? &maxsub : NULL, counts ? &maxcls : NULL,
                               counts ? &values : NULL, counts ? &maxvn : NULL, counts ? &maxvd : NULL,
                               sd_given ? &sdlen : NULL, NULL);
    printf("%s: %s: ret=%ld", wide ? "RegQueryInfoKeyW" : "RegQueryInfoKeyA", label, (long)ret);
    if (counts)
    {
        printf(" subkeys=");
        put_dword(subkeys);
        printf(" values=");
        put_dword(values);
        printf(" maxsub=");
        put_dword(maxsub);
        printf(" maxvalname=");
        put_dword(maxvn);
        printf(" maxvaldata=");
        put_dword(maxvd);
        printf(" maxclass=");
        put_dword(maxcls);
    }
    if (cls)
    {
        printf(" classlen=");
        put_dword(clen);
        printf(" class=");
        put_bytes(cbuf, (wide ? 2 : 1) * clen + 2);
    }
    if (sd_given)
    {
        printf(" sdlen=");
        if (sdlen == SENT)
            printf("untouched");
        else
        {
            printf("%s", sdlen ? "nonzero" : "zero");
            put_sd_match(key, sdlen);
        }
    }
    else printf(" sdlen=nosd");
    printf("\n");
}

static void cause_expand(void)
{
    char path[64];
    HKEY key;

    printf("section: RegGetValue expansion and size\n");
    key = make_key("gv", NULL, NULL, path);
    set_val(key, "es", REG_EXPAND_SZ, "%R6SHORT%", 10);
    set_val(key, "el", REG_EXPAND_SZ, "%R6LONG%", 9);
    set_val(key, "eu", REG_EXPAND_SZ, "xx%R6UNDEF%yy", 14);
    set_val(key, "en", REG_EXPAND_SZ, "%R6LONG%", 8);
    set_val(key, "ex", REG_EXPAND_SZ, "x%R6SHORT%yy", 13);
    set_val(key, "ey", REG_EXPAND_SZ, "%R6LONG%%R6LONG%", 17);
    set_val(key, "nl", REG_EXPAND_SZ, "%R6SHORT%", 9);
    set_val(key, "un", REG_EXPAND_SZ, "%R6UNDEF%", 10);
    set_val(key, "bin", REG_BINARY, "\x01\x02\x03\x04", 4);

    /* size query with RRF_RT_REG_SZ: each kind of stored value */
    row_get("es size query", 0, key, "es", RRF_RT_REG_SZ, 0, 0, 0, 0);
    row_get("el size query", 0, key, "el", RRF_RT_REG_SZ, 0, 0, 0, 0);
    row_get("eu undefined size query", 0, key, "eu", RRF_RT_REG_SZ, 0, 0, 0, 0);
    row_get("en no-NUL size query", 0, key, "en", RRF_RT_REG_SZ, 0, 0, 0, 0);
    row_get("ex size query", 0, key, "ex", RRF_RT_REG_SZ, 0, 0, 0, 0);
    row_get("ey two vars size query", 0, key, "ey", RRF_RT_REG_SZ, 0, 0, 0, 0);
    row_get("nl no-NUL size query", 0, key, "nl", RRF_RT_REG_SZ, 0, 0, 0, 0);
    row_get("un undefined size query", 0, key, "un", RRF_RT_REG_SZ, 0, 0, 0, 0);

    /* RRF_RT_ANY gives the same sizes */
    row_get("el RT_ANY size query", 0, key, "el", RRF_RT_ANY, 0, 0, 0, 0);
    row_get("en RT_ANY size query", 0, key, "en", RRF_RT_ANY, 0, 0, 0, 0);

    /* NOEXPAND: sizes with and without the type match */
    row_get("el RT_REG_SZ NOEXPAND size query", 0, key, "el", RRF_RT_REG_SZ | RRF_NOEXPAND, 0, 0, 0, 0);
    row_get("el RT_EXPAND NOEXPAND size query", 0, key, "el", RRF_RT_REG_EXPAND_SZ | RRF_NOEXPAND, 0, 0, 0, 0);
    row_get("es RT_EXPAND NOEXPAND size query", 0, key, "es", RRF_RT_REG_EXPAND_SZ | RRF_NOEXPAND, 0, 0, 0, 0);
    row_get("en RT_EXPAND NOEXPAND size query", 0, key, "en", RRF_RT_REG_EXPAND_SZ | RRF_NOEXPAND, 0, 0, 0, 0);
    row_get("ey RT_EXPAND NOEXPAND size query", 0, key, "ey", RRF_RT_REG_EXPAND_SZ | RRF_NOEXPAND, 0, 0, 0, 0);

    /* sister getter: RegQueryValueEx does not expand */
    row_get("es buf NULL", 2, key, "es", 0, 0, 0, 0, 0);
    row_get("el buf NULL", 2, key, "el", 0, 0, 0, 0, 0);
    row_get("en buf NULL", 2, key, "en", 0, 0, 0, 0, 0);
    row_get("ey buf NULL", 2, key, "ey", 0, 0, 0, 0, 0);

    /* wide variants */
    row_get("es buf NULL RT_REG_SZ", 1, key, "es", RRF_RT_REG_SZ, 0, 0, 0, 0);
    row_get("el buf NULL RT_REG_SZ", 1, key, "el", RRF_RT_REG_SZ, 0, 0, 0, 0);
    row_get("el buf=82 RT_REG_SZ", 1, key, "el", RRF_RT_REG_SZ, 1, 82, 0, 0);
    row_get("el buf NULL", 3, key, "el", 0, 0, 0, 0, 0);
    row_get("es buf NULL", 3, key, "es", 0, 0, 0, 0, 0);

    /* buffer sizes on the long expanding values */
    row_get("el buf=0 RT_REG_SZ", 0, key, "el", RRF_RT_REG_SZ, 1, 0, 0, 0);
    row_get("el buf=1 RT_REG_SZ", 0, key, "el", RRF_RT_REG_SZ, 1, 1, 0, 0);
    row_get("el buf=40 RT_REG_SZ", 0, key, "el", RRF_RT_REG_SZ, 1, 40, 0, 0);
    row_get("el buf=41 RT_REG_SZ", 0, key, "el", RRF_RT_REG_SZ, 1, 41, 0, 0);
    row_get("el buf=42 RT_REG_SZ", 0, key, "el", RRF_RT_REG_SZ, 1, 42, 0, 0);
    row_get("ey buf=80 RT_REG_SZ", 0, key, "ey", RRF_RT_REG_SZ, 1, 80, 0, 0);
    row_get("ey buf=81 RT_REG_SZ", 0, key, "ey", RRF_RT_REG_SZ, 1, 81, 0, 0);
    row_get("ey buf=82 RT_REG_SZ", 0, key, "ey", RRF_RT_REG_SZ, 1, 82, 0, 0);
    row_get("el buf NULL size NULL RT_REG_SZ", 0, key, "el", RRF_RT_REG_SZ, 0, 0, 1, 0);
    row_get("el buf=41 size NULL RT_REG_SZ", 0, key, "el", RRF_RT_REG_SZ, 1, 41, 1, 0);
    row_get("el buf=41 type given RT_REG_SZ", 0, key, "el", RRF_RT_REG_SZ, 1, 41, 0, 1);

    /* RRF_ZEROONFAILURE on a failing call */
    row_get("el buf=10 ZEROONFAILURE", 0, key, "el", RRF_RT_REG_SZ | RRF_ZEROONFAILURE, 1, 10, 0, 0);
    row_get("el buf=10 no ZEROONFAILURE", 0, key, "el", RRF_RT_REG_SZ, 1, 10, 0, 0);

    /* flag not allowed without RRF_NOEXPAND, and binary data */
    row_get("el RT_REG_EXPAND_SZ without NOEXPAND", 0, key, "el", RRF_RT_REG_EXPAND_SZ, 0, 0, 0, 0);
    row_get("bin RT_ANY buf=4", 0, key, "bin", RRF_RT_ANY, 1, 4, 0, 1);
    row_get("bin RT_REG_BINARY size query", 0, key, "bin", RRF_RT_REG_BINARY, 0, 0, 0, 0);

    RegCloseKey(key);
}

static void cause_class(void)
{
    char p0[64], p1[64], p2[64], p3[64];
    HKEY k0, k1, k2, k3;

    printf("section: RegQueryInfoKey class\n");
    k0 = make_key("cl", NULL, NULL, p0);
    k1 = make_key("cl", "", NULL, p1);
    k2 = make_key("cl", "ab", NULL, p2);
    k3 = make_key("cl", "abcdefghijklmnopqrstuvwxyz0123456789", NULL, p3);

    /* class of 36 characters: length against the buffer */
    row_qik("A kc3 buf given len=0", k3, 0, 1, 0, 0);
    row_qik("A kc3 buf given len=1", k3, 0, 1, 1, 0);
    row_qik("A kc3 buf given len=35", k3, 0, 1, 35, 0);
    row_qik("A kc3 buf given len=36", k3, 0, 1, 36, 0);
    row_qik("A kc3 buf given len=37", k3, 0, 1, 37, 0);
    row_qik("A kc3 buf given len=100", k3, 0, 1, 100, 0);
    row_qik("A kc3 buf given len=0 after len=100 call", k3, 0, 1, 0, 0);
    row_qik("A kc3 buf given len NULL", k3, 0, 1, 0, 1);
    row_qik("A kc3 buf NULL len NULL", k3, 0, 0, 0, 1);
    row_qik("A kc3 buf NULL len=0", k3, 0, 0, 0, 0);
    row_qik("A kc3 buf NULL len=36", k3, 0, 0, 36, 0);
    row_qik("A kc3 buf NULL len=100", k3, 0, 0, 100, 0);

    /* other lengths of class */
    row_qik("A kc2 class ab buf given len=0", k2, 0, 1, 0, 0);
    row_qik("A kc2 class ab buf given len=1", k2, 0, 1, 1, 0);
    row_qik("A kc2 class ab buf given len=2", k2, 0, 1, 2, 0);
    row_qik("A kc2 class ab buf given len=3", k2, 0, 1, 3, 0);
    row_qik("A kc1 class empty buf given len=0", k1, 0, 1, 0, 0);
    row_qik("A kc1 class empty buf given len=1", k1, 0, 1, 1, 0);
    row_qik("A kc0 class NULL buf given len=0", k0, 0, 1, 0, 0);
    row_qik("A kc0 class NULL buf given len=1", k0, 0, 1, 1, 0);
    row_qik("A kc0 class NULL buf given len=100", k0, 0, 1, 100, 0);
    row_qik("A kc0 class NULL buf NULL len=0", k0, 0, 0, 0, 0);

    /* wide variants, lengths in characters */
    row_qik("W kc3 buf given len=0", k3, 1, 1, 0, 0);
    row_qik("W kc3 buf given len=1", k3, 1, 1, 1, 0);
    row_qik("W kc3 buf given len=2", k3, 1, 1, 2, 0);
    row_qik("W kc3 buf given len=35", k3, 1, 1, 35, 0);
    row_qik("W kc3 buf given len=36", k3, 1, 1, 36, 0);
    row_qik("W kc3 buf given len=37", k3, 1, 1, 37, 0);
    row_qik("W kc2 class ab buf given len=1", k2, 1, 1, 1, 0);
    row_qik("W kc2 class ab buf given len=2", k2, 1, 1, 2, 0);
    row_qik("W kc2 class ab buf given len=3", k2, 1, 1, 3, 0);
    row_qik("W kc3 buf NULL len=0", k3, 1, 0, 0, 0);
    row_qik("W kc3 buf NULL len NULL", k3, 1, 0, 0, 1);
    row_qik("W kc3 buf given len NULL", k3, 1, 1, 0, 1);

    /* sister getter: RegEnumKeyEx returns the class of a child */
    row_enum("class buf given len=0", 1, 0, 0);
    row_enum("class buf given len=1", 1, 1, 0);
    row_enum("class buf given len=37", 1, 37, 0);
    row_enum("class buf given len=2", 1, 2, 0);
    row_enum("class buf given len=36", 1, 36, 0);
    row_enum("class buf NULL len NULL", 0, 0, 1);

    RegCloseKey(k0);
    RegCloseKey(k1);
    RegCloseKey(k2);
    RegCloseKey(k3);
}

static void cause_sd(void)
{
    SECURITY_ATTRIBUTES sa_null, sa_empty;
    SECURITY_DESCRIPTOR sd_null, sd_empty;
    static DWORD aclbuf[64];
    ACL *acl = (ACL *)aclbuf;
    char pd[64], pn[64], pe[64], pv[64], pc[64], pq[64], pr[64], pchild[64];
    HKEY kd, kn, ke, kv, kc, kq, kr, child;
    LONG ret;

    printf("section: RegQueryInfoKey security length\n");

    /* explicit security: NULL DACL, and an empty DACL */
    InitializeSecurityDescriptor(&sd_null, SECURITY_DESCRIPTOR_REVISION);
    SetSecurityDescriptorDacl(&sd_null, TRUE, NULL, FALSE);
    sa_null.nLength = sizeof(sa_null);
    sa_null.lpSecurityDescriptor = &sd_null;
    sa_null.bInheritHandle = FALSE;

    InitializeAcl(acl, sizeof(aclbuf), ACL_REVISION);
    InitializeSecurityDescriptor(&sd_empty, SECURITY_DESCRIPTOR_REVISION);
    SetSecurityDescriptorDacl(&sd_empty, TRUE, acl, FALSE);
    sa_empty.nLength = sizeof(sa_empty);
    sa_empty.lpSecurityDescriptor = &sd_empty;
    sa_empty.bInheritHandle = FALSE;

    kd = make_key("sd", NULL, NULL, pd);
    kn = make_key("sdn", NULL, &sa_null, pn);
    /* an empty DACL denies the creator too: report the result, no key if refused */
    sprintf(pe, "%s\\sde_%d", base, nkeys++);
    ret = RegCreateKeyExA(HKEY_CURRENT_USER, pe, 0, NULL, 0, KEY_ALL_ACCESS, &sa_empty, &ke, NULL);
    printf("RegCreateKeyExA: empty-DACL key: ret=%ld\n", (long)ret);
    if (ret != ERROR_SUCCESS) ke = NULL;
    kv = make_key("sdv", NULL, NULL, pv);
    set_val(kv, "v", REG_SZ, "x", 2);
    kc = make_key("sdc", NULL, NULL, pc);
    must(RegCreateKeyExA(kc, "c", 0, NULL, 0, KEY_ALL_ACCESS, NULL, &child, NULL), "child key");
    RegCloseKey(child);

    ret = RegOpenKeyExA(HKEY_CURRENT_USER, pd, 0, KEY_QUERY_VALUE, &kq);
    must(ret, "open KEY_QUERY_VALUE");
    sprintf(pr, "%s", pd);
    ret = RegOpenKeyExA(HKEY_CURRENT_USER, pr, 0, KEY_READ, &kr);
    must(ret, "open KEY_READ");

    /* the length against the other outputs, and the class */
    row_sd("default sd only", kd, 0, 0, 0, 1);
    row_sd("default sd with counts", kd, 0, 1, 0, 1);
    row_sd("default sd with class", kd, 0, 0, 1, 1);
    row_sd("default sd with counts and class", kd, 0, 1, 1, 1);
    row_sd("default counts only", kd, 0, 1, 0, 0);
    row_sd("default class only", kd, 0, 0, 1, 0);
    row_sd("default W sd only", kd, 1, 0, 0, 1);

    /* keys with other security, values and children */
    row_sd("null-DACL key sd only", kn, 0, 0, 0, 1);
    if (ke) row_sd("empty-DACL key sd only", ke, 0, 0, 0, 1);
    row_sd("key with value sd only", kv, 0, 0, 0, 1);
    row_sd("key with child sd only", kc, 0, 0, 0, 1);

    /* access rights of the handle */
    row_sd("KEY_QUERY_VALUE handle sd only", kq, 0, 0, 0, 1);
    row_sd("KEY_READ handle sd only", kr, 0, 0, 0, 1);

    /* state left by the call before */
    row_sd("default sd only again", kd, 0, 0, 0, 1);

    /* sister getter: RegGetKeySecurity sizes */
    row_gks("OWNER size query", kd, OWNER_SECURITY_INFORMATION, 0, 0);
    row_gks("GROUP size query", kd, GROUP_SECURITY_INFORMATION, 0, 0);
    row_gks("DACL size query", kd, DACL_SECURITY_INFORMATION, 0, 0);
    row_gks("OWNER GROUP DACL size query", kd,
            OWNER_SECURITY_INFORMATION | GROUP_SECURITY_INFORMATION | DACL_SECURITY_INFORMATION, 0, 0);
    row_gks("OWNER GROUP DACL buf=4096", kd,
            OWNER_SECURITY_INFORMATION | GROUP_SECURITY_INFORMATION | DACL_SECURITY_INFORMATION, 1, 4096);
    row_gks("DACL buf=4096", kd, DACL_SECURITY_INFORMATION, 1, 4096);
    row_gks("null-DACL key OWNER GROUP DACL size query", kn,
            OWNER_SECURITY_INFORMATION | GROUP_SECURITY_INFORMATION | DACL_SECURITY_INFORMATION, 0, 0);

    /* setter, then the length again */
    ret = RegSetKeySecurity(kd, DACL_SECURITY_INFORMATION, &sd_null);
    printf("RegSetKeySecurity: default key DACL from NULL DACL: ret=%ld\n", (long)ret);
    row_sd("default sd only after DACL set", kd, 0, 0, 0, 1);

    RegCloseKey(kd);
    RegCloseKey(kn);
    RegCloseKey(ke);
    RegCloseKey(kv);
    RegCloseKey(kc);
    RegCloseKey(kq);
    RegCloseKey(kr);
    (void)pn; (void)pe; (void)pv; (void)pc; (void)pq; (void)pchild;
}

int main(void)
{
    setvbuf(stdout, NULL, _IONBF, 0);
    sprintf(base, "Software\\r6\\p%lu", (unsigned long)GetCurrentProcessId());
    RegDeleteTreeA(HKEY_CURRENT_USER, base);
    setup_env();
    cause_expand();
    cause_class();
    cause_sd();
    RegDeleteTreeA(HKEY_CURRENT_USER, base);
    printf("done\n");
    return 0;
}
