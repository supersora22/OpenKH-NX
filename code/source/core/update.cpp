#include "update.h"
#include "game.h"
#include <cstring>

static const char* const Url = "https://github.com/supersora22/OpenKH-NX/releases/latest/download/";
// Each console has its file in the same release
static std::string url() { return std::string(Url) + (nx2 ? "openkh-nx2.nro" : "openkh-nx.nro"); }

// The version that counts is the one in the file itself, whatever the tag on GitHub is called
std::string nroVersion(const Bytes& b) {
    auto bad = [] { return Error(T("The downloaded file isn't a valid version of the app.")); };
    if (b.size() < 0x80 || memcmp(&b[0x10], "NRO0", 4)) throw bad();
    size_t a = rd<uint32_t>(b, 0x18);
    if (a > b.size() || b.size() - a < 0x38 || memcmp(&b[a], "ASET", 4)) throw bad();
    uint64_t off = rd<uint64_t>(b, a + 0x18), size = rd<uint64_t>(b, a + 0x20);
    if (size != 0x4000 || off > b.size() - a || b.size() - a - off < size) throw bad();
    const char* n = (const char*)&b[a + off];
    if (strncmp(n, nx2 ? "OpenKH-NX2" : "OpenKH-NX", 0x200)) throw bad();
    std::string v(n + 0x3060, strnlen(n + 0x3060, 16));
    if (v.empty() || v.find_first_not_of("0123456789.") != std::string::npos) throw bad();
    return v;
}

bool newerVersion(const std::string& a, const std::string& b) {
    const char *p = a.c_str(), *q = b.c_str();
    while (*p || *q) {
        char *e, *f;
        long x = strtol(p, &e, 10), y = strtol(q, &f, 10);
        if (x != y) return x > y;
        if (e == p && f == q) return false;
        p = *e == '.' ? e + 1 : e; q = *f == '.' ? f + 1 : f;
    }
    return false;
}

std::string latestVersion(const Connector& net) {
    const std::string to = httpLocation(net, url()), mark = "/releases/download/";
    size_t a = to.find(mark), b = a == std::string::npos ? a : to.find('/', a + mark.size());
    if (b == std::string::npos) return "";
    std::string tag = to.substr(a + mark.size(), b - a - mark.size());
    if (!tag.empty() && (tag[0] == 'v' || tag[0] == 'V')) tag.erase(0, 1);
    return tag.empty() || !isdigit((unsigned char)tag[0]) || tag.find_first_not_of("0123456789.") != std::string::npos ? "" : tag;
}

AppRelease fetchApp(const Connector& net, const Progress& cb) {
    AppRelease r;
    httpGet(net, url(), [&](const uint8_t* d, size_t n, int64_t total) {
        if (r.nro.size() + n > (32u << 20)) throw Error(T("Answer too big"));
        r.nro.insert(r.nro.end(), d, d + n);
        if (!cb(T("Downloading the latest version"), total > 0 ? (float)r.nro.size() / total : 0.5f)) throw Cancelled();
    });
    r.version = nroVersion(r.nro);
    return r;
}
