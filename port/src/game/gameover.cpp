// gameover.m: CGameover (GAME OVER + score tally with a typewriter/scramble effect)
#include "game/CGameover.h"
#include "game/CFont.h"
#include "game/CSfx.h"
#include "game/Globals.h"
#include "game/mathlib.h"

// -[CGameover init]  0x92a0
CGameover* CGameover::init()
{
    mTexture = Texture2D::initWithImage("title.png");
    mAlpha[1] = 0.0f;
    mAlpha[0] = 0.0f;
    return this;
}

// -[CGameover initParam]  0x9328
void CGameover::initParam()
{
    mStep = 0;
}

// -[CGameover dealloc]  0x9338
void CGameover::dealloc()
{
    objc_release(mTexture);
}

// -[CGameover calc]  0x9374
// The body is a __switchu8 jump table (cases recovered from the disassembly, table at 0x9392).
// mStep: 0 inactive, 1 fade in, 2 "GAME OVER" slides in, 3 score tally, 4 waiting (buttons),
// 5 fade out to the title, 6 fade out to a restart. Returns -1 when the tally is finished
// (step 3 -> 4), 1 / 2 when the fade of step 5 / 6 is finished, else 0.
int CGameover::calc()
{
    switch (mStep) {
    case 0:
        break;
    case 1:  // 0x939a
        mAlpha[0] = 0.04f + mAlpha[0];
        if (mAlpha[0] >= 1.0f) mAlpha[0] = 1.0f;
        break;
    case 2:  // 0x93be
        mAlpha[1] = 0.06f + mAlpha[1];
        if (mAlpha[1] >= 1.0f) {
            mAlpha[1] = 1.0f;
            mStep = 3;
        }
        break;
    case 3: {  // 0x93ee
        if (mIndex.row > 3) {
            // wait until the last TOTAL digit stopped scrambling, then 10 more frames
            if (mScore[3].rnd[mScore[3].maxlen - 1] != 0) break;
            mIndex.wait = mIndex.wait + 1;
            if (mIndex.wait > 10) {
                mStep = 4;
                return -1;
            }
            break;
        }
        CGameover_mScore* s = &mScore[mIndex.row];
        int d = s->delay[s->len];
        if (d > 0) {
            s->delay[s->len] = d - 1;
            break;
        }
        if (d < 0) {
            d = d + 1;
            s->delay[s->len] = d;
            if (d != 0) break;
            int len = ++mScore[mIndex.row].len;
            if (len >= mScore[mIndex.row].maxlen) mIndex.row = mIndex.row + 1;
            break;
        }
        if (s->len >= s->maxlen) break;
        int len = s->len + 1;
        s->len = len;
        if (len >= mScore[mIndex.row].maxlen) mIndex.row = mIndex.row + 1;
        if (sfx) sfx->play(17);  // nc_SE_text2
        break;
    }
    case 4:
        break;
    case 5:  // 0x94ea
        mAlpha[0] = mAlpha[0] - 0.04f;
        if (mAlpha[0] <= 0.0f) {
            mAlpha[1] = 0.0f;
            mAlpha[0] = 0.0f;
            mStep = 0;
            return 1;
        }
        break;
    case 6:  // 0x951c
        mAlpha[0] = mAlpha[0] - 0.04f;
        if (mAlpha[0] <= 0.0f) {
            mAlpha[1] = 0.0f;
            mAlpha[0] = 0.0f;
            mStep = 0;
            return 2;
        }
        break;
    default:
        break;
    }
    return 0;
}

