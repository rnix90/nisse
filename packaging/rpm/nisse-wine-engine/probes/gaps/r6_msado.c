/* SPDX-License-Identifier: LGPL-2.1-or-later */

/*
 * Rules of msado15 measured on Windows, through IDispatch (ADODB.* ProgIDs):
 *   1. Stream.Position beyond the end of the stream
 *   2. Recordset.Filter on closed and open in-memory recordsets
 *   3. Connection.ConnectionString and Provider, and Open
 * The code of a failed call is EXCEPINFO.scode when Invoke returns DISP_E_EXCEPTION.
 */

#include <stdio.h>
#include <string.h>
#define COBJMACROS
#include <windows.h>
#include <initguid.h>
#include <ole2.h>
#include <oleauto.h>

#define adModeUnknown 0
#define adModeRead 1
#define adModeReadWrite 3
#define adTypeBinary 1
#define adTypeText 2
#define adOpenStreamUnspecified (-1)
#define adWriteChar 0
#define adReadAll (-1)
#define adInteger 3
#define adFldUnspecified (-1)
#define adConnectUnspecified (-1)
#define adCmdUnspecified (-1)
#define adOpenStatic 3
#define adLockBatchOptimistic 4

enum var_kind
{
    K_EMPTY, K_TEXT, K_TEXT_NULL, K_I4_0, K_I4_1, K_I2_0, K_NULL, K_ERROR
};

static VARIANT missing_arg(void)
{
    VARIANT v;
    VariantInit(&v);
    V_VT(&v) = VT_ERROR;
    V_ERROR(&v) = DISP_E_PARAMNOTFOUND;
    return v;
}

static VARIANT vlong(LONG value)
{
    VARIANT v;
    VariantInit(&v);
    V_VT(&v) = VT_I4;
    V_I4(&v) = value;
    return v;
}

static VARIANT vbstr(const WCHAR *text)
{
    VARIANT v;
    VariantInit(&v);
    V_VT(&v) = VT_BSTR;
    V_BSTR(&v) = text ? SysAllocString(text) : NULL;
    return v;
}

static VARIANT make_var(enum var_kind kind, const WCHAR *text)
{
    VARIANT v;
    VariantInit(&v);
    switch (kind)
    {
    case K_TEXT:      v = vbstr(text); break;
    case K_TEXT_NULL: v = vbstr(NULL); break;
    case K_I4_0:      v = vlong(0); break;
    case K_I4_1:      v = vlong(1); break;
    case K_I2_0:      V_VT(&v) = VT_I2; V_I2(&v) = 0; break;
    case K_NULL:      V_VT(&v) = VT_NULL; break;
    case K_ERROR:     v = missing_arg(); break;
    default:          break;
    }
    return v;
}

static VARIANT bytes_var(const char *text)
{
    VARIANT v;
    SAFEARRAY *sa;
    void *data = NULL;
    LONG len = (LONG)strlen(text);

    VariantInit(&v);
    sa = SafeArrayCreateVector(VT_UI1, 0, len);
    if (!sa) return v;
    SafeArrayAccessData(sa, &data);
    memcpy(data, text, len);
    SafeArrayUnaccessData(sa);
    V_VT(&v) = VT_ARRAY | VT_UI1;
    V_ARRAY(&v) = sa;
    return v;
}

static void show_var(VARIANT *v)
{
    switch (V_VT(v))
    {
    case VT_EMPTY: printf("empty"); break;
    case VT_NULL:  printf("null"); break;
    case VT_I2:    printf("I2:%d", (int)V_I2(v)); break;
    case VT_I4:    printf("%ld", (long)V_I4(v)); break;
    case VT_BSTR:
        if (!V_BSTR(v)) printf("NULL");
        else printf("\"%ls\"", V_BSTR(v));
        break;
    default:       printf("VT:%u", (unsigned int)V_VT(v)); break;
    }
}

