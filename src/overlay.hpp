#pragma once

#include <SDL3/SDL.h>

#include <cstdint>
#include <string>

#include "cores.hpp"

namespace tp {

// Merged hardware + on-screen keyboard state for native cores that poll
// SDL_GetKeyboardState() instead of processing key events.
const bool* overlayKeyboardState(int* numKeys);

enum class ControlMode { Joystick, Dpad };

struct OverlayConfig {
    ControlMode mode = ControlMode::Joystick;
    bool autoFire = true;
};

// Native on-screen game controls. Translates touch into synthetic SDL key
// events that upstream cores already understand (arrows, Z, X, LShift, Esc).
class Overlay {
    friend const bool* overlayKeyboardState(int* numKeys);

public:
    void load(const std::string& docs);
    void save(const std::string& docs) const;

    bool fingerDown(SDL_FingerID id, float x, float y, int winW, int winH);
    void fingerUp(SDL_FingerID id);
    void fingerMotion(SDL_FingerID id, float x, float y, int winW, int winH);
    void cancel();

    // Send synthetic key down/up events through the active core's event hook.
    void syncKeys(const GameCore* core, void* coreState);
    void releaseKeys(const GameCore* core, void* coreState);
    void draw(SDL_Renderer* ren, int winW, int winH) const;

    bool takeMenuRequest();
    bool ownsFinger(SDL_FingerID id) const;

private:
    bool menuRequested_ = false;

    struct Button {
        int x = 0, y = 0, w = 0, h = 0;
        bool pressed = false;
        SDL_FingerID finger = 0;
    };

    enum ButtonId { BTN_FOCUS, BTN_BOMB, BTN_FIRE, BTN_AUTO, BTN_MODE, BTN_MENU, BTN_COUNT };

    void layout(int winW, int winH) const;
    bool hitButton(ButtonId id, float x, float y, int winW, int winH) const;
    void toggle(ButtonId id);
    void setKey(const GameCore* core, void* coreState, SDL_Scancode key, bool down);
    void applyVirtualKeys(bool* state, int count) const;

    OverlayConfig cfg_;
    std::string docs_;
    float joyX_ = 0.0f, joyY_ = 0.0f;
    SDL_FingerID joyFinger_ = 0;
    mutable float joyCx_ = 0.0f, joyCy_ = 0.0f;
    bool dpad_[4] = { false, false, false, false }; // up, down, left, right
    bool bombPulse_ = false;
    bool prevKeys_[8] = {};
    mutable Button buttons_[BTN_COUNT];
    mutable int layoutW_ = 0, layoutH_ = 0;
};

} // namespace tp
