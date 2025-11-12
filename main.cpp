#include <glad/glad.h>
#include <GLFW/glfw3.h>

#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <cctype>
#include <cstdio>
#include <iostream>
#include <iomanip>
#include <limits>
#include <random>
#include <sstream>
#include <stdexcept>
#include <vector>

#include <glm/glm.hpp>
#include <glm/gtc/constants.hpp>
#include <glm/gtc/matrix_transform.hpp>

#include "OrbitCamera.hpp"
#include "Overlay.hpp"
#include "ShaderProgram.hpp"

namespace {

constexpr int kRenderWidth = 1920;
constexpr int kRenderHeight = 1080;
constexpr float kCameraFovDeg = 50.0f;

int gFramebufferWidth = kRenderWidth;
int gFramebufferHeight = kRenderHeight;

struct DeflectionLUT {
    GLuint texture = 0;
    float minB = 5.2f;
    float maxB = 32.0f;
    int size = 1536;
};

enum class RenderMode { Classic = 0, Lensing = 1 };
enum class LensingQuality { Fast = 0, Accurate = 1 };
enum class AAMode { None = 0, MSAA2 = 1, MSAA4 = 2, SSAA2 = 3 };

constexpr float kSpeedPresets[] = {0.25f, 0.5f, 1.0f, 2.0f};

int aaModeToIndex(AAMode mode) {
    switch (mode) {
        case AAMode::None: return 0;
        case AAMode::MSAA2: return 1;
        case AAMode::MSAA4: return 2;
        case AAMode::SSAA2: return 3;
        default: return 0;
    }
}

const char* aaModeLabel(AAMode mode) {
    switch (mode) {
        case AAMode::None: return "AA Off";
        case AAMode::MSAA2: return "MSAA 2x";
        case AAMode::MSAA4: return "MSAA 4x";
        case AAMode::SSAA2: return "SSAA 2x";
        default: return "AA";
    }
}

AAMode aaIndexToMode(int index) {
    switch (index) {
        case 0: return AAMode::None;
        case 1: return AAMode::MSAA2;
        case 2: return AAMode::MSAA4;
        case 3: return AAMode::SSAA2;
        default: return AAMode::None;
    }
}

int speedIndexFromScale(float scale) {
    int best = 2;
    float bestDiff = std::numeric_limits<float>::max();
    for (int i = 0; i < 4; ++i) {
        float diff = std::fabs(scale - kSpeedPresets[i]);
        if (diff < bestDiff) {
            bestDiff = diff;
            best = i;
        }
    }
    return best;
}

float speedScaleFromIndex(int index) {
    index = std::clamp(index, 0, 3);
    return kSpeedPresets[index];
}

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

struct RenderParams {
    float mass = 1.0f;
    float diskInner = 6.0f;
    float diskOuter = 30.0f;
    float diskThickness = 0.55f;   // Vertical thickness of cloud volume
    float temp0 = 11000.0f;
    float exposure = 1.35f;
    int maxSteps = 700;
    int maxHits = 3;
    float stepScale = 0.3f;
    float noiseScale = 0.7f;       // Slightly calmer wisps
    float layerDepth = 1.6f;       // Depth of wispy layers
    float lensStrength = 0.4f;     // Gravitational distortion
    float spinSpeed = 0.15f;       // Rotation speed
    float cloudSharpness = 2.2f;   // Sharper turbulent edges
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
    int targetWidth = kRenderWidth;
    int targetHeight = kRenderHeight;
    float superScale = 1.0f;
    int samples = 1;
};

struct AppState {
    OrbitCamera camera{25.0f};
    RenderMode renderMode = RenderMode::Classic;  // Start in Classic mode (shows disk)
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

AppState gApp{};
GLFWwindow* gWindow = nullptr;

void rebuildMenuIfVisible() {
    if (!gApp.overlayReady || !gApp.menu.visible) {
        return;
    }
    buildControlMenu(gApp.menu,
                     gApp.menu.anchorX,
                     gApp.menu.anchorY,
                     aaModeToIndex(gApp.aaMode),
                     gApp.starfieldEnabled,
                     speedIndexFromScale(gApp.timeScale),
                     gFramebufferWidth,
                     gFramebufferHeight);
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

glm::vec3 randomStarColor(float seed) {
    (void)seed;
    return glm::vec3(1.0f);
}

GLuint createStarfieldTexture() {
    const int width = 4096;
    const int height = 2048;
    std::vector<glm::vec3> pixels(width * height, glm::vec3(0.0f));
    std::mt19937 rng(4242);
    std::uniform_real_distribution<float> rand01(0.0f, 1.0f);
    for (int y = 0; y < height; ++y) {
        for (int x = 0; x < width; ++x) {
            float faintGlow = std::pow(rand01(rng), 14.0f) * 0.0006f;
            glm::vec3 color = randomStarColor(rand01(rng));
            pixels[y * width + x] = color * faintGlow;
        }
    }

    auto wrapX = [&](int x) {
        int wrapped = x % width;
        if (wrapped < 0) {
            wrapped += width;
        }
        return wrapped;
    };

    auto splatStar = [&](float cx, float cy, float radius, float intensity, const glm::vec3& color) {
        int minY = std::max(0, static_cast<int>(std::floor(cy - radius - 2.0f)));
        int maxY = std::min(height - 1, static_cast<int>(std::ceil(cy + radius + 2.0f)));
        int minX = static_cast<int>(std::floor(cx - radius - 2.0f));
        int maxX = static_cast<int>(std::ceil(cx + radius + 2.0f));
        for (int y = minY; y <= maxY; ++y) {
            float pyCenter = static_cast<float>(y) + 0.5f;
            float dy = pyCenter - cy;
            for (int x = minX; x <= maxX; ++x) {
                int wrappedX = wrapX(x);
                float pxCenter = static_cast<float>(wrappedX) + 0.5f;
                float dx = pxCenter - cx;
                if (dx > static_cast<float>(width) * 0.5f) {
                    dx -= static_cast<float>(width);
                } else if (dx < -static_cast<float>(width) * 0.5f) {
                    dx += static_cast<float>(width);
                }
                float dist = std::sqrt(dx * dx + dy * dy);
                if (dist > radius) {
                    continue;
                }
                float normalized = dist / std::max(radius, 1e-4f);
                float core = std::exp(-normalized * normalized * 6.0f);
                float outer = std::max(0.0f, 1.0f - normalized);
                float falloff = 0.85f * core + 0.15f * outer * outer;
                pixels[y * width + wrappedX] += color * (intensity * falloff);
            }
        }
    };

    const int starCount = (width * height) / 32;
    for (int i = 0; i < starCount; ++i) {
        float cx = rand01(rng) * static_cast<float>(width);
        float cy = rand01(rng) * static_cast<float>(height);
        bool bright = rand01(rng) < 0.08f;
        float baseRadius = bright ? glm::mix(0.45f, 0.95f, rand01(rng))
                                  : glm::mix(0.2f, 0.6f, rand01(rng));
        float radius = std::min(baseRadius, 0.95f);
        float baseIntensity = bright ? glm::mix(0.08f, 0.24f, rand01(rng))
                                     : glm::mix(0.015f, 0.08f, rand01(rng));
        float flicker = 0.8f + 0.4f * rand01(rng);
        float intensity = baseIntensity * flicker;
        glm::vec3 color = randomStarColor(rand01(rng));
        splatStar(cx, cy, radius, intensity, color);
    }

    GLuint tex = 0;
    glGenTextures(1, &tex);
    glBindTexture(GL_TEXTURE_2D, tex);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGB16F, width, height, 0, GL_RGB, GL_FLOAT, pixels.data());
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR_MIPMAP_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_REPEAT);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    glGenerateMipmap(GL_TEXTURE_2D);
    return tex;
}

glm::vec3 blackbodyApprox(float kelvin) {
    float t = kelvin / 1000.0f;
    glm::vec3 rgb(0.0f);
    if (t <= 66.0f) {
        rgb.r = 1.0f;
        rgb.g = std::clamp(0.390081578769f * std::log(t) - 0.631841443784f, 0.0f, 1.0f);
    } else {
        rgb.r = std::clamp(1.29293618606f * std::pow(t - 60.0f, -0.1332047592f), 0.0f, 1.0f);
        rgb.g = std::clamp(1.12989086089f * std::pow(t - 60.0f, -0.0755148492f), 0.0f, 1.0f);
    }
    if (t >= 66.0f) {
        rgb.b = 1.0f;
    } else if (t <= 19.0f) {
        rgb.b = 0.0f;
    } else {
        rgb.b = std::clamp(0.54320678911f * std::log(t - 10.0f) - 1.19625408914f, 0.0f, 1.0f);
    }
    return glm::pow(glm::max(rgb, glm::vec3(0.0f)), glm::vec3(2.2f));
}

GLuint createPlanckLUT() {
    const int width = 256;
    const int height = 32;
    std::vector<glm::vec4> data(width * height, glm::vec4(0.0f));
    for (int x = 0; x < width; ++x) {
        float tNorm = static_cast<float>(x) / static_cast<float>(width - 1);
        float temperature = glm::mix(3000.0f, 18000.0f, tNorm);
        glm::vec3 color = blackbodyApprox(temperature);
        for (int y = 0; y < height; ++y) {
            data[y * width + x] = glm::vec4(color, tNorm);
        }
    }

    GLuint tex = 0;
    glGenTextures(1, &tex);
    glBindTexture(GL_TEXTURE_2D, tex);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA16F, width, height, 0, GL_RGBA, GL_FLOAT, data.data());
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    return tex;
}

