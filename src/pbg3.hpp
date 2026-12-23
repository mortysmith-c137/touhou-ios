#pragma once
#include <cstdint>
#include <string>
#include <vector>

struct Pbg3Entry {
    std::string name;
    uint32_t offset = 0, size = 0, checksum = 0, rawSize = 0;
};

class Pbg3Archive {
public:
    bool open(const std::string& path);
    std::string format() const { return format_; }
    bool is_open() const { return !entries_.empty() || is_open_; }
    const std::vector<Pbg3Entry>& entries() const { return entries_; }
    bool extract(const Pbg3Entry& e, std::vector<uint8_t>& out) const;
    bool verify(const Pbg3Entry& e) const;
private:
    std::vector<uint8_t> data_;
    std::vector<Pbg3Entry> entries_;
    bool is_open_ = false;
    std::string format_;
};
