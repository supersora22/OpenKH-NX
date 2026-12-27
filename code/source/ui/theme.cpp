// Visual theme: buttons with moons and stars, black bars, golden windows and red warnings.
// Everything is drawn in code; there are no images.
#include "app.h"
#include <algorithm>
#include <cmath>
#include "logo.inc"
#include "title_font.inc"

static const Color Gold{236, 200, 118}, Line{78, 78, 88}, Cream{255, 246, 208};

static float box(float x, float y, float cx, float cy, float hw, float hh) {
    float dx = std::fabs(x - cx) - hw, dy = std::fabs(y - cy) - hh;
    return std::hypot(std::max(dx, 0.f), std::max(dy, 0.f)) + std::min(std::max(dx, dy), 0.f);
}
static float pill(float x, float y, Rect r) {       // capsule
    float rad = r.h / 2.f;
    return box(x, y, r.x + r.w / 2.f, r.y + r.h / 2.f, r.w / 2.f - rad, 0) - rad;
}
static Color mix(Color a, Color b, float t) {
    t = std::clamp(t, 0.f, 1.f);
    auto m = [t](int p, int q) { return (uint8_t)(p + (q - p) * t); };
    return {m(a.r, b.r), m(a.g, b.g), m(a.b, b.b), m(a.a, b.a)};
}

// Old key lying flat, with the tip on the right at (x, y)
void App::keyIcon(int x, int y, float s, Color c) {
    int w = (int)(44 * s) + 4, h = (int)(26 * s) + 4;
    canvas.paint({x - w, y - h / 2, w + 3, h}, c, [=](float px, float py) {
        float u = (px - x) / s, v = (py - y) / s;       // tip at u=0
        float ring = std::fabs(std::hypot(u + 34, v) - 7) - 1.6f;
        float d = std::min(ring, box(u, v, -13, 0, 13, 1.5f));
        d = std::min(d, box(u, v, -25, 0, 1.6f, 3.6f));
        d = std::min(d, box(u, v, -3, 4, 1.7f, 4));
        d = std::min(d, box(u, v, -9, 3, 1.7f, 3));
        return d * s;
    });
}

void App::backdrop() {
    if (night.empty()) {
        canvas.titleFont.add(TitleFont);
        logo = loadImage(LogoPng, sizeof LogoPng);
        canvas.noClip();
        canvas.gradient({38, 38, 39}, {13, 13, 14});
        night = canvas.px;
    }
    canvas.noClip();
    canvas.px = night;
}

