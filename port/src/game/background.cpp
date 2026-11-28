// background.m: CBackground
#include "game/CBackground.h"
#include "game/Enhancements.h"
#include "game/mathlib.h"

// -[CBackground init::]  0x8470
CBackground* CBackground::init(float a1, float a2)
{
    mTexture = Texture2D::initWithImage("background.png");
    glBindTexture(GL_TEXTURE_2D, mTexture ? mTexture->name() : 0);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    mSize.width = a1;
    mSize.height = a2;
    return this;
}

// -[CBackground initParam]  0x8548
void CBackground::initParam()
{
    for (int i = 0; i != 40; i++) {
        mStar[i].pos.x = (float)(int)(ios_random() % 448) - 224.0f;
        mStar[i].pos.y = (float)(int)(ios_random() % 448) - 224.0f;
        mStar[i].pos.z = 0.0f;
        mStar[i].wait = 0;
    }
}

// -[CBackground dealloc]  0x85d0
void CBackground::dealloc()
{
    objc_release(mTexture);
}

// -[CBackground calc]  0x860c
void CBackground::calc()
{
    for (int i = 0; i != 40; i++) {
        CBackground_mStar* s = &mStar[i];
        // (original: decrement, then "if < 0 set 0" -- can never trigger)
        if (0 < s->wait && --s->wait < 0) s->wait = 0;
        if (s->wait == 0) {
            // sic: & 10, not % 10. ENHANCEMENT fixStarTwinkle uses % 10 (same random() draw).
            // Note: CBackground is never instantiated by newtonica.m, so this is not visible.
            if (!enh().fixStarTwinkle) s->wait = (int)((unsigned)ios_random() & 10) + 5;
            else s->wait = (int)((unsigned)ios_random() % 10) + 5;
            s->alpha = (uint8_t)((char)(ios_random() % 127) + -128);
            s->size = (float)(int)(ios_random() % 60) / 100.0f + 1.0f;
        }
    }
}

// -[CBackground draw::]  0x86b4
// The original pushes the projection matrix, multiplies a Z rotation and pops it again without
// drawing anything (the stars are never drawn). Kept as is.
void CBackground::draw(float a1, float a2)
{
    (void)a2;
    float m[16];
    glMatrixMode(GL_PROJECTION);
    glPushMatrix();
    glLoadIdentity();
    MTXRotRad(m, 'z', -a1);
    glMultMatrixf(m);
    glPopMatrix();
}
