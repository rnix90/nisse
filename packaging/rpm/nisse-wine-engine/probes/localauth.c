/* localauth.c: two ends of a connection sign in to each other with the Windows account, without a password, on one computer.
 * nisse's own probe; SPDX-License-Identifier: LGPL-2.1-or-later
 * x86_64-w64-mingw32-gcc localauth.c -o localauth.exe -lsecur32 -ladvapi32
 * The answers of Windows are in localauth.windows. Power BI Desktop signs in to its analysis engine this way, and so do .NET programs with a
 * NegotiateStream. The client is once in the same process and once in one of its own. How many messages it takes is not compared: Windows
 * wraps "Negotiate" once more. */
#define SECURITY_WIN32
#include <windows.h>
#include <security.h>
#include <stdio.h>
#include <string.h>
#include <io.h>

static CredHandle cc, sc;
static CtxtHandle c, s;
static char full[600];

static void who(HANDLE token, char *out)   /* the name in a token, compared with my own */
{
    char buf[512], name[256] = "", dom[256] = "", both[600]; DWORD len = sizeof(name), dlen = sizeof(dom), n; SID_NAME_USE use;
    if (!GetTokenInformation(token, TokenUser, buf, sizeof(buf), &n) || !LookupAccountSidA(NULL, ((TOKEN_USER *)buf)->User.Sid, name, &len, dom, &dlen, &use)) { sprintf(out, "error %lu", GetLastError()); return; }
    sprintf(both, "%s\\%s", dom, name); strcpy(out, full[0] && !_stricmp(both, full) ? "my own" : both);
}

static void about(const char *side, CtxtHandle *h)
{
    SecPkgContext_NamesA n = { 0 }; SecPkgContext_NamesW w = { 0 }; SecPkgContext_Sizes z = { 0 }; SecPkgContext_NegotiationInfoA info = { 0 }; SecPkgContext_Lifespan life = { { 0 } };
    SecPkgContext_NativeNamesA nat = { 0 }; SecPkgContext_Flags f = { 0 }; SECURITY_STATUS st; HANDLE token = NULL, thread = NULL; char text[700]; DWORD len, level = 99, type = 99; WCHAR wide[600];

    st = QueryContextAttributesA(h, SECPKG_ATTR_NAMES, &n); printf("  %s names %08lx %s\n", side, st, !n.sUserName ? "none" : !_stricmp(n.sUserName, full) ? "my own" : n.sUserName);
    MultiByteToWideChar(CP_ACP, 0, full, -1, wide, 600); st = QueryContextAttributesW(h, SECPKG_ATTR_NAMES, &w); printf("  %s wide names %08lx %s\n", side, st, !w.sUserName ? "none" : !_wcsicmp(w.sUserName, wide) ? "my own" : "other");
    st = QueryContextAttributesA(h, SECPKG_ATTR_NATIVE_NAMES, &nat); printf("  %s native names %08lx\n", side, st);
    st = QueryContextAttributesA(h, SECPKG_ATTR_LIFESPAN, &life); printf("  %s lifespan %08lx %s\n", side, st, st ? "" : life.tsExpiry.QuadPart == 0x7fffffffffffffffll ? "forever" : "ends");
    st = QueryContextAttributesA(h, SECPKG_ATTR_FLAGS, &f); printf("  %s flags %08lx\n", side, st);
    st = QueryContextAttributesA(h, SECPKG_ATTR_SIZES, &z); printf("  %s sizes %08lx signature %lu trailer %lu\n", side, st, z.cbMaxSignature, z.cbSecurityTrailer);
    st = QueryContextAttributesA(h, SECPKG_ATTR_NEGOTIATION_INFO, &info); printf("  %s negotiated %08lx %s state %lu\n", side, st, st ? "" : info.PackageInfo->Name, st ? 0 : info.NegotiationState);
    text[0] = 0; st = QuerySecurityContextToken(h, &token); if (!st) { who(token, text); GetTokenInformation(token, TokenType, &type, 4, &len); GetTokenInformation(token, TokenImpersonationLevel, &level, 4, &len); }
    printf("  %s token %08lx %s type %lu level %lu\n", side, st, text, type, level); if (token) CloseHandle(token);
    text[0] = 0; st = ImpersonateSecurityContext(h); if (!st) { if (OpenThreadToken(GetCurrentThread(), TOKEN_QUERY, TRUE, &thread)) { who(thread, text); CloseHandle(thread); } else strcpy(text, "no thread token"); }
    printf("  %s as the client %08lx %s\n", side, st, text);
    st = RevertSecurityContext(h); printf("  %s back %08lx %s\n", side, st, OpenThreadToken(GetCurrentThread(), TOKEN_QUERY, TRUE, &thread) ? "still somebody else" : "myself");
}

