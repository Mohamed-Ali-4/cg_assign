// Params.h - simulation parameters and scene set-up shared by the CPU and GPU solvers.
#pragma once
#include <glm/glm.hpp>
#include <vector>
#include <string>

enum class Scene { Flag = 1, Curtain = 2, Drape = 3 };

struct SimParams {
    int   nx = 128, ny = 128;          // particles along each side of the cloth grid
    float clothSize = 2.0f;            // edge length of the cloth (metres)
    int   substeps = 10;               // physics sub-steps per rendered frame
    int   iterations = 4;              // Jacobi constraint iterations per sub-step (even number)
    float frameDt = 1.0f / 60.0f;      // fixed simulated time per rendered frame
    glm::vec3 gravity = {0.0f, -9.81f, 0.0f};
    float damping = 0.01f;             // Verlet velocity damping per sub-step
    // Wind
    bool  windOn = true;
    glm::vec3 windDir = {1.0f, 0.0f, 0.5f};
    float windSpeed = 12.0f;           // m/s
    float windK = 2.0f;                // aerodynamic coefficient
    // Spring (distance-constraint) stiffness: structural, shear, bend  (0..1)
    glm::vec3 stiffness = {1.0f, 0.8f, 0.25f};
    float relax = 0.25f;               // Jacobi under-relaxation factor
    // Collision
    glm::vec4 sphere = {0.0f, 0.8f, 0.0f, 0.6f};   // centre xyz, radius w
    float floorY = 0.0f;
    float thickness = 0.015f;          // collision offset so cloth does not z-fight
    float friction = 0.3f;             // 0 = ice, 1 = fully sticky
    // derived (filled by initScene)
    glm::vec2 spacing = {0.0f, 0.0f};  // rest distance between neighbours along x (i) and y (j)
};

// One particle: xyz = position, w = inverse mass (0 = pinned / fixed in place)
struct ClothState {
    std::vector<glm::vec4> pos;
    std::vector<glm::vec4> prev;
};

// Fill `state` with the starting layout of a scene and set scene-specific parameters.
void initScene(Scene scene, SimParams& p, ClothState& state);

// Animated sphere position for a scene at simulated time t (plus user offset).
glm::vec4 sceneSphere(Scene scene, const SimParams& p, float t, const glm::vec3& userOffset);

const char* sceneName(Scene s);
