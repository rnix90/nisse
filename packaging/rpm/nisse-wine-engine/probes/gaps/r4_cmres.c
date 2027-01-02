/* SPDX-License-Identifier: LGPL-2.1-or-later */

/* Tests of CM_Get_First_Log_Conf(_Ex), CM_Query_And_Remove_SubTreeW, CM_Set_DevNode_Problem_Ex,
   CM_Setup_DevNode, CM_Enable_DevNode and CM_Disable_DevNode. */

#include <windows.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

typedef DWORD CONFIGRET;
typedef DWORD DEVINST_T;
typedef ULONG_PTR LC_T;
typedef void *HMACH_T;

/* SP_DEVINFO_DATA, same layout as in setupapi.h */
typedef struct
{
    DWORD cbSize;
    GUID ClassGuid;
    DWORD DevInst;
    ULONG_PTR Reserved;
} DI_DATA;

typedef CONFIGRET (WINAPI *first_fn)(LC_T *, DEVINST_T, ULONG);
typedef CONFIGRET (WINAPI *first_ex_fn)(LC_T *, DEVINST_T, ULONG, HMACH_T);
typedef CONFIGRET (WINAPI *qrm_fn)(DEVINST_T, int *, WCHAR *, ULONG, ULONG);
typedef CONFIGRET (WINAPI *problem_ex_fn)(DEVINST_T, ULONG, ULONG, HMACH_T);
typedef CONFIGRET (WINAPI *devnode_flags_fn)(DEVINST_T, ULONG);
typedef CONFIGRET (WINAPI *status_fn)(ULONG *, ULONG *, DEVINST_T, ULONG);
typedef CONFIGRET (WINAPI *locate_fn)(DEVINST_T *, WCHAR *, ULONG);
typedef void *(WINAPI *devlist_fn)(const GUID *, HWND);
typedef BOOL (WINAPI *devcreate_fn)(void *, const WCHAR *, const GUID *, const WCHAR *, HWND, DWORD, DI_DATA *);
typedef BOOL (WINAPI *devregister_fn)(void *, DI_DATA *, DWORD, void *, void *, DI_DATA *);
typedef BOOL (WINAPI *classinst_fn)(DWORD, void *, DI_DATA *);
typedef BOOL (WINAPI *devdestroy_fn)(void *);

static first_fn p_first;
static first_ex_fn p_first_ex;
static qrm_fn p_qrm;
static problem_ex_fn p_problem_ex;
static devnode_flags_fn p_setup, p_enable, p_disable;
static status_fn p_status;
static locate_fn p_locate;
static devlist_fn p_devlist;
static devcreate_fn p_devcreate;
static devregister_fn p_devregister;
static classinst_fn p_classinst;
static devdestroy_fn p_devdestroy;

/* Value that no output parameter can hold after a real call */
#define SENT ((ULONG_PTR)0x5e5e5e5e)
#define MAXDI 512
#define DICD_GENERATE_ID 0x00000001
#define DIF_REMOVE 0x00000005

/* GUID_DEVCLASS_SYSTEM */
static const GUID sys_class = {0x4d36e97d, 0xe325, 0x11ce, {0xbf, 0xc1, 0x08, 0x00, 0x2b, 0xe1, 0x03, 0x18}};

/* Bits above the low range, tried one by one on fresh devices */
static const ULONG high_bits[] = {0x20, 0x40, 0x80, 0x100, 0x1000, 0x10000, 0x80000000UL};

static void *g_set;
static DI_DATA g_di[MAXDI];
static int g_ndi;

/* A run of values that all gave the same text, printed as one line */
struct run
{
    int have;
    ULONG start, last;
    char text[200];
};

/* Returns 1 when the test must not call NAME (listed in GAP_LEFT) */
static int skip(const char *name)
{
    char a[4000], b[200];

    if (!GetEnvironmentVariableA("GAP_LEFT", a, sizeof(a)))
        return 0;
    sprintf(b, ",%s,", name);
    return strstr(a, b) != NULL;
}

static FARPROC get_fn(HMODULE cm, HMODULE su, const char *name)
{
    FARPROC f = cm ? GetProcAddress(cm, name) : NULL;

    if (!f && su)
        f = GetProcAddress(su, name);
    if (!f)
        printf("%s: missing\n", name);
    return f;
}

