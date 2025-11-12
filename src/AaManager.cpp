#include "AaManager.hpp"

#include <iostream>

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

bool createSurface(RenderSurface& surf,
                   int width,
                   int height,
                   int samples,
                   bool multisample) {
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
        glFramebufferTexture2D(GL_FRAMEBUFFER,
                               GL_COLOR_ATTACHMENT0,
                               GL_TEXTURE_2D_MULTISAMPLE,
                               surf.color,
                               0);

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
        glFramebufferTexture2D(GL_FRAMEBUFFER,
                               GL_COLOR_ATTACHMENT0,
                               GL_TEXTURE_2D,
                               surf.color,
                               0);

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

bool configureAaSurfaces(AaState& state, AAMode mode, int renderWidth, int renderHeight) {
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
    state.targetWidth = static_cast<int>(renderWidth * superScale);
    state.targetHeight = static_cast<int>(renderHeight * superScale);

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