/* Prints an output only when the call that made it succeeded */
static void show_ok(HRESULT hr, VARIANT *v)
{
    if (SUCCEEDED(hr)) show_var(v);
    else printf("-");
}

/* Invokes a member; the result is the error code of the object when it raised one */
static HRESULT invoke_raw(IDispatch *d, const WCHAR *name, WORD flags, VARIANT *args, UINT nargs,
                          VARIANT *res)
{
    DISPID id = 0, put_id = DISPID_PROPERTYPUT;
    DISPPARAMS dp;
    EXCEPINFO ei;
    UINT argerr = 0, i;
    LPOLESTR n = (LPOLESTR)name;
    VARIANT rev[8];
    HRESULT hr;

    hr = IDispatch_GetIDsOfNames(d, &IID_NULL, &n, 1, LOCALE_USER_DEFAULT, &id);
    if (FAILED(hr)) return hr;
    /* IDispatch takes the arguments in reverse order */
    for (i = 0; i < nargs && i < 8; i++) rev[i] = args[nargs - 1 - i];
    memset(&dp, 0, sizeof(dp));
    memset(&ei, 0, sizeof(ei));
    dp.rgvarg = rev;
    dp.cArgs = nargs;
    if (flags & DISPATCH_PROPERTYPUT)
    {
        dp.rgdispidNamedArgs = &put_id;
        dp.cNamedArgs = 1;
    }
    hr = IDispatch_Invoke(d, id, &IID_NULL, LOCALE_USER_DEFAULT, flags, &dp, res, &ei, &argerr);
    if (hr == DISP_E_EXCEPTION && ei.scode) hr = ei.scode;
    SysFreeString(ei.bstrSource);
    SysFreeString(ei.bstrDescription);
    SysFreeString(ei.bstrHelpFile);
    return hr;
}

static HRESULT get_prop(IDispatch *d, const WCHAR *name, VARIANT *out)
{
    VariantInit(out);
    return invoke_raw(d, name, DISPATCH_PROPERTYGET, NULL, 0, out);
}

static HRESULT put_prop(IDispatch *d, const WCHAR *name, VARIANT value)
{
    VARIANT res;
    VariantInit(&res);
    return invoke_raw(d, name, DISPATCH_PROPERTYPUT, &value, 1, &res);
}

static HRESULT call_method(IDispatch *d, const WCHAR *name, VARIANT *args, UINT nargs, VARIANT *res)
{
    VARIANT dummy;
    VariantInit(&dummy);
    if (!res) res = &dummy;
    return invoke_raw(d, name, DISPATCH_METHOD, args, nargs, res);
}

static IDispatch *new_object(const WCHAR *progid)
{
    CLSID clsid;
    IDispatch *d = NULL;

    if (FAILED(CLSIDFromProgID(progid, &clsid))) return NULL;
    CoCreateInstance(&clsid, NULL, CLSCTX_INPROC_SERVER, &IID_IDispatch, (void **)&d);
    return d;
}

static HRESULT rs_open(IDispatch *rs)
{
    VARIANT a[5];
    a[0] = missing_arg();
    a[1] = missing_arg();
    a[2] = vlong(adOpenStatic);
    a[3] = vlong(adLockBatchOptimistic);
    a[4] = vlong(adCmdUnspecified);
    return call_method(rs, L"Open", a, 5, NULL);
}

/* A recordset with one integer field "field", or without fields */
static IDispatch *new_recordset(int with_field)
{
    IDispatch *rs = new_object(L"ADODB.Recordset");
    IDispatch *fields;
    VARIANT res, a[5];

    if (!rs || !with_field) return rs;
    VariantInit(&res);
    get_prop(rs, L"Fields", &res);
    fields = V_DISPATCH(&res);
    IDispatch_AddRef(fields);
    VariantClear(&res);

    a[0] = vbstr(L"field");
    a[1] = vlong(adInteger);
    a[2] = vlong(4);
    a[3] = vlong(adFldUnspecified);
    a[4] = missing_arg();
    call_method(fields, L"Append", a, 5, NULL);
    VariantClear(&a[0]);
    IDispatch_Release(fields);
    return rs;
}

