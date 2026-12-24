#include "pbg3.hpp"
#include <algorithm>
#include <cstdio>
#include <cstring>
#include <limits>

namespace {
    uint32_t le32(const uint8_t* p) {
        return (uint32_t)p[0] | ((uint32_t)p[1] << 8) |
               ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24);
    }
    bool le_lzss(const std::vector<uint8_t>& source, uint32_t size,
                 std::vector<uint8_t>& out) {
        constexpr size_t DICT = 0x2000;
        std::vector<uint8_t> dict(DICT, 0);
        size_t dpos = 1, p = 0;
        int bitMask = 0;
        uint8_t current = 0;
        out.clear(); out.reserve(size);
        auto readBit = [&]() -> bool {
            if (bitMask == 0) {
                if (p >= source.size()) return false;
                current = source[p++];
                bitMask = 0x80;
            }
            bool b = (current & bitMask) != 0;
            bitMask >>= 1;
            if (!bitMask) bitMask = 0;
            return b;
        };
        auto readBits = [&](int count) -> uint32_t {
            uint32_t v = 0;
            for (int i = 0; i < count; ++i) v = (v << 1) | (readBit() ? 1u : 0u);
            return v;
        };
        while (out.size() < size) {
            if (readBit()) {
                uint8_t c = (uint8_t)readBits(8);
                out.push_back(c);
                dict[dpos] = c; dpos = (dpos + 1) & (DICT - 1);
            } else {
                uint32_t off = readBits(13);
                if (!off) break;
                uint32_t len = readBits(4) + 3;
                for (uint32_t i = 0; i < len && out.size() < size; ++i) {
                    uint8_t c = dict[(off + i) & (DICT - 1)];
                    out.push_back(c);
                    dict[dpos] = c; dpos = (dpos + 1) & (DICT - 1);
                }
            }
        }
        return out.size() == size;
    }
    std::vector<uint8_t> th08_decrypt(const std::vector<uint8_t>& source,
                                      uint8_t xorValue, uint8_t xorIncrement,
                                      uint32_t chunkSize, uint32_t maxBytes) {
        std::vector<uint8_t> out(source.size(), 0);
        uint32_t sourcePos = 0, outputPos = 0, remaining = (uint32_t)source.size();
        uint32_t budget = maxBytes;
        while (remaining > 0 && budget > 0) {
            uint32_t chunk = std::min(chunkSize, remaining);
            uint32_t outPos = outputPos + chunk - 1;
            for (uint32_t i = 0; i < (chunk + 1) / 2; ++i) {
                if (sourcePos >= source.size()) break;
                out[outPos] = source[sourcePos++] ^ xorValue;
                xorValue = (uint8_t)(xorValue + xorIncrement);
                if (outPos >= 2) outPos -= 2; else break;
            }
            outPos = outputPos + (chunk >= 2 ? chunk - 2 : 0);
            for (uint32_t i = 0; i < chunk / 2; ++i) {
                if (sourcePos >= source.size()) break;
                out[outPos] = source[sourcePos++] ^ xorValue;
                xorValue = (uint8_t)(xorValue + xorIncrement);
                if (outPos >= 2) outPos -= 2; else break;
            }
            remaining -= chunk;
            outputPos += chunk;
            budget -= chunk;
        }
        if (remaining > 0 && sourcePos < source.size())
            std::memcpy(out.data() + outputPos, source.data() + sourcePos,
                        std::min(remaining, (uint32_t)(source.size() - sourcePos)));
        return out;
    }
    struct CryptParams { uint8_t key, step; uint32_t block, limit; };
    CryptParams tha1_cipher(const std::string& name, int variant) {
        if (variant == 12) {
            static const CryptParams table[8] = {
                {0x1b,0x73,0x40,0x3800},{0x51,0x9e,0x40,0x4000},
                {0xc1,0x15,0x400,0x2c00},{0x03,0x91,0x80,0x6400},
                {0xab,0xdc,0x80,0x6e00},{0x12,0x43,0x200,0x3c00},
                {0x35,0x79,0x400,0x3c00},{0x99,0x7d,0x80,0x2800}};
            uint32_t sum = 0; for (unsigned char c : name) sum += c;
            return table[sum & 7];
        }
        if (variant == 11) {
            static const CryptParams table[8] = {
                {27,55,64,10240},{81,233,64,12288},{193,81,128,12800},
                {3,25,1024,30720},{171,205,512,10240},{18,52,128,12800},
                {53,151,128,10240},{153,55,1024,8192}};
            uint32_t sum = 0; for (unsigned char c : name) sum += c;
            return table[sum & 7];
        }
        static const CryptParams table[8] = {
            {0x1b,0x73,0x100,0x3800},{0x12,0x43,0x200,0x3e00},
            {0x35,0x79,0x400,0x3c00},{0x03,0x91,0x80,0x6400},
            {0xab,0xdc,0x80,0x7000},{0x51,0x9e,0x100,0x4000},
            {0xc1,0x15,0x400,0x2c00},{0x99,0x7d,0x80,0x4400}};
        uint32_t sum = 0; for (unsigned char c : name) sum += c;
        return table[sum & 7];
    }
    bool resource_decrypt(const std::vector<uint8_t>& source,
                          std::vector<uint8_t>& out, CryptParams p) {
        if (!p.block || source.size() > 64u * 1024u * 1024u) return false;
        out.assign(source.size(), 0);
        uint32_t untouched = (uint32_t)((source.size() % p.block < p.block / 4)
                                         ? source.size() % p.block : 0);
        untouched += (uint32_t)(source.size() & 1);
        uint64_t remaining = (uint64_t)source.size() - untouched;
        uint64_t limit = p.limit;
        uint32_t cursor = 0;
        while (remaining > 0 && limit > 0) {
            uint32_t block = (uint32_t)std::min<uint64_t>(p.block, remaining);
            uint32_t linear = 0;
            for (int parity = 1; parity <= 2; ++parity) {
                for (int pos = (int)block - parity; pos >= 0; pos -= 2) {
                    if (cursor + (uint32_t)pos >= out.size() ||
                        cursor + linear >= source.size())
                        return false;
                    out[cursor + (uint32_t)pos] =
                        source[cursor + linear] ^ p.key;
                    p.key = (uint8_t)(p.key + p.step);
                    ++linear;
                }
            }
            cursor += block;
            remaining -= block;
            limit -= block;
        }
        if (cursor < source.size())
            std::memcpy(out.data() + cursor, source.data() + cursor, source.size() - cursor);
        return true;
    }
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
    format_.clear();
    FILE* f = fopen(path.c_str(), "rb");
    if (!f) return false;
    fseek(f, 0, SEEK_END); long len = ftell(f); fseek(f, 0, SEEK_SET);
    if (len < 8 || len > (long)std::numeric_limits<uint32_t>::max()) { fclose(f); return false; }
    data_.resize(len);
    size_t rd = fread(data_.data(), 1, len, f);
    fclose(f);
    if (rd != (size_t)len) return false;
    if (data_[0] == 'P' && data_[1] == 'B' && data_[2] == 'G' && data_[3] == '4') {
        if (len < 16) return false;
        uint32_t count = le32(data_.data() + 4);
        uint32_t tableOff = le32(data_.data() + 8);
        uint32_t tableSize = le32(data_.data() + 12);
        if (!count || count > 100000 || tableOff < 16 || tableOff >= data_.size())
            return false;
        std::vector<uint8_t> tableSource(data_.begin() + tableOff, data_.end());
        std::vector<uint8_t> table;
        if (!le_lzss(tableSource, tableSize, table)) return false;
        size_t cursor = 0;
        entries_.reserve(count);
        for (uint32_t i = 0; i < count; ++i) {
            size_t nul = table.size();
            for (size_t n = cursor; n < table.size(); ++n)
                if (table[n] == 0) { nul = n; break; }
            if (nul == table.size() || nul - cursor > 4096 || nul + 13 > table.size())
                return false;
            Pbg3Entry e;
            e.name.assign((const char*)table.data() + cursor, nul - cursor);
            cursor = nul + 1;
            e.offset = le32(table.data() + cursor);
            e.size = le32(table.data() + cursor + 4);
            e.checksum = le32(table.data() + cursor + 8);
            cursor += 12;
            if (!e.name.empty() && e.offset < data_.size()) entries_.push_back(e);
        }
        for (size_t i = 0; i < entries_.size(); ++i) {
            uint32_t end = i + 1 < entries_.size() ? entries_[i + 1].offset : tableOff;
            if (end < entries_[i].offset) return false;
            entries_[i].rawSize = end - entries_[i].offset;
        }
        format_ = "PBG4";
        is_open_ = true;
        return true;
    }
    if (len >= 16) {
        std::vector<uint8_t> headerEnc(data_.begin(), data_.begin() + 16);
        std::vector<uint8_t> header;
        if (resource_decrypt(headerEnc, header, {0x1b,0x37,16,16}) &&
            header[0]=='T' && header[1]=='H' && header[2]=='A' && header[3]=='1') {
            uint32_t unpacked = le32(header.data()+4) - 123456789u;
            uint32_t packed = le32(header.data()+8) - 987654321u;
            uint32_t count = le32(header.data()+12) - 135792468u;
            if (count && count <= 100000 && packed && packed < data_.size() &&
                unpacked <= 64u*1024u*1024u && unpacked >= count*13) {
                uint32_t tableOff = (uint32_t)data_.size() - packed;
                std::vector<uint8_t> zdata(data_.begin()+tableOff, data_.end());
                std::vector<uint8_t> decrypted;
                std::vector<uint8_t> table;
                if (resource_decrypt(zdata, decrypted, {0x3e,0x9b,0x80,packed}) &&
                    le_lzss(decrypted, unpacked, table)) {
                    size_t cursor = 0;
                    for (uint32_t i=0;i<count;++i) {
                        size_t start=cursor;
                        while (cursor<table.size() && table[cursor]) ++cursor;
                        if (cursor==table.size() || cursor-start>4096 ||
                            cursor+13>table.size()) return false;
                        Pbg3Entry e;
                        e.name.assign((const char*)table.data()+start,cursor-start);
                        ++cursor;
                        cursor=(cursor+3)&~size_t(3);
                        if (cursor+12>table.size()) return false;
                        e.offset=le32(table.data()+cursor);
                        e.size=le32(table.data()+cursor+4);
                        e.checksum=le32(table.data()+cursor+8);
                        cursor+=12;
                        if (e.offset<tableOff && e.size<=64u*1024u*1024u)
                            entries_.push_back(e);
                    }
                    if (entries_.size()==count) {
                        for (size_t i=0;i<entries_.size();++i) {
                            uint32_t end=i+1<entries_.size()?entries_[i+1].offset:tableOff;
                            if (end<entries_[i].offset) return false;
                            entries_[i].rawSize=end-entries_[i].offset;
                        }
                        format_="THA1";
                        is_open_=true;
                        return true;
                    }
                }
            }
        }
    }
    if (data_[0] == 'P' && data_[1] == 'B' && data_[2] == 'G' && data_[3] == 'Z') {
        if (len < 16) return false;
        std::vector<uint8_t> encoded(data_.begin() + 4, data_.begin() + 16);
        std::vector<uint8_t> meta = th08_decrypt(encoded, 0x1B, 0x37, 12, 0x400);
        if (meta.size() < 12) return false;
        int32_t count = (int32_t)le32(meta.data()) - 123456;
        uint32_t tableOff = (uint32_t)((int32_t)le32(meta.data() + 4) - 345678);
        uint32_t tableSize = (uint32_t)((int32_t)le32(meta.data() + 8) - 567891);
        if (count <= 0 || count > 100000 || tableOff < 16 || tableOff >= data_.size() ||
            tableSize == 0 || tableSize > 64 * 1024 * 1024)
            return false;
        std::vector<uint8_t> encrypted(data_.begin() + tableOff, data_.end());
        std::vector<uint8_t> decrypted = th08_decrypt(encrypted, 0x3E, 0x9B, 0x80, 0x400);
        std::vector<uint8_t> table;
        if (!le_lzss(decrypted, tableSize, table)) return false;
        size_t cursor = 0;
        for (int32_t i = 0; i < count; ++i) {
            size_t nul = table.size();
            for (size_t n = cursor; n < table.size(); ++n)
                if (table[n] == 0) { nul = n; break; }
            if (nul == table.size() || nul - cursor > 4096 || nul + 13 > table.size())
                return false;
            Pbg3Entry e;
            e.name.assign((const char*)table.data() + cursor, nul - cursor);
            cursor = nul + 1;
            e.offset = le32(table.data() + cursor);
            e.size = le32(table.data() + cursor + 4);
            e.checksum = le32(table.data() + cursor + 8);
            cursor += 12;
            if (!e.name.empty() && e.offset < data_.size()) entries_.push_back(e);
        }
        for (size_t i = 0; i < entries_.size(); ++i) {
            uint32_t end = i + 1 < entries_.size() ? entries_[i + 1].offset : tableOff;
            if (end < entries_[i].offset) return false;
            entries_[i].rawSize = end - entries_[i].offset;
        }
        format_ = "PBGZ";
        is_open_ = true;
        return true;
    }
    if (data_[0] != 'P' || data_[1] != 'B' || data_[2] != 'G' || data_[3] != '3') return false;
    format_ = "PBG3";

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
    for (size_t i = 0; i < entries_.size(); ++i) {
        uint32_t end = i + 1 < entries_.size() ? entries_[i + 1].offset : tableOff;
        if (end < entries_[i].offset)
            return false;
        entries_[i].rawSize = end - entries_[i].offset;
    }
    is_open_ = true;
    return true;
}