// Drawing the pieces is slow on the console: they are drawn once, over black and over white to
// work out their transparency, and then only copied.
void App::cached(const std::string& key, Rect a, const std::function<void()>& paint) {
    const int x0 = std::max(0, a.x), y0 = std::max(0, a.y), x1 = std::min(canvas.w, a.x + a.w), y1 = std::min(canvas.h, a.y + a.h), w = x1 - x0;
    if (w <= 0 || y1 <= y0) return;
    std::string k = key + fmt("|%d,%d,%d,%d", x0 - a.x, y0 - a.y, w, y1 - y0);
    auto it = sprites.find(k);
    if (it == sprites.end()) {
        if (sprites.size() > 48) sprites.clear();
        std::vector<uint32_t> keep = canvas.px, black;
        auto shot = [&](Color c) {
            canvas.noClip();
            canvas.rect({x0, y0, w, y1 - y0}, c);
            paint();
            std::vector<uint32_t> o;
            for (int y = y0; y < y1; y++) o.insert(o.end(), &canvas.px[y * canvas.w + x0], &canvas.px[y * canvas.w + x0] + w);
            return o;
        };
        black = shot({0, 0, 0});
        std::vector<uint32_t> white = shot({255, 255, 255});
        for (size_t i = 0; i < black.size(); i++) {
            uint8_t* b = (uint8_t*)&black[i]; const uint8_t* q = (const uint8_t*)&white[i];
            b[3] = (uint8_t)(255 - std::clamp((q[0] - b[0] + q[1] - b[1] + q[2] - b[2]) / 3, 0, 255));
        }
        canvas.px = std::move(keep);
        canvas.noClip();
        it = sprites.emplace(k, Sprite{std::move(black)}).first;
    }
    const uint32_t* s = it->second.px.data();
    for (int y = y0; y < y1; y++) {
        uint32_t* d = &canvas.px[y * canvas.w + x0];
        for (int x = 0; x < w; x++, s++, d++) {
            uint32_t t = 255 - (*s >> 24);
            if (t == 255) continue;
            if (!t) { *d = *s; continue; }
            uint32_t rb = (((*d & 0xFF00FF) * t) >> 8) & 0xFF00FF, g = (((*d & 0xFF00) * t) >> 8) & 0xFF00;
            uint32_t c = *s & 0xFFFFFF;
            // addition clamped per channel
            uint32_t r = std::min(255u, (c & 255) + (rb & 255)), gg = std::min(255u, ((c >> 8) & 255) + (g >> 8)), b = std::min(255u, (c >> 16) + (rb >> 16));
            *d = 0xFF000000u | b << 16 | gg << 8 | r;
        }
    }
}
void App::button(Rect r, int sk) { cached(fmt("b%d,%d,%d", sk, r.w, r.h), {r.x - 22, r.y - 24, r.w + 48, r.h + 48}, [&] { drawButton(r, sk); }); }
void App::bar(Rect r) { cached(fmt("n%d,%d", r.w, r.h), {r.x, r.y, r.w + 6, r.h + 6}, [&] { drawBar(r); }); }
void App::panel(Rect r, const std::string& t) { cached(fmt("p%d,%d,", r.w, r.h) + t, {r.x - 6, r.y - 6, r.w + 24, r.h + 26}, [&] { drawPanel(r, t); }); }
void App::alertCard(Rect r, const std::string& t) { cached(fmt("a%d,%d,", r.w, r.h) + t, {r.x - 4, r.y - 4, r.w + 16, r.h + 16}, [&] { drawAlert(r, t); }); }

// Line of light that tapers at the ends
void App::lightLine(int x, int y, int w) {
    for (int i = 0; i < w; i++) {
        float a = std::sin(3.14159f * (i + .5f) / w);
        a *= a;
        canvas.rect({x + i, y - 1, 1, 3}, {70, 120, 220, (uint8_t)(90 * a)});
        canvas.rect({x + i, y, 1, 1}, {214, 232, 255, (uint8_t)(255 * a)});
    }
}

static float star5(float x, float y, float r) {     // star with five rounded points
    float a = std::atan2(x, -y), k = 6.2831853f / 5, R = r * .86f;
    a = std::fabs(std::fmod(a + 6.2831853f + k / 2, k) - k / 2);
    float d = std::hypot(x, y), px = d * std::cos(a), py = d * std::sin(a);
    float vx = R * .56f * std::cos(k / 2), vy = R * .56f * std::sin(k / 2), ex = vx - R, ey = vy;
    return ((px - R) * ey - py * ex) / std::hypot(ex, ey) - r * .1f;
}
void App::star(float x, float y, float r, Color c, bool glow) {
    int m = (int)(r * 1.8f) + 2;
    Rect b{(int)x - m, (int)y - m, 2 * m + 1, 2 * m + 1};
    if (glow) for (int g = 3; g > 0; g--) canvas.paint(b, {255, 226, 140, 34}, [=](float px, float py) { return star5(px - x, py - y, r) - g * r * .14f; });
    canvas.paint(b, c, [=](float px, float py) { return star5(px - x, py - y, r); });
}

