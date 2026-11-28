// meteo.m -- CDebris, CRipple, CMeteoOne, CMeteos
#include "game/CDebris.h"
#include "game/CRipple.h"
#include "game/CMeteoOne.h"
#include "game/CMeteos.h"
#include "game/CCore.h"
#include "game/CCircle.h"
#include "game/CSfx.h"
#include "game/Enhancements.h"
#include "game/Globals.h"
#include "game/mathlib.h"

// Static data of meteo.m
static float* const mat_specular_24577 = (float*)NTDATA(0x17be0);  // CRipple draw
static float* const C_197 = (float*)NTDATA(0x17bf0);               // {0,0,0}
static float* const C_196 = (float*)NTDATA(0x17bfc);               // {0,1,0}
static float* const meteoParams = (float*)NTDATA(0x18fec);         // per level: {launch interval, speed}
static uint8_t* const cdata_24452 = (uint8_t*)NTDATA(0x1930c);     // CDebris colors (3)
static float* const vdata_24451 = (float*)NTDATA(0x1931c);         // CDebris triangle
static float* const mat_specular_25209 = (float*)NTDATA(0x19340);  // drawCursor
static float* const mat_red_25208 = (float*)NTDATA(0x19350);
static float* const mat_blue_25207 = (float*)NTDATA(0x19360);
static uint8_t* const cubeColor_25257 = (uint8_t*)NTDATA(0x19370);  // [type][4 RGBA]
static float* const cubeVertices_25256 = (float*)NTDATA(0x19390);   // 6 faces x 4 verts
static uint8_t* const cdata_25294 = (uint8_t*)NTDATA(0x194b0);      // drawCrash colors (4)
static float* const vdata_25293 = (float*)NTDATA(0x194c0);          // drawCrash quad
// newtonica.m globals referenced through the non-lazy pointers 0x18014 / 0x18018
static float* const MAT_DIFFUSE = (float*)NTDATA(0x17cc0);
static float* const MAT_SPECULAR = (float*)NTDATA(0x17ca0);

static const double PI = 3.141592653589793;

// ================================================================ CDebris

// -[CDebris init]  0x3754
CDebris* CDebris::init() { return this; }

// -[CDebris initParam]  0x377c
void CDebris::initParam() { mStat = 0; }

// -[CDebris create:]  0x378c
void CDebris::create(Vec3 pos) {
    mStat = 1;
    mPos = pos;
    float f;
    f = (float)((int)(ios_random() % 1000) - 500);
    f = f / 1e+03f;
    f = f / 3e+01f;
    mSpd.x = f;
    f = (float)((int)(ios_random() % 1000) - 500);
    f = f / 1e+03f;
    f = f / 3e+01f;
    mSpd.z = f;
    f = (float)((int)(ios_random() % 1000) - 500);
    f = f / 1e+03f;
    f = f / 3e+01f;
    mSpd.y = f;
    float m = VECMag(&mPos);
    Vec3 t;
    VECAdd(&mPos, &mSpd, &t);
    float m2 = VECMag(&t);
    if (m > m2) {  // flip the sign bits: always fly outward
        mSpd.x = -mSpd.x;
        mSpd.y = -mSpd.y;
        mSpd.z = -mSpd.z;
    }
    f = (float)((int)(ios_random() % 1000) - 500);
    f = f / 1e+03f;
    f = f * 0.5f;
    mAxis.x = f;
    f = (float)((int)(ios_random() % 1000) - 500);
    f = f / 1e+03f;
    f = f * 0.5f;
    mAxis.y = f;
    f = (float)((int)(ios_random() % 1000) - 500);
    f = f / 1e+03f;
    f = f * 0.5f;
    mAxis.z = f;
    VECNormalize(&mAxis, &mAxis);
    mRot[0] = 0.0f;
    double d = (double)((int)(ios_random() % 3) + 6);
    d = d * PI;
    d = d / 180.0;
    mRot[1] = (float)d;
    f = (float)(int)(ios_random() % 60);
    f = f / 1e+02f;
    f = f + 1.0f;
    mAlpha[0] = f;
}

