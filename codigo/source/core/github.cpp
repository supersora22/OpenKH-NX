#include "github.h"
#include <algorithm>
#include <numeric>
#include <unistd.h>
#include <cstring>

std::string parseRepo(const std::string& text) {
    std::string s = trim(text), branch;
    for (const char* p : {"https://", "http://", "www.", "github.com/"}) if (startsWith(toLower(s), p)) s.erase(0, strlen(p));
    size_t q = s.find_first_of("?#");
    if (q != std::string::npos) s.resize(q);
    size_t a = s.find('/');
    if (a == std::string::npos) return "";
    size_t at = s.find('@'), b = s.find('/', a + 1);
    if (at != std::string::npos && (b == std::string::npos || at < b)) { branch = s.substr(at + 1); s.resize(at); }
    else if (b != std::string::npos) {      // github.com/usuario/repo/tree/rama
        if (startsWith(s.substr(b), "/tree/")) branch = s.substr(b + 6);
        s.resize(b);
    }
    while (!branch.empty() && branch.back() == '/') branch.pop_back();
    if (at != std::string::npos && branch.empty()) return "";
    if (endsWith(s, ".git")) s.resize(s.size() - 4);
    auto part = [](const std::string& x, const char* extra) {
        return !x.empty() && x.size() <= 100 && x != "." && x.find("..") == std::string::npos &&
               x.find_first_not_of(std::string("abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789-_.") + extra) == std::string::npos;
    };
    if (!part(s.substr(0, a), "") || !part(s.substr(a + 1), "")) return "";
    if (branch.empty()) return s;
    return part(branch, "/+") && branch[0] != '/' && branch.find("//") == std::string::npos ? s + "@" + branch : "";
}

// "usuario/repo@rama" -> "usuario/repo" y la referencia que entiende GitHub
static std::string repoPath(const std::string& r) { return r.substr(0, r.find('@')); }
static std::string repoRef(const std::string& r) { size_t p = r.find('@'); return p == std::string::npos ? "HEAD" : "refs/heads/" + r.substr(p + 1); }
static std::string rawUrl(const std::string& r, const char* file) { return "https://raw.githubusercontent.com/" + repoPath(r) + "/" + repoRef(r) + "/" + file; }

namespace {
// Recorre el JSON y entrega cada valor con su ruta
struct Json {
    const std::string& s; size_t i = 0; std::function<void(const std::vector<std::string>& path, const std::string& text)> found;
    [[noreturn]] void bad() { throw Error(fmt(T("Catálogo mal escrito (posición %d)"), (int)i)); }
    void ws() { while (i < s.size() && strchr(" \t\r\n", s[i])) i++; }
    char peek() { ws(); if (i >= s.size()) bad(); return s[i]; }
    std::string str() {
        std::string r;
        if (peek() != '"') bad();
        for (i++; i < s.size() && s[i] != '"'; i++) {
            if (s[i] != '\\') { r += s[i]; continue; }
            if (++i >= s.size()) bad();
            if (s[i] == 'u') { i += 4; r += '?'; } else r += s[i] == 'n' ? '\n' : s[i];
        }
        if (i >= s.size()) bad();
        i++;
        return r;
    }
    void value(std::vector<std::string>& path) {
        if (path.size() > 32) bad();
        char c = peek();
        if (c == '{' || c == '[') {
            char e = c == '{' ? '}' : ']';
            i++;
            while (peek() != e) {
                path.push_back(c == '{' ? str() : "[]");
                if (c == '{') { if (peek() != ':') bad(); i++; }
                value(path);
                path.pop_back();
                if (peek() == ',') i++; else if (peek() != e) bad();
            }
            i++;
        } else if (c == '"') {
            std::string v = str();
            found(path, v);
        } else {
            size_t b = i;
            while (i < s.size() && !strchr(",]} \t\r\n", s[i])) i++;
            if (i == b) bad();
            found(path, s.substr(b, i - b));
        }
    }
};
}

static void readJson(const std::string& json, decltype(Json::found) found) {
    Json j{json, startsWith(json, "\xEF\xBB\xBF") ? 3u : 0u, std::move(found)};
    std::vector<std::string> path;
    j.value(path);
}
static void addRepo(std::vector<std::string>& r, const std::string& text) {
    std::string p = parseRepo(text);
    if (!p.empty() && std::find(r.begin(), r.end(), p) == r.end()) r.push_back(p);
}

