#include "RenderTypes.hpp"

#include <algorithm>
#include <cmath>
#include <limits>

namespace {
constexpr float kSpeedPresets[] = {0.25f, 0.5f, 1.0f, 2.0f};
}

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
