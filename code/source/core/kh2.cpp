#include "kh2.h"
#include "egs.h"
#include "yamldoc.h"
#include <algorithm>
#include <climits>
#include <cstdlib>
#include <map>
#include <unordered_map>

namespace {
#include "kh2_tables.inc"

template <class V> void wr(Bytes& b, size_t p, V v) { memcpy(&b[p], &v, sizeof v); }
template <class V> void add(Bytes& b, V v) { size_t p = b.size(); b.resize(p + sizeof v); wr(b, p, v); }
size_t alignTo(size_t v, size_t a) { return (v + a - 1) / a * a; }
bool is(const Bytes& b, size_t p, const char* magic) { size_t n = strlen(magic); return p <= b.size() && b.size() - p >= n && !memcmp(&b[p], magic, n); }
Bytes slice(const Bytes& b, size_t p, size_t n) {
    if (p > b.size() || n > b.size() - p) throw Error(T("Truncated or corrupt file"));
    return Bytes(b.begin() + p, b.begin() + p + n);
}
}

// ---------------------------------------------------------------- BAR

static const char BarMagic[] = {'B', 'A', 'R', 1, 0};
bool isBar(const Bytes& b) { return b.size() >= 16 && is(b, 0, BarMagic); }

int barType(const std::string& name) {
    static const std::map<std::string, int> types = {{"dummy", 0}, {"binary", 1}, {"list", 2}, {"bdx", 3}, {"model", 4}, {"drawoctaltree", 5}, {"collisionoctaltree", 6},
        {"modeltexture", 7}, {"dpx", 8}, {"motion", 9}, {"tim2", 10}, {"cameraoctaltree", 11}, {"areadataspawn", 12}, {"areadatascript", 13}, {"fogcolor", 14}, {"coloroctaltree", 15},
        {"motiontriggers", 16}, {"anb", 17}, {"pax", 18}, {"mapcollision2", 19}, {"motionset", 20}, {"bgobjplacement", 21}, {"event", 22}, {"modelcollision", 23}, {"imgd", 24}, {"seqd", 25},
        {"layout", 28}, {"imgz", 29}, {"animationmap", 30}, {"seb", 31}, {"wd", 32}, {"unknown33", 33}, {"iopvoice", 34}, {"rawbitmap", 36}, {"memorycard", 37}, {"wrappedcollisiondata", 38},
        {"unknown39", 39}, {"unknown40", 40}, {"unknown41", 41}, {"minigame", 42}, {"jimidata", 43}, {"progress", 44}, {"synthesis", 45}, {"barunknown", 46}, {"vibration", 47}, {"vag", 48}};
    auto it = types.find(toLower(name));
    if (it != types.end()) return it->second;
    char* end;
    long n = strtol(name.c_str(), &end, 10);
    return name.empty() || *end || n < 0 || n > 0xffff ? -1 : (int)n;
}

Bar readBar(const Bytes& b) {
    if (!isBar(b)) throw Error(T("it isn't a BAR container"));
    Bar r;
    r.motionset = rd<int32_t>(b, 12);
    uint32_t n = rd<uint32_t>(b, 4);
    if (n > (b.size() - 16) / 16) throw Error(T("Truncated or corrupt file"));
    for (uint32_t i = 0; i < n; i++) {
        size_t p = 16 + i * 16;
        BarEntry e;
        e.type = rd<uint16_t>(b, p); e.link = rd<uint16_t>(b, p + 2);
        const char* s = (const char*)&b[p + 4];
        e.name.assign(s, std::find(s, s + 4, '\0'));
        int32_t off = rd<int32_t>(b, p + 8), size = rd<int32_t>(b, p + 12);
        if (off != -1) e.data = slice(b, std::min<size_t>((uint32_t)off, b.size()), std::min<size_t>((uint32_t)size, b.size() - std::min<size_t>((uint32_t)off, b.size())));
        r.entries.push_back(std::move(e));
    }
    return r;
}

Bytes writeBar(const Bar& a) {
    auto align = [](const BarEntry& e) -> size_t {
        switch (e.type) {
        case 7: case 36: return 0x80;
        case 10: case 31: case 32: case 34: case 37: return 0x40;
        case 4: case 6: case 9: case 11: case 15: case 17: case 18: case 19: case 20: case 24: case 25: case 28: case 29: case 30: case 38: case 39: case 42: case 44: case 46: case 48: return 0x10;
        default: return isBar(e.data) ? 0x80 : 4;
        }
    };
    const size_t n = a.entries.size();
    Bytes o(16 + n * 16);
    memcpy(o.data(), BarMagic, 4);
    wr<uint32_t>(o, 4, n); wr<int32_t>(o, 12, a.motionset);
    std::map<std::pair<std::string, int>, std::pair<size_t, size_t>> first;
    size_t off = o.size();
    for (size_t i = 0; i < n; i++) {
        auto& e = a.entries[i];
        size_t p = 16 + i * 16, at, len;
        off = alignTo(off, align(e));
        if (e.link) {
            auto it = first.find({e.name, e.type});
            if (it == first.end()) throw Error(T("link without a target inside the BAR: ") + e.name);
            at = it->second.first; len = it->second.second;
        } else {
            at = off; len = e.data.size();
            first[{e.name, e.type}] = {at, len};
            off += len;
            o.resize(std::max(o.size(), at));
            o.insert(o.end(), e.data.begin(), e.data.end());
        }
        if (o.size() > 0x7fffff00) throw Error(T("file too big"));
        wr<uint16_t>(o, p, e.type); wr<uint16_t>(o, p + 2, e.link);
        memcpy(&o[p + 4], e.name.c_str(), std::min<size_t>(4, e.name.size()));
        wr<uint32_t>(o, p + 8, at); wr<uint32_t>(o, p + 12, len);
    }
    return o;
}

// ---------------------------------------------------------------- texture positions

