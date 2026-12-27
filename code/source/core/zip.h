#pragma once
#include "util.h"
#include <functional>

struct ZipEntry { std::string name; uint16_t method, flags; uint32_t crc; int64_t compressed, size, header; };
class Zip {
public:
    explicit Zip(const std::string& path);
    std::vector<ZipEntry> entries;
    std::string comment;    // GitHub puts the commit here
    // tick gets the bytes written at each step
    void extract(const ZipEntry& e, const std::string& dest, const std::function<void(int64_t)>& tick);
private:
    File f_;
};
