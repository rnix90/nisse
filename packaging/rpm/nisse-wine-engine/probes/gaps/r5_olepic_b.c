/* SPDX-License-Identifier: LGPL-2.1-or-later */

#define COBJMACROS
#include <stdio.h>
#include <string.h>
#include <windows.h>
#include <ole2.h>
#include <olectl.h>

/* 1x1 gif, same bytes as Wine's olepicture test */
static const unsigned char gifimage[35] = {
0x47,0x49,0x46,0x38,0x37,0x61,0x01,0x00,0x01,0x00,0x80,0x00,0x00,0xff,0xff,0xff,
0xff,0xff,0xff,0x2c,0x00,0x00,0x00,0x00,0x01,0x00,0x01,0x00,0x00,0x02,0x02,0x44,
0x01,0x00,0x3b
};

/* gif with a four color palette, same bytes as Wine's olepicture test */
static const unsigned char gif4pixel[42] = {
0x47,0x49,0x46,0x38,0x37,0x61,0x02,0x00,0x02,0x00,0xa1,0x00,0x00,0x00,0x00,0x00,
0x39,0x62,0xfc,0xff,0x1a,0xe5,0xff,0xff,0xff,0x2c,0x00,0x00,0x00,0x00,0x02,0x00,
0x02,0x00,0x00,0x02,0x03,0x14,0x16,0x05,0x00,0x3b
};

static IStream *make_stream(const unsigned char *data, unsigned int size)
{
    HGLOBAL hglob = GlobalAlloc(0, size);
    IStream *stream = NULL;
    void *mem = GlobalLock(hglob);

    memcpy(mem, data, size);
    GlobalUnlock(hglob);
    CreateStreamOnHGlobal(hglob, TRUE, &stream);
    return stream;
}

static void show_dib(IPicture *pic, const char *label)
{
    OLE_HANDLE handle = 0;
    DIBSECTION dib;

    IPicture_get_Handle(pic, &handle);
    memset(&dib, 0, sizeof(dib));
    if (!GetObjectA((HGDIOBJ)(UINT_PTR)handle, sizeof(dib), &dib))
    {
        printf("%s not a dib\n", label);
        return;
    }
    printf("%s bit count %u, colors used %lu, colors important %lu\n", label,
           (unsigned int)dib.dsBmih.biBitCount, (unsigned long)dib.dsBmih.biClrUsed,
           (unsigned long)dib.dsBmih.biClrImportant);
}

int main(void)
{
    IStream *stream;
    IDispatch *disp = NULL;
    IPicture *pic = NULL;
    HRESULT hr;
    BOOL keep = FALSE;
    HDC dc, prev_dc = NULL;
    OLE_HANDLE prev_bmp = 0;

    setvbuf(stdout, NULL, _IONBF, 0);

    /* run mode picture asked for as IPictureDisp */
    stream = make_stream(gifimage, sizeof(gifimage));
    hr = OleLoadPicture(stream, sizeof(gifimage), TRUE, &IID_IPictureDisp, (void **)&disp);
    printf("OleLoadPicture: run mode as IPictureDisp, hr %#lx\n", (unsigned long)hr);
    if (SUCCEEDED(hr))
    {
        IDispatch_QueryInterface(disp, &IID_IPicture, (void **)&pic);
        IPicture_get_KeepOriginalFormat(pic, &keep);
        printf("IPicture_get_KeepOriginalFormat: run mode load as IPictureDisp, keep %d\n", (int)keep);
        IPicture_Release(pic);
        IDispatch_Release(disp);
    }
    IStream_Release(stream);

    /* design mode picture asked for as IPictureDisp */
    stream = make_stream(gifimage, sizeof(gifimage));
    hr = OleLoadPicture(stream, sizeof(gifimage), FALSE, &IID_IPictureDisp, (void **)&disp);
    printf("OleLoadPicture: design mode as IPictureDisp, hr %#lx\n", (unsigned long)hr);
    if (SUCCEEDED(hr))
    {
        IDispatch_QueryInterface(disp, &IID_IPicture, (void **)&pic);
        IPicture_get_KeepOriginalFormat(pic, &keep);
        printf("IPicture_get_KeepOriginalFormat: design mode load as IPictureDisp, keep %d\n", (int)keep);
        dc = CreateCompatibleDC(NULL);
        IPicture_SelectPicture(pic, dc, &prev_dc, &prev_bmp);
        printf("IPicture_SelectPicture: design mode load as IPictureDisp, previous dc is null %d\n",
               prev_dc == NULL);
        IPicture_Release(pic);
        IDispatch_Release(disp);
        DeleteDC(dc);
    }
    IStream_Release(stream);

    /* run mode picture through OleLoadPictureEx, asked for as IPictureDisp */
    stream = make_stream(gifimage, sizeof(gifimage));
    hr = OleLoadPictureEx(stream, sizeof(gifimage), TRUE, &IID_IPictureDisp, 32, 32, 0, (void **)&disp);
    printf("OleLoadPictureEx: run mode as IPictureDisp, hr %#lx\n", (unsigned long)hr);
    if (SUCCEEDED(hr))
    {
        IDispatch_QueryInterface(disp, &IID_IPicture, (void **)&pic);
        IPicture_get_KeepOriginalFormat(pic, &keep);
        printf("IPicture_get_KeepOriginalFormat: run mode Ex load as IPictureDisp, keep %d\n", (int)keep);
        IPicture_Release(pic);
        IDispatch_Release(disp);
    }
    IStream_Release(stream);

    /* palette size reported for indexed gif pictures loaded through WIC */
    stream = make_stream(gifimage, sizeof(gifimage));
    hr = OleLoadPicture(stream, sizeof(gifimage), TRUE, &IID_IPicture, (void **)&pic);
    if (SUCCEEDED(hr))
    {
        show_dib(pic, "OleLoadPicture: 1x1 gif, run mode,");
        IPicture_Release(pic);
    }
    IStream_Release(stream);

    stream = make_stream(gif4pixel, sizeof(gif4pixel));
    hr = OleLoadPicture(stream, sizeof(gif4pixel), TRUE, &IID_IPicture, (void **)&pic);
    if (SUCCEEDED(hr))
    {
        show_dib(pic, "OleLoadPicture: four color gif, run mode,");
        IPicture_Release(pic);
    }
    IStream_Release(stream);

    return 0;
}
