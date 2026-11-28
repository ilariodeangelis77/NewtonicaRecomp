// vec.c / mtx.c / quat.c (Field System's GameCube-SDK-style math, adapted to 4x4 column-major GL
// matrices). Reconstructed from the binary; operation order kept exactly (single precision).
#include "game/mathlib.h"
#include <cmath>

// vec.c 0x2304.. -------------------------------------------------------------------------------
void VECAdd(const float* a, const float* b, float* ab) {  // _VECAdd
    ab[0] = a[0] + b[0];
    ab[1] = a[1] + b[1];
    ab[2] = a[2] + b[2];
}

void VECNormalize(const float* src, float* unit) {  // _VECNormalize
    float x = src[0], y = src[1], z = src[2];
    float m = x * x + y * y;
    m = m + z * z;
    m = sqrtf(m);
    float r = 1.0f / m;
    unit[0] = x * r;
    unit[1] = r * y;
    unit[2] = r * z;
}

void VECCrossProduct(const float* a, const float* b, float* axb) {  // _VECCrossProduct
    float ay = a[1], bz = b[2], az = a[2], by = b[1], bx = b[0], ax = a[0];
    float x = ay * bz - az * by;
    float y = az * bx - bz * ax;
    float z = by * ax - ay * bx;
    axb[0] = x;
    axb[1] = y;
    axb[2] = z;
}

float VECMag(const float* v) {  // _VECMag
    float s = v[0] * v[0] + v[1] * v[1];
    s = s + v[2] * v[2];
    return sqrtf(s);
}

float VECDistance(const float* a, const float* b) {  // _VECDistance
    float dx = a[0] - b[0], dy = a[1] - b[1], dz = a[2] - b[2];
    float s = dx * dx + dy * dy;
    s = s + dz * dz;
    return sqrtf(s);
}

// Normal of the plane through a, b, c, lying in the plane and perpendicular to (b - c).
void VECGetVertical(const float* a, const float* b, const float* c, float* out) {  // _VECGetVertical
    float bc[3] = {b[0] - c[0], b[1] - c[1], b[2] - c[2]};
    float ba[3] = {b[0] - a[0], b[1] - a[1], b[2] - a[2]};
    float n[3];
    VECCrossProduct(ba, bc, n);
    VECCrossProduct(bc, n, out);
}

// mtx.c ----------------------------------------------------------------------------------------
void MTXCopy(const float* src, float* dst) {  // _MTXCopy
    if (src != dst)
        for (int i = 0; i < 16; i++) dst[i] = src[i];
}

// ab = a * b for affine column-major matrices (b's bottom row is ignored, a's 4th row kept).
void MTXConcat(const float* a, const float* b, float* ab) {  // _MTXConcat
    float tmp[16];
    float* m = (ab != a && ab != b) ? ab : tmp;
    for (int r = 0; r < 4; r++) {
        for (int c = 0; c < 4; c++) {
            float v = a[r] * b[c * 4 + 0] + a[4 + r] * b[c * 4 + 1];
            v = v + a[8 + r] * b[c * 4 + 2];
            if (c == 3) v = v + a[12 + r];
            m[c * 4 + r] = v;
        }
    }
    if (m == tmp) MTXCopy(tmp, ab);
}

void MTXTrans(float* m, float x, float y, float z) {  // _MTXTrans
    for (int i = 0; i < 16; i++) m[i] = 0.0f;
    m[0] = m[5] = m[10] = m[15] = 1.0f;
    m[12] = x;
    m[13] = y;
    m[14] = z;
}

void MTXScale(float* m, float x, float y, float z) {  // _MTXScale
    for (int i = 0; i < 16; i++) m[i] = 0.0f;
    m[0] = x;
    m[5] = y;
    m[10] = z;
    m[15] = 1.0f;
}

