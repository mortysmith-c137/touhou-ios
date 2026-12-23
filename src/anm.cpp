#include "anm.hpp"
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <limits>

namespace fs = std::filesystem;

namespace {
uint32_t u32(const uint8_t* p) {
    return (uint32_t)p[0] | ((uint32_t)p[1] << 8) |
           ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24);
}
uint16_t u16(const uint8_t* p) {
    return (uint16_t)p[0] | ((uint16_t)p[1] << 8);
}
float f32(const uint8_t* p) {
    uint32_t v = u32(p);
    float f;
    std::memcpy(&f, &v, sizeof(f));
    return f;
}

uint32_t rgbaPixel(uint32_t format, const uint8_t* p) {
    if (format == 1) {
        return (uint32_t)p[0] | ((uint32_t)p[1] << 8) |
               ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24);
    }
    if (format == 3) {
        uint16_t v = u16(p);
        uint32_t r = ((v >> 11) & 31) * 255 / 31;
        uint32_t g = ((v >> 5) & 63) * 255 / 63;
        uint32_t b = (v & 31) * 255 / 31;
        return b | (g << 8) | (r << 16) | (255u << 24);
    }
    if (format == 5) {
        uint16_t v = u16(p);
        uint32_t b = (v & 15) * 255 / 15;
        uint32_t g = ((v >> 4) & 15) * 255 / 15;
        uint32_t r = ((v >> 8) & 15) * 255 / 15;
        uint32_t a = ((v >> 12) & 15) * 255 / 15;
        return b | (g << 8) | (r << 16) | (a << 24);
    }
    if (format == 7) {
        uint32_t v = p[0];
        return v | (v << 8) | (v << 16) | (255u << 24);
    }
    return 0;
}

bool writeBmpPixels(const std::string& path, uint32_t width, uint32_t height,
                    const std::vector<uint32_t>& rgba) {
    if (!width || !height || width > 32768 || height > 32768 ||
        rgba.size() != (size_t)width * height)
        return false;

    fs::create_directories(fs::u8path(path).parent_path());
    const uint32_t rowSize = (width * 3 + 3) & ~3u;
    const uint64_t pixelBytes = (uint64_t)rowSize * height;
    if (pixelBytes > 0xffffffffULL)
        return false;
    const uint32_t fileSize = 54u + (uint32_t)pixelBytes;
    uint8_t bmp[54] = {};
    bmp[0] = 'B'; bmp[1] = 'M';
    bmp[2] = (uint8_t)fileSize; bmp[3] = (uint8_t)(fileSize >> 8);
    bmp[4] = (uint8_t)(fileSize >> 16); bmp[5] = (uint8_t)(fileSize >> 24);
    bmp[10] = 54;
    bmp[14] = 40;
    bmp[18] = (uint8_t)width; bmp[19] = (uint8_t)(width >> 8);
    bmp[20] = (uint8_t)(width >> 16); bmp[21] = (uint8_t)(width >> 24);
    bmp[22] = (uint8_t)height; bmp[23] = (uint8_t)(height >> 8);
    bmp[24] = (uint8_t)(height >> 16); bmp[25] = (uint8_t)(height >> 24);
    bmp[26] = 1; bmp[28] = 24;
    uint32_t imageSize = (uint32_t)pixelBytes;
    bmp[34] = (uint8_t)imageSize; bmp[35] = (uint8_t)(imageSize >> 8);
    bmp[36] = (uint8_t)(imageSize >> 16); bmp[37] = (uint8_t)(imageSize >> 24);

    FILE* f = fopen(path.c_str(), "wb");
    if (!f) return false;
    fwrite(bmp, 1, sizeof(bmp), f);
    std::vector<uint8_t> row(rowSize, 0);
    for (uint32_t y = 0; y < height; ++y) {
        uint32_t srcY = height - 1 - y;
        for (uint32_t x = 0; x < width; ++x) {
            uint32_t p = rgba[srcY * width + x];
            row[x * 3] = (uint8_t)p;
            row[x * 3 + 1] = (uint8_t)(p >> 8);
            row[x * 3 + 2] = (uint8_t)(p >> 16);
        }
        fwrite(row.data(), 1, rowSize, f);
    }
    fclose(f);
    return true;
}
}

