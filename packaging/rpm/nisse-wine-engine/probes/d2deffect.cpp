/* d2deffect.cpp: what the effects of Direct2D make of a picture (N-927q). nisse's own probe; SPDX-License-Identifier: LGPL-2.1-or-later
 * x86_64-w64-mingw32-g++ -static d2deffect.cpp -o d2deffect.exe -ld3d11 -ld2d1 -ldxgi -lole32 -luuid
 * Each effect is drawn from two small pictures, and 64 pixels of the result are compared with what Windows made of them (d2deffect.h, written with "d2deffect.exe record"). A graphics card may be a
 * little off, so a difference of 4 of 255 counts as none; for blurs it is 9, as Windows takes a cheaper kernel
 * than the true one, and for Brightness and HighlightsShadows, which are only approximated, 9 and 20.  Dissolve is not here: its points are random. */
#define _WIN32_WINNT 0x0a00
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <initguid.h>
#include <windows.h>
#include <d3d11.h>
#include <d2d1_1.h>
#include "d2deffect.h"

struct Prop { int index, count; char kind; float v[20]; UINT32 u; };
static Prop V_(int i, int n, const float *v) { Prop p = {}; p.index = i; p.count = n; p.kind = 'v'; memcpy(p.v, v, n * sizeof(float)); return p; }
#define V(i, ...) ([] { static const float a[] = { __VA_ARGS__ }; return V_(i, sizeof(a) / 4, a); }())
static Prop F(int i, float f) { Prop p = {}; p.index = i; p.count = 1; p.kind = 'v'; p.v[0] = f; return p; }
static Prop U(int i, UINT32 u) { Prop p = {}; p.index = i; p.kind = 'u'; p.u = u; return p; }
static Prop T(int i, UINT32 u) { return U(i, u); }
struct Case { const char *name, *what; GUID id; int inputs; Prop p[7]; };
static const GUID K_2DAffineTransform = {0x6AA97485, 0x6354, 0x4cfc, {0x90, 0x8C, 0xE4, 0xA7, 0x4F, 0x62, 0xC9, 0x6C}};
static const GUID K_3DTransform = {0xe8467b04, 0xec61, 0x4b8a, {0xb5, 0xde, 0xd4, 0xd7, 0x3d, 0xeb, 0xea, 0x5a}};
static const GUID K_3DPerspectiveTransform = {0xC2844D0B, 0x3D86, 0x46e7, {0x85, 0xBA, 0x52, 0x6C, 0x92, 0x40, 0xF3, 0xFB}};
static const GUID K_ArithmeticComposite = {0xfc151437, 0x049a, 0x4784, {0xa2, 0x4a, 0xf1, 0xc4, 0xda, 0xf2, 0x09, 0x87}};
static const GUID K_AlphaMask = {0xc80ecff0, 0x3fd5, 0x4f05, {0x83, 0x28, 0xc5, 0xd1, 0x72, 0x4b, 0x4f, 0x0a}};
static const GUID K_Atlas = {0x913e2be4, 0xfdcf, 0x4fe2, {0xa5, 0xf0, 0x24, 0x54, 0xf1, 0x4f, 0xf4, 0x8}};
static const GUID K_Blend = {0x81c5b77b, 0x13f8, 0x4cdd, {0xad, 0x20, 0xc8, 0x90, 0x54, 0x7a, 0xc6, 0x5d}};
static const GUID K_Border = {0x2A2D49C0, 0x4ACF, 0x43c7, {0x8C, 0x6A, 0x7C, 0x4A, 0x27, 0x87, 0x4D, 0x27}};
static const GUID K_Brightness = {0x8cea8d1e, 0x77b0, 0x4986, {0xb3, 0xb9, 0x2f, 0x0c, 0x0e, 0xae, 0x78, 0x87}};
static const GUID K_ChromaKey = {0x74C01F5B, 0x2A0D, 0x408C, {0x88, 0xE2, 0xC7, 0xA3, 0xC7, 0x19, 0x77, 0x42}};
static const GUID K_ColorManagement = {0x1A28524C, 0xFDD6, 0x4AA4, {0xAE, 0x8F, 0x83, 0x7E, 0xB8, 0x26, 0x7B, 0x37}};
static const GUID K_ColorMatrix = {0x921F03D6, 0x641C, 0x47DF, {0x85, 0x2D, 0xB4, 0xBB, 0x61, 0x53, 0xAE, 0x11}};
static const GUID K_Composite = {0x48fc9f51, 0xf6ac, 0x48f1, {0x8b, 0x58, 0x3b, 0x28, 0xac, 0x46, 0xf7, 0x6d}};
static const GUID K_Contrast = {0xb648a78a, 0x0ed5, 0x4f80, {0xa9, 0x4a, 0x8e, 0x82, 0x5a, 0xca, 0x6b, 0x77}};
static const GUID K_ConvolveMatrix = {0x407f8c08, 0x5533, 0x4331, {0xa3, 0x41, 0x23, 0xcc, 0x38, 0x77, 0x84, 0x3e}};
static const GUID K_Crop = {0xE23F7110, 0x0E9A, 0x4324, {0xAF, 0x47, 0x6A, 0x2C, 0x0C, 0x46, 0xF3, 0x5B}};
static const GUID K_CrossFade = {0x12f575e8, 0x4db1, 0x485f, {0x9a, 0x84, 0x03, 0xa0, 0x7d, 0xd3, 0x82, 0x9f}};
static const GUID K_DirectionalBlur = {0x174319a6, 0x58e9, 0x49b2, {0xbb, 0x63, 0xca, 0xf2, 0xc8, 0x11, 0xa3, 0xdb}};
static const GUID K_DiscreteTransfer = {0x90866fcd, 0x488e, 0x454b, {0xaf, 0x06, 0xe5, 0x04, 0x1b, 0x66, 0xc3, 0x6c}};
static const GUID K_DisplacementMap = {0xedc48364, 0x417,  0x4111, {0x94, 0x50, 0x43, 0x84, 0x5f, 0xa9, 0xf8, 0x90}};
static const GUID K_DistantDiffuse = {0x3e7efd62, 0xa32d, 0x46d4, {0xa8, 0x3c, 0x52, 0x78, 0x88, 0x9a, 0xc9, 0x54}};
static const GUID K_DistantSpecular = {0x428c1ee5, 0x77b8, 0x4450, {0x8a, 0xb5, 0x72, 0x21, 0x9c, 0x21, 0xab, 0xda}};
static const GUID K_PointDiffuse = {0xb9e303c3, 0xc08c, 0x4f91, {0x8b, 0x7b, 0x38, 0x65, 0x6b, 0xc4, 0x8c, 0x20}};
static const GUID K_PointSpecular = {0x09c3ca26, 0x3ae2, 0x4f09, {0x9e, 0xbc, 0xed, 0x38, 0x65, 0xd5, 0x3f, 0x22}};
static const GUID K_SpotDiffuse = {0x818a1105, 0x7932, 0x44f4, {0xaa, 0x86, 0x08, 0xae, 0x7b, 0x2f, 0x2c, 0x93}};
static const GUID K_SpotSpecular = {0xedae421e, 0x7654, 0x4a37, {0x9d, 0xb8, 0x71, 0xac, 0xc1, 0xbe, 0xb3, 0xc1}};
static const GUID K_DpiCompensation = {0x6c26c5c7, 0x34e0, 0x46fc, {0x9c, 0xfd, 0xe5, 0x82, 0x37, 0x6,  0xe2, 0x28}};
static const GUID K_EdgeDetection = {0xEFF583CA, 0xCB07, 0x4AA9, {0xAC, 0x5D, 0x2C, 0xC4, 0x4C, 0x76, 0x46, 0x0F}};
static const GUID K_Emboss = {0xb1c5eb2b, 0x0348, 0x43f0, {0x81, 0x07, 0x49, 0x57, 0xca, 0xcb, 0xa2, 0xae}};
static const GUID K_Exposure = {0xb56c8cfa, 0xf634, 0x41ee, {0xbe, 0xe0, 0xff, 0xa6, 0x17, 0x10, 0x60, 0x04}};
static const GUID K_Flood = {0x61c23c20, 0xae69, 0x4d8e, {0x94, 0xcf, 0x50, 0x07, 0x8d, 0xf6, 0x38, 0xf2}};
static const GUID K_GammaTransfer = {0x409444c4, 0xc419, 0x41a0, {0xb0, 0xc1, 0x8c, 0xd0, 0xc0, 0xa1, 0x8e, 0x42}};
static const GUID K_GaussianBlur = {0x1feb6d69, 0x2fe6, 0x4ac9, {0x8c, 0x58, 0x1d, 0x7f, 0x93, 0xe7, 0xa6, 0xa5}};
static const GUID K_Grayscale = {0x36DDE0EB, 0x3725, 0x42E0, {0x83, 0x6D, 0x52, 0xFB, 0x20, 0xAE, 0xE6, 0x44}};
static const GUID K_HighlightsShadows = {0xCADC8384, 0x323F, 0x4C7E, {0xA3, 0x61, 0x2E, 0x2B, 0x24, 0xDF, 0x6E, 0xE4}};
static const GUID K_HueRotation = {0x0f4458ec, 0x4b32, 0x491b, {0x9e, 0x85, 0xbd, 0x73, 0xf4, 0x4d, 0x3e, 0xb6}};
static const GUID K_HueToRgb = {0x7b78a6bd, 0x0141, 0x4def, {0x8a, 0x52, 0x63, 0x56, 0xee, 0x0c, 0xbd, 0xd5}};
static const GUID K_RgbToHue = {0x23f3e5ec, 0x91e8, 0x4d3d, {0xad, 0x0a, 0xaf, 0xad, 0xc1, 0x00, 0x4a, 0xa1}};
static const GUID K_Invert = {0xe0c3784d, 0xcb39, 0x4e84, {0xb6, 0xfd, 0x6b, 0x72, 0xf0, 0x81, 0x02, 0x63}};
static const GUID K_LinearTransfer = {0xad47c8fd, 0x63ef, 0x4acc, {0x9b, 0x51, 0x67, 0x97, 0x9c, 0x03, 0x6c, 0x06}};
static const GUID K_LuminanceToAlpha = {0x41251ab7, 0x0beb, 0x46f8, {0x9d, 0xa7, 0x59, 0xe9, 0x3f, 0xcc, 0xe5, 0xde}};
static const GUID K_Morphology = {0xeae6c40d, 0x626a, 0x4c2d, {0xbf, 0xcb, 0x39, 0x10, 0x01, 0xab, 0xe2, 0x02}};
static const GUID K_Opacity = {0x811d79a4, 0xde28, 0x4454, {0x80, 0x94, 0xc6, 0x46, 0x85, 0xf8, 0xbd, 0x4c}};
static const GUID K_OpacityMetadata = {0x6c53006a, 0x4450, 0x4199, {0xaa, 0x5b, 0xad, 0x16, 0x56, 0xfe, 0xce, 0x5e}};
static const GUID K_Posterize = {0x2188945e, 0x33a3, 0x4366, {0xb7, 0xbc, 0x08, 0x6b, 0xd0, 0x2d, 0x08, 0x84}};
static const GUID K_Premultiply = {0x06eab419, 0xdeed, 0x4018, {0x80, 0xd2, 0x3e, 0x1d, 0x47, 0x1a, 0xde, 0xb2}};
static const GUID K_UnPremultiply = {0xfb9ac489, 0xad8d, 0x41ed, {0x99, 0x99, 0xbb, 0x63, 0x47, 0xd1, 0x10, 0xf7}};
static const GUID K_Saturation = {0x5cb2d9cf, 0x327d, 0x459f, {0xa0, 0xce, 0x40, 0xc0, 0xb2, 0x08, 0x6b, 0xf7}};
static const GUID K_Scale = {0x9daf9369, 0x3846, 0x4d0e, {0xa4, 0x4e, 0xc,  0x60, 0x79, 0x34, 0xa5, 0xd7}};
static const GUID K_Sepia = {0x3a1af410, 0x5f1d, 0x4dbe, {0x84, 0xdf, 0x91, 0x5d, 0xa7, 0x9b, 0x71, 0x53}};
static const GUID K_Shadow = {0xC67EA361, 0x1863, 0x4e69, {0x89, 0xDB, 0x69, 0x5D, 0x3E, 0x9A, 0x5B, 0x6B}};
static const GUID K_Sharpen = {0xC9B887CB, 0xC5FF, 0x4DC5, {0x97, 0x79, 0x27, 0x3D, 0xCF, 0x41, 0x7C, 0x7D}};
static const GUID K_Straighten = {0x4da47b12, 0x79a3, 0x4fb0, {0x82, 0x37, 0xbb, 0xc3, 0xb2, 0xa4, 0xde, 0x08}};
static const GUID K_TableTransfer = {0x5bf818c3, 0x5e43, 0x48cb, {0xb6, 0x31, 0x86, 0x83, 0x96, 0xd6, 0xa1, 0xd4}};
static const GUID K_TemperatureTint = {0x89176087, 0x8AF9, 0x4A08, {0xAE, 0xB1, 0x89, 0x5F, 0x38, 0xDB, 0x17, 0x66}};
static const GUID K_Tile = {0xB0784138, 0x3B76, 0x4bc5, {0xB1, 0x3B, 0x0F, 0xA2, 0xAD, 0x02, 0x65, 0x9F}};
static const GUID K_Tint = {0x36312b17, 0xf7dd, 0x4014, {0x91, 0x5d, 0xff, 0xca, 0x76, 0x8c, 0xf2, 0x11}};
static const GUID K_Turbulence = {0xCF2BB6AE, 0x889A, 0x4ad7, {0xBA, 0x29, 0xA2, 0xFD, 0x73, 0x2C, 0x9F, 0xC9}};
static const GUID K_Vignette = {0xc00c40be, 0x5e67, 0x4ca3, {0x95, 0xb4, 0xf4, 0xb0, 0x2c, 0x11, 0x51, 0x35}};
static const GUID K_YCbCr = {0x99503cc1, 0x66c7, 0x45c9, {0xa8, 0x75, 0x8a, 0xd8, 0xa7, 0x91, 0x44, 0x01}};
static const GUID K_WhiteLevelAdjustment = {0x44a1cadb, 0x6cdd, 0x4818, {0x8f, 0xf4, 0x26, 0xc1, 0xcf, 0xe9, 0x5b, 0xdb}};
static const Case cases[] = {
    { "2DAffineTransform", "2=1.5,0,0,0.5,2,3", K_2DAffineTransform, 1, {V(2, 1.5f, 0.0f, 0.0f, 0.5f, 2.0f, 3.0f)} },
    { "2DAffineTransform", "0=0 2=2,0,0,2,-8,-8", K_2DAffineTransform, 1, {U(0, 0), V(2, 2.0f, 0.0f, 0.0f, 2.0f, -8.0f, -8.0f)} },
    { "2DAffineTransform", "1=1 2=1,0.25,0,1,0,0", K_2DAffineTransform, 1, {U(1, 1), V(2, 1.0f, 0.25f, 0.0f, 1.0f, 0.0f, 0.0f)} },
    { "3DTransform", "2=1,0,0,0,0,1,0,0,0,0,1,0,3,2,0,1", K_3DTransform, 1, {V(2, 1.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 0.0f, 3.0f, 2.0f, 0.0f, 1.0f)} },
    { "3DPerspectiveTransform", "2=100 3=8,8 7=0,45,0", K_3DPerspectiveTransform, 1, {F(2, 100.0f), V(3, 8.0f, 8.0f), V(7, 0.0f, 45.0f, 0.0f)} },
    { "3DPerspectiveTransform", "2=50 3=8,8 4=1,2,3 5=4,0,-5 6=8,8,0 7=20,30,10", K_3DPerspectiveTransform, 1, {F(2, 50.0f), V(3, 8.0f, 8.0f), V(4, 1.0f, 2.0f, 3.0f), V(5, 4.0f, 0.0f, -5.0f), V(6, 8.0f, 8.0f, 0.0f), V(7, 20.0f, 30.0f, 10.0f)} },
    { "ArithmeticComposite", "0=0.5,0.25,0.5,0.1", K_ArithmeticComposite, 2, {V(0, 0.5f, 0.25f, 0.5f, 0.1f)} },
    { "ArithmeticComposite", "0=0,1,-1,0 1=1", K_ArithmeticComposite, 2, {V(0, 0.0f, 1.0f, -1.0f, 0.0f), T(1, 1)} },
    { "AlphaMask", "", K_AlphaMask, 2, {} },
    { "Atlas", "0=2,2,10,10", K_Atlas, 1, {V(0, 2.0f, 2.0f, 10.0f, 10.0f)} },
    { "Blend", "0=0", K_Blend, 2, {U(0, 0)} },
    { "Blend", "0=1", K_Blend, 2, {U(0, 1)} },
    { "Blend", "0=2", K_Blend, 2, {U(0, 2)} },
    { "Blend", "0=3", K_Blend, 2, {U(0, 3)} },
    { "Blend", "0=5", K_Blend, 2, {U(0, 5)} },
    { "Blend", "0=6", K_Blend, 2, {U(0, 6)} },
    { "Blend", "0=7", K_Blend, 2, {U(0, 7)} },
    { "Blend", "0=8", K_Blend, 2, {U(0, 8)} },
    { "Blend", "0=9", K_Blend, 2, {U(0, 9)} },
    { "Blend", "0=10", K_Blend, 2, {U(0, 10)} },
    { "Blend", "0=11", K_Blend, 2, {U(0, 11)} },
    { "Blend", "0=12", K_Blend, 2, {U(0, 12)} },
    { "Blend", "0=13", K_Blend, 2, {U(0, 13)} },
    { "Blend", "0=14", K_Blend, 2, {U(0, 14)} },
    { "Blend", "0=15", K_Blend, 2, {U(0, 15)} },
    { "Blend", "0=16", K_Blend, 2, {U(0, 16)} },
    { "Blend", "0=17", K_Blend, 2, {U(0, 17)} },
    { "Blend", "0=18", K_Blend, 2, {U(0, 18)} },
    { "Blend", "0=19", K_Blend, 2, {U(0, 19)} },
    { "Blend", "0=20", K_Blend, 2, {U(0, 20)} },
    { "Blend", "0=21", K_Blend, 2, {U(0, 21)} },
    { "Blend", "0=22", K_Blend, 2, {U(0, 22)} },
    { "Blend", "0=23", K_Blend, 2, {U(0, 23)} },
    { "Blend", "0=24", K_Blend, 2, {U(0, 24)} },
    { "Blend", "0=25", K_Blend, 2, {U(0, 25)} },
    { "Border", "0=0 1=0", K_Border, 1, {U(0, 0), U(1, 0)} },
    { "Border", "0=1 1=2", K_Border, 1, {U(0, 1), U(1, 2)} },
    { "Brightness", "0=0.8,1 1=0.2,0.1", K_Brightness, 1, {V(0, 0.8f, 1.0f), V(1, 0.2f, 0.1f)} },
    { "ChromaKey", "0=1,0,0 1=0.2", K_ChromaKey, 1, {V(0, 1.0f, 0.0f, 0.0f), F(1, 0.2f)} },
    { "ChromaKey", "0=0,1,0 1=0.3 2=1 3=1", K_ChromaKey, 1, {V(0, 0.0f, 1.0f, 0.0f), F(1, 0.3f), T(2, 1), T(3, 1)} },
    { "ColorManagement", "", K_ColorManagement, 1, {} },
    { "ColorMatrix", "0=0.5,0,0,0,0.25,1,0,0,0,0,0.5,0,0,0,0,1,0.1,0,0.2,0", K_ColorMatrix, 1, {V(0, 0.5f, 0.0f, 0.0f, 0.0f, 0.25f, 1.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.5f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 0.1f, 0.0f, 0.2f, 0.0f)} },
    { "ColorMatrix", "0=0,0,1,0,0,1,0,0,1,0,0,0,0,0,0,0.5,0,0,0,0.25 1=2 2=1", K_ColorMatrix, 1, {V(0, 0.0f, 0.0f, 1.0f, 0.0f, 0.0f, 1.0f, 0.0f, 0.0f, 1.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.5f, 0.0f, 0.0f, 0.0f, 0.25f), U(1, 2), T(2, 1)} },
    { "Composite", "0=0", K_Composite, 2, {U(0, 0)} },
    { "Composite", "0=1", K_Composite, 2, {U(0, 1)} },
    { "Composite", "0=2", K_Composite, 2, {U(0, 2)} },
    { "Composite", "0=3", K_Composite, 2, {U(0, 3)} },
    { "Composite", "0=4", K_Composite, 2, {U(0, 4)} },
    { "Composite", "0=5", K_Composite, 2, {U(0, 5)} },
    { "Composite", "0=6", K_Composite, 2, {U(0, 6)} },
    { "Composite", "0=7", K_Composite, 2, {U(0, 7)} },
    { "Composite", "0=8", K_Composite, 2, {U(0, 8)} },
    { "Composite", "0=9", K_Composite, 2, {U(0, 9)} },
    { "Composite", "0=10", K_Composite, 2, {U(0, 10)} },
    { "Composite", "0=11", K_Composite, 2, {U(0, 11)} },
    { "Composite", "0=12", K_Composite, 2, {U(0, 12)} },
    { "Contrast", "0=0.5", K_Contrast, 1, {F(0, 0.5f)} },
    { "Contrast", "0=-0.5 1=1", K_Contrast, 1, {F(0, -0.5f), T(1, 1)} },
    { "ConvolveMatrix", "4=0,-1,0,-1,5,-1,0,-1,0", K_ConvolveMatrix, 1, {V(4, 0.0f, -1.0f, 0.0f, -1.0f, 5.0f, -1.0f, 0.0f, -1.0f, 0.0f)} },
    { "ConvolveMatrix", "4=1,1,1,1,1,1,1,1,1 5=9 8=1", K_ConvolveMatrix, 1, {V(4, 1.0f, 1.0f, 1.0f, 1.0f, 1.0f, 1.0f, 1.0f, 1.0f, 1.0f), F(5, 9.0f), T(8, 1)} },
    { "Crop", "0=3,4,11,13", K_Crop, 1, {V(0, 3.0f, 4.0f, 11.0f, 13.0f)} },
    { "Crop", "0=3.5,4.5,11.5,12.5 1=0", K_Crop, 1, {V(0, 3.5f, 4.5f, 11.5f, 12.5f), U(1, 0)} },
    { "CrossFade", "0=0.3", K_CrossFade, 2, {F(0, 0.3f)} },
    { "DirectionalBlur", "0=2 1=0", K_DirectionalBlur, 1, {F(0, 2.0f), F(1, 0.0f)} },
    { "DirectionalBlur", "0=1.5 1=45 3=1", K_DirectionalBlur, 1, {F(0, 1.5f), F(1, 45.0f), U(3, 1)} },
    { "DiscreteTransfer", "0=0,0.5,1 2=1,0", K_DiscreteTransfer, 1, {V(0, 0.0f, 0.5f, 1.0f), V(2, 1.0f, 0.0f)} },
    { "DisplacementMap", "0=8 1=0 2=1", K_DisplacementMap, 2, {F(0, 8.0f), U(1, 0), U(2, 1)} },
    { "DistantDiffuse", "0=45 1=60 2=1 3=4", K_DistantDiffuse, 1, {F(0, 45.0f), F(1, 60.0f), F(2, 1.0f), F(3, 4.0f)} },
    { "DistantSpecular", "0=45 1=60 2=5 3=1 4=4", K_DistantSpecular, 1, {F(0, 45.0f), F(1, 60.0f), F(2, 5.0f), F(3, 1.0f), F(4, 4.0f)} },
    { "PointDiffuse", "0=8,8,20 2=4", K_PointDiffuse, 1, {V(0, 8.0f, 8.0f, 20.0f), F(2, 4.0f)} },
    { "PointSpecular", "0=8,8,20 1=5 3=4", K_PointSpecular, 1, {V(0, 8.0f, 8.0f, 20.0f), F(1, 5.0f), F(3, 4.0f)} },
    { "SpotDiffuse", "0=0,0,20 1=12,12,0 5=4", K_SpotDiffuse, 1, {V(0, 0.0f, 0.0f, 20.0f), V(1, 12.0f, 12.0f, 0.0f), F(5, 4.0f)} },
    { "SpotSpecular", "0=0,0,20 1=12,12,0 6=4", K_SpotSpecular, 1, {V(0, 0.0f, 0.0f, 20.0f), V(1, 12.0f, 12.0f, 0.0f), F(6, 4.0f)} },
    { "DpiCompensation", "", K_DpiCompensation, 1, {} },
    { "EdgeDetection", "0=0.5 1=0", K_EdgeDetection, 1, {F(0, 0.5f), F(1, 0.0f)} },
    { "EdgeDetection", "0=0.8 1=0 2=1 3=1", K_EdgeDetection, 1, {F(0, 0.8f), F(1, 0.0f), U(2, 1), T(3, 1)} },
    { "Emboss", "0=1 1=0", K_Emboss, 1, {F(0, 1.0f), F(1, 0.0f)} },
    { "Exposure", "0=1", K_Exposure, 1, {F(0, 1.0f)} },
    { "Exposure", "0=-0.7", K_Exposure, 1, {F(0, -0.7f)} },
    { "Flood", "0=0.2,0.4,0.6,0.8", K_Flood, 0, {V(0, 0.2f, 0.4f, 0.6f, 0.8f)} },
    { "GammaTransfer", "0=1 1=0.5 2=0 4=0.8 5=2 6=0.1", K_GammaTransfer, 1, {F(0, 1.0f), F(1, 0.5f), F(2, 0.0f), F(4, 0.8f), F(5, 2.0f), F(6, 0.1f)} },
    { "GaussianBlur", "0=1", K_GaussianBlur, 1, {F(0, 1.0f)} },
    { "GaussianBlur", "0=3 2=1", K_GaussianBlur, 1, {F(0, 3.0f), U(2, 1)} },
    { "GaussianBlur", "0=0", K_GaussianBlur, 1, {F(0, 0.0f)} },
    { "Grayscale", "", K_Grayscale, 1, {} },
    { "HighlightsShadows", "0=0.5 1=0.3 2=0.2", K_HighlightsShadows, 1, {F(0, 0.5f), F(1, 0.3f), F(2, 0.2f)} },
    { "HueRotation", "0=90", K_HueRotation, 1, {F(0, 90.0f)} },
    { "HueRotation", "0=200", K_HueRotation, 1, {F(0, 200.0f)} },
    { "HueToRgb", "", K_HueToRgb, 1, {} },
    { "HueToRgb", "0=1", K_HueToRgb, 1, {U(0, 1)} },
    { "RgbToHue", "", K_RgbToHue, 1, {} },
    { "RgbToHue", "0=1", K_RgbToHue, 1, {U(0, 1)} },
    { "Invert", "", K_Invert, 1, {} },
    { "LinearTransfer", "0=0.2 1=0.5 3=0 4=2", K_LinearTransfer, 1, {F(0, 0.2f), F(1, 0.5f), F(3, 0.0f), F(4, 2.0f)} },
    { "LuminanceToAlpha", "", K_LuminanceToAlpha, 1, {} },
    { "Morphology", "0=0 1=3 2=1", K_Morphology, 1, {U(0, 0), U(1, 3), U(2, 1)} },
    { "Morphology", "0=1 1=3 2=5", K_Morphology, 1, {U(0, 1), U(1, 3), U(2, 5)} },
    { "Opacity", "0=0.4", K_Opacity, 1, {F(0, 0.4f)} },
    { "OpacityMetadata", "", K_OpacityMetadata, 1, {} },
    { "Posterize", "0=3 1=2 2=4", K_Posterize, 1, {U(0, 3), U(1, 2), U(2, 4)} },
    { "Premultiply", "", K_Premultiply, 1, {} },
    { "UnPremultiply", "", K_UnPremultiply, 1, {} },
    { "Saturation", "0=0.3", K_Saturation, 1, {F(0, 0.3f)} },
    { "Saturation", "0=1", K_Saturation, 1, {F(0, 1.0f)} },
    { "Scale", "0=0.5,2 2=0", K_Scale, 1, {V(0, 0.5f, 2.0f), U(2, 0)} },
    { "Scale", "0=1.5,1.5 1=8,8 2=1", K_Scale, 1, {V(0, 1.5f, 1.5f), V(1, 8.0f, 8.0f), U(2, 1)} },
    { "Sepia", "0=0.5", K_Sepia, 1, {F(0, 0.5f)} },
    { "Sepia", "0=0.8 1=1", K_Sepia, 1, {F(0, 0.8f), U(1, 1)} },
    { "Shadow", "0=2 1=0.1,0.2,0.5,0.8", K_Shadow, 1, {F(0, 2.0f), V(1, 0.1f, 0.2f, 0.5f, 0.8f)} },
    { "Sharpen", "0=2 1=0.1", K_Sharpen, 1, {F(0, 2.0f), F(1, 0.1f)} },
    { "Straighten", "0=10", K_Straighten, 1, {F(0, 10.0f)} },
    { "TableTransfer", "0=0,1,0.5 4=1,0,1,0.25", K_TableTransfer, 1, {V(0, 0.0f, 1.0f, 0.5f), V(4, 1.0f, 0.0f, 1.0f, 0.25f)} },
    { "TemperatureTint", "0=0.5 1=-0.3", K_TemperatureTint, 1, {F(0, 0.5f), F(1, -0.3f)} },
    { "Tile", "0=2,2,9,9", K_Tile, 1, {V(0, 2.0f, 2.0f, 9.0f, 9.0f)} },
    { "Tint", "0=0.5,1,0.8,1", K_Tint, 1, {V(0, 0.5f, 1.0f, 0.8f, 1.0f)} },
    { "Turbulence", "0=0,0 1=32,32 2=0.1,0.1 3=2 4=0 5=0", K_Turbulence, 0, {V(0, 0.0f, 0.0f), V(1, 32.0f, 32.0f), V(2, 0.1f, 0.1f), U(3, 2), U(4, 0), U(5, 0)} },
    { "Turbulence", "1=16,16 2=0.2,0.05 3=1 4=3 5=1 6=1", K_Turbulence, 0, {V(1, 16.0f, 16.0f), V(2, 0.2f, 0.05f), U(3, 1), U(4, 3), U(5, 1), T(6, 1)} },
    { "Vignette", "1=1 2=0.25", K_Vignette, 1, {F(1, 1.0f), F(2, 0.25f)} },
    { "Morphology", "0=1 1=2 2=4", K_Morphology, 1, {U(0, 1), U(1, 2), U(2, 4)} },
    { "ConvolveMatrix", "4=1,2,3,4,5,6,7,8,9 5=45 6=0.1 7=1,-1 9=1", K_ConvolveMatrix, 1, {V(4, 1.0f, 2.0f, 3.0f, 4.0f, 5.0f, 6.0f, 7.0f, 8.0f, 9.0f), F(5, 45.0f), F(6, 0.1f), V(7, 1.0f, -1.0f), U(9, 1)} },
    { "Turbulence", "0=3,5 1=20,30 2=0.13,0.1 3=3 6=1", K_Turbulence, 0, {V(0, 3.0f, 5.0f), V(1, 20.0f, 30.0f), V(2, 0.13f, 0.1f), U(3, 3), T(6, 1)} },
    { "Straighten", "0=-20 1=1", K_Straighten, 1, {F(0, -20.0f), T(1, 1)} },
    { "Scale", "0=2,1.25 2=2 3=1", K_Scale, 1, {V(0, 2.0f, 1.25f), U(2, 2), U(3, 1)} },
    { "Atlas", "0=4,5,12,16", K_Atlas, 1, {V(0, 4.0f, 5.0f, 12.0f, 16.0f)} },
    { "YCbCr", "", K_YCbCr, 2, {} },
    { "Vignette", "0=0.2,0,0,1 1=0.3 2=0.5", K_Vignette, 1, {V(0, 0.2f, 0.0f, 0.0f, 1.0f), F(1, 0.3f), F(2, 0.5f)} },
    { "WhiteLevelAdjustment", "0=80 1=160", K_WhiteLevelAdjustment, 1, {F(0, 80.0f), F(1, 160.0f)} },
};
#define N 48
static ID2D1DeviceContext *dc; static ID2D1Bitmap1 *a, *b, *target, *read_back;
static ID2D1Bitmap1 *picture(int which)
{
    /* four parts with colors and alpha of their own, each with a slope */
    DWORD px[16 * 16]; for (int y = 0; y < 16; y++) for (int x = 0; x < 16; x++) { int q = (x >= 8) + 2 * (y >= 8), s = (x & 7) * 12 + (y & 7) * 6; int r, g, l, al; if (!which) { r = q == 0 ? 255 - s : q == 3 ? 120 : 20; g = q == 1 ? 80 + s : q == 3 ? 200 - s : 40; l = q == 2 ? 200 : 30 + s; al = q == 2 ? 128 : q == 3 ? 220 : 255; } else { r = 40 + s; g = q & 1 ? 220 : 60; l = q & 2 ? 180 - s : 90; al = q == 1 ? 100 : 255; }
        px[y * 16 + x] = al << 24 | (r * al / 255) << 16 | (g * al / 255) << 8 | (l * al / 255); }
    D2D1_BITMAP_PROPERTIES1 p = {}; p.pixelFormat.format = DXGI_FORMAT_B8G8R8A8_UNORM; p.pixelFormat.alphaMode = D2D1_ALPHA_MODE_PREMULTIPLIED; p.dpiX = p.dpiY = 96; D2D1_SIZE_U z = {16, 16}; ID2D1Bitmap1 *o = NULL; dc->CreateBitmap(z, px, 64, &p, &o); return o;
}
int main(int argc, char **argv)
{
    bool record = argc > 1 && !strcmp(argv[1], "record"), show = argc > 1 && !strcmp(argv[1], "show"); ID3D11Device *dev; IDXGIDevice *dx; ID2D1Factory1 *fac; ID2D1Device *d2; HRESULT hr; setvbuf(stdout, NULL, _IONBF, 0);
    hr = D3D11CreateDevice(NULL, D3D_DRIVER_TYPE_HARDWARE, NULL, D3D11_CREATE_DEVICE_BGRA_SUPPORT, NULL, 0, D3D11_SDK_VERSION, &dev, NULL, NULL); if (FAILED(hr)) { printf("no device\n"); return 1; } dev->QueryInterface(IID_IDXGIDevice, (void **)&dx);
    D2D1CreateFactory(D2D1_FACTORY_TYPE_SINGLE_THREADED, __uuidof(ID2D1Factory1), NULL, (void **)&fac); fac->CreateDevice(dx, &d2); d2->CreateDeviceContext(D2D1_DEVICE_CONTEXT_OPTIONS_NONE, &dc);
    D2D1_BITMAP_PROPERTIES1 p = {}; p.pixelFormat.format = DXGI_FORMAT_B8G8R8A8_UNORM; p.pixelFormat.alphaMode = D2D1_ALPHA_MODE_PREMULTIPLIED; p.dpiX = p.dpiY = 96; p.bitmapOptions = D2D1_BITMAP_OPTIONS_TARGET; D2D1_SIZE_U z = {N, N}; dc->CreateBitmap(z, NULL, 0, &p, &target); p.bitmapOptions = D2D1_BITMAP_OPTIONS_CPU_READ | D2D1_BITMAP_OPTIONS_CANNOT_DRAW; dc->CreateBitmap(z, NULL, 0, &p, &read_back); a = picture(0); b = picture(1); dc->SetTarget(target);
    int n = sizeof(cases) / sizeof(cases[0]), good = 0; if (record) printf("/* what Windows makes of them; written by \"d2deffect.exe record\" */\nstatic const char *const expected[] = {\n");
    for (int i = 0; i < n; i++)
    {
        const Case &c = cases[i]; ID2D1Effect *e = NULL; ID2D1Image *out = NULL; char line[1200], *w = line; hr = dc->CreateEffect(c.id, &e); HRESULT set = 0, end = 0; line[0] = 0;
        if (e) { if (c.inputs > 0) e->SetInput(0, a); if (c.inputs > 1) e->SetInput(1, b); for (auto &q : c.p) { if (!q.kind) continue; HRESULT h = q.kind == 'u' ? e->SetValue(q.index, D2D1_PROPERTY_TYPE_UNKNOWN, (const BYTE *)&q.u, 4) : e->SetValue(q.index, D2D1_PROPERTY_TYPE_UNKNOWN, (const BYTE *)q.v, q.count * 4); if (FAILED(h)) set = h; }
            D2D1_COLOR_F none = {}; D2D1_POINT_2F at = {16, 16}; e->GetOutput(&out); D2D1_RECT_F whole = {-16, -16, N - 16, N - 16}, *part = c.inputs && strcmp(c.name, "Border") && strcmp(c.name, "Tile") ? NULL : &whole; if (part) at.x = at.y = 0; dc->BeginDraw(); dc->Clear(&none); dc->DrawImage(out, &at, part, D2D1_INTERPOLATION_MODE_NEAREST_NEIGHBOR, D2D1_COMPOSITE_MODE_SOURCE_OVER); end = dc->EndDraw(); out->Release(); }
        w += sprintf(w, "%08lx %08lx %08lx", hr, set, end);
        if (e && !end) { D2D1_MAPPED_RECT m; read_back->CopyFromBitmap(NULL, target, NULL); if (!read_back->Map(D2D1_MAP_OPTIONS_READ, &m)) { for (int y = 9; y < 40; y += 4) for (int x = 9; x < 40; x += 4) w += sprintf(w, " %08lx", *(DWORD *)(m.bits + y * m.pitch + x * 4)); read_back->Unmap(); } }
        if (e) e->Release();
        if (record) { printf("    /* %s %s */ \"%s\",\n", c.name, c.what, line); continue; }
        const char *x = i < (int)(sizeof(expected) / sizeof(expected[0])) ? expected[i] : ""; int worst = 0, wrong = 0, slack = strstr(c.name, "Blur") || !strcmp(c.name, "Shadow") || !strcmp(c.name, "Brightness") ? 9 : !strcmp(c.name, "HighlightsShadows") ? 20 : 4; bool same = strlen(x) == strlen(line) && !strncmp(x, line, 26);
        if (same) for (size_t k = 27; k < strlen(x); k += 9) { DWORD u = strtoul(x + k, NULL, 16), v = strtoul(line + k, NULL, 16); int most = 0; for (int s = 0; s < 32; s += 8) { int d = abs((int)(u >> s & 255) - (int)(v >> s & 255)); if (d > most) most = d; } if (most > worst) worst = most; if (most > slack) wrong++; }
        if (same && !wrong) { good++; printf("%s %s: as Windows makes it\n", c.name, c.what); } else if (!same) printf("%s %s: %.26s instead of %.26s\n", c.name, c.what, line, x); else printf("%s %s: %d of 64 pixels are not, by up to %d\n", c.name, c.what, wrong, worst);
        if (show) printf("  got  %s\n  want %s\n", line, x);
    }
    if (record) printf("};\n"); return good == n ? 0 : 1;
}
