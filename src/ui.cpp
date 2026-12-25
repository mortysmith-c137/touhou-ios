#include "ui.hpp"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <vector>

#include "stb_easy_font.h"

namespace tp {
namespace {

struct FontVertex {
    float x, y, z;
    unsigned char c[4];
};

void fillRect(SDL_Renderer* ren, float x, float y, float w, float h, SDL_Color col) {
    SDL_SetRenderDrawColor(ren, col.r, col.g, col.b, col.a);
    SDL_FRect r{ x, y, w, h };
    SDL_RenderFillRect(ren, &r);
}

void fillCircle(SDL_Renderer* ren, float x, float y, float r, SDL_Color col) {
    constexpr int segments = 24;
    SDL_Vertex vertices[segments + 1]{};
    int indices[segments * 3]{};
    vertices[0].position = { x, y };
    vertices[0].color = { col.r / 255.0f, col.g / 255.0f,
                          col.b / 255.0f, col.a / 255.0f };
    for (int i = 0; i < segments; ++i) {
        const float a = static_cast<float>(i) * 6.28318530718f / segments;
        vertices[i + 1].position = { x + std::cos(a) * r, y + std::sin(a) * r };
        vertices[i + 1].color = vertices[0].color;
        indices[i * 3] = 0;
        indices[i * 3 + 1] = i + 1;
        indices[i * 3 + 2] = (i + 1) % segments + 1;
    }
    SDL_RenderGeometry(ren, nullptr, vertices, segments + 1, indices, segments * 3);
}

bool isCategoryStart(int i) {
    const auto& games = catalog();
    if (i <= 0) return true;
    return std::strcmp(games[i].category, games[i - 1].category) != 0;
}

// How many games belong to the category that starts at (or contains) index i.
int gamesInCategory(int i) {
    const auto& games = catalog();
    if (i < 0) return 0;
    const char* cat = games[i].category;
    int n = 0;
    for (int j = i; j < static_cast<int>(games.size()); ++j) {
        if (std::strcmp(games[j].category, cat) != 0) break;
        ++n;
    }
    return n;
}

} // namespace

// ---------------------------------------------------------------------------
// Layout
// ---------------------------------------------------------------------------

float contentHeight() {
    const auto& games = catalog();
    float h = 0.0f;
    const int n = static_cast<int>(games.size());
    for (int i = 0; i < n; ++i) {
        if (isCategoryStart(i)) h += kCategoryH;
        h += kCardH;
        if (i + 1 < n) h += kCardGap;
    }
    return h;
}

float maxScroll() {
    return std::max(0.0f, contentHeight() - (contentBottom() - contentTop()));
}

float gameCardTop(int index) {
    float y = 0.0f;
    for (int i = 0; i < index; ++i) {
        if (isCategoryStart(i)) y += kCategoryH;
        y += kCardH + kCardGap;
    }
    if (isCategoryStart(index)) y += kCategoryH;
    return y;
}

float gameScreenTop(int index, float scroll) {
    return contentTop() + gameCardTop(index) - scroll;
}

int hitTestGame(float logicalY, float scroll) {
    const float cy = logicalY - contentTop() + scroll;
    const auto& games = catalog();
    const int n = static_cast<int>(games.size());
    for (int i = 0; i < n; ++i) {
        const float top = gameCardTop(i);
        if (cy >= top && cy < top + kCardH) return i;
    }
    return -1;
}

// ---------------------------------------------------------------------------
// Text
// ---------------------------------------------------------------------------

float textWidth(const char* text, float scale) {
    return static_cast<float>(stb_easy_font_width(const_cast<char*>(text))) * scale;
}

void drawText(SDL_Renderer* ren, const char* text, float x, float y,
              float scale, SDL_Color color) {
    if (!text || !*text) return;
    const std::size_t len = std::strlen(text);
    std::vector<char> buf(len * 2240 + 256);
    int quads = stb_easy_font_print(0.0f, 0.0f, const_cast<char*>(text),
                                    nullptr, buf.data(), static_cast<int>(buf.size()));
    if (quads <= 0) return;

    std::vector<SDL_Vertex> verts;
    std::vector<int> indices;
    verts.reserve(static_cast<std::size_t>(quads) * 4);
    indices.reserve(static_cast<std::size_t>(quads) * 6);
    const auto* src = reinterpret_cast<const FontVertex*>(buf.data());
    for (int q = 0; q < quads; ++q) {
        const int base = static_cast<int>(verts.size());
        for (int j = 0; j < 4; ++j) {
            SDL_Vertex v{};
            v.position.x = src[q * 4 + j].x * scale + x;
            v.position.y = src[q * 4 + j].y * scale + y;
            v.color = { color.r / 255.0f, color.g / 255.0f,
                        color.b / 255.0f, color.a / 255.0f };
            verts.push_back(v);
        }
        indices.insert(indices.end(), { base, base + 1, base + 2, base, base + 2, base + 3 });
    }
    SDL_RenderGeometry(ren, nullptr, verts.data(), static_cast<int>(verts.size()),
                       indices.data(), static_cast<int>(indices.size()));
}

void drawTextCentered(SDL_Renderer* ren, const char* text, float cx, float y,
                      float scale, SDL_Color color) {
    drawText(ren, text, cx - textWidth(text, scale) * 0.5f, y, scale, color);
}

namespace {

// Rounded-corner pill using two overlapping rects plus the fill. Good enough
// for a small status badge with SDL's software renderer.
void drawPill(SDL_Renderer* ren, float x, float y, float w, float h, SDL_Color col) {
    fillRect(ren, x + 3, y, w - 6, h, col);
    fillRect(ren, x + 1, y + 2, w - 2, h - 4, col);
    fillRect(ren, x, y + 3, w, h - 6, col);
}

struct StatusStyle {
    SDL_Color color;
    const char* label;
};

StatusStyle statusStyle(const GameStatus& st, bool hasCore) {
    if (!hasCore) return { { 120, 126, 150, 255 }, "NO CORE" };
    if (st.complete) return { { 92, 214, 136, 255 }, "READY" };
    if (st.hasData) return { { 238, 186, 78, 255 }, "PARTIAL" };
    return { { 224, 88, 92, 255 }, "MISSING" };
}

} // namespace

// ---------------------------------------------------------------------------
// Library screen
// ---------------------------------------------------------------------------

void drawLibrary(SDL_Renderer* ren, const UiState& ui,
                 const std::vector<GameStatus>& statuses,
                 const std::string& docs) {
    constexpr SDL_Color bgTop{ 22, 20, 34, 255 };
    constexpr SDL_Color bgBot{ 12, 12, 20, 255 };
    constexpr SDL_Color header{ 30, 24, 44, 255 };
    constexpr SDL_Color accent{ 226, 72, 122, 255 };
    constexpr SDL_Color accentDim{ 120, 46, 84, 255 };
    constexpr SDL_Color white{ 245, 242, 250, 255 };
    constexpr SDL_Color muted{ 150, 156, 182, 255 };
    constexpr SDL_Color cardBg{ 30, 32, 50, 255 };
    constexpr SDL_Color cardSel{ 62, 40, 72, 255 };
    constexpr SDL_Color catText{ 214, 122, 152, 255 };

    // Vertical gradient backdrop, banded (SDL has no gradient primitive).
    constexpr int bands = 20;
    for (int i = 0; i < bands; ++i) {
        const float t = static_cast<float>(i) / (bands - 1);
        const float y = static_cast<float>(i) * UI_H / bands;
        const float h = UI_H / static_cast<float>(bands) + 1.0f;
        SDL_Color c;
        c.r = static_cast<Uint8>(bgTop.r + (bgBot.r - bgTop.r) * t);
        c.g = static_cast<Uint8>(bgTop.g + (bgBot.g - bgTop.g) * t);
        c.b = static_cast<Uint8>(bgTop.b + (bgBot.b - bgTop.b) * t);
        c.a = 255;
        fillRect(ren, 0, y, UI_W, h, c);
    }

    // Header.
    fillRect(ren, 0, 0, UI_W, kHeaderH, header);
    fillRect(ren, 0, kHeaderH - 2, UI_W, 2, accent);
    drawText(ren, "TOUHOUPORT", 18, 14, 3.0f, white);
    drawText(ren, "TH06-TH20 NATIVE LIBRARY", 20, 52, 1.3f, muted);
    fillCircle(ren, UI_W - 28, 28, 10.0f, accent);
    fillCircle(ren, UI_W - 28, 28, 4.0f, white);

    // Content area (clipped).
    const auto& games = catalog();
    const float scroll = std::clamp(ui.scroll, 0.0f, maxScroll());
    const float viewTop = contentTop();
    const float viewH = contentBottom() - contentTop();
    SDL_Rect clip{ 0, static_cast<int>(viewTop), UI_W, static_cast<int>(viewH) };
    SDL_SetRenderClipRect(ren, &clip);

    const int n = static_cast<int>(games.size());
    for (int i = 0; i < n; ++i) {
        const float cardTop = gameCardTop(i);
        const float screenTop = viewTop + cardTop - scroll;
        const float cardBottom = screenTop + kCardH;
        if (cardBottom < viewTop || screenTop > contentBottom()) continue;

        // Category shelf header.
        if (isCategoryStart(i)) {
            const float hy = viewTop + cardTop - kCategoryH - scroll;
            if (hy + kCategoryH >= viewTop && hy <= contentBottom()) {
                char label[64];
                std::snprintf(label, sizeof(label), "%s", games[i].category);
                char count[32];
                std::snprintf(count, sizeof(count), "%d GAMES", gamesInCategory(i));
                drawText(ren, label, 18, hy + 10, 1.5f, catText);
                drawText(ren, count, UI_W - 18 - textWidth(count, 1.05f), hy + 14, 1.05f, muted);
                fillRect(ren, 18, hy + kCategoryH - 4, UI_W - 36, 1, accentDim);
            }
        }

        // Card.
        const GameStatus& st = statuses[static_cast<std::size_t>(i)];
        const bool selected = (i == ui.selected);
        const bool hasCore = coreForGame(games[i].number) != nullptr;
        fillRect(ren, 12, screenTop, UI_W - 24, kCardH, selected ? cardSel : cardBg);
        if (selected) fillRect(ren, 12, screenTop, 4, kCardH, accent);

        // Number badge.
        const float badgeCx = 44.0f;
        const float badgeCy = screenTop + kCardH * 0.5f;
        fillCircle(ren, badgeCx, badgeCy, 17.0f, selected ? accent : accentDim);
        char num[8];
        std::snprintf(num, sizeof(num), "%02d", games[i].number);
        drawTextCentered(ren, num, badgeCx, badgeCy - 8.0f, 1.25f, white);

        // Title + subtitle.
        char title[96];
        std::snprintf(title, sizeof(title), "%s", games[i].title);
        drawText(ren, title, 72, screenTop + 12, 1.5f, selected ? white : SDL_Color{ 224, 226, 236, 255 });
        char sub[128];
        std::snprintf(sub, sizeof(sub), "%s   %d/%d files", games[i].folder,
                      st.present, st.expected);
        drawText(ren, sub, 72, screenTop + 36, 1.05f, muted);

        // Status pill (right).
        StatusStyle stStyle = statusStyle(st, hasCore);
        const float pw = textWidth(stStyle.label, 0.95f) + 18.0f;
        const float px = UI_W - 24 - pw - 8.0f;
        drawPill(ren, px, screenTop + 10, pw, 20.0f, stStyle.color);
        drawTextCentered(ren, stStyle.label, px + pw * 0.5f, screenTop + 14, 0.95f,
                         SDL_Color{ 18, 18, 18, 255 });
    }

    SDL_SetRenderClipRect(ren, nullptr);

    // Scrollbar.
    if (maxScroll() > 0.0f) {
        const float trackH = viewH;
        const float barH = std::max(30.0f, trackH * trackH / contentHeight());
        const float barY = viewTop + (scroll / maxScroll()) * (trackH - barH);
        fillRect(ren, UI_W - 6, viewTop, 3, trackH, cardBg);
        fillRect(ren, UI_W - 6, barY, 3, barH, accent);
    }

    // Footer.
    fillRect(ren, 0, UI_H - kFooterH, UI_W, kFooterH, header);
    fillRect(ren, 0, UI_H - kFooterH, UI_W, 2, accent);
    drawText(ren, "START: TAP / A / ENTER", 18, UI_H - kFooterH + 14, 1.15f, white);
    drawText(ren, "SCROLL: DPAD / WHEEL / DRAG", 18, UI_H - kFooterH + 40, 1.15f, white);
    drawText(ren, "BACK TO LIBRARY: 2 FINGERS / F1 / GUIDE", 18, UI_H - kFooterH + 64, 1.05f, muted);
    char path[128];
    std::snprintf(path, sizeof(path), "FILES: %s/Touhou N", docs.c_str());
    drawText(ren, path, 18, UI_H - kFooterH + 84, 1.0f, muted);

    // Toast message.
    if (!ui.message.empty()) {
        const float w = textWidth(ui.message.c_str(), 1.3f) + 22.0f;
        const float tx = (UI_W - w) * 0.5f;
        fillRect(ren, tx, UI_H - kFooterH - 40, w, 26, { 20, 20, 30, 232 });
        drawTextCentered(ren, ui.message.c_str(), UI_W * 0.5f, UI_H - kFooterH - 34, 1.3f, white);
    }
}

} // namespace tp