namespace {
using Slots = std::vector<int32_t>;
const int32_t Hd = 0x20000000;

void scanImd(const Bytes& b, size_t at, Slots& o) { o.push_back((int32_t)(at + rd<int32_t>(b, at + 8) + Hd)); }
void scanImz(const Bytes& b, size_t at, Slots& o) {
    int32_t n = rd<int32_t>(b, at + 12);
    for (int32_t i = 0; i < n; i++) {
        size_t p = at + rd<uint32_t>(b, at + 16 + i * 8);
        if (is(b, p, "IMGD")) scanImd(b, p, o);
    }
}
void scanTm2(const Bytes& b, size_t at, Slots& o) {
    int n = rd<int16_t>(b, at + 6);
    size_t p = at + 16;
    for (int i = 0; i < n; i++) {
        uint32_t total = rd<uint32_t>(b, p);
        if (!i && !total && n > 1) return;
        o.push_back((int32_t)(p + rd<int16_t>(b, p + 12) + Hd));
        p += total;
    }
}
void scanPax(const Bytes& b, size_t at, Slots& o) {
    size_t dpx = at + rd<uint32_t>(b, at + 12);
    size_t list = dpx + 16 + (size_t)rd<uint32_t>(b, dpx + 12) * 32;
    uint32_t count = rd<uint32_t>(b, list);
    for (uint32_t d = 0; d < count; d++) {
        size_t dpd = dpx + rd<uint32_t>(b, list + 4 + d * 4);
        size_t tex = dpd + 8 + (size_t)rd<uint32_t>(b, dpd + 4) * 4;
        uint32_t n = rd<uint32_t>(b, tex);
        struct Tex { int16_t group; uint32_t off; int32_t shift; };
        std::vector<Tex> v;
        for (uint32_t t = 0; t < n; t++) {
            uint32_t q = rd<uint32_t>(b, tex + 4 + t * 4);
            v.push_back({rd<int16_t>(b, dpd + q), q, rd<int32_t>(b, dpd + q + 8)});
        }
        std::stable_sort(v.begin(), v.end(), [](auto& x, auto& y) { return x.group < y.group; });
        std::map<int16_t, uint32_t> base;
        int32_t other = 0;
        for (size_t t = 0; t < v.size(); t++) {
            base.emplace(v[t].group, v[t].off + 0x20);
            int32_t f = (int32_t)(dpd + base[v[t].group]);          // in effects the game doesn't set the flag
            const bool same = t && v[t].group == v[t - 1].group;
            if (!same) other = 0;
            // The ones that only shift another texture share its HD version
            if (same && (v[t].shift || v[t - 1].shift)) o.back() = f;
            else if (same) {                                        // the same image with another palette: +1, +2...
                if (!other) o.back() = f + ++other + Hd;
                o.push_back(f + ++other + Hd);
            }
            else o.push_back(f);
        }
    }
}
void scanRaw(const Bytes& b, size_t at, size_t size, Slots& o) {
    if (rd<int32_t>(b, at) == -1) {     // several texture sets in one
        uint32_t n = rd<uint32_t>(b, at + 4);
        for (uint32_t i = 0; i < n; i++) {
            uint32_t from = rd<uint32_t>(b, at + 8 + i * 4), to = i + 1 < n ? rd<uint32_t>(b, at + 12 + i * 4) : (uint32_t)size;
            if (from < 32 || from >= to || to > size || rd<int32_t>(b, at + from) == -1) throw Error(T("Truncated or corrupt file"));
            scanRaw(b, at + from, to - from, o);
        }
        return;
    }
    uint32_t infos = rd<uint32_t>(b, at + 8), n = rd<uint32_t>(b, at + 12), order = rd<uint32_t>(b, at + 16), clut = rd<uint32_t>(b, at + 20), gs = rd<uint32_t>(b, at + 24);
    if (n > size || infos > size) throw Error(T("Truncated or corrupt file"));
    auto psm = [&](uint32_t i) { return (uint32_t)(rd<uint64_t>(b, at + gs + 0x70 + i * 0xA0) >> 20) & 0x3f; };
    int wide = 0, p4 = 0, p8 = 0;
    for (uint32_t i = 0; i < n; i++) wide += psm(i) != 20;
    std::map<int, Slots> extra;     // TEXA: animations that go after their texture
    for (size_t p = at; p + 4 <= at + size && p + 4 <= b.size(); p++)
        if (b[p] == 'T' && !memcmp(&b[p], "TEXA", 4)) {
            int img = rd<int16_t>(b, p + 10);
            extra[img].push_back((int32_t)(p + rd<int32_t>(b, p + 0x28) + 8 + img * 16 + Hd));
        }
    for (uint32_t i = 0; i < n; i++) {
        uint32_t k = rd<uint8_t>(b, at + order + i);
        int32_t f = (int32_t)(at + rd<int32_t>(b, at + clut + 0x90 + k * 0x90 + 116) + Hd);
        f += psm(i) == 20 ? p4++ + wide * 16 : p8++ * 16;
        o.push_back(f);
        for (int32_t x : extra[i]) o.push_back(x);
    }
}
}

std::vector<int32_t> scanKh2(const std::string& name, const Bytes& b) {
    Slots o;
    const std::string ext = extensionOf(name);
    auto any = [&](std::initializer_list<const char*> l) { for (auto e : l) if (ext == e) return true; return false; };
    if (ext == ".imd") { if (is(b, 0, "IMGD")) scanImd(b, 0, o); return o; }
    if (ext == ".imz") { if (is(b, 0, "IMGZ")) scanImz(b, 0, o); return o; }
    if (ext == ".pax") { if (is(b, 0, "PAX_")) scanPax(b, 0, o); return o; }
    if (ext == ".tm2") { if (is(b, 0, "TIM2")) scanTm2(b, 0, o); return o; }
    if (!any({".2dd", ".2ld", ".bar", ".bin", ".mag", ".map", ".mdlx", ".fm", ".fr", ".gr", ".it", ".sp", ".us", ".uk", ".jp"}) || !is(b, 0, "BAR") || b.size() < 16) return o;
    Slots tim, pax, tm2, imd, imz, raw, audio;
    int32_t n = rd<int32_t>(b, 4);
    for (int32_t i = 0; i < n; i++) {
        size_t p = 16 + (size_t)i * 16, off = rd<uint32_t>(b, p + 8), size = rd<uint32_t>(b, p + 12);
        switch (rd<int32_t>(b, p)) {        // type and link together: links don't count
        case 7: if (size >= 32 && (!rd<int32_t>(b, off) || rd<int32_t>(b, off) == -1)) scanRaw(b, off, size, tim); break;
        case 10: if (is(b, off, "TIM2")) scanTm2(b, off, tm2); break;
        case 18: if (is(b, off, "PAX")) scanPax(b, off, pax); break;
        case 24: if (is(b, off, "IMGD")) scanImd(b, off, imd); break;
        case 29: if (is(b, off, "IMGZ")) scanImz(b, off, imz); break;
        case 31: case 34: if (is(b, off, "ORIGIN")) audio.push_back(-1); break;
        case 36: raw.push_back((int32_t)(off + Hd)); break;
        case 46:
            if (is(b, off, "BAR")) {
                int32_t m = rd<int32_t>(b, off + 4);
                for (int32_t s = 0; s < m; s++) {
                    size_t q = off + 16 + (size_t)s * 16, at = off + rd<uint32_t>(b, q + 8);
                    int type = rd<int32_t>(b, q);
                    if (type == 24 && is(b, at, "IMGD")) scanImd(b, at, imd);
                    if (type == 29 && is(b, at, "IMGZ")) scanImz(b, at, imz);
                }
            }
            break;
        }
    }
    for (auto* v : {&tim, &pax, &tm2, &imd, &imz, &raw, &audio}) o.insert(o.end(), v->begin(), v->end());
    return o;
}

