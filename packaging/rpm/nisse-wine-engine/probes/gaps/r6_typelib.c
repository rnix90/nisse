/* SPDX-License-Identifier: LGPL-2.1-or-later */

/* Rules of ITypeComp::BindType and ITypeLib::FindName for GUID-named
 * types, of ITypeInfo::GetRefTypeInfo references (owner refcount and
 * identity), and of the vtable sizes and offsets of interfaces. */

#define COBJMACROS
#include <stdio.h>
#include <string.h>
#include <windows.h>
#include <ole2.h>
#include <oleauto.h>

#define MAX_FILES 400
#define DUAL_FLAGS (TYPEFLAG_FDUAL | TYPEFLAG_FDISPATCHABLE)
#define SENTINEL_TI ((ITypeInfo *)(ULONG_PTR)1)
#define SENTINEL_TC ((ITypeComp *)(ULONG_PTR)1)
#define CHECK(step) do { if (FAILED(hr)) { printf("%s: %s hr=0x%08lx\n", label, step, hr); goto fail; } } while (0)

static ITypeLib *stdole;
static ITypeComp *stdole_comp;
static IUnknown *held[MAX_FILES];
static int nheld;
static WCHAR files[MAX_FILES][MAX_PATH];
static int nfiles;

static const GUID guid_iface = {0x7c1f0e52, 0x0b1a, 0x4c3d, {0x8e, 0x2f, 0x01, 0x23, 0x45, 0x67, 0x89, 0xab}};

/* A new file name for every row: Windows still holds a closed file for a moment. */
static WCHAR *next_file(void)
{
    WCHAR dir[MAX_PATH];
    WCHAR *out = files[nfiles];

    GetTempPathW(MAX_PATH, dir);
    nfiles++;
    wsprintfW(out, L"%sr6_typelib_%d.tlb", dir, nfiles);
    return out;
}

static void hold(IUnknown *obj)
{
    held[nheld++] = obj;
}

/* The refcount of an object before the call, without changing it. */
static ULONG refs(ITypeInfo *p)
{
    ULONG n = ITypeInfo_AddRef(p);

    ITypeInfo_Release(p);
    return n - 1;
}

/* Prints the name of a type, as ITypeInfo gives it. */
static void print_doc(ITypeInfo *ti)
{
    BSTR name = NULL;

    if (SUCCEEDED(ITypeInfo_GetDocumentation(ti, MEMBERID_NIL, &name, NULL, NULL, NULL)) && name)
    {
        printf(" name=%ls", name);
        SysFreeString(name);
    }
    else
        printf(" name=none");
}

/* Cause A: one ITypeComp::BindType call on stdole2. */
static void bind_row(const char *label, const WCHAR *name, const WCHAR *hash_name, int want_ti, int want_tc)
{
    ITypeInfo *ti = SENTINEL_TI;
    ITypeComp *tc = SENTINEL_TC;
    ULONG hash = hash_name ? LHashValOfNameSys(SYS_WIN32, LOCALE_NEUTRAL, hash_name) : 0;
    HRESULT hr;

    hr = ITypeComp_BindType(stdole_comp, (LPOLESTR)name, hash, want_ti ? &ti : NULL, want_tc ? &tc : NULL);
    printf("BindType %s: hr=0x%08lx", label, hr);
    if (!want_ti)
        printf(" ti=not-asked");
    else if (ti == SENTINEL_TI)
        printf(" ti=unchanged");
    else if (!ti)
        printf(" ti=null");
    else
    {
        printf(" ti=yes");
        print_doc(ti);
        ITypeInfo_Release(ti);
    }
    if (!want_tc)
        printf(" tc=not-asked");
    else if (tc == SENTINEL_TC)
        printf(" tc=unchanged");
    else if (!tc)
        printf(" tc=null");
    else
    {
        printf(" tc=yes");
        ITypeComp_Release(tc);
    }
    printf("\n");
}

