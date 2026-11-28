// See CoreScene.h. The original CCore, set up like the game does it:
//  * -[newtonica initDrawEnv] 0xa694: fixed-function state, LIGHT0, default material;
//  * -[newtonica draw] 0xb660: frustum (-0.15, 0.15, -t, t, 1, 100) with t = 0.15 * h / w,
//    camera at (0, 0, 10) looking at the origin, then [mCore draw] and [mCore drawStars:1].
// The game renders a portrait 320x480 view that the phone shows turned to landscape; here the
// frustum is built directly for the (usually landscape) viewport with the same vertical extent of the
// short side, so the core fills the short side as much as it does in the game.
// The light is the one initDrawEnv leaves in eye space in the default landscape pose
// ((0.1, 0.1, 1, 0) as seen on screen: upper right, towards the viewer).
//
// The scene is drawn into its own framebuffer (multisampled when available) and added onto the
// caller's framebuffer (glBlendFunc(GL_ONE, GL_ONE) x alpha): the game draws on black, so on the
// launcher's dark space this reads as the core in front, and `alpha` fades it cleanly.
// No sounds: CCore only plays effects through the global `sfx`, which is nil without the game.
#define GLES1_NO_WRAP
#include "platform/CoreScene.h"

#include <SDL3/SDL.h>
#include <SDL3/SDL_opengl.h>

#include <algorithm>
#include <cmath>

#include "game/CCore.h"
#include "game/Globals.h"
#include "game/mathlib.h"
#include "ios/ios.h"

#ifndef APIENTRYP
#define APIENTRYP APIENTRY*
#endif

