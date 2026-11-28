// hiyoko.m -- CFeather, CHiyoko (the space chick that flies by; tap it for a bonus)
#include "game/CFeather.h"
#include "game/CHiyoko.h"
#include "game/CCore.h"
#include "game/CSfx.h"
#include "game/Globals.h"
#include "game/mathlib.h"

static float* const C_123 = (float*)NTDATA(0x17d54);              // initial mPos[1]
static float* const C_122 = (float*)NTDATA(0x17d60);              // initial mPos[0]
static uint8_t* const cdata_24286 = (uint8_t*)NTDATA(0x20998);    // CFeather colors (4)
static float* const vdata_24285 = (float*)NTDATA(0x209a8);        // CFeather quad
static uint8_t* const cdata_24684 = (uint8_t*)NTDATA(0x209d8);    // track point color (1)
static uint8_t* const cdata_24682 = (uint8_t*)NTDATA(0x209dc);    // chick colors (4)
static float* const vdata_24681 = (float*)NTDATA(0x209ec);        // chick quad

static const double PI = 3.141592653589793;

// [tex contentSize] with nil semantics (zeroed struct)
static inline CGSize texSize(Texture2D* t) { return t ? t->contentSize() : CGSize{0, 0}; }
static inline unsigned texName(Texture2D* t) { return t ? t->name() : 0; }

// ================================================================ CFeather

// -[CFeather init]  0x129b0
CFeather* CFeather::init() {
    mTexture = Texture2D::initWithImage("hane.png");
    return this;
}

// -[CFeather initParam]  0x12a24
void CFeather::initParam() {}

// -[CFeather dealloc]  0x12a26
void CFeather::dealloc() { objc_release(mTexture); }

// -[CFeather create::]  0x12a64
void CFeather::create(Vec3 pos, float ang) {
    mPos = pos;
    float f = (float)(int)(ios_random() % 200);
    f = f / 1e+04f;
    f = (float)((double)f + 0.002);
    mSpd.x = f * sinf(ang);
    mSpd.y = f * cosf(ang);
    mSpd.z = 0.0f;
    double d = (double)(int)(ios_random() % 360);
    d = d * PI;
    d = d / 180.0;
    mRot[0] = (float)d;
    d = (double)((int)(ios_random() % 12) + 3);
    d = d * PI;
    d = d / 180.0;
    mRot[1] = (float)d;
    mAlpha = 1.0f;
}

// -[CFeather calc]  0x12b84
void CFeather::calc() {
    float a = mAlpha;
    if (!(a > 0.0f)) return;
    float s2 = mSpd.x + mSpd.x;
    float f = sinf((float)((double)a * 1.5707963267948966));
    f = s2 * f;
    mPos.x = f + mPos.x;
    s2 = mSpd.y + mSpd.y;
    f = sinf((float)((double)mAlpha * 1.5707963267948966));
    f = s2 * f;
    mPos.y = f + mPos.y;
    mRot[0] = mRot[0] + mRot[1];
    mAlpha = mAlpha - 0.02f;
    if (mAlpha < 0.0f) mAlpha = 0.0f;
    float sx = 0.01f * texSize(mTexture).width;
    float sy = 0.01f * texSize(mTexture).height;
    float mT[16], mS[16], mR[16], mTS[16];
    MTXTrans(mT, mPos.x, mPos.y, mPos.z);
    MTXScale(mS, sx, sy, 1.0f);
    MTXRotRad(mR, 'z', mRot[0]);
    MTXConcat(mT, mS, mTS);
    MTXConcat(mTS, mR, mRotMtx);
}