/* Cause A: one ITypeLib::FindName call on stdole2. */
static void find_row(const char *label, const WCHAR *name, USHORT count_in, int want_ti, int want_memid, int want_count)
{
    WCHAR buf[64];
    ITypeInfo *ti = SENTINEL_TI;
    MEMBERID memid = 77;
    USHORT count = count_in;
    HRESULT hr;

    lstrcpyW(buf, name);
    hr = ITypeLib_FindName(stdole, buf, 0, want_ti ? &ti : NULL, want_memid ? &memid : NULL,
                           want_count ? &count : NULL);
    printf("FindName %s: hr=0x%08lx", label, hr);
    if (want_count)
        printf(" count=%u", count);
    else
        printf(" count=not-asked");
    if (want_memid)
        printf(" memid=%ld", (long)memid);
    else
        printf(" memid=not-asked");
    if (!want_ti)
        printf(" ti=not-asked");
    else if (ti == SENTINEL_TI)
        printf(" ti=unchanged");
    else if (!ti)
        printf(" ti=null");
    else
    {
        printf(" ti=yes");
        print_doc(ti);
        ITypeInfo_Release(ti);
    }
    printf(" buf=%ls\n", buf);
}

/* Builds an interface or dispatch in a new typelib: base 0 none, 1 IUnknown,
 * 2 IDispatch, with nfuncs pure virtual functions. Reload saves the file and
 * loads it again. Returns the ITypeInfo, which the caller releases. */
static ITypeInfo *build(const char *label, TYPEKIND tk, int base, int nfuncs, INVOKEKIND inv, WORD flags, int reload)
{
    WCHAR *name = next_file();
    ICreateTypeLib2 *ctl = NULL;
    ICreateTypeInfo *ci = NULL;
    ITypeInfo *bti = NULL, *ti = NULL;
    ITypeLib *tl = NULL;
    HREFTYPE href = 0;
    HRESULT hr;
    int i;

    hr = CreateTypeLib2(SYS_WIN32, name, &ctl);
    CHECK("CreateTypeLib2");
    hold((IUnknown *)ctl);

    hr = ICreateTypeLib2_CreateTypeInfo(ctl, (LPOLESTR)L"Iface", tk, &ci);
    CHECK("CreateTypeInfo");
    hr = ICreateTypeInfo_SetGuid(ci, &guid_iface);
    CHECK("SetGuid");
    hr = ICreateTypeInfo_SetTypeFlags(ci, flags);
    CHECK("SetTypeFlags");

    if (base)
    {
        hr = ITypeLib_GetTypeInfoOfGuid(stdole, base == 1 ? &IID_IUnknown : &IID_IDispatch, &bti);
        CHECK("GetTypeInfoOfGuid base");
        hr = ICreateTypeInfo_AddRefTypeInfo(ci, bti, &href);
        CHECK("AddRefTypeInfo");
        hr = ICreateTypeInfo_AddImplType(ci, 0, href);
        CHECK("AddImplType");
        ITypeInfo_Release(bti);
        bti = NULL;
    }

    for (i = 0; i < nfuncs; i++)
    {
        FUNCDESC fd;
        ELEMDESC param;

        memset(&fd, 0, sizeof(fd));
        memset(&param, 0, sizeof(param));
        fd.memid = i + 1;
        fd.funckind = tk == TKIND_DISPATCH ? FUNC_DISPATCH : FUNC_PUREVIRTUAL;
        fd.invkind = inv;
        fd.callconv = CC_STDCALL;
        fd.elemdescFunc.tdesc.vt = VT_VOID;
        fd.elemdescFunc.idldesc.wIDLFlags = IDLFLAG_NONE;
        if (inv == INVOKE_PROPERTYPUT || inv == INVOKE_PROPERTYPUTREF)
        {
            param.tdesc.vt = VT_I4;
            param.paramdesc.wParamFlags = PARAMFLAG_NONE;
            fd.cParams = 1;
            fd.lprgelemdescParam = &param;
        }
        hr = ICreateTypeInfo_AddFuncDesc(ci, i, &fd);
        CHECK("AddFuncDesc");
    }

    hr = ICreateTypeInfo_LayOut(ci);
    CHECK("LayOut");

    if (!reload)
    {
        hr = ICreateTypeInfo_QueryInterface(ci, &IID_ITypeInfo, (void **)&ti);
        CHECK("QueryInterface");
    }
    else
    {
        hr = ICreateTypeLib2_SaveAllChanges(ctl);
        CHECK("SaveAllChanges");
        ICreateTypeInfo_Release(ci);
        ci = NULL;
        hr = LoadTypeLib(name, &tl);
        CHECK("LoadTypeLib");
        hold((IUnknown *)tl);
        hr = ITypeLib_GetTypeInfoOfGuid(tl, &guid_iface, &ti);
        CHECK("GetTypeInfoOfGuid");
    }
    if (ci)
        ICreateTypeInfo_Release(ci);
    return ti;

fail:
    if (bti)
        ITypeInfo_Release(bti);
    if (ci)
        ICreateTypeInfo_Release(ci);
    return NULL;
}

