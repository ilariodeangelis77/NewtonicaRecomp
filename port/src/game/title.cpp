// title.m: CTitle (title picture fade in/out and pulsing intensity)
#include "game/CTitle.h"

// -[CTitle init]  0x58d4
CTitle* CTitle::init()
{
    mTexture[0] = Texture2D::initWithImage("title.png");
    return this;
}

// -[CTitle initParam]  0x5958
void CTitle::initParam()
{
    mActive = 1;
    mAlpha[0] = 1.0f;
    mAlpha[1] = 4.712389f;
    setIntensity(1.0f, 0.3f, 0.05f);
}

// -[CTitle dealloc]  0x59a4
void CTitle::dealloc()
{
    objc_release(mTexture[0]);
}

// -[CTitle calc]  0x59e0
void CTitle::calc()
{
    if (mActive == 0) {
        if (mAlpha[0] > 0.0f) {
            mAlpha[0] = mAlpha[0] - 0.04f;
            if (mAlpha[0] < 0.0f) mAlpha[0] = 0.0f;
        }
        if (mAlpha[1] > 0.0f) {
            mAlpha[1] = mAlpha[1] - 0.1f;
            if (mAlpha[1] < 0.0f) mAlpha[1] = 0.0f;
        }
    } else {
        mAlpha[1] = (float)fmod((double)mAlpha[1] + 0.10471975511965977, 6.283185307179586);
        if (mIntensity[0] > mIntensity[1]) {
            mIntensity[0] = mIntensity[0] - mIntensity[2];
            if (mIntensity[0] < mIntensity[1]) mIntensity[0] = mIntensity[1];
        }
    }
}

// -[CTitle draw:]  0x5aec
void CTitle::draw(CGRect a1)
{
    if (mAlpha[0] > 0.0f) {
        uint8_t* cdata = (uint8_t*)NTDATA(0x19668);  // cdata.23893 (function static, __data)
        uint8_t c = (uint8_t)(unsigned)(255.0f * mIntensity[0]);
        for (int i = 0; i < 4; i++) cdata[i * 4 + 0] = cdata[i * 4 + 1] = cdata[i * 4 + 2] = c;
        c = (uint8_t)(unsigned)(255.0f * mIntensity[0]);
        for (int i = 4; i < 8; i++) cdata[i * 4 + 0] = cdata[i * 4 + 1] = cdata[i * 4 + 2] = c;
        glDisable(GL_DEPTH_TEST);
        glDisable(GL_BLEND);
        glEnableClientState(GL_VERTEX_ARRAY);
        glDisableClientState(GL_NORMAL_ARRAY);
        glEnableClientState(GL_COLOR_ARRAY);
        glEnableClientState(GL_TEXTURE_COORD_ARRAY);
        glEnable(GL_TEXTURE_2D);
        glTexEnvi(GL_TEXTURE_ENV, GL_TEXTURE_ENV_MODE, GL_MODULATE);
        glColorPointer(4, GL_UNSIGNED_BYTE, 0, cdata);
        if (mTexture[0]) mTexture[0]->drawInRect(a1);
    }
}

// -[CTitle activate]  0x5c00
void CTitle::activate()
{
    mActive = 1;
}

// -[CTitle deactivate:]  0x5c10
void CTitle::deactivate(char a1)
{
    mActive = 0;
    if (a1 == 0) {
        mAlpha[0] = 1.0f;
        mAlpha[1] = 0.0f;
    } else {
        mAlpha[0] = 0.0f;
        mAlpha[1] = 0.0f;
    }
    setIntensity(1.0f, 0.3f, 0.05f);
}

// -[CTitle isActive]  0x5c7c
char CTitle::isActive()
{
    return (char)mActive;
}

// -[CTitle isDone]  0x5c88
char CTitle::isDone()
{
    if (mAlpha[0] == 0.0f && mAlpha[1] == 0.0f) return 1;
    return 0;
}

// -[CTitle getAlpha]  0x5cbc
float CTitle::getAlpha()
{
    return mAlpha[0];
}

// -[CTitle setIntensity:::]  0x5cc8
void CTitle::setIntensity(float a1, float a2, float a3)
{
    mIntensity[0] = a1;
    mIntensity[1] = a2;
    mIntensity[2] = a3;
}

// -[CTitle getIntensity]  0x5ce4
float CTitle::getIntensity()
{
    return mIntensity[0];
}