/* ---------- Stream.Position ---------- */

/* Builds a stream: type, then content. units: 10 or 4 units written (text "0123456789" or "test") */
static IDispatch *make_stream(int binary, int units, int content, int mode)
{
    IDispatch *s = new_object(L"ADODB.Stream");
    VARIANT a[5], v, res;

    if (!s) return NULL;
    put_prop(s, L"Type", vlong(binary ? adTypeBinary : adTypeText));
    if (mode) put_prop(s, L"Mode", vlong(mode));
    if (content == 0) return s;

    a[0] = missing_arg();
    a[1] = vlong(adModeUnknown);
    a[2] = vlong(adOpenStreamUnspecified);
    a[3] = missing_arg();
    a[4] = missing_arg();
    call_method(s, L"Open", a, 5, NULL);
    if (content == 1) return s;

    if (content == 6)
    {
        VariantInit(&res);
        a[0] = vlong(2);
        call_method(s, L"ReadText", a, 1, &res);
        VariantClear(&res);
    }
    if (binary)
    {
        v = bytes_var(units == 10 ? "0123456789" : "data");
        call_method(s, L"Write", &v, 1, NULL);
        VariantClear(&v);
    }
    else
    {
        a[0] = vbstr(units == 10 ? L"0123456789" : L"test");
        a[1] = vlong(adWriteChar);
        call_method(s, L"WriteText", a, 2, NULL);
        VariantClear(&a[0]);
    }
    if (content == 2) call_method(s, L"SetEOS", NULL, 0, NULL);
    if (content == 3)
    {
        VariantInit(&res);
        a[0] = vlong(adReadAll);
        call_method(s, binary ? L"Read" : L"ReadText", a, 1, &res);
        VariantClear(&res);
    }
    if (content == 4) call_method(s, L"Close", NULL, 0, NULL);
    if (content == 6)
    {
        VariantInit(&res);
        a[0] = vlong(adReadAll);
        call_method(s, L"ReadText", a, 1, &res);
        VariantClear(&res);
        put_prop(s, L"Position", vlong(0));
        VariantInit(&res);
        a[0] = vlong(adReadAll);
        call_method(s, L"ReadText", a, 1, &res);
        VariantClear(&res);
        put_prop(s, L"Position", vlong(6));
    }
    return s;
}

/* content: 0 never opened, 1 open and empty, 2 written then SetEOS, 3 written then read to end,
 * 4 written then closed, 5 written only */
static const char *content_names[] =
{
    "unopened", "empty", "written+eos", "written+read", "written+closed", "written", "wine-text-seq"
};

static void stream_row(int binary, int units, int content, int mode, LONG pos)
{
    IDispatch *s = make_stream(binary, units, content, mode);
    VARIANT size, cur;
    HRESULT hr_put, hr_size, hr_pos;

    if (!s) return;
    VariantInit(&size);
    VariantInit(&cur);
    hr_put = put_prop(s, L"Position", vlong(pos));
    hr_size = get_prop(s, L"Size", &size);
    hr_pos = get_prop(s, L"Position", &cur);
    printf("Stream.Position: %s %d units %s: in=%ld: hr=%08lx: size=", binary ? "binary" : "text",
           units, content_names[content], (long)pos, (unsigned long)hr_put);
    show_ok(hr_size, &size);
    printf(": pos=");
    show_ok(hr_pos, &cur);
    printf("\n");
    VariantClear(&size);
    VariantClear(&cur);
    IDispatch_Release(s);
}

/* ---------- Recordset.Filter ---------- */

struct filter_input
{
    enum var_kind kind;
    const WCHAR *text;
    const char *name;
};

