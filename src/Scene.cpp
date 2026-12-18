// Scene.cpp - initial cloth layouts for the three demo scenes.
#include "Params.h"
#include <cmath>

const char* sceneName(Scene s) {
    switch (s) {
        case Scene::Flag:    return "Flag in wind";
        case Scene::Curtain: return "Curtain + swinging ball";
        case Scene::Drape:   return "Cloth drop onto sphere";
    }
    return "?";
}

void initScene(Scene scene, SimParams& p, ClothState& s) {
    const int nx = p.nx, ny = p.ny;
    const float size = p.clothSize;
    s.pos.resize(size_t(nx) * ny);
    s.prev.resize(size_t(nx) * ny);

    for (int j = 0; j < ny; ++j) {
        for (int i = 0; i < nx; ++i) {
            float u = float(i) / float(nx - 1);    // 0..1 across
            float v = float(j) / float(ny - 1);    // 0..1 down
            glm::vec3 x;
            float invMass = 1.0f;
            switch (scene) {
                case Scene::Flag:      // vertical, hanging from a pole on the left edge
                    x = {-1.0f + u * size, 2.6f - v * size * 0.65f, 0.0f};
                    if (i == 0) invMass = 0.0f;
                    break;
                case Scene::Curtain:   // vertical, top row fixed to a rail
                    x = {-1.0f + u * size, 2.4f - v * size * 0.9f, 0.0f};
                    if (j == 0) invMass = 0.0f;
                    break;
                case Scene::Drape:     // horizontal sheet above the sphere, nothing pinned
                default:
                    // small tilt breaks perfect symmetry so folds look natural
                    x = {-1.0f + u * size, 2.0f + 0.05f * u, -1.0f + v * size};
                    break;
            }
            s.pos[size_t(j) * nx + i]  = glm::vec4(x, invMass);
            s.prev[size_t(j) * nx + i] = glm::vec4(x, invMass);
        }
    }

    // Rest distances = distances in the initial (undeformed) grid.
    p.spacing.x = glm::length(glm::vec3(s.pos[1]) - glm::vec3(s.pos[0]));
    p.spacing.y = glm::length(glm::vec3(s.pos[nx]) - glm::vec3(s.pos[0]));
    switch (scene) {
        case Scene::Flag:    p.windOn = true;  break;
        case Scene::Curtain: p.windOn = false; break;
        case Scene::Drape:   p.windOn = false; break;
    }
}

glm::vec4 sceneSphere(Scene scene, const SimParams& p, float t, const glm::vec3& off) {
    switch (scene) {
        case Scene::Flag:    // ball sits on the ground, out of the way
            return {1.2f + off.x, 0.35f + off.y, 1.2f + off.z, 0.35f};
        case Scene::Curtain: // pendulum-like ball swinging through the curtain
            return {0.0f + off.x, 1.3f + off.y, 1.1f * std::sin(t * 0.9f) + off.z, 0.4f};
        case Scene::Drape:
        default:
            return {0.0f + off.x, 0.8f + off.y, 0.0f + off.z, 0.6f};
    }
    (void)p;
}