/* CR_ names from cfgmgr32.h */
static const char *crname(CONFIGRET r)
{
    switch (r)
    {
    case 0x00: return "CR_SUCCESS";
    case 0x01: return "CR_DEFAULT";
    case 0x02: return "CR_OUT_OF_MEMORY";
    case 0x03: return "CR_INVALID_POINTER";
    case 0x04: return "CR_INVALID_FLAG";
    case 0x05: return "CR_INVALID_DEVNODE";
    case 0x06: return "CR_INVALID_RES_DES";
    case 0x07: return "CR_INVALID_LOG_CONF";
    case 0x08: return "CR_INVALID_ARBITRATOR";
    case 0x09: return "CR_INVALID_NODELIST";
    case 0x0a: return "CR_DEVNODE_HAS_REQS";
    case 0x0b: return "CR_INVALID_RESOURCEID";
    case 0x0c: return "CR_DLVXD_NOT_FOUND";
    case 0x0d: return "CR_NO_SUCH_DEVNODE";
    case 0x0e: return "CR_NO_MORE_LOG_CONF";
    case 0x0f: return "CR_NO_MORE_RES_DES";
    case 0x10: return "CR_ALREADY_SUCH_DEVNODE";
    case 0x11: return "CR_INVALID_RANGE_LIST";
    case 0x12: return "CR_INVALID_RANGE";
    case 0x13: return "CR_FAILURE";
    case 0x14: return "CR_NO_SUCH_LOGICAL_DEV";
    case 0x15: return "CR_CREATE_BLOCKED";
    case 0x16: return "CR_NOT_SYSTEM_VM";
    case 0x17: return "CR_REMOVE_VETOED";
    case 0x18: return "CR_APM_VETOED";
    case 0x19: return "CR_INVALID_LOAD_TYPE";
    case 0x1a: return "CR_BUFFER_SMALL";
    case 0x1b: return "CR_NO_ARBITRATOR";
    case 0x1c: return "CR_NO_REGISTRY_HANDLE";
    case 0x1d: return "CR_REGISTRY_ERROR";
    case 0x1e: return "CR_INVALID_DEVICE_ID";
    case 0x1f: return "CR_INVALID_DATA";
    case 0x20: return "CR_INVALID_API";
    case 0x22: return "CR_NEED_RESTART";
    case 0x24: return "CR_DEVICE_NOT_THERE";
    case 0x28: return "CR_NOT_DISABLEABLE";
    case 0x33: return "CR_ACCESS_DENIED";
    case 0x34: return "CR_CALL_NOT_IMPLEMENTED";
    default: return "CR_other";
    }
}

static void rep(const char *fn, const char *desc, CONFIGRET r, const char *extra)
{
    printf("%s: %s: %s (%lu)%s%s\n", fn, desc, crname(r), (unsigned long)r,
           *extra ? ", " : "", extra);
}

/* Says what an output handle holds after a call */
static const char *outst(ULONG_PTR v, ULONG_PTR s)
{
    if (v == s)
        return "out unchanged";
    if (v == 0)
        return "out zero";
    return "out set";
}

/* Problem number of a device, or -1 when the status call fails */
static long prob_of(DEVINST_T dn)
{
    ULONG st = 0, prob = 0xdeadbeef;
    CONFIGRET r = p_status(&st, &prob, dn, 0);

    return r ? -1 : (long)prob;
}

/* Device state as text: problem number (0 = started) or the status error */
static void pstate(char *b, DEVINST_T dn)
{
    ULONG st = 0, prob = 0xdeadbeef;
    CONFIGRET r = p_status(&st, &prob, dn, 0);

    if (r)
        sprintf(b, "status %s (%lu)", crname(r), (unsigned long)r);
    else
        sprintf(b, "problem %lu", (unsigned long)prob);
}

static void run_flush(struct run *R, const char *fn, const char *what)
{
    if (!R->have)
        return;
    if (R->start == R->last)
        printf("%s: %s 0x%lx: %s\n", fn, what, (unsigned long)R->start, R->text);
    else
        printf("%s: %s 0x%lx to 0x%lx: %s\n", fn, what, (unsigned long)R->start,
               (unsigned long)R->last, R->text);
    R->have = 0;
}

static void run_put(struct run *R, const char *fn, const char *what, ULONG v, const char *text)
{
    if (R->have && strcmp(R->text, text) == 0)
    {
        R->last = v;
        return;
    }
    run_flush(R, fn, what);
    R->have = 1;
    R->start = R->last = v;
    strcpy(R->text, text);
}