static int step_client(int round, char *target, ULONG want, SecBufferDesc *in, SecBufferDesc *out)
{
    ULONG attr; TimeStamp t;
    return InitializeSecurityContextA(&cc, round ? &c : NULL, target, want, 0, SECURITY_NATIVE_DREP, round ? in : NULL, 0, &c, out, &attr, &t);
}

static int step_server(int round, ULONG want, SecBufferDesc *in, SecBufferDesc *out)
{
    ULONG attr; TimeStamp t;
    return AcceptSecurityContext(&sc, round ? &s : NULL, in, (want & ISC_REQ_CONFIDENTIALITY ? ASC_REQ_CONFIDENTIALITY : 0) | (want & ISC_REQ_INTEGRITY ? ASC_REQ_INTEGRITY : 0), SECURITY_NATIVE_DREP, &s, out, &attr, &t);
}

static BOOL put(HANDLE pipe, int status, SecBuffer *b) { DWORD n, head[2] = { status, b->cbBuffer }; return WriteFile(pipe, head, 8, &n, NULL) && (!b->cbBuffer || WriteFile(pipe, b->pvBuffer, b->cbBuffer, &n, NULL)); }
static int get(HANDLE pipe, SecBuffer *b)
{
    DWORD n, head[2], have = 0;
    if (!ReadFile(pipe, head, 8, &n, NULL) || n != 8 || head[1] > 16384) return SEC_E_INTERNAL_ERROR;
    while (have < head[1]) { if (!ReadFile(pipe, (char *)b->pvBuffer + have, head[1] - have, &n, NULL) || !n) return SEC_E_INTERNAL_ERROR; have += n; }
    b->cbBuffer = head[1]; return head[0];
}

static BOOL going(int st) { return st == SEC_E_OK || st == SEC_I_CONTINUE_NEEDED; }

static int client_process(char *package, char *target, ULONG want)   /* the other process: talks over its standard input and output */
{
    char ib[16384], ob[16384]; SecBuffer in = { 0, SECBUFFER_TOKEN, ib }, out = { 0, SECBUFFER_TOKEN, ob }; SecBufferDesc id = { SECBUFFER_VERSION, 1, &in }, od = { SECBUFFER_VERSION, 1, &out }; TimeStamp t; int st, server = SEC_I_CONTINUE_NEEDED, round;
    HANDLE hin = GetStdHandle(STD_INPUT_HANDLE), hout = GetStdHandle(STD_OUTPUT_HANDLE);
    if (AcquireCredentialsHandleA(NULL, package, SECPKG_CRED_OUTBOUND, NULL, NULL, NULL, NULL, &cc, &t)) return 1;
    for (round = 0; round < 6; round++)
    {
        out.cbBuffer = sizeof(ob); st = step_client(round, target, want, &id, &od); if (!going(st)) out.cbBuffer = 0; put(hout, st, &out); if (!going(st)) return 2;
        if (st == SEC_E_OK && server == SEC_E_OK) return 0;
        server = get(hin, &in); if (!going(server)) return 3;
        if (st == SEC_E_OK && server == SEC_E_OK) return 0;
    }
    return 4;
}

