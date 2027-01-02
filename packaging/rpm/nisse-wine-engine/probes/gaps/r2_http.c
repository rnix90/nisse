/* SPDX-License-Identifier: LGPL-2.1-or-later */
/*
 * r2_http: answers of the httpapi and rtutils functions of lane 20.
 * Every output line starts with the name of the function it is about.
 */

#include <winsock2.h>
#include <windows.h>
#include <http.h>
#include <rtutils.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* Port per process, so two runs of the test at once do not clash. */
static USHORT g_port;
#define TRACE_NAME L"r2_http_test"
#define TRACE_STR_LEN 12  /* length of "r2_http test" */

typedef ULONG (WINAPI *fn_HttpInitialize)(HTTPAPI_VERSION, ULONG, PVOID);
typedef ULONG (WINAPI *fn_HttpTerminate)(ULONG, PVOID);
typedef ULONG (WINAPI *fn_HttpCreateServerSession)(HTTPAPI_VERSION, PHTTP_SERVER_SESSION_ID, ULONG);
typedef ULONG (WINAPI *fn_HttpCloseServerSession)(HTTP_SERVER_SESSION_ID);
typedef ULONG (WINAPI *fn_HttpCreateUrlGroup)(HTTP_SERVER_SESSION_ID, PHTTP_URL_GROUP_ID, ULONG);
typedef ULONG (WINAPI *fn_HttpCloseUrlGroup)(HTTP_URL_GROUP_ID);
typedef ULONG (WINAPI *fn_HttpAddUrlToUrlGroup)(HTTP_URL_GROUP_ID, PCWSTR, HTTP_URL_CONTEXT, ULONG);
typedef ULONG (WINAPI *fn_HttpSetUrlGroupProperty)(HTTP_URL_GROUP_ID, HTTP_SERVER_PROPERTY, PVOID, ULONG);
typedef ULONG (WINAPI *fn_HttpCreateRequestQueue)(HTTPAPI_VERSION, PCWSTR, PSECURITY_ATTRIBUTES, ULONG, PHANDLE);
typedef ULONG (WINAPI *fn_HttpCloseRequestQueue)(HANDLE);
typedef ULONG (WINAPI *fn_HttpReceiveHttpRequest)(HANDLE, HTTP_REQUEST_ID, ULONG, PHTTP_REQUEST, ULONG, PULONG, LPOVERLAPPED);
typedef ULONG (WINAPI *fn_HttpShutdownRequestQueue)(HANDLE);
typedef ULONG (WINAPI *fn_HttpCancelHttpRequest)(HANDLE, HTTP_REQUEST_ID, LPOVERLAPPED);
typedef ULONG (WINAPI *fn_HttpQueryRequestQueueProperty)(HANDLE, HTTP_SERVER_PROPERTY, PVOID, ULONG, ULONG, PULONG, PVOID);
typedef ULONG (WINAPI *fn_HttpQueryServerSessionProperty)(HTTP_SERVER_SESSION_ID, HTTP_SERVER_PROPERTY, PVOID, ULONG, PULONG);
typedef ULONG (WINAPI *fn_HttpQueryUrlGroupProperty)(HTTP_URL_GROUP_ID, HTTP_SERVER_PROPERTY, PVOID, ULONG, PULONG);
typedef DWORD (WINAPI *fn_TracePutsExA)(DWORD, DWORD, LPCSTR);
typedef DWORD (WINAPI *fn_TracePutsExW)(DWORD, DWORD, LPCWSTR);
typedef DWORD (WINAPI *fn_TraceDeregisterW)(DWORD);
typedef DWORD (WINAPI *fn_TraceRegisterExW)(LPCWSTR, DWORD);

