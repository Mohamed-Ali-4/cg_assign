// ClothGPU.cpp - dispatches the compute shaders in shaders/cloth_*.comp.
#include "ClothGPU.h"
#include <cstdio>

static const int kGroup = 16;   // must match local_size_x/y in the compute shaders

ClothGPU::ClothGPU() {
    m_ok = m_integrate.loadCompute("cloth_integrate.comp") &&
           m_constrain.loadCompute("cloth_constraints.comp") &&
           m_normals.loadCompute("cloth_normals.comp");
    glGenBuffers(2, m_pos);
    glGenBuffers(1, &m_prev);
    glGenBuffers(1, &m_nrm);
    glGenQueries(4, m_queries);
}

ClothGPU::~ClothGPU() {
    glDeleteBuffers(2, m_pos);
    glDeleteBuffers(1, &m_prev);
    glDeleteBuffers(1, &m_nrm);
    glDeleteQueries(4, m_queries);
}

void ClothGPU::reset(const SimParams& p, const ClothState& s) {
    if (p.iterations % 2 != 0)
        std::fprintf(stderr, "[gpu] iterations should be even so the result ends in buffer 0\n");
    m_nx = p.nx;
    m_ny = p.ny;
    m_frame = 0;
    GLsizeiptr bytes = GLsizeiptr(s.pos.size() * sizeof(glm::vec4));
    std::vector<glm::vec4> up(s.pos.size(), glm::vec4(0, 0, 1, 0));
    glBindBuffer(GL_SHADER_STORAGE_BUFFER, m_pos[0]);
    glBufferData(GL_SHADER_STORAGE_BUFFER, bytes, s.pos.data(), GL_DYNAMIC_COPY);
    glBindBuffer(GL_SHADER_STORAGE_BUFFER, m_pos[1]);
    glBufferData(GL_SHADER_STORAGE_BUFFER, bytes, s.pos.data(), GL_DYNAMIC_COPY);
    glBindBuffer(GL_SHADER_STORAGE_BUFFER, m_prev);
    glBufferData(GL_SHADER_STORAGE_BUFFER, bytes, s.prev.data(), GL_DYNAMIC_COPY);
    glBindBuffer(GL_SHADER_STORAGE_BUFFER, m_nrm);
    glBufferData(GL_SHADER_STORAGE_BUFFER, bytes, up.data(), GL_DYNAMIC_COPY);
    glBindBuffer(GL_SHADER_STORAGE_BUFFER, 0);

    // initial normals
    m_normals.use();
    m_normals.set("uGrid", glm::ivec2(m_nx, m_ny));
    glBindBufferBase(GL_SHADER_STORAGE_BUFFER, 0, m_pos[0]);
    glBindBufferBase(GL_SHADER_STORAGE_BUFFER, 3, m_nrm);
    glDispatchCompute((m_nx + kGroup - 1) / kGroup, (m_ny + kGroup - 1) / kGroup, 1);
    glMemoryBarrier(GL_SHADER_STORAGE_BARRIER_BIT | GL_VERTEX_ATTRIB_ARRAY_BARRIER_BIT);
}

void ClothGPU::releasePins() {
    // set w (inverse mass) of every particle to 1 in both position buffers
    for (GLuint b : {m_pos[0], m_prev}) {
        glBindBuffer(GL_SHADER_STORAGE_BUFFER, b);
        auto* ptr = static_cast<glm::vec4*>(glMapBufferRange(
            GL_SHADER_STORAGE_BUFFER, 0, GLsizeiptr(m_nx) * m_ny * sizeof(glm::vec4),
            GL_MAP_READ_BIT | GL_MAP_WRITE_BIT));
        if (ptr) {
            for (int i = 0; i < m_nx * m_ny; ++i) ptr[i].w = 1.0f;
            glUnmapBuffer(GL_SHADER_STORAGE_BUFFER);
        }
    }
    glBindBuffer(GL_SHADER_STORAGE_BUFFER, 0);
}

