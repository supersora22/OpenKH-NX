#include "util.h"
#include <algorithm>
#include <cerrno>
#include <cstdarg>
#include <cstring>
#include <dirent.h>
#include <sys/stat.h>
#include <sys/statvfs.h>
#include <unistd.h>
#ifdef __SWITCH__
#include <switch.h>
#endif

std::string fmt(const char* f, ...) {
    char buf[1024];
    va_list ap; va_start(ap, f); vsnprintf(buf, sizeof buf, f, ap); va_end(ap);
    return buf;
}

namespace {
struct Md5Stream {
    uint32_t h[4] = {0x67452301, 0xefcdab89, 0x98badcfe, 0x10325476};
    uint64_t total = 0;
    void blocks(const uint8_t* p, size_t n) { total += n; for (; n >= 64; n -= 64, p += 64) block(p); }     // n, multiple of 64
    Md5 finish(const uint8_t* p, size_t n) {
        size_t whole = n & ~(size_t)63;
        blocks(p, whole); p += whole; n -= whole;
        uint8_t tail[128] = {};
        if (n) memcpy(tail, p, n);
        tail[n] = 0x80;
        size_t t = n < 56 ? 64 : 128;
        uint64_t bits = (total + n) * 8;
        memcpy(tail + t - 8, &bits, 8);
        block(tail);
        if (t == 128) block(tail + 64);
        Md5 r; memcpy(r.data(), h, 16);
        return r;
    }
private:
    void block(const uint8_t* p) {
        static const uint32_t K[64] = {
            0xd76aa478,0xe8c7b756,0x242070db,0xc1bdceee,0xf57c0faf,0x4787c62a,0xa8304613,0xfd469501,
            0x698098d8,0x8b44f7af,0xffff5bb1,0x895cd7be,0x6b901122,0xfd987193,0xa679438e,0x49b40821,
            0xf61e2562,0xc040b340,0x265e5a51,0xe9b6c7aa,0xd62f105d,0x02441453,0xd8a1e681,0xe7d3fbc8,
            0x21e1cde6,0xc33707d6,0xf4d50d87,0x455a14ed,0xa9e3e905,0xfcefa3f8,0x676f02d9,0x8d2a4c8a,
            0xfffa3942,0x8771f681,0x6d9d6122,0xfde5380c,0xa4beea44,0x4bdecfa9,0xf6bb4b60,0xbebfbc70,
            0x289b7ec6,0xeaa127fa,0xd4ef3085,0x04881d05,0xd9d4d039,0xe6db99e5,0x1fa27cf8,0xc4ac5665,
            0xf4292244,0x432aff97,0xab9423a7,0xfc93a039,0x655b59c3,0x8f0ccc92,0xffeff47d,0x85845dd1,
            0x6fa87e4f,0xfe2ce6e0,0xa3014314,0x4e0811a1,0xf7537e82,0xbd3af235,0x2ad7d2bb,0xeb86d391};
        static const int S[16] = {7,12,17,22, 5,9,14,20, 4,11,16,23, 6,10,15,21};
        uint32_t w[16]; memcpy(w, p, 64);
        uint32_t a = h[0], b = h[1], c = h[2], d = h[3];
        for (int i = 0; i < 64; i++) {
            uint32_t f; int g;
            if (i < 16) { f = (b & c) | (~b & d); g = i; }
            else if (i < 32) { f = (d & b) | (~d & c); g = (5 * i + 1) & 15; }
            else if (i < 48) { f = b ^ c ^ d; g = (3 * i + 5) & 15; }
            else { f = c ^ (b | ~d); g = (7 * i) & 15; }
            uint32_t x = a + f + K[i] + w[g];
            int s = S[(i / 16) * 4 + (i & 3)];
            a = d; d = c; c = b; b += (x << s) | (x >> (32 - s));
        }
        h[0] += a; h[1] += b; h[2] += c; h[3] += d;
    }
};
}
void Sha1::block(const uint8_t* p) {
    auto rol = [](uint32_t v, int n) { return v << n | v >> (32 - n); };
    uint32_t w[80];
    for (int i = 0; i < 16; i++) w[i] = (uint32_t)p[i * 4] << 24 | p[i * 4 + 1] << 16 | p[i * 4 + 2] << 8 | p[i * 4 + 3];
    for (int i = 16; i < 80; i++) w[i] = rol(w[i - 3] ^ w[i - 8] ^ w[i - 14] ^ w[i - 16], 1);
    uint32_t a = h[0], b = h[1], c = h[2], d = h[3], e = h[4];
    for (int i = 0; i < 80; i++) {
        uint32_t f = i < 20 ? (b & c) | (~b & d) : i < 40 ? b ^ c ^ d : i < 60 ? (b & c) | (b & d) | (c & d) : b ^ c ^ d;
        uint32_t k = i < 20 ? 0x5A827999 : i < 40 ? 0x6ED9EBA1 : i < 60 ? 0x8F1BBCDC : 0xCA62C1D6;
        uint32_t t = rol(a, 5) + f + e + k + w[i];
        e = d; d = c; c = rol(b, 30); b = a; a = t;
    }
    h[0] += a; h[1] += b; h[2] += c; h[3] += d; h[4] += e;
}
void Sha1::add(const void* data, size_t n) {
    auto* p = (const uint8_t*)data;
    size_t used = total % 64;
    total += n;
    if (used) {
        size_t k = std::min(n, 64 - used);
        memcpy(buf + used, p, k);
        p += k; n -= k;
        if (used + k < 64) return;
        block(buf);
    }
    for (; n >= 64; n -= 64, p += 64) block(p);
    if (n) memcpy(buf, p, n);
}
std::string Sha1::hex() {
    const uint64_t bits = total * 8;
    const uint8_t one = 0x80, zero = 0;
    add(&one, 1);
    while (total % 64 != 56) add(&zero, 1);
    uint8_t len[8];
    for (int i = 0; i < 8; i++) len[i] = (uint8_t)(bits >> (56 - i * 8));
    add(len, 8);
    std::string s;
    for (uint32_t v : h) s += fmt("%08x", v);
    return s;
}

