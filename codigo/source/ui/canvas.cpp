#include "canvas.h"
#include <algorithm>
#include <cmath>
#include <cstdio>
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wunused-function"
#pragma GCC diagnostic ignored "-Wmissing-field-initializers"
#define STB_TRUETYPE_IMPLEMENTATION
#define STBTT_STATIC
#include "../third_party/stb/stb_truetype.h"
#define STB_IMAGE_IMPLEMENTATION
#define STBI_NO_THREAD_LOCALS       // un solo hilo; y en Switch tpidr_el0 no apunta a nada
#define STBI_ONLY_PNG
#define STBI_ONLY_JPEG
#define STBI_MAX_DIMENSIONS 4096
#include "../third_party/stb/stb_image.h"
#pragma GCC diagnostic pop

Image loadImage(const std::string& path) {
    Image im; int n;
    if (stbi_uc* d = stbi_load(path.c_str(), &im.w, &im.h, &n, 4)) { im.px.assign(d, d + im.w * im.h * 4); stbi_image_free(d); }
    else im = Image();
    return im;
}
Image loadImage(const unsigned char* data, int size) {
    Image im; int n;
    if (stbi_uc* d = stbi_load_from_memory(data, size, &im.w, &im.h, &n, 4)) { im.px.assign(d, d + im.w * im.h * 4); stbi_image_free(d); }
    else im = Image();
    return im;
}
Image fitImage(const Image& s, int mw, int mh) {
    Image o;
    if (!s.ok()) return o;
    float k = std::min({(float)mw / s.w, (float)mh / s.h, 1.0f});
    o.w = std::max(1, (int)(s.w * k)); o.h = std::max(1, (int)(s.h * k));
    o.px.resize(o.w * o.h * 4);
    for (int y = 0; y < o.h; y++) for (int x = 0; x < o.w; x++) {
        int x0 = x * s.w / o.w, x1 = std::max(x0 + 1, (x + 1) * s.w / o.w), y0 = y * s.h / o.h, y1 = std::max(y0 + 1, (y + 1) * s.h / o.h);
        uint32_t c[3] = {}, a = 0, n = (x1 - x0) * (y1 - y0);
        for (int j = y0; j < y1; j++) for (int i = x0; i < x1; i++) {
            const uint8_t* p = &s.px[(j * s.w + i) * 4];
            for (int q = 0; q < 3; q++) c[q] += p[q] * p[3];
            a += p[3];
        }
        uint8_t* d = &o.px[(y * o.w + x) * 4];
        for (int q = 0; q < 3; q++) d[q] = a ? c[q] / a : 0;
        d[3] = a / n;
    }
    return o;
}

struct Font::Face { stbtt_fontinfo f; };
void Font::add(const unsigned char* ttf) {
    auto* f = new Face;     // viven lo que dura la aplicacion
    if (stbtt_InitFont(&f->f, ttf, stbtt_GetFontOffsetForIndex(ttf, 0))) faces_.push_back(f); else delete f;
}
const Font::Glyph& Font::glyph(uint32_t cp, int size) {
    uint64_t key = (uint64_t)cp << 16 | size;
    auto it = cache_.find(key);
    if (it != cache_.end()) return it->second;
    Glyph g;
    Face* face = nullptr;
    for (auto* f : faces_) if (stbtt_FindGlyphIndex(&f->f, cp)) { face = f; break; }
    if (!face && !faces_.empty()) face = faces_[0];
    if (face) {
        float k = stbtt_ScaleForPixelHeight(&face->f, size * 1.18f);
        int asc, desc, gap, adv, lsb, x1, y1;
        stbtt_GetFontVMetrics(&face->f, &asc, &desc, &gap);
        stbtt_GetCodepointHMetrics(&face->f, cp, &adv, &lsb);
        stbtt_GetCodepointBitmapBox(&face->f, cp, k, k, &g.ox, &g.oy, &x1, &y1);
        g.w = x1 - g.ox; g.h = y1 - g.oy; g.adv = adv * k; g.oy += (int)lround(asc * k);
        if (g.w > 0 && g.h > 0) { g.a.resize(g.w * g.h); stbtt_MakeCodepointBitmap(&face->f, g.a.data(), g.w, g.h, g.w, k, k, cp); }
    }
    return cache_[key] = std::move(g);
}

