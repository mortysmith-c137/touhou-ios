#pragma once
#include <cstdint>
#include <string>
#include <vector>

struct AnmSprite {
    uint32_t id = 0;
    float x = 0, y = 0, w = 0, h = 0;
};

struct AnmTexture {
    uint32_t width = 0, height = 0, format = 0;
    std::vector<uint32_t> rgba;
};

struct AnmEntry {
    std::string name;
    uint32_t nextOffset = 0, thtxOffset = 0;
    std::vector<AnmSprite> sprites;
    AnmTexture texture;
};

class AnmArchive {
public:
    bool open(const std::vector<uint8_t>& data);
    const std::vector<AnmEntry>& entries() const { return entries_; }
    bool writeBmp(const AnmEntry& entry, const std::string& path) const;
    bool writeSpriteBmps(const AnmEntry& entry, const std::string& directory,
                         const std::string& baseName, std::vector<std::string>& written) const;
private:
    std::vector<AnmEntry> entries_;
};
