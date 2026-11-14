#include "render3d.h"

#include "gl.h"

namespace {

GLuint s_prog = 0, s_streamVao = 0, s_streamVbo = 0;
GLint s_uViewProj = -1, s_uModel = -1, s_uLit = -1, s_uSun = -1;
size_t s_streamBytes = 0;

const char* VS = R"(#version 330 core
layout(location = 0) in vec3 aPos;
layout(location = 1) in vec3 aNormal;
layout(location = 2) in vec4 aCol;
uniform mat4 uViewProj;
uniform mat4 uModel;
out vec3 vNormal;
out vec4 vCol;
void main() {
    vNormal = mat3(uModel) * aNormal;  // models are only translated and rotated
    vCol = aCol;
    gl_Position = uViewProj * uModel * vec4(aPos, 1.0);
}
)";

const char* FS = R"(#version 330 core
in vec3 vNormal;
in vec4 vCol;
uniform vec3 uSun;   // direction towards the sun
uniform float uLit;
out vec4 oColor;
void main() {
    vec3 n = normalize(vNormal);
    vec3 sky = vec3(0.55, 0.62, 0.78), ground = vec3(0.30, 0.27, 0.25);
    vec3 ambient = mix(ground, sky, n.y * 0.5 + 0.5) * 0.55;
    vec3 sun = vec3(1.0, 0.94, 0.85) * max(dot(n, uSun), 0.0) * 0.75;
    vec3 shaded = vCol.rgb * (ambient + sun);
    oColor = vec4(mix(vCol.rgb, shaded, uLit), vCol.a);
}
)";

void setup_attribs() {
    glEnableVertexAttribArray(0);
    glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, sizeof(Vertex3), (void*)0);
    glEnableVertexAttribArray(1);
    glVertexAttribPointer(1, 3, GL_FLOAT, GL_FALSE, sizeof(Vertex3), (void*)12);
    glEnableVertexAttribArray(2);
    glVertexAttribPointer(2, 4, GL_UNSIGNED_BYTE, GL_TRUE, sizeof(Vertex3), (void*)24);
}

}  // namespace

bool render3d_init() {
    s_prog = gl_program(VS, FS);
    if (!s_prog) return false;
    s_uViewProj = glGetUniformLocation(s_prog, "uViewProj");
    s_uModel = glGetUniformLocation(s_prog, "uModel");
    s_uLit = glGetUniformLocation(s_prog, "uLit");
    s_uSun = glGetUniformLocation(s_prog, "uSun");
    glGenVertexArrays(1, &s_streamVao);
    glBindVertexArray(s_streamVao);
    glGenBuffers(1, &s_streamVbo);
    glBindBuffer(GL_ARRAY_BUFFER, s_streamVbo);
    setup_attribs();
    return true;
}

void mesh_upload(Mesh& m, const MeshBuilder& b) {
    if (!m.vao) {
        glGenVertexArrays(1, &m.vao);
        glBindVertexArray(m.vao);
        glGenBuffers(1, &m.vbo);
        glBindBuffer(GL_ARRAY_BUFFER, m.vbo);
        setup_attribs();
    }
    glBindVertexArray(m.vao);
    glBindBuffer(GL_ARRAY_BUFFER, m.vbo);
    glBufferData(GL_ARRAY_BUFFER, (GLsizeiptr)(b.v.size() * sizeof(Vertex3)), b.v.data(), GL_STATIC_DRAW);
    m.count = (int)b.v.size();
}

void mesh_free(Mesh& m) {
    if (m.vbo) glDeleteBuffers(1, &m.vbo);
    if (m.vao) glDeleteVertexArrays(1, &m.vao);
    m = Mesh();
}

void render3d_begin(const Mat4& viewProj) {
    glEnable(GL_DEPTH_TEST);
    glDepthFunc(GL_LEQUAL);
    glDepthMask(GL_TRUE);
    glDisable(GL_BLEND);
    glUseProgram(s_prog);
    glUniformMatrix4fv(s_uViewProj, 1, GL_FALSE, viewProj.m);
    Vec3 sun = normalize({-0.45f, 1.0f, 0.3f});
    glUniform3f(s_uSun, sun.x, sun.y, sun.z);
}

