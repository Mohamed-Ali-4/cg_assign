// ClothCPU.cpp - CPU version of the cloth solver. Mirrors shaders/cloth_*.comp line by line.
#include "ClothCPU.h"
#include <chrono>
#include <algorithm>
#include <cmath>
#include <string>

using glm::vec3;
using glm::vec4;
using Clock = std::chrono::high_resolution_clock;

// The 12 neighbours every particle is connected to: {di, dj, constraint type}
// type 0 = structural, 1 = shear, 2 = bend
static const int kNeighbours[12][3] = {
    { 1, 0, 0}, {-1, 0, 0}, { 0, 1, 0}, { 0,-1, 0},
    { 1, 1, 1}, {-1,-1, 1}, { 1,-1, 1}, {-1, 1, 1},
    { 2, 0, 2}, {-2, 0, 2}, { 0, 2, 2}, { 0,-2, 2}};

ClothCPU::ClothCPU(int threads) {
    if (threads > 1) m_pool = std::make_unique<ThreadPool>(threads);
    m_name = threads > 1 ? "CPU x" + std::to_string(threads) + " threads" : "CPU 1 thread";
    glGenBuffers(1, &m_posVbo);
    glGenBuffers(1, &m_nrmVbo);
}

ClothCPU::~ClothCPU() {
    glDeleteBuffers(1, &m_posVbo);
    glDeleteBuffers(1, &m_nrmVbo);
}

void ClothCPU::reset(const SimParams& p, const ClothState& init) {
    m_nx = p.nx;
    m_ny = p.ny;
    m_pos = init.pos;
    m_prev = init.prev;
    m_tmp.assign(m_pos.size(), vec4(0));
    m_nrm.assign(m_pos.size(), vec4(0, 0, 1, 0));
    computeNormals(p, 0, m_ny);
    GLsizeiptr bytes = GLsizeiptr(m_pos.size() * sizeof(vec4));
    glBindBuffer(GL_ARRAY_BUFFER, m_posVbo);
    glBufferData(GL_ARRAY_BUFFER, bytes, m_pos.data(), GL_DYNAMIC_DRAW);
    glBindBuffer(GL_ARRAY_BUFFER, m_nrmVbo);
    glBufferData(GL_ARRAY_BUFFER, bytes, m_nrm.data(), GL_DYNAMIC_DRAW);
    glBindBuffer(GL_ARRAY_BUFFER, 0);
}

void ClothCPU::releasePins() {
    for (auto& x : m_pos) x.w = 1.0f;
    for (auto& x : m_prev) x.w = 1.0f;
}

template <class F> void ClothCPU::forRows(int ny, F&& f) {
    if (m_pool) m_pool->parallelFor(ny, f);
    else f(0, ny);
}

// ---- Step 1: Verlet integration -------------------------------------------------------
void ClothCPU::integrate(const SimParams& p, float dt, float t, int row0, int row1) {
    vec3 windDir = glm::normalize(p.windDir);
    vec3 c = vec3(p.sphere);
    float contactR = p.sphere.w + p.thickness * 2.0f;
    for (int j = row0; j < row1; ++j) {
        for (int i = 0; i < m_nx; ++i) {
            size_t k = size_t(j) * m_nx + i;
            vec4 x = m_pos[k];
            vec4 xp = m_prev[k];
            if (x.w == 0.0f) { m_prev[k] = x; continue; }       // pinned
            vec3 pos = vec3(x), old = vec3(xp);
            vec3 vel = (pos - old) / dt;
            vec3 acc = p.gravity;
            if (p.windOn) {
                // gusty wind: speed varies smoothly in space and time
                float gust = 0.65f + 0.35f * std::sin(t * 2.1f + pos.x * 1.7f + pos.y * 1.1f)
                                           * std::cos(t * 1.3f + pos.z * 2.0f);
                vec3 wind = windDir * p.windSpeed * gust;
                vec3 n = vec3(m_nrm[k]);
                vec3 rel = wind - vel;
                acc += p.windK * glm::dot(n, rel) * n;          // force along the normal
            }
            // more damping while touching the sphere or floor = friction
            bool contact = glm::length(pos - c) < contactR || pos.y < p.floorY + p.thickness * 2.0f;
            float damp = contact ? std::fmax(p.damping, p.friction) : p.damping;
            vec3 next = pos + (pos - old) * (1.0f - damp) + acc * dt * dt;
            m_prev[k] = x;
            m_pos[k] = vec4(next, x.w);
        }
    }
}