static void run(char *package, char *target, ULONG want, BOOL apart)
{
    TimeStamp t; int a, b, round; char cbuf[16384], sbuf[16384]; SecBuffer cb = { 0, SECBUFFER_TOKEN, cbuf }, sb = { 0, SECBUFFER_TOKEN, sbuf }; SecBufferDesc cd = { SECBUFFER_VERSION, 1, &cb }, sd = { SECBUFFER_VERSION, 1, &sb };
    HANDLE to_r = 0, to_w = 0, from_r = 0, from_w = 0; PROCESS_INFORMATION pi = { 0 };

    printf("%s, target %s, flags %lx, %s:\n", package, target ? target : "none", want, apart ? "two processes" : "one process");
    a = AcquireCredentialsHandleA(NULL, package, SECPKG_CRED_OUTBOUND, NULL, NULL, NULL, NULL, &cc, &t); b = AcquireCredentialsHandleA(NULL, package, SECPKG_CRED_INBOUND, NULL, NULL, NULL, NULL, &sc, &t);
    printf("  credentials %08x %08x\n", a, b); if (a || b) return;
    if (apart)
    {
        SECURITY_ATTRIBUTES sa = { sizeof(sa), NULL, TRUE }; STARTUPINFOA si = { sizeof(si) }; char exe[MAX_PATH], line[600];
        CreatePipe(&to_r, &to_w, &sa, 0); CreatePipe(&from_r, &from_w, &sa, 0); SetHandleInformation(to_w, HANDLE_FLAG_INHERIT, 0); SetHandleInformation(from_r, HANDLE_FLAG_INHERIT, 0);
        si.dwFlags = STARTF_USESTDHANDLES; si.hStdInput = to_r; si.hStdOutput = from_w; si.hStdError = GetStdHandle(STD_ERROR_HANDLE);
        GetModuleFileNameA(NULL, exe, MAX_PATH); sprintf(line, "localauth.exe client %s %s %lx", package, target ? target : "-", want);
        if (!CreateProcessA(exe, line, NULL, NULL, TRUE, CREATE_NO_WINDOW, NULL, NULL, &si, &pi)) { printf("  no second process: %lu\n", GetLastError()); return; }
        CloseHandle(to_r); CloseHandle(from_w);
    }
    a = b = SEC_I_CONTINUE_NEEDED;
    for (round = 0; round < 6; round++)
    {
        if (apart) a = get(from_r, &cb); else { cb.cbBuffer = sizeof(cbuf); a = step_client(round, target, want, &sd, &cd); }
        if (!going(a) || (a == SEC_E_OK && b == SEC_E_OK && !cb.cbBuffer)) break;
        if (b != SEC_E_OK) { sb.cbBuffer = sizeof(sbuf); b = step_server(round, want, &cd, &sd); if (!going(b)) sb.cbBuffer = 0; }
        else sb.cbBuffer = 0;
        if (apart) put(to_w, b, &sb);
        if (!going(b) || (a == SEC_E_OK && b == SEC_E_OK)) break;
    }
    printf("  signed in: client %08x server %08x\n", a, b);
    if (a == SEC_E_OK && b == SEC_E_OK)
    {
        about("server", &s); if (!apart) about("client", &c);
        if (!apart && want & ISC_REQ_CONFIDENTIALITY)
        {
            char data[] = "from the client", trailer[256]; SecBuffer m[2] = { { sizeof(data), SECBUFFER_DATA, data }, { 16, SECBUFFER_TOKEN, trailer } }; SecBufferDesc md = { SECBUFFER_VERSION, 2, m }; ULONG q; SECURITY_STATUS st;
            st = EncryptMessage(&c, 0, &md, 0); printf("  encrypt %08lx %s\n", st, memcmp(data, "from the client", 15) ? "changed" : "plain"); st = DecryptMessage(&s, &md, 0, &q); printf("  decrypt %08lx '%s'\n", st, data);
        }
        DeleteSecurityContext(&s); if (!apart) DeleteSecurityContext(&c);
    }
    if (apart) { DWORD code = 99; CloseHandle(to_w); WaitForSingleObject(pi.hProcess, 10000); GetExitCodeProcess(pi.hProcess, &code); printf("  the other process ended with %lu\n", code); CloseHandle(from_r); CloseHandle(pi.hProcess); CloseHandle(pi.hThread); }
}

int main(int argc, char **argv)
{
    HANDLE token; DWORD handles, after; int i; const ULONG safe = ISC_REQ_CONFIDENTIALITY | ISC_REQ_INTEGRITY;
    if (argc > 4 && !strcmp(argv[1], "client")) return client_process(argv[2], strcmp(argv[3], "-") ? argv[3] : NULL, strtoul(argv[4], NULL, 16));
    OpenProcessToken(GetCurrentProcess(), TOKEN_QUERY, &token); who(token, full); CloseHandle(token);
    run("NTLM", NULL, 0, FALSE);
    run("NTLM", NULL, safe | ISC_REQ_REPLAY_DETECT | ISC_REQ_SEQUENCE_DETECT, FALSE);
    run("Negotiate", NULL, safe, FALSE);
    run("Negotiate", "MSOLAPSvc.3/localhost:12345", safe | ISC_REQ_MUTUAL_AUTH, FALSE);
    run("NTLM", NULL, safe, TRUE);
    run("Negotiate", "MSOLAPSvc.3/localhost:12345", safe, TRUE);
    GetProcessHandleCount(GetCurrentProcess(), &handles); fflush(stdout); i = _dup(1); freopen("NUL", "w", stdout); { int n; for (n = 0; n < 20; n++) run("NTLM", NULL, safe, FALSE); } fflush(stdout); _dup2(i, 1);
    GetProcessHandleCount(GetCurrentProcess(), &after); printf("twenty more leave %s handles behind\n", after > handles + 15 ? "many" : "no");
    return 0;
}