// Buttons: 0 blue with a moon, 1 red with a star, 2 green with a sphere, 3 glowing red border
void App::drawButton(Rect r, int skin) {
    const float k = r.h / 70.f, h = r.h;
    canvas.paint({r.x, r.y + 2, r.w + 6, r.h + 8}, {0, 0, 0, 130}, [=](float x, float y) { return pill(x - 2, y - 4, r); });
    if (skin == 3) {
        for (int g = 5; g > 0; g--) canvas.paint({r.x - 7, r.y - 7, r.w + 14, r.h + 14}, {255, 40, 24, 30}, [=](float x, float y) { return pill(x, y, r) - g; });
        canvas.vgrad(r, {44, 8, 26}, {74, 12, 26}, r.h / 2);
        for (int g = 1; g < 7; g++) canvas.paint(r, {230, 34, 24, 26}, [=](float x, float y) { return std::fabs(pill(x, y, r)) - g * 1.6f; });
        canvas.paint({r.x - 1, r.y - 1, r.w + 2, r.h + 2}, {255, 62, 36}, [=](float x, float y) { return std::fabs(pill(x, y, r) + 1.5f) - 1.6f; });
        float cx = r.x + r.w - h * .6f, cy = r.y + 1.f;
        for (int g = 3; g >= 0; g--) canvas.paint({(int)cx - 14, (int)cy - 14, 29, 29}, {255, 240, 190, (uint8_t)(g ? 50 : 255)}, [=](float x, float y) { return std::hypot(x - cx, y - cy) - 5.5f * k - g * 1.6f; });
        return;
    }
    if (skin == 0)
        for (int x = r.x; x < r.x + r.w; x++) canvas.paint({x, r.y, 1, r.h}, mix({74, 68, 255}, {30, 238, 255}, (x - r.x - .1f * r.w) / (.85f * r.w)), [=](float px, float py) { return pill(px, py, r); });
    else if (skin == 1) canvas.vgrad(r, {84, 0, 0}, {178, 8, 8}, r.h / 2);
    else canvas.vgrad(r, {0, 56, 24}, {0, 46, 18}, r.h / 2);
    // Light edge at the top, fading towards the sides
    canvas.clip({r.x, r.y - 1, r.w, r.h / 3});
    canvas.paint({r.x, r.y - 1, r.w, r.h / 3}, skin == 0 ? Color{210, 232, 255, 220} : skin == 1 ? Color{255, 190, 190, 190} : Color{170, 220, 180, 190}, [=](float x, float y) { return std::fabs(pill(x, y, r) + 1.2f) - .9f; });
    canvas.noClip();
    float rx = r.x + r.w - h * .32f;
    if (skin == 2) {
        const Color y1{255, 246, 40};
        float cx = r.x + h * .3f, cy = r.y + h * .3f, R = 21 * k;
        canvas.paint({(int)(cx - R) - 2, (int)(cy - R) - 2, (int)(2 * R) + 5, (int)(2 * R) + 5}, {214, 116, 6}, [=](float x, float y) { return std::hypot(x - cx, y - cy) - R; });
        canvas.paint({(int)(cx - R) - 2, (int)(cy - R) - 2, (int)(2 * R) + 5, (int)(2 * R) + 5}, {250, 160, 24}, [=](float x, float y) { return std::hypot(x - cx + 2 * k, y - cy + 2 * k) - R + 4 * k; });
        star(cx - 6 * k, cy - 7 * k, 9 * k, y1, false); star(cx + 10 * k, cy - 2 * k, 7 * k, y1, false); star(cx - 3 * k, cy + 10 * k, 5.5f * k, y1, false);
        star(rx - 4 * k, r.y + 4 * k, 13 * k, y1, false); star(rx + 12 * k, r.y + 21 * k, 9 * k, y1, false); star(rx + 17 * k, r.y + 38 * k, 5 * k, y1, false);
        return;
    }
    star(rx, r.y + 4 * k, 15 * k, Cream, true);
    if (skin == 0) {
        star(r.x + h * .3f, r.y + 5 * k, 11 * k, Cream, true);
        float mx = r.x + h * .27f, my = r.y + h * .74f, R = 25 * k;
        int m = (int)R + 9;
        Rect b{(int)mx - m, (int)my - m, 2 * m + 1, 2 * m + 1};
        auto moon = [=](float x, float y) { return std::max(std::hypot(x - mx, y - my) - R, R * .86f - std::hypot(x - mx - R * .5f, y - my + R * .52f)); };
        for (int g = 4; g > 0; g--) canvas.paint(b, {255, 252, 230, 38}, [=](float x, float y) { return moon(x, y) - g * 1.6f; });
        canvas.paint(b, Cream, moon);
    }
}