// -[CDebris calc]  0x3998
void CDebris::calc() {
    if (mStat == 0) return;
    float f;
    f = mSpd.x + mSpd.x;
    mPos.x = f + mPos.x;
    f = mSpd.y + mSpd.y;
    mPos.y = f + mPos.y;
    f = mSpd.z + mSpd.z;
    mPos.z = f + mPos.z;
    mRot[0] = mRot[0] + mRot[1];
    mAlpha[0] = mAlpha[0] - 0.02f;
    if (mAlpha[0] < 0.0f) {
        mAlpha[0] = 0.0f;
        mStat = 0;
    }
    mAlpha[1] = mAlpha[0];
    if (mAlpha[1] > 1.0f) mAlpha[1] = 1.0f;
    double d = (double)mAlpha[1];
    d = d * 1.5707963267948966;
    d = d + 1.5707963267948966;
    f = sinf((float)d);
    f = f * -0.2f;
    f = f + 0.2f;
    float mT[16], mS[16], mQ[16], mTS[16], q[4];
    MTXTrans(mT, mPos.x, mPos.y, mPos.z);
    MTXScale(mS, f, f, f);
    QUATRotAxisRad(q, &mAxis.x, mRot[0]);
    MTXQuat(mQ, q);
    MTXConcat(mT, mS, mTS);
    MTXConcat(mTS, mQ, mRotMtx);
}

// -[CDebris draw]  0x3b30
void CDebris::draw() {
    if (mStat == 0) return;
    glPushMatrix();
    glMultMatrixf(mRotMtx);
    glVertexPointer(3, GL_FLOAT, 0, vdata_24451);
    glColorPointer(4, GL_UNSIGNED_BYTE, 0, cdata_24452);
    glDrawArrays(GL_TRIANGLES, 0, 3);
    glPopMatrix();
}

// -[CDebris stat]  0x3b90
unsigned CDebris::stat() { return mStat; }

// -[CDebris setStat:]  0x3b9c
void CDebris::setStat(unsigned s) { mStat = s; }

// ================================================================ CRipple

// -[CRipple init]  0x3ba8
CRipple* CRipple::init() {
    CCircline::init();  // [super init]
    return this;
}

// -[CRipple initParam]  0x3bd0
void CRipple::initParam() { mColor.a = 0.0f; }

// -[CRipple create::::]  0x3be4
void CRipple::create(float spd, uint8_t r, uint8_t g, uint8_t b) {
    mSpd = spd;
    mAlpha = 2.0f;
    mColor.r = (float)(unsigned)r / 255.0f;
    mColor.g = (float)(unsigned)g / 255.0f;
    mColor.b = (float)(unsigned)b / 255.0f;
    mColor.a = 1.0f;
}

// -[CRipple calc]  0x3c74
void CRipple::calc() {
    float a = mAlpha;
    if (a > 0.0f) {
        a = a + -2.0f * mSpd;
        mAlpha = a;
        if (a < 0.0f) mAlpha = 0.0f;
        float f = mAlpha;
        if (!std::isunordered(f, 1.0f) && !(f <= 1.0f)) f = 1.0f;
        mColor.a = sinf(f);
    }
}

// -[CRipple draw]  0x3d10
void CRipple::draw() {
    if (mAlpha > 0.0f) {
        glMaterialfv(GL_FRONT_AND_BACK, GL_DIFFUSE, &mColor.r);
        glMaterialfv(GL_FRONT_AND_BACK, GL_SPECULAR, mat_specular_24577);
        float f = 2.0f - mAlpha;
        f = f * 0.5f;
        double d = (double)f;
        d = d * PI;
        d = d * 0.5;
        f = sinf((float)d);
        f = f + f;
        f = f + 0.85f;
        glPushMatrix();
        glScalef(f, f, f);
        CCircline::draw();  // [super draw]
        glPopMatrix();
    }
}

// -[CRipple color]  0x3de0
Color4f CRipple::color() { return mColor; }

// -[CRipple setColor:]  0x3e14
void CRipple::setColor(Color4f c) { mColor = c; }

// ================================================================ CMeteoOne

