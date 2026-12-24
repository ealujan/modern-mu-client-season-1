#pragma once

// An X-macro: one line per function, with its PFNGL...PROC typedef, the GlFunctions member name and the GL name.
// GlLoader.h expands it into the struct, the LoadGlFunctions requests and the name lists test_gl_loader.cpp checks. Not
// glad or GLEW: vcpkg's glad port brings the compatibility profile and needs Python, and a generated glad.c is
// thousands of lines with its own update path; with so few functions the own table is a few lines. The first two go
// apart: they ask which context the driver gave. They are GL 1.0, so any driver has them, and LoadGlFunctions requests
// them first: an old driver reports its version, not the first 3.3 function it lacks.
#define MU_GL_QUERY_FUNCTIONS(X)                                                                                       \
    X(PFNGLGETSTRINGPROC, getString, "glGetString")                                                                    \
    X(PFNGLGETINTEGERVPROC, getIntegerv, "glGetIntegerv")

// The rest, in the order of the code that uses them: first the extension list, which LoadGlFunctions reads for the
// optional ones below.
#define MU_GL_RENDER_FUNCTIONS(X)                                                                                      \
    X(PFNGLGETSTRINGIPROC, getStringi, "glGetStringi")                                                                 \
    X(PFNGLVIEWPORTPROC, viewport, "glViewport")                                                                       \
    X(PFNGLCLEARCOLORPROC, clearColor, "glClearColor")                                                                 \
    X(PFNGLCLEARPROC, clear, "glClear")                                                                                \
    X(PFNGLGETERRORPROC, getError, "glGetError")                                                                       \
    X(PFNGLENABLEPROC, enable, "glEnable")                                                                             \
    X(PFNGLDISABLEPROC, disable, "glDisable")                                                                          \
    X(PFNGLBLENDFUNCPROC, blendFunc, "glBlendFunc")                                                                    \
    X(PFNGLDEPTHFUNCPROC, depthFunc, "glDepthFunc")                                                                    \
    X(PFNGLDEPTHMASKPROC, depthMask, "glDepthMask")                                                                    \
    X(PFNGLPIXELSTOREIPROC, pixelStorei, "glPixelStorei")                                                              \
    X(PFNGLREADPIXELSPROC, readPixels, "glReadPixels")                                                                 \
    X(PFNGLGENTEXTURESPROC, genTextures, "glGenTextures")                                                              \
    X(PFNGLDELETETEXTURESPROC, deleteTextures, "glDeleteTextures")                                                     \
    X(PFNGLBINDTEXTUREPROC, bindTexture, "glBindTexture")                                                              \
    X(PFNGLTEXIMAGE2DPROC, texImage2D, "glTexImage2D")                                                                 \
    X(PFNGLTEXPARAMETERIPROC, texParameteri, "glTexParameteri")                                                        \
    X(PFNGLGENFRAMEBUFFERSPROC, genFramebuffers, "glGenFramebuffers")                                                  \
    X(PFNGLDELETEFRAMEBUFFERSPROC, deleteFramebuffers, "glDeleteFramebuffers")                                         \
    X(PFNGLBINDFRAMEBUFFERPROC, bindFramebuffer, "glBindFramebuffer")                                                  \
    X(PFNGLFRAMEBUFFERTEXTURE2DPROC, framebufferTexture2D, "glFramebufferTexture2D")                                   \
    X(PFNGLCHECKFRAMEBUFFERSTATUSPROC, checkFramebufferStatus, "glCheckFramebufferStatus")                             \
    X(PFNGLCREATESHADERPROC, createShader, "glCreateShader")                                                           \
    X(PFNGLSHADERSOURCEPROC, shaderSource, "glShaderSource")                                                           \
    X(PFNGLCOMPILESHADERPROC, compileShader, "glCompileShader")                                                        \
    X(PFNGLGETSHADERIVPROC, getShaderiv, "glGetShaderiv")                                                              \
    X(PFNGLGETSHADERINFOLOGPROC, getShaderInfoLog, "glGetShaderInfoLog")                                               \
    X(PFNGLDELETESHADERPROC, deleteShader, "glDeleteShader")                                                           \
    X(PFNGLCREATEPROGRAMPROC, createProgram, "glCreateProgram")                                                        \
    X(PFNGLATTACHSHADERPROC, attachShader, "glAttachShader")                                                           \
    X(PFNGLLINKPROGRAMPROC, linkProgram, "glLinkProgram")                                                              \
    X(PFNGLGETPROGRAMIVPROC, getProgramiv, "glGetProgramiv")                                                           \
    X(PFNGLGETPROGRAMINFOLOGPROC, getProgramInfoLog, "glGetProgramInfoLog")                                            \
    X(PFNGLDELETEPROGRAMPROC, deleteProgram, "glDeleteProgram")                                                        \
    X(PFNGLUSEPROGRAMPROC, useProgram, "glUseProgram")                                                                 \
    X(PFNGLGETUNIFORMLOCATIONPROC, getUniformLocation, "glGetUniformLocation")                                         \
    X(PFNGLUNIFORMMATRIX4FVPROC, uniformMatrix4fv, "glUniformMatrix4fv")                                               \
    X(PFNGLUNIFORM1IPROC, uniform1i, "glUniform1i")                                                                    \
    X(PFNGLUNIFORM1FPROC, uniform1f, "glUniform1f")                                                                    \
    X(PFNGLUNIFORM3FPROC, uniform3f, "glUniform3f")                                                                    \
    X(PFNGLGENVERTEXARRAYSPROC, genVertexArrays, "glGenVertexArrays")                                                  \
    X(PFNGLDELETEVERTEXARRAYSPROC, deleteVertexArrays, "glDeleteVertexArrays")                                         \
    X(PFNGLBINDVERTEXARRAYPROC, bindVertexArray, "glBindVertexArray")                                                  \
    X(PFNGLGENBUFFERSPROC, genBuffers, "glGenBuffers")                                                                 \
    X(PFNGLDELETEBUFFERSPROC, deleteBuffers, "glDeleteBuffers")                                                        \
    X(PFNGLBINDBUFFERPROC, bindBuffer, "glBindBuffer")                                                                 \
    X(PFNGLBUFFERDATAPROC, bufferData, "glBufferData")                                                                 \
    X(PFNGLVERTEXATTRIBPOINTERPROC, vertexAttribPointer, "glVertexAttribPointer")                                      \
    X(PFNGLENABLEVERTEXATTRIBARRAYPROC, enableVertexAttribArray, "glEnableVertexAttribArray")                          \
    X(PFNGLDRAWARRAYSPROC, drawArrays, "glDrawArrays")                                                                 \
    X(PFNGLSCISSORPROC, scissor, "glScissor")                                                                          \
    X(PFNGLGENQUERIESPROC, genQueries, "glGenQueries")                                                                 \
    X(PFNGLDELETEQUERIESPROC, deleteQueries, "glDeleteQueries")                                                        \
    X(PFNGLBEGINQUERYPROC, beginQuery, "glBeginQuery")                                                                 \
    X(PFNGLENDQUERYPROC, endQuery, "glEndQuery")                                                                       \
    X(PFNGLGETQUERYOBJECTIVPROC, getQueryObjectiv, "glGetQueryObjectiv")                                               \
    X(PFNGLGETQUERYOBJECTUI64VPROC, getQueryObjectui64v, "glGetQueryObjectui64v")                                      \
    X(PFNGLFRONTFACEPROC, frontFace, "glFrontFace")                                                                    \
    X(PFNGLPROVOKINGVERTEXPROC, provokingVertex, "glProvokingVertex")                                                  \
    X(PFNGLACTIVETEXTUREPROC, activeTexture, "glActiveTexture")                                                        \
    X(PFNGLTEXBUFFERPROC, texBuffer, "glTexBuffer")                                                                    \
    X(PFNGLUNIFORM1UIPROC, uniform1ui, "glUniform1ui")                                                                 \
    X(PFNGLUNIFORM2FPROC, uniform2f, "glUniform2f")                                                                    \
    X(PFNGLUNIFORM4FPROC, uniform4f, "glUniform4f")

// The ones LoadGlFunctions needs, in request order.
#define MU_GL_FUNCTIONS(X) MU_GL_QUERY_FUNCTIONS(X) MU_GL_RENDER_FUNCTIONS(X)

// The optional ones, after them: each with the GL version that made it core and the extension that brings it before
// that version. LoadGlFunctions requests one only when the context has that version or lists that extension, and
// leaves it null when it does not or when the driver gives no address: the code that uses it checks it first.
#define MU_GL_OPTIONAL_FUNCTIONS(X) X(PFNGLCLIPCONTROLPROC, clipControl, "glClipControl", 4, 5, "GL_ARB_clip_control")