static fn_HttpInitialize pHttpInitialize;
static fn_HttpTerminate pHttpTerminate;
static fn_HttpCreateServerSession pHttpCreateServerSession;
static fn_HttpCloseServerSession pHttpCloseServerSession;
static fn_HttpCreateUrlGroup pHttpCreateUrlGroup;
static fn_HttpCloseUrlGroup pHttpCloseUrlGroup;
static fn_HttpAddUrlToUrlGroup pHttpAddUrlToUrlGroup;
static fn_HttpSetUrlGroupProperty pHttpSetUrlGroupProperty;
static fn_HttpCreateRequestQueue pHttpCreateRequestQueue;
static fn_HttpCloseRequestQueue pHttpCloseRequestQueue;
static fn_HttpReceiveHttpRequest pHttpReceiveHttpRequest;
static fn_HttpShutdownRequestQueue pHttpShutdownRequestQueue;
static fn_HttpCancelHttpRequest pHttpCancelHttpRequest;
static fn_HttpQueryRequestQueueProperty pHttpQueryRequestQueueProperty;
static fn_HttpQueryServerSessionProperty pHttpQueryServerSessionProperty;
static fn_HttpQueryUrlGroupProperty pHttpQueryUrlGroupProperty;
static fn_TracePutsExA pTracePutsExA;
static fn_TracePutsExW pTracePutsExW;
static fn_TraceDeregisterW pTraceDeregisterW;
static fn_TraceRegisterExW pTraceRegisterExW;

/* Name of a Windows error code; other values print as a number. */
static const char *code_name(ULONG c)
{
    static char other[32];

    switch (c) {
    case 0: return "NO_ERROR";
    case 5: return "ERROR_ACCESS_DENIED";
    case 6: return "ERROR_INVALID_HANDLE";
    case 50: return "ERROR_NOT_SUPPORTED";
    case 183: return "ERROR_ALREADY_EXISTS";
    case 87: return "ERROR_INVALID_PARAMETER";
    case 120: return "ERROR_CALL_NOT_IMPLEMENTED";
    case 234: return "ERROR_MORE_DATA";
    case 998: return "ERROR_NOACCESS";
    case 995: return "ERROR_OPERATION_ABORTED";
    case 1168: return "ERROR_NOT_FOUND";
    case 1229: return "ERROR_CONNECTION_INVALID";
    case 0xFFFFFFFF: return "INVALID_TRACEID";
    }
    sprintf(other, "code %lu", (unsigned long)c);
    return other;
}

static void line(const char *fn, const char *what, ULONG code)
{
    printf("%s: %s: %s\n", fn, what, code_name(code));
}

/* Resolve one function; print a line when it is missing. */
#define LOADFN(mod, var, name) \
    do { \
        *(FARPROC *)&(var) = GetProcAddress((mod), (name)); \
        if (!(var)) printf("%s: missing\n", (name)); \
    } while (0)

static DWORD WINAPI client_main(LPVOID unused)
{
    static const char req[] = "GET / HTTP/1.1\r\nHost: localhost\r\nConnection: close\r\n\r\n";
    struct sockaddr_in addr;
    char buf[512];
    DWORD timeout = 3000;
    SOCKET s;

    (void)unused;
    s = socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
    if (s == INVALID_SOCKET) return 1;
    memset(&addr, 0, sizeof addr);
    addr.sin_family = AF_INET;
    addr.sin_port = htons(g_port);
    addr.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
    setsockopt(s, SOL_SOCKET, SO_RCVTIMEO, (const char *)&timeout, sizeof timeout);
    if (connect(s, (struct sockaddr *)&addr, sizeof addr) == 0) {
        send(s, req, (int)sizeof req - 1, 0);
        while (recv(s, buf, sizeof buf, 0) > 0) { }
    }
    closesocket(s);
    return 0;
}

static HANDLE g_q2;
static ULONG g_recv_result;

/* Blocks in a receive on g_q2 until the queue is shut down. */
static DWORD WINAPI recv_main(LPVOID unused)
{
    unsigned char *buf = calloc(1, 16384);
    ULONG got = 0;

    (void)unused;
    g_recv_result = pHttpReceiveHttpRequest(g_q2, HTTP_NULL_ID, 0, (PHTTP_REQUEST)buf, 16384, &got, NULL);
    free(buf);
    return 0;
}

