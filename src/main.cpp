#define SDL_MAIN_USE_CALLBACKS
#include <SDL3/SDL.h>
#include <SDL3/SDL_main.h>

#include <algorithm>
#include <cmath>
#include <cstdarg>
#include <cstdio>
#include <cstring>
#include <ctime>
#include <string>
#include <vector>

#include "cores.hpp"
#include "library.hpp"
#include "overlay.hpp"
#include "ui.hpp"

namespace {

SDL_Window* g_window = nullptr;
SDL_Renderer* g_renderer = nullptr;
std::string g_docs;
FILE* g_debugLog = nullptr;
FILE* g_errorLog = nullptr;
tp::UiState g_ui;
std::vector<tp::GameStatus> g_status;
tp::Overlay g_overlay;
const tp::GameCore* g_core = nullptr;
void* g_coreState = nullptr;
bool g_inGame = false;
bool g_returnRequested = false;
int g_activeFingers = 0;
float g_lastFingerY = -1.0f;
bool g_backTapCandidate = false;
int g_backTapReleased = 0;
Uint64 g_backTapStarted = 0;
SDL_FingerID g_backTapFingers[2] = {};
float g_backTapStartX[2] = {};
float g_backTapStartY[2] = {};

void logLine(bool isError, const char* fmt, ...) {
    char buf[1024];
    va_list args;
    va_start(args, fmt);
    std::vsnprintf(buf, sizeof(buf), fmt, args);
    va_end(args);

    std::time_t now = std::time(nullptr);
    char timeStr[32] = "";
    if (const std::tm* lt = std::localtime(&now))
        std::strftime(timeStr, sizeof(timeStr), "%Y-%m-%d %H:%M:%S", lt);
    const char* level = isError ? "ERROR" : "INFO";
    if (g_debugLog) {
        std::fprintf(g_debugLog, "[%s] [%s] %s\n", timeStr, level, buf);
        std::fflush(g_debugLog);
    }
    if (isError && g_errorLog) {
        std::fprintf(g_errorLog, "[%s] [ERROR] %s\n", timeStr, buf);
        std::fflush(g_errorLog);
    }
    SDL_Log("[%s] %s", level, buf);
}

void toast(const char* msg) {
    g_ui.message = msg;
    g_ui.messageUntil = SDL_GetTicks() / 1000.0 + 2.0;
    logLine(false, "%s", msg);
}

void refreshStatus() {
    g_status.clear();
    g_status.reserve(tp::catalog().size());
    for (const auto& game : tp::catalog())
        g_status.push_back(tp::scanGame(game, g_docs));
}

void closeWindow() {
    if (g_renderer) { SDL_DestroyRenderer(g_renderer); g_renderer = nullptr; }
    if (g_window) { SDL_DestroyWindow(g_window); g_window = nullptr; }
}

void makeLibraryWindow() {
    closeWindow();
    g_window = SDL_CreateWindow("TouhouPort", tp::UI_W, tp::UI_H,
                                SDL_WINDOW_RESIZABLE);
    if (!g_window) {
        logLine(true, "SDL_CreateWindow failed: %s", SDL_GetError());
        return;
    }
    g_renderer = SDL_CreateRenderer(g_window, nullptr);
    if (!g_renderer) {
        logLine(true, "SDL_CreateRenderer failed: %s", SDL_GetError());
        return;
    }
    SDL_SetRenderLogicalPresentation(g_renderer, tp::UI_W, tp::UI_H,
                                     SDL_LOGICAL_PRESENTATION_LETTERBOX);
    SDL_SetRenderDrawBlendMode(g_renderer, SDL_BLENDMODE_BLEND);
}

void toLogical(float px, float py, float& lx, float& ly) {
    int w = 0, h = 0;
    SDL_GetWindowSize(g_window, &w, &h);
    if (w <= 0 || h <= 0) { lx = -1; ly = -1; return; }
    const float scale = std::min(static_cast<float>(w) / tp::UI_W,
                                 static_cast<float>(h) / tp::UI_H);
    const float ox = (w - tp::UI_W * scale) * 0.5f;
    const float oy = (h - tp::UI_H * scale) * 0.5f;
    lx = (px - ox) / scale;
    ly = (py - oy) / scale;
}

void clampScroll() {
    g_ui.scroll = std::clamp(g_ui.scroll, 0.0f, tp::maxScroll());
}

void cancelBackTap() {
    g_backTapCandidate = false;
    g_backTapReleased = 0;
}

void trackBackTap(const SDL_Event& event) {
    if (event.type == SDL_EVENT_FINGER_DOWN) {
        ++g_activeFingers;
        if (!g_inGame) return;

        if (g_activeFingers == 1) {
            g_backTapFingers[0] = event.tfinger.fingerID;
            g_backTapStartX[0] = event.tfinger.x;
            g_backTapStartY[0] = event.tfinger.y;
            g_backTapStarted = SDL_GetTicks();
            g_backTapCandidate = false;
        } else if (g_activeFingers == 2 &&
                   event.tfinger.fingerID != g_backTapFingers[0]) {
            g_backTapFingers[1] = event.tfinger.fingerID;
            g_backTapStartX[1] = event.tfinger.x;
            g_backTapStartY[1] = event.tfinger.y;
            g_backTapReleased = 0;
            g_backTapCandidate = true;
        } else {
            cancelBackTap();
        }
    } else if (event.type == SDL_EVENT_FINGER_MOTION) {
        if (!g_backTapCandidate) {
            if (g_activeFingers == 1 &&
                event.tfinger.fingerID == g_backTapFingers[0]) {
                g_backTapStartX[0] = event.tfinger.x;
                g_backTapStartY[0] = event.tfinger.y;
            }
            return;
        }
        int index = -1;
        if (event.tfinger.fingerID == g_backTapFingers[0]) index = 0;
        else if (event.tfinger.fingerID == g_backTapFingers[1]) index = 1;
        if (index < 0) return;

        if (std::abs(event.tfinger.x - g_backTapStartX[index]) > 0.025f ||
            std::abs(event.tfinger.y - g_backTapStartY[index]) > 0.025f)
            cancelBackTap();
    } else if (event.type == SDL_EVENT_FINGER_UP ||
               event.type == SDL_EVENT_FINGER_CANCELED) {
        if (event.type == SDL_EVENT_FINGER_CANCELED)
            cancelBackTap();
        else if (g_backTapCandidate &&
                 (event.tfinger.fingerID == g_backTapFingers[0] ||
                  event.tfinger.fingerID == g_backTapFingers[1]))
            ++g_backTapReleased;

        --g_activeFingers;
        if (g_activeFingers <= 0) {
            g_activeFingers = 0;
            g_lastFingerY = -1.0f;
            if (g_backTapCandidate && g_backTapReleased == 2 &&
                SDL_GetTicks() - g_backTapStarted <= 500)
                g_returnRequested = true;
            cancelBackTap();
        } else if (g_backTapCandidate &&
                   SDL_GetTicks() - g_backTapStarted > 500) {
            cancelBackTap();
        }
    }
}

void selectRelative(int delta) {
    const int n = static_cast<int>(tp::catalog().size());
    if (n <= 0) return;
    g_ui.selected = (g_ui.selected + delta + n) % n;
    const float top = tp::gameScreenTop(g_ui.selected, g_ui.scroll);
    const float viewTop = tp::contentTop();
    const float viewBottom = tp::contentBottom();
    if (top < viewTop)
        g_ui.scroll -= viewTop - top;
    else if (top + tp::kCardH > viewBottom)
        g_ui.scroll += (top + tp::kCardH) - viewBottom;
    clampScroll();
}

void exitGame(SDL_AppResult result) {
    if (g_core) {
        g_overlay.releaseKeys(g_core, g_coreState);
        g_core->quit(g_coreState, result);
        g_coreState = nullptr;
    }
    g_overlay.cancel();
    g_core = nullptr;
    g_inGame = false;
    g_returnRequested = false;
    g_activeFingers = 0;
    g_lastFingerY = -1.0f;
    cancelBackTap();
    makeLibraryWindow();
    refreshStatus();
}

void startGame() {
    const auto& game = tp::catalog()[g_ui.selected];
    const tp::GameStatus& st = g_status[g_ui.selected];
    const tp::GameCore* core = tp::coreForGame(game.number);
    if (!core) {
        toast("NO NATIVE CORE FOR TH");
        logLine(true, "No native core compiled for TH%02d", game.number);
        return;
    }
    if (!st.complete) {
        if (st.hasData) {
            toast("GAME FILES ARE INCOMPLETE");
            logLine(true, "Incomplete game data for TH%02d in %s (%d/%d files)",
                    game.number, game.folder, st.present, st.expected);
        } else {
            toast("PUT GAME FILES IN FOLDER");
            logLine(true, "Missing game data for TH%02d in %s", game.number, game.folder);
        }
        return;
    }
    logLine(false, "Starting TH%02d (%s) from %s", game.number, core->id, st.firstFile.c_str());
    g_overlay.cancel();
    closeWindow();
    char arg0[] = "TouhouPort";
    char* argv[] = { arg0, nullptr };
    void* state = nullptr;
    const SDL_AppResult r = core->init(&state, 1, argv);
    if (r != SDL_APP_CONTINUE) {
        core->quit(state, r);
        logLine(true, "Core TH%02d init failed", game.number);
        makeLibraryWindow();
        refreshStatus();
        return;
    }
    g_core = core;
    g_coreState = state;
    g_inGame = true;
    g_returnRequested = false;
}

void drawCoreOverlay() {
    int count = 0;
    SDL_Window** windows = SDL_GetWindows(&count);
    if (!windows) return;
    for (int i = 0; i < count; ++i) {
        SDL_Window* win = windows[i];
        if (!win) continue;
        SDL_Renderer* ren = SDL_GetRenderer(win);
        if (!ren) continue;
        int w = 0, h = 0;
        SDL_GetWindowSize(win, &w, &h);
        if (w > 0 && h > 0) {
            g_overlay.draw(ren, w, h);
            SDL_RenderPresent(ren);
        }
        break;
    }
    SDL_free(windows);
}

void handleLibraryPointer(float, float ly, bool down) {
    if (!down) return;
    const int idx = tp::hitTestGame(ly, g_ui.scroll);
    if (idx >= 0) {
        if (idx == g_ui.selected) startGame();
        else g_ui.selected = idx;
    } else if (ly >= tp::contentBottom()) {
        startGame();
    }
}

} // namespace

