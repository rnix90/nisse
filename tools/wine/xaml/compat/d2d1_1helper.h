// SPDX-License-Identifier: MIT
// d2d1_1helper.h: mingw-w64's, and the matrix it lacks (N-927t)
#pragma once
#include <d2d1_1.h>
#include_next <d2d1_1helper.h>
namespace D2D1 {
struct Matrix4x4F : public D2D1_MATRIX_4X4_F {
    static const Matrix4x4F *ReinterpretBaseType(const D2D1_MATRIX_4X4_F *m) { return static_cast<const Matrix4x4F *>(m); }
    static Matrix4x4F *ReinterpretBaseType(D2D1_MATRIX_4X4_F *m) { return static_cast<Matrix4x4F *>(m); }
    bool operator==(const Matrix4x4F &o) const { return !memcmp(this, &o, sizeof(*this)); }
    bool operator!=(const Matrix4x4F &o) const { return !(*this == o); }
    Matrix4x4F operator*(const Matrix4x4F &o) const { Matrix4x4F r; r.SetProduct(*this, o); return r; }
    void SetProduct(const Matrix4x4F &a, const Matrix4x4F &b)
    {
        float r[4][4]; for (int i = 0; i < 4; i++) for (int j = 0; j < 4; j++) { r[i][j] = 0; for (int k = 0; k < 4; k++) r[i][j] += a.m[i][k] * b.m[k][j]; }
        memcpy(this->m, r, sizeof(r));
    }
};
}