/* Call one of the three property queries: 0 = request queue, 1 = server session, 2 = URL group. */
static ULONG query_prop(int kind, ULONGLONG id, HANDLE h, ULONG prop, PVOID buf, ULONG len, PULONG rl)
{
    switch (kind) {
    case 0:
        return pHttpQueryRequestQueueProperty(h, (HTTP_SERVER_PROPERTY)prop, buf, len, 0, rl, NULL);
    case 1:
        return pHttpQueryServerSessionProperty((HTTP_SERVER_SESSION_ID)id, (HTTP_SERVER_PROPERTY)prop, buf, len, rl);
    default:
        return pHttpQueryUrlGroupProperty((HTTP_URL_GROUP_ID)id, (HTTP_SERVER_PROPERTY)prop, buf, len, rl);
    }
}

static const char *prop_fns[] = {
    "HttpQueryRequestQueueProperty",
    "HttpQueryServerSessionProperty",
    "HttpQueryUrlGroupProperty"
};

/* Valid handle or ID: every property 0 to 15, the QoS types, and the size rules. */
static void prop_valid_tests(int kind, ULONGLONG id, HANDLE h)
{
    const char *fn = prop_fns[kind];
    unsigned char buf[256];
    unsigned char qbuf[64];
    ULONG prop, t, r, rl = 0, st, need_prop, want;
    char what[80];

    for (prop = 0; prop <= 15; prop++) {
        memset(buf, 0, sizeof buf);
        rl = 0;
        if (prop == HttpServerQosProperty && kind != 0) {
            for (t = 0; t <= 15; t++) {
                HTTP_QOS_SETTING_INFO qi;

                memset(qbuf, 0, sizeof qbuf);
                memset(&qi, 0, sizeof qi);
                qi.QosType = (HTTP_QOS_SETTING_TYPE)t;
                qi.QosSetting = qbuf;
                r = query_prop(kind, id, h, prop, &qi, sizeof qi, &rl);
                if (r) {
                    sprintf(what, "property %lu, QosType %lu", (unsigned long)prop, (unsigned long)t);
                    line(fn, what, r);
                }
            }
            continue;
        }
        r = query_prop(kind, id, h, prop, buf, sizeof buf, &rl);
        sprintf(what, "property %lu", (unsigned long)prop);
        if (r) {
            line(fn, what, r);
            continue;
        }
        memcpy(&st, buf, sizeof st);
        if (prop == HttpServerStateProperty)
            printf("%s: %s: %s\n", fn, what,
                st == HttpEnabledStateActive ? "state active" :
                st == HttpEnabledStateInactive ? "state inactive" : "state other");
        if (kind == 0 && prop == HttpServer503VerbosityProperty)
            printf("%s: %s: 503 verbosity %s\n", fn, what,
                st == Http503ResponseVerbosityBasic ? "basic" :
                st == Http503ResponseVerbosityLimited ? "limited" :
                st == Http503ResponseVerbosityFull ? "full" : "other");
        if (kind == 0 && prop == HttpServerQueueLengthProperty)
            printf("%s: %s: length %s\n", fn, what, st ? "is nonzero" : "is zero");
    }

    /* Buffer one byte short for the property's structure. */
    need_prop = kind == 0 ? HttpServerQueueLengthProperty : HttpServerTimeoutsProperty;
    want = kind == 0 ? (ULONG)sizeof(ULONG) : (ULONG)sizeof(HTTP_TIMEOUT_LIMIT_INFO);
    memset(buf, 0xAA, sizeof buf);
    rl = 0;
    r = query_prop(kind, id, h, need_prop, buf, 1, &rl);
    printf("%s: property %lu, buffer of 1 byte: %s, required size %s, buffer %s\n", fn,
        (unsigned long)need_prop, code_name(r),
        rl == want ? "is the structure size" : "is not the structure size",
        buf[0] == 0xAA ? "untouched" : "changed");

    memset(buf, 0, sizeof buf);
    r = query_prop(kind, id, h, HttpServerStateProperty, NULL, sizeof buf, &rl);
    line(fn, "property 5, NULL buffer", r);
    r = query_prop(kind, id, h, HttpServerStateProperty, buf, 0, &rl);
    line(fn, "property 5, buffer length 0", r);
    r = query_prop(kind, id, h, HttpServerStateProperty, buf, sizeof buf, NULL);
    line(fn, "property 5, no ReturnLength", r);
    r = query_prop(kind, id, h, 0xFFFF, buf, sizeof buf, &rl);
    line(fn, "property 65535", r);

    if (kind == 0) {
        r = pHttpQueryRequestQueueProperty(h, HttpServerStateProperty, buf, sizeof buf, 1, &rl, NULL);
        line(fn, "property 5, Reserved1 is 1", r);
        r = pHttpQueryRequestQueueProperty(h, HttpServerStateProperty, buf, sizeof buf, 0, &rl, buf);
        line(fn, "property 5, Reserved2 not NULL", r);
    }
}

