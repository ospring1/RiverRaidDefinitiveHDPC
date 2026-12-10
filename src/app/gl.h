// Minimal OpenGL 3.3 core loader (only what the renderer uses).
// SPDX-License-Identifier: MIT
#pragma once
#include <SDL3/SDL_opengl.h>

namespace rr::gl {

bool load();  // call after the GL context is current

// GL 1.0/1.1 entry points have no PFN typedefs in some platform headers.
typedef void(APIENTRY* RR_GenTextures)(GLsizei, GLuint*);
typedef void(APIENTRY* RR_DeleteTextures)(GLsizei, const GLuint*);
typedef void(APIENTRY* RR_BindTexture)(GLenum, GLuint);
typedef void(APIENTRY* RR_TexImage2D)(GLenum, GLint, GLint, GLsizei, GLsizei, GLint, GLenum, GLenum, const void*);
typedef void(APIENTRY* RR_TexSubImage2D)(GLenum, GLint, GLint, GLint, GLsizei, GLsizei, GLenum, GLenum, const void*);
typedef void(APIENTRY* RR_TexParameteri)(GLenum, GLenum, GLint);
typedef void(APIENTRY* RR_PixelStorei)(GLenum, GLint);
typedef void(APIENTRY* RR_DrawArrays)(GLenum, GLint, GLsizei);
typedef void(APIENTRY* RR_Viewport)(GLint, GLint, GLsizei, GLsizei);
typedef void(APIENTRY* RR_ClearColor)(GLfloat, GLfloat, GLfloat, GLfloat);
typedef void(APIENTRY* RR_Clear)(GLbitfield);
typedef void(APIENTRY* RR_ReadPixels)(GLint, GLint, GLsizei, GLsizei, GLenum, GLenum, void*);
typedef void(APIENTRY* RR_Enable)(GLenum);
typedef void(APIENTRY* RR_Disable)(GLenum);
typedef const GLubyte*(APIENTRY* RR_GetString)(GLenum);
typedef void(APIENTRY* RR_Finish)(void);

#define RR_GL_FUNCS(X) \
    X(PFNGLCREATESHADERPROC, CreateShader) \
    X(PFNGLSHADERSOURCEPROC, ShaderSource) \
    X(PFNGLCOMPILESHADERPROC, CompileShader) \
    X(PFNGLGETSHADERIVPROC, GetShaderiv) \
    X(PFNGLGETSHADERINFOLOGPROC, GetShaderInfoLog) \
    X(PFNGLDELETESHADERPROC, DeleteShader) \
    X(PFNGLCREATEPROGRAMPROC, CreateProgram) \
    X(PFNGLATTACHSHADERPROC, AttachShader) \
    X(PFNGLLINKPROGRAMPROC, LinkProgram) \
    X(PFNGLGETPROGRAMIVPROC, GetProgramiv) \
    X(PFNGLGETPROGRAMINFOLOGPROC, GetProgramInfoLog) \
    X(PFNGLDELETEPROGRAMPROC, DeleteProgram) \
    X(PFNGLUSEPROGRAMPROC, UseProgram) \
    X(PFNGLGETUNIFORMLOCATIONPROC, GetUniformLocation) \
    X(PFNGLUNIFORM1IPROC, Uniform1i) \
    X(PFNGLUNIFORM1FPROC, Uniform1f) \
    X(PFNGLUNIFORM2FPROC, Uniform2f) \
    X(PFNGLGENVERTEXARRAYSPROC, GenVertexArrays) \
    X(PFNGLBINDVERTEXARRAYPROC, BindVertexArray) \
    X(PFNGLDELETEVERTEXARRAYSPROC, DeleteVertexArrays) \
    X(PFNGLACTIVETEXTUREPROC, ActiveTexture) \
    X(PFNGLGENFRAMEBUFFERSPROC, GenFramebuffers) \
    X(PFNGLDELETEFRAMEBUFFERSPROC, DeleteFramebuffers) \
    X(PFNGLBINDFRAMEBUFFERPROC, BindFramebuffer) \
    X(PFNGLFRAMEBUFFERTEXTURE2DPROC, FramebufferTexture2D) \
    X(PFNGLCHECKFRAMEBUFFERSTATUSPROC, CheckFramebufferStatus) \
    X(RR_GenTextures, GenTextures) \
    X(RR_DeleteTextures, DeleteTextures) \
    X(RR_BindTexture, BindTexture) \
    X(RR_TexImage2D, TexImage2D) \
    X(RR_TexSubImage2D, TexSubImage2D) \
    X(RR_TexParameteri, TexParameteri) \
    X(RR_PixelStorei, PixelStorei) \
    X(RR_DrawArrays, DrawArrays) \
    X(RR_Viewport, Viewport) \
    X(RR_ClearColor, ClearColor) \
    X(RR_Clear, Clear) \
    X(RR_ReadPixels, ReadPixels) \
    X(RR_Enable, Enable) \
    X(RR_Disable, Disable) \
    X(RR_GetString, GetString) \
    X(RR_Finish, Finish)

#define RR_GL_DECLARE(type, name) extern type name;
RR_GL_FUNCS(RR_GL_DECLARE)
#undef RR_GL_DECLARE

} // namespace rr::gl