// -[CMeteoOne init:]  0x3e44
CMeteoOne* CMeteoOne::init(CCore* core) {
    mCorePtr = core;
    mCircle = (CCircle*)(new CCircle())->init();
    for (int i = 0; i < 8; i++) mDebris[i] = (CDebris*)(new CDebris())->init();
    mRipple[0] = (CRipple*)(new CRipple())->init();
    return this;
}

// -[CMeteoOne initParam]  0x3f00
void CMeteoOne::initParam() {
    mStat = 5;
    mAlpha = 0.0f;
    for (int i = 0; i < 8; i++) mDebris[i]->initParam();
}

// -[CMeteoOne dealloc]  0x3f50
void CMeteoOne::dealloc() {
    for (int i = 0; i < 8; i++) objc_release(mDebris[i]);
    objc_release(mRipple[0]);
    objc_release(mCircle);
}

// -[CMeteoOne settexture:]  0x3fd0
void CMeteoOne::settexture(Texture2D** tex) {
    mTexture[0] = tex[0];
    mTexture[1] = tex[1];
    mTexture[2] = tex[2];
}

// -[CMeteoOne reset:]  0x3ff0  (the argument is unused)
void CMeteoOne::reset(unsigned a1) {
    (void)a1;
    mStat = 1;
    mPos.x = sinf(mRadian);
    mPos.y = cosf(mRadian);
    mPos.z = 1.0f;
    VECNormalize(&mPos, &mPos);
    mDist = 5.0f;
    int lv = mCorePtr ? mCorePtr->level() : 0;
    float f = meteoParams[lv * 2 + 1] / 3.0f;
    f = 1.0f / f;
    mSpd = f * 0.02f;
    mPos.x = mPos.x * mDist;
    mPos.y = mPos.y * mDist;
    mPos.z = mPos.z * mDist;
    f = (float)((int)(ios_random() % 1000) - 500);
    mAxis.x = f / 1e+03f;
    f = (float)((int)(ios_random() % 1000) - 500);
    mAxis.y = f / 1e+03f;
    f = (float)((int)(ios_random() % 1000) - 500);
    mAxis.z = f / 1e+03f;
    VECNormalize(&mAxis, &mAxis);
    mRot[0] = 0.0f;
    double d = (double)((int)(ios_random() % 9) + 6);
    d = d * PI;
    d = d / 180.0;
    mRot[1] = (float)d;
    mRot[2] = 0x1.aceeap-3f;  // 0x3e567750 0.20943952f
    mSize = 0.2f;
    mAlpha = 0.0f;
    mBlink = 0x5a;
}

