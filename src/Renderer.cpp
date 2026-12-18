// Renderer.cpp - all OpenGL drawing code.
#include "Renderer.h"
#include <glm/gtc/matrix_transform.hpp>
#include <cmath>
#include <vector>

static const float kPi = 3.14159265358979f;
static const glm::vec3 kSky(0.78f, 0.84f, 0.90f);

// interleaved position + normal mesh
static Mesh makeMesh(const std::vector<float>& v, const std::vector<unsigned>& idx) {
    Mesh m;
    glGenVertexArrays(1, &m.vao);
    glGenBuffers(1, &m.vbo);
    glGenBuffers(1, &m.ebo);
    glBindVertexArray(m.vao);
    glBindBuffer(GL_ARRAY_BUFFER, m.vbo);
    glBufferData(GL_ARRAY_BUFFER, GLsizeiptr(v.size() * sizeof(float)), v.data(), GL_STATIC_DRAW);
    glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, m.ebo);
    glBufferData(GL_ELEMENT_ARRAY_BUFFER, GLsizeiptr(idx.size() * sizeof(unsigned)), idx.data(), GL_STATIC_DRAW);
    glEnableVertexAttribArray(0);
    glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, 6 * sizeof(float), (void*)0);
    glEnableVertexAttribArray(1);
    glVertexAttribPointer(1, 3, GL_FLOAT, GL_FALSE, 6 * sizeof(float), (void*)(3 * sizeof(float)));
    glBindVertexArray(0);
    m.count = GLsizei(idx.size());
    return m;
}

// UV sphere of radius 1
static Mesh makeSphere(int stacks, int slices) {
    std::vector<float> v;
    std::vector<unsigned> idx;
    for (int i = 0; i <= stacks; ++i) {
        float phi = kPi * float(i) / float(stacks);
        for (int j = 0; j <= slices; ++j) {
            float th = 2.0f * kPi * float(j) / float(slices);
            glm::vec3 n(std::sin(phi) * std::cos(th), std::cos(phi), std::sin(phi) * std::sin(th));
            v.insert(v.end(), {n.x, n.y, n.z, n.x, n.y, n.z});
        }
    }
    for (int i = 0; i < stacks; ++i)
        for (int j = 0; j < slices; ++j) {
            unsigned a = i * (slices + 1) + j, b = a + slices + 1;
            idx.insert(idx.end(), {a, b, a + 1, a + 1, b, b + 1});
        }
    return makeMesh(v, idx);
}

// cylinder of radius 1 along y from -1 to 1 (side only)
static Mesh makeCylinder(int slices) {
    std::vector<float> v;
    std::vector<unsigned> idx;
    for (int j = 0; j <= slices; ++j) {
        float th = 2.0f * kPi * float(j) / float(slices);
        float x = std::cos(th), z = std::sin(th);
        v.insert(v.end(), {x, -1.0f, z, x, 0.0f, z});
        v.insert(v.end(), {x, 1.0f, z, x, 0.0f, z});
    }
    for (int j = 0; j < slices; ++j) {
        unsigned a = 2 * j;
        idx.insert(idx.end(), {a, a + 1, a + 2, a + 2, a + 1, a + 3});
    }
    return makeMesh(v, idx);
}

bool Renderer::init() {
    if (!m_cloth.loadGraphics("cloth.vert", "cloth.frag")) return false;
    if (!m_mesh.loadGraphics("mesh.vert", "mesh.frag")) return false;
    if (!m_floor.loadGraphics("floor.vert", "floor.frag")) return false;
    m_sphere = makeSphere(32, 48);
    m_cylinder = makeCylinder(24);
    const float S = 30.0f;
    m_floorQuad = makeMesh({-S, 0, -S, 0, 1, 0,  S, 0, -S, 0, 1, 0,  S, 0, S, 0, 1, 0,  -S, 0, S, 0, 1, 0},
                           {0, 2, 1, 0, 3, 2});
    glGenVertexArrays(1, &m_clothVao);
    glGenBuffers(1, &m_clothEbo);
    glGenBuffers(1, &m_clothUv);
    return true;
}

