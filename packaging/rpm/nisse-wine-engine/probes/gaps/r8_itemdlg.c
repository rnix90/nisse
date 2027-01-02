/* SPDX-License-Identifier: LGPL-2.1-or-later */
#define COBJMACROS
#define INITGUID
#include <windows.h>
#include <shobjidl.h>
#include <shlobj.h>
#include <knownfolders.h>
#include <stdio.h>

static IShellItem *desk, *comp, *file;
static wchar_t file_path[MAX_PATH];

static const char *item_name(int k)
{
    switch (k) {
    case 0: return "NULL";
    case 1: return "desktop";
    case 2: return "computer";
    default: return "file";
    }
}

static IShellItem *item_of(int k)
{
    switch (k) {
    case 1: return desk;
    case 2: return comp;
    case 3: return file;
    default: return NULL;
    }
}

static IFileDialog *make_dialog(BOOL save)
{
    IFileDialog *pfd = NULL;
    HRESULT hr;

    if (save)
        hr = CoCreateInstance(&CLSID_FileSaveDialog, NULL, CLSCTX_INPROC_SERVER,
                              &IID_IFileSaveDialog, (void **)&pfd);
    else
        hr = CoCreateInstance(&CLSID_FileOpenDialog, NULL, CLSCTX_INPROC_SERVER,
                              &IID_IFileOpenDialog, (void **)&pfd);
    if (FAILED(hr)) return NULL;
    return pfd;
}

static void show(const char *fn, const char *in, HRESULT hr, const char *out)
{
    if (out[0])
        printf("%s: %s: 0x%08lx: %s\n", fn, in, (unsigned long)hr, out);
    else
        printf("%s: %s: 0x%08lx\n", fn, in, (unsigned long)hr);
}

/* ---- cause 1: IFileDialogCustomize with control ids that exist or not ---- */

static const char *ctl_op_name[] = {
    "AddControlItem", "GetControlState", "GetControlItemState",
    "SetControlLabel", "SetControlState"
};

static void setup_ctl(IFileDialogCustomize *c, int kind)
{
    switch (kind) {
    case 1: IFileDialogCustomize_AddPushButton(c, 1, L"pb"); break;
    case 2: IFileDialogCustomize_AddComboBox(c, 1); break;
    case 3:
        IFileDialogCustomize_StartVisualGroup(c, 1, L"grp");
        IFileDialogCustomize_EndVisualGroup(c);
        break;
    default: break;
    }
}

static const char *ctl_kind_name[] = { "none", "pushbutton", "combo", "group" };

static void ctl_row(int kind, int op, DWORD id, DWORD item)
{
    IFileDialog *pfd;
    IFileDialogCustomize *c = NULL;
    HRESULT hr = E_FAIL;
    DWORD st = 0xdeadbeef;
    char in[128], out[64] = "";
    char fn[96];

    pfd = make_dialog(FALSE);
    if (!pfd) { printf("setup failed\n"); return; }
    IFileDialog_QueryInterface(pfd, &IID_IFileDialogCustomize, (void **)&c);
    if (!c) { printf("setup failed\n"); IFileDialog_Release(pfd); return; }
    setup_ctl(c, kind);

    sprintf(in, "setup %s, id %lu, item %lu", ctl_kind_name[kind],
            (unsigned long)id, (unsigned long)item);
    sprintf(fn, "IFileDialogCustomize::%s", ctl_op_name[op]);

    switch (op) {
    case 0: hr = IFileDialogCustomize_AddControlItem(c, id, item, L"it"); break;
    case 1:
        hr = IFileDialogCustomize_GetControlState(c, id, (CDCONTROLSTATEF *)&st);
        if (SUCCEEDED(hr)) sprintf(out, "state 0x%lx", (unsigned long)st);
        else sprintf(out, "state %s", st == 0xdeadbeef ? "untouched" : "changed");
        break;
    case 2:
        hr = IFileDialogCustomize_GetControlItemState(c, id, item, (CDCONTROLSTATEF *)&st);
        if (SUCCEEDED(hr)) sprintf(out, "state 0x%lx", (unsigned long)st);
        else sprintf(out, "state %s", st == 0xdeadbeef ? "untouched" : "changed");
        break;
    case 3: hr = IFileDialogCustomize_SetControlLabel(c, id, L"lb"); break;
    case 4: hr = IFileDialogCustomize_SetControlState(c, id, CDCS_ENABLED | CDCS_VISIBLE); break;
    }
    show(fn, in, hr, out);

    IFileDialogCustomize_Release(c);
    IFileDialog_Release(pfd);
}