// -[CMeteoOne calc]  0x41e8
// (reconstructed from the disassembly: Ghidra lost the __switch16 on mStat)
int CMeteoOne::calc() {
    int ret;
    unsigned hit;
    switch (mStat) {
    case 0:  // waiting to be launched
        if (!mCorePtr->isActive() || mCorePtr->isDead()) {
            ret = 0;
            goto tail;
        }
        reset(0);
        ret = 1;
        goto moving;
    case 1:
        ret = 0;
        goto moving;
    case 2: {  // hit an OK panel: spin and shrink until the ripple has faded
        mRot[0] = mRot[0] + mRot[1];
        mRot[2] = (float)((double)mRot[2] + 0.10471975511965977);
        mSize = mSize - 0.015f;
        if (!(mSize <= 0.0f)) {
            ret = 0;
            goto tail;
        }
        mSize = 0.0f;
        Color4f c = mRipple[0]->color();
        if (c.a > 0.0f) {
            ret = 0;
            goto tail;
        }
        mStat = 5;
        ret = 0;
        goto tail;
    }
    case 3:
    case 4:  // crashed: fade out, wait for the debris
        mAlpha = mAlpha - 0.04f;
        if (!(mAlpha <= 0.0f)) {
            ret = 0;
            goto tail;
        }
        mAlpha = 0.0f;
        for (int i = 0; i < 8; i++) {
            if (mDebris[i]->stat() != 0) {
                ret = 0;
                goto tail;
            }
        }
        mStat = 5;
        ret = 0;
        goto tail;
    default:
        ret = 0;
        goto tail;
    }

moving: {
    float d = VECMag(&mPos);
    d = d + -2.0f * mSpd;
    hit = mCorePtr->check(&mPos, mType);
    if (!(hit & 2)) {
        if (!mCorePtr->isActive() || mCorePtr->isLevelUp() || mCorePtr->isDead()) hit = 4;
    }
    if (hit & 2) {
        if (hit & 1) {
            mStat = 2;
            if (mCorePtr->life() <= 1e+02f) {
                if (mType == 1)
                    mRipple[0]->create(0.02f, 0xda, 0, 0x3d);
                else
                    mRipple[0]->create(0.02f, 0x41, 0, 0xd6);
            }
            if (sfx) sfx->play_position(3, mPos);
            ret = -1;
            mBlink = 0x5a;
            goto tail;
        }
        mStat = 4;
        mAlpha = 1.0f;
        for (int i = 0; i < 8; i++) mDebris[i]->create(mPos);
        if (sfx) sfx->play_position_volume(4, mPos, 0.5f);
        ret = -1;
    } else if (hit & 4) {
        mStat = 3;
        mAlpha = 1.0f;
        for (int i = 0; i < 8; i++) mDebris[i]->create(mPos);
        ret = -1;
    } else {
        Vec3 n;
        VECNormalize(&mPos, &n);
        mPos.x = d * n.x;
        mPos.y = d * n.y;
        mPos.z = d * n.z;
        mDist = d;
        mRot[0] = mRot[0] + mRot[1];
        mRot[2] = (float)((double)mRot[2] + 0.10471975511965977);
    }
    if (hit & 1)
        mBlink = 0x5a;
    else
        mBlink = (mBlink + 0x18) % 360;
}

tail:
    if (mStat != 5) {
        float mT[16], mS[16], mQ[16], mTS[16], q[4];
        MTXTrans(mT, mPos.x, mPos.y, mPos.z);
        MTXScale(mS, mSize, mSize, mSize);
        QUATRotAxisRad(q, &mAxis.x, mRot[0]);
        MTXQuat(mQ, q);
        MTXConcat(mT, mS, mTS);
        MTXConcat(mTS, mQ, mMtx[0]);
        float f = sinf((float)((double)mAlpha * PI));
        f = f * 6.0f;
        f = f + 6.0f;
        f = f * 0.2f;
        MTXScale(mS, f, f, f);
        MTXConcat(mT, mS, mMtx[1]);
        if (VECMag(&mPos) >= mCorePtr->size()) {
            // cursor: a small diamond on the core surface below the meteor
            float k = mCorePtr->size();
            k = k * 0.85f;
            k = k + 0.13f;
            Vec3 c;
            VECNormalize(&mPos, &c);
            c.x = k * c.x;
            c.y = k * c.y;
            c.z = k * c.z;
            Vec3 a = {C_196[0], C_196[1], C_196[2]};
            Vec3 b = {C_197[0], C_197[1], C_197[2]};
            Vec3 vert, v1, v2;
            float m[16];
            VECGetVertical(&a.x, &b.x, &c.x, &vert.x);
            VECNormalize(&vert, &vert);
            QUATRotAxisRad(q, &c.x, mRot[2]);
            MTXQuat(m, q);
            MTXMultVec(m, &vert, &v1);
            QUATRotAxisRad(q, &c.x, (float)((double)mRot[2] - 1.5707963267948966));
            MTXQuat(m, q);
            MTXMultVec(m, &vert, &v2);
            VECNormalize(&v2, &v2);
            Vec3* v = mCursor.vdata;
            v[0].x = -0.12f * v1.x + c.x;
            v[0].y = -0.12f * v1.y + c.y;
            v[0].z = -0.12f * v1.z + c.z;
            v[1].x = 0.12f * v2.x + c.x;
            v[1].y = 0.12f * v2.y + c.y;
            v[1].z = 0.12f * v2.z + c.z;
            v[2].x = 0.12f * v1.x + c.x;
            v[2].y = 0.12f * v1.y + c.y;
            v[2].z = 0.12f * v1.z + c.z;
            v[3].x = -0.12f * v2.x + c.x;
            v[3].y = -0.12f * v2.y + c.y;
            v[3].z = -0.12f * v2.z + c.z;
            v[4] = v[0];
            float dist = VECDistance(&mPos, &c);
            dist = dist / -5.0f;
            mCursor.alpha = dist + 1.0f;
            if (mCursor.alpha < 0.0f) mCursor.alpha = 0.0f;
        }
        for (int i = 0; i < 8; i++) mDebris[i]->calc();
        mRipple[0]->calc();
    }
    return ret;
}