// ---------------------------------------------------------------- texts

namespace {
int commandSize(uint8_t c) {
    switch (c) {
    case 0x04: case 0x06: case 0x09: case 0x0a: case 0x0b: case 0x0c: case 0x0e: case 0x16: case 0x19: case 0x1a: case 0x1b: case 0x1c: case 0x1d: case 0x1e: case 0x1f: return 1;
    case 0x12: case 0x14: case 0x15: case 0x18: return 2;
    case 0x08: return 3;
    case 0x07: case 0x11: case 0x13: return 4;
    case 0x0f: return 5;
    case 0x05: return 6;
    default: return 0;
    }
}

Bytes encodeText(const std::string& s, const std::unordered_map<uint32_t, uint8_t>& chars) {
    Bytes o;
    auto bad = [&](const std::string& what) { return Error(T("invalid text command: ") + what); };
    for (size_t i = 0; i < s.size();) {
        if (s[i] == '\r') { i++; continue; }
        if (s[i] == '\t') { o.push_back(0x73); i++; continue; }
        if (s[i] == '{') {
            size_t e = s.find('}', i);
            if (e == std::string::npos) throw bad(s.substr(i));
            std::string t = s.substr(i + 1, e - i - 1);
            i = e + 1;
            if (t.empty() || t[0] != ':') {
                auto* c = std::find_if(std::begin(Complex), std::end(Complex), [&](auto& x) { return t == x.name; });
                if (c == std::end(Complex)) throw bad(t);
                o.push_back((uint8_t)c->code);
                continue;
            }
            size_t sp = t.find(' ');
            std::string cmd = t.substr(1, sp == std::string::npos ? sp : sp - 1), arg = sp == std::string::npos ? "" : trim(t.substr(sp));
            Bytes data;
            auto hexes = [&](const std::string& h) { char* end; unsigned long v = strtoul(h.c_str(), &end, 16); if (h.empty() || h.size() > 2 || *end) throw bad(t); data.push_back((uint8_t)v); };
            auto words = [&](char sep, auto f) { for (size_t a = 0; a <= arg.size();) { size_t b = std::min(arg.find(sep, a), arg.size()); f(arg.substr(a, b - a)); a = b + 1; } };
            if (cmd == "unk") { words(' ', hexes); o.insert(o.end(), data.begin(), data.end()); continue; }
            auto* c = std::find_if(std::begin(Commands), std::end(Commands), [&](auto& x) { return cmd == x.name; });
            if (c == std::end(Commands)) throw bad(t);
            if (cmd == "icon") {
                auto* q = std::find_if(std::begin(Icons), std::end(Icons), [&](auto& x) { return arg == x.name; });
                if (q == std::end(Icons)) throw bad(t);
                data.push_back((uint8_t)q->code);
            } else if (cmd == "scale" || cmd == "width") data.push_back((uint8_t)atoi(arg.c_str()));
            else if (cmd == "color") {
                std::string h = arg.empty() || arg[0] != '#' ? arg : arg.substr(1);
                if (h.size() < 8) throw bad(t);
                for (int k = 0; k < 4; k++) hexes(h.substr(k * 2, 2));
            } else if (cmd == "position") {
                std::vector<int> v;
                words(',', [&](const std::string& x) { v.push_back(atoi(trim(x).c_str())); });
                v.resize(2);
                for (int x : v) { data.push_back((uint8_t)x); data.push_back((uint8_t)(x >> 8)); }
            } else if (c->size) words(' ', hexes);
            if ((int)data.size() < c->size) throw bad(t);
            o.push_back((uint8_t)c->code);
            o.insert(o.end(), data.begin(), data.begin() + c->size);
            continue;
        }
        uint32_t c = (uint8_t)s[i]; int n = c < 0x80 ? 1 : c < 0xE0 ? 2 : c < 0xF0 ? 3 : 4;
        std::string shown = s.substr(i, n);
        if (n > 1) { c &= 0xFF >> (n + 1); for (int k = 1; k < n; k++) c = c << 6 | (i + k < s.size() ? (uint8_t)s[i + k] & 0x3F : 0); }
        i += n;
        auto it = chars.find(c);
        if (it == chars.end()) throw Error(T("the game doesn't have this character: ") + shown);
        o.push_back(it->second);
    }
    o.push_back(0);
    return o;
}

struct Msg { int32_t id; Bytes data; int link = -1; uint32_t offset = 0; bool target = false; };
}

