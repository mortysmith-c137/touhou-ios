#pragma once

#include <SDL3/SDL.h>

#include <vector>

namespace tp {

// An upstream game core, isolated by tools/build_cores.py into its own namespace.
// Each core owns its own SDL window/renderer while active.
struct GameCore {
    int number;
    const char* id;
    SDL_AppResult (*init)(void** appstate, int argc, char** argv);
    SDL_AppResult (*iterate)(void* appstate);
    SDL_AppResult (*event)(void* appstate, SDL_Event* event);
    void (*quit)(void* appstate, SDL_AppResult result);
};

// Implemented by the generated cores_generated.cpp from tools/build_cores.py.
void registerCores();
std::vector<const GameCore*>& registeredCores();
const GameCore* coreForGame(int number);

} // namespace tp