double closestApproach(double b) {
    double r = std::max(5.5, b);
    for (int i = 0; i < 32; ++i) {
        double f = r * r * r - b * b * r + 2.0 * b * b;
        double df = 3.0 * r * r - b * b;
        if (std::abs(df) < 1e-6) {
            break;
        }
        double delta = f / df;
        r -= delta;
        if (std::abs(delta) < 1e-6) {
            break;
        }
        r = std::max(r, 2.0001);
    }
    return std::max(r, 2.0001);
}

double integrand(double r, double b) {
    double term = 1.0 - (b * b * (r - 2.0)) / (r * r * r);
    term = std::max(term, 1e-10);
    return b / (r * r * std::sqrt(term));
}

double integrateDeflection(double b) {
    const double r0 = closestApproach(b) + 1e-3;
    const double rMax = 2000.0;
    const int steps = 4096;
    const double h = (rMax - r0) / static_cast<double>(steps);
    double sum = integrand(r0, b) + integrand(rMax, b);
    for (int i = 1; i < steps; ++i) {
        double r = r0 + h * static_cast<double>(i);
        sum += (i % 2 == 0 ? 2.0 : 4.0) * integrand(r, b);
    }
    double integral = (h / 3.0) * sum;
    double deflection = 2.0 * integral - glm::pi<double>();
    return std::max(deflection, 0.0);
}