// -[CMeteoOne draw]  0x49bc
void CMeteoOne::draw() {
    unsigned s = mStat;
    if (s != 0 && s != 5) {
        if (s == 1) {
            drawCursor();
            drawCube();
        }
        if (mStat == 2) drawCube();
        if (mStat - 3U < 2) drawCrash();
        drawDebris();
        drawRipple();
    }
}

// -[CMeteoOne drawCursor]  0x4a3c
void CMeteoOne::drawCursor() {
    if (mStat != 1) return;
    float m = VECMag(&mPos);
    if (!(m >= mCorePtr->size())) return;
    float* mat = mat_blue_25207;
    float f;
    if (mType == 1) {
        f = sinf((float)((double)mBlink * PI / 180.0));
        mat = mat_red_25208;
    } else {
        f = sinf((float)((double)mBlink * PI / 180.0));
    }
    f = f * 0.3f;
    f = f + 0.7f;
    f = f * mCursor.alpha;
    mat[3] = f;
    glMaterialfv(GL_FRONT_AND_BACK, GL_DIFFUSE, mat);
    glMaterialfv(GL_FRONT_AND_BACK, GL_SPECULAR, mat_specular_25209);
    glVertexPointer(3, GL_FLOAT, 0, mCursor.vdata);
    glDrawArrays(GL_TRIANGLE_FAN, 0, 4);
    float* mat2 = (mType == 1) ? mat_red_25208 : mat_blue_25207;
    mat2[3] = mCursor.alpha;
    glMaterialfv(GL_FRONT_AND_BACK, GL_DIFFUSE, mat2);
    glDrawArrays(GL_LINE_STRIP, 0, 5);
}

// ENHANCEMENT highContrastMeteors (not in the original): an outline of the cube edges, bright red
// or light blue, and on red meteors also the face diagonals, so the two kinds differ in shape as
// well as colour. Called inside drawCube's matrix; all touched GL state is restored.
static void drawCubeOutline(unsigned type) {
    glPushAttrib(GL_ENABLE_BIT | GL_CURRENT_BIT | GL_LINE_BIT | GL_DEPTH_BUFFER_BIT);
    glPushClientAttrib(GL_CLIENT_VERTEX_ARRAY_BIT);
    glDisable(GL_LIGHTING);
    glDisable(GL_TEXTURE_2D);
    glDisable(GL_CULL_FACE);
    glEnable(GL_BLEND);
    glDepthMask(GL_FALSE);
    glDisableClientState(GL_COLOR_ARRAY);
    glDisableClientState(GL_NORMAL_ARRAY);
    glDisableClientState(GL_TEXTURE_COORD_ARRAY);
    glEnableClientState(GL_VERTEX_ARRAY);
    if (type == 1) glColor4f(1.0f, 0.25f, 0.2f, 1.0f);
    else glColor4f(0.45f, 0.8f, 1.0f, 1.0f);
    glLineWidth(2.0f);
    static const GLubyte loop[4] = {0, 1, 3, 2};  // strip order -> outline order
    static const GLubyte diag[4] = {0, 3, 1, 2};
    for (int face = 0; face < 6; face++) {
        glVertexPointer(3, GL_FLOAT, 0, cubeVertices_25256 + face * 12);
        glDrawElements(GL_LINE_LOOP, 4, GL_UNSIGNED_BYTE, loop);
        if (type == 1) glDrawElements(GL_LINES, 4, GL_UNSIGNED_BYTE, diag);
    }
    glPopClientAttrib();
    glPopAttrib();
}