Md5 md5(const void* data, size_t len) { return Md5Stream().finish((const uint8_t*)data, len); }
Md5 md5File(const std::string& path) {
    File f(path, "rb");
    int64_t left = f.size();
    f.seek(0);
    Md5Stream m;
    Bytes b((size_t)std::min<int64_t>(left, 4 << 20));
    for (; left > (int64_t)b.size(); left -= b.size()) { f.read(b.data(), b.size()); m.blocks(b.data(), b.size()); }
    f.read(b.data(), (size_t)left);
    return m.finish(b.data(), (size_t)left);
}
std::string hex(const Md5& m) {
    std::string s;
    for (auto b : m) s += fmt("%02x", b);
    return s;
}

void File::open(const std::string& path, const char* mode, size_t buffer) {
    if (f_) fclose(f_);
    path_ = path;
    f_ = fopen(path.c_str(), mode);
    if (!f_) throw Error(T("Can't open ") + path + ": " + strerror(errno));
    setvbuf(f_, nullptr, _IOFBF, buffer);   // on Switch every read is a system call
}
void File::seek(int64_t off) {
    if (fseeko(f_, off, SEEK_SET)) throw Error(T("Read error in ") + path_);
}
int64_t File::size() {
    if (fseeko(f_, 0, SEEK_END)) throw Error(T("Read error in ") + path_);
    return ftello(f_);
}
void File::read(void* dst, size_t n) {
    if (n && fread(dst, 1, n, f_) != n) throw Error(T("Incomplete read in ") + path_);
}
void File::write(const void* src, size_t n) {
    if (n && fwrite(src, 1, n, f_) != n) throw Error(T("Can't write to ") + path_ + T(" (is the card full?)"));
}
void File::truncate(int64_t size) {
    if (fflush(f_) || ftruncate(fileno(f_), size)) throw Error(T("Can't truncate ") + path_);
}
void File::close() {
    if (!f_) return;
    FILE* f = f_; f_ = nullptr;
    bool bad = ferror(f);
    if (fclose(f) || bad) throw Error(T("Error finishing writing ") + path_);
}

bool fileExists(const std::string& p) { struct stat s; return !stat(p.c_str(), &s) && S_ISREG(s.st_mode); }
bool dirExists(const std::string& p) { struct stat s; return !stat(p.c_str(), &s) && S_ISDIR(s.st_mode); }
int64_t fileSize(const std::string& p, int64_t* date) {
    struct stat s;
    if (stat(p.c_str(), &s) || !S_ISREG(s.st_mode)) return -1;
    if (date) *date = s.st_mtime;
    return s.st_size;
}
bool equalFiles(const std::string& a, const std::string& b) {
    try {
        File x(a, "rb"), y(b, "rb");
        int64_t left = x.size();
        if (left != y.size()) return false;
        x.seek(0); y.seek(0);
        for (size_t step = 4096; left > 0; step = 128 * 1024) {      // most of them already differ at the start
            const size_t n = (size_t)std::min<int64_t>(left, step);
            Bytes p(n), q(n);
            x.read(p.data(), n); y.read(q.data(), n);
            if (p != q) return false;
            left -= n;
        }
        return true;
    } catch (const Error&) { return false; }        // it can't be read: applying it will say so
}

