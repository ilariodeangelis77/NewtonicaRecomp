// core.m -- CCore: the geodesic core (92 star panels), its rotation, hit test, life/level/score
#include "game/CCore.h"
#include "game/CCircle.h"
#include "game/CRipple.h"
#include "game/CSfx.h"
#include "game/Enhancements.h"
#include "game/Globals.h"
#include "game/mathlib.h"

// Static data of core.m
static float* const C_94 = (float*)NTDATA(0x17c08);                  // {0,1,0}
static float* const C_93 = (float*)NTDATA(0x17c14);                  // {0,-1,0}
static float* const C_92 = (float*)NTDATA(0x17c20);                  // {0,0,-1}
static float* const C_91 = (float*)NTDATA(0x17c2c);                  // {0,0,1}
static float* const C_85 = (float*)NTDATA(0x17c38);                  // {0,1,0}
static float* const C_122 = (float*)NTDATA(0x17c44);                 // {0,0,0}
static float* const C_121 = (float*)NTDATA(0x17c50);                 // {0,1,0}
static float* const mat_specular_25241 = (float*)NTDATA(0x17c5c);
static float* const light_diffuse_25239 = (float*)NTDATA(0x17c6c);
static float* const C_201 = (float*)NTDATA(0x17c7c);                 // light ambient (4 floats)
static float* const texcoord = (float*)NTDATA(0x19af4);
static float* const vertices = (float*)NTDATA(0x1baf4);
static float* const diffuse = (float*)NTDATA(0x1eaf4);               // Color4f[4] default panel colors
static int* const scoreTable = (int*)NTDATA(0x1eb74);                // per level
static uint8_t* const tindices_24468 = (uint8_t*)NTDATA(0x1ed04);    // dodecahedron faces (12 x 5)
static uint16_t* const tindices_25238 = (uint16_t*)NTDATA(0x1ed40);  // core strip indices (2 x 17)
static uint8_t* const cdata_25236 = (uint8_t*)NTDATA(0x1ed84);       // glow colors (4)
static float* const vdata_25235 = (float*)NTDATA(0x1ed94);           // glow quad
static float* const mat_ambient_25367 = (float*)NTDATA(0x1edc4);     // Color4f[2]
static float* const mat_diffuse_25366 = (float*)NTDATA(0x1ede4);
// newtonica.m globals (through the non-lazy pointers 0x18014.. 0x18028)
static float* const MAT_SPECULAR = (float*)NTDATA(0x17ca0);
static float* const MAT_AMBIENT = (float*)NTDATA(0x17cb0);
static float* const MAT_DIFFUSE = (float*)NTDATA(0x17cc0);
static float* const LIGHT_DIFFUSE = (float*)NTDATA(0x17ce0);
static float* const LIGHT_AMBIENT = (float*)NTDATA(0x17cf0);

static const double PI = 3.141592653589793;

static inline unsigned texName(Texture2D* t) { return t ? t->name() : 0; }  // [nil name] == 0
static inline float negf(float f) { return -f; }  // sign-bit flip (eor 0x80000000) in the original

// The 20 dodecahedron vertices exactly as -[CCore initParam] builds them on the stack (the same
// table as +[Primitives DrawSphere12], but NOT normalized here).
static void buildDodecahedron(float* v) {
    const double K = (double)0x1.9e377ap+0f;  // (double)1.618034f
    double c72 = cos(1.2566370614359172);
    float fVar6 = (float)c72;
    double s72 = sin(1.2566370614359172);
    float s72f = (float)s72;
    double c36 = cos(0.6283185307179586);
    float fVar7 = (float)c36;
    double s36 = sin(0.6283185307179586);
    float s36f = (float)s36;
    float sm36f = (float)sin(-0.6283185307179586);
    float sm72f = (float)sin(-1.2566370614359172);
    float c72K = (float)(c72 * K);
    float s72K = (float)(s72 * K);
    float fVar8 = (float)(c36 * -K);
    float fVar9 = (float)(s36 * K);
    float s36mK = (float)(s36 * -K);
    float fVar10 = (float)(s72 * -K);
    float fVar11 = (float)(c36 * K);
    float c72mK = (float)(c72 * -K);
    const float A = -0x1.4f1bbcp+0f;  // 0xbfa78dde -1.309017
    const float B = -0x1.3c6efp-2f;   // 0xbe9e3778 -0.30901694
    const float C = 0x1.3c6ef8p-2f;   // 0x3e9e377c  0.30901706
    const float P = 0x1.9e377ap+0f;   // 0x3fcf1bbd  1.618034
    const float t[60] = {
        1.0f, 0.0f, A,
        fVar6, s72f, A,
        negf(fVar7), s36f, A,
        negf(fVar7), sm36f, A,
        fVar6, sm72f, A,
        P, 0.0f, B,
        c72K, s72K, B,
        fVar8, fVar9, B,
        fVar8, s36mK, B,
        c72K, fVar10, B,
        fVar11, fVar9, C,
        c72mK, s72K, C,
        -P, 0.0f, C,
        c72mK, fVar10, C,
        fVar11, s36mK, C,
        -1.0f, 0.0f, -A,
        negf(fVar6), sm72f, -A,
        fVar7, sm36f, -A,
        fVar7, s36f, -A,
        negf(fVar6), s72f, -A,
    };
    memcpy(v, t, sizeof t);
}

