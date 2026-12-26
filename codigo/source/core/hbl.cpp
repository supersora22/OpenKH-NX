#include "hbl.h"
#include <algorithm>
#include <cstring>

namespace {
struct Fah { size_t aci, fah, size, list; uint32_t count, room; };     // room: bytes libres detras

Fah locate(const Bytes& b) {
    auto bad = [] { return Error(T("No reconozco este hbl.nsp y prefiero no tocarlo.")); };
    if (b.size() < 16 || memcmp(b.data(), "PFS0", 4)) throw bad();
    uint32_t n = rd<uint32_t>(b, 4), names = rd<uint32_t>(b, 8);
    if (n > 16 || names > 0x1000) throw bad();
    size_t strings = 16 + n * 24, data = strings + names, m = 0, len = 0;
    if (data > b.size()) throw bad();
    for (uint32_t i = 0; i < n; i++) {
        size_t p = 16 + i * 24, name = strings + rd<uint32_t>(b, p + 16);
        uint64_t off = rd<uint64_t>(b, p), size = rd<uint64_t>(b, p + 8);
        if (off > b.size() || size > b.size() || data + off + size > b.size() || name + 10 > data) throw bad();
        if (!memcmp(&b[name], "main.npdm", 10)) { m = data + off; len = size; }
    }
    if (len < 0x80 || memcmp(&b[m], "META", 4)) throw bad();
    size_t aciOff = rd<uint32_t>(b, m + 0x70), aciLen = rd<uint32_t>(b, m + 0x74), acidOff = rd<uint32_t>(b, m + 0x78), acidLen = rd<uint32_t>(b, m + 0x7C);
    if (aciLen < 0x40 || aciOff + aciLen > len || acidLen < 0x240 || acidOff + acidLen > len) throw bad();
    Fah f{}; f.aci = m + aciOff;
    if (memcmp(&b[f.aci], "ACI0", 4) || memcmp(&b[m + acidOff + 0x200], "ACID", 4)) throw bad();
    // El descriptor (ACID) no debe limitar la lista
    size_t fac = rd<uint32_t>(b, m + acidOff + 0x220);
    if (rd<uint32_t>(b, m + acidOff + 0x224) < 0x2C || fac + 0x2C > acidLen) throw bad();
    size_t q = m + acidOff + fac;
    if (b[q] != 1 || b[q + 1] != 0 || rd<uint64_t>(b, q + 12) || rd<uint64_t>(b, q + 20)) throw bad();
    size_t off = rd<uint32_t>(b, f.aci + 0x20); f.size = rd<uint32_t>(b, f.aci + 0x24);
    if (off < 0x40 || f.size < 0x20 || off + f.size > aciLen) throw bad();
    f.fah = f.aci + off;
    // version 1, lista de contenidos justo tras la cabecera y sin lista de partidas guardadas detras
    if (b[f.fah] != 1 || rd<uint32_t>(b, f.fah + 12) != 0x1C || rd<uint32_t>(b, f.fah + 24) != 0) throw bad();
    f.count = rd<uint32_t>(b, f.fah + 0x1C); f.list = f.fah + 0x20;
    if (f.count > 32 || rd<uint32_t>(b, f.fah + 16) != 4 + f.count * 8 || f.size != 0x20 + f.count * 8) throw bad();
    size_t next = aciLen;
    for (int i : {0x28, 0x30}) { size_t o = rd<uint32_t>(b, f.aci + i); if (o >= off + f.size) next = std::min(next, o); else if (o + rd<uint32_t>(b, f.aci + i + 4) > off) throw bad(); }
    f.room = (uint32_t)(next - off - f.size);
    return f;
}
void put32(Bytes& b, size_t p, uint32_t v) { memcpy(&b[p], &v, 4); }
}

bool hblCanRead(const Bytes& b, uint64_t id) {
    Fah f = locate(b);
    for (uint32_t i = 0; i < f.count; i++) if (rd<uint64_t>(b, f.list + i * 8) == id) return true;
    return false;
}

void hblAllow(Bytes& b, uint64_t id) {
    if (hblCanRead(b, id)) return;
    Fah f = locate(b);
    size_t end = f.fah + f.size;
    if (f.room < 8 || std::any_of(&b[end], &b[end] + 8, [](uint8_t c) { return c; })) throw Error(T("No queda sitio en este hbl.nsp para añadir el permiso."));
    memcpy(&b[end], &id, 8);
    put32(b, f.aci + 0x24, f.size + 8);
    put32(b, f.fah + 16, 4 + (f.count + 1) * 8);
    put32(b, f.fah + 20, f.size + 8);
    put32(b, f.fah + 0x1C, f.count + 1);
    if (!hblCanRead(b, id)) throw Error(T("No se ha podido añadir el permiso."));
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
