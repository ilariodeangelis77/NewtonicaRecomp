// newtonica.m: the app controller (class newtonica).
// State machine, HUD, BGM mixing, touches (spin / pinch), tilt-driven screen rotation, save/load.
#include "game/newtonica.h"
#include "game/CBackground.h"
#include "game/CBgm.h"
#include "game/CButton.h"
#include "game/CCore.h"
#include "game/CFont.h"
#include "game/CGameover.h"
#include "game/CHiyoko.h"
#include "game/CMeteos.h"
#include "game/CSfx.h"
#include "game/CTitle.h"
#include "game/Enhancements.h"
#include "game/Globals.h"
#include "game/mathlib.h"

// The save file is the raw SaveData struct (newtonica102.dat, 676 bytes).
static_assert(sizeof(SaveData) == 0x2a4, "SaveData must match the original 676-byte save file");

// File-scope globals of newtonica.m
CBgm* bgm;    // 0x21958
CFont* font;  // 0x2195c
CSfx* sfx;    // 0x21960

// mButton indices. Note: slot 3 is never created (QUIT was put at +0x10), so mButton[3] is nil;
// every message to it is a no-op in the original.
enum { BTN_START = 0, BTN_CONTINUE = 1, BTN_WEB = 2, BTN_QUIT = 4, BTN_RESTART = 5, BTN_PAUSED = 6 };

static const double PI_D = 3.141592653589793;
static const double HALF_PI_D = 1.5707963267948966;

// -[newtonica setView:]  0x9bb8
void newtonica::setView(EAGLView* a1)
{
    mView = a1;
    mScrn.rect = EAGLView_layerBounds(mView);
    setScrnRot();
}

// -[newtonica initApp:]  0x9c10
void newtonica::initApp(EAGLView* a1)
{
    setView(a1);
    mTextures[0] = Texture2D::initWithImage("newlife_waku.png");
    mTextures[1] = Texture2D::initWithImage("newlife_naka.png");
    mTextures[2] = Texture2D::initWithImage("lifezero_anime1.png");
    mTextures[3] = Texture2D::initWithImage("lifezero_anime2.png");
    mTextures[4] = Texture2D::initWithImage("lifezero_anime3.png");
    font = (CFont*)(new CFont())->init();
    initSound();
    mTitle = (CTitle*)(new CTitle())->init();
    mGameover = (CGameover*)(new CGameover())->init();
    mCore = (CCore*)(new CCore())->init();
    mMeteos = (CMeteos*)(new CMeteos())->init(mCore);
    mHiyoko = (CHiyoko*)(new CHiyoko())->init(mCore);
    mButton[0] = (CButton*)(new CButton())->initWithString("START", 30.0f);
    mButton[1] = (CButton*)(new CButton())->initWithString("CONTINUE", 30.0f);
    mButton[2] = (CButton*)(new CButton())->initWithString("WEB", 30.0f);
    mButton[4] = (CButton*)(new CButton())->initWithString("QUIT", 30.0f);
    mButton[5] = (CButton*)(new CButton())->initWithString("RESTART", 30.0f);
    mButton[6] = (CButton*)(new CButton())->initWithString("PAUSED", 30.0f);

    // digits 0-9 of font.png (glyphs 26..35) for the HUD
    mScore.texture = Texture2D::initWithImage("font.png");
    float w = (mScore.texture ? mScore.texture->maxS() : 0.0f) / 36.0f;
    float maxT = mScore.texture ? mScore.texture->maxT() : 0.0f;
    for (int i = 0; i != 10; i++) {
        float s0 = w * (float)(i + 26);
        float s1 = w + s0;
        mScore.coord[i][0] = s0;
        mScore.coord[i][1] = maxT;
        mScore.coord[i][2] = s1;
        mScore.coord[i][3] = maxT;
        mScore.coord[i][4] = s0;
        mScore.coord[i][5] = 0.0f;
        mScore.coord[i][6] = s1;
        mScore.coord[i][7] = 0.0f;
    }
    mScore.last = mSaveData.score;
    for (int i = 0; i != 5; i++) mScore.high[i] = mSaveData.hiscore[i];

    // life gauge quad: one tenth of newlife_naka.png
    CGSize cs = mTextures[1] ? mTextures[1]->contentSize() : CGSizeMake(0, 0);  // (sent twice)
    float x0 = (cs.width / -10.0f) * 0.5f;
    float y0 = cs.height * -0.5f;
    float x1 = (cs.width / 10.0f) * 0.5f;
    float y1 = cs.height * 0.5f;
    mLifeGage.vdata[0] = Vec3{x0, y0, 0.0f};
    mLifeGage.vdata[1] = Vec3{x1, y0, 0.0f};
    mLifeGage.vdata[2] = Vec3{x0, y1, 0.0f};
    mLifeGage.vdata[3] = Vec3{x1, y1, 0.0f};
    for (int i = 0; i != 10; i++) {
        Color4ub c = {0xff, 0xff, 0xff, 0};
        mLifeGage.cdata[i][3] = c;
        mLifeGage.cdata[i][2] = c;
        mLifeGage.cdata[i][1] = c;
        mLifeGage.cdata[i][0] = c;
    }
    w = (mTextures[1] ? mTextures[1]->maxS() : 0.0f) / 10.0f;
    maxT = mTextures[1] ? mTextures[1]->maxT() : 0.0f;
    for (int i = 0; i != 10; i++) {
        float s0 = w * (float)(9 - i);
        float s1 = w + s0;
        mLifeGage.coord[i][0] = s0;
        mLifeGage.coord[i][1] = maxT;
        mLifeGage.coord[i][2] = s1;
        mLifeGage.coord[i][3] = maxT;
        mLifeGage.coord[i][4] = s0;
        mLifeGage.coord[i][5] = 0.0f;
        mLifeGage.coord[i][6] = s1;
        mLifeGage.coord[i][7] = 0.0f;
    }
    initAppParam();
    mNeedSave = 0;
    for (int i = 0; i != 7; i++) {
        mBgm.play[i] = 0;
        mBgm.vol[i] = 0.0f;
    }
}

