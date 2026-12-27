#include "hbl.h"
#include <algorithm>
#include <cstring>

namespace {
struct Fah { size_t aci, fah, size, list; uint32_t count, room; size_t entry, meta, len, aciLen; bool last; };     // room: free bytes after it; last: the ACI0 is the end of main.npdm, and that is the end of the file

Fah locate(const Bytes& b) {
    auto bad = [] { return Error(T("I don't recognise this hbl.nsp and would rather not touch it.")); };
    if (b.size() < 16 || memcmp(b.data(), "PFS0", 4)) throw bad();
    uint32_t n = rd<uint32_t>(b, 4), names = rd<uint32_t>(b, 8);
    if (n > 16 || names > 0x1000) throw bad();
    size_t strings = 16 + n * 24, data = strings + names, m = 0, len = 0, entry = 0;
    if (data > b.size()) throw bad();
    for (uint32_t i = 0; i < n; i++) {
        size_t p = 16 + i * 24, name = strings + rd<uint32_t>(b, p + 16);
        uint64_t off = rd<uint64_t>(b, p), size = rd<uint64_t>(b, p + 8);
        if (off > b.size() || size > b.size() || data + off + size > b.size() || name + 10 > data) throw bad();
        if (!memcmp(&b[name], "main.npdm", 10)) { m = data + off; len = size; entry = p; }
    }
    if (len < 0x80 || memcmp(&b[m], "META", 4)) throw bad();
    size_t aciOff = rd<uint32_t>(b, m + 0x70), aciLen = rd<uint32_t>(b, m + 0x74), acidOff = rd<uint32_t>(b, m + 0x78), acidLen = rd<uint32_t>(b, m + 0x7C);
    if (aciLen < 0x40 || aciOff + aciLen > len || acidLen < 0x240 || acidOff + acidLen > len) throw bad();
    Fah f{}; f.aci = m + aciOff;
    if (memcmp(&b[f.aci], "ACI0", 4) || memcmp(&b[m + acidOff + 0x200], "ACID", 4)) throw bad();
    // The descriptor (ACID) must not limit the list
    size_t fac = rd<uint32_t>(b, m + acidOff + 0x220);
    if (rd<uint32_t>(b, m + acidOff + 0x224) < 0x2C || fac + 0x2C > acidLen) throw bad();
    size_t q = m + acidOff + fac;
    if (b[q] != 1 || b[q + 1] != 0 || rd<uint64_t>(b, q + 12) || rd<uint64_t>(b, q + 20)) throw bad();
    size_t off = rd<uint32_t>(b, f.aci + 0x20); f.size = rd<uint32_t>(b, f.aci + 0x24);
    if (off < 0x40 || f.size < 0x20 || off + f.size > aciLen) throw bad();
    f.fah = f.aci + off;
    // version 1, content list right after the header and no save data list after it
    if (b[f.fah] != 1 || rd<uint32_t>(b, f.fah + 12) != 0x1C || rd<uint32_t>(b, f.fah + 24) != 0) throw bad();
    f.count = rd<uint32_t>(b, f.fah + 0x1C); f.list = f.fah + 0x20;
    if (f.count > 32 || rd<uint32_t>(b, f.fah + 16) != 4 + f.count * 8 || f.size != 0x20 + f.count * 8) throw bad();
    size_t next = aciLen;
    for (int i : {0x28, 0x30}) { size_t o = rd<uint32_t>(b, f.aci + i); if (o >= off + f.size) next = std::min(next, o); else if (o + rd<uint32_t>(b, f.aci + i + 4) > off) throw bad(); }
    f.room = (uint32_t)(next - off - f.size);
    f.entry = entry; f.meta = m; f.len = len; f.aciLen = aciLen;
    f.last = aciOff + aciLen == len && m + len == b.size();
    return f;
}
void put32(Bytes& b, size_t p, uint32_t v) { memcpy(&b[p], &v, 4); }
}

bool hblCanRead(const Bytes& b, uint64_t id) {
    Fah f = locate(b);
    for (uint32_t i = 0; i < f.count; i++) if (rd<uint64_t>(b, f.list + i * 8) == id) return true;
    return false;
}

void hblAllow(Bytes& b, const std::vector<uint64_t>& programs) {
    std::vector<uint64_t> add;
    for (auto id : programs) if (!hblCanRead(b, id)) add.push_back(id);
    if (add.empty()) return;
    Fah f = locate(b);
    const size_t extra = add.size() * 8;
    size_t end = f.fah + f.size;
    if (std::any_of(b.begin() + end, b.begin() + end + f.room, [](uint8_t c) { return c; })) throw Error(T("I don't recognise this hbl.nsp and would rather not touch it."));
    if (f.room < extra) {
        // It doesn't fit in the gap: make it wider, and move what comes after it in the ACI0
        size_t grow = align16(extra - f.room), rel = f.fah + f.size - f.aci;
        if (!f.last) throw Error(T("There's no room in this hbl.nsp to add the permission."));
        b.insert(b.begin() + end, grow, 0);
        for (size_t i : {0x28, 0x30}) { uint32_t o = rd<uint32_t>(b, f.aci + i); if (o >= rel) put32(b, f.aci + i, o + (uint32_t)grow); }
        put32(b, f.meta + 0x74, (uint32_t)(f.aciLen + grow));
        uint64_t len = f.len + grow;
        memcpy(&b[f.entry + 8], &len, 8);
    }
    memcpy(&b[end], add.data(), extra);
    const uint32_t count = f.count + (uint32_t)add.size(), size = (uint32_t)(f.size + extra);
    put32(b, f.aci + 0x24, size);
    put32(b, f.fah + 16, 4 + count * 8);
    put32(b, f.fah + 20, size);
    put32(b, f.fah + 0x1C, count);
    for (auto id : programs) if (!hblCanRead(b, id)) throw Error(T("The permission couldn't be added."));
}

std::string hblPath(const std::string& sd) {
    std::string path = "atmosphere/hbl.nsp", section;
    for (auto& raw : readLines(sd + "/atmosphere/config/override_config.ini")) {
        std::string l = trim(raw.substr(0, raw.find_first_of(";#")));
        if (l.empty()) continue;
        if (l[0] == '[') { section = toLower(l); continue; }
        size_t e = l.find('=');
        if (section == "[hbl_config]" && e != std::string::npos && toLower(trim(l.substr(0, e))) == "path") path = trim(l.substr(e + 1));
    }
    while (!path.empty() && path[0] == '/') path.erase(0, 1);
    return sd + "/" + path;
}