// -[CMeteoOne drawCube]  0x4b88
void CMeteoOne::drawCube() {
    if (mStat - 1U < 2) {
        glPushMatrix();
        glMultMatrixf(mMtx[0]);
        for (int face = 0; face < 6; face++) {
            glVertexPointer(3, GL_FLOAT, 0, cubeVertices_25256 + face * 12);
            glColorPointer(4, GL_UNSIGNED_BYTE, 0, cubeColor_25257 + mType * 16);
            if (mTexture[mType]) mTexture[mType]->draw();
        }
        if (enh().highContrastMeteors) drawCubeOutline(mType);
        glPopMatrix();
    }
}

// -[CMeteoOne drawCrash]  0x4c18
void CMeteoOne::drawCrash() {
    if (mStat - 3U < 2 && !(mAlpha == 0.0f)) {
        glPushMatrix();
        glMultMatrixf(mMtx[1]);
        glTexEnvi(GL_TEXTURE_ENV, GL_TEXTURE_ENV_MODE, mStat == 3 ? GL_MODULATE : GL_BLEND);
        uint8_t a = (uint8_t)(unsigned)(255.0f * mAlpha);
        // ENHANCEMENT reduceFlashing: the white crash glow of -[CMeteoOne drawCrash] 0x4c18 at 30 %
        if (enh().reduceFlashing) a = (uint8_t)(unsigned)(255.0f * mAlpha * 0.3f);
        cdata_25294[15] = a;
        cdata_25294[11] = a;
        cdata_25294[7] = a;
        cdata_25294[3] = a;
        glVertexPointer(3, GL_FLOAT, 0, vdata_25293);
        glColorPointer(4, GL_UNSIGNED_BYTE, 0, cdata_25294);
        if (mTexture[2]) mTexture[2]->draw();
        glPopMatrix();
    }
}

// -[CMeteoOne drawDebris]  0x4ce8
void CMeteoOne::drawDebris() {
    for (int i = 0; i < 8; i++) mDebris[i]->draw();
}

// -[CMeteoOne drawRipple]  0x4d1c
void CMeteoOne::drawRipple() { mRipple[0]->draw(); }

// -[CMeteoOne gatherSaveInfo:]  0x4d38
void CMeteoOne::gatherSaveInfo(MeteoSaveInfo* info) {
    info->stat = mStat;
    info->type = mType;
    info->dist = mDist;
    info->spd = mSpd;
    info->pos = mPos;
    info->axis = mAxis;
    info->rot[0] = mRot[0];
    info->rot[1] = mRot[1];
    info->rot[2] = mRot[2];
    info->size = mSize;
}

// -[CMeteoOne restoreSaveInfo:]  0x4db4
void CMeteoOne::restoreSaveInfo(MeteoSaveInfo* info) {
    mStat = info->stat;
    mType = info->type;
    mDist = info->dist;
    mSpd = info->spd;
    mPos = info->pos;
    mAxis = info->axis;
    mRot[0] = info->rot[0];
    mRot[1] = info->rot[1];
    mRot[2] = info->rot[2];
    mSize = info->size;
}

// -[CMeteoOne pos]  0x4e34
Vec3 CMeteoOne::pos() { return mPos; }
// -[CMeteoOne radian]  0x4e64
float CMeteoOne::radian() { return mRadian; }
// -[CMeteoOne setRadian:]  0x4e70
void CMeteoOne::setRadian(float r) { mRadian = r; }
// -[CMeteoOne spd]  0x4e7c
float CMeteoOne::spd() { return mSpd; }
// -[CMeteoOne setSpd:]  0x4e88
void CMeteoOne::setSpd(float s) { mSpd = s; }
// -[CMeteoOne dist]  0x4e94
float CMeteoOne::dist() { return mDist; }
// -[CMeteoOne setDist:]  0x4ea0
void CMeteoOne::setDist(float d) { mDist = d; }
// -[CMeteoOne type]  0x4eac
unsigned CMeteoOne::type() { return mType; }
// -[CMeteoOne setType:]  0x4eb8
void CMeteoOne::setType(unsigned t) { mType = t; }
// -[CMeteoOne stat]  0x4ec4
unsigned CMeteoOne::stat() { return mStat; }
// -[CMeteoOne setStat:]  0x4ed0
void CMeteoOne::setStat(unsigned s) { mStat = s; }

