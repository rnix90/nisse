/* SPDX-License-Identifier: GPL-2.0-or-later
 * RtlValidRelativeSecurityDescriptor (N-927l): Office's installer uses Microsoft's offreg.dll to write its registry files, and that asks this about every descriptor it reads.
 * Runs on Windows and on Wine; the answers of Windows 11 are what the patch is written to. */
#include <stdio.h>
#include <stdlib.h>
#include <stddef.h>
#include <windows.h>
#include <sddl.h>

typedef BOOLEAN (WINAPI *VALID)(PSECURITY_DESCRIPTOR, ULONG, SECURITY_INFORMATION);
static VALID valid;
static BYTE buf[1024];
static ULONG size;
static SECURITY_DESCRIPTOR_RELATIVE *sd = (SECURITY_DESCRIPTOR_RELATIVE *)buf;

static void make(const char *sddl)
{
    PSECURITY_DESCRIPTOR p;
    memset(buf, 0, sizeof(buf));
    ConvertStringSecurityDescriptorToSecurityDescriptorA(sddl, SDDL_REVISION_1, &p, &size);
    memcpy(buf, p, size);
    LocalFree(p);
}

#define T(what) printf("%-28s %d\n", what, valid(buf, length, info))
#define FULL "O:BAG:SYD:(A;;GA;;;WD)S:(AU;SA;GA;;;WD)"

int main(void)
{
    ULONG length, info; BYTE abs_buf[SECURITY_DESCRIPTOR_MIN_LENGTH];
    valid = (VALID)GetProcAddress(GetModuleHandleA("ntdll"), "RtlValidRelativeSecurityDescriptor");
    info = 0;
    make(FULL); length = size; T("whole");
    length = size + 100; T("more room");
    length = size - 1; T("a byte short");
    length = sizeof(*sd); T("only the header");
    length = sizeof(*sd) - 1; T("less than the header");
    length = 0; T("no length");
    make(FULL); length = size; info = 15; T("all asked, all there");
    make("D:(A;;GA;;;WD)"); length = size; info = 0; T("dacl only");
    info = DACL_SECURITY_INFORMATION; T("dacl only, dacl asked");
    info = OWNER_SECURITY_INFORMATION; T("dacl only, owner asked");
    info = GROUP_SECURITY_INFORMATION; T("dacl only, group asked");
    info = SACL_SECURITY_INFORMATION; T("dacl only, sacl asked");
    make("O:BAG:SY"); length = size; info = 0; T("owner and group");
    info = DACL_SECURITY_INFORMATION; T("no dacl, dacl asked");
    make("O:BA"); length = size; info = OWNER_SECURITY_INFORMATION; T("owner only, owner asked");
    info = GROUP_SECURITY_INFORMATION; T("owner only, group asked");
    make("O:BA"); length = size; info = 0x80000000 | 0x10; T("other bits asked");
    make(FULL); length = size; info = 0; sd->Revision = 2; T("revision 2");
    make(FULL); sd->Revision = 0; T("revision 0");
    make(FULL); sd->Control &= ~SE_SELF_RELATIVE; T("not self-relative");
    make(FULL); sd->Owner = 3; T("owner inside the header");
    make(FULL); sd->Owner += 1; T("owner not aligned");
    make(FULL); sd->Owner = size; T("owner at the end");
    make(FULL); sd->Owner = 0xfffffff0; T("owner far out");
    make(FULL); buf[sd->Owner] = 2; T("owner sid revision 2");
    make(FULL); buf[sd->Owner + 1] = 16; T("owner sid 16 parts");
    /* where the parts lie is up to the system, so ask with the room given: 8 + 15 * 4 bytes for this SID */
    make(FULL); buf[sd->Group + 1] = 15; length = sd->Group + 67; T("group sid a byte too long");
    make("G:SY"); buf[sd->Group + 1] = 15; length = sd->Group + 68; T("group sid just fits");
    length = size; make(FULL); length = size;
    make(FULL); sd->Dacl = size; T("dacl at the end");
    make(FULL); sd->Dacl += 1; T("dacl not aligned");
    make(FULL); ((ACL *)(buf + sd->Dacl))->AclSize = 0; T("dacl size 0");
    make(FULL); ((ACL *)(buf + sd->Dacl))->AclSize = 1000; T("dacl size 1000");
    make(FULL); ((ACL *)(buf + sd->Dacl))->AclRevision = 9; T("dacl revision 9");
    make(FULL); ((ACL *)(buf + sd->Dacl))->AceCount = 9; T("dacl with 9 aces");
    make(FULL); sd->Dacl = 0; T("dacl present, null");
    info = DACL_SECURITY_INFORMATION; T("null dacl, dacl asked");
    make(FULL); info = 0; sd->Control &= ~SE_DACL_PRESENT; T("dacl not marked present");
    sd->Dacl = 0xfffffff0; T("not present, bad offset");
    make(FULL); ((ACL *)(buf + sd->Sacl))->AclSize = 1000; T("sacl size 1000");
    InitializeSecurityDescriptor(abs_buf, SECURITY_DESCRIPTOR_REVISION);
    memset(buf, 0, sizeof(buf)); memcpy(buf, abs_buf, sizeof(abs_buf)); length = sizeof(abs_buf); T("an absolute one");
    memset(buf, 0, sizeof(buf)); sd->Revision = 1; sd->Control = SE_SELF_RELATIVE; length = sizeof(*sd); T("empty, self-relative");
    info = OWNER_SECURITY_INFORMATION; T("empty, owner asked");
    if (getenv("LAYOUT")) { make(FULL); printf("layout: size %lu owner %lu group %lu sacl %lu dacl %lu\n", size, sd->Owner, sd->Group, sd->Sacl, sd->Dacl); }
    return 0;
}