namespace scene {
namespace {

typedef void(APIENTRYP PFN_GenFramebuffers)(GLsizei, GLuint*);
typedef void(APIENTRYP PFN_DeleteFramebuffers)(GLsizei, const GLuint*);
typedef void(APIENTRYP PFN_BindFramebuffer)(GLenum, GLuint);
typedef void(APIENTRYP PFN_FramebufferTexture2D)(GLenum, GLenum, GLenum, GLuint, GLint);
typedef void(APIENTRYP PFN_FramebufferRenderbuffer)(GLenum, GLenum, GLenum, GLuint);
typedef void(APIENTRYP PFN_GenRenderbuffers)(GLsizei, GLuint*);
typedef void(APIENTRYP PFN_DeleteRenderbuffers)(GLsizei, const GLuint*);
typedef void(APIENTRYP PFN_BindRenderbuffer)(GLenum, GLuint);
typedef void(APIENTRYP PFN_RenderbufferStorageMultisample)(GLenum, GLsizei, GLenum, GLsizei, GLsizei);
typedef void(APIENTRYP PFN_BlitFramebuffer)(GLint, GLint, GLint, GLint, GLint, GLint, GLint, GLint, GLbitfield, GLenum);
typedef GLenum(APIENTRYP PFN_CheckFramebufferStatus)(GLenum);
const GLenum FB = 0x8D40, READ_FB = 0x8CA8, DRAW_FB = 0x8CA9, RB = 0x8D41, COLOR0 = 0x8CE0, DEPTH = 0x8D00,
             DEPTH24 = 0x81A6, RGBA8 = 0x8058, COMPLETE = 0x8CD5, FB_BINDING = 0x8CA6, MAX_SAMPLES = 0x8D57;

struct GLX {
    PFN_GenFramebuffers GenFramebuffers = nullptr;
    PFN_DeleteFramebuffers DeleteFramebuffers = nullptr;
    PFN_BindFramebuffer BindFramebuffer = nullptr;
    PFN_FramebufferTexture2D FramebufferTexture2D = nullptr;
    PFN_FramebufferRenderbuffer FramebufferRenderbuffer = nullptr;
    PFN_GenRenderbuffers GenRenderbuffers = nullptr;
    PFN_DeleteRenderbuffers DeleteRenderbuffers = nullptr;
    PFN_BindRenderbuffer BindRenderbuffer = nullptr;
    PFN_RenderbufferStorageMultisample RenderbufferStorageMultisample = nullptr;
    PFN_BlitFramebuffer BlitFramebuffer = nullptr;
    PFN_CheckFramebufferStatus CheckFramebufferStatus = nullptr;
    template <class T> static void get(T& fn, const char* name) {
        fn = (T)SDL_GL_GetProcAddress(name);
        if (!fn) fn = (T)SDL_GL_GetProcAddress((std::string(name) + "EXT").c_str());
    }
    bool load() {
        get(GenFramebuffers, "glGenFramebuffers");
        get(DeleteFramebuffers, "glDeleteFramebuffers");
        get(BindFramebuffer, "glBindFramebuffer");
        get(FramebufferTexture2D, "glFramebufferTexture2D");
        get(FramebufferRenderbuffer, "glFramebufferRenderbuffer");
        get(GenRenderbuffers, "glGenRenderbuffers");
        get(DeleteRenderbuffers, "glDeleteRenderbuffers");
        get(BindRenderbuffer, "glBindRenderbuffer");
        get(RenderbufferStorageMultisample, "glRenderbufferStorageMultisample");
        get(BlitFramebuffer, "glBlitFramebuffer");
        get(CheckFramebufferStatus, "glCheckFramebufferStatus");
        return GenFramebuffers && BindFramebuffer && FramebufferTexture2D && FramebufferRenderbuffer &&
               GenRenderbuffers && BindRenderbuffer && RenderbufferStorageMultisample && BlitFramebuffer &&
               CheckFramebufferStatus && DeleteFramebuffers && DeleteRenderbuffers;
    }
};

// Static data of newtonica.m used by initDrawEnv (same addresses as in newtonica.cpp)
const GLfloat* LIGHT_AMBIENT() { return (const GLfloat*)NTDATA(0x17cf0); }
const GLfloat* LIGHT_DIFFUSE() { return (const GLfloat*)NTDATA(0x17ce0); }
const GLfloat* LIGHT_SPECULAR() { return (const GLfloat*)NTDATA(0x17cd0); }
const GLfloat* MAT_DIFFUSE() { return (const GLfloat*)NTDATA(0x17cc0); }
const GLfloat* MAT_AMBIENT() { return (const GLfloat*)NTDATA(0x17cb0); }
const GLfloat* MAT_SPECULAR() { return (const GLfloat*)NTDATA(0x17ca0); }
const GLfloat* MAT_SHININESS() { return (const GLfloat*)NTDATA(0x17c9c); }

const float kBaseSpin = 0.55f;  // degrees per tick of the star shell (the sphere turns at 1/5 of it)

struct Impl {
    GLX gl;
    CCore* core = nullptr;
    // offscreen target
    int w = 0, h = 0, samples = 0;
    GLuint msFbo = 0, msColor = 0, msDepth = 0;  // render target (multisampled if samples > 0)
    GLuint fbo = 0, tex = 0;                     // resolved texture
    float boost = 0;