std::vector<std::string> parseCatalog(const std::string& json, const std::string& game) {
    std::vector<std::string> r;
    readJson(json, [&](const std::vector<std::string>& path, const std::string& v) {
        if (path.size() == 4 && path[0] == "mods" && toLower(path[1]) == game && path[2] == "[]" && path[3] == "repo") addRepo(r, v);
    });
    return r;
}
std::vector<std::string> parseHidden(const std::string& json) {
    std::vector<std::string> r;
    readJson(json, [&](const std::vector<std::string>& path, const std::string& v) { if (path.size() == 2 && path[0] == "hidden") addRepo(r, v); });
    return r;
}
std::vector<RepoFile> parseTree(const std::string& json) {
    std::vector<RepoFile> r;
    std::string type; bool whole = false;
    readJson(json, [&](const std::vector<std::string>& path, const std::string& v) {
        if (path.size() == 1 && path[0] == "truncated") whole = v == "false";
        if (path.size() != 3 || path[0] != "tree") return;
        if (path[2] == "path") r.push_back({v, "", 0});
        else if (r.empty()) return;
        else if (path[2] == "type" && v != "blob") r.back().size = -1;
        else if (path[2] == "sha") r.back().sha = v;
        else if (path[2] == "size" && r.back().size >= 0) r.back().size = atoll(v.c_str());
    });
    if (!whole) throw Error(T("GitHub no ha dado la lista de archivos entera"));
    r.erase(std::remove_if(r.begin(), r.end(), [](auto& x) { return x.size < 0; }), r.end());      // carpetas
    return r;
}
std::vector<TaggedRepo> parseSearch(const std::string& json) {
    std::vector<TaggedRepo> r;
    readJson(json, [&](const std::vector<std::string>& path, const std::string& v) {
        if (path.size() < 3 || path[0] != "items") return;
        if (path.size() == 3 && path[2] == "full_name") r.push_back({parseRepo(v), {}});
        else if (path.size() == 4 && path[2] == "topics" && !r.empty()) r.back().topics.push_back(v);
    });
    r.erase(std::remove_if(r.begin(), r.end(), [](auto& x) { return x.repo.empty(); }), r.end());
    return r;
}

static bool same(const std::string& a, const std::string& b) { return toLower(a) == toLower(b); }

static std::string catalogUrl(const std::string& l) {
    if (startsWith(l, "https://") && endsWith(l, ".json")) return l;
    std::string p = parseRepo(l);
    if (p.empty()) throw Error(T("no es usuario/repositorio"));
    return rawUrl(p, "downloadable-mods.json");
}

int Github::addCatalog(const std::string& text) {
    std::string l = trim(text), url = catalogUrl(l);
    if (url != l) l = parseRepo(l);
    int n = (int)parseCatalog(httpText(net, url), lib.paths.g->id).size();    // si no se puede leer, no se guarda
    std::string s;
    for (auto& x : readLines(lib.paths.catalogs())) { if (toLower(x) == toLower(l)) return n; s += x + "\n"; }
    s += l + "\n";
    writeFile(lib.paths.catalogs(), s.data(), s.size());
    return n;
}