// -[CCore init]  0x5cf0
CCore* CCore::init() {
    mTexture[0] = Texture2D::initWithImage("core_material(256)M.png");
    glBindTexture(GL_TEXTURE_2D, texName(mTexture[0]));
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    // (the original loads the same "M" image again for slot 1; "core_material(256)C.png" is unused)
    mTexture[1] = Texture2D::initWithImage("core_material(256)M.png");
    glBindTexture(GL_TEXTURE_2D, texName(mTexture[1]));
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    mTexture[2] = Texture2D::initWithImage("core_energy.png");
    glBindTexture(GL_TEXTURE_2D, texName(mTexture[2]));
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    mTexture[3] = Texture2D::initWithImage("panel.png");
    glBindTexture(GL_TEXTURE_2D, texName(mTexture[3]));
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    mFx.texture = Texture2D::initWithImage("particle.png");
    glBindTexture(GL_TEXTURE_2D, texName(mFx.texture));
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    mFx.circle = (CCircle*)(new CCircle())->init();
    for (int i = 0; i < 5; i++) mRipple[i] = (CRipple*)(new CRipple())->init();
    return this;
}

// -[CCore initParam]  0x5fb8
void CCore::initParam() {
    mAxis = Vec3{C_85[0], C_85[1], C_85[2]};
    mRot[0][0] = 0.0f;
    mRot[0][1] = 0.0f;
    mRot[1][0] = 0.0f;
    mRot[1][1] = 0.0f;
    float q[4];
    QUATRotAxisRad(q, &mAxis.x, 0x1.921fb6p+0f);  // 0x3fc90fdb 1.5707964f
    MTXQuat(mRotMtx[0], q);
    MTXQuat(mRotMtx[1], q);
    mGeoPole[0][0] = Vec3{C_91[0], C_91[1], C_91[2]};
    mGeoPole[0][1] = Vec3{C_92[0], C_92[1], C_92[2]};
    mGeoPole[0][2] = Vec3{C_93[0], C_93[1], C_93[2]};
    mGeoPole[0][3] = Vec3{C_94[0], C_94[1], C_94[2]};
    for (int i = 0; i < 4; i++) MTXMultVec(mRotMtx[1], &mGeoPole[0][i], &mGeoPole[1][i]);
    mLife = 0.0f;
    setScale(1e+02f, 1);
    mLevel = 1;
    // ENHANCEMENT startLevel (practice, LAUNCHER_PLAN.md §7.9): -[CCore initParam] 0x5fb8 always
    // starts at level 1. initParam runs on every new game (and on CONTINUE, which then restores
    // the saved level), so this is where a new game picks its level.
    if (enh().startLevel > 1) mLevel = enh().startLevel > 99 ? 99 : enh().startLevel;
    mLifeBlink = -1;
    mLifeAnim = 0;
    mHit.count = 0;
    mHit.alpha = 0.0f;
    mHit.miss = 0;
    mAlpha[0] = 1.0f;
    mAlpha[1] = 0.1f;
    setScore(0, 1);
    mStat = 0;
    for (int i = 0; i < 4; i++) memcpy(&mDiffuse[i], diffuse + i * 4, 0x10);

    float v[60];
    buildDodecahedron(v);
    // 20 panels on the dodecahedron vertices
    for (int i = 0; i < 20; i++) {
        Vec3 p;
        memcpy(&p, &v[i * 3], 0xc);
        initPanel(i, &p, (NSObject*)mTexture[3]);
    }
    // per face: 1 panel at the centre + 5 between the centre and the edge midpoints
    int idx = 20;
    for (int f = 0; f < 12; f++) {
        const uint8_t* t = tindices_24468 + f * 5;
        unsigned u0 = t[0], u1 = t[1], u2 = t[2], u3 = t[3], u4 = t[4];
        Vec3 c;
        float s = v[u0 * 3] + v[u1 * 3];
        s = s + v[u2 * 3];
        s = s + v[u3 * 3];
        s = s + v[u4 * 3];
        c.x = s / 5.0f;
        s = v[u0 * 3 + 1] + v[u1 * 3 + 1];
        s = s + v[u2 * 3 + 1];
        s = s + v[u3 * 3 + 1];
        s = s + v[u4 * 3 + 1];
        c.y = s / 5.0f;
        s = v[u0 * 3 + 2] + v[u1 * 3 + 2];
        s = s + v[u2 * 3 + 2];
        s = s + v[u3 * 3 + 2];
        s = s + v[u4 * 3 + 2];
        c.z = s / 5.0f;
        initPanel(idx, &c, (NSObject*)mTexture[3]);
        int k = 0;
        int n = idx;
        do {
            n = n + 1;
            unsigned a = t[k];
            k = k + 1;
            unsigned b = t[k % 5];
            Vec3 p;
            float e;
            e = v[a * 3] + v[b * 3];
            e = e * 0.5f;
            e = e - c.x;
            e = e * 0.55f;
            p.x = c.x + e;
            e = v[b * 3 + 1] + v[a * 3 + 1];
            e = e * 0.5f;
            e = e - c.y;
            e = e * 0.55f;
            p.y = c.y + e;
            e = v[b * 3 + 2] + v[a * 3 + 2];
            e = e * 0.5f;
            e = e - c.z;
            e = e * 0.55f;
            p.z = c.z + e;
            initPanel(n, &p, (NSObject*)mTexture[3]);
        } while (k != 5);
        idx = idx + 6;
    }
    mFx.size = 0.0f;
    mFx.alpha[1] = 0.0f;
    mFx.alpha[0] = 0.0f;
}

