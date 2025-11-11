#pragma once

#include <vector>
#include <string>

enum class OverlayAction {
    None = -1,
    AaOff = 0,
    AaMsaa2,
    AaMsaa4,
    AaSsaa2,
    StarfieldOn,
    StarfieldOff,
    SpeedQuarter,
    SpeedHalf,
    SpeedOne,
    SpeedDouble
};

struct MenuEntry {
    float x0 = 0.0f;
    float y0 = 0.0f;
    float x1 = 0.0f;
    float y1 = 0.0f;
    OverlayAction action = OverlayAction::None;
    int lineIndex = -1;
};

struct MenuState {
    bool visible = false;
    double anchorX = 20.0;
    double anchorY = 20.0;
    float baseX = 20.0f;
    float baseY = 20.0f;
    float width = 0.0f;
    float height = 0.0f;
    std::vector<MenuEntry> entries;
    std::vector<std::string> lines;
    std::vector<bool> highlightedLines;
};

bool initOverlayRendering();
void destroyOverlayRendering();

void buildControlMenu(MenuState &menu,
                      double anchorX,
                      double anchorY,
                      int currentAaIndex,
                      bool starfieldOn,
                      int speedIndex,
                      int framebufferWidth,
                      int framebufferHeight);

bool handleMenuClick(MenuState &menu,
                     double cursorX,
                     double cursorY,
                     OverlayAction &selectedAction);

void renderOverlayMenu(const MenuState &menu,
                       int framebufferWidth,
                       int framebufferHeight);

void renderOverlayHud(const std::vector<std::string> &lines,
                      int framebufferWidth,
                      int framebufferHeight);