// Black bevelled bar: cut on the left and rounded on the right
void App::drawBar(Rect r) {
    auto sd = [](float x, float y, Rect q) {
        float d = x > q.x + q.w / 2.f ? pill(x, y, q) : box(x, y, q.x + q.w / 2.f, q.y + q.h / 2.f, q.w / 2.f, q.h / 2.f);
        return std::max(d, ((q.x + q.h * .38f) - x - (y - q.y) * .62f) * .85f);
    };
    canvas.paint({r.x, r.y, r.w + 4, r.h + 4}, {0, 0, 0, 120}, [=](float x, float y) { return sd(x - 2, y - 3, r); });
    canvas.paint(r, {76, 86, 79}, [=](float x, float y) { return sd(x, y, r); });
    canvas.paint(r, {40, 48, 43}, [=](float x, float y) { return sd(x, y - 2, {r.x + 1, r.y, r.w - 1, r.h - 2}); });
    Rect in{r.x + 7, r.y + 3, r.w - 10, r.h - 9};
    canvas.paint(in, {11, 12, 12}, [=](float x, float y) { return sd(x, y, in); });
}

void App::row(Rect r, bool sel) { if (sel) button(r, skin); else bar(r); }

void App::giftIcon(int x, int y) {      // centre
    const Color dark{20, 92, 40}, lit{74, 208, 98};
    auto rc = [&](int a, int b, int w, int h, Color c) { canvas.rect({x + a, y + b, w, h}, c, 2); };
    rc(-13, -4, 26, 18, lit); rc(-11, -2, 22, 14, dark); rc(-15, -9, 30, 8, lit); rc(-13, -7, 26, 4, dark); rc(-3, -9, 6, 23, lit);
    for (int s : {-1, 1}) canvas.paint({x - 14, y - 19, 29, 13}, lit, [=](float px, float py) { return std::fabs(std::hypot((px - x - s * 6) * .8f, py - y + 13) - 3.6f) - 1.2f; });
}
void App::peopleIcon(int x, int y) {
    const Color dark{70, 36, 128}, lit{146, 92, 224};
    auto who = [&](float cx, float cy, float s) {
        auto sd = [=](float px, float py) { return std::min(std::hypot(px - cx, py - cy + 9 * s) - 5 * s, box(px, py, cx, cy + 5 * s, 4 * s, 6 * s) - 3 * s); };
        canvas.paint({x - 20, y - 18, 41, 36}, lit, [=](float a, float b) { return sd(a, b) - 1; });
        canvas.paint({x - 20, y - 18, 41, 36}, dark, [=](float a, float b) { return sd(a, b) + 1.2f; });
    };
    who(x - 9.f, y - 1.f, .85f); who(x + 9.f, y - 1.f, .85f); who(x, y + 1.f, 1.05f);
}

// Rectangle with two opposite corners cut
static float cut(float x, float y, Rect r, float c) {
    float d = box(x, y, r.x + r.w / 2.f, r.y + r.h / 2.f, r.w / 2.f, r.h / 2.f);
    d = std::max(d, (r.x + c - x + y - (r.y + r.h)) * .7071f);          // bottom left
    return std::max(d, (x - (r.x + r.w - c) + r.y - y) * .7071f);       // top right
}

// Title in spaced capitals, with the gold changing tone
static std::vector<std::string> capitals(const std::string& text) {
    std::vector<std::string> ch;
    for (size_t i = 0; i < text.size();) {
        size_t n = 1;
        while (i + n < text.size() && ((uint8_t)text[i + n] & 0xC0) == 0x80) n++;
        std::string c = text.substr(i, n);
        i += n;
        if (n == 1 && c[0] >= 'a' && c[0] <= 'z') c[0] -= 32;
        else if (n == 2 && (uint8_t)c[0] == 0xC3 && (uint8_t)c[1] >= 0xA0 && (uint8_t)c[1] <= 0xBE && (uint8_t)c[1] != 0xB7) c[1] -= 0x20;
        ch.push_back(c);
    }
    return ch;
}
int App::goldWidth(const std::string& s, int size) { int w = 0; for (auto& c : capitals(s)) w += canvas.measureTitle(c, size) + 4; return w; }
void App::goldTitle(int x, int y, int size, const std::string& text, int maxW) {
    auto ch = capitals(text);
    const int gap = 4;
    auto width = [&] { int w = 0; for (auto& c : ch) w += canvas.measureTitle(c, size) + gap; return w; };
    while (size > 24 && width() > maxW) { size--; y++; }
    if (width() > maxW) { while (!ch.empty() && width() > maxW - 30) ch.pop_back(); ch.push_back("…"); }
    int cx = x;
    for (auto& c : ch) {
        canvas.title(cx, y, size, mix({232, 186, 104}, {255, 246, 196}, .5f + .5f * std::sin((cx - x) / 34.f)), c);
        cx += canvas.measureTitle(c, size) + gap;
    }
}

