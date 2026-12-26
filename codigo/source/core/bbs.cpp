#include "bbs.h"
#include <algorithm>
#include <cstring>

bool isArc(const Bytes& b) { return b.size() >= 16 && !memcmp(b.data(), "ARC\0", 4); }

std::vector<ArcEntry> readArc(const Bytes& b, bool withData) {
    if (!isArc(b)) throw Error(T("No es un archivo .arc válido"));
    int n = rd<uint16_t>(b, 6);
    std::vector<ArcEntry> r(n);
    for (int i = 0; i < n; i++) {
        size_t p = 16 + i * 32;
        auto& e = r[i];
        e.directory = rd<uint32_t>(b, p);
        uint32_t off = rd<uint32_t>(b, p + 4), len = rd<uint32_t>(b, p + 8);
        rd<uint32_t>(b, p + 28);
        const char* nm = (const char*)b.data() + p + 16;
        e.name.assign(nm, std::find(nm, nm + 16, '\0'));
        if (e.directory) continue;
        if (off > b.size() || len > b.size() - off) throw Error(T("Archivo .arc corrupto"));
        e.offset = off;
        if (withData) e.data.assign(b.begin() + off, b.begin() + off + len);
        else e.data.clear();
    }
    return r;
}

Bytes writeArc(const std::vector<ArcEntry>& es) {
    if (es.size() > 0x7fff) throw Error(T("Demasiados archivos en un .arc"));
    Bytes out(16 + es.size() * 32);
    memcpy(out.data(), "ARC\0", 4);
    uint16_t ver = 1, cnt = es.size();
    memcpy(&out[4], &ver, 2); memcpy(&out[6], &cnt, 2);
    for (size_t i = 0; i < es.size(); i++) {
        auto& e = es[i];
        if (e.name.size() > 16) throw Error(T("Nombre demasiado largo dentro de un .arc: ") + e.name);
        uint32_t m[4] = {e.directory, 0, 0, 0};
        if (!e.directory) { m[1] = out.size(); m[2] = e.data.size(); }
        memcpy(&out[16 + i * 32], m, 16);
        memcpy(&out[32 + i * 32], e.name.data(), e.name.size());
        out.insert(out.end(), e.data.begin(), e.data.end());
        out.resize(align16(out.size()));
    }
    return out;
}

static void scanTm2(const Bytes& b, size_t base, std::vector<int32_t>& o) {
    if (base + 16 > b.size() || memcmp(&b[base], "TIM2", 4)) return;
    int n = rd<uint16_t>(b, base + 6);
    size_t p = base + 16;
    while (n-- > 0 && p + 16 <= b.size()) {
        uint32_t total = rd<uint32_t>(b, p);
        o.push_back(p + rd<uint16_t>(b, p + 12));
        if (!total) break;
        p += total;
    }
}
static void scanPmo(const Bytes& b, size_t base, std::vector<int32_t>& o) {
    if (base + 0xA0 > b.size() || memcmp(&b[base], "PMO", 4)) return;
    int n = b[base + 8];
    for (int i = 0; i < n; i++) {
        uint32_t t = rd<uint32_t>(b, base + 0xA0 + i * 32);
        if (t) scanTm2(b, base + t, o);
    }
}
std::vector<int32_t> scanTextures(const Bytes& b) {
    std::vector<int32_t> o;
    if (isArc(b)) {
        for (auto& e : readArc(b, false))
            if (!e.directory) { scanTm2(b, e.offset, o); scanPmo(b, e.offset, o); }
    } else { scanTm2(b, 0, o); scanPmo(b, 0, o); }
    return o;
}

std::vector<TextureSlot> takeTextureTable(Bytes& b) {
    if (!isArc(b)) return {};
    auto es = readArc(b, false);
    size_t end = 16 + es.size() * 32;
    for (size_t i = 0; i < es.size(); i++) if (!es[i].directory) end = std::max(end, es[i].offset + rd<uint32_t>(b, 24 + i * 32));
    for (size_t start : {align16(end), end}) {
        std::vector<TextureSlot> r;
        size_t p = start;
        for (; p + 36 <= b.size() && b[p]; p += 36) {
            const char* n = (const char*)&b[p];
            TextureSlot s{std::string(n, std::find(n, n + 32, '\0')), rd<int32_t>(b, p + 32)};
            if (s.name.size() > 31 || s.name.find('.') == std::string::npos || s.offset < 16 || (size_t)s.offset >= end) break;
            r.push_back(s);
        }
        // Tras la tabla solo puede quedar relleno
        if (r.empty() || b.size() - p >= 36 || std::any_of(b.begin() + p, b.end(), [](uint8_t c) { return c && c != 0xCD; })) continue;
        b.resize(start);
        std::sort(r.begin(), r.end(), [](auto& x, auto& y) { return x.name < y.name; });    // el juego las lista por nombre
        return r;
    }
    return {};
}

// Contenedores sin analizar (.l2d y otros): todos los TIM2 que haya dentro
static std::vector<int32_t> scanEmbedded(const Bytes& b) {
    std::vector<int32_t> o;
    for (size_t p = 0; p + 16 <= b.size(); p += 4)
        if (b[p] == 'T' && !memcmp(&b[p], "TIM2", 4)) scanTm2(b, p, o);
    return o;
}

int32_t remapTexture(const Bytes& old, const Bytes& now, int32_t off) {
    if (off < 0 || (size_t)off >= old.size()) return off;
    if (isArc(old) && isArc(now)) {
        auto a = readArc(old), b = readArc(now);
        for (size_t i = 0; i < a.size(); i++) {
            if (a[i].directory || (size_t)off < a[i].offset || (size_t)off >= a[i].offset + a[i].data.size()) continue;
            // mismo nombre y misma aparicion (hay .arc con nombres repetidos)
            int nth = 0;
            for (size_t j = 0; j < i; j++) nth += a[j].name == a[i].name && !a[j].directory;
            for (auto& e : b)
                if (e.name == a[i].name && !e.directory && nth-- == 0) {
                    int32_t r = remapTexture(a[i].data, e.data, off - a[i].offset);
                    return r < 0 ? -1 : r + (int32_t)e.offset;
                }
            return -1;
        }
        return off;
    }
    if (old == now) return off;
    auto a = scanTextures(old), b = scanTextures(now);
    if (std::find(a.begin(), a.end(), off) == a.end()) { a = scanEmbedded(old); b = scanEmbedded(now); }
    auto it = std::find(a.begin(), a.end(), off);
    if (it == a.end()) return (size_t)off < now.size() ? off : -1;  // .txa/.fep: se conserva la posicion
    size_t k = it - a.begin();
    if (a.size() != b.size()) {     // se han añadido o quitado texturas: buscar la misma por contenido
        auto same = [&](const Bytes& d, int32_t t) {
            return t >= 48 && (size_t)t + 64 <= d.size() && off >= 48 && (size_t)off + 64 <= old.size() &&
                   !memcmp(&old[off - 48], &d[t - 48], 112);
        };
        // puede haber varias identicas (por ejemplo, transparentes): se respeta su orden
        int nth = 0;
        for (size_t i = 0; i < k; i++) nth += same(old, a[i]);
        for (int32_t t : b) if (same(now, t) && nth-- == 0) return t;
    }
    return k < b.size() ? b[k] : -1;
}