// -[CFeather draw]  0x12d1c
void CFeather::draw() {
    float a = mAlpha;
    if (a == 0.0f) return;
    float f = sinf((float)((double)a * 1.5707963267948966));
    f = f * 255.0f;
    uint8_t b = (uint8_t)(unsigned)f;
    cdata_24286[15] = b;
    cdata_24286[11] = b;
    cdata_24286[7] = b;
    cdata_24286[3] = b;
    glDisable(GL_DEPTH_TEST);
    glDisable(GL_LIGHTING);
    glEnable(GL_BLEND);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    glDisableClientState(GL_NORMAL_ARRAY);
    glEnableClientState(GL_COLOR_ARRAY);
    glEnableClientState(GL_TEXTURE_COORD_ARRAY);
    glEnable(GL_TEXTURE_2D);
    glTexEnvi(GL_TEXTURE_ENV, GL_TEXTURE_ENV_MODE, GL_MODULATE);
    glVertexPointer(3, GL_FLOAT, 0, vdata_24285);
    glColorPointer(4, GL_UNSIGNED_BYTE, 0, cdata_24286);
    glPushMatrix();
    glMultMatrixf(mRotMtx);
    if (mTexture) mTexture->draw();
    glPopMatrix();
}

// ================================================================ CHiyoko

// -[CHiyoko init:]  0x12e2c
CHiyoko* CHiyoko::init(CCore* core) {
    mTexture[0] = Texture2D::initWithImage("space_hiyoko(32pix).png");
    glBindTexture(GL_TEXTURE_2D, texName(mTexture[0]));
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    mTexture[1] = Texture2D::initWithImage("hiyoko_rocket.png");
    glBindTexture(GL_TEXTURE_2D, texName(mTexture[1]));
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    mTexture[2] = Texture2D::initWithImage("hane.png");
    mCorePtr = core;
    CGSize sz = texSize(mTexture[0]);
    sz = texSize(mTexture[0]);
    float f = sz.height / sz.width;
    f = f * 0.35f;
    MTXScale(mScaleMtx[0], 0.35f, f, 0.35f);
    MTXScale(mScaleMtx[1], 0.35f, 0.35f, 0.35f);
    for (int i = 0; i < 3; i++) mFeather[i] = (CFeather*)(new CFeather())->init();
    return this;
}

// -[CHiyoko initParam]  0x1301c
void CHiyoko::initParam() {
    mStat = 0;
    mPos[0] = Vec3{C_122[0], C_122[1], C_122[2]};
    mPos[1] = Vec3{C_123[0], C_123[1], C_123[2]};
    mSpd = 0.04f;
    mAlpha = 0.0f;
    mTouched = 0;
}

// -[CHiyoko dealloc]  0x130b0
void CHiyoko::dealloc() {
    for (int i = 0; i < 3; i++) objc_release(mFeather[i]);
    for (int i = 0; i < 3; i++) objc_release(mTexture[i]);
}

// -[CHiyoko setLaunch]  0x1312c  (timer callback: start flying in from the right)
void CHiyoko::setLaunch() {
    mStat = 2;
    mPos[0].x = 5.0f;
    float f = (float)(int)(ios_random() % 300);
    f = f / 1e+02f;
    f = f - 1.5f;
    mPos[0].y = f;
    mPos[0].z = -1.0f;
    uint32_t nanbits = 0x7fc00000;  // the original stores a quiet NaN here
    memcpy(&mPos[1].x, &nanbits, 4);
    mSpd = 0.04f;
    mAlpha = 1.0f;
    CGSize sz = texSize(mTexture[0]);
    sz = texSize(mTexture[0]);
    f = sz.height / sz.width;
    f = f * 0.35f;
    MTXScale(mScaleMtx[0], 0.35f, f, 0.35f);
    mTracksTiming = 0;
    mTracksCount = 0;
    for (int i = 0; i < 5; i++) mTracks[i].alpha = 0.0f;
}

// -[CHiyoko setLaunchTimer]  0x13244
void CHiyoko::setLaunchTimer() {
    mStat = 1;
    float f = (float)(int)(ios_random() % 600);
    f = f / 1e+01f;
    f = f + 1.2e+02f;
    mLaunchTimer = NSTimer::scheduledTimerWithTimeInterval((double)f, [this] { setLaunch(); }, false);
}