Bytes patchMessages(const Bytes& in, const Bytes& yml, const std::string& language) {
    if (language.empty()) throw Error(T("the language is missing ('language')"));
    if (language == "jp" || language == "je") throw Error(T("Japanese texts aren't supported yet"));
    std::unordered_map<uint32_t, uint8_t> chars;
    if (language == "tr") for (auto& c : CharsTr) chars[c[0]] = (uint8_t)c[1];
    else for (auto& c : CharsIntl) chars[c[0]] = (uint8_t)c[1];
    std::vector<Msg> v;
    std::unordered_map<int, size_t> byId;
    if (in.size() >= 8 && rd<uint32_t>(in, 0) == 1) {
        uint32_t n = rd<uint32_t>(in, 4);
        for (uint32_t i = 0; i < n; i++) {
            Msg m; m.id = rd<int32_t>(in, 8 + i * 8);
            size_t p = rd<uint32_t>(in, 12 + i * 8), e = p;
            for (;;) { uint8_t c = rd<uint8_t>(in, e); e += 1 + commandSize(c); if (!c) break; }
            m.data = slice(in, p, e - p);
            byId.emplace(m.id, v.size());
            v.push_back(std::move(m));
        }
    }
    YamlDoc d(yml, T("text list"));
    d.each(d.root(), [&](yaml_node_t* n) {
        std::string t = d.str(n, "id");
        bool hexa = t.size() > 2 && t[1] == 'x';
        char* end;
        unsigned long id = strtoul(t.c_str() + (hexa ? 2 : 0), &end, hexa ? 16 : 10);
        if (t.empty() || *end || id > 0xffff) throw Error(T("invalid text number: ") + t);
        auto* text = d.get(n, language.c_str());
        if (!text) return;
        Bytes b;
        try { b = encodeText(d.text(text), chars); }
        catch (const std::exception& e) { throw Error(t + ": " + e.what()); }
        auto it = byId.find((int)id);
        if (it != byId.end()) v[it->second].data = b;
        else { byId[(int)id] = v.size(); Msg m; m.id = (int32_t)id; m.data = b; v.push_back(m); }
    });
    // Each text is stored only once, even when it is the end of another. They all end in 0: they are looked up by their last 4 bytes
    std::stable_sort(v.begin(), v.end(), [](auto& a, auto& b) { return a.id < b.id; });
    std::unordered_map<uint32_t, std::vector<std::pair<uint32_t, uint32_t>>> ends;
    for (size_t i = 0; i < v.size(); i++)
        for (size_t p = 3; p < v[i].data.size(); p++) if (!v[i].data[p]) ends[rd<uint32_t>(v[i].data, p - 3)].push_back({(uint32_t)i, (uint32_t)p + 1});
    std::unordered_map<int32_t, size_t> firstId;
    for (size_t i = 0; i < v.size(); i++) firstId.emplace(v[i].id, i);
    for (size_t i = 0; i < v.size(); i++) {
        auto& a = v[i];
        if (a.target) continue;
        auto link = [&](size_t x, uint32_t at) { a.link = (int)x; a.offset = at; v[x].target = true; };
        if (a.data.size() >= 4) {
            auto& c = ends[rd<uint32_t>(a.data, a.data.size() - 4)];
            for (auto& q : c) {
                auto& x = v[q.first];
                if (q.first == i || x.link >= 0 || q.second < a.data.size() || memcmp(&x.data[q.second - a.data.size()], a.data.data(), a.data.size())) continue;
                link(q.first, q.second - (uint32_t)a.data.size());
                break;
            }
        } else for (size_t x = 0; x < v.size(); x++) {
            if (x == i || v[x].link >= 0) continue;
            auto f = std::search(v[x].data.begin(), v[x].data.end(), a.data.begin(), a.data.end());
            if (f != v[x].data.end()) { link(x, (uint32_t)(f - v[x].data.begin())); break; }
        }
    }
    uint32_t off = 8 + (uint32_t)v.size() * 8;
    for (auto& m : v) if (m.link < 0) { m.offset = off; off += (uint32_t)m.data.size(); }
    Bytes o;
    add<uint32_t>(o, 1); add<uint32_t>(o, v.size());
    for (auto& m : v) { add<int32_t>(o, m.id); add<uint32_t>(o, m.link < 0 ? m.offset : v[m.link].offset + m.offset); }
    for (auto& m : v) if (m.link < 0) o.insert(o.end(), m.data.begin(), m.data.end());
    return o;
}

// ---------------------------------------------------------------- tables