void mesh_draw(const Mesh& m, const Mat4& model, float lit) {
    if (!m.count) return;
    glUseProgram(s_prog);
    glUniformMatrix4fv(s_uModel, 1, GL_FALSE, model.m);
    glUniform1f(s_uLit, lit);
    glBindVertexArray(m.vao);
    glDrawArrays(GL_TRIANGLES, 0, m.count);
}

void mesh_draw_stream(const MeshBuilder& b, const Mat4& model, float lit, bool overlay) {
    if (b.v.empty()) return;
    if (overlay) {
        glEnable(GL_BLEND);
        glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
        glDepthMask(GL_FALSE);
    }
    glUseProgram(s_prog);
    glUniformMatrix4fv(s_uModel, 1, GL_FALSE, model.m);
    glUniform1f(s_uLit, lit);
    glBindVertexArray(s_streamVao);
    glBindBuffer(GL_ARRAY_BUFFER, s_streamVbo);
    size_t bytes = b.v.size() * sizeof(Vertex3);
    if (bytes > s_streamBytes) s_streamBytes = bytes * 2;
    glBufferData(GL_ARRAY_BUFFER, (GLsizeiptr)s_streamBytes, nullptr, GL_STREAM_DRAW);  // orphan
    glBufferSubData(GL_ARRAY_BUFFER, 0, (GLsizeiptr)bytes, b.v.data());
    glDrawArrays(GL_TRIANGLES, 0, (GLsizei)b.v.size());
    if (overlay) {
        glDepthMask(GL_TRUE);
        glDisable(GL_BLEND);
    }
}

// ---------------------------------------------------------------- MeshBuilder

void MeshBuilder::tri(Vec3 a, Vec3 b, Vec3 c, Vec3 n, Color col) {
    v.push_back({a.x, a.y, a.z, n.x, n.y, n.z, col});
    v.push_back({b.x, b.y, b.z, n.x, n.y, n.z, col});
    v.push_back({c.x, c.y, c.z, n.x, n.y, n.z, col});
}

void MeshBuilder::quad(Vec3 a, Vec3 b, Vec3 c, Vec3 d, Color col) {
    Vec3 n = normalize(cross(b - a, c - a));
    tri(a, b, c, n, col);
    tri(a, c, d, n, col);
}

void MeshBuilder::box(Vec3 lo, Vec3 hi, Color top, Color side) {
    const float x0 = lo.x, y0 = lo.y, z0 = lo.z, x1 = hi.x, y1 = hi.y, z1 = hi.z;
    quad({x0, y1, z1}, {x1, y1, z1}, {x1, y1, z0}, {x0, y1, z0}, top);   // +y
    quad({x0, y0, z1}, {x1, y0, z1}, {x1, y1, z1}, {x0, y1, z1}, side);  // +z
    quad({x1, y0, z0}, {x0, y0, z0}, {x0, y1, z0}, {x1, y1, z0}, side);  // -z
    quad({x1, y0, z1}, {x1, y0, z0}, {x1, y1, z0}, {x1, y1, z1}, side);  // +x
    quad({x0, y0, z0}, {x0, y0, z1}, {x0, y1, z1}, {x0, y1, z0}, side);  // -x
}

void MeshBuilder::flat(float x0, float z0, float x1, float z1, float y, Color col) {
    quad({x0, y, z1}, {x1, y, z1}, {x1, y, z0}, {x0, y, z0}, col);
}

void MeshBuilder::flat_outline(float x0, float z0, float x1, float z1, float y, float t, Color col) {
    flat(x0, z0, x1, z0 + t, y, col);
    flat(x0, z1 - t, x1, z1, y, col);
    flat(x0, z0 + t, x0 + t, z1 - t, y, col);
    flat(x1 - t, z0 + t, x1, z1 - t, y, col);
}