// Draws only the edge of a window (strips of m px), which is where the shape isn't a plain rectangle
template <class F> static void edges(Canvas& cv, Rect r, int m, Color c, F sd) {
    cv.paint({r.x, r.y, r.w, m}, c, sd);
    cv.paint({r.x, r.y + r.h - m, r.w, m}, c, sd);
    cv.paint({r.x, r.y + m, 12, r.h - 2 * m}, c, sd);
    cv.paint({r.x + r.w - 12, r.y + m, 12, r.h - 2 * m}, c, sd);
}

// Golden window. With a title it has a 58 px header.
void App::drawPanel(Rect r, const std::string& title) {
    const float c = 24;
    const int head = title.empty() ? 0 : 58;
    Rect big{r.x - 3, r.y - 3, r.w + 6, r.h + 6};
    edges(canvas, {r.x + 2, r.y + 4, r.w + 10, r.h + 12}, 30, {0, 0, 0, 120}, [=](float x, float y) { return cut(x - 6, y - 8, r, c); });
    edges(canvas, big, 30, {23, 24, 24}, [=](float x, float y) { return cut(x, y, r, c); });
    canvas.rect({big.x + 12, big.y + 30, big.w - 24, big.h - 60}, {23, 24, 24});
    // Fabric: diamonds, stripes in their lower half and a fine weave where they cross
    const int S = 160;
    for (int y = r.y + head; y < r.y + r.h; y++) for (int x = r.x; x < r.x + r.w; x++) {
        int dx = std::abs((x - r.x) % S - S / 2), dy = (y - r.y - head) % S, v = std::abs(dy - S / 2);
        bool in = dx + v < S / 2;                       // inside the diamond
        int edge = std::abs(dx + v - S / 2), a = 0;
        if (edge < 1) a = 26;
        else if (!in && v > S * 3 / 8 && ((x / 4 + y / 4) & 1)) a = 13;
        else if (!in && dy > S / 2 && (x / 5) % 2) a = 10;
        if (!a || x < 0 || y < 0 || x >= canvas.w || y >= canvas.h) continue;
        if ((x < r.x + 28 || x > r.x + r.w - 28 || y < r.y + 28 || y > r.y + r.h - 28) && cut(x + .5f, y + .5f, r, c) > -2) continue;
        canvas.px[y * canvas.w + x] = 0xFF000000u | (uint32_t)(24 + 172 * a / 255) << 16 | (uint32_t)(24 + 176 * a / 255) << 8 | (uint32_t)(23 + 167 * a / 255);
    }
    if (head) {
        for (int y = r.y + 2; y < r.y + head; y++) for (int x = r.x + 2; x < r.x + r.w - 2; x++) {
            if (cut(x + .5f, y + .5f, r, c) > -2) continue;
            float t = (x - r.x) / (float)r.w, a = std::clamp((t - .42f) / .3f, 0.f, 1.f) * std::clamp((.95f - t) / .08f, 0.f, 1.f);
            bool chk = (x / 4 + y / 4) & 1;
            Color g = mix({148, 140, 92}, {150, 104, 48}, (t - .5f) * 2.4f);
            g.a = (uint8_t)(a * (chk ? 190 : 140));
            canvas.rect({x, y, 1, 1}, g);
            if (chk) canvas.rect({x, y, 1, 1}, {190, 200, 196, 12});
        }
        canvas.rect({r.x + 2, r.y + head, r.w - 4, 2}, {222, 184, 112});
        float cx = r.x + 22, cy = r.y + head / 2.f + 1;
        canvas.paint({(int)cx - 7, (int)cy - 7, 15, 15}, Cream, [=](float x, float y) { return (std::fabs(x - cx) + std::fabs(y - cy)) * .7071f - 4; });
        goldTitle(r.x + 38, r.y + 9, 34, title, r.w - 38 - 50);
    }
    edges(canvas, big, 30, {230, 190, 116, 60}, [=](float x, float y) { return std::fabs(cut(x, y, r, c)) - 3; });
    auto line = [=](float x, float y) { return std::fabs(cut(x, y, r, c) + 1) - 1.3f; };
    for (int y = big.y; y < big.y + big.h; y++) {
        Color g = mix({246, 218, 154}, {206, 160, 86}, (y - r.y) / (float)r.h);
        if (y < big.y + 30 || y >= big.y + big.h - 30) canvas.paint({big.x, y, big.w, 1}, g, line);
        else { canvas.paint({big.x, y, 12, 1}, g, line); canvas.paint({big.x + big.w - 12, y, 12, 1}, g, line); }
    }
}

