#include "Overlay.hpp"

#include <glad/glad.h>

#include <glm/glm.hpp>

#include <algorithm>
#include <array>
#include <cctype>
#include <iostream>
#include <vector>

namespace {

std::string toOverlayUpper(const std::string& text) {
    std::string out;
    out.reserve(text.size());
    for (char c : text) {
        out.push_back(static_cast<char>(std::toupper(static_cast<unsigned char>(c))));
    }
    return out;
}

struct Glyph {
    uint8_t width;
    std::array<uint8_t, 7> rows;
};

struct OverlayVertex {
    glm::vec2 pos;
    glm::vec3 color;
};

GLuint gProgram = 0;
GLuint gVao = 0;
GLuint gVbo = 0;

constexpr float kPixel = 6.0f;
constexpr float kLineHeight = (7.0f + 1.0f) * kPixel;
constexpr float kPadding = 10.0f;
constexpr float kBorder = 2.0f;

constexpr const char* kOverlayVs = R"(
#version 330 core
layout (location = 0) in vec2 aPos;
layout (location = 1) in vec3 aColor;
uniform vec2 uResolution;
out vec3 vColor;
void main() {
    vec2 ndc = (aPos / uResolution) * 2.0 - 1.0;
    gl_Position = vec4(ndc.x, -ndc.y, 0.0, 1.0);
    vColor = aColor;
}
)";

constexpr const char* kOverlayFs = R"(
#version 330 core
in vec3 vColor;
out vec4 FragColor;
void main() {
    FragColor = vec4(vColor, 1.0);
}
)";

Glyph makeGlyph(uint8_t width, std::initializer_list<uint8_t> rows) {
    Glyph glyph{width, {}};
    size_t i = 0;
    for (uint8_t r : rows) {
        if (i < glyph.rows.size()) {
            glyph.rows[i++] = r;
        }
    }
    return glyph;
}

