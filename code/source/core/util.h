#pragma once
#include "lang.h"
#include <cstdint>
#include <cstdio>
#include <stdexcept>
#include <string>
#include <vector>
#include <array>

using Bytes = std::vector<uint8_t>;
using Md5 = std::array<uint8_t, 16>;

struct Error : std::runtime_error { using std::runtime_error::runtime_error; };
struct Cancelled : Error { Cancelled() : Error(T("Cancelled by the user")) {} };

std::string fmt(const char* f, ...) __attribute__((format(printf, 1, 2)));

Md5 md5(const void* data, size_t len);
class Sha1 {                                // the hash git uses
public:
    void add(const void* d, size_t n);
    std::string hex();                      // finishes the calculation
private:
    uint32_t h[5] = {0x67452301, 0xEFCDAB89, 0x98BADCFE, 0x10325476, 0xC3D2E1F0};
    uint64_t total = 0;
    uint8_t buf[64];
    void block(const uint8_t* p);
};
Md5 md5File(const std::string& path);       // without loading it whole into memory
inline Md5 md5(const std::string& s) { return md5(s.data(), s.size()); }
std::string hex(const Md5& m);

// File that closes by itself. Throws Error if any operation fails.
class File {
public:
    File() = default;
    File(const std::string& path, const char* mode) { open(path, mode); }
    ~File() { if (f_) fclose(f_); }
    File(const File&) = delete;
    File& operator=(const File&) = delete;
    File(File&& o) noexcept : f_(o.f_), path_(std::move(o.path_)) { o.f_ = nullptr; }
    void open(const std::string& path, const char* mode, size_t buffer = 128 * 1024);
    bool isOpen() const { return f_ != nullptr; }
    void seek(int64_t off);
    int64_t size();
    void read(void* dst, size_t n);
    void write(const void* src, size_t n);
    void truncate(int64_t size);
    void close();               // checks for write errors
    const std::string& path() const { return path_; }
private:
    FILE* f_ = nullptr;
    std::string path_;
};

bool fileExists(const std::string& p);
bool dirExists(const std::string& p);
int64_t fileSize(const std::string& p, int64_t* date = nullptr);      // -1 if it isn't a file
bool equalFiles(const std::string& a, const std::string& b);
int64_t folderSize(const std::string& path);     // of the files in it, without asking for each one
Bytes readFile(const std::string& p);
void writeFile(const std::string& p, const void* data, size_t n);
void mkdirs(const std::string& p);
void moveFile(const std::string& from, const std::string& to); // replaces the destination
void removeTree(const std::string& p);
int64_t freeSpace(const std::string& p);       // -1 if unknown

struct DirItem { std::string name; bool isDir; };
std::vector<DirItem> listDir(const std::string& p);
void listFilesRecursive(const std::string& root, const std::string& rel, std::vector<std::string>& out);

std::string toLower(std::string s);
std::string trim(const std::string& s);
bool startsWith(const std::string& s, const char* prefix);
bool endsWith(const std::string& s, const char* suffix);
std::string normPath(std::string s);           // forward slashes, no leading "./"
bool safeRelative(const std::string& s);       // no root, drive or ".."
std::string extensionOf(const std::string& s); // lower case, with the dot
std::string stemOf(const std::string& s);
std::vector<std::string> readLines(const std::string& p);

template <class V> V rd(const Bytes& b, size_t off) {
    if (off > b.size() || b.size() - off < sizeof(V)) throw Error(T("Truncated or corrupt file"));
    V v; __builtin_memcpy(&v, b.data() + off, sizeof(V)); return v;
}
inline size_t align16(size_t v) { return (v + 15) & ~size_t(15); }
