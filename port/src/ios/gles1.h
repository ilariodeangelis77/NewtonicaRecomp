// OpenGL ES 1.1 as used by Newtonica, on a desktop OpenGL 2.1 compatibility context.
// Everything the game calls is GL 1.1 with identical semantics, except:
//  * glOrthof / glFrustumf (float variants)                -> glOrtho / glFrustum
//  * pixel-rect functions (glViewport, glScissor, glCopyTexImage2D, glLineWidth, glPointSize)
//    are scaled by the render scale (HD mode renders the 320x480 backing store at N x).
//  * glEnable/glDisable of invalid caps (the game does glEnable(GL_VIEWPORT)) are ignored.
#pragma once
#include <SDL3/SDL_opengl.h>

namespace gles1 {
float renderScale();
void Viewport(GLint x, GLint y, GLsizei w, GLsizei h);
void Scissor(GLint x, GLint y, GLsizei w, GLsizei h);
void CopyTexImage2D(GLenum target, GLint level, GLenum ifmt, GLint x, GLint y, GLsizei w, GLsizei h, GLint border);
void LineWidth(GLfloat w);
void PointSize(GLfloat s);
void Enable(GLenum cap);
void Disable(GLenum cap);
void GetIntegerv(GLenum pname, GLint* params);  // GL_VIEWPORT / GL_SCISSOR_BOX in points
}  // namespace gles1

inline void glOrthof(GLfloat l, GLfloat r, GLfloat b, GLfloat t, GLfloat n, GLfloat f) { glOrtho(l, r, b, t, n, f); }
inline void glFrustumf(GLfloat l, GLfloat r, GLfloat b, GLfloat t, GLfloat n, GLfloat f) { glFrustum(l, r, b, t, n, f); }

#ifndef GLES1_NO_WRAP
#define glViewport gles1::Viewport
#define glScissor gles1::Scissor
#define glCopyTexImage2D gles1::CopyTexImage2D
#define glLineWidth gles1::LineWidth
#define glPointSize gles1::PointSize
#define glEnable gles1::Enable
#define glDisable gles1::Disable
#define glGetIntegerv gles1::GetIntegerv
#endif