// -[CCore initPanel:::]  0x665c
void CCore::initPanel(int i, Vec3* p, NSObject* tex) {
    CPanel& P = mPanel[i];
    P.stat = 1;
    VECNormalize(p, &P.pos[0]);
    MTXMultVec(mRotMtx[0], &P.pos[0], &P.pos[1]);
    P.texture = (Texture2D*)tex;
    Vec3 n;
    VECNormalize(p, &n);
    P.line[0][0] = n;
    P.line[0][1].x = 0.3f * n.x + P.line[0][0].x;
    P.line[0][1].y = 0.3f * n.y + P.line[0][0].y;
    P.line[0][1].z = 0.3f * n.z + P.line[0][0].z;
    Vec3 up = {C_121[0], C_121[1], C_121[2]};
    Vec3 zero = {C_122[0], C_122[1], C_122[2]};
    Vec3 h;
    VECGetVertical(&up.x, &zero.x, &n.x, &h.x);
    VECNormalize(&h, &h);
    P.line[1][0].x = -0.15f * h.x + n.x;
    P.line[1][0].y = -0.15f * h.y + n.y;
    P.line[1][0].z = -0.15f * h.z + n.z;
    P.line[1][1].x = 0.15f * h.x + n.x;
    P.line[1][1].y = 0.15f * h.y + n.y;
    P.line[1][1].z = 0.15f * h.z + n.z;
    float q[4], m[16];
    Vec3 w;
    QUATRotAxisRad(q, &h.x, -0x1.921fb6p+0f);  // 0xbfc90fdb -1.5707964f
    MTXQuat(m, q);
    MTXMultVec(m, &n, &w);
    VECNormalize(&w, &w);
    P.vdata[0].x = -0.15f * w.x + P.line[1][1].x;
    P.vdata[0].y = -0.15f * w.y + P.line[1][1].y;
    P.vdata[0].z = -0.15f * w.z + P.line[1][1].z;
    P.vdata[1].x = 0.15f * w.x + P.line[1][1].x;
    P.vdata[1].y = 0.15f * w.y + P.line[1][1].y;
    P.vdata[1].z = 0.15f * w.z + P.line[1][1].z;
    P.vdata[2].x = -0.15f * w.x + P.line[1][0].x;
    P.vdata[2].y = -0.15f * w.y + P.line[1][0].y;
    P.vdata[2].z = -0.15f * w.z + P.line[1][0].z;
    P.vdata[3].x = 0.15f * w.x + P.line[1][0].x;
    P.vdata[3].y = 0.15f * w.y + P.line[1][0].y;
    P.vdata[3].z = 0.15f * w.z + P.line[1][0].z;
    for (int k = 0; k < 4; k++) {
        P.vdata2[k].x = P.vdata[k].x - P.pos[0].x;
        P.vdata2[k].y = P.vdata[k].y - P.pos[0].y;
        P.vdata2[k].z = P.vdata[k].z - P.pos[0].z;
    }
    P.ndata[3] = n;
    P.ndata[2] = P.ndata[3];
    P.ndata[1] = P.ndata[2];
    P.ndata[0] = P.ndata[1];
    P.alpha = 0.0f;
}

// -[CCore dealloc]  0x69e8
void CCore::dealloc() {
    for (int i = 0; i < 5; i++) objc_release(mRipple[i]);
    objc_release(mFx.circle);
    objc_release(mFx.texture);
    for (int i = 0; i < 4; i++) objc_release(mTexture[i]);
}