std::vector<CatalogMod> Github::catalog(const Progress& cb) {
    std::vector<CatalogMod> r;
    std::string file = lib.paths.catalogs();
    auto lines = readLines(file);
    // Catálogo de serie. Solo se añade una vez: si alguien quita la línea, se respeta.
    static const char* const Default = "supersora22/nswitch-kh-mods";
    static const char* const Head = "# Catálogos de mods para Switch, uno por línea: usuario/repositorio con downloadable-mods.json. Borra una línea para quitarlo.";
    // La 0.3.0 traía el catálogo de PC, cuyos mods en su mayoría no sirven en Switch
    if (lines.size() == 2 && startsWith(lines[0], "# Catálogos") && lines[1] == "OpenKH/mods-manager-feed") lines.clear();
    if (std::find(lines.begin(), lines.end(), Head) == lines.end()) {
        std::string d = std::string(Head) + "\n" + Default + "\n";
        for (auto& l : lines) if (!startsWith(l, "# Tus catálogos") && !same(l, Default)) d += l + "\n";
        writeFile(file, d.data(), d.size());
    }
    auto step = [&](const std::string& s, float v) { if (!cb(s, v)) throw Cancelled(); };
    std::vector<std::string> repos, hidden;
    int good = 0; std::string last;
    for (auto& l : readLines(file)) {
        if (l[0] == '#') continue;
        step(T("Catálogo ") + l, 0.02f);
        try {
            const std::string json = httpText(net, catalogUrl(l));
            for (auto& x : parseHidden(json)) hidden.push_back(x);
            for (auto& x : parseCatalog(json, lib.paths.g->id)) if (std::none_of(repos.begin(), repos.end(), [&](auto& y) { return same(x, y); })) repos.push_back(x);
            good++;
        } catch (const std::exception& e) { last = l + ": " + e.what(); warnings.push_back(last); }
    }
    // Los que su autor ha etiquetado en GitHub, como hace OpenKH con openkh-mod. Detrás de los de las listas
    const size_t listed = repos.size();
    step(T("Buscando en GitHub"), 0.06f);
    try {
        for (auto& t : parseSearch(httpText(net, "https://api.github.com/search/repositories?q=topic:" + topic + "+fork:true&sort=updated&per_page=100"))) {
            auto is = [&](const std::string& x) { return same(repoPath(x), t.repo); };      // en una lista puede ir con @rama
            if (std::any_of(repos.begin(), repos.end(), is) || std::any_of(hidden.begin(), hidden.end(), is)) continue;
            // Las etiquetas de juego son opcionales, y ahorran leer la ficha de los que son de otro
            bool mine = false, other = false;
            for (auto& g : t.topics) for (const char* k : {"bbs", "kh1", "kh2", "kh3d", "recom"}) if (g == k) (g == lib.paths.g->id ? mine : other) = true;
            if (mine || !other) repos.push_back(t.repo);
        }
        good++;
    } catch (const std::exception& e) { last = std::string(T("Buscador de GitHub: ")) + e.what(); warnings.push_back(last); }
    if (!good && !last.empty()) throw Error(last);
    for (size_t i = 0; i < repos.size(); i++) {
        step(repos[i], 0.1f + 0.9f * i / repos.size());
        CatalogMod m;
        m.repo = m.title = repos[i];
        bool ok = i < listed;           // los etiquetados, solo si tienen un mod.yml de este juego
        try {
            std::string y;
            if (i >= listed) {
                // La rama de Switch manda. Solo se usa la principal si GitHub contesta que esa no existe
                try { y = httpText(net, rawUrl(m.repo + "@" + branch, "mod.yml")); m.repo += "@" + branch; }
                catch (const HttpError& e) { if (e.status != 404) throw; }
            }
            if (y.empty()) y = httpText(net, rawUrl(m.repo, "mod.yml"));
            Mod t = parseMod(Bytes(y.begin(), y.end()), m.repo);
            t.target = lib.paths.g;
            ok |= t.error.empty() && t.fits();
            if (t.error.empty()) {
                m.title = t.title; m.author = t.author; m.description = t.description;
                for (auto& a : t.assets) m.scripts |= isScript(a.name);
            }
        } catch (const std::exception&) {}      // sin ficha: se muestra el nombre del repositorio
        for (auto& x : lib.mods) m.installed |= same(x.repo, m.repo);
        if (ok) r.push_back(m);
    }
    return r;
}

std::string Github::headCommit(const std::string& repo) {
    // Lo mismo que consulta git; no consume el limite de la API. Lineas "...<40 hex> <ref>" con \0 o \n detras
    std::string s, sha, ref = " " + repoRef(repo);
    bool any = false;
    struct Done {};
    try {
        httpGet(net, "https://github.com/" + repoPath(repo) + ".git/info/refs?service=git-upload-pack", [&](const uint8_t* d, size_t n, int64_t) {
            size_t from = s.size() > ref.size() ? s.size() - ref.size() : 0;
            s.append((const char*)d, n);
            any = true;
            for (size_t p = s.find(ref, from); p != std::string::npos && p + ref.size() < s.size(); p = s.find(ref, p + 1)) {
                char e = s[p + ref.size()];
                if (p >= 40 && (e == '\n' || e == '\0')) { sha = s.substr(p - 40, 40); throw Done(); }
            }
            if (s.size() > (8u << 20)) throw Done();
        });
    } catch (const Done&) {}
    if (sha.empty() && any && ref != " HEAD") throw Error(T("no existe la rama ") + repo.substr(repo.find('@') + 1) + T(" en ") + repoPath(repo));
    if (sha.size() != 40 || sha.find_first_not_of("0123456789abcdef") != std::string::npos) throw Error(T("no se puede consultar la versión de ") + repo);
    return sha;
}

