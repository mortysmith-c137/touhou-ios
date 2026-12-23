#include <SDL.h>
#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <deque>
#include <filesystem>
#include <functional>
#include <memory>
#include <string>
#include <unordered_map>
#include <vector>

extern "C" {
    #include "lua.h"
    #include "lauxlib.h"
    #include "lualib.h"
}

#include "pbg3.hpp"
#include "anm.hpp"
#include "stb_easy_font.h"
#include "default_script.hpp"

namespace fs = std::filesystem;

static const int W = 384, H = 720;
static const float PI = 3.14159265f;

static SDL_Window* g_win = nullptr;
static SDL_Renderer* g_ren = nullptr;
static std::string g_docs, g_scripts;
static FILE* g_logf = nullptr;
static std::deque<std::string> g_lines;
static bool g_running = true;
static std::vector<std::unique_ptr<Pbg3Archive>> g_arch;
static std::vector<std::unique_ptr<AnmArchive>> g_anm;
static std::vector<std::vector<SDL_Texture*>> g_anm_textures;
static std::unordered_map<SDL_Keycode, bool> g_keys;

static lua_State* L = nullptr;
static bool g_failed = false;
static std::string g_err;

// ------------------------------------------------------------ log
static void logLine(const std::string& s) {
    SDL_Log("%s", s.c_str());
    g_lines.push_back(s);
    if (g_lines.size() > 400) g_lines.pop_front();
    if (g_logf) { fputs(s.c_str(), g_logf); fputc('\n', g_logf); fflush(g_logf); }
}

static void setErr(const char* m) {
    g_failed = true;
    g_err = m ? m : "bilinmeyen hata";
    logLine("HATA: " + g_err);
}

