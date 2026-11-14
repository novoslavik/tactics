#pragma once
// 3D renderer: lit, vertex-colored triangle meshes built in code (no model files yet).
// One shader: a sun plus sky/ground ambient. Static meshes are uploaded once; small
// per-frame geometry (highlights, cursors) is streamed.

#include <vector>

#include "render.h"
#include "vecmath.h"

struct Vertex3 {
    float x, y, z;
    float nx, ny, nz;
    Color c;
};

struct MeshBuilder {
    std::vector<Vertex3> v;

    void clear() { v.clear(); }
    // Counter-clockwise when seen from the side the normal points to.
    void tri(Vec3 a, Vec3 b, Vec3 c, Vec3 n, Color col);
    void quad(Vec3 a, Vec3 b, Vec3 c, Vec3 d, Color col);  // normal from the winding
    // Axis-aligned box; `top` colors the upper face, `side` the others.
    void box(Vec3 lo, Vec3 hi, Color top, Color side);
    // Horizontal rectangle at height y (normal up).
    void flat(float x0, float z0, float x1, float z1, float y, Color col);
    // Outline of a horizontal rectangle, `t` wide, inside the rectangle.
    void flat_outline(float x0, float z0, float x1, float z1, float y, float t, Color col);
};

struct Mesh {
    unsigned vao = 0, vbo = 0;
    int count = 0;
};

bool render3d_init();
void mesh_upload(Mesh& m, const MeshBuilder& b);
void mesh_free(Mesh& m);

// Call once per frame before drawing 3D. Sets depth testing and the camera.
void render3d_begin(const Mat4& viewProj);
// lit = 1: shaded by the sun; lit = 0: flat color (highlights, cursors).
void mesh_draw(const Mesh& m, const Mat4& model, float lit = 1.0f);
// Draws per-frame geometry. `overlay` blends it without writing depth (for highlights).
void mesh_draw_stream(const MeshBuilder& b, const Mat4& model, float lit, bool overlay);