const Glyph* getGlyph(char c) {
    if (c >= 'a' && c <= 'z') {
        c = static_cast<char>(c - ('a' - 'A'));
    }
    switch (c) {
        case 'A': {
            static const Glyph glyph = makeGlyph(5, {0b01110,0b10001,0b10001,0b11111,0b10001,0b10001,0b10001});
            return &glyph;
        }
        case 'B': {
            static const Glyph glyph = makeGlyph(5, {0b11110,0b10001,0b10001,0b11110,0b10001,0b10001,0b11110});
            return &glyph;
        }
        case 'C': {
            static const Glyph glyph = makeGlyph(5, {0b01110,0b10001,0b10000,0b10000,0b10000,0b10001,0b01110});
            return &glyph;
        }
        case 'D': {
            static const Glyph glyph = makeGlyph(5, {0b11110,0b10001,0b10001,0b10001,0b10001,0b10001,0b11110});
            return &glyph;
        }
        case 'E': {
            static const Glyph glyph = makeGlyph(5, {0b11111,0b10000,0b10000,0b11110,0b10000,0b10000,0b11111});
            return &glyph;
        }
        case 'F': {
            static const Glyph glyph = makeGlyph(5, {0b11111,0b10000,0b10000,0b11110,0b10000,0b10000,0b10000});
            return &glyph;
        }
        case 'G': {
            static const Glyph glyph = makeGlyph(5, {0b01110,0b10001,0b10000,0b10111,0b10001,0b10001,0b01110});
            return &glyph;
        }
        case 'H': {
            static const Glyph glyph = makeGlyph(5, {0b10001,0b10001,0b10001,0b11111,0b10001,0b10001,0b10001});
            return &glyph;
        }
        case 'I': {
            static const Glyph glyph = makeGlyph(3, {0b111,0b010,0b010,0b010,0b010,0b010,0b111});
            return &glyph;
        }
        case 'J': {
            static const Glyph glyph = makeGlyph(5, {0b00111,0b00010,0b00010,0b00010,0b10010,0b10010,0b01100});
            return &glyph;
        }
        case 'K': {
            static const Glyph glyph = makeGlyph(5, {0b10001,0b10010,0b10100,0b11000,0b10100,0b10010,0b10001});
            return &glyph;
        }
        case 'L': {
            static const Glyph glyph = makeGlyph(5, {0b10000,0b10000,0b10000,0b10000,0b10000,0b10000,0b11111});
            return &glyph;
        }
        case 'M': {
            static const Glyph glyph = makeGlyph(5, {0b10001,0b11011,0b10101,0b10101,0b10001,0b10001,0b10001});
            return &glyph;
        }
        case 'N': {
            static const Glyph glyph = makeGlyph(5, {0b10001,0b11001,0b10101,0b10011,0b10001,0b10001,0b10001});
            return &glyph;
        }
        case 'O': {
            static const Glyph glyph = makeGlyph(5, {0b01110,0b10001,0b10001,0b10001,0b10001,0b10001,0b01110});
            return &glyph;
        }
        case 'P': {
            static const Glyph glyph = makeGlyph(5, {0b11110,0b10001,0b10001,0b11110,0b10000,0b10000,0b10000});
            return &glyph;
        }
        case 'Q': {
            static const Glyph glyph = makeGlyph(5, {0b01110,0b10001,0b10001,0b10001,0b10101,0b10010,0b01101});
            return &glyph;
        }
        case 'R': {
            static const Glyph glyph = makeGlyph(5, {0b11110,0b10001,0b10001,0b11110,0b10100,0b10010,0b10001});
            return &glyph;
        }
        case 'S': {
            static const Glyph glyph = makeGlyph(5, {0b01111,0b10000,0b10000,0b01110,0b00001,0b00001,0b11110});
            return &glyph;
        }
        case 'T': {
            static const Glyph glyph = makeGlyph(5, {0b11111,0b00100,0b00100,0b00100,0b00100,0b00100,0b00100});
            return &glyph;
        }
        case 'U': {
            static const Glyph glyph = makeGlyph(5, {0b10001,0b10001,0b10001,0b10001,0b10001,0b10001,0b01110});
            return &glyph;
        }
        case 'V': {
            static const Glyph glyph = makeGlyph(5, {0b10001,0b10001,0b10001,0b10001,0b01010,0b01010,0b00100});
            return &glyph;
        }
        case 'W': {
            static const Glyph glyph = makeGlyph(5, {0b10001,0b10001,0b10001,0b10101,0b10101,0b10101,0b01010});
            return &glyph;
        }
        case 'X': {
            static const Glyph glyph = makeGlyph(5, {0b10001,0b01010,0b00100,0b00100,0b00100,0b01010,0b10001});
            return &glyph;
        }
        case 'Y': {
            static const Glyph glyph = makeGlyph(5, {0b10001,0b01010,0b00100,0b00100,0b00100,0b00100,0b00100});
            return &glyph;
        }
        case 'Z': {
            static const Glyph glyph = makeGlyph(5, {0b11111,0b00001,0b00010,0b00100,0b01000,0b10000,0b11111});
            return &glyph;
        }
        case '0': {
            static const Glyph glyph = makeGlyph(5, {0b01110,0b10001,0b10011,0b10101,0b11001,0b10001,0b01110});
            return &glyph;
        }
        case '1': {
            static const Glyph glyph = makeGlyph(3, {0b010,0b110,0b010,0b010,0b010,0b010,0b111});
            return &glyph;
        }
        case '2': {
            static const Glyph glyph = makeGlyph(5, {0b01110,0b10001,0b00001,0b00010,0b00100,0b01000,0b11111});
            return &glyph;
        }
        case '3': {
            static const Glyph glyph = makeGlyph(5, {0b01110,0b10001,0b00001,0b00110,0b00001,0b10001,0b01110});
            return &glyph;
        }
        case '4': {
            static const Glyph glyph = makeGlyph(5, {0b00010,0b00110,0b01010,0b10010,0b11111,0b00010,0b00010});
            return &glyph;
        }
        case '5': {
            static const Glyph glyph = makeGlyph(5, {0b11111,0b10000,0b10000,0b11110,0b00001,0b00001,0b11110});
            return &glyph;
        }
        case '6': {
            static const Glyph glyph = makeGlyph(5, {0b00110,0b01000,0b10000,0b11110,0b10001,0b10001,0b01110});
            return &glyph;
        }
        case '7': {
            static const Glyph glyph = makeGlyph(5, {0b11111,0b00001,0b00010,0b00100,0b01000,0b01000,0b01000});
            return &glyph;
        }
        case '8': {
            static const Glyph glyph = makeGlyph(5, {0b01110,0b10001,0b10001,0b01110,0b10001,0b10001,0b01110});
            return &glyph;
        }
        case '9': {
            static const Glyph glyph = makeGlyph(5, {0b01110,0b10001,0b10001,0b01111,0b00001,0b00001,0b01110});
            return &glyph;
        }
        case '.': {
            static const Glyph glyph = makeGlyph(2, {0b00,0b00,0b00,0b00,0b00,0b11,0b11});
            return &glyph;
        }
        case ':': {
            static const Glyph glyph = makeGlyph(2, {0b00,0b11,0b11,0b00,0b11,0b11,0b00});
            return &glyph;
        }
        case '[': {
            static const Glyph glyph = makeGlyph(3, {0b111,0b100,0b100,0b100,0b100,0b100,0b111});
            return &glyph;
        }
        case ']': {
            static const Glyph glyph = makeGlyph(3, {0b111,0b001,0b001,0b001,0b001,0b001,0b111});
            return &glyph;
        }
        case '(': {
            static const Glyph glyph = makeGlyph(3, {0b010,0b100,0b100,0b100,0b100,0b100,0b010});
            return &glyph;
        }
        case ')': {
            static const Glyph glyph = makeGlyph(3, {0b010,0b001,0b001,0b001,0b001,0b001,0b010});
            return &glyph;
        }
        case '/': {
            static const Glyph glyph = makeGlyph(5, {0b00001,0b00010,0b00100,0b01000,0b10000,0b00000,0b00000});
            return &glyph;
        }
        case '<': {
            static const Glyph glyph = makeGlyph(4, {0b0001,0b0010,0b0100,0b1000,0b0100,0b0010,0b0001});
            return &glyph;
        }
        case '>': {
            static const Glyph glyph = makeGlyph(4, {0b1000,0b0100,0b0010,0b0001,0b0010,0b0100,0b1000});
            return &glyph;
        }
        case '-': {
            static const Glyph glyph = makeGlyph(4, {0b0000,0b0000,0b1111,0b0000,0b0000,0b0000,0b0000});
            return &glyph;
        }
        case ' ': {
            static const Glyph glyph = makeGlyph(3, {0,0,0,0,0,0,0});
            return &glyph;
        }
        default: {
            static const Glyph glyph = makeGlyph(5, {0b01110,0b10001,0b00001,0b00110,0b00001,0b10001,0b01110});
            return &glyph;
        }
    }
}

