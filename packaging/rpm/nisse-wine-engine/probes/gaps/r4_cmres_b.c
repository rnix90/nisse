/* SPDX-License-Identifier: LGPL-2.1-or-later */

/* Second tests of CM_Get_First_Log_Conf(_Ex): invalid flags with invalid devices,
   device values that are not devices, NULL out pointer, local machine handle. */

#include <windows.h>
#include <stdio.h>

typedef DWORD CONFIGRET;
typedef DWORD DEVINST_T;
typedef ULONG_PTR LC_T;
typedef void *HMACH_T;

typedef CONFIGRET (WINAPI *first_fn)(LC_T *, DEVINST_T, ULONG);
typedef CONFIGRET (WINAPI *first_ex_fn)(LC_T *, DEVINST_T, ULONG, HMACH_T);
typedef CONFIGRET (WINAPI *locate_fn)(DEVINST_T *, WCHAR *, ULONG);
typedef CONFIGRET (WINAPI *connect_fn)(const WCHAR *, HMACH_T *);

/* Value that no output parameter can hold after a real call */
#define SENT ((ULONG_PTR)0x5e5e5e5e)

static first_fn p_first;
static first_ex_fn p_first_ex;
static locate_fn p_locate;
static connect_fn p_connect;

static const char *crname(CONFIGRET r)
{
    switch (r)
    {
    case 0x00: return "CR_SUCCESS";
    case 0x03: return "CR_INVALID_POINTER";
    case 0x04: return "CR_INVALID_FLAG";
    case 0x05: return "CR_INVALID_DEVNODE";
    case 0x0d: return "CR_NO_SUCH_DEVNODE";
    case 0x0e: return "CR_NO_MORE_LOG_CONF";
    case 0x2d: return "CR_MACHINE_UNAVAILABLE";
    case 0x34: return "CR_CALL_NOT_IMPLEMENTED";
    default: return "CR_other";
    }
}

static const char *outst(LC_T v)
{
    if (v == SENT) return "unchanged";
    if (v == 0) return "zero";
    return "set";
}

/* Bogus device values: never a real device on any computer */
static const DEVINST_T bogus[] = {0, 0x7fffffff, 0x80000000, 0xfffffffe, 0xffffffff};
/* Flags: valid, invalid, and the high bit */
static const ULONG flagv[] = {0, 8, 0x80000000UL};

int main(void)
{
    HMODULE cm, su;
    DEVINST_T root = 0;
    HMACH_T hm = NULL;
    CONFIGRET r;
    LC_T lc;
    size_t i, j;
    int ex;

    cm = LoadLibraryA("cfgmgr32.dll");
    su = LoadLibraryA("setupapi.dll");
    p_first = (first_fn)GetProcAddress(cm ? cm : su, "CM_Get_First_Log_Conf");
    p_first_ex = (first_ex_fn)GetProcAddress(cm ? cm : su, "CM_Get_First_Log_Conf_Ex");
    p_locate = (locate_fn)GetProcAddress(cm ? cm : su, "CM_Locate_DevNodeW");
    p_connect = (connect_fn)GetProcAddress(cm ? cm : su, "CM_Connect_MachineW");
    if (!p_first || !p_first_ex || !p_locate || !p_connect)
    {
        printf("missing function\n");
        return 1;
    }

    /* Invalid flags together with bogus device values, out pointer set */
    for (ex = 0; ex < 2; ex++)
    {
        const char *fn = ex ? "CM_Get_First_Log_Conf_Ex" : "CM_Get_First_Log_Conf";

        for (i = 0; i < sizeof(bogus) / sizeof(bogus[0]); i++)
            for (j = 0; j < sizeof(flagv) / sizeof(flagv[0]); j++)
            {
                lc = SENT;
                r = ex ? p_first_ex(&lc, bogus[i], flagv[j], NULL) : p_first(&lc, bogus[i], flagv[j]);
                printf("%s: bogus device 0x%lx, flags 0x%lx: %s (%lu), out %s\n", fn,
                       (unsigned long)bogus[i], (unsigned long)flagv[j], crname(r),
                       (unsigned long)r, outst(lc));
            }
    }

    /* NULL out pointer on a bogus device and on the root device, with valid and invalid flags */
    r = p_first(NULL, 0x7fffffff, 0);
    printf("CM_Get_First_Log_Conf: bogus device 0x7fffffff, flags 0, NULL out: %s (%lu)\n", crname(r), (unsigned long)r);
    r = p_first(NULL, 0x7fffffff, 8);
    printf("CM_Get_First_Log_Conf: bogus device 0x7fffffff, flags 8, NULL out: %s (%lu)\n", crname(r), (unsigned long)r);

    /* Root device from CM_Locate_DevNodeW, then the local machine handle */
    r = p_locate(&root, NULL, 0);
    printf("CM_Locate_DevNodeW: root: %s (%lu)\n", crname(r), (unsigned long)r);
    if (r == 0)
    {
        r = p_connect(NULL, &hm);
        printf("CM_Connect_MachineW: local: %s (%lu)\n", crname(r), (unsigned long)r);
        if (r == 0 && hm)
        {
            lc = SENT;
            r = p_first_ex(&lc, root, 0, hm);
            printf("CM_Get_First_Log_Conf_Ex: root, flags 0, local machine handle: %s (%lu), out %s\n",
                   crname(r), (unsigned long)r, outst(lc));
            lc = SENT;
            r = p_first_ex(&lc, root, 8, hm);
            printf("CM_Get_First_Log_Conf_Ex: root, flags 8, local machine handle: %s (%lu), out %s\n",
                   crname(r), (unsigned long)r, outst(lc));
            lc = SENT;
            r = p_first_ex(&lc, 0x7fffffff, 0, hm);
            printf("CM_Get_First_Log_Conf_Ex: bogus device 0x7fffffff, flags 0, local machine handle: %s (%lu), out %s\n",
                   crname(r), (unsigned long)r, outst(lc));
        }
    }
    return 0;
}
