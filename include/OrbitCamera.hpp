#pragma once

#include <GLFW/glfw3.h>
#include <glm/glm.hpp>

class OrbitCamera {
public:
    explicit OrbitCamera(float distance = 6.0f);

    void attach(GLFWwindow* window);
    void setDistanceBounds(float minDistance, float maxDistance);
    void setPerspective(float fovDegrees, float nearPlane, float farPlane);
    void updateAspect(float aspect);

    glm::mat4 viewMatrix() const;
    glm::mat4 projectionMatrix() const { return mProjection; }
    glm::vec3 position() const;
    glm::vec3 forward() const;
    glm::vec3 outwardDirection() const;

private:
    static void MouseButtonCallback(GLFWwindow* window, int button, int action, int mods);
    static void CursorCallback(GLFWwindow* window, double x, double y);
    static void ScrollCallback(GLFWwindow* window, double x, double y);

    void handleMouseButton(int button, int action);
    void handleCursor(double x, double y);
    void handleScroll(double yOffset);

    float mYaw;
    float mPitch;
    float mDistance;
    float mMinDistance;
    float mMaxDistance;
    float mFov;
    float mNear;
    float mFar;
    float mAspect;
    bool mDragging;
    double mLastX;
    double mLastY;
    GLFWwindow* mWindow;
    glm::mat4 mProjection;
};
