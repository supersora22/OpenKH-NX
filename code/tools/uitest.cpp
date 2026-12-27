// Draws the screens to PNG files on a PC: uitest <root> <contents> <game> <font.ttf> <output>
#include "../source/ui/app.h"
#include "hostnet.h"
#define STB_IMAGE_WRITE_IMPLEMENTATION
#include <stb/stb_image_write.h>
struct H : Host { double t = 0; int n = 0; std::string out; bool snap = false;
  void present(Canvas& c) override { if (snap) { stbi_write_png(fmt("%s/run%d.png", out.c_str(), n++).c_str(), c.w, c.h, 4, c.px.data(), c.w * 4); snap = false; } }
  bool online() override { return getenv("NET"); }
  bool cancelRequested() override { return false; } void busy(bool b) override { snap = b; } std::string keyboard(const std::string&, const std::string&) override { static std::string l = getenv("KBD") ? getenv("KBD") : ""; size_t p = l.find(';'); std::string r = l.substr(0, p); l = p == std::string::npos ? "" : l.substr(p + 1); return r; } std::unique_ptr<Stream> connect(const std::string& h) override { return hostConnect(h); }
  // <game> is the BBS one; KH1DIR is the folder with the KH1 packages
  std::string bbs, base; std::string openGame(Paths& p) override { if (nx2) { p.contents = p.data() + "/out"; p.game.clear(); return ""; } bool k = p.g == findGame("kh1"); const char* d = getenv("KH1DIR"); p.contents = base + (k ? "/kh1" : ""); mkdirs(p.contents); p.game = k ? d ? d : "" : bbs; return ""; }
  double seconds() override { return t += .3; } };
int main(int, char** v) { if (getenv("APPLANG")) setLanguage(getenv("APPLANG")); H h; h.out = v[5]; Paths p; p.root = v[1]; if (getenv("NX2")) { nx2 = true; p.sd = getenv("NX2"); } h.base = v[2]; h.bbs = v[3]; p.self = p.root + "/openkh-nx.nro"; Bytes f = readFile(v[4]);
  App a(h, p); a.canvas.font.add(f.data()); a.start(); std::string k; int i = 0;
  while (int c = getchar()) { if (c == EOF) break; uint32_t b = c == '<' ? BtnLeft | (uint32_t)BtnPadLeft : c == '>' ? BtnRight | (uint32_t)BtnPadRight : c == 'z' ? BtnZL : c == 'Z' ? BtnZR : c == 'a' ? BtnA : c == 'b' ? BtnB : c == 'x' ? (uint32_t)BtnX : c == 'y' ? (uint32_t)BtnY : c == 'l' ? BtnL : c == 'r' ? BtnR : c == '+' ? BtnPlus : c == '-' ? BtnMinus : c == 'u' ? BtnUp : c == 'd' ? BtnDown : 0;
    if (c == 's') { a.frame(0); stbi_write_png(fmt("%s/s%d.png", v[5], i++).c_str(), 1280, 720, 4, a.canvas.px.data(), 5120); } else if (c != '\n') a.frame(b); } }
