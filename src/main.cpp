#include <SDL.h>
#include <filesystem>
#include <cstdlib>
#include <string>
#include "pbg3.hpp"

namespace fs = std::filesystem;
static const int W = 384, H = 448;

static std::string documentsDir() {
    #ifdef __APPLE__
    const char* home = getenv("HOME");
    if (home) return std::string(home) + "/Documents";
    #endif
    return ".";
}

int main(int, char**) {
    if (SDL_Init(SDL_INIT_VIDEO | SDL_INIT_AUDIO | SDL_INIT_GAMECONTROLLER) != 0) {
        SDL_Log("SDL_Init: %s", SDL_GetError());
        return 1;
    }
    SDL_Window* win = SDL_CreateWindow("TouhouPort",
                                       SDL_WINDOWPOS_CENTERED, SDL_WINDOWPOS_CENTERED, W, H,
                                       SDL_WINDOW_SHOWN | SDL_WINDOW_ALLOW_HIGHDPI | SDL_WINDOW_FULLSCREEN);
    SDL_Renderer* ren = SDL_CreateRenderer(win, -1,
                                           SDL_RENDERER_ACCELERATED | SDL_RENDERER_PRESENTVSYNC);
    SDL_RenderSetLogicalSize(ren, W, H);

    // --- Oyun dosyalarını tara ---
    int archivesOk = 0;
    std::string dir = documentsDir();
    SDL_Log("Tarama: %s", dir.c_str());
    try {
        for (auto& p : fs::directory_iterator(dir)) {
            if (!p.is_regular_file()) continue;
            std::string ext = p.path().extension().string();
            for (auto& c : ext) c = (char)tolower(c);
            if (ext != ".dat") continue;
            Pbg3Archive a;
            if (a.open(p.path().string())) {
                archivesOk++;
                SDL_Log("PBG3 acildi: %s (%zu dosya)",
                        p.path().filename().string().c_str(), a.entries().size());
                for (auto& e : a.entries())
                    SDL_Log("  %s  (%u bayt)", e.name.c_str(), e.size);
            }
        }
    } catch (...) { SDL_Log("Klasor taranamadi"); }

    // --- Oyuncu ---
    float px = W / 2.f, py = H - 60.f;
    SDL_FingerID moveId = -1; float lastX = 0, lastY = 0;
    const float sens = 1.0f;
    bool running = true;

    while (running) {
        SDL_Event e;
        while (SDL_PollEvent(&e)) {
            if (e.type == SDL_QUIT) running = false;
            else if (e.type == SDL_FINGERDOWN && moveId == -1) {
                moveId = e.tfinger.fingerId;
                lastX = e.tfinger.x; lastY = e.tfinger.y;
            } else if (e.type == SDL_FINGERMOTION && e.tfinger.fingerId == moveId) {
                px += (e.tfinger.x - lastX) * W * sens;
                py += (e.tfinger.y - lastY) * H * sens;
                lastX = e.tfinger.x; lastY = e.tfinger.y;
            } else if (e.type == SDL_FINGERUP && e.tfinger.fingerId == moveId) {
                moveId = -1;
            }
        }
        // Masaüstü testi için klavye
        const Uint8* k = SDL_GetKeyboardState(nullptr);
        float spd = k[SDL_SCANCODE_LSHIFT] ? 2.f : 4.f;
        if (k[SDL_SCANCODE_LEFT])  px -= spd;
        if (k[SDL_SCANCODE_RIGHT]) px += spd;
        if (k[SDL_SCANCODE_UP])    py -= spd;
        if (k[SDL_SCANCODE_DOWN])  py += spd;
        if (px < 8) px = 8; if (px > W - 8) px = W - 8;
        if (py < 8) py = 8; if (py > H - 8) py = H - 8;

        if (archivesOk) SDL_SetRenderDrawColor(ren, 10, 60, 20, 255);
        else            SDL_SetRenderDrawColor(ren, 60, 10, 10, 255);
        SDL_RenderClear(ren);
        SDL_SetRenderDrawColor(ren, 255, 255, 255, 255);
        SDL_FRect r{px - 8, py - 12, 16, 24};
        SDL_RenderFillRectF(ren, &r);
        SDL_RenderPresent(ren);
    }
    SDL_DestroyRenderer(ren);
    SDL_DestroyWindow(win);
    SDL_Quit();
    return 0;
}
