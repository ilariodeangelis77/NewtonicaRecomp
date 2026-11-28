// button.m: CButton (text buttons drawn with the bitmap font, or texture buttons)
#include "game/CButton.h"
#include "game/Enhancements.h"
#include "game/CFont.h"
#include "game/Globals.h"

// -[CButton initWithTexture:]  0x86ec
CButton* CButton::initWithTexture(Texture2D* a1)
{
    mTexture = a1;
    mString.ptr = nullptr;
    mRect.origin.x = 0.0f;
    mRect.origin.y = 0.0f;
    mRect.size.width = a1 ? a1->contentSize().width : 0.0f;
    mRect.size.height = a1 ? a1->contentSize().height : 0.0f;
    return this;
}

// -[CButton initWithString::]  0x8784
// The string is not copied (the original keeps the pointer to the C string literal).
CButton* CButton::initWithString(const char* a1, float a2)
{
    mTexture = nullptr;
    mString.ptr = (char*)a1;
    mString.len = (int)::strlen(a1);
    mString.hilight.wait = (float)(int)(ios_random() % 50) / 100.0f;
    mString.hilight.alpha = 0.0f;
    mRect.origin.x = 0.0f;
    mRect.origin.y = 0.0f;
    mRect.size.width = a2;
    mRect.size.height = a2 * (float)mString.len;
    return this;
}

// -[CButton initParam]  0x883c
void CButton::initParam()
{
    mActive = 0;
    mTouch.touched = 0;
}

// -[CButton dealloc]  0x8854  (does not release the texture: it is owned by the caller)
void CButton::dealloc()
{
    mTexture = nullptr;
    mString.ptr = nullptr;
}

// -[CButton setPosition::]  0x8890
void CButton::setPosition(float a1, float a2)
{
    mRect.origin.x = a1;
    mRect.origin.y = a2;
    mAlpha = 0.0f;
    mBlink = -1;
    if (mTexture != nullptr) {
        float w = mRect.size.width;
        float h = mRect.size.height;
        float x0 = a1 + w * -0.5f;
        float y0 = a2 + h * -0.5f;
        vdata[0].z = 0.0f;
        vdata[0].y = y0;
        vdata[0].x = x0;
        float x1 = a1 + w * 0.5f;
        vdata[1].y = y0;
        vdata[1].z = 0.0f;
        vdata[1].x = x1;
        float y1 = a2 + h * 0.5f;
        vdata[2].z = 0.0f;
        vdata[2].y = y1;
        vdata[2].x = x0;
        vdata[3].z = 0.0f;
        vdata[3].y = y1;
        vdata[3].x = x1;
    }
}

// -[CButton strlen]  0x8984
int CButton::strlen()
{
    return (int)::strlen(mString.ptr);
}

// -[CButton setHilight]  0x8998  (empty)
void CButton::setHilight() {}

// -[CButton getSize]  0x899a
CGSize CButton::getSize()
{
    return CGSizeMake(mRect.size.width, mRect.size.height);
}

// -[CButton activate]  0x89b0
void CButton::activate()
{
    mActive = 1;
    mString.hilight.wait = 0.0f;
    mString.hilight.alpha = 0.0f;
    mAlpha = 0.0f;
    mBlink = -1;
    for (int i = 0; i != 10; i++) {
        mTouch.scale[i] = 0.0f;
        mTouch.bound[i] = 0.0f;
    }
}

// -[CButton deactivate:]  0x8a0c
void CButton::deactivate(char a1)
{
    mActive = 0;
    if (a1 == 0) mAlpha = 0.5f;
    else mAlpha = 0.0f;
    for (int i = 0; i != 10; i++) {
        mTouch.scale[i] = 0.0f;
        mTouch.bound[i] = 0.0f;
    }
}

// -[CButton setBound]  0x8a5c
void CButton::setBound()
{
    for (int i = 0; i != 10; i++) {
        int r = (int)(ios_random() % 25);
        int sign = ((int32_t)((uint32_t)ios_random() << 28) < 0) ? 1 : -1;  // bit 3 of random()
        mTouch.scale[i] = (float)((r + 5) * sign);
        mTouch.bound[i] = 1.0f;
    }
}

// -[CButton setBlink]  0x8ad0
void CButton::setBlink()
{
    mAlpha = 1.0f;
    mBlink = 0;
}

// -[CButton check::]  0x8af0
// Hit box: x within +-width (twice the drawn half-width -- original quirk), y within +-height/2.
char CButton::check(float a1, float a2)
{
    float w = 0.5f * mRect.size.width;
    // ENHANCEMENT fixButtonHitbox: the original (0x8af0) doubles the half-width (+-width).
    if (!enh().fixButtonHitbox) w = w + w;
    float h = 0.5f * mRect.size.height;
    float x = mRect.origin.x;
    if (x - w <= a1 && w + x >= a1) {
        float y = mRect.origin.y;
        if (y - h <= a2 && h + y >= a2) {
            if (mTouch.touched == 0) {
                mTouch.touched = 1;
                setBound();
            }
            return (char)mTouch.touched;
        }
    }
    mTouch.touched = 0;
    return (char)mTouch.touched;
}

// -[CButton clrTouch]  0x8bf4
void CButton::clrTouch()
{
    mTouch.touched = 0;
}

