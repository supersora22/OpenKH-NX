// Desktop version of the builder, to test mods without the console.
//   openkh-nx-cli build <root> <contents/romfs> [game romfs] [--scratch]
//   openkh-nx-cli restore|install|list <root> <contents/romfs>
//   openkh-nx-cli allow <hbl.nsp> <output>
//   openkh-nx-cli dump <hed without extension> <game file>
#include "../source/core/builder.h"
#include "../source/core/extract.h"
#include "../source/core/github.h"
#include "../source/core/hbl.h"
#include "../source/core/kh2.h"
#include <fstream>
#include <cstring>
#include <iostream>
#ifdef WITH_OPENSSL
#include "hostnet.h"
#endif
// OKNX_GAME=kh1 to work with another game
static const Game* chosen() { const char* g = getenv("OKNX_GAME"); return findGame(g ? g : "bbs"); }
int main(int c, char** v) try {
    if (c < 4) { std::cerr << "missing arguments\n"; return 2; }
    std::string cmd = v[1];
    if (cmd == "parse") { for (int i = 2; i < c; i++) printf("%s -> [%s]\n", v[i], parseRepo(v[i]).c_str()); return 0; }
    if (cmd == "allow") { Bytes b = readFile(v[2]); hblAllow(b, {0x010090C022978004, 0x010090C022978001, 0x010090C022978002, 0x010090C022978003}); writeFile(v[3], b.data(), b.size()); return 0; }
    if (cmd == "slots") {       // slots <folder with the originals> <list of names>: position of every KH2 texture
        std::ifstream f(v[3]);
        for (std::string n; std::getline(f, n);) if (fileExists(std::string(v[2]) + "/" + n)) {
            printf("%s\t", n.c_str());
            for (int32_t x : scanKh2(n, readFile(std::string(v[2]) + "/" + n))) printf("%d ", x);
            puts("");
        }
        return 0;
    }
    if (cmd == "dump") {
        Package p; p.open(std::string(v[2]) + ".hed", std::string(v[2]) + ".pkg");
        auto* e = p.find(md5(std::string(v[3])));
        if (!e) { puts("not found"); return 1; }
        Asset a = p.read(*e); Bytes o = a.original();
        printf("%s orig=%d md5=%s comp=%d\n", v[3], a.header.decompressed, hex(md5(o.data(), o.size())).c_str(), a.header.compressed);
        for (size_t i = 0; i < a.rem.size(); i++) { auto& r = a.rem[i]; Bytes b = decodeBlob(p.readRem(a, i), r.compressed, r.decompressed, EgsKey(a.header));
            printf("  %-28s off=%d sd=%d n=%d c=%d md5=%s\n", r.str().c_str(), r.offset, r.originalOffset, r.decompressed, r.compressed, hex(md5(b.data(), b.size())).c_str()); }
        return 0;
    }
    if (cmd == "extract") {     // extract <root> <game romfs> <folder/ or file, "" = everything> [--nohd]
        Paths q; q.root = v[2]; q.game = v[3]; q.g = chosen();
        auto pr = [](const std::string&, float) { return true; };
        GameFiles g(q, pr);
        std::string what = c > 4 ? v[4] : "";
        for (auto& n : g.list(what)) printf("%s%s %d %lld\n", n.name.c_str(), n.isDir ? "/" : "", n.count, (long long)n.size);
        auto r = g.extract(what, !(c > 5 && !strcmp(v[5], "--nohd")), pr);
        printf("written=%d skipped=%d hd=%d\n", r.files, r.skipped, r.hd);
        for (auto& w : r.warnings) printf("  ! %s\n", w.c_str());
        return 0;
    }
    Paths p; p.g = chosen(); p.root = v[2]; p.contents = v[3]; bool scratch = false;
    for (int i = 4; i < c; i++) if (!strcmp(v[i], "--scratch")) scratch = true; else p.game = v[i];
    if (getenv("OKNX_SD")) p.sd = getenv("OKNX_SD");
    // OKNX_NX2: the Switch 2 version. root has to be <sd>/switch/openkh-nx2
    if (getenv("OKNX_NX2")) { nx2 = true; p.contents = p.data() + "/out"; }
    Library l(p); l.prepareFolders(); l.load();
    auto prog = [](const std::string&, float) { return true; };
#ifdef WITH_OPENSSL
    Github g(l, hostConnect);
    if (getenv("OKNX_TOPIC")) g.topic = getenv("OKNX_TOPIC");
    if (cmd == "catalog") { Catalog k = g.catalog(prog); const std::string w = c > 4 ? v[4] : ""; do { g.readMore(k, w, prog); fprintf(stderr, "-- read %zu, left %zu\n", k.mods.size(), k.pending.size()); } while (!k.pending.empty() && w.empty()); for (auto& m : k.mods) if (matches(m, w)) printf("%s | %s | %s | inst=%d lua=%d\n", m.repo.c_str(), m.title.c_str(), m.author.c_str(), m.installed, m.scripts); }
    else if (cmd == "get") { std::string r = parseRepo(v[4]); if (r.empty()) throw Error("invalid repository"); g.install(r, prog); for (auto& m : l.mods) if (m.repo == r) printf("%s @ %s: %s, %zu files\n", m.repo.c_str(), m.commit.c_str(), m.title.c_str(), m.assets.size()); }
    else if (cmd == "updates") { auto s = l.sources(); auto h = g.heads(s, prog); for (auto& m : s) printf("%s %s %s\n", m.game->id, m.repo.c_str(), !h.count(toLower(m.repo)) ? "?" : h[toLower(m.repo)] == m.commit ? "ok" : "new"); }
    for (auto& w : g.warnings) printf("  ! %s\n", w.c_str());
#endif
    if (cmd == "clash") for (auto& q : l.conflicts()) { printf("%s wins, %s loses\n", q.winner.c_str(), q.loser.c_str()); for (auto& f : q.files) printf("   %s\n", f.c_str()); }
    if (cmd == "use") l.useProfile(v[4]);
    if (cmd == "profiles") for (auto& q : l.profiles()) printf("%c %s: %zu mods, missing %d\n", q.active ? '*' : ' ', q.name.c_str(), q.mods.size(), q.missing);
    if (cmd == "list") for (auto& m : l.mods) { printf("[%c] %s - %s (%s) %zu\n", m.enabled ? 'x' : ' ', m.id.c_str(), m.title.c_str(), m.author.c_str(), m.assets.size()); for (auto& n : m.notes()) printf("     ! %s\n", n.c_str()); }
    else if (cmd == "install") for (auto& s : l.installZips(prog)) puts(s.c_str());
    else if (cmd == "restore") l.restore();
    else if (cmd == "ask") printf("originals asked for: %d\n", l.askOriginals());
    else if (cmd == "build") { auto r = l.build(prog, scratch); printf("mods=%d changed=%d new=%d hd=%d loose=%d\n", r.mods, r.replaced, r.added, r.hd, r.loose); for (auto& w : r.warnings) printf("  ! %s\n", w.c_str()); }
    printf("state=%d up_to_date=%d\n", (int)l.installState(), l.upToDate(l.installState()));
    return 0;
} catch (const std::exception& e) { fprintf(stderr, "ERROR: %s\n", e.what()); return 1; }
