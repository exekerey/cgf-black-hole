#pragma once

#include <glad/glad.h>

#include <glm/glm.hpp>

#include "RenderTypes.hpp"
#include "ShaderProgram.hpp"

void renderClassicPass(AppState &state,
                       ShaderProgram &program,
                       GLuint quadVao,
                       const glm::vec3 &camPos,
                       const glm::mat3 &camBasis,
                       int targetWidth,
                       int targetHeight,
                       float cameraFovDeg);

void renderLensingPass(AppState &state,
                       ShaderProgram &program,
                       GLuint quadVao,
                       const glm::vec3 &camPos,
                       const glm::mat3 &camBasis,
                       float tanHalfFov,
                       int targetWidth,
                       int targetHeight);
