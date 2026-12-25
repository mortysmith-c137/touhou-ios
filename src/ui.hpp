#pragma once

#include <SDL3/SDL.h>

#include <string>
#include <vector>

#include "cores.hpp"
#include "library.hpp"

namespace tp {

constexpr int UI_W = 480;
constexpr int UI_H = 800;

struct UiState {
    int selected = 0;
    float scroll = 0.0f;
    std::string message;
    double messageUntil = 0.0;
};

// ---------------------------------------------------------------------------
// Layout constants shared by the renderer (ui.cpp) and the input handler
// (main.cpp) so scrolling, selection and hit-testing always agree.
// ---------------------------------------------------------------------------
constexpr float kHeaderH = 88.0f;    // fixed top bar
constexpr float kFooterH = 104.0f;   // fixed bottom bar
constexpr float kCategoryH = 38.0f;  // category shelf header height
constexpr float kCardH = 64.0f;      // game card height
constexpr float kCardGap = 6.0f;     // gap between cards

constexpr float contentTop() { return kHeaderH; }
constexpr float contentBottom() { return UI_H - kFooterH; }

// Total scrollable content height for the current catalog.
float contentHeight();
// Maximum valid scroll offset.
float maxScroll();
// Content-space Y of a game card's top edge.
float gameCardTop(int index);
// Viewport-space Y of a game card's top edge at a given scroll.
float gameScreenTop(int index, float scroll);
// Game index (or -1) whose card contains the given logical pointer Y.
int hitTestGame(float logicalY, float scroll);

// Text helpers (ASCII font).
float textWidth(const char* text, float scale);
void drawText(SDL_Renderer* ren, const char* text, float x, float y,
              float scale, SDL_Color color);
void drawTextCentered(SDL_Renderer* ren, const char* text, float cx, float y,
                      float scale, SDL_Color color);

void drawLibrary(SDL_Renderer* ren, const UiState& ui,
                 const std::vector<GameStatus>& statuses,
                 const std::string& docs);

} // namespace tp