// -[CHiyoko calc]  0x132bc  (control flow checked against the disassembly)
void CHiyoko::calc() {
    unsigned s = mStat;
    if (s == 0) {
        if (!mCorePtr->isDead()) setLaunchTimer();
    } else if (s == 1) {
        if (mCorePtr->isDead()) {
            if (mLaunchTimer && mLaunchTimer->isValid()) mLaunchTimer->invalidate();
            mStat = 0;
        }
    } else {
        bool rocket = (s & 4) != 0;
        if (!rocket) {
            if (mCorePtr->isDead()) touch();
            unsigned bit4 = mStat & 4;
            if (bit4 == 0) {
                if (mStat & 2) {
                    // flying across the screen, leaving a dotted track
                    mPos[0].x = mPos[0].x - mSpd;
                    if (mPos[0].x < -5.0f) {
                        mStat = bit4;
                        mAlpha = 0.0f;
                    } else {
                        mTracksTiming = mTracksTiming + 1;
                        if (mTracksTiming > 2) {
                            for (int i = 0; i < 5; i++) {
                                if (mTracks[i].alpha == 0.0f) {
                                    mTracks[i].pos.x = 0.2f + mPos[0].x;
                                    mTracks[i].pos.y = mPos[0].y - 0.1f;
                                    mTracks[i].pos.z = mPos[0].z;
                                    mTracks[i].alpha = 0.8f;
                                    mTracksTiming = 0;
                                    break;
                                }
                            }
                        }
                    }
                }
                goto tracks;
            }
        }
        // touched: rocket away, accelerating
        mPos[0].x = mPos[0].x - mSpd;
        if (mPos[0].x < -5.0f) {
            mStat = 0;
            mAlpha = 0.0f;
        } else {
            mSpd = 0.015f + mSpd;
            if (mSpd > 1.0f) mSpd = 1.0f;
        }
    }
tracks:
    mTracksCount = 0;
    for (int i = 0; i < 5; i++) {
        float a = mTracks[i].alpha;
        if (a > 0.0f) {
            a = a - 0.06f;
            mTracks[i].alpha = a;
            if (a <= 0.0f)
                mTracks[i].alpha = 0.0f;
            else
                mTracksCount = mTracksCount + 1;
        }
    }
    for (int i = 0; i < 3; i++) mFeather[i]->calc();
}