/* Creates a software device of our own and registers it; returns 0 on failure */
static DEVINST_T make_own(void)
{
    DI_DATA di;

    if (!g_set || g_ndi >= MAXDI || !p_devcreate || !p_devregister)
        return 0;
    memset(&di, 0, sizeof(di));
    di.cbSize = sizeof(di);
    if (!p_devcreate(g_set, L"R3CMRES", &sys_class, NULL, NULL, DICD_GENERATE_ID, &di))
        return 0;
    if (!p_devregister(g_set, &di, 0, NULL, NULL, NULL))
        return 0;
    g_di[g_ndi++] = di;
    return di.DevInst;
}

/* CM_Get_First_Log_Conf(_Ex) on the root device and on our own device: read only */
static void test_first(DEVINST_T root, DEVINST_T own, int ex)
{
    const char *fn = ex ? "CM_Get_First_Log_Conf_Ex" : "CM_Get_First_Log_Conf";
    const char *names[2] = {"root, flags", "own device, flags"};
    DEVINST_T devs[2];
    struct run R;
    ULONG fl;
    CONFIGRET r;
    LC_T lc;
    char text[200];
    int d;

    devs[0] = root;
    devs[1] = own;
    for (d = 0; d < 2; d++)
    {
        if (!devs[d])
        {
            printf("%s: %s: device not available\n", fn, d ? "own device" : "root");
            continue;
        }
        memset(&R, 0, sizeof(R));
        for (fl = 0; fl < 0x200; fl++)
        {
            lc = SENT;
            r = ex ? p_first_ex(&lc, devs[d], fl, NULL) : p_first(&lc, devs[d], fl);
            sprintf(text, "%s (%lu), %s", crname(r), (unsigned long)r, outst(lc, SENT));
            run_put(&R, fn, names[d], fl, text);
        }
        run_flush(&R, fn, names[d]);
        lc = SENT;
        r = ex ? p_first_ex(&lc, devs[d], 0xffffffff, NULL) : p_first(&lc, devs[d], 0xffffffff);
        sprintf(text, "%s, flags 0xffffffff", d ? "own device" : "root");
        rep(fn, text, r, outst(lc, SENT));
    }
    lc = SENT;
    r = ex ? p_first_ex(NULL, root, 0, NULL) : p_first(NULL, root, 0);
    rep(fn, "root, flags 0, no out pointer", r, "");
    lc = SENT;
    r = ex ? p_first_ex(&lc, 0, 0, NULL) : p_first(&lc, 0, 0);
    rep(fn, "handle 0, flags 0", r, outst(lc, SENT));
    lc = SENT;
    r = ex ? p_first_ex(&lc, 0xffffffff, 0, NULL) : p_first(&lc, 0xffffffff, 0);
    rep(fn, "handle 0xffffffff, flags 0", r, outst(lc, SENT));
}

/* Removes one fresh device with CM_Query_And_Remove_SubTreeW and says what is left of it */
static void remove_one(const char *fn, const char *what, DEVINST_T dn, ULONG fl, int veto_ptrs, ULONG namelen, struct run *R)
{
    int veto = -1;
    WCHAR name[MAX_PATH];
    CONFIGRET r;
    char after[64], text[200];

    name[0] = 0xffff;
    if (veto_ptrs)
        r = p_qrm(dn, &veto, name, namelen, fl);
    else
        r = p_qrm(dn, NULL, NULL, namelen, fl);
    pstate(after, dn);
    sprintf(text, "%s (%lu), veto %s, name %s, device %s", crname(r), (unsigned long)r,
            veto == -1 ? "unchanged" : "set", name[0] == 0xffff ? "unchanged" : "set", after);
    if (R)
        run_put(R, fn, what, fl, text);
    else
        printf("%s: %s, flags 0x%lx: %s\n", fn, what, (unsigned long)fl, text);
}

