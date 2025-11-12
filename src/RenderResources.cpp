#include "RenderResources.hpp"

#include <algorithm>
#include <cmath>
#include <random>
#include <vector>

#include <glm/glm.hpp>
#include <glm/gtc/constants.hpp>

namespace {

glm::vec3 randomStarColor(float seed) {
    const glm::vec3 cool(0.4f, 0.5f, 1.0f);
    const glm::vec3 warm(1.2f, 0.9f, 0.6f);
    return glm::mix(cool, warm, seed);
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

} // namespace

GLuint createStarfieldTexture() {
    const int width = 2048;
    const int height = 1024;
    std::vector<glm::vec3> pixels(width * height, glm::vec3(0.0f));
    std::mt19937 rng(4242);
    std::uniform_real_distribution<float> rand01(0.0f, 1.0f);
    for (int y = 0; y < height; ++y) {
        for (int x = 0; x < width; ++x) {
            float glow = std::pow(rand01(rng), 6.0f) * 0.015f;
            float sparkle = (rand01(rng) < 0.0004f) ? (2.0f + 12.0f * rand01(rng)) : 0.0f;
            glm::vec3 color = randomStarColor(rand01(rng));
            pixels[y * width + x] = color * (glow + sparkle);
        }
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