// GameCube MTXRotTrig semantics (axis 'x'/'X', 'y'/'Y', 'z'/'Z'), column-major GL layout.
void MTXRotTrig(float* m, char axis, float s, float c) {  // _MTXRotTrig
    for (int i = 0; i < 16; i++) m[i] = 0.0f;
    m[15] = 1.0f;
    switch (axis) {
    case 'x': case 'X':
        m[0] = 1.0f; m[5] = c; m[9] = -s; m[6] = s; m[10] = c;
        break;
    case 'y': case 'Y':
        m[0] = c; m[8] = s; m[5] = 1.0f; m[2] = -s; m[10] = c;
        break;
    case 'z': case 'Z':
        m[0] = c; m[4] = -s; m[1] = s; m[5] = c; m[10] = 1.0f;
        break;
    default:
        break;
    }
}

void MTXRotRad(float* m, char axis, float rad) {  // _MTXRotRad
    float s = sinf(rad);
    float c = cosf(rad);
    MTXRotTrig(m, axis, s, c);
}

void MTXQuat(float* m, const float* q) {  // _MTXQuat
    float x = q[0], y = q[1], z = q[2], w = q[3];
    float n = x * x + y * y;
    n = n + z * z;
    n = n + w * w;
    float s = 2.0f / n;
    float xs = x * s, ys = y * s, zs = z * s;
    float wx = w * xs, wy = w * ys, wz = w * zs;
    float xx = x * xs, xy = x * ys, xz = x * zs;
    float yy = y * ys, yz = y * zs, zz = z * zs;
    m[0] = 1.0f - (yy + zz);
    m[4] = xy - wz;
    m[12] = 0.0f;
    m[8] = wy + xz;
    m[1] = wz + xy;
    m[5] = 1.0f - (xx + zz);
    m[13] = 0.0f;
    m[9] = yz - wx;
    m[2] = xz - wy;
    m[6] = wx + yz;
    m[14] = 0.0f;
    m[3] = 0.0f;
    m[7] = 0.0f;
    m[11] = 0.0f;
    m[15] = 1.0f;
    m[10] = 1.0f - (xx + yy);
}

// View matrix (camera at `cam`, looking at `target`).
void MTXLookAt(float* m, const float* cam, const float* up, const float* target) {  // _MTXLookAt
    float look[3] = {cam[0] - target[0], cam[1] - target[1], cam[2] - target[2]};
    VECNormalize(look, look);
    float right[3], vup[3];
    VECCrossProduct(up, look, right);
    VECNormalize(right, right);
    VECCrossProduct(look, right, vup);
    m[4] = right[1];
    m[0] = right[0];
    m[8] = right[2];
    float d = cam[0] * right[0] + cam[1] * right[1];
    d = d + cam[2] * right[2];
    m[1] = vup[0];
    m[12] = -d;
    m[5] = vup[1];
    m[9] = vup[2];
    d = cam[0] * vup[0] + cam[1] * vup[1];
    d = d + cam[2] * vup[2];
    m[2] = look[0];
    m[13] = -d;
    m[6] = look[1];
    m[10] = look[2];
    d = cam[0] * look[0] + cam[1] * look[1];
    d = d + cam[2] * look[2];
    m[14] = -d;
    m[3] = 0.0f;
    m[7] = 0.0f;
    m[11] = 0.0f;
    m[15] = 1.0f;
}

void MTXMultVec(const float* m, const float* src, float* dst) {  // _MTXMultVec
    float x = src[0], y = src[1], z = src[2];
    float ry = x * m[1] + y * m[5];
    ry = ry + z * m[9];
    ry = ry + m[13];
    float rz = x * m[2] + y * m[6];
    rz = rz + z * m[10];
    rz = rz + m[14];
    float rx = x * m[0] + y * m[4];
    rx = rx + z * m[8];
    rx = rx + m[12];
    dst[0] = rx;
    dst[1] = ry;
    dst[2] = rz;
}

// quat.c ---------------------------------------------------------------------------------------
void QUATRotAxisRad(float* q, const float* axis, float rad) {  // _QUATRotAxisRad
    float a[3];
    VECNormalize(axis, a);
    float h = rad * 0.5f;
    float s = sinf(h);
    float c = cosf(h);
    q[0] = s * a[0];
    q[1] = s * a[1];
    q[3] = c;
    q[2] = s * a[2];
}