SDL_AppResult SDL_AppInit(void** appstate, int argc, char** argv) {
    (void)appstate; (void)argc; (void)argv;
    SDL_SetAppMetadata("TouhouPort", "1.0.0", "com.touhouport.app");
    SDL_SetHint(SDL_HINT_APP_NAME, "TouhouPort");
    if (!SDL_Init(SDL_INIT_VIDEO | SDL_INIT_GAMEPAD)) {
        SDL_Log("SDL_Init failed: %s", SDL_GetError());
        return SDL_APP_FAILURE;
    }
    g_docs = tp::documentsPath();
    g_debugLog = std::fopen((g_docs + "/debug.log").c_str(), "a");
    g_errorLog = std::fopen((g_docs + "/error.log").c_str(), "a");
    logLine(false, "TouhouPort started; Documents: %s", g_docs.c_str());
    g_overlay.load(g_docs);
    tp::registerCores();
    logLine(false, "Native cores built in: %zu", tp::registeredCores().size());
    makeLibraryWindow();
    refreshStatus();
    return g_renderer ? SDL_APP_CONTINUE : SDL_APP_FAILURE;
}

SDL_AppResult SDL_AppIterate(void* appstate) {
    (void)appstate;
    if (g_inGame && g_core) {
        if (g_returnRequested || g_overlay.takeMenuRequest()) {
            logLine(false, "Returning to library");
            exitGame(SDL_APP_SUCCESS);
            return SDL_APP_CONTINUE;
        }
        g_overlay.syncKeys(g_core, g_coreState);
        const SDL_AppResult r = g_core->iterate(g_coreState);
        if (r != SDL_APP_CONTINUE) {
            if (r == SDL_APP_FAILURE)
                logLine(true, "Core TH%02d failed during play", g_core->number);
            exitGame(r);
            return SDL_APP_CONTINUE;
        }
        drawCoreOverlay();
        return SDL_APP_CONTINUE;
    }
    if (!g_renderer) return SDL_APP_FAILURE;
    if (g_ui.messageUntil > 0 && SDL_GetTicks() / 1000.0 > g_ui.messageUntil)
        g_ui.message.clear();
    tp::drawLibrary(g_renderer, g_ui, g_status, g_docs);
    SDL_RenderPresent(g_renderer);
    return SDL_APP_CONTINUE;
}

