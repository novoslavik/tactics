#pragma once
// Minimal hand-written OpenGL 3.3 core loader: only the functions this game uses, fetched
// through SDL_GL_GetProcAddress. Self-contained (no system <GL/gl.h>), so it is the same on
// Windows and Linux.

#include <cstddef>
#include <cstdint>

#if defined(_WIN32) && !defined(_WIN64)
#define GLAPIENTRY __stdcall
#else
#define GLAPIENTRY
#endif

typedef unsigned int GLenum;
typedef unsigned int GLuint;
typedef int GLint;
typedef int GLsizei;
typedef unsigned int GLbitfield;
typedef unsigned char GLboolean;
typedef float GLfloat;
typedef char GLchar;
typedef ptrdiff_t GLsizeiptr;
typedef ptrdiff_t GLintptr;

#define GL_FALSE 0
#define GL_TRUE 1
#define GL_TRIANGLES 0x0004
#define GL_LINES 0x0001
#define GL_DEPTH_BUFFER_BIT 0x00000100
#define GL_COLOR_BUFFER_BIT 0x00004000
#define GL_LEQUAL 0x0203
#define GL_LESS 0x0201
#define GL_SRC_ALPHA 0x0302
#define GL_ONE_MINUS_SRC_ALPHA 0x0303
#define GL_CULL_FACE 0x0B44
#define GL_DEPTH_TEST 0x0B71
#define GL_BLEND 0x0BE2
#define GL_UNPACK_ALIGNMENT 0x0CF5
#define GL_PACK_ALIGNMENT 0x0D05
#define GL_TEXTURE_2D 0x0DE1
#define GL_UNSIGNED_BYTE 0x1401
#define GL_FLOAT 0x1406
#define GL_RED 0x1903
#define GL_RGBA 0x1908
#define GL_LINEAR 0x2601
#define GL_LINEAR_MIPMAP_LINEAR 0x2703
#define GL_TEXTURE_MAG_FILTER 0x2800
#define GL_TEXTURE_MIN_FILTER 0x2801
#define GL_TEXTURE_WRAP_S 0x2802
#define GL_TEXTURE_WRAP_T 0x2803
#define GL_CLAMP_TO_EDGE 0x812F
#define GL_MULTISAMPLE 0x809D
#define GL_RGBA8 0x8058
#define GL_TEXTURE0 0x84C0
#define GL_ARRAY_BUFFER 0x8892
#define GL_STREAM_DRAW 0x88E0
#define GL_STATIC_DRAW 0x88E4
#define GL_FRAGMENT_SHADER 0x8B30
#define GL_VERTEX_SHADER 0x8B31
#define GL_COMPILE_STATUS 0x8B81
#define GL_LINK_STATUS 0x8B82

#define GL_FUNC_LIST(X)                                                                     \
    X(void, glClear, (GLbitfield))                                                          \
    X(void, glClearColor, (GLfloat, GLfloat, GLfloat, GLfloat))                             \
    X(void, glViewport, (GLint, GLint, GLsizei, GLsizei))                                   \
    X(void, glEnable, (GLenum))                                                             \
    X(void, glDisable, (GLenum))                                                            \
    X(void, glBlendFunc, (GLenum, GLenum))                                                  \
    X(void, glDepthFunc, (GLenum))                                                          \
    X(void, glDepthMask, (GLboolean))                                                       \
    X(void, glDrawArrays, (GLenum, GLint, GLsizei))                                         \
    X(void, glGenTextures, (GLsizei, GLuint*))                                              \
    X(void, glDeleteTextures, (GLsizei, const GLuint*))                                     \
    X(void, glBindTexture, (GLenum, GLuint))                                                \
    X(void, glTexParameteri, (GLenum, GLenum, GLint))                                       \
    X(void, glTexImage2D, (GLenum, GLint, GLint, GLsizei, GLsizei, GLint, GLenum, GLenum, const void*)) \
    X(void, glPixelStorei, (GLenum, GLint))                                                 \
    X(void, glReadPixels, (GLint, GLint, GLsizei, GLsizei, GLenum, GLenum, void*))          \
    X(GLuint, glCreateShader, (GLenum))                                                     \
    X(void, glShaderSource, (GLuint, GLsizei, const GLchar* const*, const GLint*))          \
    X(void, glCompileShader, (GLuint))                                                      \
    X(void, glGetShaderiv, (GLuint, GLenum, GLint*))                                        \
    X(void, glGetShaderInfoLog, (GLuint, GLsizei, GLsizei*, GLchar*))                       \
    X(GLuint, glCreateProgram, (void))                                                      \
    X(void, glAttachShader, (GLuint, GLuint))                                               \
    X(void, glLinkProgram, (GLuint))                                                        \
    X(void, glGetProgramiv, (GLuint, GLenum, GLint*))                                       \
    X(void, glGetProgramInfoLog, (GLuint, GLsizei, GLsizei*, GLchar*))                      \
    X(void, glUseProgram, (GLuint))                                                         \
    X(void, glDeleteShader, (GLuint))                                                       \
    X(GLint, glGetUniformLocation, (GLuint, const GLchar*))                                 \
    X(void, glUniform1i, (GLint, GLint))                                                    \
    X(void, glUniform1f, (GLint, GLfloat))                                                  \
    X(void, glUniform3f, (GLint, GLfloat, GLfloat, GLfloat))                                \
    X(void, glUniform4f, (GLint, GLfloat, GLfloat, GLfloat, GLfloat))                       \
    X(void, glUniformMatrix4fv, (GLint, GLsizei, GLboolean, const GLfloat*))                \
    X(void, glGenVertexArrays, (GLsizei, GLuint*))                                          \
    X(void, glBindVertexArray, (GLuint))                                                    \
    X(void, glDeleteVertexArrays, (GLsizei, const GLuint*))                                 \
    X(void, glGenBuffers, (GLsizei, GLuint*))                                               \
    X(void, glDeleteBuffers, (GLsizei, const GLuint*))                                      \
    X(void, glBindBuffer, (GLenum, GLuint))                                                 \
    X(void, glBufferData, (GLenum, GLsizeiptr, const void*, GLenum))                        \
    X(void, glBufferSubData, (GLenum, GLintptr, GLsizeiptr, const void*))                   \
    X(void, glEnableVertexAttribArray, (GLuint))                                            \
    X(void, glVertexAttribPointer, (GLuint, GLint, GLenum, GLboolean, GLsizei, const void*)) \
    X(void, glGenerateMipmap, (GLenum))