void Renderer::shutdown() {
    for (Mesh* m : {&m_sphere, &m_cylinder, &m_floorQuad}) {
        glDeleteVertexArrays(1, &m->vao);
        glDeleteBuffers(1, &m->vbo);
        glDeleteBuffers(1, &m->ebo);
    }
    glDeleteVertexArrays(1, &m_clothVao);
    glDeleteBuffers(1, &m_clothEbo);
    glDeleteBuffers(1, &m_clothUv);
}

void Renderer::setGrid(int nx, int ny) {
    std::vector<unsigned> idx;
    std::vector<float> uv;
    idx.reserve(size_t(nx - 1) * (ny - 1) * 6);
    for (int j = 0; j < ny - 1; ++j)
        for (int i = 0; i < nx - 1; ++i) {
            unsigned a = j * nx + i, b = a + 1, c = a + nx, d = c + 1;
            idx.insert(idx.end(), {a, c, b, b, c, d});
        }
    for (int j = 0; j < ny; ++j)
        for (int i = 0; i < nx; ++i)
            uv.insert(uv.end(), {float(i) / float(nx - 1), float(j) / float(ny - 1)});
    glBindVertexArray(m_clothVao);
    glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, m_clothEbo);
    glBufferData(GL_ELEMENT_ARRAY_BUFFER, GLsizeiptr(idx.size() * sizeof(unsigned)), idx.data(), GL_STATIC_DRAW);
    glBindBuffer(GL_ARRAY_BUFFER, m_clothUv);
    glBufferData(GL_ARRAY_BUFFER, GLsizeiptr(uv.size() * sizeof(float)), uv.data(), GL_STATIC_DRAW);
    glEnableVertexAttribArray(2);
    glVertexAttribPointer(2, 2, GL_FLOAT, GL_FALSE, 0, (void*)0);
    glBindVertexArray(0);
    m_clothIndexCount = GLsizei(idx.size());
}

// Matrix that squashes geometry onto the plane y = h along the light direction L
static glm::mat4 planarShadow(const glm::vec3& L, float h) {
    glm::vec4 plane(0.0f, 1.0f, 0.0f, -h);
    glm::vec4 light(L, 0.0f);                // directional light (w = 0)
    float d = glm::dot(plane, light);
    glm::mat4 m(0.0f);
    for (int c = 0; c < 4; ++c)              // glm is column-major: m[col][row]
        for (int r = 0; r < 4; ++r)
            m[c][r] = (r == c ? d : 0.0f) - light[r] * plane[c];
    return m;
}

