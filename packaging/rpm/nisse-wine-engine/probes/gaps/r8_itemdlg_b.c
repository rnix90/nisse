/* SPDX-License-Identifier: LGPL-2.1-or-later */
#define COBJMACROS
#define INITGUID
#include <windows.h>
#include <shobjidl.h>
#include <shlobj.h>
#include <knownfolders.h>
#include <stdio.h>

static IShellItem *desk, *cpanel, *file;
static wchar_t file_path[MAX_PATH];

static void show(const char *fn, const char *in, HRESULT hr, const char *out)
{
    if (out[0])
        printf("%s: %s: 0x%08lx: %s\n", fn, in, (unsigned long)hr, out);
    else
        printf("%s: %s: 0x%08lx\n", fn, in, (unsigned long)hr);
}

static IFileDialog *new_dialog(void)
{
    IFileDialog *pfd = NULL;
    if (FAILED(CoCreateInstance(&CLSID_FileOpenDialog, NULL, CLSCTX_INPROC_SERVER,
                                &IID_IFileOpenDialog, (void **)&pfd)))
        return NULL;
    return pfd;
}

/* ---- AddPlace: which items and placements are accepted ---- */

static void place_row(BOOL save, IShellItem *item, const char *item_name, int place)
{
    IFileDialog *pfd;
    HRESULT hr;
    char in[160];

    pfd = new_dialog();
    if (!pfd) { printf("setup failed\n"); return; }
    sprintf(in, "%s dialog, item %s, placement %ld", save ? "save" : "open",
            item_name, (long)place);
    hr = IFileDialog_AddPlace(pfd, item, (FDAP)place);
    show("IFileDialog::AddPlace", in, hr, "");
    IFileDialog_Release(pfd);
}

static void twice_row(IShellItem *item, const char *item_name)
{
    IFileDialog *pfd;
    HRESULT hr;
    char in[160];

    pfd = new_dialog();
    if (!pfd) { printf("setup failed\n"); return; }
    hr = IFileDialog_AddPlace(pfd, item, FDAP_TOP);
    show("IFileDialog::AddPlace", "open dialog, item top", hr, "");
    hr = IFileDialog_AddPlace(pfd, item, FDAP_TOP);
    sprintf(in, "open dialog, item %s, top again", item_name);
    show("IFileDialog::AddPlace", in, hr, "");
    IFileDialog_Release(pfd);
}

/* ---- IFileDialogCustomize: a dialog with a push button (1), a combo (2)
   with one item (1), a check button (3) and a visual group (4) ---- */

static IFileDialogCustomize *new_customize(IFileDialog **ppfd)
{
    IFileDialog *pfd;
    IFileDialogCustomize *c = NULL;

    pfd = new_dialog();
    if (!pfd) return NULL;
    if (FAILED(IFileDialog_QueryInterface(pfd, &IID_IFileDialogCustomize, (void **)&c))) {
        IFileDialog_Release(pfd);
        return NULL;
    }
    IFileDialogCustomize_AddPushButton(c, 1, L"pb");
    IFileDialogCustomize_AddComboBox(c, 2);
    IFileDialogCustomize_AddControlItem(c, 2, 1, L"it");
    IFileDialogCustomize_AddCheckButton(c, 3, L"cb", FALSE);
    IFileDialogCustomize_StartVisualGroup(c, 4, L"grp");
    IFileDialogCustomize_EndVisualGroup(c);
    *ppfd = pfd;
    return c;
}

static void free_customize(IFileDialogCustomize *c, IFileDialog *pfd)
{
    IFileDialogCustomize_Release(c);
    IFileDialog_Release(pfd);
}

/* op: 0 SetControlItemState, 1 GetControlItemState, 2 RemoveControlItem,
   3 AddControlItem, 4 GetControlState, 5 SetControlState,
   6 GetSelectedControlItem, 7 SetSelectedControlItem */