DeflectionLUT createDeflectionLUT() {
    DeflectionLUT lut{};
    const int size = lut.size;
    std::vector<float> values(size, 0.0f);
    for (int i = 0; i < size; ++i) {
        double t = static_cast<double>(i) / static_cast<double>(size - 1);
        double impact = lut.minB + (lut.maxB - lut.minB) * t;
        values[i] = static_cast<float>(integrateDeflection(impact));
    }
    glGenTextures(1, &lut.texture);
    glBindTexture(GL_TEXTURE_1D, lut.texture);
    glTexImage1D(GL_TEXTURE_1D, 0, GL_R16F, size, 0, GL_RED, GL_FLOAT, values.data());
    glTexParameteri(GL_TEXTURE_1D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_1D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_1D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    return lut;
}

void destroyLensingResources(LensingResources& res) {
    if (res.envTex) {
        glDeleteTextures(1, &res.envTex);
        res.envTex = 0;
    }
    if (res.planckTex) {
        glDeleteTextures(1, &res.planckTex);
        res.planckTex = 0;
    }
    if (res.deflect.texture) {
        glDeleteTextures(1, &res.deflect.texture);
        res.deflect.texture = 0;
    }
}

void destroySurface(RenderSurface& surf) {
    if (surf.depth) {
        glDeleteRenderbuffers(1, &surf.depth);
        surf.depth = 0;
    }
    if (surf.color) {
        if (surf.multisample) {
            glDeleteTextures(1, &surf.color);
        } else {
            glDeleteTextures(1, &surf.color);
        }
        surf.color = 0;
    }
    if (surf.fbo) {
        glDeleteFramebuffers(1, &surf.fbo);
        surf.fbo = 0;
    }
    surf.width = surf.height = 0;
    surf.samples = 1;
    surf.multisample = false;
}

bool createSurface(RenderSurface& surf, int width, int height, int samples, bool multisample) {
    destroySurface(surf);
    surf.multisample = multisample;
    surf.samples = samples;
    surf.width = width;
    surf.height = height;

    glGenFramebuffers(1, &surf.fbo);
    glBindFramebuffer(GL_FRAMEBUFFER, surf.fbo);

    if (multisample) {
        glGenTextures(1, &surf.color);
        glBindTexture(GL_TEXTURE_2D_MULTISAMPLE, surf.color);
        glTexImage2DMultisample(GL_TEXTURE_2D_MULTISAMPLE, samples, GL_RGBA16F, width, height, GL_TRUE);
        glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D_MULTISAMPLE, surf.color, 0);

        glGenRenderbuffers(1, &surf.depth);
        glBindRenderbuffer(GL_RENDERBUFFER, surf.depth);
        glRenderbufferStorageMultisample(GL_RENDERBUFFER, samples, GL_DEPTH_COMPONENT24, width, height);
    } else {
        glGenTextures(1, &surf.color);
        glBindTexture(GL_TEXTURE_2D, surf.color);
        glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA16F, width, height, 0, GL_RGBA, GL_FLOAT, nullptr);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
        glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, surf.color, 0);

        glGenRenderbuffers(1, &surf.depth);
        glBindRenderbuffer(GL_RENDERBUFFER, surf.depth);
        glRenderbufferStorage(GL_RENDERBUFFER, GL_DEPTH_COMPONENT24, width, height);
    }
    glFramebufferRenderbuffer(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, GL_RENDERBUFFER, surf.depth);
    bool complete = (glCheckFramebufferStatus(GL_FRAMEBUFFER) == GL_FRAMEBUFFER_COMPLETE);
    glBindFramebuffer(GL_FRAMEBUFFER, 0);
    if (!complete) {
        destroySurface(surf);
    }
    return complete;
}