void Renderer::drawScene(const glm::mat4& vp, const glm::vec3& camPos, const ClothSolver& solver,
                         const SimParams& p, Scene scene, bool wire, const glm::mat4& shadowMat,
                         bool shadowPass) {
    // ---- cloth (positions read directly from the solver's buffer) ----
    m_cloth.use();
    m_cloth.set("uViewProj", vp);
    m_cloth.set("uShadowMat", shadowMat);
    m_cloth.set("uLightDir", m_lightDir);
    m_cloth.set("uCamPos", camPos);
    m_cloth.set("uPattern", scene == Scene::Flag ? 0 : scene == Scene::Drape ? 1 : 2);
    m_cloth.set("uShadowPass", shadowPass ? 1 : 0);
    m_cloth.set("uWire", wire && !shadowPass ? 1 : 0);
    glBindVertexArray(m_clothVao);
    glBindBuffer(GL_ARRAY_BUFFER, solver.positionBuffer());
    glEnableVertexAttribArray(0);
    glVertexAttribPointer(0, 4, GL_FLOAT, GL_FALSE, 0, (void*)0);
    glBindBuffer(GL_ARRAY_BUFFER, solver.normalBuffer());
    glEnableVertexAttribArray(1);
    glVertexAttribPointer(1, 4, GL_FLOAT, GL_FALSE, 0, (void*)0);
    if (wire && !shadowPass) glPolygonMode(GL_FRONT_AND_BACK, GL_LINE);
    glDrawElements(GL_TRIANGLES, m_clothIndexCount, GL_UNSIGNED_INT, nullptr);
    glPolygonMode(GL_FRONT_AND_BACK, GL_FILL);

    // ---- solid objects ----
    m_mesh.use();
    m_mesh.set("uViewProj", vp);
    m_mesh.set("uShadowMat", shadowMat);
    m_mesh.set("uLightDir", m_lightDir);
    m_mesh.set("uCamPos", camPos);
    m_mesh.set("uShadowPass", shadowPass ? 1 : 0);
    auto drawMesh = [&](const Mesh& m, const glm::mat4& model, const glm::vec3& color) {
        m_mesh.set("uModel", model);
        m_mesh.set("uColor", color);
        glBindVertexArray(m.vao);
        glDrawElements(GL_TRIANGLES, m.count, GL_UNSIGNED_INT, nullptr);
    };
    // the visible ball is drawn slightly smaller than the collision radius + thickness
    glm::mat4 ball = glm::translate(glm::mat4(1), glm::vec3(p.sphere)) *
                     glm::scale(glm::mat4(1), glm::vec3(p.sphere.w * 0.985f));
    drawMesh(m_sphere, ball, {0.85f, 0.55f, 0.15f});
    if (scene == Scene::Flag) {      // flag pole
        glm::mat4 pole = glm::translate(glm::mat4(1), {-1.03f, 1.4f, 0.0f}) *
                         glm::scale(glm::mat4(1), {0.03f, 1.4f, 0.03f});
        drawMesh(m_cylinder, pole, {0.75f, 0.75f, 0.78f});
    } else if (scene == Scene::Curtain) {   // curtain rail
        glm::mat4 rail = glm::translate(glm::mat4(1), {0.0f, 2.43f, 0.0f}) *
                         glm::rotate(glm::mat4(1), kPi * 0.5f, {0, 0, 1}) *
                         glm::scale(glm::mat4(1), {0.025f, 1.15f, 0.025f});
        drawMesh(m_cylinder, rail, {0.4f, 0.3f, 0.2f});
    }
    glBindVertexArray(0);
}

void Renderer::draw(const Camera& cam, float aspect, const ClothSolver& solver, const SimParams& p,
                    Scene scene, bool wire) {
    glClearColor(kSky.r, kSky.g, kSky.b, 1.0f);
    glClearStencil(0);
    glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT | GL_STENCIL_BUFFER_BIT);
    glEnable(GL_DEPTH_TEST);
    glDisable(GL_CULL_FACE);   // cloth is two-sided

    glm::mat4 vp = cam.proj(aspect) * cam.view();
    glm::vec3 camPos = cam.position();

    // 1. floor
    m_floor.use();
    m_floor.set("uViewProj", vp);
    m_floor.set("uCamPos", camPos);
    m_floor.set("uFogColor", kSky);
    glBindVertexArray(m_floorQuad.vao);
    glDrawElements(GL_TRIANGLES, m_floorQuad.count, GL_UNSIGNED_INT, nullptr);

    // 2. planar shadows: flatten everything onto the floor, blend once per pixel using stencil
    glEnable(GL_BLEND);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    glEnable(GL_STENCIL_TEST);
    glStencilFunc(GL_EQUAL, 0, 0xFF);
    glStencilOp(GL_KEEP, GL_KEEP, GL_INCR);
    glEnable(GL_POLYGON_OFFSET_FILL);
    glPolygonOffset(-1.0f, -1.0f);
    glDepthMask(GL_FALSE);
    drawScene(vp, camPos, solver, p, scene, false, planarShadow(m_lightDir, p.floorY + 0.002f), true);
    glDepthMask(GL_TRUE);
    glDisable(GL_POLYGON_OFFSET_FILL);
    glDisable(GL_STENCIL_TEST);
    glDisable(GL_BLEND);

    // 3. the real objects
    drawScene(vp, camPos, solver, p, scene, wire, glm::mat4(1.0f), false);
}