// -[CGameover draw:]  0x9580
void CGameover::draw(CGRect a1)
{
    float h = a1.size.height;
    char buf[20];
    if (mStep == 0) return;
    if (mStep == 5) {
        float m[16];
        glPushMatrix();
        float t = sinf((float)((double)(1.0f - mAlpha[0]) * 1.5707963267948966));
        MTXTrans(m, 0.0f, -(h * t), 0.0f);
        glMultMatrixf(m);
    }
    glDisable(GL_DEPTH_TEST);
    glDisable(GL_LIGHTING);
    if (mAlpha[1] == 0.0f) glEnable(GL_BLEND);
    else glDisable(GL_BLEND);
    glDisable(GL_TEXTURE_2D);
    glDisableClientState(GL_NORMAL_ARRAY);
    glEnableClientState(GL_COLOR_ARRAY);
    glDisableClientState(GL_TEXTURE_COORD_ARRAY);
    uint8_t* vdata = (uint8_t*)NTDATA(0x1f31c);  // vdata.24343: 3 quads
    uint8_t* cdata = (uint8_t*)NTDATA(0x1f2ec);  // cdata.24344: 3 x 4 colours
    if (1 < mStep) {
        glVertexPointer(3, GL_FLOAT, 0, vdata);
        glColorPointer(4, GL_UNSIGNED_BYTE, 0, cdata);
        glDrawArrays(GL_TRIANGLE_STRIP, 0, 4);
    }
    glEnableClientState(GL_TEXTURE_COORD_ARRAY);
    glEnable(GL_TEXTURE_2D);
    glTexEnvi(GL_TEXTURE_ENV, GL_TEXTURE_ENV_MODE, GL_MODULATE);
    float x = sinf((float)((double)mAlpha[1] * 1.5707963267948966)) * 125.5f;
    sprintf(buf, "GAME OVER");
    font->draw(x, 100.5f, 0.0f, 25.0f, 25.0f, 0.0f, 7, mAlpha[0], buf);
    if (2 < mStep) {
        glDisable(GL_BLEND);
        glDisable(GL_TEXTURE_2D);
        glDisableClientState(GL_TEXTURE_COORD_ARRAY);
        glVertexPointer(3, GL_FLOAT, 0, vdata + 0x30);
        glColorPointer(4, GL_UNSIGNED_BYTE, 0, cdata + 0x10);
        glDrawArrays(GL_TRIANGLE_STRIP, 0, 4);
        if (mScore[3].rnd[mScore[3].maxlen - 1] == 0) {
            glVertexPointer(3, GL_FLOAT, 0, vdata + 0x60);
            glColorPointer(4, GL_UNSIGNED_BYTE, 0, cdata + 0x20);
            glDrawArrays(GL_TRIANGLE_STRIP, 0, 4);
        }
        glEnable(GL_TEXTURE_2D);
        glEnableClientState(GL_TEXTURE_COORD_ARRAY);
        if (mAlpha[1] == 1.0f) {
            float y0 = h * -0.5f;
            y0 = y0 - 12.0f;
            y0 = y0 + 2.0f;
            for (int row = 0; row != 4; row++) {
                CGameover_mScore* s = &mScore[row];
                int len = s->len;
                if (0 < len) {
                    strncpy(buf, s->buf, len);
                    buf[len] = 0;
                    // (draw mutates state: the scramble counters tick here, once per frame)
                    for (int j = 0; j != len; j++) {
                        if (0 < s->rnd[j]) {
                            s->rnd[j] = s->rnd[j] - 1;
                            buf[j] = (char)(ios_random() % 27) + 'A';  // 27: can yield '['
                        }
                    }
                    font->draw(66.0f - (float)(row * 45), y0 + (float)(s->maxlen * 25), 0.0f, 25.0f, 25.0f, 0.0f, 7,
                               1.0f, buf);
                }
            }
        }
        if (mStep == 5) {
            if (mTexture) mTexture->drawInRect(CGRectMake(a1.origin.x, h + a1.origin.y, a1.size.width, h));
            glPopMatrix();
        }
    }
}

// -[CGameover activate:]  0x9950
void CGameover::activate(unsigned a1)
{
    mStep = a1;
    if (mStep - 5U < 2) mAlpha[0] = 1.0f;
}

// -[CGameover isActive]  0x9978
char CGameover::isActive()
{
    return mStep != 0;
}

// -[CGameover setScore:::]  0x9990
void CGameover::setScore(int a1, int a2, int a3)
{
    mScore[0].score = a1;
    mScore[1].score = a2;
    mScore[2].score = a3;
    mScore[3].score = a3 + a1 + a2;
    if (99999 < mScore[3].score) mScore[3].score = 99999;
    sprintf(mScore[0].buf, "SCORE %5d", mScore[0].score);
    sprintf(mScore[1].buf, "LEVEL %2d X100 %5d", mScore[1].score / 100, mScore[1].score);
    sprintf(mScore[2].buf, "BONUS %2d X 50 %5d", mScore[2].score / 50, mScore[2].score);
    sprintf(mScore[3].buf, "TOTAL %5d", mScore[3].score);
    for (int row = 0; row != 4; row++) {
        CGameover_mScore* s = &mScore[row];
        s->maxlen = (int)::strlen(s->buf);
        s->len = 0;
        for (int i = 0; i < s->maxlen; i++) {
            s->rnd[i] = 8;
            if (row == 3 && 4 < i) {
                if (i == 5) {
                    mScore[3].delay[5] = -25;  // pause before the TOTAL number
                    mScore[3].rnd[5] = 0;
                } else {
                    if (mScore[3].buf[i] == ' ') mScore[3].delay[i] = -1;
                    else mScore[3].delay[i] = 7;
                    mScore[3].rnd[i] = 0;
                }
            } else {
                s->delay[i] = 0;
            }
        }
    }
    mIndex.row = 0;
    mIndex.wait = 0;
}

// -[CGameover getAlpha]  0x9ba0
float CGameover::getAlpha()
{
    return mAlpha[0];
}

// -[CGameover step]  0x9bac
unsigned CGameover::step()
{
    return mStep;
}