// -[newtonica initAppParam]  0xa208  (also the "back to title" reset)
void newtonica::initAppParam()
{
    float m[16];
    mTouches.dist[2] = 0.0f;
    mTouches.dist[1] = 0.0f;
    mTouches.pinch = 0;
    mAccel.dir = 180;
    mAccel.rot = (float)((double)mAccel.dir * PI_D / 180.0);
    MTXRotRad(mAccel.mtx, 'z', (float)((double)mAccel.rot - HALF_PI_D));
    mAccel.first = 1;
    mCam.pos[0] = *(const Vec3*)NTDATA(0x17d0c);  // C.136: {0, 0, 10}
    mCam.pos[1] = mCam.pos[0];
    mCam.pos[2] = mCam.pos[1];
    mCam.up[0] = *(const Vec3*)NTDATA(0x17d00);  // C.137: {0, 1, 0}
    MTXMultVec(mAccel.mtx, &mCam.up[0], &mCam.up[1]);
    mLight.pos[0][0] = 0.1f;
    mLight.pos[0][1] = 0.1f;
    mLight.pos[0][2] = 1.0f;
    mLight.pos[0][3] = 0.0f;
    MTXRotRad(m, 'z', -(float)((double)mAccel.rot - HALF_PI_D));
    MTXMultVec(m, mLight.pos[0], mLight.pos[1]);
    setListenerPosition(&mCam.pos[0]);
    mTitle->initParam();
    mGameover->initParam();
    mCore->initParam();
    mMeteos->initParam();
    mHiyoko->initParam();
    mButton[0]->initParam();
    mButton[1]->initParam();
    mButton[2]->initParam();
    mButton[4]->initParam();
    mButton[5]->initParam();
    mButton[6]->initParam();
    CGSize sz;
    if (mSaveData.iscontinue == 0) {
        mButton[BTN_START]->setPosition(-100.0f, 0.0f);
        mButton[BTN_WEB]->setPosition(110.0f, -165.0f);
        mButton[BTN_START]->activate();
    } else {
        mSaveData.iscontinue = 0;
        sz = mButton[BTN_START]->getSize();
        mButton[BTN_START]->setPosition(-100.0f, 240.0f - (0.5f * sz.height + 24.0f));
        sz = mButton[BTN_CONTINUE]->getSize();
        mButton[BTN_CONTINUE]->setPosition(-100.0f, (0.5f * sz.height + 24.0f) - 240.0f);
        mButton[BTN_WEB]->setPosition(110.0f, -165.0f);
        mButton[BTN_START]->activate();
        mButton[BTN_CONTINUE]->activate();
    }
    mButton[BTN_WEB]->activate();
    sz = mButton[BTN_QUIT]->getSize();
    mButton[BTN_QUIT]->setPosition(-125.0f, 240.0f - (0.5f * sz.height + 16.0f));
    sz = mButton[BTN_RESTART]->getSize();
    mButton[BTN_RESTART]->setPosition(-125.0f, (0.5f * sz.height + 16.0f) - 240.0f);
    mButton[BTN_PAUSED]->setPosition(0.0f, 0.0f);
    setScrnRot();
    for (int i = 0; i != 10; i++) {
        mLifeGage.alpha[i] = 0.0f;
        uint8_t a = (uint8_t)(unsigned)(255.0f * mLifeGage.alpha[i]);
        mLifeGage.cdata[i][3].a = a;
        mLifeGage.cdata[i][2].a = a;
        mLifeGage.cdata[i][1].a = a;
        mLifeGage.cdata[i][0].a = a;
    }
    mBgm.curr = -1;
    mBgm.next = 3;
    mPause.status = 0;
    mPause.volume = 1.0f;
    initDrawEnv();
}

// -[newtonica initDrawEnv]  0xa694
void newtonica::initDrawEnv()
{
    glScissor(0, 0, (int)mScrn.rect.size.width, (int)mScrn.rect.size.height);
    glEnable(GL_SCISSOR_TEST);
    glFrontFace(GL_CCW);
    glEnable(GL_CULL_FACE);
    glCullFace(GL_BACK);
    glShadeModel(GL_SMOOTH);
    glEnable(GL_POINT_SMOOTH);
    glHint(GL_PERSPECTIVE_CORRECTION_HINT, GL_DONT_CARE);
    glEnable(GL_NORMALIZE);
    glEnable(GL_ALPHA_TEST);
    glAlphaFunc(GL_GREATER, 0.0f);
    glEnable(GL_DEPTH_TEST);
    glDisable(GL_DEPTH_TEST);
    glDisable(GL_LIGHTING);
    glDisable(GL_BLEND);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    glDisable(GL_TEXTURE_2D);
    glTexEnvi(GL_TEXTURE_ENV, GL_TEXTURE_ENV_MODE, GL_REPLACE);
    glEnableClientState(GL_VERTEX_ARRAY);
    glDisableClientState(GL_NORMAL_ARRAY);
    glDisableClientState(GL_COLOR_ARRAY);
    glDisableClientState(GL_TEXTURE_COORD_ARRAY);
    glLightfv(GL_LIGHT0, GL_AMBIENT, (const GLfloat*)NTDATA(0x17cf0));   // LIGHT_AMBIENT
    glLightfv(GL_LIGHT0, GL_DIFFUSE, (const GLfloat*)NTDATA(0x17ce0));   // LIGHT_DIFFUSE
    glLightfv(GL_LIGHT0, GL_SPECULAR, (const GLfloat*)NTDATA(0x17cd0));  // LIGHT_SPECULAR
    glLightfv(GL_LIGHT0, GL_POSITION, mLight.pos[1]);
    glEnable(GL_LIGHT0);
    glMaterialfv(GL_FRONT_AND_BACK, GL_DIFFUSE, (const GLfloat*)NTDATA(0x17cc0));    // MAT_DIFFUSE
    glMaterialfv(GL_FRONT_AND_BACK, GL_AMBIENT, (const GLfloat*)NTDATA(0x17cb0));    // MAT_AMBIENT
    glMaterialfv(GL_FRONT_AND_BACK, GL_SPECULAR, (const GLfloat*)NTDATA(0x17ca0));   // MAT_SPECULAR
    glMaterialfv(GL_FRONT_AND_BACK, GL_SHININESS, (const GLfloat*)NTDATA(0x17c9c));  // MAT_SHININESS
}

// -[newtonica releaseApp]  0xa84c
void newtonica::releaseApp()
{
    for (int i = 0; i != 5; i++) objc_release(mTextures[i]);
    objc_release(mScore.texture);
    objc_release(mHiyoko);
    objc_release(mMeteos);
    objc_release(mCore);
    for (int i = 0; i != 7; i++) objc_release(mButton[i]);
    objc_release(mGameover);
    objc_release(mTitle);
    objc_release(font);
    releaseSound();
}

// -[newtonica gatherSaveInfo]  0xa934
void newtonica::gatherSaveInfo()
{
    mSaveData.score = mScore.last;
    for (int i = 0; i != 5; i++) mSaveData.hiscore[i] = mScore.high[i];
    if (mTitle->isActive() == 0 && mGameover->isActive() == 0 && !mCore->isDead()) {
        // a game is running: suspend it (CONTINUE on next launch)
        mSaveData.iscontinue = 1;
        mCore->gatherSaveInfo(&mSaveData.core);
        mMeteos->gatherSaveInfo(&mSaveData.meteo);
        mSaveData.hiyoko = mHiyoko->touched();
        mSaveData.camz = mCam.pos[1].z;
        return;
    }
    mSaveData.iscontinue = 0;
}

// -[newtonica restoreSaveInfo]  0xaa30
void newtonica::restoreSaveInfo()
{
    mCore->restoreSaveInfo(&mSaveData.core);
    mMeteos->restoreSaveInfo(&mSaveData.meteo);
    mHiyoko->setTouched(mSaveData.hiyoko);
    float camz = mSaveData.camz;
    mCam.pos[2].z = camz;
    mCam.pos[1].z = camz;
    int n = (int)(mCore->life() / 10.0f);
    if (10 < n) n = 10;
    for (int i = 0; i < n; i++) {
        if (mLifeGage.alpha[i] < 1.0f) mLifeGage.alpha[i] = 1.0f;
        uint8_t a = (uint8_t)(unsigned)(255.0f * mLifeGage.alpha[i]);
        mLifeGage.cdata[i][3].a = a;
        mLifeGage.cdata[i][2].a = a;
        mLifeGage.cdata[i][1].a = a;
        mLifeGage.cdata[i][0].a = a;
    }
    mMeteos->calc();
}

// -[newtonica save]  0xab88
// Original quirk: the autoreleased NSData from dataWithBytes:length: is also -release'd (over-release).
uint8_t newtonica::save()
{
    if (mNeedSave == 0) return 1;
    gatherSaveInfo();
    std::string path = NSDocuments_path("newtonica102.dat");
    uint8_t ok = NSData_writeToFile(path, &mSaveData, 0x2a4) ? 1 : 0;
    // (if ok: an empty 5-iteration loop over the high scores -- a compiled-out log)
    return ok;
}

// -[newtonica load]  0xac68
uint8_t newtonica::load()
{
    std::string path = NSDocuments_path("newtonica102.dat");
    bool ok = NSData_readFile(path, &mSaveData, 0x2a4);
    // (if ok: an empty 5-iteration loop -- a compiled-out log)
    return ok ? 1 : 0;
}