// -[CCore calc]  0x6a80  (checked against the disassembly)
void CCore::calc() {
    float q[4], mQ[16];
    if (!(mStat & 4)) {
        double d = (double)mRot[0][0];
        d = d * PI;
        d = d / 180.0;
        QUATRotAxisRad(q, &mAxis.x, (float)d);
        MTXQuat(mQ, q);
        MTXConcat(mQ, mRotMtx[0], mRotMtx[0]);
    }
    {
        float f = 0.2f * mRot[1][0];
        double d = (double)f;
        d = d * PI;
        d = d / 180.0;
        QUATRotAxisRad(q, &mAxis.x, (float)d);
        MTXQuat(mQ, q);
        MTXConcat(mQ, mRotMtx[1], mRotMtx[1]);
    }
    for (int i = 0; i < 4; i++) MTXMultVec(mRotMtx[1], &mGeoPole[0][i], &mGeoPole[1][i]);
    calcStars();
    // spin damping (only positive speeds are damped)
    if (mRot[0][0] > 0.0f && !(mStat & 4)) mRot[0][0] = mRot[0][0] * mRot[0][1];
    if (mRot[1][0] > 0.0f) mRot[1][0] = mRot[1][0] * mRot[1][1];
    // panel colours fade back to the defaults
    for (int i = 0; i < 4; i++) {
        const float* def = diffuse + i * 4;
        float c = mDiffuse[i].r;
        if (c > def[0]) {
            c = c - 0.04f;
            mDiffuse[i].r = c;
            float d0 = def[0];
            if (c < d0) mDiffuse[i].r = d0;
        }
        c = mDiffuse[i].g;
        if (c > def[1]) {
            c = c - 0.04f;
            mDiffuse[i].g = c;
            float d1 = def[1];
            if (c < d1) mDiffuse[i].g = d1;
        }
        c = mDiffuse[i].b;
        if (c > def[2]) {
            c = c - 0.04f;
            mDiffuse[i].b = c;
            float d2 = def[2];
            if (c < d2) mDiffuse[i].b = d2;
        }
    }
    // level start: charge the life gauge to 30
    if (mStat == 0) {
        float old = mLife;
        mLife = old + 1.2f;
        if (mLife >= 3e+01f) {
            mLife = 3e+01f;
            mStat = mStat | 1;
        }
        float cur = mLife;
        if (cur <= 3e+01f) {
            if ((!std::isunordered(old, 1e+01f) && !(old >= 1e+01f) && cur >= 1e+01f) ||
                (!std::isunordered(old, 2e+01f) && !(old >= 2e+01f) && cur >= 2e+01f) ||
                (!std::isunordered(old, 3e+01f) && !(old >= 3e+01f) && cur >= 3e+01f)) {
                if (sfx) sfx->play(7);
            }
        }
    }
    // level-up pause
    if (mStat & 2) {
        mWait = mWait - 1;
        if (mWait <= 0) {
            mStat = mStat & ~2u;
            mStat = 0;
            mLife = 0.0f;
        }
    }
    unsigned s = mStat;
    if (!(s & 4)) {
        if (mLife > 1e+02f) {
            // level up
            mStat = s | 2;
            mLife = 1e+02f;
            int n;
            if (mHit.miss != 0) {
                mHit.miss = 0;
                if (sfx) sfx->play(5);
                n = 3;
            } else {
                addScore(scoreTable[mLevel] * 10);  // perfect level bonus
                if (sfx) sfx->play(6);
                n = 5;
            }
            mLevel = mLevel + 1;
            if (mLevel > 99) mLevel = 99;
            mWait = 0x1e;
            for (int i = 0; i < n; i++) {
                float f = (float)i;
                f = f * 0.01f;
                f = f + 0.01f;
                mRipple[i]->create(f, 0xff, 0xff, 0xff);
            }
        } else if (mLife < 0.0f) {
            // dead: every panel flies off
            if (sfx) sfx->play(10);
            mStat = mStat | 4;
            mAlpha[1] = 1.0f;
            // ENHANCEMENT reduceFlashing: the flying star panels start at full brightness in
            // -[CCore calc] 0x6a80; dimmed to 30 % of the way from the resting 0.1 to 1.0.
            if (enh().reduceFlashing) mAlpha[1] = 0.1f + 0.3f * (1.0f - 0.1f);
            for (int i = 0; i < 92; i++) {
                CPanel& P = mPanel[i];
                if (P.stat == 0) continue;
                P.dead.pos = P.pos[0];
                float pz = P.dead.pos.z;
                float py = P.dead.pos.y;
                float px = P.dead.pos.x;
                float f;
                f = (float)(int)(ios_random() % 100);
                f = f * px;
                P.dead.spd.x = f / 1.5e+03f;
                f = (float)(int)(ios_random() % 100);
                f = f * py;
                P.dead.spd.y = f / 1.5e+03f;
                f = (float)(int)(ios_random() % 100);
                f = f * pz;
                P.dead.spd.z = f / 1.5e+03f;
                // a random axis is drawn, then overwritten with pos[1] (kept: it consumes random())
                f = (float)((int)(ios_random() % 1000) - 500);
                f = f / 1e+03f;
                P.dead.axis.x = f * 0.5f;
                f = (float)((int)(ios_random() % 1000) - 500);
                f = f / 1e+03f;
                P.dead.axis.y = f * 0.5f;
                f = (float)((int)(ios_random() % 1000) - 500);
                f = f / 1e+03f;
                P.dead.axis.z = f * 0.5f;
                P.dead.axis = P.pos[1];
                P.dead.rot[0] = 0.0f;
                double d = (double)((int)(ios_random() % 6) + 3);
                d = d * PI;
                d = d / 180.0;
                P.dead.rot[1] = (float)d;
                float mT[16];
                MTXTrans(mT, P.dead.pos.x, P.dead.pos.y, P.dead.pos.z);
                QUATRotAxisRad(q, &P.dead.axis.x, P.dead.rot[0]);
                MTXQuat(mQ, q);
                MTXConcat(mT, mQ, P.mtx);
                MTXMultVec(mRotMtx[0], &P.pos[0], &P.pos[1]);
            }
        }
    }
    // alarm loop (sfx 8) while the gauge is empty
    s = mStat;
    if ((s & 1) && !std::isunordered(mLife, 0.0f) && !(mLife > 0.0f) && !(s & 4)) {
        if (sfx && !sfx->isPlaying(8)) sfx->play(8);
    } else {
        if (sfx && sfx->isPlaying(8)) sfx->stop(8);
    }
    mHit.alpha = mHit.alpha - 0.03f;
    if (mHit.alpha < 0.0f) mHit.alpha = 0.0f;
    if (mLife >= 1e+02f) {
        mLifeBlink = (mLifeBlink + 1) % 20;
    } else {
        if (mLife <= 0.0f && mLifeAnim < 8) mLifeAnim = mLifeAnim + 1;
        if (mLifeBlink != -1) mLifeBlink = -1;
    }
    // energy glow pulse
    mFx.alpha[0] = mFx.alpha[0] - mFx.alpha[1];
    if (mFx.alpha[0] <= 0.0f) {
        float f = (float)(int)(ios_random() % 100);
        f = f / 2e+02f;
        mFx.size = f + 0.2f;
        mFx.alpha[0] = 1.0f;
        f = (float)(int)(ios_random() % 100);
        f = f / 2e+02f;
        f = f / 1e+02f;
        mFx.alpha[1] = f + 0.01f;
    }
    for (int i = 0; i < 92; i++) {
        if (mPanel[i].stat - 2U < 2) mPanel[i].stat = 1;
    }
    if (mStat & 4) {
        float a = mAlpha[0];
        if (a > 0.0f) {
            a = a - 0.01f;
            mAlpha[0] = a;
            if (a < 0.0f) mAlpha[0] = 0.0f;
        }
        a = mAlpha[1];
        if (a > 0.0f) {
            a = a - 0.01f;
            mAlpha[1] = a;
            if (a < 0.0f) mAlpha[1] = 0.0f;
        }
    } else {
        int t = mTouch;
        if (t < 0) {
            mTouch = t + 1;
        } else if (t == 0) {
            float a = mAlpha[1];
            if (a > 0.1f) {
                a = a - 0.04f;
                mAlpha[1] = a;
                if (a < 0.1f) mAlpha[1] = 0.1f;
            } else if (a < 0.1f) {
                a = a + 0.075f;
                mAlpha[1] = a;
                if (a > 0.1f) mAlpha[1] = 0.1f;
            }
        } else {
            float a = mAlpha[1];
            if (a < 0.5f) {
                a = a + 0.1f;
                mAlpha[1] = a;
                if (a > 0.5f) mAlpha[1] = 0.5f;
            }
        }
    }
    // displayed score counts toward the real one
    int cur = mScore[0];
    if (cur < mScore[1]) {
        int n = cur + mScore[2];
        mScore[0] = n;
        if (n > mScore[1]) mScore[0] = mScore[1];
    } else if (cur > mScore[1]) {
        int n = cur - mScore[2];
        mScore[0] = n;
        if (n < mScore[1]) mScore[0] = mScore[1];
    }
    for (int i = 0; i < 5; i++) mRipple[i]->calc();
}