// ================================================================ CMeteos

static inline unsigned texName(Texture2D* t) { return t ? t->name() : 0; }  // [nil name] == 0

// -[CMeteos init:]  0x4edc
CMeteos* CMeteos::init(CCore* core) {
    mTexture[0] = Texture2D::initWithImage("meteo_newblue.png");
    glBindTexture(GL_TEXTURE_2D, texName(mTexture[0]));
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
    mTexture[1] = Texture2D::initWithImage("meteo_red.png");
    glBindTexture(GL_TEXTURE_2D, texName(mTexture[1]));
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
    mTexture[2] = Texture2D::initWithImage("particle.png");
    glBindTexture(GL_TEXTURE_2D, texName(mTexture[2]));
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    mCorePtr = core;
    for (int i = 0; i < 8; i++) mMeteo[i] = (CMeteoOne*)(new CMeteoOne())->init(core);
    return this;
}

// -[CMeteos initParam]  0x50cc
void CMeteos::initParam() {
    for (int i = 0; i < 8; i++) {
        mMeteo[i]->settexture(mTexture);
        mMeteo[i]->initParam();
    }
    mCount = 0;
    mRadian = -0x1.921fb6p-1f;  // 0xbf490fdb -0.7853982f
    for (int i = 4; i != 0; i--) {
        float f = (float)((double)mRadian + 1.5707963267948966);
        mRadian = fmodf(f, 0x1.921fb6p+2f);  // 0x40c90fdb 6.2831855f
    }
    mLaunch = 1;
}

// -[CMeteos dealloc]  0x5178
void CMeteos::dealloc() {
    for (int i = 0; i < 3; i++) objc_release(mTexture[i]);
    for (int i = 0; i < 8; i++) objc_release(mMeteo[i]);
}

// -[CMeteos setLaunch]  0x51f4
void CMeteos::setLaunch() { mLaunch = 1; }

// -[CMeteos setLaunchTimer:]  0x5204
void CMeteos::setLaunchTimer(float t) {
    mLaunch = -1;
    mLaunchTimer = NSTimer::scheduledTimerWithTimeInterval((double)t, [this] { setLaunch(); }, false);
}

// -[CMeteos calc]  0x525c
void CMeteos::calc() {
    for (int i = 0; i < 8; i++) mMeteo[i]->calc();
    if (!mCorePtr->isActive()) return;
    if (mLaunch == -1 && mCorePtr->isDead()) {
        if (mLaunchTimer && mLaunchTimer->isValid()) mLaunchTimer->invalidate();
        mLaunch = 0;
    }
    if (mLaunch != 1) return;
    if (!mCorePtr->isActive() || mCorePtr->isLevelUp() || mCorePtr->isDead()) {
        mCount = 0;
        double d = (double)(int)(ios_random() % 360);
        d = d * PI;
        d = d / 180.0;
        mRadian = (float)d;
    }
    if (!mCorePtr->isDead()) {
        for (int i = 0; i < 8; i++) {
            CMeteoOne* m = mMeteo[i];
            if (m->stat() == 5) {
                m->setStat(0);
                m->setType(((unsigned)ios_random() & 1) ^ 1);
                m->setRadian(mRadian);
                m->calc();
                mCount = mCount + 1;
                if (mCount < 4) {
                    float f = (float)((double)mRadian + 1.5707963267948966);
                    mRadian = fmodf(f, 0x1.921fb6p+2f);
                } else {
                    mCount = 0;
                    double r = (double)mRadian;
                    double d = (double)((int)(ios_random() % 300) + 30);
                    d = d * PI;
                    d = d / 180.0;
                    mRadian = (float)(r + d);
                }
                setLaunchTimer(meteoParams[mCorePtr->level() * 2]);
                return;
            }
        }
    } else {
        mLaunch = 0;
    }
}

