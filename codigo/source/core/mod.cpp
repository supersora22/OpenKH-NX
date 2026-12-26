#include "mod.h"
#include "yamldoc.h"
#include <algorithm>
#include <cstring>

namespace {
struct Doc : YamlDoc {
    explicit Doc(const Bytes& b) : YamlDoc(b, "mod.yml") {}
    AssetFile asset(yaml_node_t* n, int depth = 0) {
        AssetFile a;
        if (depth > 8) throw Error(T("mod.yml: demasiados niveles de 'source'"));
        a.name = normPath(str(n, "name"));
        a.method = toLower(str(n, "method"));
        a.platform = toLower(str(n, "platform"));
        a.type = toLower(str(n, "type"));
        a.game = toLower(str(n, "game"));
        a.language = toLower(str(n, "language"));
        a.index = atoi(str(n, "index").c_str());
        std::string set = toLower(str(n, "motionsetType"));
        a.motionset = set == "player" ? 1 : set == "raw" ? 2 : atoi(set.c_str());
        a.swizzled = flag(n, "isSwizzled");
        a.required = flag(n, "required");
        a.collectionOptional = flag(n, "collectionOptional");
        each(get(n, "multi"), [&](yaml_node_t* m) { std::string s = normPath(str(m, "name")); if (!s.empty()) a.multi.push_back(s); });
        each(get(n, "source"), [&](yaml_node_t* m) { a.source.push_back(asset(m, depth + 1)); });
        return a;
    }
};

void loadPcPatch(Mod& m) {
    m.isPcPatch = true;
    // El juego lo dice el nombre de sus carpetas
    const Game* of = m.target;
    auto uses = [&](const Game& g) { for (auto pk : g.packages) if (dirExists(m.path + "/" + pk)) return true; return false; };
    if (!uses(*of)) for (auto& g : games()) if (uses(g)) { of = &g; break; }
    m.game = of->id;
    m.title = m.id.substr(m.id.rfind('/') + 1);
    m.description = T("Parche con estructura de paquete (original/remastered).");
    for (auto pk : of->packages)
        for (const char* kind : {"original", "remastered", "raw"}) {
            std::string sub = std::string(pk) + "/" + kind;
            if (!dirExists(m.path + "/" + sub)) continue;
            std::vector<std::string> files;
            listFilesRecursive(m.path + "/" + sub, "", files);
            for (auto& f : files) {
                AssetFile a, s;
                a.method = "copy";
                a.name = !strcmp(kind, "original") ? f : std::string(kind) + "/" + f;
                s.name = sub + "/" + f;
                a.source.push_back(s);
                m.assets.push_back(a);
            }
        }
}
}

bool Mod::fits() const {
    if (isCollection) { for (auto& g : collectionGames) if (g == target->id) return true; return false; }
    // como en OpenKH: un mod sin 'game' (o con uno desconocido) sirve para cualquiera
    for (const char* g : {"kh1", "kh2", "bbs", "recom", "kh3d"}) if (game == g) return game == target->id;
    return true;
}
bool isForeignMethod(const std::string& m, const Game& g) {
    if (m == "bbsarc") return strcmp(g.id, "bbs");
    if (m == "kh1ardresource") return strcmp(g.id, "kh1");
    for (const char* s : {"bar", "binarc", "imd", "imgd", "imz", "imgz", "fac", "kh2msg", "listpatch"}) if (m == s) return strcmp(g.id, "kh2");
    for (const char* s : {"areadatascript", "bdscript", "spawnpoint", "synthpatch"})
        if (m == s) return true;
    return false;
}
bool isScript(const std::string& n) { return startsWith(n, "scripts/") || startsWith(n, "dlls/"); }

