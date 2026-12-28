#pragma once
// .hed/.pkg format of KH HD 1.5+2.5. The Switch version uses the same one as PC.
// Based on OpenKh.Egs (https://github.com/OpenKH/OpenKh, Apache 2.0 license).
#include "util.h"
#include <map>

struct HedEntry { Md5 name; int64_t offset; int32_t dataLength; int32_t actualLength; };
static_assert(sizeof(HedEntry) == 32);

struct AssetHeader {
    int32_t decompressed;
    int32_t remastered;     // number of HD assets
    int32_t compressed;     // -2: as is, -1: encrypted only, >=0: compressed size, and encrypted
    int32_t date;
};
struct RemEntry {
    char name[32];
    int32_t offset;         // relative to the decompressed file
    int32_t originalOffset; // SD texture it replaces
    int32_t decompressed;
    int32_t compressed;
    std::string str() const { return std::string(name, strnlen(name, 32)); }
private:
    static size_t strnlen(const char* s, size_t n) { size_t i = 0; while (i < n && s[i]) i++; return i; }
};
static_assert(sizeof(RemEntry) == 48);

struct EgsKey {             // the encryption comes down to a 16-byte XOR over the first 256
    explicit EgsKey(const AssetHeader& seed);
    void apply(Bytes& data) const;
    uint8_t x[16];
};

Bytes zCompress(const Bytes& in);
Bytes zDecompress(const Bytes& in, size_t expected);
Bytes decodeBlob(Bytes raw, int32_t compressed, int32_t decompressed, const EgsKey& key);
// Returns the block ready to write (aligned to 16) and updates `compressed`.
Bytes packBlob(const Bytes& data, int32_t& compressed);

struct Asset {
    AssetHeader header{};
    std::vector<RemEntry> rem;
    Bytes rawOriginal;                  // block as it is in the pkg
    int64_t remStart = 0;               // position in the pkg of the first HD asset
    Md5 name{};
    bool small = false;                 // only its header is known
    Bytes original() const;
};

// Something from the game is needed that isn't saved on the SD card
struct NeedGame : Error { using Error::Error; };

class Package {
public:
    // limit: size of the original package when our mods are added after it (0 = the whole file)
    void open(const std::string& hed, const std::string& pkg, size_t buffer = 128 * 1024, int64_t limit = 0);
    void share(File* f) { pkg_.close(); shared_ = f; }       // read through another file that is already open: the console doesn't allow opening the one being written twice
    const HedEntry* find(const Md5& n) const;
    Asset read(const HedEntry& e, bool withData = true);
    Bytes readRem(const Asset& a, size_t index);   // raw HD block
    // Partial copy: the full index and only some entries, one file per entry in `dir`
    void openKept(const std::string& hed, const std::string& dir);
    // Only what goes after the first `base` bytes, which aren't on the card
    void openRest(const std::string& hed, const std::string& rest, int64_t base);
    bool partial() const { return !kept_.empty(); }
    static std::string keptFile(const std::string& dir, const HedEntry& e) { return dir + "/" + hex(e.name) + ".bin"; }
    // whole: false if the header is enough, which it is to replace a file that has no HD assets
    bool has(const HedEntry& e, bool whole = true) const { return !partial() || (!whole && small_.count(e.name)) || fileSize(keptFile(kept_, e)) == e.dataLength; }
    bool hasSmall(const Md5& n) const { return small_.count(n); }
    void keep(const HedEntry& e, const std::string& dir);   // saves an entry in `dir`
    std::vector<HedEntry> entries;
    std::string label;
    std::string hedPath, pkgPath;
    int64_t pkgSize = 0;
    Md5 hedMd5{};
private:
    void load(const std::string& hed);
    void select(const Md5& name);
    std::string kept_;
    int64_t base_ = 0;
    Md5 current_{};
    std::map<Md5, size_t> index_;
    std::map<Md5, AssetHeader> small_;
    File pkg_, *shared_ = nullptr;
    File& file() { return shared_ ? *shared_ : pkg_; }
};