static void test_qrm(void)
{
    const char *fn = "CM_Query_And_Remove_SubTreeW";
    static const ULONG vals[] = {0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15, 0x80000000UL};
    struct run R;
    DEVINST_T dn;
    CONFIGRET r;
    ULONG fl;
    char after[64];
    size_t i;

    r = p_qrm(0, NULL, NULL, 0, 1);
    rep(fn, "handle 0, flags 1", r, "");
    r = p_qrm(0xffffffff, NULL, NULL, 0, 1);
    rep(fn, "handle 0xffffffff, flags 1", r, "");

    /* Every flag value 0 to 15 and one high bit, each on a fresh device */
    memset(&R, 0, sizeof(R));
    for (i = 0; i < sizeof(vals) / sizeof(vals[0]); i++)
    {
        fl = vals[i];
        dn = make_own();
        if (!dn)
        {
            printf("%s: own device not created\n", fn);
            return;
        }
        remove_one(fn, "fresh device, flags", dn, fl, 1, MAX_PATH, &R);
    }
    run_flush(&R, fn, "fresh device, flags");

    /* Flag 2 (no restart): the device is gone, then the setup call on its handle */
    dn = make_own();
    if (dn)
    {
        r = p_qrm(dn, NULL, NULL, 0, 2);
        pstate(after, dn);
        rep(fn, "no restart flag 2, no veto pointers, device", r, after);
        if (p_setup)
        {
            r = p_setup(dn, 2);
            rep("CM_Setup_DevNode", "after removal with no restart, flags 2 (reset)", r, "");
        }
        r = p_qrm(dn, NULL, NULL, 0, 1);
        rep(fn, "already removed, flags 1", r, "");
    }

    /* Name buffer of length 0 and no veto buffers, on fresh devices */
    dn = make_own();
    if (dn)
        remove_one(fn, "name length 0", dn, 1, 1, 0, NULL);
    dn = make_own();
    if (dn)
    {
        r = p_qrm(dn, NULL, NULL, 0, 0);
        pstate(after, dn);
        rep(fn, "no veto pointers, name length 0, flags 0", r, after);
    }
}

/* CM_Set_DevNode_Problem_Ex: each problem code on a fresh device, then each flag value */
static void test_problem(void)
{
    const char *fn = "CM_Set_DevNode_Problem_Ex";
    static const ULONG flags[] = {0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15, 0x80000000UL};
    struct run R;
    DEVINST_T dn;
    ULONG p;
    CONFIGRET r;
    long before_n, after_n;
    char before[64], after[64], text[200];
    size_t i;

    /* Problem codes: only the unusual answers are printed (usual: success, code stored) */
    memset(&R, 0, sizeof(R));
    for (p = 0; p <= 0x50; p++)
    {
        dn = make_own();
        if (!dn)
        {
            printf("%s: own device not created\n", fn);
            return;
        }
        pstate(before, dn);
        before_n = prob_of(dn);
        r = p_problem_ex(dn, p, 0, NULL);
        after_n = prob_of(dn);
        if (r == 0 && after_n == (long)p)
            continue;
        pstate(after, dn);
        sprintf(text, "before %s; %s (%lu), after %s", before, crname(r), (unsigned long)r, after);
        run_put(&R, fn, "fresh device, problem, flags 0", p, text);
        (void)before_n;
    }
    run_flush(&R, fn, "fresh device, problem, flags 0");

    /* Flag values on fresh devices with problem 22 (disabled) */
    memset(&R, 0, sizeof(R));
    for (i = 0; i < sizeof(flags) / sizeof(flags[0]); i++)
    {
        dn = make_own();
        if (!dn)
        {
            printf("%s: own device not created\n", fn);
            return;
        }
        r = p_problem_ex(dn, 0x16, flags[i], NULL);
        pstate(after, dn);
        sprintf(text, "%s (%lu), after %s", crname(r), (unsigned long)r, after);
        run_put(&R, fn, "fresh device, problem 22, flags", flags[i], text);
    }
    run_flush(&R, fn, "fresh device, problem 22, flags");

    r = p_problem_ex(0, 0, 0, NULL);
    rep(fn, "handle 0, problem 0", r, "");
    r = p_problem_ex(0xffffffff, 0, 0, NULL);
    rep(fn, "handle 0xffffffff, problem 0", r, "");
}

/* CM_Setup_DevNode: a fresh device for each flag value, then the high bits */
static void test_setup(void)
{
    const char *fn = "CM_Setup_DevNode";
    struct run R;
    DEVINST_T dn;
    CONFIGRET r;
    ULONG fl;
    size_t i;
    char before[64], after[64], text[200];

    memset(&R, 0, sizeof(R));
    for (fl = 0; fl <= 0x1f; fl++)
    {
        dn = make_own();
        if (!dn)
        {
            printf("%s: own device not created\n", fn);
            return;
        }
        pstate(before, dn);
        r = p_setup(dn, fl);
        pstate(after, dn);
        sprintf(text, "before %s; %s (%lu), after %s", before, crname(r), (unsigned long)r, after);
        run_put(&R, fn, "fresh device, flags", fl, text);
    }
    for (i = 0; i < sizeof(high_bits) / sizeof(high_bits[0]); i++)
    {
        dn = make_own();
        if (!dn)
        {
            printf("%s: own device not created\n", fn);
            return;
        }
        pstate(before, dn);
        r = p_setup(dn, high_bits[i]);
        pstate(after, dn);
        sprintf(text, "before %s; %s (%lu), after %s", before, crname(r), (unsigned long)r, after);
        run_put(&R, fn, "fresh device, high flags", high_bits[i], text);
    }
    run_flush(&R, fn, "fresh device, flags");
    run_flush(&R, fn, "fresh device, high flags");

    r = p_setup(0, 0);
    rep(fn, "handle 0, flags 0", r, "");
    r = p_setup(0xffffffff, 0);
    rep(fn, "handle 0xffffffff, flags 0", r, "");
}

