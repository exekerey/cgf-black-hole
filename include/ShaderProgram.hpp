#pragma once

#include <string>

#include <glad/glad.h>
#include <glm/glm.hpp>

class ShaderProgram {
public:
    ShaderProgram() = default;
    ~ShaderProgram();

    bool loadFromFiles(const std::string& vertexPath, const std::string& fragmentPath);
    void use() const;

    GLuint id() const { return mProgram; }
    void setMat4(const std::string& name, const glm::mat4& value) const;
    void setMat3(const std::string& name, const glm::mat3& value) const;
    void setVec3(const std::string& name, const glm::vec3& value) const;
    void setVec2(const std::string& name, const glm::vec2& value) const;
    void setVec4(const std::string& name, const glm::vec4& value) const;
    void setFloat(const std::string& name, float value) const;
    void setInt(const std::string& name, int value) const;

private:
    std::string loadFileWithFallback(const std::string& path) const;
    GLuint mProgram{0};
    void destroy();
};
