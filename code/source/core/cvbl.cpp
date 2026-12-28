#include "cvbl.h"
#include <algorithm>
#include <cstring>

namespace {
const uint32_t Vertices = 1, End = 0x8000, Head = 32;       // sections: type, length... The vertices come after 32 bytes
const uint8_t Skip = 0x10;                                  // second byte of the pair at +14: no triangle ends here

// Order in which the vertices have to be; those of `cut` don't end a triangle
struct Strip { std::vector<uint32_t> v; std::vector<bool> cut; };

bool needsFix(const uint8_t* v, uint32_t n, size_t size) {
    uint32_t run = 0;
    for (uint32_t i = 0; i < n; i++) {
        if (v[i * size + 15] & Skip) { run++; continue; }
        if (i < 2 || (run && run != 2)) return true;
        run = 0;
    }
    return false;
}
Strip rebuild(const uint8_t* v, uint32_t n, size_t size) {
    Strip s;
    auto add = [&](uint32_t i, bool cut) { s.v.push_back(i); s.cut.push_back(cut); };
    for (uint32_t i = 2; i < n; i++) {
        if (v[i * size + 15] & Skip) continue;
        size_t k = s.v.size();
        if (k < 2 || s.v[k - 1] != i - 1 || s.v[k - 2] != i - 2) { add(i - 2, true); add(i - 1, true); }
        add(i, false);
    }
    return s;
}
}

bool fixStrips(Bytes& b) {
    if (b.size() < 16) return false;
    auto u32 = [&](size_t p) { return rd<uint32_t>(b, p); };
    auto u16 = [&](size_t p) { return rd<uint16_t>(b, p); };
    const size_t table = 16 + (u16(10) == 1 ? (size_t)u16(8) * 32 : 0);
    const uint32_t meshes = u32(4);
    if (!meshes || meshes > 0x10000 || table + (size_t)meshes * 16 > b.size()) return false;

    std::vector<std::pair<uint32_t, uint32_t>> order;       // offset, mesh
    for (uint32_t i = 0; i < meshes; i++) order.push_back({u32(table + i * 16 + 12), i});
    std::sort(order.begin(), order.end());

    Bytes out;
    out.reserve(b.size() + b.size() / 2);
    size_t done = 0;                                        // what has already been copied
    bool changed = false;
    auto copy = [&](size_t to) { out.insert(out.end(), b.begin() + done, b.begin() + to); done = to; };
    std::vector<uint32_t> moved(meshes);
    for (size_t m = 0; m < order.size(); m++) {
        const size_t at = order[m].first;
        if (m && order[m - 1].first == at) { moved[order[m].second] = moved[order[m - 1].second]; continue; }
        const uint16_t style = u16(table + order[m].second * 16 + 2);
        const size_t size = style == 8 ? 48 : style == 9 ? 80 : style == 10 ? 16 : 0;
        if (!size || at < done || at < table + (size_t)meshes * 16 || at + 16 > b.size()) return false;
        copy(at);
        moved[order[m].second] = (uint32_t)out.size();
        for (size_t p = at + 16;;) {
            if (p + 8 > b.size()) return false;
            const uint32_t type = u32(p), len = u32(p + 4);
            if (type == End) break;
            if (len < 8 || len > b.size() - p) return false;
            if (type == Vertices) {
                if (len < Head) return false;
                const uint32_t n = u32(p + 8);
                if (n > (len - Head) / size) return false;
                const uint8_t* v = b.data() + p + Head;
                Strip s;
                if (needsFix(v, n, size)) s = rebuild(v, n, size);
                if (!s.v.empty() && s.v.size() < 0xFFFF) {      // the game numbers them with 16 bits
                    copy(p + Head);
                    const size_t start = out.size() - Head;
                    for (size_t i = 0; i < s.v.size(); i++) {
                        const uint8_t* from = v + s.v[i] * size;
                        out.insert(out.end(), from, from + size);
                        if (s.cut[i]) { out[out.size() - size + 14] = 0; out[out.size() - size + 15] = Skip; }
                    }
                    done = p + Head + n * size;
                    copy(p + len);
                    const uint32_t count = (uint32_t)s.v.size(), length = (uint32_t)(out.size() - start);
                    memcpy(&out[start + 4], &length, 4);
                    memcpy(&out[start + 8], &count, 4);
                    changed = true;
                }
            }
            p += len;
        }
    }
    if (!changed) return false;
    copy(b.size());
    for (uint32_t i = 0; i < meshes; i++) memcpy(&out[table + i * 16 + 12], &moved[i], 4);
    b.swap(out);
    return true;
}