// -[newtonica calc]  0xad40
void newtonica::calc()
{
    // "bl 0xb5aa" jumps straight into the epilogue: return without touching mCalcDone/mDrawDone.
    // (true on the very first frame, before the first setDrawDone:1)
    if (mDrawDone == 0) return;

    if (isPaused() != 0) {
        if (mPause.volume > 0.0f) {
            mPause.volume = mPause.volume - 0.1f;
            if (mPause.volume <= 0.0f) {
                mPause.volume = 0.0f;
                SoundEngine_SetMasterVolume(mPause.volume);
            }
        }
        if (mPause.status < 0) {  // "PAUSED" shown, waiting for a tap
            if (mButton[BTN_PAUSED]->active() != 0 || mButton[BTN_PAUSED]->alpha() > 0.0f)
                mButton[BTN_PAUSED]->calc();
        }
        goto done;
    }

    if (mPause.volume < 1.0f) {
        mPause.volume = mPause.volume + 0.1f;
        if (mPause.volume >= 1.0f) {
            mPause.volume = 1.0f;
            SoundEngine_SetMasterVolume(mPause.volume);
        }
    }

    {  // animated screen rotation towards mAccel.dir (12 degrees per frame)
        float target = (float)((double)mAccel.dir * PI_D / 180.0);
        float rot = mAccel.rot;
        bool changed = false;
        if (target < rot) {
            rot = (float)((double)rot - 0.20943951023931953);
            mAccel.rot = rot;
            if (target > rot) mAccel.rot = target;
            changed = true;
        } else if (target > rot) {
            rot = (float)((double)rot + 0.20943951023931953);
            mAccel.rot = rot;
            if (target < rot) mAccel.rot = target;
            changed = true;
        }
        if (changed) {
            MTXRotRad(mAccel.mtx, 'z', (float)((double)mAccel.rot - HALF_PI_D));
            MTXMultVec(mAccel.mtx, &mCam.up[0], &mCam.up[1]);
        }
    }

    if (mTouches.dist[1] != 0.0f) {  // pinch zoom
        float prevz = mCam.pos[1].z;
        mCam.pos[2].z = prevz;
        mCam.pos[1].z = mTouches.dist[1] / 6.0f + mCam.pos[1].z;
        if (mCam.pos[1].z > 20.0f) mCam.pos[1].z = 20.0f;
        if (mCam.pos[1].z < 10.0f) mCam.pos[1].z = 10.0f;
        float d = mTouches.dist[1];
        float dir = d * mTouches.dist[2];
        mTouches.dist[2] = d;
        mTouches.dist[1] = 0.0f;
        if (sfx->isPlaying(16) == 0 || dir < 0.0f || (mTouches.pinch == 1 && prevz != mCam.pos[1].z))
            sfx->play(16);  // nc_SE_pinchinout
        mTouches.pinch = 2;
    }

    {  // camera z follows the pinch target at 1.4 per frame
        float z = mCam.pos[0].z;
        float tz = mCam.pos[1].z;
        if (z > tz) {
            z = z - 1.4f;
            mCam.pos[0].z = z;
            tz = mCam.pos[1].z;
            if (z < tz) mCam.pos[0].z = tz;
        } else if (z < tz) {
            z = z + 1.4f;
            mCam.pos[0].z = z;
            tz = mCam.pos[1].z;
            if (z > tz) mCam.pos[0].z = tz;
        }
    }
    setListenerPosition(&mCam.pos[0]);
    {
        float m[16];
        MTXRotRad(m, 'z', -(float)((double)mAccel.rot - HALF_PI_D));
        MTXMultVec(m, mLight.pos[0], mLight.pos[1]);
    }
    changeBgm();

    if (mAccel.first == 0) {
        if (mTitle->isActive() == 0 && mNeedSave == 0) mNeedSave = 1;
        if (mTitle->isDone() == 0) {
            mTitle->calc();
            if (mTitle->getIntensity() == 0.0f) openURL();  // WEB button: title fades to black first
        }
        if (mGameover->isActive() != 0) {
            int r = mGameover->calc();
            if (r == -1) {  // tally finished: show QUIT / RESTART
                mButton[BTN_QUIT]->activate();
                mButton[BTN_RESTART]->activate();
            } else if (r == 1) {  // QUIT fade finished: back to the title
                initAppParam();
            }
        }
        if (mTitle->isDone() != 0) {
            if (mGameover->step() < 4) {
                mCore->calc();
                mMeteos->calc();
                mHiyoko->calc();
            }
        }
        for (int i = 0; i != 7; i++) {
            CButton* b = mButton[i];  // (mButton[3] is nil: active/alpha return 0)
            if (b == nullptr) continue;
            if (b->active() != 0 || b->alpha() > 0.0f) b->calc();
        }
    } else {
        // first ~11 frames after initAppParam: nothing runs (static counter, never reset)
        unsigned* k = (unsigned*)NTDATA(0x21920);  // k.26497 (__bss)
        unsigned kv = *k;
        *k = kv + 1;
        if (10 < kv) mAccel.first = 0;
    }

    {  // life gauge pieces fade in/out
        int n = (int)(mCore->life() / 10.0f);
        if (10 < n) n = 10;
        int i = 0;
        for (; i < n; i++) {
            if (mLifeGage.alpha[i] < 1.0f) {
                mLifeGage.alpha[i] = mLifeGage.alpha[i] + 0.2f;
                if (mLifeGage.alpha[i] > 1.0f) mLifeGage.alpha[i] = 1.0f;
                uint8_t a = (uint8_t)(unsigned)(255.0f * mLifeGage.alpha[i]);
                mLifeGage.cdata[i][3].a = a;
                mLifeGage.cdata[i][2].a = a;
                mLifeGage.cdata[i][1].a = a;
                mLifeGage.cdata[i][0].a = a;
            }
        }
        for (; n < 10; n++) {
            if (mLifeGage.alpha[n] > 0.0f) {
                mLifeGage.alpha[n] = mLifeGage.alpha[n] - 0.2f;
                if (mLifeGage.alpha[n] < 0.0f) mLifeGage.alpha[n] = 0.0f;
                uint8_t a = (uint8_t)(unsigned)(255.0f * mLifeGage.alpha[n]);
                mLifeGage.cdata[n][3].a = a;
                mLifeGage.cdata[n][2].a = a;
                mLifeGage.cdata[n][1].a = a;
                mLifeGage.cdata[n][0].a = a;
            }
        }
    }

    if (mCore->isDead() && mGameover->isActive() == 0) mGameover->activate(1);
    if (mCore->isDeadDone() && mGameover->step() == 1) {
        mGameover->activate(2);
        int score = mCore->getScore(1);
        int level = mCore->level();
        int touched = mHiyoko->touched();
        mGameover->setScore(score, level * 100, touched * 50);
        mScore.last = touched * 50 + score + level * 100;
        if (99999 < mScore.last) mScore.last = 99999;
        // ENHANCEMENT practice options (infinite life / start level / slow motion): the score is
        // shown but not entered in the high-score table (-[newtonica calc] 0xad40). The suspended
        // game save is unaffected.
        for (int i = 0; i != 5 && !enh().practiceActive(); i++) {
            if (mScore.high[i] <= mScore.last) {
                for (int j = 4; i < j; j--) mScore.high[j] = mScore.high[j - 1];
                mScore.high[i] = mScore.last;
                break;
            }
        }
    }
done:
    mCalcDone = 1;
    mDrawDone = 0;
}

// -[newtonica calcThread]  0xb604
// Original: autorelease pool, [self calc], [NSThread exit]. Never started (no detachNewThread
// selector in the binary); kept as a plain call.
void newtonica::calcThread()
{
    calc();
}

