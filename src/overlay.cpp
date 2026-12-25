#include "overlay.hpp"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>

#include "ui.hpp"

namespace tp {
namespace {

constexpr int KEY_STATE_SIZE = SDL_SCANCODE_COUNT;
constexpr float JOY_RADIUS = 56.0f;
constexpr float JOY_DEAD = 0.16f;

void fillRect(SDL_Renderer* ren, float x, float y, float w, float h, SDL_Color c) {
    SDL_SetRenderDrawColor(ren, c.r, c.g, c.b, c.a);
    SDL_FRect r{ x, y, w, h };
    SDL_RenderFillRect(ren, &r);
}

void fillCircle(SDL_Renderer* ren, float x, float y, float r, SDL_Color c) {
    constexpr int segments = 24;
    SDL_Vertex vertices[segments + 1]{};
    int indices[segments * 3]{};
    vertices[0].position = { x, y };
    vertices[0].color = { c.r / 255.0f, c.g / 255.0f, c.b / 255.0f, c.a / 255.0f };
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

const char* buttonLabel(int id, bool autoFire, ControlMode mode) {
    switch (id) {
    case 0: return "FOCUS";
    case 1: return "BOMB";
    case 2: return "FIRE";
    case 3: return autoFire ? "AUTO" : "MANUAL";
    case 4: return mode == ControlMode::Joystick ? "JOY" : "DPAD";
    default: return "MENU";
    }
}

constexpr int KEY_COUNT = 7;
constexpr SDL_Scancode KEY_MAP[KEY_COUNT] = {
    SDL_SCANCODE_UP, SDL_SCANCODE_DOWN, SDL_SCANCODE_LEFT, SDL_SCANCODE_RIGHT,
    SDL_SCANCODE_Z, SDL_SCANCODE_X, SDL_SCANCODE_LSHIFT
};

} // namespace

static Overlay* g_overlayInstance = nullptr;

const bool* overlayKeyboardState(int* numKeys) {
    static bool merged[KEY_STATE_SIZE];
    const bool* real = SDL_GetKeyboardState(nullptr);
    for (int i = 0; i < KEY_STATE_SIZE; ++i)
        merged[i] = (real && i < KEY_STATE_SIZE) ? real[i] : 0;
    if (g_overlayInstance)
        g_overlayInstance->applyVirtualKeys(merged, KEY_STATE_SIZE);
    if (numKeys) *numKeys = KEY_STATE_SIZE;
    return merged;
}

void Overlay::applyVirtualKeys(bool* state, int count) const {
    for (int i = 0; i < KEY_COUNT; ++i) {
        const int key = static_cast<int>(KEY_MAP[i]);
        if (prevKeys_[i] && key >= 0 && key < count) state[key] = true;
    }
}

void Overlay::load(const std::string& docs) {
    g_overlayInstance = this;
    docs_ = docs;
    const std::string path = docs + "/tp_config.ini";
    if (FILE* f = std::fopen(path.c_str(), "r")) {
        char line[128];
        while (std::fgets(line, sizeof(line), f)) {
            if (std::strncmp(line, "mode=", 5) == 0)
                cfg_.mode = (std::strstr(line, "dpad") != nullptr)
                            ? ControlMode::Dpad : ControlMode::Joystick;
            else if (std::strncmp(line, "autofire=", 9) == 0)
                cfg_.autoFire = (std::atoi(line + 9) != 0);
        }
        std::fclose(f);
    }
}

void Overlay::save(const std::string& docs) const {
    const std::string path = docs + "/tp_config.ini";
    if (FILE* f = std::fopen(path.c_str(), "w")) {
        std::fprintf(f, "mode=%s\nautofire=%d\n",
                     cfg_.mode == ControlMode::Joystick ? "joystick" : "dpad",
                     cfg_.autoFire ? 1 : 0);
        std::fclose(f);
    }
}

void Overlay::layout(int winW, int winH) const {
    if (layoutW_ == winW && layoutH_ == winH) return;
    layoutW_ = winW;
    layoutH_ = winH;
    const float u = std::min(winW, winH) / 800.0f;
    const float bw = 84.0f * u;
    const float bh = 46.0f * u;
    const float gap = 10.0f * u;

    buttons_[BTN_MENU]  = { (int)(winW - 2 * bw - 2 * gap), (int)(12 * u), (int)bw, (int)(34 * u) };
    buttons_[BTN_MODE]  = { (int)(winW - bw - gap), (int)(12 * u), (int)bw, (int)(34 * u) };
    buttons_[BTN_FIRE]  = { (int)(winW - 2 * bw - 2 * gap), (int)(winH - 2 * bh - 3 * gap), (int)bw, (int)bh };
    buttons_[BTN_AUTO]  = { (int)(winW - bw - gap), (int)(winH - 2 * bh - 3 * gap), (int)bw, (int)bh };
    buttons_[BTN_FOCUS] = { (int)(winW - 2 * bw - 2 * gap), (int)(winH - bh - 2 * gap), (int)bw, (int)bh };
    buttons_[BTN_BOMB]  = { (int)(winW - bw - gap), (int)(winH - bh - 2 * gap), (int)bw, (int)bh };

    joyCx_ = 100.0f * u;
    joyCy_ = winH - 110.0f * u;
}

bool Overlay::hitButton(ButtonId id, float x, float y, int winW, int winH) const {
    layout(winW, winH);
    const Button& b = buttons_[id];
    return x >= b.x && x <= b.x + b.w && y >= b.y && y <= b.y + b.h;
}

void Overlay::toggle(ButtonId id) {
    if (id == BTN_AUTO) {
        cfg_.autoFire = !cfg_.autoFire;
        save(docs_);
    } else if (id == BTN_MODE) {
        cfg_.mode = cfg_.mode == ControlMode::Joystick ? ControlMode::Dpad : ControlMode::Joystick;
        save(docs_);
    } else if (id == BTN_MENU) {
        menuRequested_ = true;
    }
}

bool Overlay::fingerDown(SDL_FingerID id, float x, float y, int winW, int winH) {
    layout(winW, winH);
    for (int i = 0; i < BTN_COUNT; ++i) {
        if (!hitButton(static_cast<ButtonId>(i), x, y, winW, winH)) continue;
        Button& b = buttons_[i];
        b.finger = id;
        b.pressed = (i == BTN_FOCUS || i == BTN_BOMB || i == BTN_FIRE);
        if (i == BTN_BOMB) bombPulse_ = true;
        else if (i >= BTN_AUTO) toggle(static_cast<ButtonId>(i));
        return true;
    }

    const float u = std::min(winW, winH) / 800.0f;
    const float dx = x - joyCx_, dy = y - joyCy_;
    const float zone = (cfg_.mode == ControlMode::Joystick ? JOY_RADIUS + 20.0f : 72.0f) * u;
    if (dx * dx + dy * dy <= zone * zone && joyFinger_ == 0) {
        joyFinger_ = id;
        if (cfg_.mode == ControlMode::Joystick) {
            const float r = JOY_RADIUS * u;
            const float len = std::hypot(dx, dy);
            joyX_ = len > 0.001f ? std::clamp(dx / r, -1.0f, 1.0f) : 0.0f;
            joyY_ = len > 0.001f ? std::clamp(dy / r, -1.0f, 1.0f) : 0.0f;
            if (std::hypot(joyX_, joyY_) < JOY_DEAD) { joyX_ = 0.0f; joyY_ = 0.0f; }
        } else {
            const float arm = 36.0f * u;
            dpad_[0] = dy < -arm * 0.5f;
            dpad_[1] = dy > arm * 0.5f;
            dpad_[2] = dx < -arm * 0.5f;
            dpad_[3] = dx > arm * 0.5f;
        }
        return true;
    }
    return false;
}

void Overlay::fingerUp(SDL_FingerID id) {
    for (auto& b : buttons_) {
        if (b.finger == id) { b.finger = 0; b.pressed = false; }
    }
    if (joyFinger_ == id) {
        joyFinger_ = 0;
        joyX_ = joyY_ = 0.0f;
        for (bool& d : dpad_) d = false;
    }
}

void Overlay::fingerMotion(SDL_FingerID id, float x, float y, int winW, int winH) {
    if (joyFinger_ != id) return;
    layout(winW, winH);
    const float u = std::min(winW, winH) / 800.0f;
    const float dx = x - joyCx_, dy = y - joyCy_;
    if (cfg_.mode == ControlMode::Joystick) {
        const float r = JOY_RADIUS * u;
        joyX_ = std::clamp(dx / r, -1.0f, 1.0f);
        joyY_ = std::clamp(dy / r, -1.0f, 1.0f);
        if (std::hypot(joyX_, joyY_) < JOY_DEAD) { joyX_ = 0.0f; joyY_ = 0.0f; }
    } else {
        const float arm = 36.0f * u;
        dpad_[0] = dy < -arm * 0.5f;
        dpad_[1] = dy > arm * 0.5f;
        dpad_[2] = dx < -arm * 0.5f;
        dpad_[3] = dx > arm * 0.5f;
    }
}

void Overlay::cancel() {
    for (auto& b : buttons_) { b.finger = 0; b.pressed = false; }
    joyFinger_ = 0;
    joyX_ = joyY_ = 0.0f;
    for (bool& d : dpad_) d = false;
    bombPulse_ = false;
    for (bool& k : prevKeys_) k = false;
}

bool Overlay::takeMenuRequest() {
    const bool v = menuRequested_;
    menuRequested_ = false;
    return v;
}

bool Overlay::ownsFinger(SDL_FingerID id) const {
    if (id == 0) return false;
    if (id == joyFinger_) return true;
    for (const Button& b : buttons_)
        if (b.finger == id) return true;
    return false;
}

void Overlay::setKey(const GameCore* core, void* coreState, SDL_Scancode key, bool down) {
    SDL_Event e{};
    e.type = down ? SDL_EVENT_KEY_DOWN : SDL_EVENT_KEY_UP;
    e.key.scancode = key;
    e.key.key = SDL_GetKeyFromScancode(key, SDL_KMOD_NONE, true);
    core->event(coreState, &e);
}

void Overlay::releaseKeys(const GameCore* core, void* coreState) {
    for (int i = 0; i < KEY_COUNT; ++i) {
        if (prevKeys_[i]) setKey(core, coreState, KEY_MAP[i], false);
        prevKeys_[i] = false;
    }
}

void Overlay::syncKeys(const GameCore* core, void* coreState) {
    const bool joyPad[4] = {
        joyY_ < -0.35f, joyY_ > 0.35f, joyX_ < -0.35f, joyX_ > 0.35f
    };
    bool want[KEY_COUNT];
    for (int i = 0; i < 4; ++i) want[i] = dpad_[i] || joyPad[i];
    want[4] = cfg_.autoFire || buttons_[BTN_FIRE].pressed;
    want[5] = bombPulse_;
    want[6] = buttons_[BTN_FOCUS].pressed;
    bombPulse_ = false;

    for (int i = 0; i < KEY_COUNT; ++i) {
        if (want[i] != prevKeys_[i]) {
            setKey(core, coreState, KEY_MAP[i], want[i]);
            prevKeys_[i] = want[i];
        }
    }
}

void Overlay::draw(SDL_Renderer* ren, int winW, int winH) const {
    layout(winW, winH);
    const float u = std::min(winW, winH) / 800.0f;
    constexpr SDL_Color panel{ 20, 22, 34, 170 };
    constexpr SDL_Color outline{ 235, 235, 245, 200 };
    constexpr SDL_Color active{ 230, 85, 135, 220 };

    if (cfg_.mode == ControlMode::Joystick) {
        fillCircle(ren, joyCx_, joyCy_, (JOY_RADIUS + 4.0f) * u, panel);
        fillCircle(ren, joyCx_ + joyX_ * JOY_RADIUS * u,
                   joyCy_ + joyY_ * JOY_RADIUS * u, 22.0f * u, active);
    } else {
        const float s = 32.0f * u;
        fillRect(ren, joyCx_ - s, joyCy_ - 3 * s, 2 * s, 6 * s, panel);
        fillRect(ren, joyCx_ - 3 * s, joyCy_ - s, 6 * s, 2 * s, panel);
        const float ox[4] = { 0, 0, -2 * s, 2 * s };
        const float oy[4] = { -2 * s, 2 * s, 0, 0 };
        for (int i = 0; i < 4; ++i)
            if (dpad_[i]) fillRect(ren, joyCx_ + ox[i] - s, joyCy_ + oy[i] - s, 2 * s, 2 * s, active);
    }

    for (int i = 0; i < BTN_COUNT; ++i) {
        const Button& b = buttons_[i];
        SDL_Color col = (b.pressed || (i == BTN_AUTO && cfg_.autoFire)) ? active : panel;
        fillRect(ren, static_cast<float>(b.x), static_cast<float>(b.y),
                 static_cast<float>(b.w), static_cast<float>(b.h), col);
        const char* label = buttonLabel(i, cfg_.autoFire, cfg_.mode);
        const float scale = std::max(0.9f, u * 1.3f);
        drawText(ren, label, b.x + (b.w - textWidth(label, scale)) * 0.5f,
                 b.y + b.h * 0.32f, scale, outline);
    }
}

} // namespace tp
