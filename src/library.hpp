#pragma once

#include <string>
#include <vector>

namespace tp {

struct GameInfo {
    int number;
    const char* id;
    const char* title;
    const char* category;   // library/shelf grouping for the UI
    const char* folder;
    const char* const* files;
    int fileCount;
};

struct GameStatus {
    bool folderExists = false;
    bool hasData = false;
    bool complete = false;
    int present = 0;
    int expected = 0;
    std::string firstFile;
};

const std::vector<GameInfo>& catalog();
std::string documentsPath();
GameStatus scanGame(const GameInfo& game, const std::string& docs);

} // namespace tp