namespace {
struct Field { std::string name; char kind = 'u'; int bytes = 1, count = 0; size_t at = 0; std::vector<std::pair<std::string, int64_t>> names; std::vector<Field> sub; size_t size() const { size_t n = bytes; if (!sub.empty()) n = sub.back().at + sub.back().size(); return n * std::max(1, count); } };

std::vector<Field> parseSchema(const char*& s) {
    std::vector<Field> v;
    size_t at = 0;
    while (*s && *s != '}') {
        if (*s == ' ') { s++; continue; }
        Field f;
        while (*s != ':') f.name += *s++;
        s++;
        if (*s == '{') { s++; f.sub = parseSchema(s); s++; }
        else {
            f.kind = *s++; f.bytes = *s++ - '0';
            if (*s == '(') while (*s != ')') { std::string n; for (s++; *s != '='; s++) n += *s; f.names.push_back({n, strtoll(s + 1, (char**)&s, 10)}); }
            if (*s == ')') s++;
        }
        if (*s == '*') f.count = strtol(s + 1, (char**)&s, 10);
        f.at = at;
        at += f.size();
        v.push_back(f);
    }
    return v;
}
struct Schema { std::vector<Field> fields; size_t size = 0; const Field& operator[](const char* n) const { for (auto& f : fields) if (f.name == n) return f; throw Error(n); } };
const Schema& schema(const char* name) {
    static std::map<std::string, Schema> all;
    auto it = all.find(name);
    if (it != all.end()) return it->second;
    for (auto& s : Schemas) if (!strcmp(name, s[0])) { Schema r; const char* p = s[1]; r.fields = parseSchema(p); r.size = r.fields.back().at + r.fields.back().size(); return all[name] = r; }
    throw Error(name);
}

int64_t integer(const std::string& text, const Field& f) {
    int64_t v = 0;
    bool first = true;
    for (size_t a = 0; a <= text.size() && (first || !f.names.empty());) {        // "One, Two" in fields with names
        size_t e = f.names.empty() ? text.size() : std::min(text.find(',', a), text.size());
        std::string t = trim(text.substr(a, e - a));
        a = e + 1;
        first = false;
        auto n = std::find_if(f.names.begin(), f.names.end(), [&](auto& x) { return toLower(x.first) == toLower(t); });
        if (n != f.names.end()) { v |= n->second; continue; }
        std::string d;
        for (char c : t) if (c != '_') d += c;
        bool neg = !d.empty() && d[0] == '-';
        if (neg || (!d.empty() && d[0] == '+')) d.erase(0, 1);
        int base = startsWith(d, "0x") ? 16 : startsWith(d, "0b") ? 2 : startsWith(d, "0o") ? 8 : 10;
        const char* s = d.c_str() + (base == 10 ? 0 : 2);
        char* end;
        long long x = strtoll(s, &end, base);
        if (!*s || *end) throw Error(f.name + T(": invalid value: ") + text);
        v |= neg ? -x : x;
    }
    int64_t lo = f.kind == 'i' ? -(1LL << (f.bytes * 8 - 1)) : 0, hi = f.kind == 'i' ? (1LL << (f.bytes * 8 - 1)) - 1 : (1LL << (f.bytes * 8)) - 1;
    if (v < lo || v > hi) throw Error(f.name + T(": invalid value: ") + text);
    return v;
}

void put(YamlDoc& d, yaml_node_t* n, const std::vector<Field>& fields, Bytes& b, size_t at);
void putOne(YamlDoc& d, yaml_node_t* n, const Field& f, Bytes& b, size_t p) {
    std::string t = d.text(n);
    if (!f.sub.empty()) { put(d, n, f.sub, b, p); return; }
    if (f.kind == 'f') { char* end; float v = strtof(t.c_str(), &end); if (t.empty() || *end) throw Error(f.name + T(": invalid value: ") + t); wr(b, p, v); return; }
    int64_t v = integer(t, f);
    memcpy(&b[p], &v, f.bytes);
}
void put(YamlDoc& d, yaml_node_t* n, const std::vector<Field>& fields, Bytes& b, size_t at) {
    d.pairs(n, [&](const std::string& k, yaml_node_t* v) {
        for (auto& f : fields) {
            if (f.name != k) continue;
            if (!f.count) { putOne(d, v, f, b, at + f.at); return; }
            memset(&b[at + f.at], 0, f.size());
            if (f.kind == 's') { std::string t = d.text(v); memcpy(&b[at + f.at], t.data(), std::min<size_t>(t.size(), f.count)); return; }
            int i = 0;
            d.each(v, [&](yaml_node_t* x) { if (i < f.count) putOne(d, x, f, b, at + f.at + f.size() / f.count * i++); });
            return;
        }
        static const char* const Bits[] = {"NoApdx", "Before", "FixColor", "Fly", "Scissoring", "IsPirate", "WallOcclusion", "Hift"};      // from objentry
        for (int i = 0; i < 8; i++) if (k == Bits[i] && fields[0].name == "ObjectId") for (auto& f : fields) if (f.name == "Flags") {
            uint16_t w; memcpy(&w, &b[at + f.at], 2);
            w = toLower(d.text(v)) == "true" ? w | 1 << i : w & ~(1 << i);
            wr(b, at + f.at, w);
        }
    });
}

using Rows = std::vector<Bytes>;
Rows cut(const Bytes& b, size_t& p, size_t n, size_t size) { Rows r; if (n > b.size()) throw Error(T("Truncated or corrupt file")); for (size_t i = 0; i < n; i++, p += size) r.push_back(slice(b, p, size)); return r; }
Rows readTable(const Bytes& b, size_t& p, const Schema& s) { uint32_t n = rd<uint32_t>(b, p + 4); p += 8; return cut(b, p, n, s.size); }
void writeRows(Bytes& o, const Rows& r) { for (auto& x : r) o.insert(o.end(), x.begin(), x.end()); }
void writeTable(Bytes& o, int version, const Rows& r) { add<int32_t>(o, version); add<uint32_t>(o, r.size()); writeRows(o, r); }
Bytes row(YamlDoc& d, yaml_node_t* n, const Schema& s) { Bytes b(s.size); put(d, n, s.fields, b, 0); return b; }
bool sameKey(const Bytes& a, const Bytes& b, const Schema& s, const std::vector<const char*>& keys) {
    for (auto k : keys) { auto& f = s[k]; if (memcmp(&a[f.at], &b[f.at], f.size())) return false; }
    return true;
}
void merge(Rows& r, const Bytes& n, const Schema& s, const std::vector<const char*>& keys, bool append = true) {
    for (auto& x : r) if (sameKey(x, n, s, keys)) { x = n; return; }
    if (!append) throw Error(T("it doesn't exist in the game's table"));
    r.push_back(n);
}
int64_t num(YamlDoc& d, yaml_node_t* n, const char* k, int64_t def = 0) {
    auto* v = d.get(n, k);
    if (!v) return def;
    Field f; f.name = k; f.kind = 'i'; f.bytes = 4;
    return integer(d.text(v), f);
}
int64_t keyNum(const std::string& k) { Field f; f.name = k; f.kind = 'i'; f.bytes = 4; return integer(k, f); }

struct Simple { const char* type; int version; std::vector<const char*> keys; bool append; };
const std::vector<Simple>& simple() {
    static const std::vector<Simple> v = {{"sklt", 2, {"CharacterId"}, true}, {"cmd", 2, {"Id"}, true}, {"magc", 1, {"Id", "Level"}, false}, {"enmp", 2, {"Id"}, true}, {"przt", 2, {"Id"}, true},
        {"plrp", 1, {"Character", "Id"}, false}, {"limt", 2, {"Id"}, true}, {"vtbl", 1, {"Id", "CharacterId"}, true}, {"btlv", 1, {"Id"}, true}, {"atkp", 6, {"Id", "SubId", "Switch"}, true}};
    return v;
}
const char* const Characters[] = {"Sora", "Donald", "Goofy", "Mickey", "Auron", "PingMulan", "Aladdin", "Sparrow", "Beast", "Jack", "Simba"};
int character(const std::string& n) { for (int i = 0; i < 11; i++) if (n == Characters[i]) return i; throw Error(T("unknown character: ") + n); }
int worldFlag(const std::string& name) {
    static const char* const W[] = {"worldzz", "endofsea", "twilighttown", "destinyisland", "hollowbastion", "beastscastle", "olympuscoliseum", "agrabah", "thelandofdragons", "100acrewood",
        "prideland", "atlantica", "disneycastle", "timelessriver", "halloweentown", "worldmap", "portroyal", "spaceparanoids", "theworldthatneverwas"};
    std::string n;
    for (char c : toLower(name)) if (c != ' ') n += c;
    if (n.empty()) return 0;
    for (int i = 0; i < 19; i++) if (n == W[i]) return i * 1024;
    throw Error(T("unknown world: ") + name);
}
}

