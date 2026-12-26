#pragma once
#include <cstdint>
#include <map>
#include <string>
#include <vector>

struct Color { uint8_t r, g, b, a = 255; };
struct Rect { int x, y, w, h; };
struct Image { int w = 0, h = 0; std::vector<uint8_t> px; bool ok() const { return w > 0; } };

Image loadImage(const std::string& path);           // vacia si falla
Image loadImage(const unsigned char* data, int size);
Image fitImage(const Image& src, int maxW, int maxH);

class Font {
public:
    void add(const unsigned char* ttf);             // la memoria debe seguir viva
    struct Glyph { int w = 0, h = 0, ox = 0, oy = 0; float adv = 0; std::vector<uint8_t> a; };
    const Glyph& glyph(uint32_t cp, int size);
private:
    struct Face; 
    std::vector<Face*> faces_;
    std::map<uint64_t, Glyph> cache_;
};

class Canvas {
public:
    Canvas(int w, int h) : w(w), h(h), px(w * h) { noClip(); }
    int w, h;
    std::vector<uint32_t> px;                       // RGBA8888
    Font font, titleFont;
    int title(int x, int y, int size, Color c, const std::string& s, int maxW = 0);     // letra de los titulos
    int measureTitle(const std::string& s, int size);
    // Formas con distancia con signo (negativa = dentro), para dibujar adornos suavizados
    template <class F> void paint(Rect r, Color c, F sd) {
        for (int y = r.y; y < r.y + r.h; y++) for (int x = r.x; x < r.x + r.w; x++) {
            float d = sd(x + .5f, y + .5f);
            if (d < .5f) blend(x, y, c, d < -.5f ? 255 : (int)((.5f - d) * 255));
        }
    }
    void vgrad(Rect r, Color top, Color bottom, int radius);

    void clip(Rect r); void noClip();
    void gradient(Color top, Color bottom);
    void rect(Rect r, Color c, int radius = 0);
    void frame(Rect r, Color c, int radius, int t = 2);
    void image(const Image& im, int x, int y);
    int text(int x, int y, int size, Color c, const std::string& s);     // y = linea superior; devuelve ancho
    int textFit(int x, int y, int size, Color c, const std::string& s, int maxW); // con puntos suspensivos
    int measure(const std::string& s, int size);
    std::vector<std::string> wrap(const std::string& s, int size, int maxW);
private:
    int draw(Font& f, int x, int y, int size, Color c, const std::string& s);
    Rect clip_;
    void shape(Rect r, Color c, int radius, int t);
    void blend(int x, int y, Color c, int cov);
};
