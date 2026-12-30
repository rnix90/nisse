/* localauth.c: two ends of a connection sign in to each other with the Windows account, without a password, on one computer.
 * nisse's own probe; SPDX-License-Identifier: LGPL-2.1-or-later
 * x86_64-w64-mingw32-gcc localauth.c -o localauth.exe -lsecur32 -ladvapi32
 * The answers of Windows are in localauth.windows. Power BI Desktop signs in to its analysis engine this way. */
#define SECURITY_WIN32
#include <windows.h>
#include <security.h>
#include <stdio.h>
#include <string.h>

static void run(char *package, char *target, ULONG want)
{
    CredHandle cc, sc; CtxtHandle c, s; TimeStamp t; SECURITY_STATUS a, b = 0, st; char cbuf[16384], sbuf[16384]; ULONG ca = 0, sa = 0; int round, have = 0;
    SecBuffer cb = { 0, SECBUFFER_TOKEN, cbuf }, sb = { 0, SECBUFFER_TOKEN, sbuf }; SecBufferDesc cd = { SECBUFFER_VERSION, 1, &cb }, sd = { SECBUFFER_VERSION, 1, &sb };

    printf("%s, target %s, flags %lx:\n", package, target ? target : "none", want);
    a = AcquireCredentialsHandleA(NULL, package, SECPKG_CRED_OUTBOUND, NULL, NULL, NULL, NULL, &cc, &t); b = AcquireCredentialsHandleA(NULL, package, SECPKG_CRED_INBOUND, NULL, NULL, NULL, NULL, &sc, &t);
    printf("  credentials %08lx %08lx\n", a, b); if (a || b) return;
    b = SEC_I_CONTINUE_NEEDED;
    for (round = 0; round < 5; round++)
    {
        cb.cbBuffer = sizeof(cbuf); a = InitializeSecurityContextA(&cc, round ? &c : NULL, target, want, 0, SECURITY_NATIVE_DREP, round ? &sd : NULL, 0, &c, &cd, &ca, &t); printf("  client %08lx\n", a);
        if (a != SEC_E_OK && a != SEC_I_CONTINUE_NEEDED) return;
        if (b == SEC_E_OK && a == SEC_E_OK) break;
        sb.cbBuffer = sizeof(sbuf); b = AcceptSecurityContext(&sc, have ? &s : NULL, &cd, (want & ISC_REQ_CONFIDENTIALITY ? ASC_REQ_CONFIDENTIALITY : 0) | (want & ISC_REQ_INTEGRITY ? ASC_REQ_INTEGRITY : 0), SECURITY_NATIVE_DREP, &s, &sd, &sa, &t); have = 1; printf("  server %08lx\n", b);
        if (b != SEC_E_OK && b != SEC_I_CONTINUE_NEEDED) return;
        if (b == SEC_E_OK && a == SEC_E_OK) break;
    }
    {
        SecPkgContext_NamesA n = { 0 }; SecPkgContext_Sizes z = { 0 }; char me[256], them[256]; DWORD len = sizeof(me); HANDLE token = NULL;
        SecPkgContext_NegotiationInfoA info = { 0 };
        GetUserNameA(me, &len); st = QueryContextAttributesA(&s, SECPKG_ATTR_NAMES, &n); printf("  names %08lx %s\n", st, n.sUserName && strlen(n.sUserName) >= strlen(me) && !_stricmp(n.sUserName + strlen(n.sUserName) - strlen(me), me) ? "my own" : n.sUserName ? n.sUserName : "none");
        st = QueryContextAttributesA(&s, SECPKG_ATTR_SIZES, &z); printf("  sizes %08lx signature %lu trailer %lu\n", st, z.cbMaxSignature, z.cbSecurityTrailer);
        st = QueryContextAttributesA(&c, SECPKG_ATTR_NEGOTIATION_INFO, &info); printf("  negotiated %08lx %s state %lu\n", st, st ? "" : info.PackageInfo->Name, st ? 0 : info.NegotiationState);
        st = QuerySecurityContextToken(&s, &token); printf("  token %08lx %d\n", st, token != NULL);
        st = ImpersonateSecurityContext(&s); len = sizeof(them); them[0] = 0; if (!st) GetUserNameA(them, &len); printf("  as the client %08lx %s\n", st, !strcmp(me, them) ? "me" : them); RevertSecurityContext(&s);
        if (want & ISC_REQ_CONFIDENTIALITY && z.cbSecurityTrailer < 256)
        {
            char data[] = "from the client", trailer[256]; SecBuffer m[2] = { { sizeof(data), SECBUFFER_DATA, data }, { z.cbSecurityTrailer, SECBUFFER_TOKEN, trailer } }; SecBufferDesc md = { SECBUFFER_VERSION, 2, m }; ULONG q;
            st = EncryptMessage(&c, 0, &md, 0); printf("  encrypt %08lx %s\n", st, memcmp(data, "from the client", 15) ? "changed" : "plain"); st = DecryptMessage(&s, &md, 0, &q); printf("  decrypt %08lx '%s'\n", st, data);
        }
    }
}

int main(int argc, char **argv)
{
    if (argc > 2) { run(argv[1], argv[2], strtoul(argc > 3 ? argv[3] : "0", NULL, 16)); return 0; }
    run("NTLM", NULL, 0);
    run("NTLM", NULL, ISC_REQ_CONFIDENTIALITY | ISC_REQ_INTEGRITY | ISC_REQ_REPLAY_DETECT | ISC_REQ_SEQUENCE_DETECT);
    run("Negotiate", NULL, ISC_REQ_CONFIDENTIALITY | ISC_REQ_INTEGRITY);
    run("Negotiate", "MSOLAPSvc.3/localhost:12345", ISC_REQ_CONFIDENTIALITY | ISC_REQ_INTEGRITY | ISC_REQ_MUTUAL_AUTH);
    return 0;
}