// -[newtonica draw]  0xb660
void newtonica::draw()
{
    if (isPaused() != 0 && 0 < mPause.status) return;  // nothing is drawn while paused
    glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);

    // Slide offset of the 3D view: the title picture slides up as it fades (and the game view
    // slides back on RESTART, gameover step 6). Only read on the paths that set it.
    float slide = 0.0f;
    int vy, vw, vh;
    if (mTitle->isDone() == 0) {
        float h = mScrn.rect.size.height;
        slide = h * sinf((float)((double)(1.0f - mTitle->getAlpha()) * HALF_PI_D));
        float hh = mScrn.rect.size.height;
        vy = (int)(slide - hh);
        vw = (int)mScrn.rect.size.width;
        vh = (int)hh;
    } else if (mGameover->step() != 6) {
        vw = (int)mScrn.rect.size.width;
        vh = (int)mScrn.rect.size.height;
        vy = 0;
    } else {
        float h = mScrn.rect.size.height;
        slide = h * sinf((float)((double)(1.0f - mGameover->getAlpha()) * HALF_PI_D));
        float hh = mScrn.rect.size.height;
        vy = (int)(slide - hh);
        vw = (int)mScrn.rect.size.width;
        vh = (int)hh;
    }
    glViewport(0, vy, vw, vh);
    glMatrixMode(GL_PROJECTION);
    glLoadIdentity();
    float t = mScrn.rect.size.height / mScrn.rect.size.width;
    t = t * 0.15f;
    glFrustumf(-0.15f, 0.15f, -t, t, 1.0f, 100.0f);
    glMatrixMode(GL_MODELVIEW);
    MTXLookAt(mCam.viewMtx, &mCam.pos[0].x, &mCam.up[1].x, (const float*)NTDATA(0x21924));  // to.26791 = {0,0,0}
    glLoadMatrixf(mCam.viewMtx);
    if (mTitle->isActive() == 0 && mGameover->step() != 3 && mGameover->step() != 4 && mGameover->step() != 5) {
        if (mTitle->isDone() == 0 || mGameover->step() == 6) {
            mCore->draw();
        } else {
            mHiyoko->draw();
            mCore->draw();
            mMeteos->draw();
            mCore->drawStars(1);
        }
    }

    glMatrixMode(GL_PROJECTION);
    glLoadIdentity();
    float w = mScrn.rect.size.width;
    float h = mScrn.rect.size.height;
    glOrthof(w * -0.5f, w * 0.5f, h * -0.5f, h * 0.5f, -1.0f, 1.0f);
    glMatrixMode(GL_MODELVIEW);
    glLoadIdentity();
    glDisable(GL_DEPTH_TEST);
    glDisable(GL_LIGHTING);
    glDisable(GL_BLEND);
    glCullFace(GL_BACK);
    glDisableClientState(GL_NORMAL_ARRAY);
    glDisableClientState(GL_COLOR_ARRAY);
    glEnableClientState(GL_TEXTURE_COORD_ARRAY);
    glEnable(GL_TEXTURE_2D);
    mHiyoko->draw2D();
    if (mTitle->isActive() == 0 && mGameover->isActive() == 0) {
        drawScore();
        drawLevel();
    }
    if (mTitle->isActive() == 0 && mGameover->isActive() == 0) drawLifeGage();

    if (mTitle->isDone() == 0) {
        vy = (int)slide;
        vw = (int)mScrn.rect.size.width;
        vh = (int)mScrn.rect.size.height;
    } else {
        vw = (int)mScrn.rect.size.width;
        vh = (int)mScrn.rect.size.height;
        vy = 0;
    }
    glViewport(0, vy, vw, vh);
    mTitle->draw(mScrn.rect);
    drawHighScore();
    if (mGameover->step() == 6) {
        vy = (int)slide;
        vw = (int)mScrn.rect.size.width;
        vh = (int)mScrn.rect.size.height;
    } else {
        vw = (int)mScrn.rect.size.width;
        vh = (int)mScrn.rect.size.height;
        vy = 0;
    }
    glViewport(0, vy, vw, vh);
    mGameover->draw(mScrn.rect);
    glDisable(GL_BLEND);
    for (int i = 0; i != 6; i++) {  // (PAUSED, slot 6, only below)
        CButton* b = mButton[i];
        if (b == nullptr) continue;
        if (b->active() != 0 || b->alpha() > 0.0f) b->draw();
    }
    if (isPaused() != 0) {
        // dark overlay + "PAUSED"
        float v[12];
        memcpy(v, NTDATA(0x17d18), sizeof(v));  // C.346: full-screen quad
        glDisable(GL_DEPTH_TEST);
        glDisable(GL_LIGHTING);
        glEnable(GL_BLEND);
        glDisable(GL_TEXTURE_2D);
        glDisableClientState(GL_NORMAL_ARRAY);
        glEnableClientState(GL_COLOR_ARRAY);
        glDisableClientState(GL_TEXTURE_COORD_ARRAY);
        glVertexPointer(3, GL_FLOAT, 0, v);
        glColorPointer(4, GL_UNSIGNED_BYTE, 0, NTDATA(0x1f898));  // cdata.26807
        glDrawArrays(GL_TRIANGLE_STRIP, 0, 4);
        glDisable(GL_BLEND);
        glEnable(GL_TEXTURE_2D);
        glTexEnvi(GL_TEXTURE_ENV, GL_TEXTURE_ENV_MODE, GL_MODULATE);
        glEnableClientState(GL_TEXTURE_COORD_ARRAY);
        glAlphaFunc(GL_GREATER, 0.3f);
        mButton[BTN_PAUSED]->draw();
        glAlphaFunc(GL_GREATER, 0.0f);
    }
}

// -[newtonica initSound]  0xbd50
// AudioSessionInitialize(interruptionListenerCallback) / SetProperty(category) / SetActive(YES)
// are no-ops on PC and dropped.
void newtonica::initSound()
{
    SoundEngine_Initialize(44100.0f);
    bgm = (CBgm*)(new CBgm())->init();
    sfx = (CSfx*)(new CSfx())->init();
}

// -[newtonica releaseSound]  0xbdd8
void newtonica::releaseSound()
{
    objc_release(sfx);
    objc_release(bgm);
    // (AudioSessionSetActive(NO) dropped)
    SoundEngine_Teardown();
}

// -[newtonica setListenerPosition:]  0xbe10
void newtonica::setListenerPosition(Vec3* a1)
{
    float x = 0.2f * a1->x;
    float y = 0.2f * a1->y;
    float z = 0.2f * a1->z;
    SoundEngine_SetListenerPosition(x, y, z);
}