static const struct filter_input filter_inputs[] =
{
    { K_EMPTY,     NULL,           "empty" },
    { K_TEXT,      L"field = 1",   "'field = 1'" },
    { K_TEXT,      L"field1 = 1",  "'field1 = 1'" },
    { K_TEXT_NULL, NULL,           "NULL string" },
    { K_I4_0,      NULL,           "I4 0" },
    { K_I4_1,      NULL,           "I4 1" },
    { K_I2_0,      NULL,           "I2 0" },
    { K_NULL,      NULL,           "VT_NULL" },
    { K_ERROR,     NULL,           "missing" }
};

static void filter_row(const char *state, int open, int with_field, const struct filter_input *in)
{
    IDispatch *rs = new_recordset(with_field);
    VARIANT criteria, out, count;
    HRESULT hr_open = S_OK, hr_put, hr_get, hr_count;

    if (!rs) return;
    if (open) hr_open = rs_open(rs);
    criteria = make_var(in->kind, in->text);
    hr_put = put_prop(rs, L"Filter", criteria);
    VariantClear(&criteria);
    VariantInit(&out);
    hr_get = get_prop(rs, L"Filter", &out);
    VariantInit(&count);
    hr_count = get_prop(rs, L"RecordCount", &count);
    printf("Recordset.Filter: %s: %s: open=%08lx: hr=%08lx: Filter=", state, in->name,
           (unsigned long)hr_open, (unsigned long)hr_put);
    show_ok(hr_get, &out);
    printf(": RecordCount hr=%08lx count=", (unsigned long)hr_count);
    show_ok(hr_count, &count);
    printf("\n");
    VariantClear(&out);
    VariantClear(&count);
    IDispatch_Release(rs);
}

/* mode 0: two puts, closed; 1: two puts, open; 2: put, then Open */
static void filter_seq(const char *name, int mode)
{
    IDispatch *rs = new_recordset(1);
    VARIANT v1, v2, out, count;
    HRESULT hr_open = S_OK, hr1, hr2 = S_OK, hr_get, hr_count;

    if (!rs) return;
    if (mode == 1) hr_open = rs_open(rs);
    v1 = make_var(K_TEXT, L"field = 1");
    hr1 = put_prop(rs, L"Filter", v1);
    VariantClear(&v1);
    if (mode == 2)
    {
        hr_open = rs_open(rs);
    }
    else
    {
        v2 = make_var(K_TEXT, L"field1 = 1");
        hr2 = put_prop(rs, L"Filter", v2);
        VariantClear(&v2);
    }
    VariantInit(&out);
    hr_get = get_prop(rs, L"Filter", &out);
    VariantInit(&count);
    hr_count = get_prop(rs, L"RecordCount", &count);
    printf("Recordset.Filter: %s: open=%08lx: first=%08lx: second=%08lx: Filter hr=%08lx value=",
           name, (unsigned long)hr_open, (unsigned long)hr1, (unsigned long)hr2,
           (unsigned long)hr_get);
    show_ok(hr_get, &out);
    printf(": RecordCount hr=%08lx count=", (unsigned long)hr_count);
    show_ok(hr_count, &count);
    printf("\n");
    VariantClear(&out);
    VariantClear(&count);
    IDispatch_Release(rs);
}

/* ---------- Connection.ConnectionString, Provider, Open ---------- */

static void conn_string_row(const char *name, const WCHAR *text)
{
    IDispatch *c = new_object(L"ADODB.Connection");
    VARIANT in, prov, cs;
    HRESULT hr_put, hr_prov, hr_cs;

    if (!c) return;
    in = vbstr(text);
    hr_put = put_prop(c, L"ConnectionString", in);
    VariantClear(&in);
    VariantInit(&prov);
    VariantInit(&cs);
    hr_prov = get_prop(c, L"Provider", &prov);
    hr_cs = get_prop(c, L"ConnectionString", &cs);
    printf("Connection.ConnectionString: %s: hr=%08lx: Provider hr=%08lx ", name,
           (unsigned long)hr_put, (unsigned long)hr_prov);
    show_ok(hr_prov, &prov);
    printf(": ConnectionString hr=%08lx ", (unsigned long)hr_cs);
    show_ok(hr_cs, &cs);
    printf("\n");
    VariantClear(&prov);
    VariantClear(&cs);
    IDispatch_Release(c);
}

