#include <glad/glad.h>
#include <GLFW/glfw3.h>

#include <iostream>

#include <glm/glm.hpp>
#include <glm/gtc/matrix_transform.hpp>

#include "OrbitCamera.hpp"
#include "ShaderProgram.hpp"

namespace {
constexpr int kInitialWidth = 1280;
constexpr int kInitialHeight = 720;

int gFramebufferWidth = kInitialWidth;
int gFramebufferHeight = kInitialHeight;
OrbitCamera* gCameraPtr = nullptr;

void FramebufferSizeCallback(GLFWwindow*, int width, int height) {
    if (width == 0 || height == 0) {
        return;
    }
    gFramebufferWidth = width;
    gFramebufferHeight = height;
    glViewport(0, 0, width, height);
    if (gCameraPtr) {
        gCameraPtr->updateAspect(static_cast<float>(width) / static_cast<float>(height));
    }
}

bool initGlfw(GLFWwindow*& window) {
    if (!glfwInit()) {
        std::cerr << "Failed to initialize GLFW" << std::endl;
        return false;
    }

    glfwWindowHint(GLFW_CONTEXT_VERSION_MAJOR, 4);
    glfwWindowHint(GLFW_CONTEXT_VERSION_MINOR, 1);
    glfwWindowHint(GLFW_OPENGL_PROFILE, GLFW_OPENGL_CORE_PROFILE);

    window = glfwCreateWindow(kInitialWidth, kInitialHeight, "Interstellar Black Hole", nullptr, nullptr);
    if (!window) {
        std::cerr << "Failed to create GLFW window" << std::endl;
        glfwTerminate();
        return false;
    }

    glfwMakeContextCurrent(window);
    glfwSwapInterval(1);
    return true;
}

glm::mat3 computeCameraBasis(const glm::vec3& forward) {
    const glm::vec3 upReference(0.0f, 1.0f, 0.0f);
    glm::vec3 right = glm::normalize(glm::cross(forward, upReference));
    if (glm::length(right) < 1e-4f) {
        right = glm::vec3(1.0f, 0.0f, 0.0f);
    }
    glm::vec3 up = glm::normalize(glm::cross(right, forward));
    return glm::mat3(right, up, forward);
}
}  // namespace

int main() {
    GLFWwindow* window = nullptr;
    if (!initGlfw(window)) {
        return -1;
    }

    if (!gladLoadGLLoader(reinterpret_cast<GLADloadproc>(glfwGetProcAddress))) {
        std::cerr << "Failed to initialize GLAD" << std::endl;
        glfwTerminate();
        return -1;
    }

    glDisable(GL_DEPTH_TEST);

    OrbitCamera camera(25.0f);
    gCameraPtr = &camera;
    camera.attach(window);
    camera.setDistanceBounds(6.0f, 80.0f);
    camera.setPerspective(50.0f, 0.1f, 400.0f);
    camera.updateAspect(static_cast<float>(kInitialWidth) / static_cast<float>(kInitialHeight));
    glfwSetFramebufferSizeCallback(window, FramebufferSizeCallback);

    ShaderProgram bhProgram;
    if (!bhProgram.loadFromFiles("shaders/quad.vert", "shaders/blackhole.frag")) {
        std::cerr << "Failed to compile shaders" << std::endl;
        glfwTerminate();
        return -1;
    }

    GLuint quadVAO = 0;
    glGenVertexArrays(1, &quadVAO);

    struct RenderParams {
        float mass = 1.0f;
        float diskInner = 6.0f;
        float diskOuter = 30.0f;
        float temp0 = 11000.0f;
        float exposure = 1.35f;
        int maxSteps = 700;
        int maxHits = 3;
        float stepScale = 0.3f;
    } params;

    while (!glfwWindowShouldClose(window)) {
        const float currentTime = static_cast<float>(glfwGetTime());
        glClearColor(0.0f, 0.0f, 0.0f, 1.0f);
        glClear(GL_COLOR_BUFFER_BIT);

        const glm::vec3 camPos = camera.position();
        const glm::vec3 forward = camera.forward();
        const glm::mat3 camBasis = computeCameraBasis(forward);

        bhProgram.use();
        bhProgram.setVec2("resolution", glm::vec2(static_cast<float>(gFramebufferWidth), static_cast<float>(gFramebufferHeight)));
        bhProgram.setVec3("camPos", camPos);
        bhProgram.setMat3("camBasis", camBasis);
        bhProgram.setFloat("fovY", 50.0f);
        bhProgram.setFloat("mass", params.mass);
        bhProgram.setFloat("diskInner", params.diskInner);
        bhProgram.setFloat("diskOuter", params.diskOuter);
        bhProgram.setFloat("temp0", params.temp0);
        bhProgram.setFloat("exposure", params.exposure);
        bhProgram.setFloat("time", currentTime * 0.25f);
        bhProgram.setInt("maxSteps", params.maxSteps);
        bhProgram.setInt("maxHits", params.maxHits);
        bhProgram.setFloat("stepScale", params.stepScale);

        glBindVertexArray(quadVAO);
        glDrawArrays(GL_TRIANGLES, 0, 6);

        glfwSwapBuffers(window);
        glfwPollEvents();
    }

    glDeleteVertexArrays(1, &quadVAO);
    glfwTerminate();
    return 0;
}