// -[newtonica changeBgm]  0xbe4c
// Slots: 0 title, 1 count(short) (life zero), 2 gameover, 3..6 Track1..4 (all four loop together
// during play; the one matching the life level is at full volume, the others fade to 0).
void newtonica::changeBgm()
{
    // slot 0: title music
    if (mTitle->isActive() == 0) {
        if (mBgm.play[0] != 0) {
            mBgm.vol[0] = mBgm.vol[0] - 0.05f;
            if (mBgm.vol[0] > 0.0f) {
                bgm->setVolume_volume(0, mBgm.vol[0]);
            } else {
                mBgm.play[0] = 0;
                mBgm.vol[0] = 0.0f;
                bgm->stop(0);
            }
        }
    } else if (mBgm.play[0] == 0) {
        mBgm.play[0] = 1;
        mBgm.vol[0] = 1.0f;
        bgm->play_volume(0, mBgm.vol[0]);
    }

    // slots 1/2: life-zero jingle, then game-over music
    if (!mCore->isDead()) {
        if (mBgm.play[1] != 0) {
            mBgm.vol[1] = mBgm.vol[1] - 0.05f;
            if (mBgm.vol[1] > 0.0f) {
                bgm->setVolume_volume(1, mBgm.vol[1]);
            } else {
                mBgm.play[1] = 0;
                mBgm.vol[1] = 0.0f;
                bgm->stop(1);
            }
        }
        if (mBgm.play[2] != 0) {
            mBgm.vol[2] = mBgm.vol[2] - 0.05f;
            if (mBgm.vol[2] > 0.0f) {
                bgm->setVolume_volume(2, mBgm.vol[2]);
            } else {
                mBgm.play[2] = 0;
                mBgm.vol[2] = 0.0f;
                bgm->stop(2);
            }
        }
    } else if (mCore->isDeadDone()) {
        if (mGameover->step() < 4) {
            if (mBgm.play[1] == 0) {
                mBgm.play[1] = 1;
                mBgm.vol[1] = 1.0f;
                bgm->play_volume(1, mBgm.vol[1]);
            }
        } else {
            if (mBgm.play[1] != 0) {
                mBgm.vol[1] = mBgm.vol[1] - 0.05f;
                if (mBgm.vol[1] > 0.0f) {
                    bgm->setVolume_volume(1, mBgm.vol[1]);
                } else {
                    mBgm.play[1] = 0;
                    mBgm.vol[1] = 0.0f;
                    bgm->stop(1);
                }
            }
            if (mBgm.play[2] == 0) {
                mBgm.play[2] = 1;
                mBgm.vol[2] = 1.0f;
                bgm->play_volume(2, mBgm.vol[2]);
            }
        }
    }

    // slots 3..6: game tracks
    if (mTitle->isActive() != 0 || mCore->isDead()) {
        for (int i = 3; i != 7; i++) {
            if (mBgm.play[i] != 0) {
                mBgm.vol[i] = mBgm.vol[i] - 0.02f;
                if (!(mBgm.vol[i] >= 0.0f)) {
                    mBgm.vol[i] = 0.0f;
                    if (mBgm.play[i] != 0) {
                        mBgm.play[i] = 0;
                        bgm->stop(i);
                        return;  // (sic: one track stopped per frame)
                    }
                } else {
                    bgm->setVolume_volume(i, mBgm.vol[i]);
                }
            }
        }
        return;
    }
    if (mTitle->isDone() == 0) return;
    if (mGameover->isActive() != 0) return;
    if (!mCore->isDead()) {
        if (mCore->life() >= 90.0f) {
            if (mBgm.next != 6) mBgm.next = 6;
        } else if (mCore->life() >= 70.0f) {
            if (mBgm.next != 5) mBgm.next = 5;
        } else if (mCore->life() >= 40.0f) {
            if (mBgm.next != 4) mBgm.next = 4;
        } else if (mCore->life() >= 0.0f) {
            if (mBgm.next != 3) mBgm.next = 3;
        }
    } else {
        if (mBgm.next != -1) mBgm.next = -1;
    }
    if (mBgm.curr != mBgm.next) mBgm.curr = mBgm.next;
    for (int i = 3; i != 7; i++) {
        if (mBgm.curr == i) {
            if (mBgm.vol[i] < 1.0f) mBgm.vol[i] = 1.0f;
        } else {
            mBgm.vol[i] = mBgm.vol[i] - 0.1f;
            if (mBgm.vol[i] < 0.0f) mBgm.vol[i] = 0.0f;
        }
        if (mBgm.play[i] == 0) {
            mBgm.play[i] = 1;
            bgm->play_volume(i, mBgm.vol[i]);
        } else {
            bgm->setVolume_volume(i, mBgm.vol[i]);
        }
    }
}

// -[newtonica pauseBgm]  0xc34c  (unused)
void newtonica::pauseBgm()
{
    for (int i = 0; i != 7; i++)
        if (mBgm.play[i] != 0) bgm->pause(i);
}

// -[newtonica resumeBgm]  0xc388
void newtonica::resumeBgm()
{
    for (int i = 0; i != 7; i++)
        if (mBgm.play[i] != 0) bgm->resume(i);
}

// -[newtonica stopBgm]  0xc3c4
void newtonica::stopBgm()
{
    for (int i = 0; i != 7; i++) {
        if (mBgm.play[i] != 0) {
            bgm->stop(i);
            mBgm.play[i] = 0;
        }
    }
}

// -[newtonica setScrnRot]  0xc414
// Lays out the HUD matrices (score digits, level digits, life gauge) for the current orientation.
// mAccel.dir is always 0, 90 or 180 (other values would read uninitialised locals in the original).
void newtonica::setScrnRot()
{
    float W = mScrn.rect.size.width, H = mScrn.rect.size.height;
    float ang = 0.0f;
    int dir = mAccel.dir;
    if (dir == 0) ang = 1.5707964f;
    else if (dir == 90) ang = 0.0f;
    else if (dir == 180) ang = -1.5707964f;
    MTXRotRad(mScrn.rotMtx, 'z', ang);

    float x = 0, y = 0, dx = 0, dy = 0;
    // score: 10 digit slots
    dir = mAccel.dir;
    if (dir == 0) {
        x = -0.5f * W + 11.0f;
        y = -0.5f * H + 11.0f;
        dy = 22.0f;
        dx = 0.0f;
    } else if (dir == 90) {
        x = -0.5f * W + 11.0f;
        y = 0.5f * H - 11.0f;
        dx = 22.0f;
        dy = 0.0f;
    } else if (dir == 180) {
        x = 0.5f * W - 11.0f;
        y = 0.5f * H - 11.0f;
        dy = -22.0f;
        dx = 0.0f;
    }
    for (int i = 0; i != 10; i++) {
        MTXTrans(mScore.mtx[i], x, y, 0.0f);
        MTXConcat(mScore.mtx[i], mScrn.rotMtx, mScore.mtx[i]);
        x = x + dx;
        y = y + dy;
    }
    // level: 2 digit slots
    dir = mAccel.dir;
    if (dir == 0) {
        x = -0.5f * W + 11.0f;
        y = 0.5f * H - 33.0f;
        dy = 22.0f;
        dx = 0.0f;
    } else if (dir == 90) {
        x = 0.5f * W - 33.0f;
        y = 0.5f * H - 11.0f;
        dx = 22.0f;
        dy = 0.0f;
    } else if (dir == 180) {
        x = 0.5f * W - 11.0f;
        y = -0.5f * H + 33.0f;
        dy = -22.0f;
        dx = 0.0f;
    }
    for (int i = 0; i != 2; i++) {
        MTXTrans(mLevel.mtx[i], x, y, 0.0f);
        MTXConcat(mLevel.mtx[i], mScrn.rotMtx, mLevel.mtx[i]);
        x = x + dx;
        y = y + dy;
    }
    // life gauge: 10 pieces + frame
    dir = mAccel.dir;
    if (dir == 0) {
        x = -0.5f * W + 11.0f;
        y = 0.5f * H - 44.0f;
        dx = 0.0f;
        dy = 1.0f;
    } else if (dir == 90) {
        x = 0.5f * W - 44.0f;
        y = 0.5f * H - 11.0f;
        dx = 1.0f;
        dy = 0.0f;
    } else if (dir == 180) {
        x = 0.5f * W - 11.0f;
        y = -0.5f * H + 44.0f;
        dx = 0.0f;
        dy = -1.0f;
    }
    CGSize cs = mTextures[1] ? mTextures[1]->contentSize() : CGSizeMake(0, 0);
    float f = cs.width / 10.0f;
    float fx = dx * f;
    float px = x + fx * -0.5f;
    float fy = dy * f;
    float py = y + fy * -0.5f;
    for (int i = 0; i != 10; i++) {
        MTXTrans(mLifeGage.mtx[i], px, py, 0.0f);
        MTXConcat(mLifeGage.mtx[i], mScrn.rotMtx, mLifeGage.mtx[i]);
        px = px - fx;
        py = py - fy;
    }
    cs = mTextures[0] ? mTextures[0]->contentSize() : CGSizeMake(0, 0);
    px = x + (dx * cs.width) * -0.5f;
    py = y + (dy * cs.width) * -0.5f;
    MTXTrans(mLifeGage.mtx[10], px, py, 0.0f);
    MTXConcat(mLifeGage.mtx[10], mScrn.rotMtx, mLifeGage.mtx[10]);
}