/* pre: connection string put first (or NULL); text: the Provider value put */
static void conn_provider_row(const char *name, const WCHAR *pre, const WCHAR *text)
{
    IDispatch *c = new_object(L"ADODB.Connection");
    VARIANT in, prov, cs;
    HRESULT hr_pre = S_OK, hr_put, hr_prov, hr_cs;

    if (!c) return;
    if (pre)
    {
        in = vbstr(pre);
        hr_pre = put_prop(c, L"ConnectionString", in);
        VariantClear(&in);
    }
    in = vbstr(text);
    hr_put = put_prop(c, L"Provider", in);
    VariantClear(&in);
    VariantInit(&prov);
    VariantInit(&cs);
    hr_prov = get_prop(c, L"Provider", &prov);
    hr_cs = get_prop(c, L"ConnectionString", &cs);
    printf("Connection.Provider: %s: pre=%08lx: hr=%08lx: Provider hr=%08lx ", name,
           (unsigned long)hr_pre, (unsigned long)hr_put, (unsigned long)hr_prov);
    show_ok(hr_prov, &prov);
    printf(": ConnectionString hr=%08lx ", (unsigned long)hr_cs);
    show_ok(hr_cs, &cs);
    printf("\n");
    VariantClear(&prov);
    VariantClear(&cs);
    IDispatch_Release(c);
}

static void conn_open_row(const char *name, const WCHAR *put, const WCHAR *param)
{
    IDispatch *c = new_object(L"ADODB.Connection");
    VARIANT in, a[4], cs, state;
    HRESULT hr_put = S_OK, hr_open, hr_cs, hr_state;

    if (!c) return;
    if (put)
    {
        in = vbstr(put);
        hr_put = put_prop(c, L"ConnectionString", in);
        VariantClear(&in);
    }
    a[0] = param ? vbstr(param) : missing_arg();
    a[1] = missing_arg();
    a[2] = missing_arg();
    a[3] = vlong(adConnectUnspecified);
    hr_open = call_method(c, L"Open", a, 4, NULL);
    VariantClear(&a[0]);
    VariantInit(&cs);
    VariantInit(&state);
    hr_cs = get_prop(c, L"ConnectionString", &cs);
    hr_state = get_prop(c, L"State", &state);
    printf("Connection.Open: %s: put=%08lx: open=%08lx: ConnectionString hr=%08lx ", name,
           (unsigned long)hr_put, (unsigned long)hr_open, (unsigned long)hr_cs);
    show_ok(hr_cs, &cs);
    printf(": State hr=%08lx ", (unsigned long)hr_state);
    show_ok(hr_state, &state);
    printf("\n");
    VariantClear(&cs);
    VariantClear(&state);
    IDispatch_Release(c);
}

