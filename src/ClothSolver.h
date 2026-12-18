// ClothSolver.h - common interface for the CPU and GPU cloth solvers.
//
// Both solvers run the *same* algorithm so their timings can be compared fairly:
//   for each sub-step:
//     1. integrate  : Verlet integration with gravity, wind and damping
//     2. constrain  : `iterations` Jacobi passes over 12 distance constraints per particle
//                     (4 structural, 4 shear, 4 bend), each followed by collision projection
//   after all sub-steps: recompute per-vertex normals (used for wind and lighting)
#pragma once
#include "Params.h"
#include <glad/gl.h>

class ClothSolver {
public:
    virtual ~ClothSolver() = default;
    virtual void reset(const SimParams& p, const ClothState& init) = 0;
    // Advance one rendered frame (p.substeps sub-steps). t = simulated time at frame start.
    virtual void stepFrame(const SimParams& p, float t) = 0;
    // GL buffers (vec4 per particle) that the renderer draws from
    virtual GLuint positionBuffer() const = 0;
    virtual GLuint normalBuffer() const = 0;
    // Read positions back to the CPU (used for strain measurements)
    virtual void readPositions(std::vector<glm::vec4>& out) = 0;
    // Pure simulation time of the last frame in milliseconds
    virtual double lastSimMs() const = 0;
    // Extra time spent uploading results to the GPU (CPU solver only)
    virtual double lastUploadMs() const { return 0.0; }
    virtual const char* name() const = 0;
    // Unpin every particle (lets the flag / curtain fall)
    virtual void releasePins() = 0;
};

// Average stretch of structural springs in percent (0 = perfect, measures solver quality)
double measureStrain(const std::vector<glm::vec4>& pos, const SimParams& p);