// -[CCore calcStars]  0x7524
void CCore::calcStars() {
    for (int i = 0; i < 92; i++) {
        CPanel& P = mPanel[i];
        if (P.stat == 0) continue;
        if (mStat & 4) {
            P.dead.pos.x = P.dead.pos.x + P.dead.spd.x;
            P.dead.pos.y = P.dead.pos.y + P.dead.spd.y;
            P.dead.pos.z = P.dead.pos.z + P.dead.spd.z;
            P.dead.rot[0] = P.dead.rot[0] + P.dead.rot[1];
            float mT[16], mQ[16], q[4];
            MTXTrans(mT, P.dead.pos.x, P.dead.pos.y, P.dead.pos.z);
            QUATRotAxisRad(q, &P.dead.axis.x, P.dead.rot[0]);
            MTXQuat(mQ, q);
            MTXConcat(mT, mQ, P.mtx);
        }
        MTXMultVec(mRotMtx[0], &P.pos[0], &P.pos[1]);
    }
}

// -[CCore draw]  0x766c
void CCore::draw() {
    if (mStat & 4) drawStars(0);
    drawCore();
    glDisable(GL_DEPTH_TEST);
    glEnable(GL_LIGHTING);
    glEnable(GL_BLEND);
    glDisableClientState(GL_NORMAL_ARRAY);
    glEnableClientState(GL_COLOR_ARRAY);
    glDisableClientState(GL_TEXTURE_COORD_ARRAY);
    glDisable(GL_TEXTURE_2D);
    glLineWidth(3.0f);
    for (int i = 0; i < 5; i++) mRipple[i]->draw();
    glMaterialfv(GL_FRONT_AND_BACK, GL_DIFFUSE, MAT_DIFFUSE);
    glMaterialfv(GL_FRONT_AND_BACK, GL_SPECULAR, MAT_SPECULAR);
}