void appendQuad(std::vector<OverlayVertex>& verts,
                float x0,
                float y0,
                float x1,
                float y1,
                const glm::vec3& color) {
    verts.push_back({glm::vec2(x0, y0), color});
    verts.push_back({glm::vec2(x1, y0), color});
    verts.push_back({glm::vec2(x1, y1), color});

    verts.push_back({glm::vec2(x0, y0), color});
    verts.push_back({glm::vec2(x1, y1), color});
    verts.push_back({glm::vec2(x0, y1), color});
}

float measureTextWidth(const std::string& text) {
    if (text.empty()) {
        return 0.0f;
    }
    float width = 0.0f;
    for (char c : text) {
        const Glyph* glyph = getGlyph(c);
        float w = glyph ? glyph->width * kPixel : 4.0f * kPixel;
        width += w + kPixel;
    }
    width -= kPixel;
    return width;
}

void appendText(std::vector<OverlayVertex>& verts,
                float x,
                float y,
                const std::string& text,
                const glm::vec3& color) {
    float cursor = x;
    for (char c : text) {
        const Glyph* glyph = getGlyph(c);
        if (!glyph) {
            cursor += 4.0f * kPixel;
            continue;
        }
        for (int row = 0; row < 7; ++row) {
            uint8_t bits = glyph->rows[row];
            for (int col = 0; col < glyph->width; ++col) {
                if (bits & (1 << (glyph->width - 1 - col))) {
                    float x0 = cursor + col * kPixel;
                    float y0 = y + row * kPixel;
                    appendQuad(verts, x0, y0, x0 + kPixel, y0 + kPixel, color);
                }
            }
        }
        cursor += glyph->width * kPixel + kPixel;
    }
}

} // namespace

