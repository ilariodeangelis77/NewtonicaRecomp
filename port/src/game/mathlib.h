// vec.c / mtx.c / quat.c of the original (C functions, original names). Vectors are float[3]
// (or Vec3), matrices float[16] column-major (OpenGL layout), quaternions float[4] (x,y,z,w).
#pragma once
#include "ios/ios.h"

void VECAdd(const float* a, const float* b, float* ab);
void VECNormalize(const float* src, float* unit);
void VECCrossProduct(const float* a, const float* b, float* axb);
float VECMag(const float* v);
float VECDistance(const float* a, const float* b);
void VECGetVertical(const float* a, const float* b, const float* c, float* out);

void MTXCopy(const float* src, float* dst);
void MTXConcat(const float* a, const float* b, float* ab);
void MTXTrans(float* m, float x, float y, float z);
void MTXScale(float* m, float x, float y, float z);
void MTXRotTrig(float* m, char axis, float sinA, float cosA);
void MTXRotRad(float* m, char axis, float rad);
void MTXQuat(float* m, const float* q);
void MTXLookAt(float* m, const float* camPos, const float* up, const float* target);
void MTXMultVec(const float* m, const float* src, float* dst);

void QUATRotAxisRad(float* q, const float* axis, float rad);

// Vec3 convenience overloads (same functions)
inline void VECAdd(const Vec3* a, const Vec3* b, Vec3* ab) { VECAdd(&a->x, &b->x, &ab->x); }
inline void VECNormalize(const Vec3* s, Vec3* u) { VECNormalize(&s->x, &u->x); }
inline void VECCrossProduct(const Vec3* a, const Vec3* b, Vec3* c) { VECCrossProduct(&a->x, &b->x, &c->x); }
inline float VECMag(const Vec3* v) { return VECMag(&v->x); }
inline float VECDistance(const Vec3* a, const Vec3* b) { return VECDistance(&a->x, &b->x); }
inline void MTXMultVec(const float* m, const Vec3* s, Vec3* d) { MTXMultVec(m, &s->x, &d->x); }