// Red warning: black card with a slanted tab
void App::drawAlert(Rect r, const std::string& title) {
    const int head = 58;
    auto shape = [](float x, float y, Rect q) {
        float d = box(x, y, q.x + q.w / 2.f, q.y + q.h / 2.f, q.w / 2.f, q.h / 2.f), k = 16;
        if (x > q.x + q.w - k && y < q.y + k) d = std::max(d, std::hypot(x - (q.x + q.w - k), y - (q.y + k)) - k);
        return d;
    };
    int size = 38;
    while (size > 24 && canvas.measureTitle(title, size) + 60 > r.w * 3 / 4) size--;
    int tw = std::min(canvas.measureTitle(title, size) + 60, r.w * 3 / 4);
    {
        const Rect q = r;
        Rect big{q.x - 2, q.y - 2, q.w + 4, q.h + 4};
        canvas.paint({q.x, q.y, q.w + 8, q.h + 8}, {0, 0, 0, 110}, [=](float x, float y) { return shape(x - 5, y - 6, q); });
        canvas.paint(big, {4, 4, 5}, [=](float x, float y) { return shape(x, y, q); });
        canvas.paint({q.x, q.y, q.w, head}, {200, 38, 32}, [=](float x, float y) { return std::max(shape(x, y, q), (q.x + tw + (q.y + head / 2.f - y) * .55f - x) * .87f); });
        canvas.paint(big, {204, 44, 38}, [=](float x, float y) { return std::fabs(shape(x, y, q) + 1) - 1.2f; });
        canvas.rect({q.x + 2, q.y + head - 1, q.w - 4, 2}, {204, 44, 38});
    }
    canvas.title(r.x + 24, r.y + 7 + (38 - size) * 2 / 3, size, {246, 128, 116}, title, tw - 50);
}

void App::toggle(int x, int y, bool on) {
    canvas.rect({x, y, 52, 30}, on ? Gold : Color{44, 44, 52}, 15);
    canvas.frame({x, y, 52, 30}, on ? Color{255, 236, 190} : Line, 15, 2);
    // The knob is a lock
    float cx = x + (on ? 36.5f : 15.5f), cy = y + 15;
    canvas.rect({(int)(cx - 11), y + 4, 22, 22}, on ? Color{34, 28, 22} : Color{150, 150, 162}, 11);
    canvas.paint({(int)cx - 8, (int)cy - 9, 17, 18}, on ? Gold : Color{44, 44, 52}, [=](float px, float py) {
        return std::min(std::hypot(px - cx, py - cy + 3) - 3.4f, std::max(std::fabs(px - cx) - 1.3f - (py - cy + 2) * .16f, std::fabs(py - cy - 2) - 4.5f));
    });
}

void App::scrollbar(int x, int y, int h, int first, int vis, int n) {
    int k = std::max(30, h * vis / n);
    canvas.rect({x, y, 5, h}, {44, 44, 52}, 2);
    canvas.rect({x, y + (h - k) * first / (n - vis), 5, k}, Gold, 2);
}