/* CM_Enable_DevNode: never disabled, enabled twice, enabled after disable, then each flag value */
static void test_enable(void)
{
    const char *fn = "CM_Enable_DevNode";
    struct run R;
    DEVINST_T dn;
    CONFIGRET r;
    ULONG fl;
    size_t i;
    char before[64], after[64], text[200];

    dn = make_own();
    if (!dn)
    {
        printf("%s: own device not created\n", fn);
        return;
    }
    pstate(before, dn);
    r = p_enable(dn, 0);
    pstate(after, dn);
    sprintf(text, "never disabled, flags 0: before %s, after %s", before, after);
    rep(fn, text, r, "");

    dn = make_own();
    if (dn)
    {
        r = p_enable(dn, 0);
        r = p_enable(dn, 0);
        pstate(after, dn);
        sprintf(text, "enabled twice, flags 0: after %s", after);
        rep(fn, text, r, "");
    }

    dn = make_own();
    if (dn)
    {
        p_disable(dn, 0);
        pstate(before, dn);
        r = p_enable(dn, 0);
        pstate(after, dn);
        sprintf(text, "after disable, flags 0: before %s, after %s", before, after);
        rep(fn, text, r, "");
    }

    memset(&R, 0, sizeof(R));
    for (fl = 0; fl <= 0x1f; fl++)
    {
        dn = make_own();
        if (!dn)
        {
            printf("%s: own device not created\n", fn);
            return;
        }
        r = p_enable(dn, fl);
        pstate(after, dn);
        sprintf(text, "%s (%lu), after %s", crname(r), (unsigned long)r, after);
        run_put(&R, fn, "fresh device, flags", fl, text);
    }
    for (i = 0; i < sizeof(high_bits) / sizeof(high_bits[0]); i++)
    {
        dn = make_own();
        if (!dn)
        {
            printf("%s: own device not created\n", fn);
            return;
        }
        r = p_enable(dn, high_bits[i]);
        pstate(after, dn);
        sprintf(text, "%s (%lu), after %s", crname(r), (unsigned long)r, after);
        run_put(&R, fn, "fresh device, high flags", high_bits[i], text);
    }
    run_flush(&R, fn, "fresh device, flags");
    run_flush(&R, fn, "fresh device, high flags");

    r = p_enable(0, 0);
    rep(fn, "handle 0, flags 0", r, "");
    r = p_enable(0xffffffff, 0);
    rep(fn, "handle 0xffffffff, flags 0", r, "");
}

/* CM_Disable_DevNode: a fresh device for each flag value, then the disabled-twice case */
static void test_disable(void)
{
    const char *fn = "CM_Disable_DevNode";
    struct run R;
    DEVINST_T dn;
    CONFIGRET r;
    ULONG fl;
    size_t i;
    char before[64], after[64], text[200];

    memset(&R, 0, sizeof(R));
    for (fl = 0; fl <= 0x1f; fl++)
    {
        dn = make_own();
        if (!dn)
        {
            printf("%s: own device not created\n", fn);
            return;
        }
        pstate(before, dn);
        r = p_disable(dn, fl);
        pstate(after, dn);
        sprintf(text, "before %s; %s (%lu), after %s", before, crname(r), (unsigned long)r, after);
        run_put(&R, fn, "fresh device, flags", fl, text);
    }
    for (i = 0; i < sizeof(high_bits) / sizeof(high_bits[0]); i++)
    {
        dn = make_own();
        if (!dn)
        {
            printf("%s: own device not created\n", fn);
            return;
        }
        pstate(before, dn);
        r = p_disable(dn, high_bits[i]);
        pstate(after, dn);
        sprintf(text, "before %s; %s (%lu), after %s", before, crname(r), (unsigned long)r, after);
        run_put(&R, fn, "fresh device, high flags", high_bits[i], text);
    }
    run_flush(&R, fn, "fresh device, flags");
    run_flush(&R, fn, "fresh device, high flags");

    dn = make_own();
    if (dn)
    {
        r = p_disable(dn, 0);
        pstate(after, dn);
        sprintf(text, "flags 0, once: %s (%lu), after %s", crname(r), (unsigned long)r, after);
        rep(fn, "own device, flags 0, once", r, after);
        r = p_disable(dn, 0);
        pstate(after, dn);
        rep(fn, "own device, flags 0, disabled already", r, after);
    }

    r = p_disable(0, 0);
    rep(fn, "handle 0, flags 0", r, "");
    r = p_disable(0xffffffff, 0);
    rep(fn, "handle 0xffffffff, flags 0", r, "");
}

