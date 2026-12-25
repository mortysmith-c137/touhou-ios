#include "cores.hpp"

namespace tp {

std::vector<const GameCore*>& registeredCores() {
    static std::vector<const GameCore*> cores;
    return cores;
}

const GameCore* coreForGame(int number) {
    for (const GameCore* core : registeredCores())
        if (core->number == number) return core;
    return nullptr;
}

} // namespace tp