static void cause1(void)
{
    ctl_row(0, 0, 1, 0);    /* none: add item to a missing control */
    ctl_row(0, 0, 99, 0);
    ctl_row(0, 1, 1, 0);
    ctl_row(0, 1, 99, 0);
    ctl_row(0, 2, 1, 0);
    ctl_row(0, 2, 99, 0);
    ctl_row(0, 3, 1, 0);
    ctl_row(0, 3, 99, 0);
    ctl_row(0, 4, 99, 0);
    ctl_row(1, 0, 1, 0);    /* pushbutton 1 */
    ctl_row(1, 1, 1, 0);
    ctl_row(1, 2, 1, 0);
    ctl_row(1, 3, 1, 0);
    ctl_row(1, 4, 1, 0);
    ctl_row(2, 0, 1, 0);    /* combo 1 */
    ctl_row(2, 0, 1, 5);
    ctl_row(2, 1, 1, 0);
    ctl_row(3, 0, 1, 0);    /* group 1 */
    ctl_row(3, 1, 1, 0);
    ctl_row(3, 3, 1, 0);
    ctl_row(2, 2, 1, 0);    /* combo 1 without items */
    ctl_row(2, 2, 1, 5);
    ctl_row(3, 4, 1, 0);    /* group 1 */
}

/* ---- cause 2: IFileDialog2::SetNavigationRoot and IFileDialog::SetFilter ---- */

static void nav_row(BOOL save, int pre, int a, int b)
{
    IFileDialog *pfd;
    IFileDialog2 *pfd2 = NULL;
    HRESULT hr;
    char in[160];

    pfd = make_dialog(save);
    if (!pfd) { printf("setup failed\n"); return; }
    if (pre) IFileDialog_SetFolder(pfd, desk);
    IFileDialog_QueryInterface(pfd, &IID_IFileDialog2, (void **)&pfd2);
    if (!pfd2) {
        sprintf(in, "%s dialog", save ? "save" : "open");
        show("IFileDialog2::SetNavigationRoot", in, E_NOINTERFACE, "no IFileDialog2");
        IFileDialog_Release(pfd);
        return;
    }

    sprintf(in, "%s dialog, set folder %s, root %s", save ? "save" : "open",
            pre ? "desktop" : "none", item_name(a));
    hr = IFileDialog2_SetNavigationRoot(pfd2, item_of(a));
    show("IFileDialog2::SetNavigationRoot", in, hr, "");

    if (b >= 0) {
        sprintf(in, "%s dialog, set folder %s, root %s then %s",
                save ? "save" : "open", pre ? "desktop" : "none",
                item_name(a), item_name(b));
        hr = IFileDialog2_SetNavigationRoot(pfd2, item_of(b));
        show("IFileDialog2::SetNavigationRoot", in, hr, "");
    }

    IFileDialog2_Release(pfd2);
    IFileDialog_Release(pfd);
}

static void filter_row(BOOL save, BOOL types_first)
{
    IFileDialog *pfd;
    HRESULT hr;
    COMDLG_FILTERSPEC spec = { L"Text", L"*.txt" };
    char in[128];

    pfd = make_dialog(save);
    if (!pfd) { printf("setup failed\n"); return; }
    if (types_first) {
        hr = IFileDialog_SetFileTypes(pfd, 1, &spec);
        if (FAILED(hr)) printf("SetFileTypes setup: 0x%08lx\n", (unsigned long)hr);
    }
    sprintf(in, "%s dialog, file types %s, filter NULL",
            save ? "save" : "open", types_first ? "set" : "none");
    hr = IFileDialog_SetFilter(pfd, NULL);
    show("IFileDialog::SetFilter", in, hr, "");
    IFileDialog_Release(pfd);
}