static void cust_row(int op, DWORD ctl, DWORD item)
{
    IFileDialog *pfd;
    IFileDialogCustomize *c;
    HRESULT hr = E_FAIL;
    CDCONTROLSTATEF st = (CDCONTROLSTATEF)0xdeadbeef;
    DWORD sel = 0xdeadbeef;
    char in[96], out[64] = "";
    const char *fn = "";

    c = new_customize(&pfd);
    if (!c) { printf("setup failed\n"); return; }
    sprintf(in, "control %lu, item %lu", (unsigned long)ctl, (unsigned long)item);

    switch (op) {
    case 0:
        fn = "IFileDialogCustomize::SetControlItemState";
        hr = IFileDialogCustomize_SetControlItemState(c, ctl, item, CDCS_ENABLED | CDCS_VISIBLE);
        break;
    case 1:
        fn = "IFileDialogCustomize::GetControlItemState";
        hr = IFileDialogCustomize_GetControlItemState(c, ctl, item, &st);
        if (SUCCEEDED(hr)) sprintf(out, "state 0x%lx", (unsigned long)st);
        else sprintf(out, "state %s", (unsigned long)st == 0xdeadbeef ? "untouched" : "changed");
        break;
    case 2:
        fn = "IFileDialogCustomize::RemoveControlItem";
        hr = IFileDialogCustomize_RemoveControlItem(c, ctl, item);
        break;
    case 3:
        fn = "IFileDialogCustomize::AddControlItem";
        hr = IFileDialogCustomize_AddControlItem(c, ctl, item, L"x");
        break;
    case 4:
        fn = "IFileDialogCustomize::GetControlState";
        hr = IFileDialogCustomize_GetControlState(c, ctl, &st);
        if (SUCCEEDED(hr)) sprintf(out, "state 0x%lx", (unsigned long)st);
        else sprintf(out, "state %s", (unsigned long)st == 0xdeadbeef ? "untouched" : "changed");
        break;
    case 5:
        fn = "IFileDialogCustomize::SetControlState";
        hr = IFileDialogCustomize_SetControlState(c, ctl, CDCS_ENABLED | CDCS_VISIBLE);
        break;
    case 6:
        fn = "IFileDialogCustomize::GetSelectedControlItem";
        hr = IFileDialogCustomize_GetSelectedControlItem(c, ctl, &sel);
        if (SUCCEEDED(hr)) sprintf(out, "selected %lu", (unsigned long)sel);
        else sprintf(out, "selected %s", sel == 0xdeadbeef ? "untouched" : "changed");
        break;
    case 7:
        fn = "IFileDialogCustomize::SetSelectedControlItem";
        hr = IFileDialogCustomize_SetSelectedControlItem(c, ctl, item);
        break;
    }
    show(fn, in, hr, out);
    free_customize(c, pfd);
}

int main(void)
{
    HANDLE h;
    wchar_t tmp[MAX_PATH];
    BOOL save;

    setvbuf(stdout, NULL, _IONBF, 0);
    CoInitializeEx(NULL, COINIT_APARTMENTTHREADED);

    SHGetKnownFolderItem(&FOLDERID_Desktop, 0, NULL, &IID_IShellItem, (void **)&desk);
    SHGetKnownFolderItem(&FOLDERID_ControlPanelFolder, 0, NULL, &IID_IShellItem, (void **)&cpanel);

    GetTempPathW(MAX_PATH, tmp);
    wsprintfW(file_path, L"%sr8itemdlgb_%lu.txt", tmp, (unsigned long)GetCurrentProcessId());
    h = CreateFileW(file_path, GENERIC_WRITE, 0, NULL, CREATE_NEW, FILE_ATTRIBUTE_NORMAL, NULL);
    if (h != INVALID_HANDLE_VALUE) CloseHandle(h);
    SHCreateItemFromParsingName(file_path, NULL, &IID_IShellItem, (void **)&file);

    if (!desk || !cpanel || !file) {
        printf("setup failed\n");
        return 1;
    }

    for (save = FALSE; save <= TRUE; save++) {
        place_row(save, file, "file", FDAP_BOTTOM);
        place_row(save, file, "file", FDAP_TOP);
        place_row(save, cpanel, "control panel", FDAP_TOP);
        place_row(save, cpanel, "control panel", FDAP_BOTTOM);
        place_row(save, desk, "desktop", -1);
        place_row(save, desk, "desktop", 0x7fffffff);
    }
    twice_row(desk, "desktop");

    cust_row(0, 99, 1);
    cust_row(0, 2, 77);
    cust_row(0, 1, 1);
    cust_row(1, 1, 1);
    cust_row(1, 3, 1);
    cust_row(1, 4, 1);
    cust_row(1, 2, 77);
    cust_row(1, 99, 1);
    cust_row(2, 99, 1);
    cust_row(2, 2, 77);
    cust_row(3, 3, 1);
    cust_row(3, 4, 1);
    cust_row(4, 99, 0);
    cust_row(4, 3, 0);
    cust_row(5, 99, 0);
    cust_row(6, 99, 1);
    cust_row(6, 2, 0);
    cust_row(7, 99, 1);
    cust_row(7, 2, 77);

    if (file) IShellItem_Release(file);
    if (cpanel) IShellItem_Release(cpanel);
    if (desk) IShellItem_Release(desk);
    DeleteFileW(file_path);
    CoUninitialize();
    printf("done\n");
    return 0;
}
