// Shader.cpp - shader loading helpers.
#include "Shader.h"
#include <glm/gtc/type_ptr.hpp>
#include <cstdio>
#include <fstream>
#include <sstream>
#include <vector>

static std::string g_shaderDir = "shaders/";

void Shader::setShaderDir(const std::string& dir) {
    g_shaderDir = dir;
    if (!g_shaderDir.empty() && g_shaderDir.back() != '/' && g_shaderDir.back() != '\\')
        g_shaderDir += '/';
}

std::string Shader::readFile(const std::string& path) {
    std::ifstream f(path, std::ios::binary);
    if (!f) return {};
    std::stringstream ss;
    ss << f.rdbuf();
    return ss.str();
}

Shader::~Shader() {
    if (m_prog) glDeleteProgram(m_prog);
}

GLuint Shader::compile(GLenum type, const std::string& file) {
    std::string src = readFile(g_shaderDir + file);
    if (src.empty()) {
        std::fprintf(stderr, "[shader] cannot read %s%s\n", g_shaderDir.c_str(), file.c_str());
        return 0;
    }
    GLuint s = glCreateShader(type);
    const char* c = src.c_str();
    glShaderSource(s, 1, &c, nullptr);
    glCompileShader(s);
    GLint ok = 0;
    glGetShaderiv(s, GL_COMPILE_STATUS, &ok);
    if (!ok) {
        GLint n = 0;
        glGetShaderiv(s, GL_INFO_LOG_LENGTH, &n);
        std::vector<char> log(size_t(n) + 1);
        glGetShaderInfoLog(s, n, nullptr, log.data());
        std::fprintf(stderr, "[shader] %s failed to compile:\n%s\n", file.c_str(), log.data());
        glDeleteShader(s);
        return 0;
    }
    return s;
}

bool Shader::link(std::initializer_list<GLuint> shaders) {
    for (GLuint s : shaders)
        if (!s) return false;
    m_prog = glCreateProgram();
    for (GLuint s : shaders) glAttachShader(m_prog, s);
    glLinkProgram(m_prog);
    for (GLuint s : shaders) glDeleteShader(s);
    GLint ok = 0;
    glGetProgramiv(m_prog, GL_LINK_STATUS, &ok);
    if (!ok) {
        GLint n = 0;
        glGetProgramiv(m_prog, GL_INFO_LOG_LENGTH, &n);
        std::vector<char> log(size_t(n) + 1);
        glGetProgramInfoLog(m_prog, n, nullptr, log.data());
        std::fprintf(stderr, "[shader] link failed:\n%s\n", log.data());
        glDeleteProgram(m_prog);
        m_prog = 0;
        return false;
    }
    return true;
}

bool Shader::loadGraphics(const std::string& vs, const std::string& fs) {
    return link({compile(GL_VERTEX_SHADER, vs), compile(GL_FRAGMENT_SHADER, fs)});
}

bool Shader::loadCompute(const std::string& cs) {
    return link({compile(GL_COMPUTE_SHADER, cs)});
}

GLint Shader::loc(const char* name) {
    auto it = m_locs.find(name);
    if (it != m_locs.end()) return it->second;
    GLint l = glGetUniformLocation(m_prog, name);
    m_locs.emplace(name, l);
    return l;
}

void Shader::set(const char* n, int v)               { glUniform1i(loc(n), v); }
void Shader::set(const char* n, float v)             { glUniform1f(loc(n), v); }
void Shader::set(const char* n, const glm::vec2& v)  { glUniform2fv(loc(n), 1, glm::value_ptr(v)); }
void Shader::set(const char* n, const glm::ivec2& v) { glUniform2iv(loc(n), 1, glm::value_ptr(v)); }
void Shader::set(const char* n, const glm::vec3& v)  { glUniform3fv(loc(n), 1, glm::value_ptr(v)); }
void Shader::set(const char* n, const glm::vec4& v)  { glUniform4fv(loc(n), 1, glm::value_ptr(v)); }
void Shader::set(const char* n, const glm::mat4& v)  { glUniformMatrix4fv(loc(n), 1, GL_FALSE, glm::value_ptr(v)); }