bool configureAaSurfaces(AaState& state, AAMode mode) {
    float superScale = 1.0f;
    int samples = 1;
    bool useMsaa = false;
    switch (mode) {
        case AAMode::MSAA2:
            samples = 2;
            useMsaa = true;
            break;
        case AAMode::MSAA4:
            samples = 4;
            useMsaa = true;
            break;
        case AAMode::SSAA2:
            superScale = 2.0f;
            break;
        case AAMode::None:
        default:
            break;
    }

    state.superScale = superScale;
    state.samples = samples;
    state.targetWidth = static_cast<int>(kRenderWidth * superScale);
    state.targetHeight = static_cast<int>(kRenderHeight * superScale);

    if (!createSurface(state.resolve, state.targetWidth, state.targetHeight, 1, false)) {
        std::cerr << "Failed to allocate resolve surface" << std::endl;
        return false;
    }

    if (useMsaa) {
        if (!createSurface(state.msaa, state.targetWidth, state.targetHeight, samples, true)) {
            std::cerr << "Failed to allocate MSAA surface" << std::endl;
            return false;
        }
    } else {
        destroySurface(state.msaa);
    }
    return true;
}

void framebufferSizeCallback(GLFWwindow*, int width, int height) {
    gFramebufferWidth = std::max(1, width);
    gFramebufferHeight = std::max(1, height);
    glViewport(0, 0, gFramebufferWidth, gFramebufferHeight);
    gApp.camera.updateAspect(static_cast<float>(gFramebufferWidth) / static_cast<float>(gFramebufferHeight));
}

void setAaMode(AAMode mode) {
    if (mode == gApp.aaMode) {
        return;
    }
    if (!configureAaSurfaces(gApp.aa, mode)) {
        configureAaSurfaces(gApp.aa, gApp.aaMode);
        return;
    }
    gApp.aaMode = mode;
    rebuildMenuIfVisible();
}

