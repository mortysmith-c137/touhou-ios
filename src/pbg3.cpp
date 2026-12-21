#include "pbg3.hpp"
#include <cstdio>
#include <cstring>
#include <limits>

namespace {
    struct BitReader {
        const uint8_t* d; size_t n; size_t pos; // pos: bit cinsinden
        BitReader(const uint8_t* data, size_t size, size_t byteOff)
        : d(data), n(size), pos(byteOff * 8) {}
        bool eof() const { return (pos >> 3) >= n; }
        uint32_t bits(int count) {
            uint32_t r = 0;
            for (int i = 0; i < count; i++) {
                uint32_t b = 0;
                if (!eof()) b = (d[pos >> 3] >> (7 - (pos & 7))) & 1;
                r = (r << 1) | b;
                pos++;
            }
            return r;
        }
        uint32_t readInt() { uint32_t nb = bits(2); return bits((nb + 1) * 8); }
        std::string readString() {
            std::string s;
            for (;;) { char c = (char)bits(8); if (!c || eof()) break; s.push_back(c); }
            return s;
        }
    };
}

bool Pbg3Archive::open(const std::string& path) {
    data_.clear();
    entries_.clear();
    is_open_ = false;
    FILE* f = fopen(path.c_str(), "rb");
    if (!f) return false;
    fseek(f, 0, SEEK_END); long len = ftell(f); fseek(f, 0, SEEK_SET);
    if (len < 8 || len > (long)std::numeric_limits<uint32_t>::max()) { fclose(f); return false; }
    data_.resize(len);
    size_t rd = fread(data_.data(), 1, len, f);
    fclose(f);
    if (rd != (size_t)len) return false;
    if (data_[0] != 'P' || data_[1] != 'B' || data_[2] != 'G' || data_[3] != '3') return false;

    BitReader h(data_.data(), data_.size(), 4);
    uint32_t count = h.readInt();
    uint32_t tableOff = h.readInt();
    if (tableOff >= data_.size() || count > 100000 || h.eof()) return false;

    BitReader t(data_.data(), data_.size(), tableOff);
    entries_.clear();
    for (uint32_t i = 0; i < count; i++) {
        Pbg3Entry e;
        t.readInt();             // unknown1
        t.readInt();             // unknown2
        e.checksum = t.readInt();
        e.offset   = t.readInt();
        e.size     = t.readInt();
        e.name     = t.readString();
        if (e.offset >= data_.size() || e.size > data_.size() ||
            e.offset > data_.size() - e.size)
            return false;
        if (e.name.empty() || e.name.size() > 4096)
            return false;
        entries_.push_back(e);
    }
    is_open_ = true;
    return true;
}

bool Pbg3Archive::extract(const Pbg3Entry& e, std::vector<uint8_t>& out) const {
    out.clear();
    if (!is_open_) return false;
    if (e.offset >= data_.size() || e.size > data_.size() ||
        e.offset > data_.size() - e.size)
        return false;
    constexpr size_t DICT = 0x2000;
    std::vector<uint8_t> dict(DICT, 0);
    size_t dpos = 1;
    out.reserve(e.size);
    BitReader r(data_.data(), data_.size(), e.offset);
    while (out.size() < e.size && !r.eof()) {
        if (r.bits(1)) {                       // literal
            uint8_t c = (uint8_t)r.bits(8);
            out.push_back(c);
            dict[dpos] = c; dpos = (dpos + 1) & (DICT - 1);
        } else {                               // kopya
            uint32_t off = r.bits(13);
            if (off == 0) break;               // bitiş
            uint32_t len = r.bits(4) + 3;
            for (uint32_t i = 0; i < len && out.size() < e.size; i++) {
                uint8_t c = dict[(off + i) & (DICT - 1)];
                out.push_back(c);
                dict[dpos] = c; dpos = (dpos + 1) & (DICT - 1);
            }
        }
    }
    return out.size() == e.size;
}