// -[CButton calc]  0x8c04
void CButton::calc()
{
    if (mActive == 0) {
        if (mAlpha == 0.0f) return;
        if (mAlpha > 0.0f) {
            mAlpha = mAlpha - 0.1f;
            if (mAlpha < 0.0f) mAlpha = 0.0f;
        }
    } else {
        if (mAlpha < 1.0f) {
            mAlpha = mAlpha + 0.1f;
            if (mAlpha > 1.0f) mAlpha = 1.0f;
        }
    }
    if (mAlpha == 1.0f) {
        if (mBlink < 0) {
            if (mString.ptr != nullptr) {
                CButton_mString_hilight* hl = &mString.hilight;
                if (hl->wait > 0.0f) {
                    hl->wait = hl->wait - 0.05f;
                    if (hl->wait < 0.0f) hl->wait = 0.0f;
                } else if (hl->alpha > 0.0f) {
                    hl->alpha = hl->alpha - 0.05f;
                    if (hl->alpha < 0.0f) {
                        hl->alpha = 0.0f;
                        hl->wait = (float)(int)(ios_random() % 50) / 100.0f;
                    }
                }
                if (hl->wait == 0.0f && hl->alpha == 0.0f) {
                    int r = (int)(ios_random() % mString.len);
                    if (r == hl->idx) r = (r + 1) % mString.len;
                    hl->idx = r;
                    hl->color = (int)(ios_random() % 7) + 1;
                    hl->alpha = 1.0f;
                }
            }
        } else {
            mBlink = (mBlink + 15) % 360;
        }
    }
    for (int i = 0; i < mString.len; i++) {
        if (mTouch.bound[i] > 0.0f) {
            mTouch.bound[i] = mTouch.bound[i] - 0.1f;
            if (mTouch.bound[i] <= 0.0f) {
                bool again;
                if (mTouch.scale[i] < 0.0f) again = mTouch.scale[i] < -4.0f;
                else again = mTouch.scale[i] > 4.0f;
                if (!again) {
                    mTouch.bound[i] = 0.0f;
                } else {
                    mTouch.bound[i] = 1.0f;
                    mTouch.scale[i] = 0.5f * mTouch.scale[i];
                }
            }
        }
    }
}

// -[CButton draw]  0x8eb4
void CButton::draw()
{
    float alpha = mAlpha;
    if (alpha == 0.0f) return;
    if (-1 < mBlink) {
        if (cosf((float)((double)mBlink * 3.141592653589793 / 180.0)) < 0.0f) return;
    }
    if (mTexture == nullptr) {
        glDisable(GL_DEPTH_TEST);
        glDisable(GL_LIGHTING);
        glEnable(GL_TEXTURE_2D);
        glTexEnvi(GL_TEXTURE_ENV, GL_TEXTURE_ENV_MODE, GL_MODULATE);
        glDisableClientState(GL_NORMAL_ARRAY);
        glEnableClientState(GL_COLOR_ARRAY);
        glEnableClientState(GL_TEXTURE_COORD_ARRAY);
        glTexEnvfv(GL_TEXTURE_ENV, GL_TEXTURE_ENV_COLOR, (const GLfloat*)NTDATA(0x17c8c));  // blend.24148
        float size = mRect.size.width;
        float x = mRect.origin.x;
        float y = 0.5f * mRect.size.height;
        y = y + mRect.origin.y;
        y = y + size * -0.5f;
        int color = (mTouch.touched == 0) ? 7 : 3;
        double da = (double)mAlpha;
        float scale = size * sinf((float)(da * 1.5707963267948966));
        scale = scale + sinf((float)(da * 3.141592653589793)) * 10.0f;
        y = y + 0.0f;
        for (int i = 0; i < mString.len; i++) {
            char ch[2];
            ch[0] = mString.ptr[i];
            ch[1] = 0;
            float cx;
            if (mTouch.bound[i] > 0.0f)
                cx = x + sinf((float)((double)mTouch.bound[i] * 3.141592653589793)) * mTouch.scale[i];
            else
                cx = x;
            if (i == mString.hilight.idx)
                font->setRot((float)((double)mString.hilight.alpha * 6.283185307179586));
            else
                font->setRot(0.0f);
            font->draw(cx + 0.0f, y - size * (float)i, 0.0f, scale, scale, 0.0f, color, mAlpha, ch);
        }
        font->setRot(0.0f);
    } else {
        uint8_t* cdata = (uint8_t*)NTDATA(0x1f144);  // cdata.24146
        uint8_t a = (uint8_t)(unsigned)(alpha * 255.0f);
        for (int i = 0; i < 8; i++) cdata[i * 4 + 3] = a;
        glPushMatrix();
        glDisable(GL_DEPTH_TEST);
        glDisable(GL_LIGHTING);
        glEnable(GL_TEXTURE_2D);
        glTexEnvi(GL_TEXTURE_ENV, GL_TEXTURE_ENV_MODE, GL_ADD);
        glDisableClientState(GL_NORMAL_ARRAY);
        glEnableClientState(GL_COLOR_ARRAY);
        glEnableClientState(GL_TEXTURE_COORD_ARRAY);
        glColorPointer(4, GL_UNSIGNED_BYTE, 0, cdata);
        mTexture->drawInRect(mRect);
        if (mTouch.touched != 0) {
            glTexEnvi(GL_TEXTURE_ENV, GL_TEXTURE_ENV_MODE, GL_MODULATE);
            glColorPointer(4, GL_UNSIGNED_BYTE, 0, cdata + 0x10);
            mTexture->drawInRect(mRect);
        }
        glPopMatrix();
    }
}

// -[CButton isTouched]  0x927c
char CButton::isTouched()
{
    return (char)mTouch.touched;
}

// -[CButton alpha]  0x9288
float CButton::alpha()
{
    return mAlpha;
}

// -[CButton active]  0x9294
uint8_t CButton::active()
{
    return mActive;
}
