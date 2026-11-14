#include "gl.h"

#include <SDL3/SDL.h>

#define X(ret, name, args) PFN_##name p_##name = nullptr;
GL_FUNC_LIST(X)
#undef X

bool gl_load() {
    bool ok = true;
#define X(ret, name, args)                                         \
    p_##name = (PFN_##name)(void*)SDL_GL_GetProcAddress(#name);    \
    if (!p_##name) {                                               \
        SDL_Log("OpenGL function missing: %s", #name);             \
        ok = false;                                                \
    }
    GL_FUNC_LIST(X)
#undef X
    return ok;
}

static GLuint compile(GLenum type, const char* src) {
    GLuint sh = glCreateShader(type);
    glShaderSource(sh, 1, &src, nullptr);
    glCompileShader(sh);
    GLint ok = 0;
    glGetShaderiv(sh, GL_COMPILE_STATUS, &ok);
    if (!ok) {
        char log[1024];
        glGetShaderInfoLog(sh, sizeof(log), nullptr, log);
        SDL_Log("Shader compile error: %s", log);
        glDeleteShader(sh);
        return 0;
    }
    return sh;
}

GLuint gl_program(const char* vsSrc, const char* fsSrc) {
    GLuint vs = compile(GL_VERTEX_SHADER, vsSrc), fs = compile(GL_FRAGMENT_SHADER, fsSrc);
    if (!vs || !fs) return 0;
    GLuint prog = glCreateProgram();
    glAttachShader(prog, vs);
    glAttachShader(prog, fs);
    glLinkProgram(prog);
    glDeleteShader(vs);
    glDeleteShader(fs);
    GLint ok = 0;
    glGetProgramiv(prog, GL_LINK_STATUS, &ok);
    if (!ok) {
        char log[1024];
        glGetProgramInfoLog(prog, sizeof(log), nullptr, log);
        SDL_Log("Shader link error: %s", log);
        return 0;
    }
    return prog;
}