// -[CHiyoko draw]  0x13574
void CHiyoko::draw() {
    if (mAlpha > 0.0f) {
        glDisable(GL_LIGHTING);
        glDisable(GL_DEPTH_TEST);
        glDisable(GL_BLEND);
        glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
        glEnableClientState(GL_VERTEX_ARRAY);
        glDisableClientState(GL_NORMAL_ARRAY);
        glEnableClientState(GL_COLOR_ARRAY);
        glEnableClientState(GL_TEXTURE_COORD_ARRAY);
        glEnable(GL_TEXTURE_2D);
        glTexEnvi(GL_TEXTURE_ENV, GL_TEXTURE_ENV_MODE, GL_MODULATE);
        uint8_t b = (uint8_t)(unsigned)(255.0f * mAlpha);
        cdata_24682[15] = b;
        cdata_24682[11] = b;
        cdata_24682[7] = b;
        cdata_24682[3] = b;
        glVertexPointer(3, GL_FLOAT, 0, vdata_24681);
        glColorPointer(4, GL_UNSIGNED_BYTE, 0, cdata_24682);
        glPushMatrix();
        float m[16];
        MTXTrans(m, mPos[0].x, mPos[0].y, mPos[0].z);
        MTXConcat(m, mScaleMtx[0], m);
        glMultMatrixf(m);
        Texture2D* t = (mStat & 4) ? mTexture[1] : mTexture[0];
        if (t) t->draw();
        glPopMatrix();
    }
    if (mTracksCount > 0) {
        glDisable(GL_LIGHTING);
        glDisable(GL_DEPTH_TEST);
        glEnable(GL_BLEND);
        glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
        glEnableClientState(GL_VERTEX_ARRAY);
        glDisableClientState(GL_NORMAL_ARRAY);
        glEnableClientState(GL_COLOR_ARRAY);
        glDisableClientState(GL_TEXTURE_COORD_ARRAY);
        glDisable(GL_TEXTURE_2D);
        glColorPointer(4, GL_UNSIGNED_BYTE, 0, cdata_24684);
        glPointSize(4.0f);
        for (int i = 0; i < 5; i++) {
            float a = mTracks[i].alpha;
            if (a > 0.0f) {
                a = a * 255.0f;
                cdata_24684[3] = (uint8_t)(unsigned)a;
                glVertexPointer(3, GL_FLOAT, 0, &mTracks[i].pos);
                glDrawArrays(GL_POINTS, 0, 1);
            }
        }
    }
    for (int i = 0; i < 3; i++) mFeather[i]->draw();
    if ((mStat & 2) && !(mStat & 4)) {
        // project the chick to window coordinates (relative to the viewport centre) for check::
        float proj[16], mv[16], M[16];
        glGetFloatv(GL_PROJECTION_MATRIX, proj);
        glGetFloatv(GL_MODELVIEW_MATRIX, mv);
        MTXConcat(proj, mv, M);
        float x = mPos[0].x, y = mPos[0].y, z = mPos[0].z;
        float px = x * M[0] + y * M[4];
        px = px + z * M[8];
        px = px + M[12];
        float py = x * M[1] + y * M[5];
        py = py + z * M[9];
        py = py + M[13];
        float pz = x * M[2] + y * M[6];
        pz = pz + z * M[10];
        pz = pz + M[14];
        float pw = x * M[3] + y * M[7];
        pw = pw + z * M[11];
        pw = pw + M[15];
        GLint vp[4];
        glGetIntegerv(GL_VIEWPORT, vp);  // NOTE: must report the unscaled 320x480 viewport
        float f = px / pw;
        f = f * (float)vp[2];
        mPos[1].x = f * 0.5f;
        f = py / pw;
        f = f * (float)vp[3];
        mPos[1].y = f * 0.5f;
        mPos[1].z = pz / pw;
    }
}

// -[CHiyoko draw2D]  0x13928
void CHiyoko::draw2D() {}

// -[CHiyoko check::]  0x1392a  (x, y relative to the viewport centre, same frame as mPos[1])
char CHiyoko::check(float x, float y) {
    if ((mStat & 2) && !(mStat & 4)) {
        float a = mPos[0].x;
        float b = mPos[0].y;
        a = a * a;
        b = b * b;
        a = a + b;
        a = sqrtf(a);
        if (a > mCorePtr->size()) {
            float cx = mPos[1].x;
            if (cx - 5e+01f <= x && x <= cx + 5e+01f) {
                float cy = mPos[1].y;
                if (cy - 5e+01f <= y && y <= cy + 5e+01f) {
                    touch();
                    mTouched = mTouched + 1;
                    mSpd = 0.0f;
                    // quirk: the start angle is random() % 360 used directly as radians
                    float ang = (float)(int)(ios_random() % 360);
                    for (int i = 0; i < 3; i++) {
                        mFeather[i]->create(mPos[0], ang);
                        ang = (float)((double)ang + 2.0943951023931953);
                    }
                    if (sfx) sfx->play(9);
                    return 1;
                }
            }
        }
    }
    return 0;
}

// -[CHiyoko touch]  0x13abc  (switch to the rocket sprite)
void CHiyoko::touch() {
    unsigned s = mStat;
    if ((s & 2) && !(s & 4)) {
        mStat = s | 4;
        float w1 = texSize(mTexture[1]).width;
        float f3 = texSize(mTexture[1]).height / w1;
        float f4 = w1 / texSize(mTexture[0]).width;
        f4 = f4 * 0.35f;
        f3 = f3 * f4;
        MTXScale(mScaleMtx[0], f4, f3, f4);
    }
}

// -[CHiyoko touched]  0x13b68
int CHiyoko::touched() { return mTouched; }

// -[CHiyoko setTouched:]  0x13b74
void CHiyoko::setTouched(int t) { mTouched = t; }