void mouseButtonCallback(GLFWwindow* window, int button, int action, int mods) {
    if (button == GLFW_MOUSE_BUTTON_RIGHT && action == GLFW_PRESS && (mods & GLFW_MOD_SHIFT)) {
        if (!gApp.overlayReady) {
            return;
        }
        double x = 0.0;
        double y = 0.0;
        glfwGetCursorPos(window, &x, &y);
        buildControlMenu(gApp.menu,
                         x,
                         y,
                         aaModeToIndex(gApp.aaMode),
                         gApp.starfieldEnabled,
                         speedIndexFromScale(gApp.timeScale),
                         gFramebufferWidth,
                         gFramebufferHeight);
        return;
    }

    if (button == GLFW_MOUSE_BUTTON_LEFT) {
        if (gApp.overlayReady && gApp.menu.visible) {
            if (action == GLFW_PRESS) {
                double x = 0.0;
                double y = 0.0;
                glfwGetCursorPos(window, &x, &y);
                OverlayAction actionId = OverlayAction::None;
                if (handleMenuClick(gApp.menu, x, y, actionId)) {
                    switch (actionId) {
                        case OverlayAction::AaOff: setAaMode(AAMode::None); break;
                        case OverlayAction::AaMsaa2: setAaMode(AAMode::MSAA2); break;
                        case OverlayAction::AaMsaa4: setAaMode(AAMode::MSAA4); break;
                        case OverlayAction::AaSsaa2: setAaMode(AAMode::SSAA2); break;
                        case OverlayAction::StarfieldOn: gApp.starfieldEnabled = true; break;
                        case OverlayAction::StarfieldOff: gApp.starfieldEnabled = false; break;
                        case OverlayAction::SpeedQuarter: gApp.timeScale = speedScaleFromIndex(0); break;
                        case OverlayAction::SpeedHalf: gApp.timeScale = speedScaleFromIndex(1); break;
                        case OverlayAction::SpeedOne: gApp.timeScale = speedScaleFromIndex(2); break;
                        case OverlayAction::SpeedDouble: gApp.timeScale = speedScaleFromIndex(3); break;
                        default: break;
                    }
                }
            }
            return;
        }
        gApp.camera.handleMouseButton(button, action);
    }
}

void cursorCallback(GLFWwindow*, double x, double y) {
    if (!gApp.menu.visible) {
        gApp.camera.handleCursor(x, y);
    }
}

void scrollCallback(GLFWwindow*, double, double yOffset) {
    gApp.camera.handleScroll(static_cast<float>(yOffset));
}

bool initGlfw() {
    if (!glfwInit()) {
        std::cerr << "Failed to initialize GLFW" << std::endl;
        return false;
    }

    glfwWindowHint(GLFW_CONTEXT_VERSION_MAJOR, 4);
    glfwWindowHint(GLFW_CONTEXT_VERSION_MINOR, 1);
    glfwWindowHint(GLFW_OPENGL_PROFILE, GLFW_OPENGL_CORE_PROFILE);
    glfwWindowHint(GLFW_RESIZABLE, GLFW_TRUE);

    gWindow = glfwCreateWindow(kRenderWidth, kRenderHeight, "Interstellar Black Hole", nullptr, nullptr);
    if (!gWindow) {
        std::cerr << "Failed to create GLFW window" << std::endl;
        glfwTerminate();
        return false;
    }

    glfwMakeContextCurrent(gWindow);
    glfwSwapInterval(1);
    glfwGetFramebufferSize(gWindow, &gFramebufferWidth, &gFramebufferHeight);
    return true;
}

} // namespace