bool Pbg3Archive::verify(const Pbg3Entry& e) const {
    if (format_ != "PBG3") return is_open_;
    if (!is_open_ || e.offset >= data_.size() ||
        e.rawSize > data_.size() || e.offset > data_.size() - e.rawSize)
        return false;
    uint32_t sum = 0;
    for (uint32_t i = 0; i < e.rawSize; ++i)
        sum += data_[e.offset + i];
    return sum == e.checksum;
}

bool Pbg3Archive::extract(const Pbg3Entry& e, std::vector<uint8_t>& out) const {
    out.clear();
    if (!is_open_) return false;
    if (e.offset >= data_.size() || e.size > data_.size() ||
        e.offset > data_.size() - e.size)
        return false;
    if (format_ == "PBG4") {
        uint32_t end = e.offset + e.rawSize;
        if (end > data_.size() || e.rawSize == 0) return false;
        std::vector<uint8_t> compressed(data_.begin()+e.offset, data_.begin()+end);
        return le_lzss(compressed, e.size, out);
    }
    if (format_ == "PBGZ") {
        uint32_t end = e.offset + e.rawSize;
        if (end > data_.size() || e.rawSize == 0) return false;
        std::vector<uint8_t> compressed(data_.begin()+e.offset, data_.begin()+end);
        std::vector<uint8_t> lzssOut;
        if (!le_lzss(compressed,e.size,lzssOut)) return false;
        out.swap(lzssOut);
        return true;
    }
    if (format_ == "THA1") {
        uint32_t end=e.offset+e.rawSize;
        if (end>data_.size() || e.rawSize==0) return false;
        std::vector<uint8_t> encrypted(data_.begin()+e.offset,data_.begin()+end);
        for (int variant: {11,12,14}) {
            std::vector<uint8_t> plain;
            if (!resource_decrypt(encrypted,plain,tha1_cipher(e.name,variant))) continue;
            if (plain.size()==e.size) { out.swap(plain); return true; }
            std::vector<uint8_t> decompressed;
            if (le_lzss(plain,e.size,decompressed)) { out.swap(decompressed); return true; }
        }
        return false;
    }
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
    return out.size() == e.size && verify(e);
}