bool AnmArchive::open(const std::vector<uint8_t>& data) {
    entries_.clear();
    if (data.size() < 64) return false;

    size_t base = 0;
    for (;;) {
        if (base + 64 > data.size()) break;
        const uint8_t* h = data.data() + base;
        uint32_t spriteCount = u32(h);
        uint32_t scriptCount = u32(h + 4);
        uint32_t width = u32(h + 12);
        uint32_t height = u32(h + 16);
        uint32_t format = u32(h + 20);
        uint32_t nameOffset = u32(h + 28);
        uint32_t thtxOffset = u32(h + 48);
        uint32_t hasData = u32(h + 52);
        uint32_t nextOffset = u32(h + 56);

        if (spriteCount > 65536 || scriptCount > 65536 ||
            nameOffset >= data.size() || base >= data.size() ||
            nameOffset > data.size() - base)
            break;

        AnmEntry entry;
        const char* name = (const char*)(data.data() + base + nameOffset);
        const uint8_t* nameEnd = (const uint8_t*)memchr(name, 0, data.size() - (base + nameOffset));
        entry.name = nameEnd ? std::string(name, nameEnd - (const uint8_t*)name) : std::string();
        entry.nextOffset = nextOffset;
        entry.thtxOffset = thtxOffset;

        const uint32_t spriteTable = 64;
        if (spriteTable + spriteCount * 4 > data.size() - base)
            break;
        for (uint32_t i = 0; i < spriteCount; ++i) {
            uint32_t off = u32(h + spriteTable + i * 4);
            if (off > data.size() - base || off + 20 > data.size() - base)
                break;
            const uint8_t* s = h + off;
            AnmSprite sprite;
            sprite.id = u32(s);
            sprite.x = f32(s + 4);
            sprite.y = f32(s + 8);
            sprite.w = f32(s + 12);
            sprite.h = f32(s + 16);
            if (sprite.w >= 0 && sprite.h >= 0)
                entry.sprites.push_back(sprite);
        }

        if (thtxOffset && base + thtxOffset + 16 <= data.size()) {
            const uint8_t* t = h + thtxOffset;
            if (std::memcmp(t, "THTX", 4) == 0) {
                uint16_t txFormat = u16(t + 6);
                uint16_t tw = u16(t + 8);
                uint16_t th = u16(t + 10);
                uint32_t size = u32(t + 12);
                const uint8_t* pixels = t + 16;
                size_t available = data.size() - (base + thtxOffset + 16);
                size_t needed = (size_t)size;
                if (tw && th && needed <= available) {
                    entry.texture.width = tw;
                    entry.texture.height = th;
                    entry.texture.format = txFormat;
                    entry.texture.rgba.reserve((size_t)tw * th);
                    size_t bpp = txFormat == 1 ? 4 : (txFormat == 3 || txFormat == 5 ? 2 : 1);
                    for (uint32_t py = 0; py < th; ++py) {
                        for (uint32_t px = 0; px < tw; ++px) {
                            size_t at = (size_t)(py * tw + px) * bpp;
                            if (at + bpp > available) break;
                            entry.texture.rgba.push_back(rgbaPixel(txFormat, pixels + at));
                        }
                    }
                }
            }
        }
        if ((!entry.texture.width || !entry.texture.height) && hasData == 0 &&
            width && height && thtxOffset == 0) {
            entry.texture.width = width;
            entry.texture.height = height;
            entry.texture.format = format;
        }
        entries_.push_back(std::move(entry));
        if (!nextOffset) break;
        if (nextOffset > data.size() - base) break;
        base += nextOffset;
    }
    return !entries_.empty();
}

bool AnmArchive::writeBmp(const AnmEntry& entry, const std::string& path) const {
    if (entry.texture.rgba.empty()) return false;
    return writeBmpPixels(path, entry.texture.width, entry.texture.height, entry.texture.rgba);
}

bool AnmArchive::writeSpriteBmps(const AnmEntry& entry, const std::string& directory,
                                 const std::string& baseName,
                                 std::vector<std::string>& written) const {
    if (entry.texture.rgba.empty()) return false;
    fs::create_directories(fs::u8path(directory));
    bool ok = true;
    for (size_t i = 0; i < entry.sprites.size(); ++i) {
        const AnmSprite& s = entry.sprites[i];
        uint32_t x = (uint32_t)s.x;
        uint32_t y = (uint32_t)s.y;
        uint32_t w = (uint32_t)s.w;
        uint32_t h = (uint32_t)s.h;
        if (!w || !h || x >= entry.texture.width || y >= entry.texture.height)
            continue;
        w = std::min(w, entry.texture.width - x);
        h = std::min(h, entry.texture.height - y);
        std::vector<uint32_t> crop((size_t)w * h);
        for (uint32_t cy = 0; cy < h; ++cy) {
            std::memcpy(crop.data() + (size_t)cy * w,
                        entry.texture.rgba.data() + (size_t)(y + cy) * entry.texture.width + x,
                        (size_t)w * sizeof(uint32_t));
        }
        char suffix[64];
        std::snprintf(suffix, sizeof(suffix), "%03zu_s%u.bmp", i, s.id);
        std::string path = (fs::u8path(directory) / (baseName + "_" + suffix)).string();
        if (writeBmpPixels(path, w, h, crop))
            written.push_back(path);
        else
            ok = false;
    }
    return ok && !written.empty();
}
