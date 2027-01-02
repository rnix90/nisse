/* SPDX-License-Identifier: LGPL-2.1-or-later */
/* Short-buffer results of CoInternetParseIUri (PARSE_CANONICALIZE and a few others)
 * for several URL_* flag sets, with one-character buffers and with a zero-length buffer. */
#include <stdio.h>
#include <windows.h>
#include <ole2.h>
#include <urlmon.h>
#include <shlwapi.h>

struct flag_case {
    const char *name;
    DWORD flags;
};

static const struct flag_case flag_cases[] = {
    {"0", 0},
    {"URL_ESCAPE_UNSAFE", URL_ESCAPE_UNSAFE},
    {"URL_UNESCAPE", URL_UNESCAPE},
    {"URL_UNESCAPE|URL_ESCAPE_UNSAFE", URL_UNESCAPE | URL_ESCAPE_UNSAFE},
    {"URL_UNESCAPE|URL_ESCAPE_SPACES_ONLY", URL_UNESCAPE | URL_ESCAPE_SPACES_ONLY},
    {"URL_UNESCAPE|URL_ESCAPE_PERCENT", URL_UNESCAPE | URL_ESCAPE_PERCENT},
    {"URL_UNESCAPE|URL_ESCAPE_SEGMENT_ONLY", URL_UNESCAPE | URL_ESCAPE_SEGMENT_ONLY},
    {"URL_UNESCAPE|URL_ESCAPE_AS_UTF8", URL_UNESCAPE | URL_ESCAPE_AS_UTF8},
    {"URL_UNESCAPE|URL_ESCAPE_ASCII_URI_COMPONENT", URL_UNESCAPE | URL_ESCAPE_ASCII_URI_COMPONENT},
    {"URL_UNESCAPE|URL_DONT_SIMPLIFY", URL_UNESCAPE | URL_DONT_SIMPLIFY},
    {"URL_UNESCAPE|URL_DONT_ESCAPE_EXTRA_INFO", URL_UNESCAPE | URL_DONT_ESCAPE_EXTRA_INFO},
    {"URL_UNESCAPE|URL_UNESCAPE_HIGH_ANSI_ONLY", URL_UNESCAPE | URL_UNESCAPE_HIGH_ANSI_ONLY},
    {"URL_UNESCAPE|URL_UNESCAPE_INPLACE", URL_UNESCAPE | URL_UNESCAPE_INPLACE},
};

struct uri_case {
    const char *name;
    const WCHAR *uri;
};

static const struct uri_case uri_cases[] = {
    {"http escaped", L"http://google.com/%30%23%3F"},
    {"zip escaped", L"zip://google.com/%30%23%3F"},
    {"zip plain", L"zip://google.com/plain"},
};

static void run_case(const char *label, IUri *uri, PARSEACTION action, DWORD flags, DWORD cch)
{
    WCHAR buf[1] = {0x5a};
    DWORD len = 0xffffffff;
    HRESULT hr;

    hr = CoInternetParseIUri(uri, action, flags, buf, cch, &len, 0);
    printf("CoInternetParseIUri: %s hr=0x%08lx len=%lu first=%d\n",
           label, (unsigned long)hr, (unsigned long)len, (int)buf[0]);
}

int main(void)
{
    size_t i, j;
    char label[256];

    setvbuf(stdout, NULL, _IONBF, 0);
    CoInitialize(NULL);

    for (i = 0; i < sizeof(uri_cases) / sizeof(uri_cases[0]); i++) {
        IUri *uri = NULL;
        HRESULT hr = CreateUri(uri_cases[i].uri, 0, 0, &uri);

        if (FAILED(hr)) {
            printf("CoInternetParseIUri: %s CreateUri failed hr=0x%08lx\n",
                   uri_cases[i].name, (unsigned long)hr);
            continue;
        }

        for (j = 0; j < sizeof(flag_cases) / sizeof(flag_cases[0]); j++) {
            snprintf(label, sizeof(label), "%s canonicalize cch=1 flags=%s",
                     uri_cases[i].name, flag_cases[j].name);
            run_case(label, uri, PARSE_CANONICALIZE, flag_cases[j].flags, 1);
        }

        snprintf(label, sizeof(label), "%s canonicalize cch=0 flags=URL_UNESCAPE", uri_cases[i].name);
        run_case(label, uri, PARSE_CANONICALIZE, URL_UNESCAPE, 0);

        snprintf(label, sizeof(label), "%s schema cch=1 flags=URL_UNESCAPE", uri_cases[i].name);
        run_case(label, uri, PARSE_SCHEMA, URL_UNESCAPE, 1);

        snprintf(label, sizeof(label), "%s domain cch=1 flags=URL_UNESCAPE", uri_cases[i].name);
        run_case(label, uri, PARSE_DOMAIN, URL_UNESCAPE, 1);

        uri->lpVtbl->Release(uri);
    }

    CoUninitialize();
    return 0;
}