/* Handles and IDs that are not valid. */
static void prop_invalid_tests(int kind)
{
    const char *fn = prop_fns[kind];
    unsigned char buf[256];
    ULONG rl = 0, r;

    memset(buf, 0, sizeof buf);
    if (kind == 0) {
        r = query_prop(0, 0, NULL, HttpServerStateProperty, buf, sizeof buf, &rl);
        line(fn, "NULL queue handle", r);
        r = query_prop(0, 0, (HANDLE)(ULONG_PTR)0x1234, HttpServerStateProperty, buf, sizeof buf, &rl);
        line(fn, "invalid queue handle 0x1234", r);
    } else {
        r = query_prop(kind, 0, NULL, HttpServerStateProperty, buf, sizeof buf, &rl);
        line(fn, "ID 0", r);
        r = query_prop(kind, 0x12345, NULL, HttpServerStateProperty, buf, sizeof buf, &rl);
        line(fn, "ID 0x12345", r);
    }
}

static void run_httpapi(void)
{
    HTTPAPI_VERSION ver = HTTPAPI_VERSION_2;
    const char *step = "none";
    HTTP_SERVER_SESSION_ID sess = 0;
    HTTP_URL_GROUP_ID grp = 0;
    HANDLE q = NULL, q2 = NULL, client;
    HTTP_REQUEST_ID req_id;
    ULONG r, setup = 0, got = 0;
    int inited = 0;
    unsigned char *rb;

    /* Invalid arguments need no server. */
    if (pHttpShutdownRequestQueue) {
        line("HttpShutdownRequestQueue", "NULL handle", pHttpShutdownRequestQueue(NULL));
        line("HttpShutdownRequestQueue", "invalid handle 0x1234",
            pHttpShutdownRequestQueue((HANDLE)(ULONG_PTR)0x1234));
    }
    if (pHttpCancelHttpRequest) {
        line("HttpCancelHttpRequest", "NULL queue, request ID 1", pHttpCancelHttpRequest(NULL, 1, NULL));
        line("HttpCancelHttpRequest", "invalid queue 0x1234, request ID 1",
            pHttpCancelHttpRequest((HANDLE)(ULONG_PTR)0x1234, 1, NULL));
    }

    /* Server on http://localhost:TEST_PORT/ bound to a request queue. */
    if (pHttpInitialize && pHttpCreateServerSession && pHttpCreateUrlGroup && pHttpCreateRequestQueue &&
        pHttpAddUrlToUrlGroup && pHttpSetUrlGroupProperty && pHttpReceiveHttpRequest) {
        step = "HttpInitialize";
        r = pHttpInitialize(ver, HTTP_INITIALIZE_SERVER, NULL);
        if (r == 0) {
            inited = 1;
            step = "HttpCreateServerSession";
            r = pHttpCreateServerSession(ver, &sess, 0);
        }
        if (r == 0) {
            step = "HttpCreateUrlGroup";
            r = pHttpCreateUrlGroup(sess, &grp, 0);
        }
        if (r == 0) {
            step = "HttpCreateRequestQueue";
            r = pHttpCreateRequestQueue(ver, NULL, NULL, 0, &q);
        }
        if (r == 0) {
            WCHAR url[64];

            step = "HttpAddUrlToUrlGroup";
            wsprintfW(url, L"http://localhost:%u/", (unsigned int)g_port);
            r = pHttpAddUrlToUrlGroup(grp, url, 0, 0);
        }
        if (r == 0) {
            HTTP_BINDING_INFO bi;

            step = "HttpSetUrlGroupProperty";
            memset(&bi, 0, sizeof bi);
            bi.Flags.Present = 1;
            bi.RequestQueueHandle = q;
            r = pHttpSetUrlGroupProperty(grp, HttpServerBindingProperty, &bi, sizeof bi);
        }
        setup = r;
        if (setup) printf("HttpCancelHttpRequest: setup step %s failed\n", step);
    } else {
        setup = ERROR_CALL_NOT_IMPLEMENTED;
    }

    if (setup == 0) {
        if (pHttpCancelHttpRequest && pHttpReceiveHttpRequest) {
            rb = calloc(1, 16384);
            client = CreateThread(NULL, 0, client_main, NULL, 0, NULL);
            r = pHttpReceiveHttpRequest(q, HTTP_NULL_ID, 0, (PHTTP_REQUEST)rb, 16384, &got, NULL);
            if (r == 0) {
                req_id = ((PHTTP_REQUEST)rb)->RequestId;
                line("HttpCancelHttpRequest", "NULL queue, valid request ID", pHttpCancelHttpRequest(NULL, req_id, NULL));
                line("HttpCancelHttpRequest", "valid queue, request ID 0",
                    pHttpCancelHttpRequest(q, HTTP_NULL_ID, NULL));
                line("HttpCancelHttpRequest", "valid queue, unknown request ID",
                    pHttpCancelHttpRequest(q, req_id + 1000, NULL));
                line("HttpCancelHttpRequest", "valid queue, valid request ID",
                    pHttpCancelHttpRequest(q, req_id, NULL));
            } else {
                line("HttpCancelHttpRequest", "no request received", r);
            }
            WaitForSingleObject(client, 5000);
            CloseHandle(client);
            free(rb);
        }

        /* A receive pending on a queue that is then shut down. */
        if (pHttpShutdownRequestQueue && pHttpCreateRequestQueue) {
            HANDLE t;

            r = pHttpCreateRequestQueue(ver, NULL, NULL, 0, &q2);
            if (r == 0) {
                g_q2 = q2;
                t = CreateThread(NULL, 0, recv_main, NULL, 0, NULL);
                Sleep(300);
                line("HttpShutdownRequestQueue", "valid queue with a pending receive",
                    pHttpShutdownRequestQueue(q2));
                WaitForSingleObject(t, 5000);
                CloseHandle(t);
                printf("HttpShutdownRequestQueue: pending receive returns %s\n", code_name(g_recv_result));
                line("HttpShutdownRequestQueue", "valid queue, second call", pHttpShutdownRequestQueue(q2));
            } else {
                line("HttpShutdownRequestQueue", "queue for the pending receive", r);
            }
        }

        if (pHttpQueryRequestQueueProperty) prop_valid_tests(0, 0, q);
        if (pHttpQueryServerSessionProperty) prop_valid_tests(1, sess, NULL);
        if (pHttpQueryUrlGroupProperty) prop_valid_tests(2, grp, NULL);
    } else {
        printf("HttpCancelHttpRequest: valid queue tests skipped, server setup failed: %s\n", code_name(setup));
        printf("HttpShutdownRequestQueue: valid queue tests skipped, server setup failed: %s\n", code_name(setup));
        printf("HttpQueryRequestQueueProperty: valid queue tests skipped, server setup failed: %s\n", code_name(setup));
        printf("HttpQueryServerSessionProperty: valid session tests skipped, server setup failed: %s\n", code_name(setup));
        printf("HttpQueryUrlGroupProperty: valid group tests skipped, server setup failed: %s\n", code_name(setup));
    }

    if (pHttpQueryRequestQueueProperty) prop_invalid_tests(0);
    if (pHttpQueryServerSessionProperty) prop_invalid_tests(1);
    if (pHttpQueryUrlGroupProperty) prop_invalid_tests(2);

    if (q2 && pHttpCloseRequestQueue) pHttpCloseRequestQueue(q2);
    if (grp && pHttpCloseUrlGroup) pHttpCloseUrlGroup(grp);
    if (sess && pHttpCloseServerSession) pHttpCloseServerSession(sess);
    if (q && pHttpCloseRequestQueue) pHttpCloseRequestQueue(q);
    if (inited && pHttpTerminate) pHttpTerminate(HTTP_INITIALIZE_SERVER, NULL);
}

