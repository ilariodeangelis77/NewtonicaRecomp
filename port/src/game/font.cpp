// font.m: CFont, 36-glyph bitmap font (A-Z, 0-9) from font.png
#include "game/CFont.h"
#include "game/mathlib.h"

// -[CFont init]  0x13b80
CFont* CFont::init()
{
    initTexture();
    const uint8_t* cdata = (const uint8_t*)NTDATA(0x20b34);  // cdata.23707: 8 RGBA colours
    for (int i = 0; i != 8; i++)
        for (int j = 0; j != 4; j++) memcpy(&mColor[i][j], cdata + i * 4, 4);
    MTXRotRad(mRot, 'z', -1.5707964f);
    return this;
}

// -[CFont initTexture]  0x13c1c
void CFont::initTexture()
{
    mFont.texture = Texture2D::initWithImage("font.png");
    glBindTexture(GL_TEXTURE_2D, mFont.texture ? mFont.texture->name() : 0);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    float w = (mFont.texture ? mFont.texture->maxS() : 0.0f) / 36.0f;
    float maxT = mFont.texture ? mFont.texture->maxT() : 0.0f;
    for (int i = 0; i != 36; i++) {
        float s0 = w * (float)i;
        float s1 = w + s0;
        mFont.coord[i][0] = s0;
        mFont.coord[i][1] = maxT;
        mFont.coord[i][2] = s1;
        mFont.coord[i][3] = maxT;
        mFont.coord[i][4] = s0;
        mFont.coord[i][5] = 0.0f;
        mFont.coord[i][6] = s1;
        mFont.coord[i][7] = 0.0f;
    }
}

// -[CFont setCustomColor::::]  0x13d54  (colour slot 8)
void CFont::setCustomColor(uint8_t a1, uint8_t a2, uint8_t a3, uint8_t a4)
{
    for (int i = 0; i != 4; i++) {
        mColor[8][i].r = a1;
        mColor[8][i].g = a2;
        mColor[8][i].b = a3;
        mColor[8][i].a = a4;
    }
}

// -[CFont setRot:]  0x13db8
void CFont::setRot(float a1)
{
    MTXRotRad(mRot, 'z', (float)((double)a1 - 1.5707963267948966));
}

// -[CFont dealloc]  0x13df0
void CFont::dealloc()
{
    objc_release(mFont.texture);
}

// -[CFont draw:::::::::]  0x13e2c
// x, y, (unused), scaleX, scaleY, spacing, colour index, alpha, string.
// Glyphs advance along -y (the font is drawn rotated by -90 degrees). Characters other than
// A-Z / a-z / 0-9 draw nothing but still advance.
void CFont::draw(float a1, float a2, float a3, float a4, float a5, float a6, int a7, float a8, const char* a9)
{
    (void)a3;
    float scale[16], m[16];
    uint8_t al = (uint8_t)(unsigned)(a8 * 255.0f);
    mColor[a7][3].a = al;
    mColor[a7][2].a = al;
    mColor[a7][1].a = al;
    mColor[a7][0].a = al;
    MTXScale(scale, a4, a5, 1.0f);
    glVertexPointer(3, GL_FLOAT, 0, NTDATA(0x20b54));  // vdata.23865: unit quad
    glColorPointer(4, GL_UNSIGNED_BYTE, 0, &mColor[a7][0]);
    int len = (int)::strlen(a9);
    float step = a5 + a6;
    for (int i = 0; i < len; i++) {
        glPushMatrix();
        MTXTrans(m, a1, a2, 0.0f);
        MTXConcat(m, scale, m);
        MTXConcat(m, mRot, m);
        glMultMatrixf(m);
        glBindTexture(GL_TEXTURE_2D, mFont.texture ? mFont.texture->name() : 0);
        char c = *a9++;
        int idx = -1;
        if ((uint8_t)(c - 'A') < 26) idx = c - 'A';
        else if ((uint8_t)(c - 'a') < 26) idx = c - 'a';
        else if ((uint8_t)(c - '0') < 10) idx = 26 + (c - '0');
        if (idx >= 0) {
            glTexCoordPointer(2, GL_FLOAT, 0, mFont.coord[idx]);
            glDrawArrays(GL_TRIANGLE_STRIP, 0, 4);
        }
        glPopMatrix();
        a2 = a2 - step;
    }
}