// -[CMeteos draw]  0x5504
void CMeteos::draw() {
    glEnable(GL_DEPTH_TEST);
    glEnable(GL_LIGHTING);
    glEnable(GL_BLEND);
    glCullFace(GL_BACK);
    glDisableClientState(GL_NORMAL_ARRAY);
    glDisableClientState(GL_COLOR_ARRAY);
    glDisableClientState(GL_TEXTURE_COORD_ARRAY);
    glDisable(GL_TEXTURE_2D);
    glLineWidth(2.0f);
    // cursors: only the nearest meteor on each launch direction shows one
    for (int i = 0; i < 8; i++) {
        if (mMeteo[i]->stat() != 1) continue;
        float di = mMeteo[i]->dist();
        bool hidden = false;
        for (int j = 0; j < 8; j++) {
            if (i != j && mMeteo[j]->stat() == 1) {
                float rj = mMeteo[j]->radian();
                float ri = mMeteo[i]->radian();
                if (!(rj != ri)) {
                    if (di > mMeteo[j]->dist()) {
                        hidden = true;
                        break;
                    }
                }
            }
        }
        if (!hidden) mMeteo[i]->drawCursor();
    }
    glMaterialfv(GL_FRONT_AND_BACK, GL_DIFFUSE, MAT_DIFFUSE);
    glMaterialfv(GL_FRONT_AND_BACK, GL_SPECULAR, MAT_SPECULAR);
    glDisable(GL_LIGHTING);
    glDisable(GL_BLEND);
    glDisableClientState(GL_NORMAL_ARRAY);
    glEnableClientState(GL_COLOR_ARRAY);
    glEnableClientState(GL_TEXTURE_COORD_ARRAY);
    glEnable(GL_TEXTURE_2D);
    glTexEnvi(GL_TEXTURE_ENV, GL_TEXTURE_ENV_MODE, GL_MODULATE);
    for (int i = 0; i < 8; i++) mMeteo[i]->drawCube();
    glDisable(GL_DEPTH_TEST);
    glEnable(GL_BLEND);
    glDisableClientState(GL_NORMAL_ARRAY);
    glEnableClientState(GL_COLOR_ARRAY);
    for (int i = 0; i < 8; i++) mMeteo[i]->drawCrash();
    glEnable(GL_DEPTH_TEST);
    glEnable(GL_LIGHTING);
    glDisable(GL_BLEND);
    glDisable(GL_CULL_FACE);
    glDisableClientState(GL_TEXTURE_COORD_ARRAY);
    glDisable(GL_TEXTURE_2D);
    for (int i = 0; i < 8; i++) mMeteo[i]->drawDebris();
    glDisable(GL_DEPTH_TEST);
    glEnable(GL_BLEND);
    glEnable(GL_CULL_FACE);
    glLineWidth(3.0f);
    for (int i = 0; i < 8; i++) mMeteo[i]->drawRipple();
    glMaterialfv(GL_FRONT_AND_BACK, GL_DIFFUSE, MAT_DIFFUSE);
    glMaterialfv(GL_FRONT_AND_BACK, GL_SPECULAR, MAT_SPECULAR);
}

// -[CMeteos gatherSaveInfo:]  0x57a4
void CMeteos::gatherSaveInfo(MeteosSaveInfo* info) {
    info->count = mCount % 4;
    info->radian = mRadian;
    info->launch = mLaunch;
    for (int i = 0; i < 8; i++) mMeteo[i]->gatherSaveInfo(&info->meteo[i]);
}

// -[CMeteos restoreSaveInfo:]  0x581c
void CMeteos::restoreSaveInfo(MeteosSaveInfo* info) {
    mCount = info->count;
    mRadian = info->radian;
    mLaunch = info->launch;
    for (int i = 0; i < 8; i++) {
        if (info->meteo[i].stat == 1) mMeteo[i]->restoreSaveInfo(&info->meteo[i]);
    }
    if (mLaunch == -1) setLaunchTimer(meteoParams[mCorePtr->level() * 2]);
}