void buildControlMenu(MenuState &menu,
                      double anchorX,
                      double anchorY,
                      int currentAaIndex,
                      bool starfieldOn,
                      int speedIndex,
                      int framebufferWidth,
                      int framebufferHeight) {
    menu.visible = true;
    menu.anchorX = anchorX;
    menu.anchorY = anchorY;
    menu.lines.clear();
    menu.entries.clear();
    menu.highlightedLines.clear();

    auto pushLine = [&](const std::string& raw, bool highlight) {
        menu.lines.push_back(toOverlayUpper(raw));
        menu.highlightedLines.push_back(highlight);
    };

    auto checkboxLine = [&](const std::string& label, bool selected) {
        return std::string("  [") + (selected ? "X" : " ") + "] " + label;
    };

    auto pushOption = [&](const std::string& label, bool selected, OverlayAction action) {
        pushLine(checkboxLine(label, selected), selected);
        MenuEntry entry;
        entry.action = action;
        entry.lineIndex = static_cast<int>(menu.lines.size()) - 1;
        menu.entries.push_back(entry);
    };

    pushLine("MENU", false);
    pushLine("", false);
    pushLine("ANTI-ALIASING", false);
    pushOption("AA OFF", currentAaIndex == 0, OverlayAction::AaOff);
    pushOption("MSAA 2X", currentAaIndex == 1, OverlayAction::AaMsaa2);
    pushOption("MSAA 4X", currentAaIndex == 2, OverlayAction::AaMsaa4);
    pushOption("SSAA 2X", currentAaIndex == 3, OverlayAction::AaSsaa2);
    pushLine("", false);
    pushLine("STARFIELD", false);
    pushOption("STARFIELD ON", starfieldOn, OverlayAction::StarfieldOn);
    pushOption("STARFIELD OFF", !starfieldOn, OverlayAction::StarfieldOff);
    pushLine("", false);
    pushLine("SPEED", false);
    pushOption("0.25X", speedIndex == 0, OverlayAction::SpeedQuarter);
    pushOption("0.50X", speedIndex == 1, OverlayAction::SpeedHalf);
    pushOption("1.00X", speedIndex == 2, OverlayAction::SpeedOne);
    pushOption("2.00X", speedIndex == 3, OverlayAction::SpeedDouble);

    float maxWidth = 0.0f;
    for (const auto& line : menu.lines) {
        maxWidth = std::max(maxWidth, measureTextWidth(line));
    }

    menu.width = maxWidth + kPadding * 2.0f;
    menu.height = static_cast<float>(menu.lines.size()) * kLineHeight + kPadding * 2.0f;

    float fbWidth = static_cast<float>(framebufferWidth);
    float fbHeight = static_cast<float>(framebufferHeight);
    menu.baseX = std::clamp(static_cast<float>(anchorX) - menu.width * 0.5f, 0.0f,
                             std::max(0.0f, fbWidth - menu.width));
    menu.baseY = std::clamp(static_cast<float>(anchorY) - menu.height * 0.5f, 0.0f,
                             std::max(0.0f, fbHeight - menu.height));

    float textY = menu.baseY + kPadding;
    for (size_t i = 0; i < menu.lines.size(); ++i) {
        for (auto& entry : menu.entries) {
            if (entry.lineIndex == static_cast<int>(i)) {
                entry.x0 = menu.baseX + kBorder;
                entry.x1 = menu.baseX + menu.width - kBorder;
                entry.y0 = textY;
                entry.y1 = textY + kLineHeight;
            }
        }
        textY += kLineHeight;
    }
}