static bool anyForeign(const AssetFile& a, const Game& g) {
    if (isForeignMethod(a.method, g)) return true;
    for (auto& s : a.source) if (anyForeign(s, g)) return true;
    return false;
}
std::vector<std::string> Mod::notes() const {
    std::vector<std::string> r;
    if (!error.empty()) { r.push_back(error); return r; }
    if (!fits()) r.push_back(T("Este mod es de otro juego y no se aplicará."));
    int scripts = 0, foreign = 0;
    for (auto& a : assets) { scripts += isScript(a.name); foreign += anyForeign(a, *target); }
    if (scripts) r.push_back(fmt(T("Lleva %d archivo(s) Lua/DLL de PC: en Switch no funcionan y se omiten."), scripts));
    if (foreign) r.push_back(fmt(T("%d archivo(s) usan métodos que la app no admite y se omiten."), foreign));
    int code = 0;
    for (auto& l : loose) code += l.find("/exefs") != std::string::npos;
    if (code) r.push_back(T("Lleva código que se ejecuta con el juego. Instálalo solo si te fías de su autor."));
    if (!rejected.empty()) r.push_back(fmt(T("%d archivo(s) de atmosphere no permitidos: %s"), (int)rejected.size(), rejected[0].c_str()));
    if (assets.empty() && loose.empty()) r.push_back(T("El mod no contiene archivos."));
    return r;
}

std::vector<std::string> packageFolders() {
    std::vector<std::string> r{"atmosphere"};
    for (auto& g : games()) r.insert(r.end(), g.packages.begin(), g.packages.end());
    return r;
}
bool isModFolder(const std::string& p) {
    if (fileExists(p + "/mod.yml")) return true;
    for (auto& k : packageFolders()) if (dirExists(p + "/" + k)) return true;
    return false;
}

static void fill(Mod& m, const Bytes& yml) {
    Doc d(yml);
    auto* r = d.root();
    if (!r) throw Error(T("mod.yml está vacío"));
    std::string t = trim(d.str(r, "title"));
    if (!t.empty()) m.title = t;
    m.author = trim(d.str(r, "originalAuthor"));
    m.description = trim(d.str(r, "description"));
    m.game = toLower(d.str(r, "game"));
    m.isCollection = d.flag(r, "isCollection");
    d.each(d.get(r, "collectionGames"), [&](yaml_node_t* n) { m.collectionGames.push_back(toLower(d.text(n))); });
    d.each(d.get(r, "assets"), [&](yaml_node_t* n) { m.assets.push_back(d.asset(n)); });
}
Mod parseMod(const Bytes& yml, const std::string& id) {
    Mod m;
    m.id = m.title = id;
    try { fill(m, yml); } catch (const std::exception& e) { m.error = e.what(); m.assets.clear(); }
    return m;
}

bool looseAllowed(const std::string& path) {
    if (!safeRelative(path)) return false;
    std::string p = toLower(path);
    // Solo parches de ejecutable y archivos de la coleccion; nunca modulos del sistema ni otros juegos
    if (startsWith(p, "atmosphere/exefs_patches/")) return endsWith(p, ".ips") && std::count(p.begin(), p.end(), '/') == 3;
    if (!startsWith(p, "atmosphere/contents/010090c02297800") || p.size() < 38 || p[36] != '/') return false;
    std::string r = p.substr(37);
    if (startsWith(r, "exefs/")) return r.find('/', 6) == std::string::npos;
    if (!startsWith(r, "romfs/")) return false;
    if (!endsWith(r, ".hed") && !endsWith(r, ".pkg")) return true;
    for (const char* k : {"romfs/bbs_", "romfs/kh1_", "romfs/kh2_"}) if (startsWith(r, k)) return false;     // eso va en mod.yml
    return true;
}

Mod loadMod(const std::string& path, const std::string& id, const Game& g) {
    Mod m;
    m.target = &g;
    m.id = id; m.path = path; m.title = id;
    auto src = readLines(path + "/" + SourceFile);
    if (src.size() >= 2) { m.repo = src[0]; m.commit = src[1]; }
    try {
        if (fileExists(path + "/mod.yml")) {
            fill(m, readFile(path + "/mod.yml"));
            // Un mod.yml sin 'assets' solo pone la ficha: los archivos salen de las carpetas de paquete
            if (m.assets.empty() && !m.isCollection) {
                Mod card = m;
                loadPcPatch(m);
                m.title = card.title;
                m.description = card.description;
                if (!card.game.empty() || m.assets.empty()) m.game = card.game;
            }
        } else loadPcPatch(m);
        std::vector<std::string> l;
        if (dirExists(path + "/atmosphere")) listFilesRecursive(path + "/atmosphere", "", l);
        for (auto& f : l) (looseAllowed("atmosphere/" + f) ? m.loose : m.rejected).push_back("atmosphere/" + f);
    } catch (const std::exception& e) { m.error = e.what(); m.assets.clear(); }
    return m;
}
