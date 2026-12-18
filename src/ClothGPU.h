// ClothGPU.h - cloth solver running entirely on the GPU with OpenGL 4.3 compute shaders.
#pragma once
#include "ClothSolver.h"
#include "Shader.h"

class ClothGPU : public ClothSolver {
public:
    ClothGPU();
    ~ClothGPU() override;
    bool ok() const { return m_ok; }
    void reset(const SimParams& p, const ClothState& init) override;
    void stepFrame(const SimParams& p, float t) override;
    GLuint positionBuffer() const override { return m_pos[0]; }
    GLuint normalBuffer() const override { return m_nrm; }
    void readPositions(std::vector<glm::vec4>& out) override;
    double lastSimMs() const override { return m_simMs; }
    const char* name() const override { return "GPU compute"; }
    void releasePins() override;
    // true  -> wait for the GPU every frame and report exact time (benchmarks)
    // false -> read timer queries a few frames late so the CPU never stalls (interactive)
    bool syncTiming = false;

private:
    Shader m_integrate, m_constrain, m_normals;
    GLuint m_pos[2] = {0, 0};   // ping-pong position buffers; result always ends in m_pos[0]
    GLuint m_prev = 0, m_nrm = 0;
    GLuint m_queries[4] = {0, 0, 0, 0};
    int m_frame = 0;
    int m_nx = 0, m_ny = 0;
    double m_simMs = 0.0;
    bool m_ok = false;
};