Bytes readFile(const std::string& p) {
    File f(p, "rb");
    Bytes b(f.size());
    f.seek(0);
    f.read(b.data(), b.size());
    return b;
}
void writeFile(const std::string& p, const void* data, size_t n) {
    File f(p, "wb");
    f.write(data, n);
    f.close();
}
void mkdirs(const std::string& p) {
    size_t start = p.find(":/");
    start = start == std::string::npos ? 1 : start + 2;
    for (size_t i = start; i <= p.size(); i++)
        if (i == p.size() || p[i] == '/') {
            std::string d = p.substr(0, i);
            if (!d.empty() && !dirExists(d)) mkdir(d.c_str(), 0777);
        }
    if (!dirExists(p)) throw Error(T("Can't create the folder ") + p);
}
void moveFile(const std::string& from, const std::string& to) {
    remove(to.c_str());
    if (rename(from.c_str(), to.c_str())) throw Error(T("Can't move ") + from + T(" to ") + to);
}
void removeTree(const std::string& p) {
    for (auto& it : listDir(p)) {
        std::string c = p + "/" + it.name;
        if (it.isDir) removeTree(c); else remove(c.c_str());
    }
    rmdir(p.c_str());
}
int64_t freeSpace(const std::string& p) {
    struct statvfs s;
    if (statvfs(p.c_str(), &s)) return -1;
    return (int64_t)s.f_bavail * (int64_t)(s.f_frsize ? s.f_frsize : s.f_bsize);
}
std::vector<DirItem> listDir(const std::string& p) {
    std::vector<DirItem> r;
    DIR* d = opendir(p.c_str());
    if (!d) return r;
    while (dirent* e = readdir(d)) {
        std::string n = e->d_name;
        if (n == "." || n == "..") continue;
        bool dir = e->d_type == DT_DIR;
        if (e->d_type == DT_UNKNOWN) dir = dirExists(p + "/" + n);
        r.push_back({n, dir});
    }
    closedir(d);
    std::sort(r.begin(), r.end(), [](auto& a, auto& b) { return toLower(a.name) < toLower(b.name); });
    return r;
}
int64_t folderSize(const std::string& p) {
    int64_t n = 0;
#ifdef __SWITCH__
    FsFileSystem* fs; char path[FS_MAX_PATH];
    if (fsdevTranslatePath(p.c_str(), &fs, path) < 0) return 0;
    FsDir d;
    if (R_FAILED(fsFsOpenDirectory(fs, path, FsDirOpenMode_ReadFiles, &d))) return 0;
    std::vector<FsDirectoryEntry> e(64);
    for (s64 k = 0; R_SUCCEEDED(fsDirRead(&d, &k, e.size(), e.data())) && k > 0;) for (s64 i = 0; i < k; i++) n += e[i].file_size;
    fsDirClose(&d);
#else
    for (auto& f : listDir(p)) if (!f.isDir) n += std::max<int64_t>(0, fileSize(p + "/" + f.name));
#endif
    return n;
}
void listFilesRecursive(const std::string& root, const std::string& rel, std::vector<std::string>& out) {
    for (auto& it : listDir(rel.empty() ? root : root + "/" + rel)) {
        std::string c = rel.empty() ? it.name : rel + "/" + it.name;
        if (it.isDir) listFilesRecursive(root, c, out); else out.push_back(c);
    }
}

std::string toLower(std::string s) {
    for (size_t i = 0; i < s.size(); i++) {
        uint8_t c = s[i], p = i ? s[i - 1] : 0;
        // accented capitals too (UTF-8 C3 80..9E), which the SD card doesn't tell apart either
        if ((c >= 'A' && c <= 'Z') || (p == 0xC3 && c >= 0x80 && c <= 0x9E && c != 0x97)) s[i] = c + 32;
    }
    return s;
}
std::string trim(const std::string& s) {
    size_t a = s.find_first_not_of(" \t\r\n"), b = s.find_last_not_of(" \t\r\n");
    return a == std::string::npos ? "" : s.substr(a, b - a + 1);
}
bool startsWith(const std::string& s, const char* p) { return s.compare(0, strlen(p), p) == 0; }
bool endsWith(const std::string& s, const char* p) { size_t n = strlen(p); return s.size() >= n && s.compare(s.size() - n, n, p) == 0; }
std::string normPath(std::string s) {
    std::replace(s.begin(), s.end(), '\\', '/');
    while (startsWith(s, "./")) s.erase(0, 2);
    return s;
}
bool safeRelative(const std::string& s) {
    if (s.empty() || s[0] == '/' || s.find(':') != std::string::npos) return false;
    return ("/" + s + "/").find("/../") == std::string::npos;
}
std::string extensionOf(const std::string& s) {
    size_t d = s.rfind('.'), b = s.rfind('/');
    return d == std::string::npos || (b != std::string::npos && d < b) ? "" : toLower(s.substr(d));
}
std::string stemOf(const std::string& s) {
    size_t b = s.rfind('/');
    std::string n = b == std::string::npos ? s : s.substr(b + 1);
    size_t d = n.rfind('.');
    return d == std::string::npos ? n : n.substr(0, d);
}
std::vector<std::string> readLines(const std::string& p) {
    std::vector<std::string> r;
    if (!fileExists(p)) return r;
    Bytes b = readFile(p);
    std::string cur;
    b.push_back('\n');
    for (auto c : b)
        if (c == '\n') { cur = trim(cur); if (!cur.empty()) r.push_back(cur); cur.clear(); }
        else cur += (char)c;
    return r;
}