// -[newtonica drawScore]  0xc858
void newtonica::drawScore()
{
    char buf[10];
    sprintf(buf, "%d", mCore->getScore(0));
    glDisableClientState(GL_NORMAL_ARRAY);
    glEnableClientState(GL_COLOR_ARRAY);
    glEnableClientState(GL_TEXTURE_COORD_ARRAY);
    glEnable(GL_TEXTURE_2D);
    glTexEnvi(GL_TEXTURE_ENV, GL_TEXTURE_ENV_MODE, GL_MODULATE);
    glBindTexture(GL_TEXTURE_2D, mScore.texture ? mScore.texture->name() : 0);
    glVertexPointer(3, GL_FLOAT, 0, NTDATA(0x1f8b8));                  // vdata.27279
    glColorPointer(4, GL_UNSIGNED_BYTE, 0, NTDATA(0x1f8a8));           // cdata.27280
    glPushMatrix();
    int slot = 0;
    for (const char* p = buf; *p != 0; p++) {
        glLoadMatrixf(mScore.mtx[slot]);
        glTexCoordPointer(2, GL_FLOAT, 0, mScore.coord[*p - '0']);
        glDrawArrays(GL_TRIANGLE_STRIP, 0, 4);
        slot++;
    }
    glPopMatrix();
}

// -[newtonica drawLevel]  0xc970
void newtonica::drawLevel()
{
    char buf[10];
    sprintf(buf, "%2d", mCore->level());
    glEnableClientState(GL_COLOR_ARRAY);
    glTexEnvi(GL_TEXTURE_ENV, GL_TEXTURE_ENV_MODE, GL_MODULATE);
    glBindTexture(GL_TEXTURE_2D, mScore.texture ? mScore.texture->name() : 0);
    glVertexPointer(3, GL_FLOAT, 0, NTDATA(0x1f8f8));         // vdata.27321
    glColorPointer(4, GL_UNSIGNED_BYTE, 0, NTDATA(0x1f8e8));  // cdata.27322
    glPushMatrix();
    int slot = 0;
    for (const char* p = buf; *p != 0; p++) {
        if (*p != ' ') {
            glLoadMatrixf(mLevel.mtx[slot]);
            glTexCoordPointer(2, GL_FLOAT, 0, mScore.coord[*p - '0']);
            glDrawArrays(GL_TRIANGLE_STRIP, 0, 4);
        }
        slot++;
    }
    glPopMatrix();
}

// -[newtonica drawLifeGage]  0xca60
void newtonica::drawLifeGage()
{
    if (mCore->isDead()) return;
    glEnable(GL_BLEND);
    glEnable(GL_TEXTURE_2D);
    glTexEnvi(GL_TEXTURE_ENV, GL_TEXTURE_ENV_MODE, GL_MODULATE);
    glDisableClientState(GL_NORMAL_ARRAY);
    glEnableClientState(GL_COLOR_ARRAY);
    glEnableClientState(GL_TEXTURE_COORD_ARRAY);
    glPushMatrix();
    glBindTexture(GL_TEXTURE_2D, mTextures[1] ? mTextures[1]->name() : 0);
    glVertexPointer(3, GL_FLOAT, 0, mLifeGage.vdata);
    for (int i = 0; i != 10; i++) {
        // the piece at the blink position (0..10..0) is skipped
        int b;
        if (mCore->lifeBlink() < 10) b = mCore->lifeBlink();
        else b = 20 - mCore->lifeBlink();
        if (b != i) {
            glLoadMatrixf(mLifeGage.mtx[i]);
            glColorPointer(4, GL_UNSIGNED_BYTE, 0, mLifeGage.cdata[i]);
            glTexCoordPointer(2, GL_FLOAT, 0, mLifeGage.coord[i]);
            glDrawArrays(GL_TRIANGLE_STRIP, 0, 4);
        }
    }
    glTexEnvi(GL_TEXTURE_ENV, GL_TEXTURE_ENV_MODE, GL_REPLACE);
    glDisableClientState(GL_COLOR_ARRAY);
    glLoadMatrixf(mLifeGage.mtx[10]);
    Texture2D* tex = mTextures[0];
    if (mCore->life() <= 0.0f) {
        int a = mCore->lifeAnim() / 2;
        if (a < 3) {
            if (a == 2) tex = mTextures[3];
            else if (0 < a) tex = mTextures[2];
        } else {
            tex = mTextures[4];
        }
    }
    if (tex) tex->drawAtPoint(CGPointMake(0.0f, 0.0f));
    glPopMatrix();
}

// -[newtonica drawHighScore]  0xcc4c  (on the title screen, scaled by the START button alpha)
void newtonica::drawHighScore()
{
    char bufs[50];
    int lens[5];
    float s[16], r[16], m[16];
    if (mTitle->getAlpha() == 0.0f) return;
    int n = 0;
    float maxlen = 0.0f;
    char* p = bufs;
    do {
        int v = mScore.high[n];
        if (v < 1) break;
        sprintf(p, "%d", v);
        int len = (int)strlen(p);
        lens[n] = len;
        float fl = (float)len;
        if (fl > maxlen) maxlen = fl;
        p += 10;
        n++;
    } while (n != 5);
    float a = mButton[BTN_START]->alpha();
    glEnableClientState(GL_COLOR_ARRAY);
    glTexEnvi(GL_TEXTURE_ENV, GL_TEXTURE_ENV_MODE, GL_MODULATE);
    glBindTexture(GL_TEXTURE_2D, mScore.texture ? mScore.texture->name() : 0);
    glVertexPointer(3, GL_FLOAT, 0, NTDATA(0x1f948));  // vdata.27442
    MTXScale(s, a, a, a);
    MTXRotRad(r, 'z', -1.5707964f);
    float x = (float)(n * 13);
    float y0 = maxlen * 22.0f;
    y0 = y0 * 0.5f;
    y0 = y0 - 11.0f;
    uint8_t* cdata = (uint8_t*)NTDATA(0x1f928);  // cdata.27443: normal / highlighted (latest score)
    int off = 0;
    for (int i = 0; i < n; i++) {
        float y = y0 + (maxlen - (float)lens[i]) * -22.0f;
        for (const char* c = bufs + off; *c != 0; c++) {
            glPushMatrix();
            MTXTrans(m, x, y, 0.0f);
            MTXConcat(m, s, m);
            MTXConcat(m, r, m);
            glMultMatrixf(m);
            glColorPointer(4, GL_UNSIGNED_BYTE, 0, (mScore.high[i] == mScore.last) ? cdata + 0x10 : cdata);
            glTexCoordPointer(2, GL_FLOAT, 0, mScore.coord[*c - '0']);
            glDrawArrays(GL_TRIANGLE_STRIP, 0, 4);
            glPopMatrix();
            y = y - 22.0f;
        }
        x = x - 26.0f;
        off += 10;
    }
}

// -[newtonica pause:]  0xce94   (1 = resign active, 2 = audio interruption)
void newtonica::pause(unsigned a1)
{
    if (mPause.status < 0) mPause.status = 0;
    if (mPause.status == 0) {
        mPause.draw = 1;
        SoundEngine_SetMasterVolume(0.0f);
        mPause.volume = 0.0f;
    }
    if (a1 == 2 && mPause.back == 0) {
        stopBgm();
        sfx->pause();
        mPause.back = 1;
    }
    mPause.status = mPause.status + 1;
    NSLog("pause %d", mPause.status);
}

// -[newtonica resume]  0xcf30
void newtonica::resume()
{
    if (0 < mPause.status) {
        mPause.status = mPause.status - 1;
        if (mPause.status == 0) {
            if (mPause.back == 0) {
                resumeBgm();
            } else {
                sfx->resume();
                mPause.back = 0;
            }
            mPause.status = -1;  // show "PAUSED" until the next tap
            mButton[BTN_PAUSED]->activate();
            mButton[BTN_PAUSED]->setBlink();
            mTouches.count = 0;
            mTouches.pinch = 0;
            mCore->setTouch(-4);
        }
    }
    NSLog("resume %d", mPause.status);
}