void ClothGPU::readPositions(std::vector<glm::vec4>& out) {
    out.resize(size_t(m_nx) * m_ny);
    glMemoryBarrier(GL_BUFFER_UPDATE_BARRIER_BIT);
    glBindBuffer(GL_SHADER_STORAGE_BUFFER, m_pos[0]);
    glGetBufferSubData(GL_SHADER_STORAGE_BUFFER, 0, GLsizeiptr(out.size() * sizeof(glm::vec4)), out.data());
    glBindBuffer(GL_SHADER_STORAGE_BUFFER, 0);
}

void ClothGPU::stepFrame(const SimParams& p, float t) {
    const GLuint gx = (m_nx + kGroup - 1) / kGroup, gy = (m_ny + kGroup - 1) / kGroup;
    const float dt = p.frameDt / float(p.substeps);
    const glm::ivec2 grid(m_nx, m_ny);
    GLuint q = m_queries[m_frame % 4];
    if (syncTiming) glFinish();
    glBeginQuery(GL_TIME_ELAPSED, q);

    // uniforms that do not change during the frame
    m_integrate.use();
    m_integrate.set("uGrid", grid);
    m_integrate.set("uDt", dt);
    m_integrate.set("uGravity", p.gravity);
    m_integrate.set("uDamping", p.damping);
    m_integrate.set("uWindOn", p.windOn ? 1 : 0);
    m_integrate.set("uWindDir", glm::normalize(p.windDir));
    m_integrate.set("uWindSpeed", p.windSpeed);
    m_integrate.set("uWindK", p.windK);
    m_integrate.set("uSphere", p.sphere);
    m_integrate.set("uFloorY", p.floorY);
    m_integrate.set("uThickness", p.thickness);
    m_integrate.set("uFriction", p.friction);
    m_constrain.use();
    m_constrain.set("uGrid", grid);
    m_constrain.set("uSpacing", p.spacing);
    m_constrain.set("uStiffness", p.stiffness);
    m_constrain.set("uRelax", p.relax);
    m_constrain.set("uSphere", p.sphere);
    m_constrain.set("uFloorY", p.floorY);
    m_constrain.set("uThickness", p.thickness);

    glBindBufferBase(GL_SHADER_STORAGE_BUFFER, 2, m_prev);
    glBindBufferBase(GL_SHADER_STORAGE_BUFFER, 3, m_nrm);
    for (int s = 0; s < p.substeps; ++s) {
        m_integrate.use();
        m_integrate.set("uTime", t + float(s) * dt);
        glBindBufferBase(GL_SHADER_STORAGE_BUFFER, 0, m_pos[0]);
        glDispatchCompute(gx, gy, 1);
        glMemoryBarrier(GL_SHADER_STORAGE_BARRIER_BIT);

        m_constrain.use();
        for (int it = 0; it < p.iterations; ++it) {
            int src = it % 2, dst = 1 - src;
            glBindBufferBase(GL_SHADER_STORAGE_BUFFER, 0, m_pos[src]);
            glBindBufferBase(GL_SHADER_STORAGE_BUFFER, 1, m_pos[dst]);
            glDispatchCompute(gx, gy, 1);
            glMemoryBarrier(GL_SHADER_STORAGE_BARRIER_BIT);
        }
    }
    m_normals.use();
    m_normals.set("uGrid", grid);
    glBindBufferBase(GL_SHADER_STORAGE_BUFFER, 0, m_pos[0]);
    glBindBufferBase(GL_SHADER_STORAGE_BUFFER, 3, m_nrm);
    glDispatchCompute(gx, gy, 1);
    // make results visible to the vertex shader that draws the cloth
    glMemoryBarrier(GL_SHADER_STORAGE_BARRIER_BIT | GL_VERTEX_ATTRIB_ARRAY_BARRIER_BIT);
    glEndQuery(GL_TIME_ELAPSED);

    if (syncTiming) {
        GLuint64 ns = 0;
        glGetQueryObjectui64v(q, GL_QUERY_RESULT, &ns);   // blocks until the GPU is done
        m_simMs = double(ns) * 1e-6;
    } else if (m_frame >= 3) {
        // read the query issued 3 frames ago - normally finished, so this does not stall
        GLuint old = m_queries[(m_frame - 3) % 4];
        GLuint64 ns = 0;
        glGetQueryObjectui64v(old, GL_QUERY_RESULT, &ns);
        m_simMs = double(ns) * 1e-6;
    }
    ++m_frame;
}
