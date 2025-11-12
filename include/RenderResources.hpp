#pragma once

#include <glad/glad.h>

#include "RenderTypes.hpp"

GLuint createStarfieldTexture();
GLuint createPlanckLUT();
DeflectionLUT createDeflectionLUT();
void destroyLensingResources(LensingResources &resources);