// ---- Step 2: one Jacobi pass over all distance constraints + collisions ----------------
void ClothCPU::constrain(const SimParams& p, int row0, int row1) {
    const float hx = p.spacing.x, hy = p.spacing.y;
    vec3 c = vec3(p.sphere);
    float r = p.sphere.w + p.thickness;
    for (int j = row0; j < row1; ++j) {
        for (int i = 0; i < m_nx; ++i) {
            size_t k = size_t(j) * m_nx + i;
            vec4 x = m_pos[k];
            float wi = x.w;
            if (wi == 0.0f) { m_tmp[k] = x; continue; }
            vec3 pos = vec3(x);
            vec3 delta(0.0f);
            for (const auto& nb : kNeighbours) {
                int ii = i + nb[0], jj = j + nb[1];
                if (ii < 0 || jj < 0 || ii >= m_nx || jj >= m_ny) continue;
                vec4 xj = m_pos[size_t(jj) * m_nx + ii];
                vec3 d = vec3(xj) - pos;
                float len = glm::length(d);
                if (len < 1e-7f) continue;
                float rest = std::sqrt(float(nb[0] * nb[0]) * hx * hx + float(nb[1] * nb[1]) * hy * hy);
                float share = wi / (wi + xj.w);                 // 0.5, or 1 if neighbour is pinned
                delta += p.stiffness[nb[2]] * share * (len - rest) * (d / len);
            }
            vec3 next = pos + p.relax * delta;
            // collision with the sphere: push the particle back to its surface
            vec3 d = next - c;
            float len = glm::length(d);
            if (len < r && len > 1e-7f) next = c + d * (r / len);
            // collision with the floor
            if (next.y < p.floorY + p.thickness) next.y = p.floorY + p.thickness;
            m_tmp[k] = vec4(next, wi);
        }
    }
}

// ---- Step 3: per-vertex normals from neighbouring positions ----------------------------
void ClothCPU::computeNormals(const SimParams& p, int row0, int row1) {
    (void)p;
    for (int j = row0; j < row1; ++j) {
        for (int i = 0; i < m_nx; ++i) {
            int il = std::max(i - 1, 0), ir = std::min(i + 1, m_nx - 1);
            int jd = std::max(j - 1, 0), ju = std::min(j + 1, m_ny - 1);
            vec3 dx = vec3(m_pos[size_t(j) * m_nx + ir]) - vec3(m_pos[size_t(j) * m_nx + il]);
            vec3 dy = vec3(m_pos[size_t(ju) * m_nx + i]) - vec3(m_pos[size_t(jd) * m_nx + i]);
            vec3 n = glm::cross(dx, dy);
            float len = glm::length(n);
            m_nrm[size_t(j) * m_nx + i] = vec4(len > 1e-12f ? n / len : vec3(0, 0, 1), 0.0f);
        }
    }
}

void ClothCPU::stepFrame(const SimParams& p, float t) {
    auto t0 = Clock::now();
    float dt = p.frameDt / float(p.substeps);
    for (int s = 0; s < p.substeps; ++s) {
        float ts = t + float(s) * dt;
        forRows(m_ny, [&](int a, int b) { integrate(p, dt, ts, a, b); });
        for (int it = 0; it < p.iterations; ++it) {
            forRows(m_ny, [&](int a, int b) { constrain(p, a, b); });
            m_pos.swap(m_tmp);
        }
    }
    forRows(m_ny, [&](int a, int b) { computeNormals(p, a, b); });
    auto t1 = Clock::now();
    m_simMs = std::chrono::duration<double, std::milli>(t1 - t0).count();

    if (uploadToGL) {
        GLsizeiptr bytes = GLsizeiptr(m_pos.size() * sizeof(vec4));
        glBindBuffer(GL_ARRAY_BUFFER, m_posVbo);
        glBufferSubData(GL_ARRAY_BUFFER, 0, bytes, m_pos.data());
        glBindBuffer(GL_ARRAY_BUFFER, m_nrmVbo);
        glBufferSubData(GL_ARRAY_BUFFER, 0, bytes, m_nrm.data());
        glBindBuffer(GL_ARRAY_BUFFER, 0);
        m_uploadMs = std::chrono::duration<double, std::milli>(Clock::now() - t1).count();
    }
}

double measureStrain(const std::vector<vec4>& pos, const SimParams& p) {
    double sum = 0.0;
    long count = 0;
    for (int j = 0; j < p.ny; ++j)
        for (int i = 0; i < p.nx; ++i) {
            vec3 a = vec3(pos[size_t(j) * p.nx + i]);
            if (i + 1 < p.nx) {
                float l = glm::length(vec3(pos[size_t(j) * p.nx + i + 1]) - a);
                sum += std::fabs(l - p.spacing.x) / p.spacing.x; ++count;
            }
            if (j + 1 < p.ny) {
                float l = glm::length(vec3(pos[size_t(j + 1) * p.nx + i]) - a);
                sum += std::fabs(l - p.spacing.y) / p.spacing.y; ++count;
            }
        }
    return count ? 100.0 * sum / double(count) : 0.0;
}