static DWORD puts_call(int wide, DWORD id, DWORD flags, int empty)
{
    if (wide)
        return pTracePutsExW(id, flags, empty ? L"" : L"r2_http test");
    return pTracePutsExA(id, flags, empty ? "" : "r2_http test");
}

static const char *class_names[] = { "zero", "the string length", "another count" };

static int puts_class(DWORD ret, int empty)
{
    if (ret == 0) return 0;
    if (ret == (empty ? 0 : TRACE_STR_LEN)) return 1;
    return 2;
}

static void puts_line(const char *fn, const char *what, int wide, DWORD id, DWORD flags, int empty)
{
    DWORD ret, gle;

    SetLastError(0xdeadbeef);
    ret = puts_call(wide, id, flags, empty);
    gle = GetLastError();
    printf("%s: %s: returns %s, GetLastError %lu\n", fn, what,
        class_names[puts_class(ret, empty)], (unsigned long)gle);
}

/* Every low 16-bit flag value (TRACE_USE_MASK always set), then every high 16-bit value. */
static void puts_loops(int wide, DWORD id0)
{
    const char *fn = wide ? "TracePutsExW" : "TracePutsExA";
    DWORD f, base;

    puts_line(fn, "invalid ID 0xFFFFFFFF, TRACE_USE_MASK", wide, INVALID_TRACEID, 2, 0);
    puts_line(fn, "ID 0, TRACE_USE_MASK", wide, 0, 2, 0);
    puts_line(fn, "valid ID, TRACE_USE_MASK", wide, id0, 2, 0);
    puts_line(fn, "valid ID, TRACE_NO_STDINFO and TRACE_USE_MASK", wide, id0, 3, 0);
    puts_line(fn, "valid ID, empty string, TRACE_USE_MASK", wide, id0, 2, 1);

    base = (DWORD)puts_class(puts_call(wide, id0, 2, 0), 0);
    for (f = 0; f <= 0xFFFF; f++) {
        int c = puts_class(puts_call(wide, id0, f | 2, 0), 0);

        if (c != base)
            printf("%s: flags 0x%lx: returns %s\n", fn, (unsigned long)(f | 2), class_names[c]);
    }
    for (f = 1; f <= 0xFFFF; f++) {
        DWORD flags = 2 | (f << 16);
        int c = puts_class(puts_call(wide, id0, flags, 0), 0);

        if (c != base)
            printf("%s: flags 0x%lx: returns %s\n", fn, (unsigned long)flags, class_names[c]);
    }
}