// Pointers are named p_glXxx and macro-aliased to glXxx below, so they can never clash with
// prototypes from a GL header some other library might pull in.
#define X(ret, name, args)                         \
    typedef ret(GLAPIENTRY* PFN_##name) args;      \
    extern PFN_##name p_##name;
GL_FUNC_LIST(X)
#undef X

#define glClear p_glClear
#define glClearColor p_glClearColor
#define glViewport p_glViewport
#define glEnable p_glEnable
#define glDisable p_glDisable
#define glBlendFunc p_glBlendFunc
#define glDepthFunc p_glDepthFunc
#define glDepthMask p_glDepthMask
#define glDrawArrays p_glDrawArrays
#define glGenTextures p_glGenTextures
#define glDeleteTextures p_glDeleteTextures
#define glBindTexture p_glBindTexture
#define glTexParameteri p_glTexParameteri
#define glTexImage2D p_glTexImage2D
#define glPixelStorei p_glPixelStorei
#define glReadPixels p_glReadPixels
#define glCreateShader p_glCreateShader
#define glShaderSource p_glShaderSource
#define glCompileShader p_glCompileShader
#define glGetShaderiv p_glGetShaderiv
#define glGetShaderInfoLog p_glGetShaderInfoLog
#define glCreateProgram p_glCreateProgram
#define glAttachShader p_glAttachShader
#define glLinkProgram p_glLinkProgram
#define glGetProgramiv p_glGetProgramiv
#define glGetProgramInfoLog p_glGetProgramInfoLog
#define glUseProgram p_glUseProgram
#define glDeleteShader p_glDeleteShader
#define glGetUniformLocation p_glGetUniformLocation
#define glUniform1i p_glUniform1i
#define glUniform1f p_glUniform1f
#define glUniform3f p_glUniform3f
#define glUniform4f p_glUniform4f
#define glUniformMatrix4fv p_glUniformMatrix4fv
#define glGenVertexArrays p_glGenVertexArrays
#define glBindVertexArray p_glBindVertexArray
#define glDeleteVertexArrays p_glDeleteVertexArrays
#define glGenBuffers p_glGenBuffers
#define glDeleteBuffers p_glDeleteBuffers
#define glBindBuffer p_glBindBuffer
#define glBufferData p_glBufferData
#define glBufferSubData p_glBufferSubData
#define glEnableVertexAttribArray p_glEnableVertexAttribArray
#define glVertexAttribPointer p_glVertexAttribPointer
#define glGenerateMipmap p_glGenerateMipmap

// Loads all function pointers. Requires a current OpenGL context. Returns false if any is missing.
bool gl_load();

// Compiles and links a vertex + fragment shader pair. Returns 0 and logs the error on failure.
GLuint gl_program(const char* vs, const char* fs);