// -[newtonica isPaused]  0xcff8   (nonzero also for status -1, "PAUSED" waiting for a tap)
unsigned newtonica::isPaused()
{
    return (unsigned)mPause.status;
}

// -[newtonica copyTex]  0xd004  (unused; leaks a 600 KB malloc, and on later calls binds an
// uninitialised stack texture name -- reproduced with a 0 name instead)
void newtonica::copyTex()
{
    static GLuint tex = 0;  // original: uninitialised local, only set on the first call
    if (mTitle->isActive() == 0) {
        char* first = (char*)NTDATA(0x1f978);  // first.27590
        if (*first != 0) {
            void* leak = malloc(0x96000);  // (never used or freed)
            (void)leak;
            glGenTextures(1, &tex);
            glBindTexture(GL_TEXTURE_2D, tex);
            glCopyTexImage2D(GL_TEXTURE_2D, 0, GL_RGB, 0, 0, 320, 480, 0);
            *first = 0;
        }
        glDisable(GL_DEPTH_TEST);
        glDisable(GL_LIGHTING);
        glDisable(GL_BLEND);
        glEnable(GL_TEXTURE_2D);
        glTexEnvi(GL_TEXTURE_ENV, GL_TEXTURE_ENV_MODE, GL_REPLACE);
        glDisableClientState(GL_NORMAL_ARRAY);
        glDisableClientState(GL_COLOR_ARRAY);
        glEnableClientState(GL_TEXTURE_COORD_ARRAY);
        const float v[12] = {-50, -50, 0, 50, -50, 0, -50, 50, 0, 50, 50, 0};
        const float tc[8] = {0, 1, 1, 1, 0, 0, 1, 0};
        glBindTexture(GL_TEXTURE_2D, tex);
        glVertexPointer(3, GL_FLOAT, 0, v);
        glTexCoordPointer(2, GL_FLOAT, 0, tc);
        glDrawArrays(GL_TRIANGLE_STRIP, 0, 4);
    }
}

// -[newtonica openURL]  0xd134  (on the device this leaves the app)
void newtonica::openURL()
{
    UIApplication_openURL("http://www.newtonica.net/i/");
}

// -[newtonica checkTitleButtons::]  0xd178
void newtonica::checkTitleButtons(float a1, float a2)
{
    if (mButton[0]->active() != 0) mButton[0]->check(a1, a2);
    if (mButton[1]->active() != 0) mButton[1]->check(a1, a2);
    if (mButton[2]->active() != 0) mButton[2]->check(a1, a2);
}

// -[newtonica checkGameoverButtons::]  0xd204
void newtonica::checkGameoverButtons(float a1, float a2)
{
    if (mButton[4]->active() != 0) mButton[4]->check(a1, a2);
    if (mButton[5]->active() != 0) mButton[5]->check(a1, a2);
}

// -[newtonica checkPauseButton::]  0xd270  (unused: 44x44 box in the score corner)
char newtonica::checkPauseButton(float a1, float a2)
{
    float x = 0.0f, y = 0.0f;  // (uninitialised in the original for other dirs; unreachable)
    int dir = mAccel.dir;
    if (dir == 0) {
        x = -0.5f * mScrn.rect.size.width + 11.0f;
        y = -0.5f * mScrn.rect.size.height + 11.0f;
    } else if (dir == 90) {
        x = -0.5f * mScrn.rect.size.width + 11.0f;
        y = 0.5f * mScrn.rect.size.height - 11.0f;
    } else if (dir == 180) {
        x = 0.5f * mScrn.rect.size.width - 11.0f;
        y = 0.5f * mScrn.rect.size.height - 11.0f;
    }
    if (x - 22.0f <= a1 && x + 22.0f >= a1 && y - 22.0f <= a2 && y + 22.0f >= a2) return 1;
    return 0;
}

// Updates mTouches.touch[i].pos[0] (location) and pos[1] (previous location) of a known touch,
// with y flipped to GL orientation. Shared body of touchesMoved/Ended.
// The original loops i < mTouches.count, which can exceed 2 (3+ fingers) and then compares the
// touch against the words after touch[1] (pinch, mAccel...), which never match a UITouch*.
static void updateTouch(newtonica* self, UITouch* t)
{
    for (int i = 0; i < self->mTouches.count && i < 2; i++) {
        newtonica_mTouches_touch* tt = &self->mTouches.touch[i];
        if (t == tt->pt) {
            tt->pos[0] = t->locationInView();
            tt->pos[0].y = self->mScrn.rect.size.height - tt->pos[0].y;
            tt->pos[1] = t->previousLocationInView();
            tt->pos[1].y = self->mScrn.rect.size.height - tt->pos[1].y;
        }
    }
}

// -[newtonica touchesBegan:withEvent:]  0xd39c
void newtonica::touchesBegan_withEvent(NSObject* a1, NSObject* a2)
{
    (void)a2;
    NSSet* touches = static_cast<NSSet*>(a1);
    unsigned n = (unsigned)mTouches.count;
    for (UITouch* t : *touches) {
        if (n < 2) {
            mTouches.touch[n].pt = t;
            mTouches.touch[n].pos[0] = t->locationInView();
            mTouches.touch[n].pos[0].y = mScrn.rect.size.height - mTouches.touch[n].pos[0].y;
        }
        n++;
    }
    float x = -0.5f * mScrn.rect.size.width + mTouches.touch[0].pos[0].x;
    float y = -0.5f * mScrn.rect.size.height + mTouches.touch[0].pos[0].y;
    if (mPause.status < 0) {  // tap to leave the PAUSED screen (mTouches.count is not updated)
        mButton[BTN_PAUSED]->deactivate(1);
        SoundEngine_SetMasterVolume(1.0f);
        sfx->play(2);  // kettei
        mPause.status = 0;
        return;
    }
    if (isPaused() != 0) return;
    mHiyoko->check(x, y);
    mTouches.count = (int)n;
    if (mTitle->isActive() != 0) {
        checkTitleButtons(x, y);
        return;
    }
    if (mGameover->step() != 0) {
        checkGameoverButtons(x, y);
        return;
    }
    if (mTouches.count < 2) {
        mCore->setTouch(4);
        sfx->play(11);  // touch2
    } else {  // second finger: start a pinch
        float dx = mTouches.touch[0].pos[0].x - mTouches.touch[1].pos[0].x;
        float dy = mTouches.touch[0].pos[0].y - mTouches.touch[1].pos[0].y;
        dx = dx * dx;
        dy = dy * dy;
        mTouches.dist[0] = sqrtf(dx + dy);
        mTouches.dist[2] = 0.0f;
        mTouches.dist[1] = 0.0f;
        mTouches.pinch = 1;
        mCore->setTouch(0);
    }
    mCore->setRot(0, -1.0f, 0.5f);
}

// -[newtonica touchesMoved:withEvent:]  0xd674
void newtonica::touchesMoved_withEvent(NSObject* a1, NSObject* a2)
{
    (void)a2;
    if (isPaused() != 0 || mTouches.count == 0) return;
    NSSet* touches = static_cast<NSSet*>(a1);
    for (UITouch* t : *touches) updateTouch(this, t);
    float x = -0.5f * mScrn.rect.size.width + mTouches.touch[0].pos[0].x;
    float y = -0.5f * mScrn.rect.size.height + mTouches.touch[0].pos[0].y;
    if (mTitle->isActive() != 0) {
        checkTitleButtons(x, y);
        return;
    }
    if (mGameover->step() != 0) {
        checkGameoverButtons(x, y);
        return;
    }
    newtonica_mTouches_touch* t0 = &mTouches.touch[0];
    if (mTouches.count < 2) {  // one finger: spin the core
        Vec3 v;
        v.x = t0->pos[1].y - t0->pos[0].y;
        v.y = -(t0->pos[1].x - t0->pos[0].x);
        v.z = 0.0f;
        if (!(VECMag(&v) > 0.0f)) return;
        float spd = sqrtf(v.x * v.x + v.y * v.y);
        spd = spd * 0.5f;
        mCore->setRot(0, spd, 0.0f);
        mCore->setRot(1, spd, 0.0f);
        MTXMultVec(mAccel.mtx, &v, &v);
        mCore->setAxis(v);
        return;
    }
    // two fingers: pinch distance delta (dead zone of +-2 px)
    float dx = t0->pos[0].x - mTouches.touch[1].pos[0].x;
    float dy = t0->pos[0].y - mTouches.touch[1].pos[0].y;
    dx = dx * dx;
    dy = dy * dy;
    float d = sqrtf(dx + dy);
    mTouches.dist[1] = mTouches.dist[0] - d;
    mTouches.dist[0] = d;
    float dd = mTouches.dist[1];
    bool small;
    if (dd < 0.0f) small = dd > -2.0f;
    else small = dd < 2.0f;
    if (small) mTouches.dist[1] = 0.0f;
}