/* Registers with one flag value and frees the ID again when it is valid. */
static void register_probe(DWORD flags, DWORD *tried, DWORD *bad)
{
    DWORD id;

    (*tried)++;
    SetLastError(0xdeadbeef);
    id = pTraceRegisterExW(TRACE_NAME, flags);
    if (id == INVALID_TRACEID) {
        (*bad)++;
        printf("TraceRegisterExW: flags 0x%lx: INVALID_TRACEID, GetLastError %lu\n",
            (unsigned long)flags, (unsigned long)GetLastError());
    } else if (pTraceDeregisterW) {
        pTraceDeregisterW(id);
    }
}

static void deregister_line(const char *what, DWORD id)
{
    DWORD ret, gle;

    SetLastError(0xdeadbeef);
    ret = pTraceDeregisterW(id);
    gle = GetLastError();
    printf("TraceDeregisterW: %s: returns %s, GetLastError %lu\n", what,
        code_name(ret), (unsigned long)gle);
}

static void run_trace(void)
{
    DWORD id0, id, i, tried = 0, bad = 0;
    static const DWORD high[] = { 0x10000, 0x80000000, 0xFFFFFFFE };

    if (pTraceRegisterExW) {
        /* Odd values set TRACE_USE_FILE, which would make a log file: skipped. */
        for (i = 0; i <= 0xFFFF; i += 2)
            register_probe(i, &tried, &bad);
        for (i = 0; i < 3; i++)
            register_probe(high[i], &tried, &bad);
        printf("TraceRegisterExW: flag values tried %lu, INVALID_TRACEID for %lu\n",
            (unsigned long)tried, (unsigned long)bad);

        SetLastError(0xdeadbeef);
        id = pTraceRegisterExW(L"", 0);
        if (id == INVALID_TRACEID) {
            printf("TraceRegisterExW: empty name, flags 0: INVALID_TRACEID, GetLastError %lu\n",
                (unsigned long)GetLastError());
        } else {
            printf("TraceRegisterExW: empty name, flags 0: valid ID\n");
            if (pTraceDeregisterW)
                pTraceDeregisterW(id);
        }

        id0 = pTraceRegisterExW(TRACE_NAME, 0);
        if (id0 == INVALID_TRACEID)
            printf("TraceRegisterExW: name for the TracePuts tests, flags 0: INVALID_TRACEID\n");
    } else {
        id0 = INVALID_TRACEID;
    }

    if (pTracePutsExA) puts_loops(0, id0);
    if (pTracePutsExW) puts_loops(1, id0);

    if (pTraceDeregisterW) {
        deregister_line("invalid ID 0xFFFFFFFF", INVALID_TRACEID);
        deregister_line("ID 0", 0);
        deregister_line("ID 0x12345", 0x12345);
        if (id0 != INVALID_TRACEID)
            deregister_line("valid ID", id0);
    }

    /* Remove the registry key that a flags-0 registration creates. */
    RegDeleteTreeW(HKEY_LOCAL_MACHINE, L"SOFTWARE\\Microsoft\\Tracing\\r2_http_test");
}