// ------------------------------------------------------------ cizim (hepsi tek batch, sira korunur)
struct Batch {
    std::vector<SDL_Vertex> v;
    std::vector<int> idx;
    void circle(float x, float y, float r, SDL_Color c, int seg) {
        int base = (int)v.size();
        v.push_back({ {x, y}, c, {0, 0} });
        for (int i = 0; i < seg; i++) {
            float a = 2 * PI * i / seg;
            v.push_back({ {x + cosf(a) * r, y + sinf(a) * r}, c, {0, 0} });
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
};
static Batch g_b;

static void flushB() {
    if (!g_b.v.empty())
        SDL_RenderGeometry(g_ren, nullptr, g_b.v.data(), (int)g_b.v.size(),
                           g_b.idx.data(), (int)g_b.idx.size());
        g_b.v.clear(); g_b.idx.clear();
}
static void maybeFlush() { if (g_b.v.size() > 50000) flushB(); }

static void addText(float x, float y, const char* s, float scale, SDL_Color c) {
    static char buf[60000];
    struct V { float x, y, z; unsigned char c[4]; };
    int quads = stb_easy_font_print(0, 0, (char*)s, nullptr, buf, sizeof(buf));
    V* v = (V*)buf;
    for (int i = 0; i < quads; i++)
        g_b.rect(x + v[i * 4].x * scale, y + v[i * 4].y * scale,
                 (v[i * 4 + 2].x - v[i * 4].x) * scale,
                 (v[i * 4 + 2].y - v[i * 4].y) * scale, c);
        maybeFlush();
}

// ------------------------------------------------------------ Lua API
static Uint8 cb(lua_State* l, int i, double def) {
    double d = luaL_optnumber(l, i, def);
    return (Uint8)std::max(0.0, std::min(255.0, d));
}
static SDL_Color colArg(lua_State* l, int i) {
    return { cb(l, i, 255), cb(l, i + 1, 255), cb(l, i + 2, 255), cb(l, i + 3, 255) };
}
static std::string resolve(const char* p) {
    std::string s = p ? p : "";
    if (s.empty()) return g_docs;
    if (s[0] == '/') return s;
    return g_docs + "/" + s;
}

static int l_rect(lua_State* l) {
    g_b.rect((float)luaL_checknumber(l, 1), (float)luaL_checknumber(l, 2),
             (float)luaL_checknumber(l, 3), (float)luaL_checknumber(l, 4), colArg(l, 5));
    maybeFlush();
    return 0;
}
static int l_circle(lua_State* l) {
    int seg = (int)luaL_optinteger(l, 8, 12);
    g_b.circle((float)luaL_checknumber(l, 1), (float)luaL_checknumber(l, 2),
               (float)luaL_checknumber(l, 3), colArg(l, 4), seg);
    maybeFlush();
    return 0;
}
static int l_text(lua_State* l) {
    const char* s = luaL_checkstring(l, 3);
    addText((float)luaL_checknumber(l, 1), (float)luaL_checknumber(l, 2), s,
            (float)luaL_optnumber(l, 4, 1.5), colArg(l, 5));
    return 0;
}
static int l_textw(lua_State* l) {
    const char* s = luaL_checkstring(l, 1);
    lua_pushnumber(l, stb_easy_font_width((char*)s) * luaL_optnumber(l, 2, 1.5));
    return 1;
}
static int l_clip(lua_State* l) {
    flushB();
    if (lua_gettop(l) < 4) SDL_RenderSetClipRect(g_ren, nullptr);
    else {
        SDL_Rect r{ (int)luaL_checknumber(l, 1), (int)luaL_checknumber(l, 2),
            (int)luaL_checknumber(l, 3), (int)luaL_checknumber(l, 4) };
            SDL_RenderSetClipRect(g_ren, &r);
    }
    return 0;
}
static int l_log(lua_State* l) { logLine(luaL_tolstring(l, 1, nullptr)); return 0; }
static int l_loglines(lua_State* l) {
    lua_newtable(l);
    int i = 1;
    for (auto& s : g_lines) { lua_pushstring(l, s.c_str()); lua_rawseti(l, -2, i++); }
    return 1;
}
static int l_read(lua_State* l) {
    std::string p = resolve(luaL_checkstring(l, 1));
    FILE* f = fopen(p.c_str(), "rb");
    if (!f) { lua_pushnil(l); return 1; }
    fseek(f, 0, SEEK_END); long n = ftell(f); fseek(f, 0, SEEK_SET);
    std::string d((size_t)std::max(0L, n), '\0');
    size_t rd = n > 0 ? fread(&d[0], 1, (size_t)n, f) : 0;
    fclose(f);
    lua_pushlstring(l, d.data(), rd);
    return 1;
}
static int l_write(lua_State* l) {
    std::string p = resolve(luaL_checkstring(l, 1));
    size_t n; const char* d = luaL_checklstring(l, 2, &n);
    FILE* f = fopen(p.c_str(), "wb");
    if (!f) { lua_pushboolean(l, 0); return 1; }
    fwrite(d, 1, n, f); fclose(f);
    lua_pushboolean(l, 1);
    return 1;
}
static int l_listdir(lua_State* l) {
    std::string dir = resolve(luaL_optstring(l, 1, ""));
    lua_newtable(l);
    int i = 1;
    try {
        std::error_code ec;
        std::vector<fs::directory_entry> es;
        for (auto& p : fs::directory_iterator(dir, ec)) es.push_back(p);
        std::sort(es.begin(), es.end(), [](auto& a, auto& b) { return a.path() < b.path(); });
        for (auto& p : es) {
            std::error_code e2;
            bool isDir = p.is_directory(e2);
            lua_newtable(l);
            lua_pushstring(l, p.path().filename().string().c_str()); lua_setfield(l, -2, "name");
            lua_pushinteger(l, isDir ? 0 : (lua_Integer)p.file_size(e2)); lua_setfield(l, -2, "size");
            lua_pushboolean(l, isDir); lua_setfield(l, -2, "dir");
            lua_rawseti(l, -2, i++);
        }
    } catch (...) {}
    return 1;
}
static int l_find(lua_State* l) {
    const char* extArg = luaL_optstring(l, 1, "");
    std::string ext = extArg ? extArg : "";
    std::transform(ext.begin(), ext.end(), ext.begin(), [](unsigned char c) {
        return (char)std::tolower(c);
    });
    if (!ext.empty() && ext[0] != '.') ext.insert(ext.begin(), '.');

    lua_newtable(l);
    int i = 1;
    std::error_code ec;
    fs::recursive_directory_iterator it(g_docs, ec), end;
    for (; !ec && it != end; it.increment(ec)) {
        if (ec) break;
        if (it->is_directory(ec)) continue;
        std::string found = it->path().filename().string();
        std::string lower = found;
        std::transform(lower.begin(), lower.end(), lower.begin(), [](unsigned char c) {
            return (char)std::tolower(c);
        });
        if (!ext.empty() && lower.size() >= ext.size() &&
            lower.compare(lower.size() - ext.size(), ext.size(), ext) != 0)
            continue;
        lua_newtable(l);
        lua_pushstring(l, found.c_str()); lua_setfield(l, -2, "name");
        lua_pushstring(l, it->path().lexically_relative(g_docs).generic_string().c_str());
        lua_setfield(l, -2, "path");
        std::error_code e2;
        lua_pushinteger(l, (lua_Integer)it->file_size(e2)); lua_setfield(l, -2, "size");
        lua_rawseti(l, -2, i++);
    }
    return 1;
}
static int l_exists(lua_State* l) {
    std::string p = resolve(luaL_checkstring(l, 1));
    std::error_code ec;
    lua_pushboolean(l, fs::exists(p, ec));
    return 1;
}
static int l_sum(lua_State* l) {
    size_t n; const unsigned char* d = (const unsigned char*)luaL_checklstring(l, 1, &n);
    uint32_t s = 0;
    for (size_t i = 0; i < n; i++) s += d[i];
    lua_pushinteger(l, s);
    return 1;
}
static int l_pbg3_open(lua_State* l) {
    auto a = std::make_unique<Pbg3Archive>();
    if (!a->open(resolve(luaL_checkstring(l, 1)))) { lua_pushnil(l); return 1; }
    lua_pushinteger(l, (lua_Integer)g_arch.size() + 1);
    lua_newtable(l);
    int i = 1;
    for (auto& e : a->entries()) {
        lua_newtable(l);
        lua_pushstring(l, e.name.c_str()); lua_setfield(l, -2, "name");
        lua_pushinteger(l, e.size); lua_setfield(l, -2, "size");
        lua_pushinteger(l, e.checksum); lua_setfield(l, -2, "sum");
        lua_rawseti(l, -2, i++);
    }
    g_arch.push_back(std::move(a));
    return 2;
}
static int l_pbg_format(lua_State* l) {
    int h = (int)luaL_checkinteger(l, 1);
    if (h < 1 || h > (int)g_arch.size()) { lua_pushnil(l); return 1; }
    lua_pushstring(l, g_arch[h - 1]->format().c_str());
    return 1;
}
static int l_pbg3_get(lua_State* l) {
    int h = (int)luaL_checkinteger(l, 1), i = (int)luaL_checkinteger(l, 2);
    if (h < 1 || h > (int)g_arch.size()) { lua_pushnil(l); return 1; }
    auto& a = *g_arch[h - 1];
    if (i < 1 || i > (int)a.entries().size()) { lua_pushnil(l); return 1; }
    std::vector<uint8_t> out;
    if (!a.extract(a.entries()[i - 1], out)) { lua_pushnil(l); return 1; }
    lua_pushlstring(l, (const char*)out.data(), out.size());
    return 1;
}
static int l_pbg3_extract(lua_State* l) {
    int h = (int)luaL_checkinteger(l, 1), i = (int)luaL_checkinteger(l, 2);
    if (h < 1 || h > (int)g_arch.size()) { lua_pushboolean(l, 0); return 1; }
    auto& a = *g_arch[h - 1];
    if (i < 1 || i > (int)a.entries().size()) { lua_pushboolean(l, 0); return 1; }
    std::vector<uint8_t> out;
    if (!a.extract(a.entries()[i - 1], out)) { lua_pushboolean(l, 0); return 1; }

    fs::path rel = fs::u8path(a.entries()[i - 1].name);
    rel = rel.lexically_normal();
    if (rel.is_absolute() || !rel.has_filename()) { lua_pushboolean(l, 0); return 1; }
    std::string safe;
    for (const auto& part : rel) {
        std::string s = part.string();
        if (s == "." || s == "..") continue;
        if (!safe.empty()) safe += "/";
        safe += s;
    }
    if (safe.empty()) { lua_pushboolean(l, 0); return 1; }

    fs::path dst = fs::u8path(g_docs) / "_th6_extracted" / fs::u8path(safe);
    std::error_code ec;
    fs::create_directories(dst.parent_path(), ec);
    FILE* f = fopen(dst.string().c_str(), "wb");
    if (!f) { lua_pushboolean(l, 0); return 1; }
    bool ok = fwrite(out.data(), 1, out.size(), f) == out.size();
    fclose(f);
    lua_pushboolean(l, ok);
    return 1;
}
static int l_pbg3_verify(lua_State* l) {
    int h = (int)luaL_checkinteger(l, 1), i = (int)luaL_checkinteger(l, 2);
    if (h < 1 || h > (int)g_arch.size()) { lua_pushboolean(l, 0); return 1; }
    auto& a = *g_arch[h - 1];
    if (i < 1 || i > (int)a.entries().size()) { lua_pushboolean(l, 0); return 1; }
    lua_pushboolean(l, a.verify(a.entries()[i - 1]));
    return 1;
}
static int l_anm_open(lua_State* l) {
    size_t n = 0;
    const uint8_t* d = (const uint8_t*)luaL_checklstring(l, 1, &n);
    std::vector<uint8_t> bytes(d, d + n);
    auto a = std::make_unique<AnmArchive>();
    if (!a->open(bytes)) { lua_pushnil(l); return 1; }
    lua_pushinteger(l, (lua_Integer)g_anm.size() + 1);
    lua_newtable(l);
    int i = 1;
    for (const auto& e : a->entries()) {
        lua_newtable(l);
        lua_pushstring(l, e.name.c_str()); lua_setfield(l, -2, "name");
        lua_pushinteger(l, e.sprites.size()); lua_setfield(l, -2, "sprites");
        lua_pushinteger(l, e.texture.width); lua_setfield(l, -2, "width");
        lua_pushinteger(l, e.texture.height); lua_setfield(l, -2, "height");
        lua_pushinteger(l, e.texture.format); lua_setfield(l, -2, "format");
        lua_newtable(l);
        int si = 1;
        for (const auto& s : e.sprites) {
            lua_newtable(l);
            lua_pushinteger(l, s.id); lua_setfield(l, -2, "id");
            lua_pushnumber(l, s.x); lua_setfield(l, -2, "x");
            lua_pushnumber(l, s.y); lua_setfield(l, -2, "y");
            lua_pushnumber(l, s.w); lua_setfield(l, -2, "w");
            lua_pushnumber(l, s.h); lua_setfield(l, -2, "h");
            lua_rawseti(l, -2, si++);
        }
        lua_setfield(l, -2, "list");
        lua_rawseti(l, -2, i++);
    }
    g_anm.push_back(std::move(a));
    g_anm_textures.emplace_back();
    auto& textures = g_anm_textures.back();
    for (const auto& e : g_anm.back()->entries()) {
        SDL_Texture* texture = nullptr;
        if (e.texture.width && e.texture.height && !e.texture.rgba.empty()) {
            SDL_Surface* surface = SDL_CreateRGBSurfaceWithFormat(
                0, e.texture.width, e.texture.height, 32, SDL_PIXELFORMAT_RGBA32);
            if (surface) {
                SDL_LockSurface(surface);
                for (uint32_t y = 0; y < e.texture.height; ++y) {
                    Uint32* row = (Uint32*)((uint8_t*)surface->pixels + y * surface->pitch);
                    for (uint32_t x = 0; x < e.texture.width; ++x) {
                        uint32_t p = e.texture.rgba[y * e.texture.width + x];
                        Uint8 r = (Uint8)(p >> 16);
                        Uint8 g = (Uint8)(p >> 8);
                        Uint8 b = (Uint8)p;
                        Uint8 a = (Uint8)(p >> 24);
                        row[x] = SDL_MapRGBA(surface->format, r, g, b, a);
                    }
                }
                SDL_UnlockSurface(surface);
                texture = SDL_CreateTextureFromSurface(g_ren, surface);
                SDL_FreeSurface(surface);
            }
        }
        textures.push_back(texture);
    }
    return 2;
}
static int l_anm_extract(lua_State* l) {
    int h = (int)luaL_checkinteger(l, 1);
    int entry = (int)luaL_checkinteger(l, 2);
    if (h < 1 || h > (int)g_anm.size()) { lua_pushinteger(l, 0); return 1; }
    auto& a = *g_anm[h - 1];
    if (entry < 1 || entry > (int)a.entries().size()) { lua_pushinteger(l, 0); return 1; }
    const auto& e = a.entries()[entry - 1];
    std::string dir = g_docs + "/_th6_extracted/sprites";
    std::string base = e.name.empty() ? "unnamed" : fs::u8path(e.name).filename().string();
    for (char& c : base) if (c == '/' || c == '\\' || c == ':' || c == '*'
        || c == '?' || c == '"' || c == '<' || c == '>' || c == '|') c = '_';
    std::vector<std::string> written;
    a.writeSpriteBmps(e, dir, base, written);
    fs::path full = fs::u8path(g_docs) / "_th6_extracted" / "textures" /
                    (fs::u8path(base).replace_extension(".bmp").string());
    fs::create_directories(full.parent_path());
    if (a.writeBmp(e, full.string())) written.push_back(full.string());
    lua_pushinteger(l, (lua_Integer)written.size());
    return 1;
}
static int l_anm_draw(lua_State* l) {
    int h = (int)luaL_checkinteger(l, 1);
    int entry = (int)luaL_checkinteger(l, 2);
    int sprite = (int)luaL_checkinteger(l, 3);
    float x = (float)luaL_checknumber(l, 4);
    float y = (float)luaL_checknumber(l, 5);
    float scale = (float)luaL_optnumber(l, 6, 1.0);
    if (h < 1 || h > (int)g_anm.size() ||
        h > (int)g_anm_textures.size())
        return 0;
    auto& a = *g_anm[h - 1];
    if (entry < 1 || entry > (int)a.entries().size())
        return 0;
    const auto& e = a.entries()[entry - 1];
    if (sprite < 1 || sprite > (int)e.sprites.size())
        return 0;
    SDL_Texture* tex = g_anm_textures[h - 1][entry - 1];
    if (!tex) return 0;
    const AnmSprite& s = e.sprites[sprite - 1];
    SDL_Rect src{(int)s.x, (int)s.y, (int)s.w, (int)s.h};
    SDL_Rect dst{(int)(x - s.w * scale / 2), (int)(y - s.h * scale / 2),
                 (int)(s.w * scale), (int)(s.h * scale)};
    SDL_SetTextureBlendMode(tex, SDL_BLENDMODE_BLEND);
    SDL_RenderCopy(g_ren, tex, &src, &dst);
    return 0;
}
static int l_key_down(lua_State* l) {
    const char* name = luaL_checkstring(l, 1);
    SDL_Scancode sc = SDL_GetScancodeFromName(name);
    if (sc == SDL_SCANCODE_UNKNOWN) { lua_pushboolean(l, 0); return 1; }
    lua_pushboolean(l, g_keys.find((SDL_Keycode)SDL_GetKeyFromScancode(sc)) != g_keys.end() &&
                       g_keys[(SDL_Keycode)SDL_GetKeyFromScancode(sc)]);
    return 1;
}
static int l_time(lua_State* l) { lua_pushnumber(l, SDL_GetTicks64() / 1000.0); return 1; }
static int l_quit(lua_State*) { g_running = false; return 0; }

static const luaL_Reg API[] = {
    {"rect", l_rect}, {"circle", l_circle}, {"text", l_text}, {"textw", l_textw},
    {"clip", l_clip}, {"log", l_log}, {"log_lines", l_loglines},
    {"read", l_read}, {"write", l_write}, {"listdir", l_listdir}, {"find", l_find},
    {"exists", l_exists}, {"sum", l_sum},
    {"pbg3_open", l_pbg3_open}, {"pbg3_get", l_pbg3_get}, {"pbg3_extract", l_pbg3_extract},
    {"pbg_format", l_pbg_format},
    {"pbg3_verify", l_pbg3_verify},
    {"anm_open", l_anm_open}, {"anm_extract", l_anm_extract}, {"anm_draw", l_anm_draw},
    {"key_down", l_key_down},
    {"time", l_time}, {"quit", l_quit}, {nullptr, nullptr}
};

// ------------------------------------------------------------ Lua yonetimi
static int traceback(lua_State* l) {
    const char* m = lua_tostring(l, 1);
    luaL_traceback(l, l, m ? m : "?", 1);
    return 1;
}
static bool beginCall(const char* name) {
    if (!L || g_failed) return false;
    lua_pushcfunction(L, traceback);
    lua_getglobal(L, name);
    if (!lua_isfunction(L, -1)) { lua_pop(L, 2); return false; }
    return true;
}
static void endCall(int nargs) {
    if (lua_pcall(L, nargs, 0, -(nargs + 2)) != LUA_OK) {
        setErr(lua_tostring(L, -1));
        lua_pop(L, 1);
    }
    lua_pop(L, 1);
}

static void reloadLua() {
    if (L) lua_close(L);
    for (auto& group : g_anm_textures)
        for (SDL_Texture* texture : group)
            if (texture) SDL_DestroyTexture(texture);
    g_anm_textures.clear();
    L = nullptr; g_arch.clear(); g_anm.clear(); g_failed = false; g_err.clear();
    L = luaL_newstate();
    luaL_requiref(L, LUA_GNAME, luaopen_base, 1);       lua_pop(L, 1);
    luaL_requiref(L, LUA_LOADLIBNAME, luaopen_package, 1); lua_pop(L, 1);
    luaL_requiref(L, LUA_COLIBNAME, luaopen_coroutine, 1); lua_pop(L, 1);
    luaL_requiref(L, LUA_TABLIBNAME, luaopen_table, 1); lua_pop(L, 1);
    luaL_requiref(L, LUA_STRLIBNAME, luaopen_string, 1); lua_pop(L, 1);
    luaL_requiref(L, LUA_MATHLIBNAME, luaopen_math, 1); lua_pop(L, 1);
    luaL_requiref(L, LUA_UTF8LIBNAME, luaopen_utf8, 1); lua_pop(L, 1);

    lua_getglobal(L, "package");
    lua_pushstring(L, (g_scripts + "/?.lua").c_str());
    lua_setfield(L, -2, "path");
    lua_pop(L, 1);

    luaL_newlib(L, API);
    lua_pushinteger(L, W); lua_setfield(L, -2, "W");
    lua_pushinteger(L, H); lua_setfield(L, -2, "H");
    lua_pushstring(L, g_docs.c_str()); lua_setfield(L, -2, "docs");
    lua_pushstring(L, g_scripts.c_str()); lua_setfield(L, -2, "scripts");
    lua_setglobal(L, "api");

    std::string mainPath = g_scripts + "/main.lua";
    lua_pushcfunction(L, traceback);
    if (luaL_loadfile(L, mainPath.c_str()) != LUA_OK ||
        lua_pcall(L, 0, 0, -2) != LUA_OK) {
        setErr(lua_tostring(L, -1));
    lua_pop(L, 1);
        } else logLine("main.lua yuklendi");
        lua_pop(L, 1);
}

static uint64_t scriptStamp() {
    uint64_t h = 0;
    try {
        std::error_code ec;
        for (auto& p : fs::directory_iterator(g_scripts, ec)) {
            if (p.path().extension() != ".lua") continue;
            std::error_code e2;
            uint64_t t = (uint64_t)fs::last_write_time(p.path(), e2).time_since_epoch().count();
            uint64_t s = (uint64_t)fs::file_size(p.path(), e2);
            h ^= (t * 1099511628211ULL) ^ (s * 31) ^ std::hash<std::string>()(p.path().filename().string());
        }
    } catch (...) {}
    return h;
}

// ------------------------------------------------------------ dokunma
static void toLogical(float nx, float ny, float& lx, float& ly) {
    int ww, wh; SDL_GetWindowSize(g_win, &ww, &wh);
    float s = std::min((float)ww / W, (float)wh / H);
    float ox = (ww - W * s) / 2, oy = (wh - H * s) / 2;
    lx = (nx * ww - ox) / s;
    ly = (ny * wh - oy) / s;
}

static void drawErrorOverlay() {
    flushB();
    g_b.rect(0, 0, W, H, { 40, 0, 0, 235 });
    addText(8, 8, "SCRIPT HATASI", 2.f, { 255, 120, 120, 255 });
    addText(8, 34, "scripts/main.lua dosyasini duzelt,", 1.3f, { 220, 220, 220, 255 });
    addText(8, 48, "kaydedince otomatik yenilenir.", 1.3f, { 220, 220, 220, 255 });
    float y = 74;
    size_t pos = 0;
    while (pos < g_err.size() && y < H - 10) {
        size_t nl = g_err.find('\n', pos);
        std::string line = g_err.substr(pos, nl == std::string::npos ? std::string::npos : nl - pos);
        for (char& c : line) if (c == '\t') c = ' ';
        pos = nl == std::string::npos ? g_err.size() : nl + 1;
        do {
            std::string part = line.substr(0, 52);
            addText(8, y, part.c_str(), 1.2f, { 255, 200, 200, 255 });
            y += 11;
            line = line.size() > 52 ? line.substr(52) : "";
        } while (!line.empty() && y < H - 10);
    }
    flushB();
}

int main(int, char**) {
    if (SDL_Init(SDL_INIT_VIDEO | SDL_INIT_AUDIO | SDL_INIT_GAMECONTROLLER) != 0) return 1;
    g_win = SDL_CreateWindow("TouhouPort", SDL_WINDOWPOS_CENTERED, SDL_WINDOWPOS_CENTERED,
                             W, H, SDL_WINDOW_SHOWN | SDL_WINDOW_ALLOW_HIGHDPI | SDL_WINDOW_FULLSCREEN);
    g_ren = SDL_CreateRenderer(g_win, -1, SDL_RENDERER_ACCELERATED | SDL_RENDERER_PRESENTVSYNC);
    SDL_RenderSetLogicalSize(g_ren, W, H);
    SDL_SetRenderDrawBlendMode(g_ren, SDL_BLENDMODE_BLEND);

    #ifdef __APPLE__
    const char* home = getenv("HOME");
    g_docs = home ? std::string(home) + "/Documents" : ".";
    #else
    g_docs = ".";
    #endif
    g_scripts = g_docs + "/scripts";
    std::error_code ec;
    fs::create_directories(g_scripts, ec);
    g_logf = fopen((g_docs + "/log.txt").c_str(), "w");
    logLine("Docs: " + g_docs);

    std::string mainPath = g_scripts + "/main.lua";
    if (!fs::exists(mainPath, ec)) {
        FILE* f = fopen(mainPath.c_str(), "wb");
        if (f) { fputs(DEFAULT_MAIN_LUA, f); fclose(f); logLine("Varsayilan main.lua yazildi"); }
    }
    reloadLua();
    uint64_t stamp = scriptStamp();
    int frameNo = 0;

    Uint64 prev = SDL_GetPerformanceCounter();
    const double freq = (double)SDL_GetPerformanceFrequency();
    double acc = 0;

    while (g_running) {
        SDL_Event e;
        while (SDL_PollEvent(&e)) {
            if (e.type == SDL_QUIT) { g_running = false; continue; }
            if (e.type == SDL_KEYDOWN || e.type == SDL_KEYUP) {
                g_keys[e.key.keysym.sym] = e.type == SDL_KEYDOWN;
                if (e.type == SDL_KEYDOWN && !e.key.repeat && beginCall("key")) {
                    lua_pushstring(L, SDL_GetKeyName(e.key.keysym.sym));
                    endCall(1);
                }
                continue;
            }
            const char* kind = nullptr;
            if (e.type == SDL_FINGERDOWN) kind = "down";
            else if (e.type == SDL_FINGERMOTION) kind = "move";
            else if (e.type == SDL_FINGERUP) kind = "up";
            if (!kind) continue;
            float lx, ly; toLogical(e.tfinger.x, e.tfinger.y, lx, ly);
            if (beginCall("touch")) {
                lua_pushstring(L, kind);
                lua_pushinteger(L, (lua_Integer)e.tfinger.fingerId);
                lua_pushnumber(L, lx); lua_pushnumber(L, ly);
                endCall(4);
            }
        }

        if (++frameNo % 30 == 0) {
            uint64_t s = scriptStamp();
            if (s != stamp) { stamp = s; logLine("Script degisti, yenileniyor"); reloadLua(); }
        }

        Uint64 now = SDL_GetPerformanceCounter();
        acc += (now - prev) / freq; prev = now;
        if (acc > 0.1) acc = 0.1;
        while (acc >= 1.0 / 60.0) {
            if (beginCall("update")) endCall(0);
            acc -= 1.0 / 60.0;
        }

        SDL_RenderSetClipRect(g_ren, nullptr);
        SDL_SetRenderDrawColor(g_ren, 12, 12, 22, 255);
        SDL_RenderClear(g_ren);
        if (beginCall("draw")) endCall(0);
        flushB();
        SDL_RenderSetClipRect(g_ren, nullptr);
        if (g_failed) drawErrorOverlay();
        SDL_RenderPresent(g_ren);
    }
    if (L) lua_close(L);
    if (g_logf) fclose(g_logf);
    SDL_DestroyRenderer(g_ren);
    SDL_DestroyWindow(g_win);
    SDL_Quit();
    return 0;
}