SDL_AppResult SDL_AppEvent(void* appstate, SDL_Event* event) {
    (void)appstate;
    trackBackTap(*event);
    if (g_inGame && g_core) {
        const bool home =
            (event->type == SDL_EVENT_KEY_DOWN && event->key.scancode == SDL_SCANCODE_F1) ||
            (event->type == SDL_EVENT_GAMEPAD_BUTTON_DOWN &&
             event->gbutton.button == SDL_GAMEPAD_BUTTON_GUIDE);
        if (home) {
            g_returnRequested = true;
            return SDL_APP_CONTINUE;
        }
        if (event->type == SDL_EVENT_FINGER_DOWN ||
            event->type == SDL_EVENT_FINGER_UP ||
            event->type == SDL_EVENT_FINGER_MOTION ||
            event->type == SDL_EVENT_FINGER_CANCELED) {
            int w = 0, h = 0;
            SDL_Window* win = SDL_GetWindowFromEvent(event);
            if (!win) {
                int count = 0;
                SDL_Window** wins = SDL_GetWindows(&count);
                if (wins) { if (count > 0) win = wins[0]; SDL_free(wins); }
            }
            if (!win) return SDL_APP_CONTINUE;
            SDL_GetWindowSize(win, &w, &h);
            const float px = event->tfinger.x * w;
            const float py = event->tfinger.y * h;
            const SDL_FingerID id = event->tfinger.fingerID;
            const bool owned = g_overlay.ownsFinger(id);
            if (event->type == SDL_EVENT_FINGER_DOWN) {
                const bool overlayOwns = g_overlay.fingerDown(id, px, py, w, h);
                if (g_backTapCandidate &&
                    (g_overlay.ownsFinger(g_backTapFingers[0]) ||
                     g_overlay.ownsFinger(g_backTapFingers[1])))
                    cancelBackTap();
                if (overlayOwns)
                    return SDL_APP_CONTINUE;
            } else if (event->type == SDL_EVENT_FINGER_UP ||
                       event->type == SDL_EVENT_FINGER_CANCELED) {
                g_overlay.fingerUp(id);
                if (owned) return SDL_APP_CONTINUE;
            } else {
                g_overlay.fingerMotion(id, px, py, w, h);
                if (owned) return SDL_APP_CONTINUE;
            }
        }
        return g_core->event(g_coreState, event);
    }

    switch (event->type) {
    case SDL_EVENT_QUIT:
        return SDL_APP_SUCCESS;
    case SDL_EVENT_KEY_DOWN:
        switch (event->key.scancode) {
        case SDL_SCANCODE_UP: case SDL_SCANCODE_W: selectRelative(-1); break;
        case SDL_SCANCODE_DOWN: case SDL_SCANCODE_S: selectRelative(1); break;
        case SDL_SCANCODE_RETURN: case SDL_SCANCODE_SPACE: case SDL_SCANCODE_Z:
            startGame(); break;
        case SDL_SCANCODE_ESCAPE: return SDL_APP_SUCCESS;
        default: break;
        }
        break;
    case SDL_EVENT_GAMEPAD_BUTTON_DOWN:
        switch (event->gbutton.button) {
        case SDL_GAMEPAD_BUTTON_DPAD_UP: selectRelative(-1); break;
        case SDL_GAMEPAD_BUTTON_DPAD_DOWN: selectRelative(1); break;
        case SDL_GAMEPAD_BUTTON_SOUTH: case SDL_GAMEPAD_BUTTON_START:
            startGame(); break;
        case SDL_GAMEPAD_BUTTON_EAST: case SDL_GAMEPAD_BUTTON_BACK:
            return SDL_APP_SUCCESS;
        default: break;
        }
        break;
    case SDL_EVENT_MOUSE_WHEEL:
        g_ui.scroll -= event->wheel.y * 24.0f;
        clampScroll();
        break;
    case SDL_EVENT_MOUSE_BUTTON_DOWN: {
        float lx, ly;
        toLogical(static_cast<float>(event->button.x), static_cast<float>(event->button.y), lx, ly);
        handleLibraryPointer(lx, ly, true);
        break;
    }
    case SDL_EVENT_FINGER_DOWN: {
        int w = 0, h = 0;
        SDL_GetWindowSize(g_window, &w, &h);
        float lx, ly;
        toLogical(event->tfinger.x * w, event->tfinger.y * h, lx, ly);
        g_lastFingerY = ly;
        if (g_activeFingers == 1) handleLibraryPointer(lx, ly, true);
        break;
    }
    case SDL_EVENT_FINGER_MOTION: {
        int w = 0, h = 0;
        SDL_GetWindowSize(g_window, &w, &h);
        float lx, ly;
        toLogical(event->tfinger.x * w, event->tfinger.y * h, lx, ly);
        if (g_lastFingerY >= 0.0f) g_ui.scroll -= (ly - g_lastFingerY);
        g_lastFingerY = ly;
        clampScroll();
        break;
    }
    default: break;
    }
    return SDL_APP_CONTINUE;
}

void SDL_AppQuit(void* appstate, SDL_AppResult result) {
    (void)appstate;
    if (g_inGame && g_core) {
        g_overlay.releaseKeys(g_core, g_coreState);
        g_core->quit(g_coreState, result);
    }
    closeWindow();
    if (g_debugLog) std::fclose(g_debugLog);
    if (g_errorLog) std::fclose(g_errorLog);
    g_debugLog = nullptr;
    g_errorLog = nullptr;
}