bool knownList(const std::string& t) {
    for (auto& s : simple()) if (t == s.type) return true;
    for (const char* s : {"trsr", "item", "fmlv", "lvup", "bons", "lvpm", "objentry", "memt", "fmab", "prty"}) if (t == s) return true;
    return false;
}

Bytes patchList(const Bytes& in, const std::string& type, const Bytes& yml) {
    YamlDoc d(yml, "listpatch");
    auto* root = d.root();
    Bytes o;
    size_t p = 0;
    for (auto& s : simple()) {
        if (type != s.type) continue;
        auto& c = schema(s.type);
        Rows r = readTable(in, p, c);
        d.each(root, [&](yaml_node_t* n) { merge(r, row(d, n, c), c, s.keys, s.append); });
        writeTable(o, s.version, r);
        if (type == "atkp") {       // there are names after the table that should be kept
            static const char Tail[] = "footwork\0mode_revenge\0ref_blow\0down\0stun\0fight\0footwork_search1\0footwork_search2\0idle\0atk_ring_end\0self_ref\0change\0footwork_air\0move_down\0think\0"
                "mode_battle_boss\0ref_shout\0mode_battle\0mode_revenge_boss\0shell_ref\0punch_hit\0fall_ref\0press_ref\0shock_down\0ball_leave\0ref_move\0crash";
            if (o.size() > in.size()) o.insert(o.end(), Tail, Tail + sizeof Tail);
            else o.insert(o.end(), in.begin() + o.size(), in.end());
        }
        return o;
    }
    if (type == "trsr") {
        auto& s = schema("trsr");
        int n = rd<int16_t>(in, 2);
        p = 4;
        Rows r = cut(in, p, std::max(0, n), s.size);
        d.pairs(root, [&](const std::string& k, yaml_node_t* v) {
            Bytes b = row(d, v, s);
            uint16_t id = (uint16_t)keyNum(k);
            for (auto& x : r) if (rd<uint16_t>(x, 0) == id) {
                if (!b[s["World"].at]) memcpy(&x[s["ItemId"].at], &b[s["ItemId"].at], 2); else x = b;
                return;
            }
            r.push_back(b);
        });
        add<int16_t>(o, 3); add<int16_t>(o, (int16_t)r.size());
        writeRows(o, r);
    } else if (type == "item") {
        auto &a = schema("item"), &b = schema("stat");
        Rows items = readTable(in, p, a), stats = readTable(in, p, b);
        d.each(d.get(root, "Items"), [&](yaml_node_t* n) {
            Bytes x = row(d, n, a);
            auto find = [&](uint16_t id) { return std::find_if(items.begin(), items.end(), [&](auto& y) { return rd<uint16_t>(y, 0) == id; }); };
            auto it = find(rd<uint16_t>(x, 0));
            if (it != items.end()) { *it = x; return; }
            uint16_t before = (uint16_t)num(d, n, "InsertBefore"), after = (uint16_t)num(d, n, "InsertAfter");
            if (before) it = find(before);
            else if (after && (it = find(after)) != items.end()) ++it;
            items.insert(it, x);
        });
        d.each(d.get(root, "Stats"), [&](yaml_node_t* n) { merge(stats, row(d, n, b), b, {"Id"}); });
        writeTable(o, 6, items); writeTable(o, 0, stats);
    } else if (type == "objentry") {
        auto& s = schema("objentry");
        Rows r = readTable(in, p, s);
        d.pairs(root, [&](const std::string& k, yaml_node_t* v) {
            Bytes b = row(d, v, s);
            uint32_t id = (uint32_t)keyNum(k);
            for (auto& x : r) if (rd<uint32_t>(x, 0) == id) { x = b; return; }
            r.push_back(b);
        });
        std::stable_sort(r.begin(), r.end(), [](auto& a, auto& b) { return rd<uint32_t>(a, 0) < rd<uint32_t>(b, 0); });
        writeTable(o, 3, r);
    } else if (type == "lvpm") {
        auto& s = schema("lvpm");
        Rows r = cut(in, p, 99, s.size);
        d.each(root, [&](yaml_node_t* n) { int64_t i = num(d, n, "Level"); if (i < 0 || i >= 99) throw Error(T("it doesn't exist in the game's table")); r[i] = row(d, n, s); });
        writeRows(o, r);
    } else if (type == "bons") {
        auto& s = schema("bons");
        std::vector<std::pair<int, std::vector<std::pair<int, Bytes>>>> g;      // by reward and character, in the order they appear
        auto set = [&](int id, int who, const Bytes& b, bool replace) {
            auto a = std::find_if(g.begin(), g.end(), [&](auto& x) { return x.first == id; });
            if (a == g.end()) { g.push_back({id, {}}); a = g.end() - 1; }
            for (auto& x : a->second) if (x.first == who) { if (replace) x.second = b; return; }
            a->second.push_back({who, b});
        };
        for (auto& b : readTable(in, p, s)) set(b[0], b[1] - 1, b, false);
        d.pairs(root, [&](const std::string& k, yaml_node_t* v) { d.pairs(v, [&](const std::string& c, yaml_node_t* n) { set((int)keyNum(k), character(c), row(d, n, s), true); }); });
        Rows r;
        for (auto& a : g) for (auto& x : a.second) r.push_back(x.second);
        writeTable(o, 2, r);
    } else if (type == "fmlv") {
        Rows r = cut(in, p = 8, rd<uint32_t>(in, 4), 8);
        std::stable_sort(r.begin(), r.end(), [&](auto& a, auto& b) {       // grouped by form, in the order each one appears
            auto rank = [&](const Bytes& x) { for (size_t i = 8; ; i += 8) if (in[i] >> 4 == x[0] >> 4) return i; };
            return rank(a) < rank(b); });
        static const char* const Forms[] = {"Summon", "Valor", "Wisdom", "Limit", "Master", "Final", "AntiForm"};
        d.pairs(root, [&](const std::string& k, yaml_node_t* v) {
            int form = -1;
            for (int i = 0; i < 7; i++) if (toLower(k) == toLower(Forms[i])) form = i;
            if (form < 0) form = (int)keyNum(k);
            d.each(v, [&](yaml_node_t* n) {
                int64_t level = num(d, n, "FormLevel"), i = 0;
                for (auto& x : r) if (x[0] >> 4 == form && ++i == level) {
                    x[1] = (uint8_t)num(d, n, "GrowthAbilityLevel");
                    wr<uint16_t>(x, 2, (uint16_t)num(d, n, "Ability")); wr<int32_t>(x, 4, (int32_t)num(d, n, "Experience"));
                    return;
                }
                throw Error(T("it doesn't exist in the game's table"));
            });
        });
        writeTable(o, 2, r);
    } else if (type == "lvup") {
        auto& s = schema("level");
        std::vector<Rows> who;
        p = 64;
        for (int i = 0; i < 13; i++) { uint32_t n = rd<uint32_t>(in, p); p += 4; who.push_back(cut(in, p, n, s.size)); }
        d.pairs(root, [&](const std::string& c, yaml_node_t* v) {
            Rows& r = who[character(c)];
            d.pairs(v, [&](const std::string& k, yaml_node_t* n) {
                int64_t i = keyNum(k) - 1;
                if (i < 0 || i > 255) throw Error(T("invalid level: ") + k);
                if ((int64_t)r.size() <= i) r.resize(i + 1, Bytes(s.size));
                r[i] = row(d, n, s);
            });
        });
        o = slice(in, 0, 8);
        o.resize(64);
        for (int i = 0; i < 13; i++) { wr<uint32_t>(o, 12 + i * 4, o.size() / 4); add<uint32_t>(o, who[i].size()); writeRows(o, who[i]); }
    } else if (type == "memt") {
        auto &s = schema("memt"), &m = schema("members");
        if (in.size() == 8 + (size_t)rd<uint32_t>(in, 4) * 48 + 28) throw Error(T("this table isn't from Final Mix"));
        Rows r = readTable(in, p, s), g = cut(in, p, 7, m.size);
        d.each(d.get(root, "MemtEntries"), [&](yaml_node_t* n) {
            int64_t i = num(d, n, "Index");
            if (i < 0 || i > 4095) throw Error(T("it doesn't exist in the game's table"));
            if ((int64_t)r.size() <= i) r.resize(i + 1, Bytes(s.size));
            Bytes b = row(d, n, s);
            for (auto& f : {std::make_pair("CheckStoryFlag", "FlagForWorld"), std::make_pair("CheckStoryFlagNegation", "NegationFlagForWorld")}) {
                size_t at = s[f.first].at;
                wr<int16_t>(b, at, (int16_t)(rd<int16_t>(b, at) + worldFlag(d.str(n, f.second))));
            }
            r[i] = b;
        });
        d.each(d.get(root, "MemberIndices"), [&](yaml_node_t* n) { int64_t i = num(d, n, "Index"); if (i < 0 || i >= 7) throw Error(T("it doesn't exist in the game's table")); g[i] = row(d, n, m); });
        writeTable(o, 5, r); writeRows(o, g);
    } else if (type == "fmab") {
        auto& s = schema("fmab");
        uint32_t n = rd<uint32_t>(in, 0);
        Rows r;
        for (uint32_t i = 0; i < n; i++) r.push_back(slice(in, rd<uint32_t>(in, 4 + i * 4), s.size));
        d.pairs(d.get(root, "Entries"), [&](const std::string& k, yaml_node_t* v) { int64_t i = keyNum(k); if (i >= 0 && i < n) r[i] = row(d, v, s); });
        add<uint32_t>(o, n);
        for (uint32_t i = 0; i < n; i++) add<uint32_t>(o, 4 + n * 4 + i * (uint32_t)s.size);
        writeRows(o, r);
    } else if (type == "prty") {
        static const char* const Names[] = {"Sora", "ValorForm", "WisdomForm", "MasterForm", "FinalForm", "AntiForm", "SoraLK", "SoraLM", "Donald", "DonaldLK", "DonaldLM", "Goofy", "GoofyLK", "Aladdin",
            "Auron", "Mulan", "Ping", "Tron", "Mickey", "Beast", "Jack", "Simba", "Sparrow", "Riku", "MagicCarpet", "LightCycle", "SoraDie", "Unknown1", "Unknown2", "GummiShip", "RedRocket", "Neverland", "Session", "LimitForm"};
        o = in;
        d.pairs(root, [&](const std::string& k, yaml_node_t* v) {
            size_t i = 0;
            while (i < 34 && k != Names[i]) i++;
            if (i == 34) throw Error(T("unknown character: ") + k);
            size_t at = rd<uint32_t>(o, 8 + i * 4);
            slice(o, at, schema("prty").size);      // checks that it fits
            put(d, v, schema("prty").fields, o, at);
        });
    } else throw Error(T("unsupported table: ") + type);
    return o;
}

