#include "mod.h"
#include <algorithm>
#include <cstring>
#include <yaml.h>

namespace {
struct Doc {
    yaml_parser_t p; yaml_document_t d; bool ok = false;
    explicit Doc(const Bytes& b) {
        if (!yaml_parser_initialize(&p)) throw Error(T("Sin memoria"));
        yaml_parser_set_input_string(&p, b.data(), b.size());
        ok = yaml_parser_load(&p, &d);
        if (!ok) {
            std::string e = fmt(T("mod.yml mal escrito, línea %d: %s"), (int)p.problem_mark.line + 1, p.problem ? p.problem : "error");
            yaml_parser_delete(&p);
            throw Error(e);
        }
    }
    ~Doc() { yaml_document_delete(&d); yaml_parser_delete(&p); }
    yaml_node_t* root() { return yaml_document_get_root_node(&d); }
    yaml_node_t* get(yaml_node_t* m, const char* key) {
        if (!m || m->type != YAML_MAPPING_NODE) return nullptr;
        for (auto* q = m->data.mapping.pairs.start; q < m->data.mapping.pairs.top; q++) {
            auto* k = yaml_document_get_node(&d, q->key);
            if (k && k->type == YAML_SCALAR_NODE && !strcmp((char*)k->data.scalar.value, key)) return yaml_document_get_node(&d, q->value);
        }
        return nullptr;
    }
    std::string text(yaml_node_t* n) {
        if (!n || n->type != YAML_SCALAR_NODE) return "";
        std::string s((char*)n->data.scalar.value, n->data.scalar.length);
        if (n->data.scalar.style == YAML_PLAIN_SCALAR_STYLE && (s == "~" || s == "null")) return "";
        return s;
    }
    std::string str(yaml_node_t* m, const char* k) { return text(get(m, k)); }
    bool flag(yaml_node_t* m, const char* k) { std::string s = toLower(str(m, k)); return s == "true" || s == "yes" || s == "on"; }
    template <class F> void each(yaml_node_t* n, F f) {
        if (!n || n->type != YAML_SEQUENCE_NODE) return;
        for (auto* i = n->data.sequence.items.start; i < n->data.sequence.items.top; i++) f(yaml_document_get_node(&d, *i));
    }
    AssetFile asset(yaml_node_t* n, int depth = 0) {
        AssetFile a;
        if (depth > 8) throw Error(T("mod.yml: demasiados niveles de 'source'"));
        a.name = normPath(str(n, "name"));
        a.method = toLower(str(n, "method"));
        a.platform = toLower(str(n, "platform"));
        a.type = toLower(str(n, "type"));
        a.game = toLower(str(n, "game"));
        a.required = flag(n, "required");
        a.collectionOptional = flag(n, "collectionOptional");
        each(get(n, "multi"), [&](yaml_node_t* m) { std::string s = normPath(str(m, "name")); if (!s.empty()) a.multi.push_back(s); });
        each(get(n, "source"), [&](yaml_node_t* m) { a.source.push_back(asset(m, depth + 1)); });
        return a;
    }
};

const char* const Pkgs[] = {"bbs_first", "bbs_second", "bbs_third", "bbs_fourth"};

void loadPcPatch(Mod& m) {
    m.isPcPatch = true;
    m.game = "bbs";
    m.title = m.id.substr(m.id.rfind('/') + 1);
    m.description = T("Parche con estructura de paquete (original/remastered).");
    for (auto pk : Pkgs)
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

bool Mod::forBbs() const {
    if (isCollection) { for (auto& g : collectionGames) if (g == "bbs") return true; return false; }
    // como en OpenKH: un mod sin 'game' (o con uno desconocido) sirve para cualquiera
    return !(game == "kh1" || game == "kh2" || game == "recom" || game == "kh3d");
}
bool isForeignMethod(const std::string& m) {
    for (const char* s : {"bar", "binarc", "imd", "imgd", "imz", "imgz", "fac", "kh2msg", "areadatascript",
                          "kh1ardresource", "bdscript", "spawnpoint", "listpatch", "synthpatch"})
        if (m == s) return true;
    return false;
}
bool isScript(const std::string& n) { return startsWith(n, "scripts/") || startsWith(n, "dlls/"); }

static bool anyForeign(const AssetFile& a) {
    if (isForeignMethod(a.method)) return true;
    for (auto& s : a.source) if (anyForeign(s)) return true;
    return false;
}
std::vector<std::string> Mod::notes() const {
    std::vector<std::string> r;
    if (!error.empty()) { r.push_back(error); return r; }
    if (!forBbs()) r.push_back(T("Este mod es de otro juego y no se aplicará."));
    int scripts = 0, foreign = 0;
    for (auto& a : assets) { scripts += isScript(a.name); foreign += anyForeign(a); }
    if (scripts) r.push_back(fmt(T("Lleva %d archivo(s) Lua/DLL de PC: en Switch no funcionan y se omiten."), scripts));
    if (foreign) r.push_back(fmt(T("%d archivo(s) usan métodos de KH1/KH2 y se omiten."), foreign));
    int code = 0;
    for (auto& l : loose) code += l.find("/exefs") != std::string::npos;
    if (code) r.push_back(T("Lleva código que se ejecuta con el juego. Instálalo solo si te fías de su autor."));
    if (!rejected.empty()) r.push_back(fmt(T("%d archivo(s) de atmosphere no permitidos: %s"), (int)rejected.size(), rejected[0].c_str()));
    if (assets.empty() && loose.empty()) r.push_back(T("El mod no contiene archivos."));
    return r;
}

bool isModFolder(const std::string& p) {
    if (fileExists(p + "/mod.yml")) return true;
    for (auto k : Pkgs) if (dirExists(p + "/" + k)) return true;
    if (dirExists(p + "/atmosphere")) return true;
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
    return !(startsWith(r, "romfs/bbs_") && (endsWith(r, ".hed") || endsWith(r, ".pkg")));  // eso va en mod.yml
}

Mod loadMod(const std::string& path, const std::string& id) {
    Mod m;
    m.id = id; m.path = path; m.title = id;
    auto src = readLines(path + "/" + SourceFile);
    if (src.size() >= 2) { m.repo = src[0]; m.commit = src[1]; }
    try {
        if (fileExists(path + "/mod.yml")) fill(m, readFile(path + "/mod.yml"));
        else loadPcPatch(m);
        std::vector<std::string> l;
        if (dirExists(path + "/atmosphere")) listFilesRecursive(path + "/atmosphere", "", l);
        for (auto& f : l) (looseAllowed("atmosphere/" + f) ? m.loose : m.rejected).push_back("atmosphere/" + f);
    } catch (const std::exception& e) { m.error = e.what(); m.assets.clear(); }
    return m;
}