bool initOverlayRendering() {
    GLuint vs = glCreateShader(GL_VERTEX_SHADER);
    glShaderSource(vs, 1, &kOverlayVs, nullptr);
    glCompileShader(vs);
    GLint ok = GL_FALSE;
    glGetShaderiv(vs, GL_COMPILE_STATUS, &ok);
    if (ok != GL_TRUE) {
        char log[512];
        glGetShaderInfoLog(vs, 512, nullptr, log);
        std::cerr << "Overlay VS compile failed: " << log << std::endl;
        glDeleteShader(vs);
        return false;
    }

    GLuint fs = glCreateShader(GL_FRAGMENT_SHADER);
    glShaderSource(fs, 1, &kOverlayFs, nullptr);
    glCompileShader(fs);
    glGetShaderiv(fs, GL_COMPILE_STATUS, &ok);
    if (ok != GL_TRUE) {
        char log[512];
        glGetShaderInfoLog(fs, 512, nullptr, log);
        std::cerr << "Overlay FS compile failed: " << log << std::endl;
        glDeleteShader(vs);
        glDeleteShader(fs);
        return false;
    }

    gProgram = glCreateProgram();
    glAttachShader(gProgram, vs);
    glAttachShader(gProgram, fs);
    glLinkProgram(gProgram);
    glGetProgramiv(gProgram, GL_LINK_STATUS, &ok);
    glDeleteShader(vs);
    glDeleteShader(fs);
    if (ok != GL_TRUE) {
        char log[512];
        glGetProgramInfoLog(gProgram, 512, nullptr, log);
        std::cerr << "Overlay program link failed: " << log << std::endl;
        glDeleteProgram(gProgram);
        gProgram = 0;
        return false;
    }

    glGenVertexArrays(1, &gVao);
    glGenBuffers(1, &gVbo);
    glBindVertexArray(gVao);
    glBindBuffer(GL_ARRAY_BUFFER, gVbo);
    glEnableVertexAttribArray(0);
    glVertexAttribPointer(0, 2, GL_FLOAT, GL_FALSE, sizeof(OverlayVertex), reinterpret_cast<void*>(0));
    glEnableVertexAttribArray(1);
    glVertexAttribPointer(1, 3, GL_FLOAT, GL_FALSE, sizeof(OverlayVertex), reinterpret_cast<void*>(sizeof(glm::vec2)));
    glBindVertexArray(0);
    return true;
}

void destroyOverlayRendering() {
    if (gVbo) {
        glDeleteBuffers(1, &gVbo);
        gVbo = 0;
    }
    if (gVao) {
        glDeleteVertexArrays(1, &gVao);
        gVao = 0;
    }
    if (gProgram) {
        glDeleteProgram(gProgram);
        gProgram = 0;
    }
}

bool handleMenuClick(MenuState &menu,
                     double cursorX,
                     double cursorY,
                     OverlayAction &selectedAction) {
    selectedAction = OverlayAction::None;
    if (!menu.visible) {
        return false;
    }
    float cx = static_cast<float>(cursorX);
    float cy = static_cast<float>(cursorY);
    bool inside = cx >= menu.baseX && cx <= (menu.baseX + menu.width) &&
                  cy >= menu.baseY && cy <= (menu.baseY + menu.height);
    if (!inside) {
        menu.visible = false;
        return false;
    }
    for (const auto& entry : menu.entries) {
        if (cx >= entry.x0 && cx <= entry.x1 && cy >= entry.y0 && cy <= entry.y1) {
            selectedAction = entry.action;
            menu.visible = false;
            return true;
        }
    }
    menu.visible = false;
    return false;
}

