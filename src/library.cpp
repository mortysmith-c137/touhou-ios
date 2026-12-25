#include "library.hpp"

#include <SDL3/SDL.h>

#include <algorithm>
#include <cctype>
#include <filesystem>
#include <system_error>

namespace tp {
namespace fs = std::filesystem;

namespace {

// UTF-8 escaped so this file stays pure ASCII.
const char* const kTh06Files[] = {
    "\xe7\xb4\x85\xe9\xad\x94\xe9\x83\xb7" "CM.DAT",
    "\xe7\xb4\x85\xe9\xad\x94\xe9\x83\xb7" "ED.DAT",
    "\xe7\xb4\x85\xe9\xad\x94\xe9\x83\xb7" "IN.DAT",
    "\xe7\xb4\x85\xe9\xad\x94\xe9\x83\xb7" "MD.DAT",
    "\xe7\xb4\x85\xe9\xad\x94\xe9\x83\xb7" "ST.DAT",
    "\xe7\xb4\x85\xe9\xad\x94\xe9\x83\xb7" "TL.DAT",
};
const char* const kTh07Files[] = { "th07.dat", "thbgm.dat" };
const char* const kTh08Files[] = { "th08.dat", "thbgm.dat" };
const char* const kTh09Files[] = { "th09.dat", "thbgm.dat" };
const char* const kTh10Files[] = { "th10.dat", "thbgm.dat" };
const char* const kTh11Files[] = { "th11.dat", "thbgm.dat" };
const char* const kTh12Files[] = { "th12.dat", "th12.exe", "thbgm.dat" };
const char* const kTh13Files[] = { "th13.dat", "thbgm.dat" };
const char* const kTh14Files[] = { "th14.dat", "thbgm.dat" };
const char* const kTh15Files[] = { "th15.dat", "thbgm.dat" };
const char* const kTh16Files[] = { "th16.dat", "thbgm.dat" };
const char* const kTh17Files[] = { "th17.dat", "thbgm.dat" };
const char* const kTh18Files[] = { "th18.dat", "thbgm.dat" };
const char* const kTh19Files[] = { "th19.dat", "thbgm.dat" };
const char* const kTh20Files[] = { "th20.dat", "thbgm.dat" };

template <std::size_t N>
constexpr int count(const char* const (&)[N]) { return static_cast<int>(N); }

const std::vector<GameInfo> kCatalog = {
    { 6,  "th06", "Embodiment of Scarlet Devil",          "CLASSIC ERA", "Touhou 6",  kTh06Files, count(kTh06Files) },
    { 7,  "th07", "Perfect Cherry Blossom",               "CLASSIC ERA", "Touhou 7",  kTh07Files, count(kTh07Files) },
    { 8,  "th08", "Imperishable Night",                   "CLASSIC ERA", "Touhou 8",  kTh08Files, count(kTh08Files) },
    { 9,  "th09", "Phantasmagoria of Flower View",        "CLASSIC ERA", "Touhou 9",  kTh09Files, count(kTh09Files) },
    { 10, "th10", "Mountain of Faith",                    "GOLDEN ERA",  "Touhou 10", kTh10Files, count(kTh10Files) },
    { 11, "th11", "Subterranean Animism",                 "GOLDEN ERA",  "Touhou 11", kTh11Files, count(kTh11Files) },
    { 12, "th12", "Undefined Fantastic Object",           "GOLDEN ERA",  "Touhou 12", kTh12Files, count(kTh12Files) },
    { 13, "th13", "Ten Desires",                          "GOLDEN ERA",  "Touhou 13", kTh13Files, count(kTh13Files) },
    { 14, "th14", "Double Dealing Character",             "MODERN ERA",  "Touhou 14", kTh14Files, count(kTh14Files) },
    { 15, "th15", "Legacy of Lunatic Kingdom",            "MODERN ERA",  "Touhou 15", kTh15Files, count(kTh15Files) },
    { 16, "th16", "Hidden Star in Four Seasons",          "MODERN ERA",  "Touhou 16", kTh16Files, count(kTh16Files) },
    { 17, "th17", "Wily Beast and Weakest Creature",      "MODERN ERA",  "Touhou 17", kTh17Files, count(kTh17Files) },
    { 18, "th18", "Unconnected Marketeers",               "NEW ERA",     "Touhou 18", kTh18Files, count(kTh18Files) },
    { 19, "th19", "Unfinished Dream of All Living Ghost", "NEW ERA",     "Touhou 19", kTh19Files, count(kTh19Files) },
    { 20, "th20", "Fossilized Wonders",                   "NEW ERA",     "Touhou 20", kTh20Files, count(kTh20Files) },
};

bool hasDatExtension(const std::string& name) {
    if (name.size() < 4) return false;
    std::string ext = name.substr(name.size() - 4);
    for (char& c : ext) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    return ext == ".dat";
}

} // namespace

const std::vector<GameInfo>& catalog() { return kCatalog; }

std::string documentsPath() {
    const char* docs = SDL_GetUserFolder(SDL_FOLDER_DOCUMENTS);
    if (docs && *docs) {
        std::error_code ec;
        fs::create_directories(docs, ec);
        if (!ec) return docs;
    }
    const char* pref = SDL_GetPrefPath("TouhouPort", "Library");
    if (pref) {
        std::string out(pref);
        SDL_free(const_cast<char*>(pref));
        return out;
    }
    return ".";
}

GameStatus scanGame(const GameInfo& game, const std::string& docs) {
    GameStatus st;
    st.expected = game.fileCount;
    const fs::path dir = fs::path(docs) / game.folder;
    std::error_code ec;
    st.folderExists = fs::is_directory(dir, ec);
    if (!st.folderExists) return st;

    for (int i = 0; i < game.fileCount; ++i) {
        if (fs::is_regular_file(dir / game.files[i], ec) && !ec) {
            ++st.present;
            if (st.firstFile.empty()) st.firstFile = game.files[i];
        }
    }
    st.complete = st.present >= st.expected;

    if (st.present == 0) {
        for (fs::directory_iterator it(dir, ec), end; !ec && it != end; it.increment(ec)) {
            if (ec) break;
            std::string name = it->path().filename().string();
            if (it->is_regular_file(ec) && hasDatExtension(name)) {
                st.firstFile = name;
                break;
            }
        }
    }
    st.hasData = st.present > 0 || !st.firstFile.empty();
    return st;
}

} // namespace tp