// ---------------------------------------------------------------- images

namespace {
Bytes imgd(int w, int h, int psm, Bytes data, const Bytes& clut, int flags) {
    if (psm == 20 && !(flags & 4)) for (auto& c : data) c = (uint8_t)(c >> 4 | c << 4);
    auto pow = [](int v) { int16_t p = 1; while (v > 1 << p) p++; return p; };
    Bytes o(0x40);
    memcpy(o.data(), "IMGD", 4);
    wr<int32_t>(o, 4, 0x100); wr<int32_t>(o, 8, 0x40); wr<int32_t>(o, 12, data.size()); wr<int32_t>(o, 16, 0x40 + data.size()); wr<int32_t>(o, 20, clut.size()); wr<int32_t>(o, 24, -1);
    wr<int16_t>(o, 28, w); wr<int16_t>(o, 30, h); wr<int16_t>(o, 32, pow(w)); wr<int16_t>(o, 34, pow(h)); wr<int16_t>(o, 36, w / 64); wr<uint16_t>(o, 38, psm); wr<int32_t>(o, 40, -1);
    wr<uint16_t>(o, 44, psm == 20 ? 8 : 16); wr<uint16_t>(o, 46, psm == 20 ? 2 : 16); wr<int16_t>(o, 48, 1); wr<uint16_t>(o, 50, psm ? 0 : 19);
    wr<uint16_t>(o, 52, psm == 20 ? 4 : psm == 19 ? 5 : 3); wr<uint16_t>(o, 54, psm ? 3 : 0); wr<int32_t>(o, 60, flags);
    o.insert(o.end(), data.begin(), data.end());
    o.insert(o.end(), clut.begin(), clut.end());
    return o;
}
uint32_t be32(const Bytes& b, size_t p) { uint32_t v = rd<uint32_t>(b, p); return __builtin_bswap32(v); }
}