/* Cause C: attributes and the first and last function offsets of a type. */
static void print_attr(const char *label, ITypeInfo *ti, int nfuncs)
{
    TYPEATTR *ta = NULL;
    FUNCDESC *fd = NULL;
    HRESULT hr;
    UINT k, idx;

    hr = ITypeInfo_GetTypeAttr(ti, &ta);
    if (FAILED(hr))
    {
        printf("%s: GetTypeAttr hr=0x%08lx\n", label, hr);
        return;
    }
    printf("%s: typekind=%d cFuncs=%u cVars=%u cImplTypes=%u cbSizeInstance=%lu cbSizeVft=%u cbAlignment=%u wTypeFlags=0x%x",
           label, ta->typekind, ta->cFuncs, ta->cVars, ta->cImplTypes, ta->cbSizeInstance, ta->cbSizeVft,
           ta->cbAlignment, ta->wTypeFlags);
    ITypeInfo_ReleaseTypeAttr(ti, ta);

    for (k = 0; k < (nfuncs > 1 ? 2u : (nfuncs ? 1u : 0u)); k++)
    {
        idx = k == 0 ? 0 : nfuncs - 1;
        hr = ITypeInfo_GetFuncDesc(ti, idx, &fd);
        if (FAILED(hr))
            printf(" func%u=hr0x%08lx", idx, hr);
        else
        {
            printf(" func%u_oVft=%d invkind=%d cParams=%d", idx, fd->oVft, fd->invkind, fd->cParams);
            ITypeInfo_ReleaseFuncDesc(ti, fd);
        }
    }
    printf("\n");
}

/* Cause C row: builds a type and prints what its attributes say. */
static void attr_row(const char *label, TYPEKIND tk, int base, int nfuncs, INVOKEKIND inv, WORD flags, int reload)
{
    ITypeInfo *ti = build(label, tk, base, nfuncs, inv, flags, reload);

    if (!ti)
        return;
    print_attr(label, ti, nfuncs);
    ITypeInfo_Release(ti);
}

/* Cause B row: GetRefTypeInfo on an owner, with hr, identity and refcounts. */
static void ref_row(const char *label, TYPEKIND tk, int base, WORD flags, int reload, int href_mode, int times,
                    int rel_between)
{
    ITypeInfo *owner = build(label, tk, base, 1, INVOKE_FUNC, flags, reload);
    ITypeInfo *ti1 = NULL, *ti2 = NULL;
    HREFTYPE href = 0;
    HRESULT hr;

    if (!owner)
        return;

    printf("%s: owner_refs=%lu", label, refs(owner));
    if (href_mode == 0)
        href = -2;
    else if (href_mode == 2)
        href = -1;
    else
    {
        hr = ITypeInfo_GetRefTypeOfImplType(owner, 0, &href);
        if (FAILED(hr))
            printf(" impl0_hr=0x%08lx", hr);
    }
    printf(" href=%ld", (long)href);

    hr = ITypeInfo_GetRefTypeInfo(owner, href, &ti1);
    printf(" hr1=0x%08lx ti1=%s", hr, ti1 ? "yes" : "no");
    if (ti1)
    {
        TYPEATTR *ta = NULL;

        printf(" refs_ti1=%lu", refs(ti1));
        if (SUCCEEDED(ITypeInfo_GetTypeAttr(ti1, &ta)))
        {
            printf(" kind=%d", ta->typekind);
            printf(" cFuncs=%u", ta->cFuncs);
            ITypeInfo_ReleaseTypeAttr(ti1, ta);
            printf(" released");
        }
    }
    printf(" refs_owner=%lu\n", refs(owner));

    if (times == 2)
    {
        if (rel_between && ti1)
        {
            ITypeInfo_Release(ti1);
            ti1 = NULL;
        }
        hr = ITypeInfo_GetRefTypeInfo(owner, href, &ti2);
        printf("%s: second hr2=0x%08lx ti2=%s", label, hr, ti2 ? "yes" : "no");
        if (ti1 && ti2)
            printf(" same=%d", ti1 == ti2);
        if (ti2)
            printf(" refs_ti2=%lu", refs(ti2));
        printf(" refs_owner=%lu\n", refs(owner));
    }

    if (ti2)
        ITypeInfo_Release(ti2);
    if (ti1)
        ITypeInfo_Release(ti1);
    ITypeInfo_Release(owner);
}