// -[CCore drawCore]  0x7744
void CCore::drawCore() {
    uint8_t a = (uint8_t)(unsigned)(255.0f * mAlpha[0]);
    // ENHANCEMENT reduceFlashing: after death the white energy glow is left alone on screen
    // (-[CCore drawCore] 0x7744 skips the sphere); drawn at 30 % (the timing still uses mAlpha[0]).
    if ((mStat & 4) && enh().reduceFlashing) a = (uint8_t)(unsigned)(255.0f * mAlpha[0] * 0.3f);
    cdata_25236[15] = a;
    cdata_25236[11] = a;
    cdata_25236[7] = a;
    cdata_25236[3] = a;
    // energy glow behind the core
    float s = 3.0f * mSize;
    float f = sinf((float)((double)mFx.alpha[0] * PI));
    f = f * mFx.size;
    s = s + f;
    f = sinf((float)((double)mHit.alpha * 1.5707963267948966));
    f = f * 0.7f;
    f = f + 1.0f;
    s = s * f;
    glPushMatrix();
    glScalef(s, s, s);
    glDisable(GL_DEPTH_TEST);
    glDisable(GL_LIGHTING);
    glCullFace(GL_BACK);
    glEnable(GL_BLEND);
    glEnableClientState(GL_COLOR_ARRAY);
    glDisableClientState(GL_NORMAL_ARRAY);
    glEnableClientState(GL_TEXTURE_COORD_ARRAY);
    glEnable(GL_TEXTURE_2D);
    glTexEnvi(GL_TEXTURE_ENV, GL_TEXTURE_ENV_MODE, GL_MODULATE);
    glVertexPointer(3, GL_FLOAT, 0, vdata_25235);
    glColorPointer(4, GL_UNSIGNED_BYTE, 0, cdata_25236);
    if (mTexture[2]) mTexture[2]->draw();
    glPopMatrix();
    if (mStat & 4) return;
    // the core sphere: 4 quadrants x 16 strips, one material colour per quadrant
    float sz = mSize;
    glPushMatrix();
    glScalef(sz, sz, sz);
    glMultMatrixf(mRotMtx[1]);
    glEnable(GL_DEPTH_TEST);
    glEnable(GL_LIGHTING);
    glCullFace(GL_FRONT);
    glDisableClientState(GL_COLOR_ARRAY);
    glEnableClientState(GL_NORMAL_ARRAY);
    glBindTexture(GL_TEXTURE_2D, texName(mTexture[0]));
    float amb[4] = {C_201[0], C_201[1], C_201[2], C_201[3]};
    glLightfv(GL_LIGHT0, GL_DIFFUSE, light_diffuse_25239);
    glLightfv(GL_LIGHT0, GL_AMBIENT, amb);
    glMaterialfv(GL_FRONT_AND_BACK, GL_SPECULAR, mat_specular_25241);
    const uint16_t* idxA = tindices_25238;
    const uint16_t* idxB = tindices_25238 + 17;
    float* v;
    float* t;
    glMaterialfv(GL_FRONT_AND_BACK, GL_DIFFUSE, &mDiffuse[0].r);
    for (v = vertices, t = texcoord; v != vertices + 0x600; v += 0x60, t += 0x40) {
        glVertexPointer(3, GL_FLOAT, 0, v);
        glNormalPointer(GL_FLOAT, 0, v);
        glTexCoordPointer(2, GL_FLOAT, 0, t);
        glDrawElements(GL_TRIANGLE_STRIP, 17, GL_UNSIGNED_SHORT, idxA);
    }
    glMaterialfv(GL_FRONT_AND_BACK, GL_DIFFUSE, &mDiffuse[1].r);
    for (v = vertices + 0x600, t = texcoord + 0x400; v != vertices + 0xc00; v += 0x60, t += 0x40) {
        glVertexPointer(3, GL_FLOAT, 0, v);
        glNormalPointer(GL_FLOAT, 0, v);
        glTexCoordPointer(2, GL_FLOAT, 0, t);
        glDrawElements(GL_TRIANGLE_STRIP, 17, GL_UNSIGNED_SHORT, idxB);
    }
    glMaterialfv(GL_FRONT_AND_BACK, GL_DIFFUSE, &mDiffuse[2].r);
    for (v = vertices, t = texcoord; v != vertices + 0x600; v += 0x60, t += 0x40) {
        glVertexPointer(3, GL_FLOAT, 0, v);
        glNormalPointer(GL_FLOAT, 0, v);
        glTexCoordPointer(2, GL_FLOAT, 0, t);
        glDrawElements(GL_TRIANGLE_STRIP, 17, GL_UNSIGNED_SHORT, idxB);
    }
    glMaterialfv(GL_FRONT_AND_BACK, GL_DIFFUSE, &mDiffuse[3].r);
    for (v = vertices + 0x600, t = texcoord + 0x400; v != vertices + 0xc00; v += 0x60, t += 0x40) {
        glVertexPointer(3, GL_FLOAT, 0, v);
        glNormalPointer(GL_FLOAT, 0, v);
        glTexCoordPointer(2, GL_FLOAT, 0, t);
        glDrawElements(GL_TRIANGLE_STRIP, 17, GL_UNSIGNED_SHORT, idxA);
    }
    glMaterialfv(GL_FRONT_AND_BACK, GL_DIFFUSE, MAT_DIFFUSE);
    glMaterialfv(GL_FRONT_AND_BACK, GL_SPECULAR, MAT_SPECULAR);
    glLightfv(GL_LIGHT0, GL_DIFFUSE, LIGHT_DIFFUSE);
    glLightfv(GL_LIGHT0, GL_AMBIENT, LIGHT_AMBIENT);
    glPopMatrix();
}

