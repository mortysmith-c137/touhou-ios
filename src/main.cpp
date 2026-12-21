#include <SDL.h>
#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdlib>
#include <filesystem>
#include <string>
#include <vector>
#include "pbg3.hpp"
#include "stb_easy_font.h"

namespace fs = std::filesystem;
static const int W = 384, H = 720;
static const int GW = 384, GH = 448;
static const float PI = 3.14159265f;

// ---------------------------------------------------------------- log / tarama
static std::vector<std::string> g_log;
static void logLine(const std::string& s) { SDL_Log("%s", s.c_str()); g_log.push_back(s); }

static std::string documentsDir() {
    #ifdef __APPLE__
    const char* home = getenv("HOME");
    if (home) return std::string(home) + "/Documents";
    #endif
    return ".";
}

static void scanArchives() {
    g_log.clear();
    std::string dir = documentsDir();
    logLine("Klasor: " + dir);
    int found = 0, pbg3 = 0;
    try {
        std::vector<fs::path> files;
        for (auto& p : fs::directory_iterator(dir))
            if (p.is_regular_file()) files.push_back(p.path());
            logLine("Toplam dosya: " + std::to_string(files.size()));
        for (auto& path : files) {
            std::string ext = path.extension().string();
            for (auto& c : ext) c = (char)tolower((unsigned char)c);
            if (ext != ".dat") continue;
            found++;
            std::string name = path.filename().string();
            Pbg3Archive a;
            if (!a.open(path.string())) { logLine("[-] " + name + " : PBG3 degil"); continue; }
            pbg3++;
            int ok = 0, chkOk = 0;
            for (auto& e : a.entries()) {
                std::vector<uint8_t> out;
                if (a.extract(e, out)) {
                    ok++;
                    uint32_t sum = 0;
                    for (uint8_t c : out) sum += c;
                    if (sum == e.checksum) chkOk++;
                }
            }
            logLine("[+] " + name);
            logLine("    dosya:" + std::to_string(a.entries().size()) +
            " cikarilan:" + std::to_string(ok) + " chk:" + std::to_string(chkOk));
            int shown = 0;
            for (auto& e : a.entries()) {
                if (shown++ >= 6) { logLine("    ..."); break; }
                logLine("    " + e.name + " " + std::to_string(e.size));
            }
        }
    } catch (...) { logLine("Klasor taranamadi"); }
    logLine("");
    logLine(".dat: " + std::to_string(found) + "  PBG3: " + std::to_string(pbg3));
}