    void destroyTarget() {
        if (msFbo) gl.DeleteFramebuffers(1, &msFbo);
        if (fbo) gl.DeleteFramebuffers(1, &fbo);
        if (msColor) gl.DeleteRenderbuffers(1, &msColor);
        if (msDepth) gl.DeleteRenderbuffers(1, &msDepth);
        if (tex) glDeleteTextures(1, &tex);
        msFbo = fbo = msColor = msDepth = tex = 0;
        w = h = 0;
    }
    bool makeTarget(int nw, int nh) {
        destroyTarget();
        GLint maxS = 0;
        glGetIntegerv(MAX_SAMPLES, &maxS);
        samples = std::min(4, (int)maxS);
        GLint saveTex = 0;
        glGetIntegerv(GL_TEXTURE_BINDING_2D, &saveTex);
        glGenTextures(1, &tex);
        glBindTexture(GL_TEXTURE_2D, tex);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
        glTexImage2D(GL_TEXTURE_2D, 0, RGBA8, nw, nh, 0, GL_RGBA, GL_UNSIGNED_BYTE, nullptr);
        glBindTexture(GL_TEXTURE_2D, saveTex);
        gl.GenFramebuffers(1, &fbo);
        gl.BindFramebuffer(FB, fbo);
        gl.FramebufferTexture2D(FB, COLOR0, GL_TEXTURE_2D, tex, 0);
        bool ok = gl.CheckFramebufferStatus(FB) == COMPLETE;
        gl.GenFramebuffers(1, &msFbo);
        gl.BindFramebuffer(FB, msFbo);
        gl.GenRenderbuffers(1, &msColor);
        gl.BindRenderbuffer(RB, msColor);
        gl.RenderbufferStorageMultisample(RB, samples, RGBA8, nw, nh);
        gl.FramebufferRenderbuffer(FB, COLOR0, RB, msColor);
        gl.GenRenderbuffers(1, &msDepth);
        gl.BindRenderbuffer(RB, msDepth);
        gl.RenderbufferStorageMultisample(RB, samples, DEPTH24, nw, nh);
        gl.FramebufferRenderbuffer(FB, DEPTH, RB, msDepth);
        ok = ok && gl.CheckFramebufferStatus(FB) == COMPLETE;
        if (!ok) {
            SDL_Log("CoreScene: framebuffer incomplete (%dx%d, %d samples)", nw, nh, samples);
            destroyTarget();
            return false;
        }
        w = nw;
        h = nh;
        return true;
    }