Bytes makeImgd(const Bytes& s, bool swizzled) {
    if (is(s, 0, "IMGD")) {
        int psm = rd<uint16_t>(s, 38), flags = rd<int32_t>(s, 60);
        Bytes data = slice(s, rd<uint32_t>(s, 8), rd<uint32_t>(s, 12)), clut = slice(s, rd<uint32_t>(s, 16), rd<uint32_t>(s, 20));
        if (psm == 20 && !(flags & 4)) for (auto& c : data) c = (uint8_t)(c >> 4 | c << 4);
        return imgd(rd<int16_t>(s, 28), rd<int16_t>(s, 30), psm, data, clut, flags);
    }
    if (!is(s, 0, "\x89PNG\r\n\x1a\n")) throw Error(T("the image is neither .png nor .imd"));
    if (swizzled) throw Error(T("'isSwizzled' .png images aren't supported yet; use an .imd"));
    int w = 0, h = 0, bits = 0, color = 0;
    Bytes plte, trns, idat;
    for (size_t p = 8; p + 12 <= s.size();) {
        uint32_t n = be32(s, p);
        Bytes c = slice(s, p + 8, n);
        if (is(s, p + 4, "IHDR")) { w = be32(c, 0); h = be32(c, 4); bits = rd<uint8_t>(c, 8); color = rd<uint8_t>(c, 9); if (rd<uint8_t>(c, 12)) throw Error(T("the .png can't be interlaced")); }
        else if (is(s, p + 4, "PLTE")) plte = c;
        else if (is(s, p + 4, "tRNS")) trns = c;
        else if (is(s, p + 4, "IDAT")) idat.insert(idat.end(), c.begin(), c.end());
        p += 12 + (size_t)n;
    }
    const bool rgba = bits == 8 && color == 6, index = color == 3 && (bits == 8 || bits == 4);
    if (!rgba && !index) throw Error(T("the .png must have a 16 or 256 color palette, or be RGBA"));
    if (w < 1 || h < 1 || w > 4096 || h > 4096) throw Error(T("invalid image size"));
    const size_t px = rgba ? 4 : 1, stride = rgba ? w * 4 : bits == 8 ? w : (w + 1) / 2;
    Bytes raw = zDecompress(idat, (stride + 1) * h), data(stride * h);
    for (int y = 0; y < h; y++) {
        const uint8_t* in = &raw[y * (stride + 1)];
        uint8_t *out = &data[y * stride], *up = y ? out - stride : nullptr;
        for (size_t x = 0; x < stride; x++) {
            int a = x >= px ? out[x - px] : 0, b = up ? up[x] : 0, c = up && x >= px ? up[x - px] : 0, add = 0;
            if (in[0] == 1) add = a; else if (in[0] == 2) add = b; else if (in[0] == 3) add = (a + b) / 2;
            else if (in[0] == 4) { int q = a + b - c, pa = abs(q - a), pb = abs(q - b), pc = abs(q - c); add = pa <= pb && pa <= pc ? a : pb <= pc ? b : c; }
            out[x] = (uint8_t)(in[1 + x] + add);
        }
    }
    if (rgba) return imgd(w, h, 0, data, {}, 3);
    const int n = bits == 8 ? 256 : 16;
    Bytes clut(n * 4);
    for (int i = 0; i < n; i++) {
        int k = n == 256 ? (i & 231) | (i & 16 ? 8 : 0) | (i & 8 ? 16 : 0) : i;     // the PS2 stores the 256-colour palette in blocks
        for (int j = 0; j < 3; j++) clut[k * 4 + j] = (size_t)i * 3 + 2 < plte.size() ? plte[i * 3 + j] : 0;
        clut[k * 4 + 3] = (uint8_t)(((size_t)i < trns.size() ? trns[i] + 1 : 256) / 2);
    }
    return imgd(w, h, bits == 8 ? 19 : 20, data, clut, 3);
}

Bytes patchImgz(const Bytes& in, const std::vector<std::pair<int, Bytes>>& images) {
    std::vector<Bytes> v;
    if (in.size() >= 16 && is(in, 0, "IMGZ")) {
        uint32_t list = rd<uint32_t>(in, 8), n = rd<uint32_t>(in, 12);
        for (uint32_t i = 0; i < n; i++) v.push_back(makeImgd(slice(in, rd<uint32_t>(in, list + i * 8), rd<uint32_t>(in, list + i * 8 + 4)), false));
    }
    size_t at = 0;
    for (auto& x : images) {
        if (x.first > 0) at = x.first;
        if (v.size() <= at) v.push_back(x.second); else v[at] = x.second;
        at++;
    }
    Bytes o(16);
    memcpy(o.data(), "IMGZ", 4);
    wr<int32_t>(o, 4, 0x100); wr<int32_t>(o, 8, 0x10); wr<int32_t>(o, 12, v.size());
    size_t off = align16(16 + v.size() * 8);
    for (auto& x : v) { add<uint32_t>(o, off); add<uint32_t>(o, x.size()); off += x.size(); }
    o.resize(align16(o.size()));
    for (auto& x : v) o.insert(o.end(), x.begin(), x.end());
    return o;
}

Bytes joinFac(const std::vector<Bytes>& images) {
    Bytes o;
    for (auto& x : images) { o.insert(o.end(), x.begin(), x.end()); o.resize(alignTo(o.size(), 0x800)); }
    return o;
}