// ---------------------------------------------------------------- cizim
static void drawText(SDL_Renderer* ren, float x, float y, const std::string& s,
                     float scale, Uint8 r, Uint8 g, Uint8 b) {
    static char buf[100000];
    struct V { float x, y, z; unsigned char c[4]; };
    int quads = stb_easy_font_print(0, 0, (char*)s.c_str(), nullptr, buf, sizeof(buf));
    V* v = (V*)buf;
    SDL_SetRenderDrawColor(ren, r, g, b, 255);
    for (int i = 0; i < quads; i++) {
        SDL_FRect q{ x + v[i * 4].x * scale, y + v[i * 4].y * scale,
            (v[i * 4 + 2].x - v[i * 4].x) * scale,
            (v[i * 4 + 2].y - v[i * 4].y) * scale };
            SDL_RenderFillRectF(ren, &q);
    }
                     }

                     static float textWidth(const std::string& s, float scale) {
                         return stb_easy_font_width((char*)s.c_str()) * scale;
                     }

                     // Daireleri tek SDL_RenderGeometry cagrisinda ciz
                     struct Batch {
                         std::vector<SDL_Vertex> v;
                         std::vector<int> idx;
                         void circle(float x, float y, float r, SDL_Color c, int seg = 10) {
                             int base = (int)v.size();
                             SDL_Vertex center{ {x, y}, c, {0, 0} };
                             v.push_back(center);
                             for (int i = 0; i < seg; i++) {
                                 float a = 2 * PI * i / seg;
                                 SDL_Vertex p{ {x + cosf(a) * r, y + sinf(a) * r}, c, {0, 0} };
                                 v.push_back(p);
                             }
                             for (int i = 0; i < seg; i++) {
                                 idx.push_back(base);
                                 idx.push_back(base + 1 + i);
                                 idx.push_back(base + 1 + (i + 1) % seg);
                             }
                         }
                         void rect(float x, float y, float w, float h, SDL_Color c) {
                             int base = (int)v.size();
                             v.push_back({ {x, y}, c, {0, 0} });
                             v.push_back({ {x + w, y}, c, {0, 0} });
                             v.push_back({ {x + w, y + h}, c, {0, 0} });
                             v.push_back({ {x, y + h}, c, {0, 0} });
                             int t[6] = { 0, 1, 2, 0, 2, 3 };
                             for (int i : t) idx.push_back(base + i);
                         }
                         void flush(SDL_Renderer* ren) {
                             if (!v.empty())
                                 SDL_RenderGeometry(ren, nullptr, v.data(), (int)v.size(), idx.data(), (int)idx.size());
                             v.clear(); idx.clear();
                         }
                     };

                     // ---------------------------------------------------------------- oyun
                     struct Bullet { float x, y, vx, vy, r; };
                     struct Shot   { float x, y, vy; };
                     struct Enemy  { float x, y, vx, vy; int hp, maxhp, t; bool boss; float hw, hh; };

                     struct Game {
                         std::vector<Bullet> bullets;
                         std::vector<Shot> shots;
                         std::vector<Enemy> enemies;
                         float px, py;
                         int frame, lives, bombs, score;
                         int invuln, bombT, shootT, deadT;
                         bool over, cleared, bossSpawned;
                         unsigned rng = 12345;

                         int rnd() { rng = rng * 1664525u + 1013904223u; return (int)(rng >> 8) & 0xFFFF; }

                         void reset() {
                             bullets.clear(); shots.clear(); enemies.clear();
                             px = GW / 2.f; py = GH - 50.f;
                             frame = 0; lives = 3; bombs = 3; score = 0;
                             invuln = 90; bombT = 0; shootT = 0; deadT = 0;
                             over = cleared = bossSpawned = false;
                             rng = 12345;
                         }

                         void addBullet(float x, float y, float ang, float spd, float r = 4.f) {
                             if (bullets.size() > 2500) return;
                             bullets.push_back({ x, y, cosf(ang) * spd, sinf(ang) * spd, r });
                         }
                         float aim(float x, float y) { return atan2f(py - y, px - x); }

                         void enemyLogic(Enemy& e) {
                             if (!e.boss) {
                                 e.x += sinf(e.t * 0.05f) * 1.2f + e.vx;
                                 e.y += e.vy;
                                 if (e.t % 70 == 30 && e.y > 20) {
                                     float a = aim(e.x, e.y);
                                     for (int i = -1; i <= 1; i++) addBullet(e.x, e.y, a + i * 0.25f, 2.2f);
                                 }
                                 return;
                             }
                             // boss
                             if (e.t < 60) { e.y += (100 - e.y) * 0.05f; return; }
                             e.x = GW / 2.f + sinf(e.t * 0.012f) * 110.f;
                             float ratio = (float)e.hp / e.maxhp;
                             int t = e.t - 60;
                             if (ratio > 0.66f) {                       // faz 1: dönen halka
                                 if (t % 40 == 0) {
                                     float off = t * 0.07f;
                                     for (int i = 0; i < 20; i++) addBullet(e.x, e.y, off + i * 2 * PI / 20, 1.8f, 5.f);
                                 }
                             } else if (ratio > 0.33f) {                // faz 2: spiral
                                 if (t % 4 == 0)
                                     for (int k = 0; k < 3; k++)
                                         addBullet(e.x, e.y, t * 0.11f + k * 2 * PI / 3, 2.2f);
                             } else {                                   // faz 3: yelpaze + halka
                                 if (t % 25 == 0) {
                                     float a = aim(e.x, e.y);
                                     for (int i = -4; i <= 4; i++) addBullet(e.x, e.y, a + i * 0.14f, 2.8f);
                                 }
                                 if (t % 90 == 0)
                                     for (int i = 0; i < 28; i++) addBullet(e.x, e.y, i * 2 * PI / 28, 1.5f, 5.f);
                             }
                         }

                         void update(float joyX, float joyY, bool focus, bool autofire, bool shootHeld,
                                     float dragDX, float dragDY, bool useJoy, bool& bombReq) {
                             if (over || cleared) { deadT++; return; }
                             frame++;

                             // --- hareket
                             float spd = focus ? 1.8f : 3.8f;
                             if (useJoy) { px += joyX * spd; py += joyY * spd; }
                             else { float s = focus ? 0.5f : 1.0f; px += dragDX * s; py += dragDY * s; }
                             px = std::clamp(px, 8.f, GW - 8.f);
                             py = std::clamp(py, 12.f, GH - 12.f);

                             // --- bomba
                             if (bombReq && bombT == 0 && bombs > 0) {
                                 bombs--; bombT = 150; invuln = std::max(invuln, 160);
                                 bullets.clear();
                             }
                             bombReq = false;
                             if (bombT > 0) {
                                 bombT--;
                                 bullets.clear();
                                 for (auto& e : enemies) e.hp -= e.boss ? 2 : 6;
                             }

                             // --- atis
                             if (shootT > 0) shootT--;
                             if ((autofire || shootHeld) && shootT == 0) {
                                 shootT = 4;
                                 if (focus) { shots.push_back({ px - 4, py - 14, -14 }); shots.push_back({ px + 4, py - 14, -14 }); }
                                 else { for (int i = -1; i <= 1; i++) shots.push_back({ px + i * 10.f, py - 14, -13 }); }
                             }
                             for (auto& s : shots) s.y += s.vy;
                             shots.erase(std::remove_if(shots.begin(), shots.end(),
                                                        [](const Shot& s) { return s.y < -20; }), shots.end());

                             // --- dusman spawn
                             if (frame < 1500 && frame % 45 == 0) {
                                 Enemy e{ 40.f + rnd() % 300, -20.f, ((rnd() % 3) - 1) * 0.3f, 1.2f, 6, 6, 0, false, 14, 14 };
                                 enemies.push_back(e);
                             }
                             if (frame == 1700 && !bossSpawned) {
                                 bossSpawned = true;
                                 enemies.push_back({ GW / 2.f, -40.f, 0, 0, 500, 500, 0, true, 30, 30 });
                             }

                             // --- dusman guncelle + vurulma
                             for (auto& e : enemies) {
                                 e.t++;
                                 enemyLogic(e);
                                 for (auto& s : shots) {
                                     if (s.y < -100) continue;
                                     if (fabsf(s.x - e.x) < e.hw && fabsf(s.y - e.y) < e.hh) { e.hp -= 1; s.y = -1000; }
                                 }
                             }
                             shots.erase(std::remove_if(shots.begin(), shots.end(),
                                                        [](const Shot& s) { return s.y < -100; }), shots.end());
                             for (auto& e : enemies) if (e.hp <= 0) { score += e.boss ? 50000 : 100; if (e.boss) cleared = true; }
                             enemies.erase(std::remove_if(enemies.begin(), enemies.end(), [](const Enemy& e) {
                                 return e.hp <= 0 || e.y > GH + 30 || e.x < -40 || e.x > GW + 40; }), enemies.end());

                             // --- mermiler + carpisma
                             if (invuln > 0) invuln--;
                             bool hit = false;
                             for (auto& b : bullets) {
                                 b.x += b.vx; b.y += b.vy;
                                 if (invuln == 0) {
                                     float dx = b.x - px, dy = b.y - py, rr = b.r + 2.5f;
                                     if (dx * dx + dy * dy < rr * rr) hit = true;
                                 }
                             }
                             bullets.erase(std::remove_if(bullets.begin(), bullets.end(), [](const Bullet& b) {
                                 return b.x < -20 || b.x > GW + 20 || b.y < -20 || b.y > GH + 20; }), bullets.end());
                             if (hit) {
                                 lives--; bombs = 3; invuln = 150; bullets.clear();
                                 px = GW / 2.f; py = GH - 50.f;
                                 if (lives < 0) { over = true; deadT = 0; }
                             }
                             score += 1;
                                     }
                     };

                     // ---------------------------------------------------------------- dokunmatik
                     enum Role { R_JOY, R_DRAG, R_BOMB, R_FOCUS, R_UI };
                     struct Touch { SDL_FingerID id; int role; float lx, ly, cx, cy, moved; };

                     struct CircleBtn { float x, y, r; };
                     static const CircleBtn BOMB_BTN{ 310, 580, 44 };
                     static const CircleBtn FOCUS_BTN{ 310, 670, 38 };
                     static const SDL_FRect EXIT_BTN{ 296, 454, 82, 30 };
                     static const float JOY_R = 55.f;

                     static bool inCircle(const CircleBtn& c, float x, float y) {
                         float dx = x - c.x, dy = y - c.y; return dx * dx + dy * dy <= c.r * c.r;
                     }
                     static bool inRect(const SDL_FRect& r, float x, float y) {
                         return x >= r.x && x <= r.x + r.w && y >= r.y && y <= r.y + r.h;
                     }

                     int main(int, char**) {
                         if (SDL_Init(SDL_INIT_VIDEO | SDL_INIT_AUDIO | SDL_INIT_GAMECONTROLLER) != 0) return 1;
                         SDL_Window* win = SDL_CreateWindow("TouhouPort",
                                                            SDL_WINDOWPOS_CENTERED, SDL_WINDOWPOS_CENTERED, W, H,
                                                            SDL_WINDOW_SHOWN | SDL_WINDOW_ALLOW_HIGHDPI | SDL_WINDOW_FULLSCREEN);
                         SDL_Renderer* ren = SDL_CreateRenderer(win, -1,
                                                                SDL_RENDERER_ACCELERATED | SDL_RENDERER_PRESENTVSYNC);
                         SDL_RenderSetLogicalSize(ren, W, H);
                         SDL_SetRenderDrawBlendMode(ren, SDL_BLENDMODE_BLEND);

                         enum Mode { MENU, GAME, LOGV } mode = MENU;
                         bool useJoy = true, autofire = true, showHitbox = false;
                         float scroll = 0;
                         const float lineH = 18.f;

                         Game g; g.reset();
                         std::vector<Touch> touches;
                         float dragDX = 0, dragDY = 0;
                         bool bombReq = false;

                         // menu dugmeleri
                         const int MENU_N = 5;
                         auto menuRect = [](int i) { return SDL_FRect{ 52.f, 200.f + i * 72.f, 280.f, 56.f }; };
                         const SDL_FRect logBack{ 112, H - 70.f, 160, 50 };

                         auto findTouch = [&](SDL_FingerID id) -> Touch* {
                             for (auto& t : touches) if (t.id == id) return &t;
                             return nullptr;
                         };

                         Uint64 prev = SDL_GetPerformanceCounter();
                         const double freq = (double)SDL_GetPerformanceFrequency();
                         double acc = 0;
                         bool running = true;

                         while (running) {
                             SDL_Event e;
                             while (SDL_PollEvent(&e)) {
                                 if (e.type == SDL_QUIT) { running = false; continue; }
                                 if (e.type != SDL_FINGERDOWN && e.type != SDL_FINGERMOTION && e.type != SDL_FINGERUP) continue;
                                 float x = e.tfinger.x * W, y = e.tfinger.y * H;
                                 SDL_FingerID id = e.tfinger.fingerId;

                                 if (e.type == SDL_FINGERDOWN) {
                                     if (mode == MENU) {
                                         for (int i = 0; i < MENU_N; i++) {
                                             if (!inRect(menuRect(i), x, y)) continue;
                                             if (i == 0) { g.reset(); touches.clear(); mode = GAME; }
                                             else if (i == 1) useJoy = !useJoy;
                                             else if (i == 2) autofire = !autofire;
                                             else if (i == 3) showHitbox = !showHitbox;
                                             else if (i == 4) { scanArchives(); scroll = 0; mode = LOGV; }
                                         }
                                     } else if (mode == LOGV) {
                                         touches.push_back({ id, R_UI, x, y, x, y, 0 });
                                     } else { // GAME
                                         if (g.over || g.cleared) { if (g.deadT > 45) mode = MENU; continue; }
                                         if (inRect(EXIT_BTN, x, y)) { mode = MENU; touches.clear(); continue; }
                                         if (inCircle(BOMB_BTN, x, y)) { touches.push_back({ id, R_BOMB, x, y, x, y, 0 }); bombReq = true; }
                                         else if (inCircle(FOCUS_BTN, x, y)) touches.push_back({ id, R_FOCUS, x, y, x, y, 0 });
                                         else if (useJoy) { if (x < 230) touches.push_back({ id, R_JOY, x, y, x, y, 0 }); }
                                         else touches.push_back({ id, R_DRAG, x, y, x, y, 0 });
                                     }
                                 } else if (e.type == SDL_FINGERMOTION) {
                                     Touch* t = findTouch(id);
                                     if (!t) continue;
                                     float dx = x - t->lx, dy = y - t->ly;
                                     t->moved += fabsf(dx) + fabsf(dy);
                                     if (t->role == R_DRAG) { dragDX += dx * 1.3f; dragDY += dy * 1.3f; }
                                     else if (t->role == R_UI) scroll -= dy;
                                     t->lx = x; t->ly = y;
                                 } else { // FINGERUP
                                     Touch* t = findTouch(id);
                                     if (!t) continue;
                                     if (mode == LOGV && t->role == R_UI && t->moved < 12 && inRect(logBack, x, y)) mode = MENU;
                                     touches.erase(std::remove_if(touches.begin(), touches.end(),
                                                                  [&](const Touch& q) { return q.id == id; }), touches.end());
                                 }
                             }

                             // anlik joystick / focus durumu
                             float joyX = 0, joyY = 0; bool focus = false, joyActive = false;
                             float jcx = 0, jcy = 0;
                             for (auto& t : touches) {
                                 if (t.role == R_JOY) {
                                     float dx = t.lx - t.cx, dy = t.ly - t.cy;
                                     float len = sqrtf(dx * dx + dy * dy);
                                     if (len > JOY_R) { // taban parmagi takip etsin
                                         t.cx += dx / len * (len - JOY_R); t.cy += dy / len * (len - JOY_R);
                                         dx = t.lx - t.cx; dy = t.ly - t.cy; len = JOY_R;
                                     }
                                     joyX = dx / JOY_R; joyY = dy / JOY_R;
                                     if (len < 6) { joyX = joyY = 0; }
                                     joyActive = true; jcx = t.cx; jcy = t.cy;
                                 }
                                 if (t.role == R_FOCUS) focus = true;
                             }

                             // sabit 60 Hz mantik
                             Uint64 now = SDL_GetPerformanceCounter();
                             acc += (now - prev) / freq; prev = now;
                             if (acc > 0.1) acc = 0.1;
                             while (acc >= 1.0 / 60.0) {
                                 if (mode == GAME) {
                                     g.update(joyX, joyY, focus, autofire, false, dragDX, dragDY, useJoy, bombReq);
                                     dragDX = dragDY = 0;
                                 }
                                 acc -= 1.0 / 60.0;
                             }

                             // ------------------------------------------------ cizim
                             SDL_RenderSetClipRect(ren, nullptr);
                             SDL_SetRenderDrawColor(ren, 12, 12, 22, 255);
                             SDL_RenderClear(ren);

                             if (mode == MENU) {
                                 std::string title = "TouhouPort";
                                 drawText(ren, (W - textWidth(title, 4)) / 2, 70, title, 4, 255, 200, 220);
                                 drawText(ren, 90, 130, "prototip - gecici grafikler", 1.5f, 160, 160, 190);
                                 std::string labels[MENU_N] = {
                                     "BASLAT",
                                     std::string("KONTROL: ") + (useJoy ? "JOYSTICK" : "SURUKLE"),
                                     std::string("OTO ATES: ") + (autofire ? "ACIK" : "KAPALI"),
                                     std::string("HITBOX: ") + (showHitbox ? "ACIK" : "KAPALI"),
                                     "ARSIVLERI TARA" };
                                     for (int i = 0; i < MENU_N; i++) {
                                         SDL_FRect r = menuRect(i);
                                         SDL_SetRenderDrawColor(ren, i == 0 ? 170 : 40, i == 0 ? 50 : 70, i == 0 ? 90 : 130, 255);
                                         SDL_RenderFillRectF(ren, &r);
                                         drawText(ren, r.x + (r.w - textWidth(labels[i], 2)) / 2, r.y + 18, labels[i], 2, 255, 255, 255);
                                     }
                             } else if (mode == LOGV) {
                                 float maxScroll = fmaxf(0, g_log.size() * lineH - (H - 100));
                                 scroll = std::clamp(scroll, 0.f, maxScroll);
                                 for (size_t i = 0; i < g_log.size(); i++) {
                                     float y = 10 + i * lineH - scroll;
                                     if (y < -lineH || y > H - 80) continue;
                                     const std::string& s = g_log[i];
                                     bool good = s.rfind("[+]", 0) == 0, bad = s.rfind("[-]", 0) == 0;
                                     drawText(ren, 8, y, s, 1.5f, bad ? 255 : (good ? 100 : 220),
                                              bad ? 90 : (good ? 255 : 220), bad ? 90 : (good ? 100 : 220));
                                 }
                                 SDL_SetRenderDrawColor(ren, 40, 90, 160, 255);
                                 SDL_RenderFillRectF(ren, &logBack);
                                 drawText(ren, logBack.x + 50, logBack.y + 16, "GERI", 2, 255, 255, 255);
                             } else {
                                 // oyun alani
                                 SDL_Rect clip{ 0, 0, GW, GH };
                                 SDL_RenderSetClipRect(ren, &clip);
                                 SDL_SetRenderDrawColor(ren, 10, 20, 45, 255);
                                 SDL_RenderFillRect(ren, &clip);
                                 for (int i = 0; i < 30; i++) { // kayan yildizlar
                                     float sx = (i * 97) % GW, sy = fmodf(i * 53 + g.frame * (1.f + (i % 3)), GH);
                                     SDL_SetRenderDrawColor(ren, 80, 90, 140, 255);
                                     SDL_FRect st{ sx, sy, 2, 2 };
                                     SDL_RenderFillRectF(ren, &st);
                                 }
                                 Batch b;
                                 for (auto& s : g.shots) b.rect(s.x - 2, s.y - 8, 4, 12, { 140, 220, 255, 200 });
                                 for (auto& en : g.enemies) {
                                     SDL_Color c = en.boss ? SDL_Color{ 200, 60, 200, 255 } : SDL_Color{ 90, 200, 120, 255 };
                                     b.circle(en.x, en.y, en.hw, c, 16);
                                 }
                                 bool blink = g.invuln > 0 && (g.frame / 4) % 2 == 0;
                                 if (!g.over) {
                                     b.rect(g.px - 8, g.py - 12, 16, 24, blink ? SDL_Color{ 255, 255, 255, 90 } : SDL_Color{ 255, 255, 255, 255 });
                                 }
                                 if (g.bombT > 0) b.circle(g.px, g.py, (150 - g.bombT) * 3.f, { 255, 220, 100, 70 }, 32);
                                 for (auto& bl : g.bullets) {
                                     b.circle(bl.x, bl.y, bl.r + 1, { 255, 60, 80, 255 }, 8);
                                     b.circle(bl.x, bl.y, bl.r - 1, { 255, 230, 230, 255 }, 8);
                                 }
                                 if (!g.over && (focus || showHitbox)) b.circle(g.px, g.py, 3, { 255, 40, 40, 255 }, 8);
                                 b.flush(ren);
                                 for (auto& en : g.enemies) if (en.boss) {
                                     SDL_SetRenderDrawColor(ren, 70, 0, 0, 255);
                                     SDL_FRect bg{ 20, 8, GW - 40.f, 6 }; SDL_RenderFillRectF(ren, &bg);
                                     SDL_SetRenderDrawColor(ren, 255, 80, 80, 255);
                                     SDL_FRect fg{ 20, 8, (GW - 40.f) * en.hp / en.maxhp, 6 }; SDL_RenderFillRectF(ren, &fg);
                                 }
                                 SDL_RenderSetClipRect(ren, nullptr);

                                 // alt panel
                                 SDL_SetRenderDrawColor(ren, 20, 20, 35, 255);
                                 SDL_FRect panel{ 0, (float)GH, (float)W, (float)(H - GH) };
                                 SDL_RenderFillRectF(ren, &panel);
                                 drawText(ren, 8, 456, "SKOR " + std::to_string(g.score), 1.5f, 255, 255, 255);
                                 drawText(ren, 8, 476, "CAN " + std::to_string(std::max(g.lives, 0)) +
                                 "  BOMBA " + std::to_string(g.bombs), 1.5f, 255, 180, 200);
                                 SDL_SetRenderDrawColor(ren, 90, 40, 40, 255);
                                 SDL_RenderFillRectF(ren, &EXIT_BTN);
                                 drawText(ren, EXIT_BTN.x + 18, EXIT_BTN.y + 8, "EXIT", 1.5f, 255, 255, 255);

                                 Batch ui;
                                 ui.circle(BOMB_BTN.x, BOMB_BTN.y, BOMB_BTN.r, { 200, 140, 40, 150 }, 24);
                                 ui.circle(FOCUS_BTN.x, FOCUS_BTN.y, FOCUS_BTN.r, focus ? SDL_Color{ 80, 160, 255, 200 } : SDL_Color{ 50, 100, 180, 130 }, 24);
                                 if (useJoy) {
                                     if (joyActive) {
                                         ui.circle(jcx, jcy, JOY_R, { 255, 255, 255, 40 }, 28);
                                         ui.circle(jcx + joyX * JOY_R, jcy + joyY * JOY_R, 24, { 255, 255, 255, 140 }, 20);
                                     } else ui.circle(110, 600, JOY_R, { 255, 255, 255, 25 }, 28);
                                 }
                                 ui.flush(ren);
                                 drawText(ren, BOMB_BTN.x - 22, BOMB_BTN.y - 6, "BOMB", 1.5f, 255, 255, 255);
                                 drawText(ren, FOCUS_BTN.x - 25, FOCUS_BTN.y - 6, "FOCUS", 1.5f, 255, 255, 255);
                                 if (!useJoy) drawText(ren, 20, 590, "Parmagini surukle", 1.5f, 120, 120, 150);

                                 if (g.over || g.cleared) {
                                     std::string msg = g.cleared ? "TEMIZLENDI!" : "GAME OVER";
                                     drawText(ren, (W - textWidth(msg, 4)) / 2, 180, msg, 4, 255, 255, 255);
                                     if (g.deadT > 45) drawText(ren, 120, 240, "Dokun: menuye don", 1.5f, 200, 200, 200);
                                 }
                             }
                             SDL_RenderPresent(ren);
                         }
                         SDL_DestroyRenderer(ren);
                         SDL_DestroyWindow(win);
                         SDL_Quit();
                         return 0;
                     }