int main(void)
{
    WSADATA wsa;
    HMODULE hHttp = LoadLibraryA("httpapi.dll");
    HMODULE hRt = LoadLibraryA("rtutils.dll");

    if (!hHttp) printf("httpapi.dll: not loadable\n");
    if (!hRt) printf("rtutils.dll: not loadable\n");

    LOADFN(hHttp, pHttpInitialize, "HttpInitialize");
    LOADFN(hHttp, pHttpTerminate, "HttpTerminate");
    LOADFN(hHttp, pHttpCreateServerSession, "HttpCreateServerSession");
    LOADFN(hHttp, pHttpCloseServerSession, "HttpCloseServerSession");
    LOADFN(hHttp, pHttpCreateUrlGroup, "HttpCreateUrlGroup");
    LOADFN(hHttp, pHttpCloseUrlGroup, "HttpCloseUrlGroup");
    LOADFN(hHttp, pHttpAddUrlToUrlGroup, "HttpAddUrlToUrlGroup");
    LOADFN(hHttp, pHttpSetUrlGroupProperty, "HttpSetUrlGroupProperty");
    LOADFN(hHttp, pHttpCreateRequestQueue, "HttpCreateRequestQueue");
    LOADFN(hHttp, pHttpCloseRequestQueue, "HttpCloseRequestQueue");
    LOADFN(hHttp, pHttpReceiveHttpRequest, "HttpReceiveHttpRequest");
    LOADFN(hHttp, pHttpShutdownRequestQueue, "HttpShutdownRequestQueue");
    LOADFN(hHttp, pHttpCancelHttpRequest, "HttpCancelHttpRequest");
    LOADFN(hHttp, pHttpQueryRequestQueueProperty, "HttpQueryRequestQueueProperty");
    LOADFN(hHttp, pHttpQueryServerSessionProperty, "HttpQueryServerSessionProperty");
    LOADFN(hHttp, pHttpQueryUrlGroupProperty, "HttpQueryUrlGroupProperty");
    LOADFN(hRt, pTracePutsExA, "TracePutsExA");
    LOADFN(hRt, pTracePutsExW, "TracePutsExW");
    LOADFN(hRt, pTraceDeregisterW, "TraceDeregisterW");
    LOADFN(hRt, pTraceRegisterExW, "TraceRegisterExW");

    g_port = (USHORT)(40000 + GetCurrentProcessId() % 20000);
    WSAStartup(MAKEWORD(2, 2), &wsa);
    run_httpapi();
    run_trace();
    WSACleanup();
    return 0;
}