int main(void)
{
    HRESULT hr;
    int i;

    setvbuf(stdout, NULL, _IONBF, 0);
    CoInitialize(NULL);

    hr = LoadTypeLib(L"stdole2.tlb", &stdole);
    if (FAILED(hr))
    {
        printf("LoadTypeLib stdole2 hr=0x%08lx\n", hr);
        CoUninitialize();
        return 0;
    }
    hr = ITypeLib_GetTypeComp(stdole, &stdole_comp);
    printf("GetTypeComp hr=0x%08lx\n", hr);

    printf("== A: ITypeComp::BindType with GUID-named and other types of stdole2\n");
    bind_row("a01 GUID ti+tc", L"GUID", L"GUID", 1, 1);
    bind_row("a02 GUID ti only", L"GUID", L"GUID", 1, 0);
    bind_row("a03 GUID tc only", L"GUID", L"GUID", 0, 1);
    bind_row("a04 GUID no outs", L"GUID", L"GUID", 0, 0);
    bind_row("a05 name NULL", NULL, L"GUID", 1, 1);
    bind_row("a06 hash 0", L"GUID", NULL, 1, 1);
    bind_row("a07 guid hash of guid", L"guid", L"guid", 1, 1);
    bind_row("a08 guid hash of GUID", L"guid", L"GUID", 1, 1);
    bind_row("a09 GUID hash of guid", L"GUID", L"guid", 1, 1);
    bind_row("a10 Guid", L"Guid", L"Guid", 1, 1);
    bind_row("a11 GUI", L"GUI", L"GUI", 1, 1);
    bind_row("a12 GUIDX", L"GUIDX", L"GUIDX", 1, 1);
    bind_row("a13 empty name", L"", L"", 1, 1);
    bind_row("a14 GUID trailing space", L"GUID ", L"GUID ", 1, 1);
    bind_row("a15 IFont", L"IFont", L"IFont", 1, 1);
    bind_row("a16 ifont", L"ifont", L"ifont", 1, 1);
    bind_row("a17 StdFont", L"StdFont", L"StdFont", 1, 1);
    bind_row("a18 NoSuchName", L"NoSuchName", L"NoSuchName", 1, 1);
    bind_row("a19 guid hash 0", L"guid", NULL, 1, 1);
    bind_row("a20 GUID after failed call", L"GUID", L"GUID", 1, 1);

    find_row("f01 GUID count1 ti memid", L"GUID", 1, 1, 1, 1);
    find_row("f02 guid count1 ti memid", L"guid", 1, 1, 1, 1);
    find_row("f03 GUID count0", L"GUID", 0, 1, 1, 1);
    find_row("f04 GUID count2", L"GUID", 2, 1, 1, 1);
    find_row("f05 guid count2", L"guid", 2, 1, 1, 1);
    find_row("f06 GUID no ti", L"GUID", 1, 0, 1, 1);
    find_row("f07 GUID no memid", L"GUID", 1, 1, 0, 1);
    find_row("f08 GUID no count", L"GUID", 1, 1, 1, 0);
    find_row("f09 GUID nothing asked", L"GUID", 1, 0, 0, 0);
    find_row("f10 guid nothing asked", L"guid", 1, 0, 0, 0);
    find_row("f11 IFont", L"IFont", 1, 1, 1, 1);
    find_row("f12 ifont", L"ifont", 1, 1, 1, 1);
    find_row("f13 StdFont", L"StdFont", 1, 1, 1, 1);
    find_row("f14 stdfont", L"stdfont", 1, 1, 1, 1);
    find_row("f15 NoSuchName", L"NoSuchName", 1, 1, 1, 1);
    find_row("f16 GUID count5", L"GUID", 5, 1, 1, 1);

    printf("== B: ITypeInfo::GetRefTypeInfo on a reference, refcounts and identity\n");
    ref_row("b01 dual iface href -2", TKIND_INTERFACE, 2, DUAL_FLAGS, 0, 0, 1, 0);
    ref_row("b02 dual iface href impl0", TKIND_INTERFACE, 2, DUAL_FLAGS, 0, 1, 1, 0);
    ref_row("b03 dual iface href -1", TKIND_INTERFACE, 2, DUAL_FLAGS, 0, 2, 1, 0);
    ref_row("b04 dual iface href -2 twice", TKIND_INTERFACE, 2, DUAL_FLAGS, 0, 0, 2, 0);
    ref_row("b05 dual iface href -2 twice released", TKIND_INTERFACE, 2, DUAL_FLAGS, 0, 0, 2, 1);
    ref_row("b06 dual iface impl0 twice", TKIND_INTERFACE, 2, DUAL_FLAGS, 0, 1, 2, 0);
    ref_row("b07 dual iface reloaded href -2", TKIND_INTERFACE, 2, DUAL_FLAGS, 1, 0, 1, 0);
    ref_row("b08 dual iface reloaded href -2 twice", TKIND_INTERFACE, 2, DUAL_FLAGS, 1, 0, 2, 0);
    ref_row("b09 dual iface reloaded impl0", TKIND_INTERFACE, 2, DUAL_FLAGS, 1, 1, 1, 0);
    ref_row("b10 dispatch kind impl0", TKIND_DISPATCH, 2, TYPEFLAG_FDISPATCHABLE, 0, 1, 1, 0);
    ref_row("b11 dispatch kind impl0 twice", TKIND_DISPATCH, 2, TYPEFLAG_FDISPATCHABLE, 0, 1, 2, 0);
    ref_row("b12 dispatch kind reloaded impl0", TKIND_DISPATCH, 2, TYPEFLAG_FDISPATCHABLE, 1, 1, 1, 0);
    ref_row("b13 IDispatch iface impl0", TKIND_INTERFACE, 2, TYPEFLAG_FDISPATCHABLE, 0, 1, 1, 0);
    ref_row("b14 IDispatch iface impl0 twice", TKIND_INTERFACE, 2, TYPEFLAG_FDISPATCHABLE, 0, 1, 2, 0);
    ref_row("b15 IDispatch iface impl0 twice released", TKIND_INTERFACE, 2, TYPEFLAG_FDISPATCHABLE, 0, 1, 2, 1);
    ref_row("b16 IUnknown iface href -1", TKIND_INTERFACE, 1, 0, 0, 2, 1, 0);
    ref_row("b17 IUnknown iface impl0", TKIND_INTERFACE, 1, 0, 0, 1, 1, 0);
    ref_row("b18 IUnknown iface impl0 reloaded", TKIND_INTERFACE, 1, 0, 1, 1, 2, 0);
    ref_row("b19 IUnknown iface href -1", TKIND_INTERFACE, 1, 0, 0, 2, 1, 0);
    ref_row("b20 dual iface reloaded href -2 twice released", TKIND_INTERFACE, 2, DUAL_FLAGS, 1, 0, 2, 1);
    ref_row("b21 dispatch kind impl0 twice", TKIND_DISPATCH, 2, TYPEFLAG_FDISPATCHABLE, 0, 1, 2, 0);
    ref_row("b22 IUnknown iface impl0 twice", TKIND_INTERFACE, 1, 0, 0, 1, 2, 0);

    printf("== C: sizes and offsets of interfaces and dispatches by base and function count\n");
    attr_row("c01 iface base=none n=0", TKIND_INTERFACE, 0, 0, INVOKE_FUNC, 0, 0);
    attr_row("c02 iface base=none n=1", TKIND_INTERFACE, 0, 1, INVOKE_FUNC, 0, 0);
    attr_row("c03 iface base=none n=2", TKIND_INTERFACE, 0, 2, INVOKE_FUNC, 0, 0);
    attr_row("c04 iface base=none n=3", TKIND_INTERFACE, 0, 3, INVOKE_FUNC, 0, 0);
    attr_row("c05 iface base=none n=8", TKIND_INTERFACE, 0, 8, INVOKE_FUNC, 0, 0);
    attr_row("c06 iface base=IUnknown n=0", TKIND_INTERFACE, 1, 0, INVOKE_FUNC, 0, 0);
    attr_row("c07 iface base=IUnknown n=1", TKIND_INTERFACE, 1, 1, INVOKE_FUNC, 0, 0);
    attr_row("c08 iface base=IUnknown n=2", TKIND_INTERFACE, 1, 2, INVOKE_FUNC, 0, 0);
    attr_row("c09 iface base=IUnknown n=3", TKIND_INTERFACE, 1, 3, INVOKE_FUNC, 0, 0);
    attr_row("c10 iface base=IUnknown n=8", TKIND_INTERFACE, 1, 8, INVOKE_FUNC, 0, 0);
    attr_row("c11 iface base=IDispatch n=0", TKIND_INTERFACE, 2, 0, INVOKE_FUNC, TYPEFLAG_FDISPATCHABLE, 0);
    attr_row("c12 iface base=IDispatch n=1", TKIND_INTERFACE, 2, 1, INVOKE_FUNC, TYPEFLAG_FDISPATCHABLE, 0);
    attr_row("c13 iface base=IDispatch n=2", TKIND_INTERFACE, 2, 2, INVOKE_FUNC, TYPEFLAG_FDISPATCHABLE, 0);
    attr_row("c14 iface base=IDispatch n=8", TKIND_INTERFACE, 2, 8, INVOKE_FUNC, TYPEFLAG_FDISPATCHABLE, 0);
    attr_row("c15 iface base=IUnknown n=1 PROPERTYGET", TKIND_INTERFACE, 1, 1, INVOKE_PROPERTYGET, 0, 0);
    attr_row("c16 iface base=IUnknown n=1 PROPERTYPUT", TKIND_INTERFACE, 1, 1, INVOKE_PROPERTYPUT, 0, 0);
    attr_row("c17 iface base=IUnknown n=1 PROPERTYPUTREF", TKIND_INTERFACE, 1, 1, INVOKE_PROPERTYPUTREF, 0, 0);
    attr_row("c18 iface base=none n=1 PROPERTYPUT", TKIND_INTERFACE, 0, 1, INVOKE_PROPERTYPUT, 0, 0);
    attr_row("c19 dispatch base=none n=1", TKIND_DISPATCH, 0, 1, INVOKE_FUNC, TYPEFLAG_FDISPATCHABLE, 0);
    attr_row("c20 dispatch base=IDispatch n=1", TKIND_DISPATCH, 2, 1, INVOKE_FUNC, TYPEFLAG_FDISPATCHABLE, 0);
    attr_row("c21 dispatch base=IDispatch n=8", TKIND_DISPATCH, 2, 8, INVOKE_FUNC, TYPEFLAG_FDISPATCHABLE, 0);
    attr_row("c22 dual base=IDispatch n=1", TKIND_INTERFACE, 2, 1, INVOKE_FUNC, DUAL_FLAGS, 0);
    attr_row("c23 dual base=IDispatch n=2", TKIND_INTERFACE, 2, 2, INVOKE_FUNC, DUAL_FLAGS, 0);
    attr_row("c24 dual base=IDispatch n=8", TKIND_INTERFACE, 2, 8, INVOKE_FUNC, DUAL_FLAGS, 0);
    attr_row("c25 dual base=IDispatch n=3 reloaded", TKIND_INTERFACE, 2, 3, INVOKE_FUNC, DUAL_FLAGS, 1);
    attr_row("c26 iface base=IUnknown n=2 reloaded", TKIND_INTERFACE, 1, 2, INVOKE_FUNC, 0, 1);
    attr_row("c27 iface base=none n=3 reloaded", TKIND_INTERFACE, 0, 3, INVOKE_FUNC, 0, 1);
    attr_row("c28 iface base=IDispatch n=2 reloaded", TKIND_INTERFACE, 2, 2, INVOKE_FUNC, TYPEFLAG_FDISPATCHABLE, 1);
    attr_row("c29 dispatch base=IDispatch n=2 reloaded", TKIND_DISPATCH, 2, 2, INVOKE_FUNC, TYPEFLAG_FDISPATCHABLE, 1);
    attr_row("c30 iface base=IUnknown n=0 reloaded", TKIND_INTERFACE, 1, 0, INVOKE_FUNC, 0, 1);
    attr_row("c31 iface base=none n=0 reloaded", TKIND_INTERFACE, 0, 0, INVOKE_FUNC, 0, 1);
    attr_row("c32 dual base=IDispatch n=0", TKIND_INTERFACE, 2, 0, INVOKE_FUNC, DUAL_FLAGS, 0);
    attr_row("c33 dual base=IDispatch n=1 reloaded", TKIND_INTERFACE, 2, 1, INVOKE_FUNC, DUAL_FLAGS, 1);
    attr_row("c34 dual base=IDispatch n=0 reloaded", TKIND_INTERFACE, 2, 0, INVOKE_FUNC, DUAL_FLAGS, 1);

    ITypeComp_Release(stdole_comp);
    ITypeLib_Release(stdole);
    for (i = nheld - 1; i >= 0; i--)
        IUnknown_Release(held[i]);
    for (i = 0; i < nfiles; i++)
        DeleteFileW(files[i]);

    CoUninitialize();
    return 0;
}