std::vector<std::string> Github::updates(const Progress& cb) {
    std::vector<std::string> r;
    size_t i = 0, n = 0;
    for (auto& m : lib.mods) n += !m.repo.empty();
    for (auto& m : lib.mods) {
        if (m.repo.empty()) continue;
        if (!cb(m.title, (float)i++ / n)) throw Cancelled();
        try { if (headCommit(m.repo) != m.commit) r.push_back(m.repo); }
        catch (const std::exception& e) { warnings.push_back(m.title + ": " + e.what()); }
    }
    return r;
}

static std::string encodePath(const std::string& p) {
    std::string r;
    for (unsigned char c : p) if (isalnum(c) || strchr("-._~/", c)) r += (char)c; else r += fmt("%%%02X", c);
    return r;
}
static void listFiles(const std::string& root, const std::string& rel, std::vector<std::string>& out) {
    for (auto& e : listDir(root + "/" + rel)) if (e.isDir) listFiles(root, rel + e.name + "/", out); else out.push_back(rel + e.name);
}
static std::string blobSha(const std::string& path, int64_t size, const std::function<void(int64_t)>& done) {
    Sha1 h;
    h.add(fmt("blob %lld", (long long)size).c_str(), fmt("blob %lld", (long long)size).size() + 1);
    File f(path, "rb");
    Bytes b((size_t)std::min<int64_t>(std::max<int64_t>(size, 1), 1 << 20));
    for (int64_t left = size; left > 0;) { size_t n = (size_t)std::min<int64_t>(left, b.size()); f.read(b.data(), n); h.add(b.data(), n); left -= n; done(n); }
    return h.hex();
}

// Compara lo que hay en la SD con la lista de archivos de GitHub y baja solo lo distinto
bool Github::installChanges(const Mod& m, const Progress& cb) {
    const std::string text = T("Comparando con GitHub");
    if (!cb(text, 0)) throw Cancelled();
    const std::string commit = headCommit(m.repo);
    std::vector<RepoFile> files = parseTree(httpText(net, "https://api.github.com/repos/" + repoPath(m.repo) + "/git/trees/" + commit + "?recursive=1", 32 << 20));
    // La raíz del mod es la carpeta del mod.yml, igual que al instalarlo desde el zip
    std::string prefix; bool found = false;
    for (auto& f : files) if (f.path == "mod.yml" || endsWith(f.path, "/mod.yml")) {
        std::string p = f.path.substr(0, f.path.size() - 7);
        if (!found || p.size() < prefix.size()) prefix = p;
        found = true;
    }
    if (!found) return false;
    int64_t total = 1, seen = 0, bytes = 0;
    std::vector<RepoFile> all, need;
    for (auto& f : files) if (startsWith(f.path, prefix.c_str())) {
        f.path.erase(0, prefix.size());
        if (!safeRelative(f.path)) throw Error(T("ruta no permitida: ") + f.path);
        all.push_back(f);
        total += f.size;
    }
    std::vector<std::string> here;
    listFiles(m.path, "", here);
    std::sort(here.begin(), here.end());
    for (auto& f : all) {
        const std::string p = m.path + "/" + f.path;
        bool same = std::binary_search(here.begin(), here.end(), f.path) && fileSize(p) == f.size &&
                    blobSha(p, f.size, [&](int64_t n) { seen += n; if (!cb(text, 0.3f * seen / total)) throw Cancelled(); }) == f.sha;
        if (!same) { need.push_back(f); bytes += f.size; }
    }
    // Cada archivo suelto es una conexión: con muchos cambios sale antes el zip entero
    if (bytes + (int64_t)need.size() * (3 << 19) >= total && need.size() > 3) return false;
    int64_t avail = freeSpace(lib.paths.root);
    if (avail >= 0 && avail < bytes + (16 << 20)) throw Error(T("No hay espacio en la SD para descargarlo"));

    // Primero se baja y comprueba todo aparte; hasta entonces no se toca el mod
    const std::string tmp = m.path + ".tmp";
    struct Clean { std::string p; ~Clean() { removeTree(p); } } clean{tmp};
    removeTree(tmp);
    int64_t got = 0;
    for (size_t i = 0, tries = 0; i < need.size();) try {
        auto& f = need[i];
        got = std::accumulate(need.begin(), need.begin() + i, (int64_t)0, [](int64_t a, auto& x) { return a + x.size; });
        const std::string o = tmp + "/" + f.path;
        mkdirs(o.substr(0, o.rfind('/')));
        Sha1 h;
        const std::string head = fmt("blob %lld", (long long)f.size);
        h.add(head.c_str(), head.size() + 1);
        std::string start;
        File w(o, "wb");
        httpGet(net, "https://raw.githubusercontent.com/" + repoPath(m.repo) + "/" + commit + "/" + encodePath(prefix + f.path), [&](const uint8_t* d, size_t n, int64_t) {
            if (start.size() < 23) start.append((const char*)d, std::min<size_t>(n, 23 - start.size()));
            w.write(d, n); h.add(d, n); got += n;
            if (!cb(fmt(T("Descargando cambios: %d de %d (%.1f MB)"), (int)i + 1, (int)need.size(), got / 1048576.0), 0.3f + 0.65f * (float)got / (bytes + 1))) throw Cancelled();
        });
        w.close();
        if (h.hex() != f.sha) throw Error(T("La descarga ha llegado dañada: ") + f.path);
        if (start == "version https://git-lfs") throw Error(T("usa Git LFS y GitHub no incluye esos archivos en la descarga (") + f.path + ")");
        i++; tries = 0;
    } catch (const Cancelled&) { throw; }
    catch (const std::exception&) { if (++tries == 3) throw; }      // un corte suelto no obliga a bajarlo todo
    // Si se corta a partir de aquí, la versión "?" hace que la próxima actualización lo repare
    auto mark = [&](const std::string& c) { std::string s = m.repo + "\n" + c + "\n"; writeFile(m.path + "/" + SourceFile, s.data(), s.size()); };
    mark("?");
    std::vector<std::string> keep;
    for (auto& f : all) keep.push_back(f.path);
    std::sort(keep.begin(), keep.end());
    int gone = 0;
    for (auto& f : here) if (f != SourceFile && !std::binary_search(keep.begin(), keep.end(), f)) {
        remove((m.path + "/" + f).c_str());
        gone++;
        for (size_t p = f.rfind('/'); p != std::string::npos && p; p = f.rfind('/', p - 1)) if (!listDir(m.path + "/" + f.substr(0, p)).empty() || rmdir((m.path + "/" + f.substr(0, p)).c_str())) break;
    }
    for (auto& f : need) {
        const std::string o = m.path + "/" + f.path;
        mkdirs(o.substr(0, o.rfind('/')));
        moveFile(tmp + "/" + f.path, o);
    }
    mark(commit);
    cb(text, 1);
    summary = need.empty() && !gone ? T("Ya tenías la última versión: no había nada que bajar.") : fmt(T("Solo se han bajado los cambios: %d archivo(s), %.1f MB."), (int)need.size(), bytes / 1048576.0);
    return true;
}