    // -[newtonica initDrawEnv] (the parts that matter for the core) + -[newtonica draw]'s 3D pass
    void drawScene(int vw, int vh) {
        glViewport(0, 0, vw, vh);
        glDisable(GL_SCISSOR_TEST);
        glClearColor(0, 0, 0, 0);
        glClearDepth(1.0);
        glDepthMask(GL_TRUE);
        glColorMask(GL_TRUE, GL_TRUE, GL_TRUE, GL_TRUE);
        glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
        glDepthFunc(GL_LESS);
        glFrontFace(GL_CCW);
        glEnable(GL_CULL_FACE);
        glCullFace(GL_BACK);
        glShadeModel(GL_SMOOTH);
        glEnable(GL_POINT_SMOOTH);
        glHint(GL_PERSPECTIVE_CORRECTION_HINT, GL_DONT_CARE);
        glEnable(GL_NORMALIZE);
        glEnable(GL_ALPHA_TEST);
        glAlphaFunc(GL_GREATER, 0.0f);
        glDisable(GL_DEPTH_TEST);
        glDisable(GL_LIGHTING);
        glDisable(GL_BLEND);
        glDisable(GL_COLOR_MATERIAL);
        glDisable(GL_FOG);
        glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
        glDisable(GL_TEXTURE_2D);
        glTexEnvi(GL_TEXTURE_ENV, GL_TEXTURE_ENV_MODE, GL_REPLACE);
        glEnableClientState(GL_VERTEX_ARRAY);
        glDisableClientState(GL_NORMAL_ARRAY);
        glDisableClientState(GL_COLOR_ARRAY);
        glDisableClientState(GL_TEXTURE_COORD_ARRAY);
        glMatrixMode(GL_TEXTURE);
        glLoadIdentity();
        glMatrixMode(GL_MODELVIEW);
        glLoadIdentity();
        const GLfloat lightPos[4] = {0.1f, 0.1f, 1.0f, 0.0f};  // eye space, see the file comment
        glLightfv(GL_LIGHT0, GL_AMBIENT, LIGHT_AMBIENT());
        glLightfv(GL_LIGHT0, GL_DIFFUSE, LIGHT_DIFFUSE());
        glLightfv(GL_LIGHT0, GL_SPECULAR, LIGHT_SPECULAR());
        glLightfv(GL_LIGHT0, GL_POSITION, lightPos);
        glEnable(GL_LIGHT0);
        for (int i = 1; i < 8; i++) glDisable(GL_LIGHT0 + i);
        glMaterialfv(GL_FRONT_AND_BACK, GL_DIFFUSE, MAT_DIFFUSE());
        glMaterialfv(GL_FRONT_AND_BACK, GL_AMBIENT, MAT_AMBIENT());
        glMaterialfv(GL_FRONT_AND_BACK, GL_SPECULAR, MAT_SPECULAR());
        glMaterialfv(GL_FRONT_AND_BACK, GL_SHININESS, MAT_SHININESS());
        const GLfloat noEmission[4] = {0, 0, 0, 1};
        glMaterialfv(GL_FRONT_AND_BACK, GL_EMISSION, noEmission);
        // -[newtonica draw]: projection, camera, core
        glMatrixMode(GL_PROJECTION);
        glLoadIdentity();
        float aspect = (float)vw / (float)std::max(1, vh);
        // the game: frustum(-0.15, 0.15, -0.15 * H / W, ...) on the portrait screen, shown turned:
        // the short side spans +-0.15, the long side +-0.15 * aspect.
        if (aspect >= 1.0f) glFrustum(-0.15 * aspect, 0.15 * aspect, -0.15, 0.15, 1.0, 100.0);
        else glFrustum(-0.15, 0.15, -0.15 / aspect, 0.15 / aspect, 1.0, 100.0);
        glMatrixMode(GL_MODELVIEW);
        float view[16];
        const float eye[3] = {0.0f, 0.0f, 10.0f}, up[3] = {0.0f, 1.0f, 0.0f}, to[3] = {0.0f, 0.0f, 0.0f};
        MTXLookAt(view, eye, up, to);
        glLoadMatrixf(view);
        core->draw();
        core->drawStars(1);
    }
};

}  // namespace

bool CoreScene::init() {
    shutdown();
    Impl* im = new Impl();
    if (!im->gl.load()) {
        SDL_Log("CoreScene: no framebuffer objects");
        delete im;
        return false;
    }
    glPushAttrib(GL_ALL_ATTRIB_BITS);
    glPushClientAttrib(GL_CLIENT_ALL_ATTRIB_BITS);
    GLint saveTex = 0;
    glGetIntegerv(GL_TEXTURE_BINDING_2D, &saveTex);
    CCore* c = (CCore*)(new CCore())->init();  // -[CCore init]: textures from ios::assetsDir
    glBindTexture(GL_TEXTURE_2D, saveTex);
    glPopClientAttrib();
    glPopAttrib();
    if (!c->mTexture[0] || !c->mTexture[2] || !c->mTexture[3]) {
        SDL_Log("CoreScene: core textures missing (game files not imported?)");
        objc_release(c);
        delete im;
        return false;
    }
    c->initParam();
    // An active core with a steady life: no level-start charge, no alarm, no death.
    c->setStat(1);
    c->setLife(50.0f);
    c->setTouch(0);
    // A gentle continuous spin about a slightly tilted axis, as after a slow diagonal swipe (damping
    // 1.0 = no decay; the game uses 0.99 after a fling).
    Vec3 axis = {0.35f, 1.0f, 0.12f};
    c->setAxis(axis);
    c->setRot(0, kBaseSpin, 1.0f);
    c->setRot(1, kBaseSpin, 1.0f);
    im->core = c;
    impl_ = im;
    ready_ = true;
    return true;
}

void CoreScene::shutdown() {
    Impl* im = (Impl*)impl_;
    if (!im) return;
    im->destroyTarget();
    if (im->core) objc_release(im->core);
    delete im;
    impl_ = nullptr;
    ready_ = false;
}

void CoreScene::tick() {
    Impl* im = (Impl*)impl_;
    if (!im) return;
    CCore* c = im->core;
    c->calc();  // -[CCore calc]: rotation, stars, colour fades, glow pulse (sfx is nil -> silent)
    // after a kick the spin decays (damping 0.97) back to the base speed
    if (c->mRot[0][0] <= kBaseSpin) {
        c->setRot(0, kBaseSpin, 1.0f);
        c->setRot(1, kBaseSpin, 1.0f);
    }
    c->setLife(50.0f);
    c->setStat(1);
}

void CoreScene::kick(float spinBoost) {
    Impl* im = (Impl*)impl_;
    if (!im || spinBoost <= 0) return;
    float s = std::min(12.0f, im->core->mRot[0][0] + spinBoost);
    im->core->setRot(0, s, 0.97f);
    im->core->setRot(1, s, 0.97f);
}

void CoreScene::render(int x, int y, int w, int h, float alpha) {
    Impl* im = (Impl*)impl_;
    if (!im || w <= 0 || h <= 0 || alpha <= 0.0f) return;
    GLint prevFb = 0;
    glGetIntegerv(FB_BINDING, &prevFb);
    glPushAttrib(GL_ALL_ATTRIB_BITS);
    glPushClientAttrib(GL_CLIENT_ALL_ATTRIB_BITS);
    GLint saveTex = 0;
    glGetIntegerv(GL_TEXTURE_BINDING_2D, &saveTex);
    glMatrixMode(GL_TEXTURE); glPushMatrix();
    glMatrixMode(GL_PROJECTION); glPushMatrix();
    glMatrixMode(GL_MODELVIEW); glPushMatrix();
    bool ok = (im->w == w && im->h == h) || im->makeTarget(w, h);
    if (ok) {
        im->gl.BindFramebuffer(FB, im->msFbo);
        im->drawScene(w, h);
        im->gl.BindFramebuffer(READ_FB, im->msFbo);
        im->gl.BindFramebuffer(DRAW_FB, im->fbo);
        im->gl.BlitFramebuffer(0, 0, w, h, 0, 0, w, h, GL_COLOR_BUFFER_BIT, GL_NEAREST);
        // composite: dst += scene * alpha
        im->gl.BindFramebuffer(FB, (GLuint)prevFb);
        glViewport(x, y, w, h);
        glDisable(GL_SCISSOR_TEST);
        glDisable(GL_LIGHTING);
        glDisable(GL_DEPTH_TEST);
        glDisable(GL_CULL_FACE);
        glDisable(GL_ALPHA_TEST);
        glColorMask(GL_TRUE, GL_TRUE, GL_TRUE, GL_FALSE);
        glEnable(GL_BLEND);
        glBlendFunc(GL_ONE, GL_ONE);
        glDisableClientState(GL_VERTEX_ARRAY);
        glDisableClientState(GL_NORMAL_ARRAY);
        glDisableClientState(GL_COLOR_ARRAY);
        glDisableClientState(GL_TEXTURE_COORD_ARRAY);
        glEnable(GL_TEXTURE_2D);
        glBindTexture(GL_TEXTURE_2D, im->tex);
        glTexEnvi(GL_TEXTURE_ENV, GL_TEXTURE_ENV_MODE, GL_MODULATE);
        glMatrixMode(GL_TEXTURE); glLoadIdentity();
        glMatrixMode(GL_PROJECTION); glLoadIdentity(); glOrtho(0, 1, 0, 1, -1, 1);
        glMatrixMode(GL_MODELVIEW); glLoadIdentity();
        float a = std::min(1.0f, alpha);
        glColor4f(a, a, a, a);
        glBegin(GL_QUADS);
        glTexCoord2f(0, 0); glVertex2f(0, 0);
        glTexCoord2f(1, 0); glVertex2f(1, 0);
        glTexCoord2f(1, 1); glVertex2f(1, 1);
        glTexCoord2f(0, 1); glVertex2f(0, 1);
        glEnd();
    }
    im->gl.BindFramebuffer(FB, (GLuint)prevFb);
    glMatrixMode(GL_TEXTURE); glPopMatrix();
    glMatrixMode(GL_PROJECTION); glPopMatrix();
    glMatrixMode(GL_MODELVIEW); glPopMatrix();
    glBindTexture(GL_TEXTURE_2D, saveTex);
    glPopClientAttrib();
    glPopAttrib();
}

}  // namespace scene
