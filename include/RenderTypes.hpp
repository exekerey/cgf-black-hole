#pragma once

#include <array>

#include <glad/glad.h>
#include <GLFW/glfw3.h>

#include <glm/glm.hpp>

#include "OrbitCamera.hpp"
#include "Overlay.hpp"

struct DeflectionLUT {
    GLuint texture = 0;
    float minB = 5.2f;
    float maxB = 32.0f;
    int size = 1536;
};

enum class RenderMode { Classic = 0, Lensing = 1 };
enum class LensingQuality { Fast = 0, Accurate = 1 };
enum class AAMode { None = 0, MSAA2 = 1, MSAA4 = 2, SSAA2 = 3 };

struct RenderParams {
    float mass = 1.0f;
    float diskInner = 6.0f;
    float diskOuter = 30.0f;
    float temp0 = 11000.0f;
    float exposure = 1.35f;
    int maxSteps = 700;
    int maxHits = 3;
    float stepScale = 0.3f;
};

struct LensingParams {
    float mass = 1.0f;
    float diskInner = 6.0f;
    float diskOuter = 35.0f;
    float diskThickness = 0.05f;
    float diskTemperature = 0.6f;
    float exposure = 1.8f;
    float backgroundBoost = 1.1f;
    float turbulence = 0.6f;
    bool enableDisk = true;
    bool enableBackground = true;
    LensingQuality quality = LensingQuality::Accurate;
};

struct LensingResources {
    GLuint envTex = 0;
    GLuint planckTex = 0;
    DeflectionLUT deflect{};
};

struct RenderSurface {
    GLuint fbo = 0;
    GLuint color = 0;
    GLuint depth = 0;
    int width = 0;
    int height = 0;
    int samples = 1;
    bool multisample = false;
};

struct AaState {
    RenderSurface resolve;
    RenderSurface msaa;
    int targetWidth = 0;
    int targetHeight = 0;
    float superScale = 1.0f;
    int samples = 1;
};

struct KeyLatch {
    std::array<bool, GLFW_KEY_LAST + 1> pressed{};

    bool trigger(GLFWwindow* window, int key) {
        int state = glfwGetKey(window, key);
        bool down = state == GLFW_PRESS;
        bool fired = down && !pressed[key];
        pressed[key] = down;
        return fired;
    }
};

struct AppState {
    OrbitCamera camera{25.0f};
    RenderMode renderMode = RenderMode::Classic;
    RenderParams classic{};
    LensingParams lens{};
    LensingResources resources{};
    KeyLatch latch{};
    AaState aa{};
    AAMode aaMode = AAMode::None;
    MenuState menu;
    bool overlayReady = false;
    float lensTime = 0.0f;
    float timeScale = 1.0f;
    bool starfieldEnabled = true;
    float fps = 0.0f;
};

int aaModeToIndex(AAMode mode);
const char* aaModeLabel(AAMode mode);
AAMode aaIndexToMode(int index);
int speedIndexFromScale(float scale);
float speedScaleFromIndex(int index);