static void cause2(void)
{
    BOOL save;

    for (save = FALSE; save <= TRUE; save++) {
        nav_row(save, 0, 0, -1);
        nav_row(save, 0, 1, -1);
        nav_row(save, 0, 2, -1);
        nav_row(save, 0, 3, -1);
        nav_row(save, 0, 1, 0);
        nav_row(save, 0, 1, 1);
        nav_row(save, 0, 0, 1);
        nav_row(save, 0, 1, 2);
        nav_row(save, 1, 1, -1);
        nav_row(save, 1, 1, 0);
    }
    filter_row(FALSE, FALSE);
    filter_row(TRUE, FALSE);
    filter_row(FALSE, TRUE);
    filter_row(TRUE, TRUE);
}

/* ---- cause 3: IFileDialog::AddPlace placement values ---- */

static void add_row(BOOL save, int a, int place, int b, int place2)
{
    IFileDialog *pfd;
    HRESULT hr;
    char in[160];

    pfd = make_dialog(save);
    if (!pfd) { printf("setup failed\n"); return; }
    sprintf(in, "%s dialog, item %s, placement %ld", save ? "save" : "open",
            item_name(a), (long)place);
    hr = IFileDialog_AddPlace(pfd, item_of(a), (FDAP)place);
    show("IFileDialog::AddPlace", in, hr, "");
    if (b >= 0) {
        sprintf(in, "%s dialog, item %s, placement %ld then item %s, placement %ld",
                save ? "save" : "open", item_name(a), (long)place,
                item_name(b), (long)place2);
        hr = IFileDialog_AddPlace(pfd, item_of(b), (FDAP)place2);
        show("IFileDialog::AddPlace", in, hr, "");
    }
    IFileDialog_Release(pfd);
}

static void cause3(void)
{
    BOOL save;

    for (save = FALSE; save <= TRUE; save++) {
        add_row(save, 1, 0, -1, 0);
        add_row(save, 1, 1, -1, 0);
        add_row(save, 1, 2, -1, 0);
        add_row(save, 1, 3, -1, 0);
        add_row(save, 1, -1, -1, 0);
        add_row(save, 2, 2, -1, 0);
        add_row(save, 3, 1, -1, 0);
        add_row(save, 1, 1, 2, 2);
    }
    add_row(FALSE, 1, 4, -1, 0);
    add_row(FALSE, 1, 7, -1, 0);
    add_row(FALSE, 1, 0x7fffffff, -1, 0);
    add_row(FALSE, 1, (int)0x80000000, -1, 0);
    add_row(FALSE, 2, 0, -1, 0);
    add_row(FALSE, 2, 1, -1, 0);
    add_row(FALSE, 3, 0, -1, 0);
}

static IShellItem *item_from_path(const wchar_t *path)
{
    IShellItem *p = NULL;
    SHCreateItemFromParsingName(path, NULL, &IID_IShellItem, (void **)&p);
    return p;
}

int main(void)
{
    HANDLE h;
    wchar_t tmp[MAX_PATH];

    setvbuf(stdout, NULL, _IONBF, 0);
    CoInitializeEx(NULL, COINIT_APARTMENTTHREADED);

    SHGetKnownFolderItem(&FOLDERID_Desktop, 0, NULL, &IID_IShellItem, (void **)&desk);
    SHGetKnownFolderItem(&FOLDERID_ComputerFolder, 0, NULL, &IID_IShellItem, (void **)&comp);

    GetTempPathW(MAX_PATH, tmp);
    wsprintfW(file_path, L"%sr8itemdlg_%lu.txt", tmp, (unsigned long)GetCurrentProcessId());
    h = CreateFileW(file_path, GENERIC_WRITE, 0, NULL, CREATE_NEW, FILE_ATTRIBUTE_NORMAL, NULL);
    if (h != INVALID_HANDLE_VALUE) CloseHandle(h);
    file = item_from_path(file_path);

    if (!desk || !comp || !file) {
        printf("setup failed\n");
        return 1;
    }

    cause1();
    cause2();
    cause3();

    if (file) IShellItem_Release(file);
    if (comp) IShellItem_Release(comp);
    if (desk) IShellItem_Release(desk);
    DeleteFileW(file_path);
    CoUninitialize();
    printf("done\n");
    return 0;
}