int main(void)
{
    HMODULE cm, su;
    DEVINST_T root = 0, own = 0;
    int i;

    setvbuf(stdout, NULL, _IONBF, 0);
    cm = LoadLibraryA("cfgmgr32.dll");
    su = LoadLibraryA("setupapi.dll");
    if (!cm && !su)
        return 1;

    p_first = (first_fn)get_fn(cm, su, "CM_Get_First_Log_Conf");
    p_first_ex = (first_ex_fn)get_fn(cm, su, "CM_Get_First_Log_Conf_Ex");
    p_qrm = (qrm_fn)get_fn(cm, su, "CM_Query_And_Remove_SubTreeW");
    p_problem_ex = (problem_ex_fn)get_fn(cm, su, "CM_Set_DevNode_Problem_Ex");
    p_setup = (devnode_flags_fn)get_fn(cm, su, "CM_Setup_DevNode");
    p_enable = (devnode_flags_fn)get_fn(cm, su, "CM_Enable_DevNode");
    p_disable = (devnode_flags_fn)get_fn(cm, su, "CM_Disable_DevNode");
    p_status = (status_fn)GetProcAddress(cm ? cm : su, "CM_Get_DevNode_Status");
    p_locate = (locate_fn)GetProcAddress(cm ? cm : su, "CM_Locate_DevNodeW");
    p_devlist = (devlist_fn)GetProcAddress(su, "SetupDiCreateDeviceInfoList");
    p_devcreate = (devcreate_fn)GetProcAddress(su, "SetupDiCreateDeviceInfoW");
    p_devregister = (devregister_fn)GetProcAddress(su, "SetupDiRegisterDeviceInfo");
    p_classinst = (classinst_fn)GetProcAddress(su, "SetupDiCallClassInstaller");
    p_devdestroy = (devdestroy_fn)GetProcAddress(su, "SetupDiDestroyDeviceInfoList");

    /* Functions of the test left out on purpose are not called */
    if (skip("CM_Get_First_Log_Conf")) p_first = NULL;
    if (skip("CM_Get_First_Log_Conf_Ex")) p_first_ex = NULL;
    if (skip("CM_Query_And_Remove_SubTreeW")) p_qrm = NULL;
    if (skip("CM_Set_DevNode_Problem_Ex")) p_problem_ex = NULL;
    if (skip("CM_Setup_DevNode")) p_setup = NULL;
    if (skip("CM_Enable_DevNode")) p_enable = NULL;
    if (skip("CM_Disable_DevNode")) p_disable = NULL;

    /* The root device is only read, never changed */
    if (!p_locate || p_locate(&root, NULL, 0) != 0)
        root = 0;

    /* Devices of our own, removed again at the end */
    if (p_devlist && p_devcreate && p_devregister)
    {
        g_set = p_devlist(NULL, NULL);
        if (g_set == INVALID_HANDLE_VALUE)
            g_set = NULL;
        if (g_set)
            own = make_own();
    }

    if (p_first && p_status)
        test_first(root, own, 0);
    if (p_first_ex && p_status)
        test_first(root, own, 1);
    if (p_qrm && p_status)
        test_qrm();
    if (p_problem_ex && p_status)
        test_problem();
    if (p_setup && p_status)
        test_setup();
    if (p_enable && p_status)
        test_enable();
    if (p_disable && p_status)
        test_disable();

    /* Remove what was created; the system devices are never touched */
    if (g_set && p_classinst && p_devdestroy)
    {
        for (i = 0; i < g_ndi; i++)
            p_classinst(DIF_REMOVE, g_set, &g_di[i]);
        p_devdestroy(g_set);
    }
    return 0;
}