// -[CCore drawStars:]  0x7b54  (0: back-facing panels, 1: front-facing, 2: all)
void CCore::drawStars(int which) {
    if (mAlpha[1] == 0.0f) return;
    glPushMatrix();
    glMultMatrixf(mRotMtx[0]);
    glEnable(GL_DEPTH_TEST);
    glEnable(GL_LIGHTING);
    glEnable(GL_BLEND);
    glEnableClientState(GL_NORMAL_ARRAY);
    glDisableClientState(GL_COLOR_ARRAY);
    glEnableClientState(GL_TEXTURE_COORD_ARRAY);
    glEnable(GL_TEXTURE_2D);
    glTexEnvi(GL_TEXTURE_ENV, GL_TEXTURE_ENV_MODE, GL_MODULATE);
    if (which == 0) {
        glCullFace(GL_FRONT);
        float f = sinf((float)((double)mAlpha[1] * 1.5707963267948966));
        mat_diffuse_25366[3] = f;
        mat_ambient_25367[3] = f;
        glMaterialfv(GL_FRONT_AND_BACK, GL_DIFFUSE, mat_diffuse_25366);
        glMaterialfv(GL_FRONT_AND_BACK, GL_AMBIENT, mat_ambient_25367);
    } else if (which >= 0 && which <= 2) {
        glCullFace(GL_BACK);
        float f = sinf((float)((double)mAlpha[1] * 1.5707963267948966));
        mat_diffuse_25366[3] = f;
        mat_ambient_25367[7] = f;
        glMaterialfv(GL_FRONT_AND_BACK, GL_DIFFUSE, mat_diffuse_25366);
        glMaterialfv(GL_FRONT_AND_BACK, GL_AMBIENT, mat_ambient_25367 + 4);
    }
    if (mStat & 4) glDisable(GL_CULL_FACE);
    for (int i = 0; i < 92; i++) {
        CPanel& P = mPanel[i];
        if (P.stat == 0) continue;
        if (which == 0) {
            if (P.pos[1].z >= 0.0f) continue;
        } else if (which == 1) {
            if (P.pos[1].z < 0.0f) continue;
        }
        if (mStat & 4) {
            glPopMatrix();
            glPushMatrix();
            glMultMatrixf(mRotMtx[0]);
            glMultMatrixf(P.mtx);
            glVertexPointer(3, GL_FLOAT, 0, P.vdata2);
            glNormalPointer(GL_FLOAT, 0, P.ndata);
            if (P.texture) P.texture->draw();
            glPopMatrix();
            glPushMatrix();
            glMultMatrixf(mRotMtx[0]);
        } else {
            glVertexPointer(3, GL_FLOAT, 0, P.vdata);
            glNormalPointer(GL_FLOAT, 0, P.ndata);
            if (P.texture) P.texture->draw();
        }
    }
    glMaterialfv(GL_FRONT_AND_BACK, GL_DIFFUSE, MAT_DIFFUSE);
    glMaterialfv(GL_FRONT_AND_BACK, GL_AMBIENT, MAT_AMBIENT);
    if (mStat & 4) glEnable(GL_CULL_FACE);
    glPopMatrix();
}

// -[CCore drawStarOne::]  0x7e00
void CCore::drawStarOne(CPanel* P, int a2) {
    (void)a2;
    glVertexPointer(3, GL_FLOAT, 0, (mStat & 4) ? P->vdata2 : P->vdata);
    glNormalPointer(GL_FLOAT, 0, P->ndata);
    if (P->texture) P->texture->draw();
}

// -[CCore setRot:::]  0x7e48  (negative values leave the field unchanged; speed capped at 12)
void CCore::setRot(int i, float spd, float damp) {
    if (spd >= 0.0f) mRot[i][0] = spd;
    if (damp >= 0.0f) mRot[i][1] = damp;
    if (mRot[i][0] > 12.0f) mRot[i][0] = 12.0f;
}

// -[CCore setScale::]  0x7eb0
void CCore::setScale(float s, uint8_t now) {
    float f = s / 1e+02f;
    f = f * 0.8f;
    f = f + 0.2f;
    f = f * 0.85f;
    mScale[1] = f;
    if (now != 0) {
        mScale[0] = mScale[1];
        mSize = mScale[1];
    }
}

// -[CCore getScore:]  0x7f14
int CCore::getScore(int i) { return mScore[i]; }

// -[CCore setScore::]  0x7f24  (mScore = {displayed, target, step})
void CCore::setScore(int score, uint8_t now) {
    mScore[1] = score;
    if (now != 0) {
        mScore[0] = mScore[1];
        mScore[2] = 0;
    } else {
        if (mScore[1] > 99999) mScore[1] = 99999;
        mScore[2] = (mScore[1] - mScore[0]) / 12;
        if (mScore[2] <= 0) mScore[2] = 1;
    }
}

// -[CCore addScore:]  0x7f80
void CCore::addScore(int n) { setScore(n + mScore[1], 0); }

