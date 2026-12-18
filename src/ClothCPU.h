// ClothCPU.h - reference CPU implementation of the cloth solver (single or multi-threaded).
#pragma once
#include "ClothSolver.h"
#include "ThreadPool.h"
#include <memory>

class ClothCPU : public ClothSolver {
public:
    explicit ClothCPU(int threads);      // threads = 1 -> plain serial loop
    ~ClothCPU() override;
    void reset(const SimParams& p, const ClothState& init) override;
    void stepFrame(const SimParams& p, float t) override;
    GLuint positionBuffer() const override { return m_posVbo; }
    GLuint normalBuffer() const override { return m_nrmVbo; }
    void readPositions(std::vector<glm::vec4>& out) override { out = m_pos; }
    double lastSimMs() const override { return m_simMs; }
    double lastUploadMs() const override { return m_uploadMs; }
    const char* name() const override { return m_name.c_str(); }
    void releasePins() override;
    // When false the solver skips the upload to OpenGL (used for headless benchmarks)
    bool uploadToGL = true;

private:
    void integrate(const SimParams& p, float dt, float t, int row0, int row1);
    void constrain(const SimParams& p, int row0, int row1);
    void computeNormals(const SimParams& p, int row0, int row1);
    template <class F> void forRows(int ny, F&& f);

    int m_nx = 0, m_ny = 0;
    std::vector<glm::vec4> m_pos, m_tmp, m_prev, m_nrm;
    GLuint m_posVbo = 0, m_nrmVbo = 0;
    double m_simMs = 0.0, m_uploadMs = 0.0;
    std::unique_ptr<ThreadPool> m_pool;
    std::string m_name;
};
