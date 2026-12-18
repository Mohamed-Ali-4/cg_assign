// Shader.h - loads, compiles and links GLSL programs (graphics or compute).
#pragma once
#include <glad/gl.h>
#include <glm/glm.hpp>
#include <string>
#include <unordered_map>

class Shader {
public:
    Shader() = default;
    ~Shader();
    Shader(const Shader&) = delete;
    Shader& operator=(const Shader&) = delete;

    // Paths are relative to the shader directory (see setShaderDir)
    bool loadGraphics(const std::string& vertFile, const std::string& fragFile);
    bool loadCompute(const std::string& compFile);
    void use() const { glUseProgram(m_prog); }
    GLuint id() const { return m_prog; }

    void set(const char* name, int v);
    void set(const char* name, float v);
    void set(const char* name, const glm::vec2& v);
    void set(const char* name, const glm::ivec2& v);
    void set(const char* name, const glm::vec3& v);
    void set(const char* name, const glm::vec4& v);
    void set(const char* name, const glm::mat4& v);

    static void setShaderDir(const std::string& dir);
    static std::string readFile(const std::string& path);

private:
    GLint loc(const char* name);
    static GLuint compile(GLenum type, const std::string& file);
    bool link(std::initializer_list<GLuint> shaders);
    GLuint m_prog = 0;
    std::unordered_map<std::string, GLint> m_locs;
};
