// Benchmark.cpp - measures simulation time per frame of each solver for growing cloth sizes,
// and checks that the CPU and GPU solvers produce the same result.
#include "Benchmark.h"
#include "ClothCPU.h"
#include "ClothGPU.h"
#include <glad/gl.h>
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <memory>
#include <thread>
#include <vector>

namespace {

struct Result {
    std::string solver;
    int n;
    double ms;
};

// Average simulation time (ms) of `frames` frames after a short warm-up
double timeSolver(ClothSolver& s, SimParams p, int frames) {
    ClothState st;
    initScene(Scene::Flag, p, st);      // flag scene: wind + collisions + pins = every code path
    s.reset(p, st);
    float t = 0.0f;
    for (int i = 0; i < 3; ++i, t += p.frameDt) s.stepFrame(p, t);
    double total = 0.0;
    for (int i = 0; i < frames; ++i, t += p.frameDt) {
        s.stepFrame(p, t);
        total += s.lastSimMs();
        if (total > 4000.0) return total / double(i + 1);    // very slow: stop early
    }
    return total / double(frames);
}

} // namespace

int runBenchmark(const std::string& csvPath, bool gpuAvailable, int maxN) {
    const int hw = std::max(2u, std::thread::hardware_concurrency());
    const char* renderer = reinterpret_cast<const char*>(glGetString(GL_RENDERER));
    std::printf("Benchmark on: %s, %d CPU threads\n", renderer ? renderer : "?", hw);

    std::vector<std::unique_ptr<ClothSolver>> solvers;
    auto* cpu1 = new ClothCPU(1);
    cpu1->uploadToGL = false;
    solvers.emplace_back(cpu1);
    auto* cpuN = new ClothCPU(hw);
    cpuN->uploadToGL = false;
    solvers.emplace_back(cpuN);
    if (gpuAvailable) {
        auto* gpu = new ClothGPU();
        gpu->syncTiming = true;
        if (gpu->ok()) solvers.emplace_back(gpu);
        else delete gpu;
    }

    std::vector<Result> results;
    for (int n = 32; n <= maxN; n *= 2) {
        SimParams p;
        p.nx = p.ny = n;
        for (auto& s : solvers) {
            int frames = n >= 256 ? 20 : 60;
            double ms = timeSolver(*s, p, frames);
            results.push_back({s->name(), n, ms});
            std::printf("  %-18s %4dx%-4d %8d particles  %9.3f ms/frame  (%7.1f sim-FPS)\n",
                        s->name(), n, n, n * n, ms, 1000.0 / ms);
            std::fflush(stdout);
        }
    }

    // ---- accuracy: run CPU and GPU side by side and compare positions ----
    // After 1 frame the difference shows both solvers compute the same thing (only float
    // rounding differs). Over many frames a flapping flag is chaotic, so tiny rounding
    // differences grow - the strain (stretch) is the fairer quality measure there.
    double diff1 = -1.0, diff120 = -1.0, strainCpu = 0.0, strainGpu = 0.0;
    if (solvers.size() == 3) {
        SimParams p;
        p.nx = p.ny = 64;
        ClothState st;
        initScene(Scene::Flag, p, st);
        solvers[0]->reset(p, st);
        solvers[2]->reset(p, st);
        std::vector<glm::vec4> a, b;
        auto maxDiff = [&]() {
            solvers[0]->readPositions(a);
            solvers[2]->readPositions(b);
            double m = 0.0;
            for (size_t i = 0; i < a.size(); ++i)
                m = std::max(m, double(glm::length(glm::vec3(a[i]) - glm::vec3(b[i]))));
            return m;
        };
        float t = 0.0f;
        for (int i = 0; i < 120; ++i, t += p.frameDt) {   // 2 simulated seconds
            solvers[0]->stepFrame(p, t);
            solvers[2]->stepFrame(p, t);
            if (i == 0) diff1 = maxDiff();
        }
        diff120 = maxDiff();
        strainCpu = measureStrain(a, p);
        strainGpu = measureStrain(b, p);
        std::printf("Accuracy (64x64): max |CPU-GPU| after 1 frame = %.3g m, after 120 frames = %.3g m\n"
                    "                  mean strain after 120 frames: CPU %.3f%%, GPU %.3f%%\n",
                    diff1, diff120, strainCpu, strainGpu);
    }

    FILE* f = std::fopen(csvPath.c_str(), "w");
    if (!f) {
        std::fprintf(stderr, "cannot write %s\n", csvPath.c_str());
        return 1;
    }
    std::fprintf(f, "# renderer=%s\n# cpu_threads=%d\n", renderer ? renderer : "?", hw);
    std::fprintf(f, "# diff_1_frame_m=%.6g\n# diff_120_frames_m=%.6g\n# strain_cpu_pct=%.4f\n# strain_gpu_pct=%.4f\n",
                 diff1, diff120, strainCpu, strainGpu);
    std::fprintf(f, "solver,n,particles,ms_per_frame,sim_fps\n");
    for (auto& r : results)
        std::fprintf(f, "%s,%d,%d,%.4f,%.2f\n", r.solver.c_str(), r.n, r.n * r.n, r.ms, 1000.0 / r.ms);
    std::fclose(f);
    std::printf("Wrote %s\n", csvPath.c_str());
    return 0;
}