static uint32_t nextCp(const std::string& s, size_t& i) {
    uint8_t c = s[i++];
    int n = c >= 0xF0 ? 3 : c >= 0xE0 ? 2 : c >= 0xC0 ? 1 : 0;
    uint32_t v = n == 3 ? c & 7 : n == 2 ? c & 15 : n == 1 ? c & 31 : c;
    while (n-- && i < s.size() && ((uint8_t)s[i] & 0xC0) == 0x80) v = v << 6 | ((uint8_t)s[i++] & 63);
    return v;
}

void Canvas::noClip() { clip_ = {0, 0, w, h}; }
void Canvas::clip(Rect r) {
    int x = std::max(0, r.x), y = std::max(0, r.y);
    clip_ = {x, y, std::min(w, r.x + r.w) - x, std::min(h, r.y + r.h) - y};
}
void Canvas::blend(int x, int y, Color c, int cov) {
    if (x < clip_.x || y < clip_.y || x >= clip_.x + clip_.w || y >= clip_.y + clip_.h) return;
    int a = c.a * cov / 255;
    if (a <= 0) return;
    uint8_t* d = (uint8_t*)&px[y * w + x];
    d[0] += (c.r - d[0]) * a / 255; d[1] += (c.g - d[1]) * a / 255; d[2] += (c.b - d[2]) * a / 255; d[3] = 255;
}
void Canvas::gradient(Color t, Color b) {
    for (int y = 0; y < h; y++) {
        uint32_t v = 0xFF000000u | (uint32_t)(t.b + (b.b - t.b) * y / h) << 16 | (uint32_t)(t.g + (b.g - t.g) * y / h) << 8 | (uint32_t)(t.r + (b.r - t.r) * y / h);
        std::fill_n(&px[y * w], w, v);
    }
}
void Canvas::shape(Rect r, Color c, int rad, int t) {
    rad = std::min({rad, r.w / 2, r.h / 2});
    float hw = r.w / 2.f, hh = r.h / 2.f;
    int y0 = std::max(r.y, clip_.y), y1 = std::min(r.y + r.h, clip_.y + clip_.h), x0 = std::max(r.x, clip_.x), x1 = std::min(r.x + r.w, clip_.x + clip_.w);
    for (int y = y0; y < y1; y++) for (int x = x0; x < x1; x++) {
        int dx = std::min(x - r.x, r.x + r.w - 1 - x), dy = std::min(y - r.y, r.y + r.h - 1 - y);
        if (dx >= rad + t && dy >= rad + t) { if (t) { x = std::max(x, r.x + r.w - rad - t - 2); continue; } blend(x, y, c, 255); continue; }
        // distancia con signo a un rectangulo redondeado
        float qx = std::fabs(x + .5f - r.x - hw) - hw + rad, qy = std::fabs(y + .5f - r.y - hh) - hh + rad;
        float ax = std::max(qx, 0.f), ay = std::max(qy, 0.f);
        float d = std::sqrt(ax * ax + ay * ay) + std::min(std::max(qx, qy), 0.f) - rad;
        float cov = std::clamp(.5f - d, 0.f, 1.f);
        if (t) cov = std::min(cov, std::clamp(d + t + .5f, 0.f, 1.f));
        blend(x, y, c, (int)(cov * 255));
    }
}
void Canvas::rect(Rect r, Color c, int rad) {
    if (rad) { shape(r, c, rad, 0); return; }
    int x0 = std::max(r.x, clip_.x), x1 = std::min(r.x + r.w, clip_.x + clip_.w), y1 = std::min(r.y + r.h, clip_.y + clip_.h);
    for (int y = std::max(r.y, clip_.y); y < y1; y++) for (int x = x0; x < x1; x++) {
        uint8_t* d = (uint8_t*)&px[y * w + x];
        d[0] += (c.r - d[0]) * c.a / 255; d[1] += (c.g - d[1]) * c.a / 255; d[2] += (c.b - d[2]) * c.a / 255; d[3] = 255;
    }
}
void Canvas::frame(Rect r, Color c, int rad, int t) { shape(r, c, rad, t); }
void Canvas::image(const Image& im, int x, int y) {
    for (int j = 0; j < im.h; j++) for (int i = 0; i < im.w; i++) {
        const uint8_t* p = &im.px[(j * im.w + i) * 4];
        blend(x + i, y + j, {p[0], p[1], p[2], p[3]}, 255);
    }
}
int Canvas::text(int x, int y, int size, Color c, const std::string& s) { return draw(font, x, y, size, c, s); }
int Canvas::measureTitle(const std::string& s, int size) {
    float cx = 0;
    for (size_t i = 0; i < s.size();) cx += titleFont.glyph(nextCp(s, i), size).adv;
    return (int)std::ceil(cx);
}
int Canvas::title(int x, int y, int size, Color c, const std::string& s, int maxW) {
    std::string t = s;
    if (maxW && measureTitle(t, size) > maxW) {
        while (!t.empty() && measureTitle(t + "…", size) > maxW) { do t.pop_back(); while (!t.empty() && ((uint8_t)t.back() & 0xC0) == 0x80); if (!t.empty() && ((uint8_t)t.back() & 0xC0) == 0xC0) t.pop_back(); }
        t += "…";
    }
    draw(titleFont, x + 1, y + 2, size, {0, 0, 0, 150}, t);
    draw(titleFont, x + 1, y, size, c, t);      // doble trazo: negrita
    return draw(titleFont, x, y, size, c, t);
}
void Canvas::vgrad(Rect r, Color a, Color b, int rad) {
    Rect old = clip_;
    for (int y = 0; y < r.h; y++) {
        auto m = [&](int p, int q) { return (uint8_t)(p + (q - p) * y / std::max(1, r.h - 1)); };
        int top = std::max(old.y, r.y + y);
        if (r.y + y < old.y || top >= old.y + old.h) continue;
        clip_ = {old.x, top, old.w, 1};
        shape(r, {m(a.r, b.r), m(a.g, b.g), m(a.b, b.b), m(a.a, b.a)}, rad, 0);
    }
    clip_ = old;
}
int Canvas::draw(Font& font, int x, int y, int size, Color c, const std::string& s) {
    float cx = x;
    for (size_t i = 0; i < s.size();) {
        auto& g = font.glyph(nextCp(s, i), size);
        int gx = (int)lround(cx) + g.ox, gy = y + g.oy;
        for (int j = 0; j < g.h; j++) for (int k = 0; k < g.w; k++) if (int a = g.a[j * g.w + k]) blend(gx + k, gy + j, c, a);
        cx += g.adv;
    }
    return (int)lround(cx) - x;
}
int Canvas::measure(const std::string& s, int size) {
    float cx = 0;
    for (size_t i = 0; i < s.size();) cx += font.glyph(nextCp(s, i), size).adv;
    return (int)std::ceil(cx);
}
int Canvas::textFit(int x, int y, int size, Color c, const std::string& s, int maxW) {
    if (measure(s, size) <= maxW) return text(x, y, size, c, s);
    float cx = measure("…", size);
    size_t i = 0, last = 0;
    while (i < s.size()) { last = i; cx += font.glyph(nextCp(s, i), size).adv; if (cx > maxW) break; }
    return text(x, y, size, c, s.substr(0, last) + "…");
}
std::vector<std::string> Canvas::wrap(const std::string& s, int size, int maxW) {
    std::vector<std::string> out;
    std::string line, word;
    auto flush = [&]() {
        while (measure(word, size) > maxW) {    // palabra mas ancha que la linea (rutas, por ejemplo)
            if (!line.empty()) { out.push_back(line); line.clear(); }
            size_t i = 0, last = 0;
            float cx = 0;
            while (i < word.size()) { last = i; cx += font.glyph(nextCp(word, i), size).adv; if (cx > maxW) break; }
            if (!last) break;
            out.push_back(word.substr(0, last));
            word.erase(0, last);
        }
        if (word.empty()) return;
        std::string t = line.empty() ? word : line + " " + word;
        if (!line.empty() && measure(t, size) > maxW) { out.push_back(line); line = word; } else line = t;
        word.clear();
    };
    for (char ch : s) {
        if (ch == '\r') continue;
        if (ch == ' ' || ch == '\n') { flush(); if (ch == '\n') { out.push_back(line); line.clear(); } }
        else word += ch;
    }
    flush();
    if (!line.empty()) out.push_back(line);
    return out;
}