// -[CCore check::]  0x7fa4
// Hit test of a meteor at *p of colour `type`. Returns bit0 = landed on a matching quadrant,
// bit1 = reached the core surface.
unsigned CCore::check(Vec3* p, unsigned type) {
    Vec3 unused;
    VECNormalize(p, &unused);
    float r = VECMag(p);
    r = r - 0.02f;
    float d0 = VECDistance(p, &mGeoPole[1][0]);
    float d1 = VECDistance(p, &mGeoPole[1][1]);
    float d2 = VECDistance(p, &mGeoPole[1][2]);
    float d3 = VECDistance(p, &mGeoPole[1][3]);
    unsigned ok;
    int quad;
    if (type == 1) {
        if (!(d0 <= d1)) {
            if (!(d2 <= d3)) { ok = 0; quad = 3; goto done; }
        } else {
            if (!(d2 > d3)) { ok = 0; quad = 2; goto done; }
        }
    } else {
        if (!(d0 <= d1)) {
            if (!(d2 > d3)) { ok = 0; quad = 1; goto done; }
        } else {
            if (!(d2 <= d3)) { ok = 0; quad = 0; goto done; }
        }
    }
    ok = 1;
    quad = -1;
done:
    unsigned ret = ok;
#if NEWTONICA_TEST_HOOKS
    if (getenv("NT_DEBUG_CHECK") && r < mSize)  // test hook: trace hit tests
        NSLog("check type %u p(%.3f %.3f %.3f) d %.3f %.3f %.3f %.3f ok %u quad %d life %.1f",
              type, p->x, p->y, p->z, d0, d1, d2, d3, ok, quad, mLife);
#endif
    if (r < mSize) {
        ret = ok | 2;
        if (ok & 1) {
            mLife = 1e+01f + mLife;
            addScore(scoreTable[mLevel]);
            mHit.count = mHit.count + 1;
            mHit.alpha = 1.0f;
        } else {
            mLife = mLife - 1e+01f;
            // ENHANCEMENT infiniteLife (practice): -[CCore check::] 0x7fa4 lets mLife go below 0,
            // which -[CCore calc] turns into death. Clamped at the lower bound instead.
            if (enh().infiniteLife && mLife < 0.0f) mLife = 0.0f;
            if (quad >= 0) {  // flash the wrong quadrant white
                if (!enh().reduceFlashing) {
                    mDiffuse[quad].g = 1.0f;
                    mDiffuse[quad].r = 1.0f;
                    mDiffuse[quad].b = 1.0f;
                    mAlpha[1] = 0.5f;
                } else {
                    // ENHANCEMENT reduceFlashing: 30 % of the way to white / to 0.5 (calc fades
                    // both back to the defaults as in the original)
                    const float* def = diffuse + quad * 4;
                    mDiffuse[quad].r = def[0] + 0.3f * (1.0f - def[0]);
                    mDiffuse[quad].g = def[1] + 0.3f * (1.0f - def[1]);
                    mDiffuse[quad].b = def[2] + 0.3f * (1.0f - def[2]);
                    if (mAlpha[1] < 0.22f) mAlpha[1] = 0.22f;
                }
            }
            mHit.miss = mHit.miss + 1;
        }
        mLifeAnim = 0;
    }
    return ret;
}

// -[CCore isActive]  0x8160
bool CCore::isActive() { return (mStat & 1) != 0; }
// -[CCore isLevelUp]  0x8170
bool CCore::isLevelUp() { return ((mStat & 3) >> 1) != 0; }
// -[CCore isDead]  0x8180
bool CCore::isDead() { return ((mStat & 7) >> 2) != 0; }
// -[CCore isDeadDone]  0x8190
bool CCore::isDeadDone() { return (mStat & 4) && mAlpha[0] == 0.0f; }

// -[CCore gatherSaveInfo:]  0x81c4
void CCore::gatherSaveInfo(CoreSaveInfo* info) {
    info->stat = mStat;
    info->axis = mAxis;
    for (int i = 0; i < 2; i++) {
        info->rot[i][0] = mRot[i][0];
        info->rot[i][1] = mRot[i][1];
        for (int k = 0; k < 16; k++) info->rotMtx[i][k] = mRotMtx[i][k];
    }
    info->life = mLife;
    info->level = mLevel;
    info->score = mScore[1];
    info->count = mHit.count;
    info->miss = mHit.miss;
}

// -[CCore restoreSaveInfo:]  0x82a0
void CCore::restoreSaveInfo(CoreSaveInfo* info) {
    mStat = info->stat;
    mAxis = info->axis;
    for (int i = 0; i < 2; i++) {
        mRot[i][0] = info->rot[i][0];
        mRot[i][1] = info->rot[i][1];
        for (int k = 0; k < 16; k++) mRotMtx[i][k] = info->rotMtx[i][k];
    }
    mLife = info->life;
    mLevel = info->level;
    setScore(info->score, 1);
    mHit.count = info->count;
    mHit.miss = info->miss;
}

// trivial accessors  0x838c..0x8464
int CCore::lifeAnim() { return mLifeAnim; }
int CCore::lifeBlink() { return mLifeBlink; }
int CCore::touch() { return mTouch; }
void CCore::setTouch(int t) { mTouch = t; }
int CCore::level() { return mLevel; }
void CCore::setLevel(int l) { mLevel = l; }
float CCore::life() { return mLife; }
void CCore::setLife(float l) { mLife = l; }
float CCore::size() { return mSize; }
Vec3 CCore::axis() { return mAxis; }
void CCore::setAxis(Vec3 a) { mAxis = a; }
unsigned CCore::stat() { return mStat; }
void CCore::setStat(unsigned s) { mStat = s; }