int main() {
    if (!initGlfw()) {
        return -1;
    }

    if (!gladLoadGLLoader(reinterpret_cast<GLADloadproc>(glfwGetProcAddress))) {
        std::cerr << "Failed to initialize GLAD" << std::endl;
        glfwDestroyWindow(gWindow);
        glfwTerminate();
        return -1;
    }

    gApp.camera.attach(gWindow);
    gApp.camera.setDistanceBounds(6.0f, 80.0f);
    gApp.camera.setPerspective(kCameraFovDeg, 0.1f, 400.0f);
    gApp.camera.updateAspect(static_cast<float>(gFramebufferWidth) / static_cast<float>(gFramebufferHeight));
    glDisable(GL_DEPTH_TEST);

    glfwSetWindowUserPointer(gWindow, &gApp);
    glfwSetFramebufferSizeCallback(gWindow, framebufferSizeCallback);
    glfwSetMouseButtonCallback(gWindow, mouseButtonCallback);
    glfwSetCursorPosCallback(gWindow, cursorCallback);
    glfwSetScrollCallback(gWindow, scrollCallback);

    ShaderProgram classicProgram;
    ShaderProgram lensingProgram;
    // Use lensing shader with proper geodesics
    if (!classicProgram.loadFromFiles("shaders/quad.vert", "shaders/blackhole.frag")) {
        std::cerr << "Failed to compile classic shaders" << std::endl;
        glfwDestroyWindow(gWindow);
        glfwTerminate();
        return -1;
    }
    if (!lensingProgram.loadFromFiles("shaders/quad.vert", "shaders/lensing.frag")) {
        std::cerr << "Failed to compile lensing shaders" << std::endl;
        glfwDestroyWindow(gWindow);
        glfwTerminate();
        return -1;
    }

    classicProgram.use();
    classicProgram.setInt("starfield", 0);
    glUseProgram(0);

    lensingProgram.use();
    lensingProgram.setInt("envMap", 0);
    lensingProgram.setInt("planckLUT", 1);
    lensingProgram.setInt("deflectLUT", 2);
    glUseProgram(0);

    GLuint quadVAO = 0;
    glGenVertexArrays(1, &quadVAO);

    if (!configureAaSurfaces(gApp.aa, gApp.aaMode)) {
        std::cerr << "Failed to initialize AA surfaces" << std::endl;
        glfwDestroyWindow(gWindow);
        glfwTerminate();
        return -1;
    }

    if (!initOverlayRendering()) {
        std::cerr << "Overlay menu initialization failed" << std::endl;
    } else {
        gApp.overlayReady = true;
    }

    gApp.resources.envTex = createStarfieldTexture();
    gApp.resources.planckTex = createPlanckLUT();
    gApp.resources.deflect = createDeflectionLUT();

    double lastTime = glfwGetTime();

    while (!glfwWindowShouldClose(gWindow)) {
        double now = glfwGetTime();
        float dt = static_cast<float>(now - lastTime);
        lastTime = now;
        gApp.lensTime += dt * gApp.timeScale;
        if (dt > 1e-4f) {
            float instant = 1.0f / dt;
            gApp.fps = (gApp.fps <= 0.0f) ? instant : glm::mix(gApp.fps, instant, 0.1f);
        }

        if (glfwGetKey(gWindow, GLFW_KEY_ESCAPE) == GLFW_PRESS) {
            glfwSetWindowShouldClose(gWindow, GLFW_TRUE);
        }

        if (gApp.latch.trigger(gWindow, GLFW_KEY_G)) {
            gApp.renderMode = (gApp.renderMode == RenderMode::Classic) ? RenderMode::Lensing : RenderMode::Classic;
        }
        if (gApp.latch.trigger(gWindow, GLFW_KEY_B)) {
            gApp.lens.enableBackground = !gApp.lens.enableBackground;
        }
        if (gApp.latch.trigger(gWindow, GLFW_KEY_D)) {
            gApp.lens.enableDisk = !gApp.lens.enableDisk;
        }
        if (gApp.latch.trigger(gWindow, GLFW_KEY_1)) {
            gApp.lens.quality = LensingQuality::Fast;
        }
        if (gApp.latch.trigger(gWindow, GLFW_KEY_2)) {
            gApp.lens.quality = LensingQuality::Accurate;
        }
        if (gApp.latch.trigger(gWindow, GLFW_KEY_H)) {
            gApp.starfieldEnabled = !gApp.starfieldEnabled;
            rebuildMenuIfVisible();
        }

        auto adjustValue = [&](int minusKey, int plusKey, float rate, float minV, float maxV, float& value) {
            if (glfwGetKey(gWindow, minusKey) == GLFW_PRESS) {
                value = std::clamp(value - rate * dt, minV, maxV);
            }
            if (glfwGetKey(gWindow, plusKey) == GLFW_PRESS) {
                value = std::clamp(value + rate * dt, minV, maxV);
            }
        };

        adjustValue(GLFW_KEY_MINUS, GLFW_KEY_EQUAL, 0.6f, 0.4f, 4.0f, gApp.classic.mass);
        gApp.lens.mass = gApp.classic.mass;
        adjustValue(GLFW_KEY_COMMA, GLFW_KEY_PERIOD, 0.8f, 0.5f, 3.0f, gApp.classic.exposure);
        gApp.lens.exposure = gApp.classic.exposure;
        adjustValue(GLFW_KEY_LEFT_BRACKET, GLFW_KEY_RIGHT_BRACKET, 0.7f, 0.0f, 1.0f, gApp.lens.diskTemperature);
        adjustValue(GLFW_KEY_SEMICOLON, GLFW_KEY_APOSTROPHE, 0.7f, 0.0f, 1.0f, gApp.lens.turbulence);
        float beforeSpeed = gApp.timeScale;
        adjustValue(GLFW_KEY_9, GLFW_KEY_0, 0.8f, 0.1f, 4.0f, gApp.timeScale);
        if (std::fabs(beforeSpeed - gApp.timeScale) > 1e-4f) {
            rebuildMenuIfVisible();
        }

        RenderSurface* drawSurface = (gApp.aa.samples > 1) ? &gApp.aa.msaa : &gApp.aa.resolve;
        int targetWidth = gApp.aa.targetWidth;
        int targetHeight = gApp.aa.targetHeight;

        glBindFramebuffer(GL_FRAMEBUFFER, drawSurface->fbo);
        glViewport(0, 0, targetWidth, targetHeight);
        glClearColor(0.0f, 0.0f, 0.0f, 1.0f);
        glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);

        const glm::vec3 camPos = gApp.camera.position();
        const glm::vec3 forward = gApp.camera.forward();
        const glm::mat3 camBasis = computeCameraBasis(forward);
        const float tanHalfFov = std::tan(glm::radians(kCameraFovDeg * 0.5f));

        if (gApp.renderMode == RenderMode::Classic) {
            classicProgram.use();
            classicProgram.setVec2("resolution", glm::vec2(static_cast<float>(targetWidth), static_cast<float>(targetHeight)));
            classicProgram.setVec3("camPos", camPos);
            classicProgram.setMat3("camBasis", camBasis);
            classicProgram.setFloat("fovY", kCameraFovDeg);
            classicProgram.setFloat("mass", gApp.classic.mass);
            classicProgram.setFloat("diskInner", gApp.classic.diskInner);
            classicProgram.setFloat("diskOuter", gApp.classic.diskOuter);
            classicProgram.setFloat("temp0", gApp.classic.temp0);
            classicProgram.setFloat("exposure", gApp.classic.exposure);
            classicProgram.setFloat("time", gApp.lensTime * 0.25f);
            classicProgram.setInt("maxSteps", gApp.classic.maxSteps);
            classicProgram.setInt("maxHits", gApp.classic.maxHits);
            classicProgram.setFloat("stepScale", gApp.classic.stepScale);
            classicProgram.setFloat("noiseScale", gApp.classic.noiseScale);
            classicProgram.setFloat("layerDepth", gApp.classic.layerDepth);
            classicProgram.setFloat("lensStrength", gApp.classic.lensStrength);
            classicProgram.setFloat("spinSpeed", gApp.classic.spinSpeed);
            classicProgram.setFloat("cloudSharpness", gApp.classic.cloudSharpness);
            classicProgram.setFloat("envRotation", gApp.lensTime * 0.02f);
            classicProgram.setFloat("backgroundBoost", gApp.starfieldEnabled ? gApp.lens.backgroundBoost : 0.0f);

            glActiveTexture(GL_TEXTURE0);
            glBindTexture(GL_TEXTURE_2D, gApp.resources.envTex);
            glBindVertexArray(quadVAO);
            glDrawArrays(GL_TRIANGLES, 0, 6);
        } else {
            lensingProgram.use();
            lensingProgram.setVec2("resolution", glm::vec2(static_cast<float>(targetWidth), static_cast<float>(targetHeight)));
            lensingProgram.setVec3("camPos", camPos);
            lensingProgram.setMat3("camBasis", camBasis);
            lensingProgram.setFloat("tanHalfFov", tanHalfFov);
            lensingProgram.setFloat("timeSeconds", gApp.lensTime);
            lensingProgram.setFloat("mass", gApp.lens.mass);
            glm::vec2 diskBounds = glm::vec2(gApp.lens.diskInner, gApp.lens.diskOuter) * gApp.lens.mass;
            lensingProgram.setVec2("diskBounds", diskBounds);
            float diskTempKelvin = glm::mix(4000.0f, 14000.0f, gApp.lens.diskTemperature);
            lensingProgram.setFloat("diskTempScale", diskTempKelvin);
            lensingProgram.setFloat("exposure", gApp.lens.exposure);
            lensingProgram.setInt("qualityMode", static_cast<int>(gApp.lens.quality));
            lensingProgram.setFloat("deflectMin", gApp.resources.deflect.minB);
            lensingProgram.setFloat("deflectMax", gApp.resources.deflect.maxB);
            lensingProgram.setVec2("jitter", glm::vec2(0.0f));
            lensingProgram.setFloat("envRotation", gApp.lensTime * 0.02f);
            lensingProgram.setInt("enableDisk", gApp.lens.enableDisk ? 1 : 0);
            int bgFlag = (gApp.lens.enableBackground && gApp.starfieldEnabled) ? 1 : 0;
            lensingProgram.setInt("enableBackground", bgFlag);
            lensingProgram.setFloat("diskThickness", gApp.lens.diskThickness * gApp.lens.mass);
            lensingProgram.setFloat("horizonRadius", 2.0f * gApp.lens.mass);
            lensingProgram.setFloat("photonRadius", 3.0f * gApp.lens.mass);
            lensingProgram.setFloat("cameraRadius", glm::length(camPos));
            lensingProgram.setFloat("backgroundBoost", bgFlag ? gApp.lens.backgroundBoost : 0.0f);
            lensingProgram.setFloat("turbulenceGain", gApp.lens.turbulence);

            glActiveTexture(GL_TEXTURE0);
            glBindTexture(GL_TEXTURE_2D, gApp.resources.envTex);
            glActiveTexture(GL_TEXTURE1);
            glBindTexture(GL_TEXTURE_2D, gApp.resources.planckTex);
            glActiveTexture(GL_TEXTURE2);
            glBindTexture(GL_TEXTURE_1D, gApp.resources.deflect.texture);
            glBindVertexArray(quadVAO);
            glDrawArrays(GL_TRIANGLES, 0, 6);
        }

        if (gApp.aa.samples > 1) {
            glBindFramebuffer(GL_READ_FRAMEBUFFER, gApp.aa.msaa.fbo);
            glBindFramebuffer(GL_DRAW_FRAMEBUFFER, gApp.aa.resolve.fbo);
            glBlitFramebuffer(0, 0, targetWidth, targetHeight,
                               0, 0, targetWidth, targetHeight,
                               GL_COLOR_BUFFER_BIT, GL_NEAREST);
        }

        glBindFramebuffer(GL_READ_FRAMEBUFFER, gApp.aa.resolve.fbo);
        glBindFramebuffer(GL_DRAW_FRAMEBUFFER, 0);
        glBlitFramebuffer(0, 0, targetWidth, targetHeight,
                           0, 0, gFramebufferWidth, gFramebufferHeight,
                           GL_COLOR_BUFFER_BIT, GL_LINEAR);

        if (gApp.overlayReady) {
            std::vector<std::string> hudLines;
            hudLines.reserve(6);
            char buffer[64];
            std::snprintf(buffer, sizeof(buffer), "FPS: %.1f", gApp.fps);
            hudLines.emplace_back(buffer);
            hudLines.emplace_back(std::string("Mode: ") + (gApp.renderMode == RenderMode::Classic ? "Classic" : "Lensing"));
            hudLines.emplace_back(std::string("AA: ") + aaModeLabel(gApp.aaMode));
            std::snprintf(buffer, sizeof(buffer), "Speed: %.2fx (9/0)", gApp.timeScale);
            hudLines.emplace_back(buffer);
            hudLines.emplace_back(std::string("Starfield (H): ") + (gApp.starfieldEnabled ? "On" : "Off"));
            renderOverlayHud(hudLines, gFramebufferWidth, gFramebufferHeight);
        }

        if (gApp.overlayReady && gApp.menu.visible) {
            glEnable(GL_BLEND);
            glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
            renderOverlayMenu(gApp.menu,
                               gFramebufferWidth,
                               gFramebufferHeight);
            glDisable(GL_BLEND);
        }

        glfwSwapBuffers(gWindow);
        glfwPollEvents();
    }

    destroyLensingResources(gApp.resources);
    destroySurface(gApp.aa.msaa);
    destroySurface(gApp.aa.resolve);
    destroyOverlayRendering();
    if (quadVAO) {
        glDeleteVertexArrays(1, &quadVAO);
    }

    glfwDestroyWindow(gWindow);
    glfwTerminate();
    return 0;
}
