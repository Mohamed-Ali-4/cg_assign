// Renderer.h - draws the cloth, the collision sphere, props, floor and planar shadows.
#pragma once
#include "Camera.h"
#include "ClothSolver.h"
#include "Shader.h"

struct Mesh {
    GLuint vao = 0, vbo = 0, ebo = 0;
    GLsizei count = 0;
};

class Renderer {
public:
    bool init();
    void shutdown();
    // Rebuild the cloth index/UV buffers when the grid resolution changes
    void setGrid(int nx, int ny);
    void draw(const Camera& cam, float aspect, const ClothSolver& solver, const SimParams& p,
              Scene scene, bool wireframe);

private:
    void drawScene(const glm::mat4& viewProj, const glm::vec3& camPos, const ClothSolver& solver,
                   const SimParams& p, Scene scene, bool wireframe, const glm::mat4& shadowMat,
                   bool shadowPass);
    Shader m_cloth, m_mesh, m_floor;
    Mesh m_sphere, m_cylinder, m_floorQuad;
    GLuint m_clothVao = 0, m_clothEbo = 0, m_clothUv = 0;
    GLsizei m_clothIndexCount = 0;
    glm::vec3 m_lightDir = glm::normalize(glm::vec3(0.5f, 1.0f, 0.35f));
};
