#include "OrbitCamera.hpp"

#include <algorithm>
#include <cmath>
#include <glm/gtc/constants.hpp>
#include <glm/gtc/matrix_transform.hpp>

namespace {
constexpr float kMinPitch = 0.05f;
constexpr float kMaxPitch = glm::pi<float>() - 0.05f;
constexpr float kMouseSensitivity = 0.005f;
constexpr float kScrollSensitivity = 0.3f;
}

OrbitCamera::OrbitCamera(float distance)
    : mYaw(0.0f),
      mPitch(0.4f),
      mDistance(distance),
      mMinDistance(2.0f),
      mMaxDistance(20.0f),
      mFov(45.0f),
      mNear(0.1f),
      mFar(100.0f),
      mAspect(16.0f / 9.0f),
      mDragging(false),
      mLastX(0.0),
      mLastY(0.0),
      mWindow(nullptr) {
    setPerspective(mFov, mNear, mFar);
}

void OrbitCamera::attach(GLFWwindow* window) {
    mWindow = window;
    glfwSetWindowUserPointer(window, this);
    glfwSetMouseButtonCallback(window, MouseButtonCallback);
    glfwSetCursorPosCallback(window, CursorCallback);
    glfwSetScrollCallback(window, ScrollCallback);
}

void OrbitCamera::setDistanceBounds(float minDistance, float maxDistance) {
    mMinDistance = std::min(minDistance, maxDistance);
    mMaxDistance = std::max(minDistance, maxDistance);
    mDistance = std::clamp(mDistance, mMinDistance, mMaxDistance);
}

void OrbitCamera::setPerspective(float fovDegrees, float nearPlane, float farPlane) {
    mFov = fovDegrees;
    mNear = nearPlane;
    mFar = farPlane;
    mProjection = glm::perspective(glm::radians(mFov), mAspect, mNear, mFar);
}

void OrbitCamera::updateAspect(float aspect) {
    mAspect = aspect;
    mProjection = glm::perspective(glm::radians(mFov), mAspect, mNear, mFar);
}

glm::mat4 OrbitCamera::viewMatrix() const {
    const glm::vec3 eye = position();
    return glm::lookAt(eye, glm::vec3(0.0f), glm::vec3(0.0f, 1.0f, 0.0f));
}

glm::vec3 OrbitCamera::position() const {
    const float x = mDistance * std::sin(mPitch) * std::cos(mYaw);
    const float y = mDistance * std::cos(mPitch);
    const float z = mDistance * std::sin(mPitch) * std::sin(mYaw);
    return glm::vec3(x, y, z);
}

glm::vec3 OrbitCamera::forward() const {
    return glm::normalize(glm::vec3(0.0f) - position());
}

glm::vec3 OrbitCamera::outwardDirection() const {
    return glm::normalize(position());
}

void OrbitCamera::MouseButtonCallback(GLFWwindow* window, int button, int action, int mods) {
    auto* camera = static_cast<OrbitCamera*>(glfwGetWindowUserPointer(window));
    if (camera) {
        camera->handleMouseButton(button, action);
    }
}

void OrbitCamera::CursorCallback(GLFWwindow* window, double x, double y) {
    auto* camera = static_cast<OrbitCamera*>(glfwGetWindowUserPointer(window));
    if (camera) {
        camera->handleCursor(x, y);
    }
}

void OrbitCamera::ScrollCallback(GLFWwindow* window, double x, double y) {
    auto* camera = static_cast<OrbitCamera*>(glfwGetWindowUserPointer(window));
    if (camera) {
        camera->handleScroll(static_cast<float>(y));
    }
}

void OrbitCamera::handleMouseButton(int button, int action) {
    if (button == GLFW_MOUSE_BUTTON_LEFT) {
        mDragging = (action == GLFW_PRESS);
    }
}

void OrbitCamera::handleCursor(double x, double y) {
    if (mDragging) {
        mYaw += static_cast<float>(x - mLastX) * kMouseSensitivity;
        mPitch += static_cast<float>(y - mLastY) * kMouseSensitivity;
        mPitch = std::clamp(mPitch, kMinPitch, kMaxPitch);
    }
    mLastX = x;
    mLastY = y;
}

void OrbitCamera::handleScroll(double yOffset) {
    mDistance -= static_cast<float>(yOffset) * kScrollSensitivity;
    mDistance = std::clamp(mDistance, mMinDistance, mMaxDistance);
}