void renderOverlayMenu(const MenuState &menu,
                       int framebufferWidth,
                       int framebufferHeight) {
    if (!menu.visible || gProgram == 0) {
        return;
    }

    std::vector<OverlayVertex> verts;
    verts.reserve(2048);
    const glm::vec3 borderColor(0.18f, 0.18f, 0.22f);
    const glm::vec3 backgroundColor(0.08f, 0.08f, 0.12f);
    const glm::vec3 textColor(0.92f, 0.92f, 0.95f);
    const glm::vec3 highlightColor(0.95f, 0.55f, 0.2f);

    appendQuad(verts, menu.baseX, menu.baseY, menu.baseX + menu.width, menu.baseY + menu.height, borderColor);
    appendQuad(verts,
               menu.baseX + kBorder,
               menu.baseY + kBorder,
               menu.baseX + menu.width - kBorder,
               menu.baseY + menu.height - kBorder,
               backgroundColor);

    float textY = menu.baseY + kPadding;
    for (size_t i = 0; i < menu.lines.size(); ++i) {
        bool highlight = (i < menu.highlightedLines.size()) ? menu.highlightedLines[i] : false;
        glm::vec3 color = highlight ? highlightColor : textColor;
        appendText(verts, menu.baseX + kPadding, textY, menu.lines[i], color);
        textY += kLineHeight;
    }

    glDisable(GL_DEPTH_TEST);
    glUseProgram(gProgram);
    GLint loc = glGetUniformLocation(gProgram, "uResolution");
    if (loc >= 0) {
        glUniform2f(loc, static_cast<float>(framebufferWidth), static_cast<float>(framebufferHeight));
    }
    glBindVertexArray(gVao);
    glBindBuffer(GL_ARRAY_BUFFER, gVbo);
    glBufferData(GL_ARRAY_BUFFER,
                 static_cast<GLsizeiptr>(verts.size() * sizeof(OverlayVertex)),
                 verts.data(),
                 GL_DYNAMIC_DRAW);
    glDrawArrays(GL_TRIANGLES, 0, static_cast<GLsizei>(verts.size()));
    glBindVertexArray(0);
}

void renderOverlayHud(const std::vector<std::string> &lines,
                      int framebufferWidth,
                      int framebufferHeight) {
    if (lines.empty() || gProgram == 0) {
        return;
    }

    std::vector<OverlayVertex> verts;
    verts.reserve(lines.size() * 32);
    const glm::vec3 hudColor(0.95f, 0.9f, 0.85f);

    float x = 12.0f;
    float y = 12.0f;
    for (const auto &line : lines) {
        appendText(verts, x, y, toOverlayUpper(line), hudColor);
        y += kLineHeight * 0.9f;
    }

    glDisable(GL_DEPTH_TEST);
    glUseProgram(gProgram);
    GLint loc = glGetUniformLocation(gProgram, "uResolution");
    if (loc >= 0) {
        glUniform2f(loc, static_cast<float>(framebufferWidth), static_cast<float>(framebufferHeight));
    }
    glBindVertexArray(gVao);
    glBindBuffer(GL_ARRAY_BUFFER, gVbo);
    glBufferData(GL_ARRAY_BUFFER,
                 static_cast<GLsizeiptr>(verts.size() * sizeof(OverlayVertex)),
                 verts.data(),
                 GL_DYNAMIC_DRAW);
    glDrawArrays(GL_TRIANGLES, 0, static_cast<GLsizei>(verts.size()));
    glBindVertexArray(0);
}