const Game* Github::install(const std::string& repo, const Progress& cb) {
    summary.clear();
    for (auto& m : lib.mods) if (same(m.repo, repo) && m.error.empty()) {
        const Mod old = m;
        bool done = false;
        try { done = installChanges(old, cb); }
        catch (const Cancelled&) { throw; }
        catch (const std::exception& e) { warnings.push_back(e.what()); }       // sin la lista de GitHub: se baja entero, como la primera vez
        if (done) { lib.save(); lib.load(); return lib.paths.g; }
        break;
    }
    std::string zip = lib.paths.root + "/download.zip";
    struct Clean { std::string p; ~Clean() { remove(p.c_str()); } } clean{zip};
    int64_t got = 0, avail = freeSpace(lib.paths.root);
    {
        File f(zip, "wb");
        httpGet(net, "https://codeload.github.com/" + repoPath(repo) + "/zip/" + repoRef(repo), [&](const uint8_t* d, size_t n, int64_t total) {
            got += n;
            if (got > 0xF0000000LL) throw Error(T("El mod es demasiado grande"));
            if (avail >= 0 && got * 2 + (32 << 20) > avail) throw Error(T("No hay espacio en la SD para descargarlo"));
            f.write(d, n);
            // GitHub no suele decir el tamano: la barra avanza de forma orientativa
            float v = total > 0 ? (float)got / total : 1 - 1 / (1 + got / 3e7f);
            if (!cb(fmt(T("Descargando %s (%.1f MB)"), repo.c_str(), got / 1048576.0), 0.7f * v)) throw Cancelled();
        });
        f.close();
    }
    std::string id = repo;      // cada rama es un mod distinto, en su carpeta
    for (size_t i = id.find('@'); i < id.size(); i++) if (id[i] == '/') id[i] = '_';
    const Game* of = lib.installZip(zip, id, repo, [&](const std::string&, float v) { return cb(T("Descomprimiendo ") + repo, 0.7f + 0.3f * v); });
    lib.save();
    lib.load();
    return of;
}
