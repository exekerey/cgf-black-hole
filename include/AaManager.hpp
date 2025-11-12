#pragma once

#include "RenderTypes.hpp"

void destroySurface(RenderSurface &surface);
bool createSurface(RenderSurface &surface,
                   int width,
                   int height,
                   int samples,
                   bool multisample);
bool configureAaSurfaces(AaState &state, AAMode mode, int renderWidth, int renderHeight);