int main(void)
{
    const WCHAR *plain = L"Provider=MSDASQL.1;Persist Security Info=False;Data Source=wine_test";
    const WCHAR *plain_semi = L"Provider=MSDASQL.1;Persist Security Info=False;Data Source=wine_test;";
    unsigned int j;
    HRESULT hr;

    setvbuf(stdout, NULL, _IONBF, 0);
    hr = CoInitialize(NULL);
    if (FAILED(hr))
    {
        printf("CoInitialize failed: %08lx\n", (unsigned long)hr);
        return 1;
    }

    /* Stream.Position: positions one at a time for each kind of content */
    stream_row(0, 4, 5, 0, 10);
    stream_row(0, 4, 5, 0, 11);
    stream_row(0, 4, 5, 0, 50);
    stream_row(1, 4, 5, 0, 3);
    stream_row(1, 4, 5, 0, 4);
    stream_row(1, 4, 5, 0, 5);
    stream_row(1, 4, 5, 0, 50);
    stream_row(0, 4, 3, 0, 10);
    stream_row(0, 4, 3, 0, 11);
    stream_row(0, 4, 3, 0, 50);
    stream_row(1, 4, 3, 0, 5);
    stream_row(1, 4, 3, 0, 50);
    stream_row(0, 10, 5, 0, 22);
    stream_row(0, 10, 5, 0, 23);
    stream_row(0, 10, 5, 0, 50);
    stream_row(1, 10, 5, 0, -1);
    stream_row(1, 10, 5, 0, 11);
    stream_row(1, 10, 5, 0, 50);
    stream_row(0, 4, 2, 0, 50);
    stream_row(0, 4, 4, 0, 50);
    stream_row(1, 0, 1, 0, 50);
    stream_row(0, 0, 1, 0, 50);

    /* Stream.Position after the call sequence of Wine's test (text) */
    stream_row(0, 4, 6, 0, 50);
    stream_row(0, 4, 6, 0, 11);
    /* Stream.Position with Mode set: read-write and read */
    stream_row(0, 4, 5, 3, 11);
    stream_row(0, 4, 5, 3, 50);
    stream_row(1, 4, 3, 3, 50);
    stream_row(1, 4, 5, 3, 5);
    stream_row(0, 4, 1, 1, 50);
    stream_row(1, 0, 1, 1, 50);

    /* Recordset.Filter: each input on a closed and on an open recordset */
    for (j = 0; j < sizeof(filter_inputs) / sizeof(filter_inputs[0]); j++)
        filter_row("closed", 0, 1, &filter_inputs[j]);
    for (j = 0; j < sizeof(filter_inputs) / sizeof(filter_inputs[0]); j++)
        filter_row("open", 1, 1, &filter_inputs[j]);
    filter_row("closed no fields", 0, 0, &filter_inputs[1]);
    filter_seq("closed two puts", 0);
    filter_seq("open two puts", 1);
    filter_seq("put then open", 2);

    /* Connection.ConnectionString: one string at a time */
    conn_string_row("Provider=MSDASQL.1;...", plain);
    conn_string_row("Provider=MSDASQL;...", L"Provider=MSDASQL;Data Source=wine_test");
    conn_string_row("provider= lowercase", L"provider=MSDASQL.1;Data Source=wine_test");
    conn_string_row("spaces", L" Provider = MSDASQL.1 ;Data Source=wine_test");
    conn_string_row("Provider last", L"Data Source=wine_test;Provider=MSDASQL.1");
    conn_string_row("no Provider key", L"Data Source=wine_test");
    conn_string_row("trailing semicolon", plain_semi);
    conn_string_row("empty", L"");
    conn_string_row("NULL", NULL);
    conn_string_row("Provider = value (spaces)", L"Provider = MSDASQL.1;Data Source=wine_test");
    conn_string_row("value trailing space", L"Provider=MSDASQL.1 ;Data Source=wine_test");
    conn_string_row("key leading space", L" Provider=MSDASQL.1;Data Source=wine_test");
    conn_string_row("Provider empty value", L"Provider=;Data Source=wine_test");
    conn_string_row("Provider twice", L"Provider=MSDASQL.1;Provider=MSDASQL;Data Source=wine_test");

    /* Connection.Provider: alone, and after a connection string */
    conn_provider_row("MSDASQL.1 alone", NULL, L"MSDASQL.1");
    conn_provider_row("MSDASQL alone", NULL, L"MSDASQL");
    conn_provider_row("after string, MSDASQL", plain, L"MSDASQL");

    /* Connection.Open: the string kept afterwards */
    conn_open_row("no trailing ;, missing arg", plain, NULL);
    conn_open_row("trailing ;, missing arg", plain_semi, NULL);
    conn_open_row("no ;, arg with ;", plain, plain_semi);
    conn_open_row("arg replaces string", plain, L"Provider=MSDASQL.1;Data Source=other_test");

    CoUninitialize();
    return 0;
}
