// Camera.h - orbit camera controlled with the mouse (drag to rotate, scroll to zoom).
#pragma once
#include <glm/glm.hpp>
#include <glm/gtc/matrix_transform.hpp>
#include <cmath>

struct Camera {
    glm::vec3 target = {0.0f, 1.2f, 0.0f};
    float yaw = 0.6f;      // radians around the y axis
    float pitch = 0.25f;   // radians above the horizon
    float distance = 5.5f;
    float fovDeg = 45.0f;

    glm::vec3 position() const {
        return target + distance * glm::vec3(std::cos(pitch) * std::sin(yaw), std::sin(pitch),
                                             std::cos(pitch) * std::cos(yaw));
    }
    glm::mat4 view() const { return glm::lookAt(position(), target, glm::vec3(0, 1, 0)); }
    glm::mat4 proj(float aspect) const {
        return glm::perspective(glm::radians(fovDeg), aspect, 0.05f, 100.0f);
    }
    void rotate(float dx, float dy) {
        yaw -= dx * 0.005f;
        pitch = glm::clamp(pitch + dy * 0.005f, -0.1f, 1.45f);
    }
    void zoom(float s) { distance = glm::clamp(distance * std::pow(0.9f, s), 1.5f, 20.0f); }
};