// -[newtonica touchesEnded:withEvent:]  0xd9c0
void newtonica::touchesEnded_withEvent(NSObject* a1, NSObject* a2)
{
    (void)a2;
    if (isPaused() != 0) return;
    if (mTouches.count == 0) return;
    NSSet* touches = static_cast<NSSet*>(a1);
    for (UITouch* t : *touches) updateTouch(this, t);
    for (UITouch* t : *touches) {
        (void)t;
        if (0 < mTouches.count) mTouches.count = mTouches.count - 1;
    }
    if (mTouches.count != 0) return;
    mCore->setTouch(-4);
    float x = -0.5f * mScrn.rect.size.width + mTouches.touch[0].pos[0].x;
    float y = -0.5f * mScrn.rect.size.height + mTouches.touch[0].pos[0].y;

    if (mTitle->isActive() != 0) {
        checkTitleButtons(x, y);
        if (mButton[BTN_START]->isTouched() != 0) {
            mTitle->deactivate(0);
            mButton[0]->deactivate(1);
            mButton[1]->deactivate(1);
            mButton[2]->deactivate(1);
            if (mButton[3]) mButton[3]->deactivate(1);  // (nil)
            sfx->play(0);  // start
            return;
        }
        if (mButton[BTN_CONTINUE]->isTouched() != 0) {
            mTitle->deactivate(0);
            mButton[0]->deactivate(1);
            mButton[1]->deactivate(1);
            mButton[2]->deactivate(1);
            if (mButton[3]) mButton[3]->deactivate(1);
            restoreSaveInfo();
            sfx->play(2);  // kettei
            return;
        }
        if (mButton[BTN_WEB]->isTouched() != 0) {
            mButton[0]->deactivate(1);
            mButton[1]->deactivate(1);
            mButton[2]->deactivate(1);
            if (mButton[3]) mButton[3]->deactivate(1);
            mTitle->setIntensity(0.3f, 0.0f, 0.05f);  // fade to black, then calc calls openURL
            sfx->play(2);
            return;
        }
        // no title button: fall through
    }
    if (mTitle->isDone() == 0) return;
    if (mGameover->step() == 0) {
        if (mTouches.pinch != 0) {  // end of a pinch: no fling
            mTouches.pinch = 0;
            return;
        }
        // fling: keep spinning (damping 0.99) + one of four spin sounds by direction
        newtonica_mTouches_touch* t0 = &mTouches.touch[0];
        Vec3 v;
        v.x = t0->pos[1].y - t0->pos[0].y;
        v.y = -(t0->pos[1].x - t0->pos[0].x);
        v.z = 0.0f;
        if (!(VECMag(&v) > 0.0f)) return;
        float spd = sqrtf(v.x * v.x + v.y * v.y);
        mCore->setRot(0, spd, 0.99f);
        mCore->setRot(1, spd, 0.99f);
        MTXMultVec(mAccel.mtx, &v, &v);
        mCore->setAxis(v);
        float a = (float)((double)atan2f(v.x, v.y) + PI_D);
        double da = (double)a;
        int snd;
        if (da < 1.5707963267948966) snd = 12;        // spin_NW
        else if (da < 3.141592653589793) snd = 13;    // spin_NE_2
        else if (da < 4.71238898038469) snd = 14;     // spin_SE_2
        else if (da < 6.283185307179586) snd = 15;    // spin_SW
        else return;
        sfx->play(snd);
        return;
    }
    if (mGameover->step() != 4) return;
    checkGameoverButtons(x, y);
    if (mButton[BTN_QUIT]->isTouched() != 0) {  // back to the title
        mButton[BTN_QUIT]->deactivate(1);
        mButton[BTN_RESTART]->deactivate(1);
        mGameover->activate(5);
        sfx->play(1);  // quit
        return;
    }
    if (mButton[BTN_RESTART]->isTouched() == 0) return;
    initAppParam();  // RESTART: straight into a new game
    mTitle->deactivate(1);
    mButton[0]->deactivate(1);
    mButton[1]->deactivate(1);
    mButton[2]->deactivate(1);
    if (mButton[3]) mButton[3]->deactivate(1);
    mGameover->activate(6);
    sfx->play(0);
}

// -[newtonica touchesCancelled:withEvent:]  0xe068
void newtonica::touchesCancelled_withEvent(NSObject* a1, NSObject* a2)
{
    (void)a1;
    (void)a2;
    mTouches.count = 0;
    mTouches.pinch = 0;
    mCore->setTouch(-4);
    NSLog("touch canceled %d", mTouches.count);
}

// -[newtonica setAcceleration:::]  0xe0ac
// Tilt picks the layout: dir 0 / 90 / 180 (with hysteresis), ignored while the phone lies flat
// (|z| > 0.95). The rotation itself is animated in calc.
void newtonica::setAcceleration(float a1, float a2, float a3)
{
    if (isPaused() != 0) return;
    bool flat;
    if (a3 < 0.0f) flat = a3 < -0.95f;
    else flat = a3 > 0.95f;
    if (!flat) {
        int old = mAccel.dir;
        float a = -atan2f(a2, a1);
        if (a >= 0.0f) {
            double d = (double)a;
            if (old == 0) {
                if (d > 2.356194490192345) mAccel.dir = 180;
                else if (d > 1.0471975511965976) mAccel.dir = 90;
            } else if (old == 90) {
                if (d > 2.356194490192345) mAccel.dir = 180;
                else if (d < 0.7853981633974483) mAccel.dir = 0;
            } else if (old == 180) {
                if (d < 0.7853981633974483) mAccel.dir = 0;
                else if (d < 2.0943951023931953) mAccel.dir = 90;
            }
        }
        if (old != mAccel.dir) setScrnRot();
    }
    if (mAccel.first != 0) {  // during the first frames: snap without animation
        mAccel.rot = (float)((double)mAccel.dir * PI_D / 180.0);
        MTXRotRad(mAccel.mtx, 'z', (float)((double)mAccel.rot - HALF_PI_D));
        MTXMultVec(mAccel.mtx, &mCam.up[0], &mCam.up[1]);
        mAccel.first = 0;
    }
}

// -[newtonica interruptedOnPlayback]  0xe290
char newtonica::interruptedOnPlayback() { return interruptedOnPlayback_; }
// -[newtonica setInterruptedOnPlayback:]  0xe29c
void newtonica::setInterruptedOnPlayback(char a1) { interruptedOnPlayback_ = a1; }
// -[newtonica drawDone]  0xe2a8
int newtonica::drawDone() { return mDrawDone; }
// -[newtonica setDrawDone:]  0xe2b4
void newtonica::setDrawDone(int a1) { mDrawDone = a1; }
// -[newtonica calcDone]  0xe2c0
int newtonica::calcDone() { return mCalcDone; }
// -[newtonica setCalcDone:]  0xe2cc
void newtonica::setCalcDone(int a1) { mCalcDone = a1; }
