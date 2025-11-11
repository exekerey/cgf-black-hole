#include "ShaderProgram.hpp"

#include <filesystem>
#include <fstream>
#include <iostream>
#include <sstream>
#include <vector>

namespace {
bool compileShader(GLuint shader, const std::string& source) {
    const char* src = source.c_str();
    glShaderSource(shader, 1, &src, nullptr);
    glCompileShader(shader);
    GLint status = 0;
    glGetShaderiv(shader, GL_COMPILE_STATUS, &status);
    if (status == GL_FALSE) {
        GLint logLength = 0;
        glGetShaderiv(shader, GL_INFO_LOG_LENGTH, &logLength);
        std::vector<char> buffer(static_cast<size_t>(logLength));
        glGetShaderInfoLog(shader, logLength, nullptr, buffer.data());
        std::cerr << "Shader compile error: " << buffer.data() << std::endl;
        return false;
    }
    return true;
}

bool linkProgram(GLuint program) {
    glLinkProgram(program);
    GLint status = 0;
    glGetProgramiv(program, GL_LINK_STATUS, &status);
    if (status == GL_FALSE) {
        GLint logLength = 0;
        glGetProgramiv(program, GL_INFO_LOG_LENGTH, &logLength);
        std::vector<char> buffer(static_cast<size_t>(logLength));
        glGetProgramInfoLog(program, logLength, nullptr, buffer.data());
        std::cerr << "Program link error: " << buffer.data() << std::endl;
        return false;
    }
    return true;
}
}  // namespace

ShaderProgram::~ShaderProgram() {
    destroy();
}

void ShaderProgram::destroy() {
    if (mProgram != 0) {
        glDeleteProgram(mProgram);
        mProgram = 0;
    }
}

bool ShaderProgram::loadFromFiles(const std::string& vertexPath, const std::string& fragmentPath) {
    destroy();

    const std::string vertexSource = loadFileWithFallback(vertexPath);
    const std::string fragmentSource = loadFileWithFallback(fragmentPath);
    if (vertexSource.empty() || fragmentSource.empty()) {
        std::cerr << "Failed to load shader source from " << vertexPath << " or " << fragmentPath << std::endl;
        return false;
    }

    GLuint vertexShader = glCreateShader(GL_VERTEX_SHADER);
    if (!compileShader(vertexShader, vertexSource)) {
        glDeleteShader(vertexShader);
        return false;
    }

    GLuint fragmentShader = glCreateShader(GL_FRAGMENT_SHADER);
    if (!compileShader(fragmentShader, fragmentSource)) {
        glDeleteShader(vertexShader);
        glDeleteShader(fragmentShader);
        return false;
    }

    mProgram = glCreateProgram();
    glAttachShader(mProgram, vertexShader);
    glAttachShader(mProgram, fragmentShader);
    const bool linked = linkProgram(mProgram);
    glDeleteShader(vertexShader);
    glDeleteShader(fragmentShader);
    if (!linked) {
        destroy();
        return false;
    }
    return true;
}

void ShaderProgram::use() const {
    glUseProgram(mProgram);
}

void ShaderProgram::setMat4(const std::string& name, const glm::mat4& value) const {
    const GLint location = glGetUniformLocation(mProgram, name.c_str());
    glUniformMatrix4fv(location, 1, GL_FALSE, &value[0][0]);
}

void ShaderProgram::setMat3(const std::string& name, const glm::mat3& value) const {
    const GLint location = glGetUniformLocation(mProgram, name.c_str());
    glUniformMatrix3fv(location, 1, GL_FALSE, &value[0][0]);
}

void ShaderProgram::setVec3(const std::string& name, const glm::vec3& value) const {
    const GLint location = glGetUniformLocation(mProgram, name.c_str());
    glUniform3fv(location, 1, &value[0]);
}

void ShaderProgram::setVec2(const std::string& name, const glm::vec2& value) const {
    const GLint location = glGetUniformLocation(mProgram, name.c_str());
    glUniform2fv(location, 1, &value[0]);
}

void ShaderProgram::setVec4(const std::string& name, const glm::vec4& value) const {
    const GLint location = glGetUniformLocation(mProgram, name.c_str());
    glUniform4fv(location, 1, &value[0]);
}

void ShaderProgram::setFloat(const std::string& name, float value) const {
    const GLint location = glGetUniformLocation(mProgram, name.c_str());
    glUniform1f(location, value);
}

void ShaderProgram::setInt(const std::string& name, int value) const {
    const GLint location = glGetUniformLocation(mProgram, name.c_str());
    glUniform1i(location, value);
}

std::string ShaderProgram::loadFileWithFallback(const std::string& path) const {
    namespace fs = std::filesystem;
    const fs::path requested(path);
    std::ifstream file(path);
    if (!file.is_open()) {
        // Try relative to the executable (build directory) so ".." points to project root.
        const fs::path fallback = fs::path("..") / requested;
        file = std::ifstream(fallback);
        if (!file.is_open()) {
            return {};
        }
    }
    std::stringstream buffer;
    buffer << file.rdbuf();
    return buffer.str();
}
