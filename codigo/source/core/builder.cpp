#include "builder.h"
#include "hbl.h"
#include "bbs.h"
#include "kh1.h"
#include "kh2.h"
#include "zip.h"
#include <algorithm>
#include <cstring>
#include <unistd.h>

static const int64_t MaxPkg = 0xFFF00000;   // limite de FAT32

// ---------------------------------------------------------------- biblioteca

void Library::prepareFolders() {
    for (auto& d : {paths.mods(), paths.install(), paths.base(), paths.profiles()}) mkdirs(d);
    gameClean = !paths.game.empty() && !fileExists(paths.firstHed()) && !fileExists(paths.firstPkg());
    if (!keepOriginals()) removeTree(paths.kept());
    dropCopies();
}

void Library::load() {
    mods.clear();
    optional.clear();
    std::vector<Mod> found;
    // mods/<juego>/<mod> o, como en OpenKH, mods/<juego>/<autor>/<mod>
    for (auto& a : listDir(paths.mods())) {
        if (!a.isDir || endsWith(a.name, ".tmp")) continue;      // .tmp: descarga que se cortó
        std::string p = paths.mods() + "/" + a.name;
        if (isModFolder(p)) { found.push_back(loadMod(p, a.name, *paths.g)); continue; }
        for (auto& b : listDir(p))
            if (b.isDir && !endsWith(b.name, ".tmp") && isModFolder(p + "/" + b.name)) found.push_back(loadMod(p + "/" + b.name, a.name + "/" + b.name, *paths.g));
    }
    missing.clear();

    auto p = readLines(paths.activeProfile());
    profile = p.empty() ? "Principal" : p[0];
    // Lista suelta de versiones anteriores (o copiada del Mod Manager de PC): se importa al perfil activo
    bool import = fileExists(paths.enabledList());
    std::vector<std::string> on, opt;
    if (import) { on = readLines(paths.enabledList()); opt = readLines(paths.optionalList()); }
    else for (auto& l : readLines(profileFile(profile))) (l[0] == '?' ? opt : on).push_back(l[0] == '?' ? l.substr(1) : l);

    for (auto& id : on) {
        bool ok = false;
        for (auto& m : found)
            if (m.id == id) { if (!m.enabled) { m.enabled = true; mods.push_back(m); } ok = true; }
        if (!ok) missing.push_back(id);
    }
    for (auto& m : found) if (!m.enabled) mods.push_back(m);
    optional.insert(opt.begin(), opt.end());

    if (import || p.empty() || !fileExists(profileFile(profile))) {
        save();
        remove(paths.enabledList().c_str());
        remove(paths.optionalList().c_str());
    }
}

void Library::save() {
    if (profile.empty()) return;
    std::string s;
    for (auto& m : mods) if (m.enabled) s += m.id + "\n";
    for (auto& id : missing) s += id + "\n";
    for (auto& l : optional) s += "?" + l + "\n";
    mkdirs(paths.profiles());
    std::string f = profileFile(profile), n = profile + "\n";
    writeFile(f + ".tmp", s.data(), s.size());
    moveFile(f + ".tmp", f);
    writeFile(paths.activeProfile(), n.data(), n.size());
}

// ---------------------------------------------------------------- perfiles

static std::string cleanName(const std::string& s);

std::vector<Library::Profile> Library::profiles() const {
    std::vector<Profile> r;
    std::set<std::string> have;
    for (auto& m : mods) have.insert(m.id);
    for (auto& f : listDir(paths.profiles())) {
        if (f.isDir || !endsWith(f.name, ".txt")) continue;
        Profile p;
        p.name = f.name.substr(0, f.name.size() - 4);
        p.active = p.name == profile;
        for (auto& l : readLines(paths.profiles() + "/" + f.name)) {
            if (l[0] == '?') continue;
            if (!have.count(l)) { p.missing++; continue; }
            for (auto& m : mods) if (m.id == l) p.mods.push_back(m.title);
        }
        r.push_back(p);
    }
    return r;
}

void Library::useProfile(const std::string& name) {
    if (name == profile) return;
    if (!fileExists(profileFile(name))) throw Error(T("No existe el perfil ") + name);
    save();
    std::string n = name + "\n";
    writeFile(paths.activeProfile(), n.data(), n.size());
    load();
}

std::string Library::newProfileName(const std::string& n, const std::string& except) const {
    std::string c = cleanName(trim(n));
    for (size_t i = 0, k = 0; i < c.size(); i++) if (((uint8_t)c[i] & 0xC0) != 0x80 && ++k > 32) { c = trim(c.substr(0, i)); break; }
    for (auto& p : listDir(paths.profiles()))
        if (toLower(p.name) == toLower(c + ".txt") && p.name != except + ".txt") throw Error(T("Ya hay un perfil llamado ") + c);
    if (toLower(c) != toLower(except) && fileExists(profileFile(c))) throw Error(T("Ya hay un perfil llamado ") + c);
    return c;
}
std::string Library::createProfile(const std::string& name, const std::string& copyOf) {
    std::string n = newProfileName(name, "");
    Bytes b;
    if (!copyOf.empty()) { if (copyOf == profile) save(); b = readFile(profileFile(copyOf)); }
    writeFile(profileFile(n), b.data(), b.size());
    return n;
}
std::string Library::renameProfile(const std::string& from, const std::string& to) {
    std::string n = newProfileName(to, from);
    if (n == from) return n;
    // con paso intermedio, porque la SD no distingue mayusculas
    std::string tmp = paths.root + "/profile.tmp";
    moveFile(profileFile(from), tmp);
    moveFile(tmp, profileFile(n));
    if (from == profile) { profile = n; save(); }
    return n;
}
void Library::deleteProfile(const std::string& name) {
    if (name == profile) throw Error(T("Es el perfil activo. Cambia antes a otro."));
    remove(profileFile(name).c_str());
}

void Library::removeMod(const std::string& id) {
    for (auto& m : mods) if (m.id == id) { removeTree(m.path); break; }
    load();
    missing.erase(std::remove(missing.begin(), missing.end(), id), missing.end());
    save();
}

// ---------------------------------------------------------------- estado

namespace {
struct State {
    std::string hed;        // md5 del índice que generamos
    std::string base;       // md5 del índice original usado
    int64_t baseSize = 0;   // tamaño del pkg original usado
    bool ok = false;
};
State readState(const std::string& p) {
    State s;
    auto l = readLines(p);
    if (l.size() >= 3) { s.hed = l[0]; s.base = l[1]; s.baseSize = atoll(l[2].c_str()); s.ok = true; }
    return s;
}
std::string fileMd5(const std::string& p) { return hex(md5File(p)); }

void copyRange(File& in, File& out, int64_t n, const std::function<void(int64_t)>& tick) {
    Bytes buf(4 << 20);
    for (int64_t done = 0; done < n;) {
        size_t k = (size_t)std::min<int64_t>(n - done, buf.size());
        in.read(buf.data(), k);
        out.write(buf.data(), k);
        done += k;
        tick(done);
    }
}
}

InstallState Library::installState() const {
    std::string h = paths.firstHed(), p = paths.firstPkg();
    State s = readState(paths.state());
    if (!fileExists(h)) return s.ok && fileExists(p) ? InstallState::Incomplete : InstallState::None;
    if (!s.ok || fileMd5(h) != s.hed) return InstallState::Foreign;
    return fileExists(p) ? InstallState::Ours : InstallState::Incomplete;
}

std::string Library::signature() const {
    std::string s;
    for (auto& m : mods) if (m.enabled) {
        s += m.id + "\n" + m.commit + "\n";
        for (auto& o : optional) if (startsWith(o, (m.id + "|").c_str())) s += o + "\n";
    }
    return hex(md5(s));
}
void Library::markApplied(bool package) {
    std::string s = signature() + (package ? "\npkg\n" : "\n-\n");
    writeFile(paths.applied(), s.data(), s.size());
}
bool Library::upToDate() const {
    auto s = installState();
    auto l = readLines(paths.applied());
    if (s == InstallState::Incomplete) return false;
    if (l.size() < 2) return enabledCount() == 0 && s != InstallState::Ours;
    return l[0] == signature() && (l[1] != "pkg" || s == InstallState::Ours);
}

void Library::adoptForeign() {
    if (installState() != InstallState::Foreign) return;
    const std::string dir = paths.previous(), hed = std::string("/") + paths.g->first() + ".hed", pkg = std::string("/") + paths.g->first() + ".pkg";
    mkdirs(dir);
    if (hasPrevious()) {    // se guarda tambien la copia anterior, por si acaso
        mkdirs(dir + "/old");
        for (auto& e : {pkg, hed}) if (fileExists(dir + e)) moveFile(dir + e, dir + "/old" + e);
    }
    moveFile(paths.contents + hed, dir + hed);
    moveFile(paths.contents + pkg, dir + pkg);
    remove(paths.state().c_str());
}

static const char* const Own = "paquete instalado", * const Kept = "archivos guardados";

// Escribe al lado, comprueba lo escrito y solo entonces sustituye
void replaceChecked(const std::string& p, const Bytes& b) {
    std::string t = p + ".tmp";
    try {
        writeFile(t, b.data(), b.size());
        if (readFile(t) != b) throw Error(T("La tarjeta SD no ha guardado bien el archivo. No se ha cambiado nada."));
    } catch (...) { remove(t.c_str()); throw; }
    moveFile(t, p);
}

// Quita la copia del primer paquete original que guardaban las versiones 0.6.7 a 0.7.1, si ya no hace falta.
// Si estan todos los paquetes es que los puso el usuario, y no se tocan.
void Library::dropCopies() {
    std::string o = paths.base() + "/" + paths.g->first();
    if (!fileExists(o + ".hed") && !fileExists(o + ".pkg")) return;
    if (keepOriginals() && installState() != InstallState::Ours) return;       // es lo que queda tras quitar los mods
    for (size_t i = 1; i < paths.g->packages.size(); i++) if (fileExists(paths.base() + "/" + paths.g->packages[i] + ".pkg")) return;
    State s = readState(paths.state());
    if (installState() == InstallState::Ours && fileExists(o + ".hed") && fileMd5(o + ".hed") == s.base && fileSize(paths.firstPkg()) >= s.baseSize)
        replaceChecked(paths.original(), readFile(o + ".hed"));
    else if (!gameClean && !hasPrevious()) return;
    remove((o + ".hed").c_str());
    remove((o + ".pkg").c_str());
}

std::pair<std::string, std::string> Library::locate(const char* pk) const {
    std::vector<std::pair<std::string, std::string>> c;
    std::string n = std::string("/") + pk;
    if (!strcmp(pk, paths.g->first())) c.push_back({paths.previous() + n, "mod instalado a mano"});
    else c.push_back({paths.contents + n, "mod instalado a mano"});
    c.push_back({paths.base() + n, "copia en la SD"});
    if (!paths.game.empty()) c.insert(c.end() - (gameClean ? 1 : 0), {paths.game + n, "juego"});
    // Con nuestros mods puestos, el juego se lee ya modificado: el original esta al principio del paquete instalado
    auto own = [&] {
        if (strcmp(pk, paths.g->first()) || gameClean) return false;
        State s = readState(paths.state());
        return s.ok && fileExists(paths.original()) && fileMd5(paths.original()) == s.base && fileSize(paths.contents + n + ".pkg") >= s.baseSize;
    };
    for (auto& x : c) {
        if (x.second == "juego" && own()) break;
        if (fileExists(x.first + ".hed") && fileExists(x.first + ".pkg")) return x;
    }
    if (own()) return {paths.contents + n, Own};
    if (strcmp(pk, paths.g->first()) && keepOriginals() && fileExists(paths.kept() + n + ".hed")) return {paths.kept() + n, Kept};
    return {"", ""};
}

std::string Library::describeBase() {
    std::string s, missing;
    std::set<std::string> from;
    for (auto pk : paths.g->packages) {
        auto l = locate(pk);
        // Todavía sin apartar: lo hara el siguiente build
        if (!strcmp(pk, paths.g->first()) && installState() == InstallState::Foreign) l = {"x", "mod instalado a mano"};
        if (l.first.empty()) missing += (missing.empty() ? "" : ", ") + std::string(pk);
        else from.insert(T(l.second == Own ? "juego" : l.second.c_str()));
    }
    if (!missing.empty()) throw Error(T("No puedo leer el juego"));
    for (auto& f : from) s += (s.empty() ? "" : " + ") + f;
    return s;
}

std::vector<std::unique_ptr<Package>> Library::openBase() {
    std::vector<std::unique_ptr<Package>> r;
    for (auto pk : paths.g->packages) {
        auto l = locate(pk);
        if (l.first.empty())
            throw Error(T("No puedo leer el juego. Pulsa + en la lista de mods para ver cómo arreglarlo."));
        r.push_back(std::make_unique<Package>());
        if (l.second == Kept) r.back()->openKept(l.first + ".hed", l.first);
        else if (l.second == Own) r.back()->open(paths.original(), l.first + ".pkg", 128 * 1024, readState(paths.state()).baseSize);
        else r.back()->open(l.first + ".hed", l.first + ".pkg");
        if (r.size() == 1 && l.second == "juego" && !gameClean && !readState(paths.state()).ok) throw Error(T("Acabas de quitar los mods. Cierra la app y vuelve a abrirla con R sobre el icono de KINGDOM HEARTS para aplicar otros."));
        r.back()->label = pk;
    }
    // Si el romfs montado ya incluye nuestro parche, construir encima acumularia mods.
    State s = readState(paths.state());
    if (s.ok && hex(r[0]->hedMd5) == s.hed)
        throw Error(T("El juego se está leyendo con los mods ya puestos. Usa 'Quitar todos los mods', cierra la app y vuelve a abrirla."));
    return r;
}

// ---------------------------------------------------------------- choques

std::string Library::titleOf(const std::string& id) const {
    for (auto& m : mods) if (m.id == id) return m.title;
    return id;
}

// Identidad de un recurso HD: da igual mayusculas o que la textura sea .png o .dds
static std::string hdKey(const std::string& n) {
    std::string e = extensionOf(n), l = toLower(n);
    return e == ".png" || e == ".dds" ? l.substr(0, l.size() - 4) : l;
}

std::vector<Conflict> Library::conflicts() const {
    struct Owner { const Mod* mod; std::string source, shown; };
    std::map<std::string, Owner> live;      // "archivo del juego|parte" -> quien lo puso el ultimo
    std::map<std::pair<const Mod*, const Mod*>, std::vector<std::string>> hits;
    auto sameData = [](const std::string& a, const std::string& b) {
        int64_t n = fileSize(a);
        return !a.empty() && !b.empty() && n >= 0 && n == fileSize(b) && readFile(a) == readFile(b);
    };
    auto put = [&](const Mod* m, const std::string& key, const std::string& src, const std::string& shown) {
        auto it = live.find(key);
        if (it != live.end() && it->second.mod != m && !sameData(it->second.source, src)) hits[{m, it->second.mod}].push_back(shown);
        live[key] = {m, src, shown};
    };
    for (size_t i = mods.size(); i-- > 0;) {        // de menos a mas prioridad, como al compilar
        const Mod* m = &mods[i];
        if (!m->enabled || !m->error.empty() || !m->fits()) continue;
        for (auto& a : m->assets) {
            if ((!a.game.empty() && a.game != paths.g->id) || a.platform == "ps2" || (a.collectionOptional && !optionalOn(*m, a.name))) continue;
            if (isForeignMethod(a.method, *paths.g)) continue;
            std::vector<std::string> names = a.multi;
            names.insert(names.begin(), a.name);
            std::string src = a.source.empty() || a.source[0].type == "internal" ? "" : m->path + "/" + a.source[0].name;
            for (auto& n : names) {
                if (n.empty() || isScript(n)) continue;
                if (startsWith(n, "remastered/")) { put(m, hdKey(n), src, n); continue; }
                std::string g = startsWith(n, "raw/") ? n.substr(4) : n;
                if (a.method == "kh2msg" || a.method == "listpatch") continue;       // se suman a lo que cambien otros
                if (a.method == "binarc" || a.method == "bar") {
                    for (auto& s : a.source) if (s.method != "kh2msg" && s.method != "listpatch" && s.method != "binarc" && s.method != "bar") {
                        std::string part = s.name.empty() ? fmt("%d", s.index) : s.name;
                        put(m, g + "|" + part + "." + s.type, s.source.empty() ? "" : m->path + "/" + s.source[0].name, g + " > " + part + " (" + s.type + ")");
                    }
                    continue;
                }
                if (a.method == "kh1ardresource") {      // cada hueco de la lista de recursos es una parte
                    for (auto& s : a.source) try {
                        for (auto& x : readIndexedNames(readFile(m->path + "/" + s.name))) put(m, g + fmt("|%d", x.first), "", g + fmt(" > %d", x.first));
                    } catch (const std::exception&) {}      // ya avisará al aplicar
                    continue;
                }
                if (a.method == "bbsarc") {
                    for (auto& s : a.source) put(m, g + "|" + s.name, s.source.empty() ? "" : m->path + "/" + s.source[0].name, g + " > " + s.name);
                    continue;
                }
                // Un archivo entero pisa tambien lo que otros mods cambiaron dentro de el
                for (auto it = live.lower_bound(g + "|"); it != live.end() && startsWith(it->first, (g + "|").c_str());) {
                    if (it->second.mod != m && it->first != g + "|" && !sameData(it->second.source, src)) hits[{m, it->second.mod}].push_back(it->second.shown);
                    if (it->first == g + "|") ++it; else it = live.erase(it);
                }
                put(m, g + "|", src, g);
            }
        }
        for (auto& f : m->loose) put(m, ":" + toLower(f), m->path + "/" + f, f);
    }
    std::vector<Conflict> r;
    for (auto& h : hits) r.push_back({h.first.first->id, h.first.second->id, h.second});
    auto pos = [&](const std::string& id) { size_t i = 0; while (i < mods.size() && mods[i].id != id) i++; return i; };
    std::sort(r.begin(), r.end(), [&](auto& a, auto& b) { return std::make_pair(pos(a.winner), pos(a.loser)) < std::make_pair(pos(b.winner), pos(b.loser)); });
    return r;
}

// ---------------------------------------------------------------- compilacion

namespace {
struct Replacement {
    std::string original, raw;                  // rutas en la SD; vacío = no se toca
    std::map<std::string, std::string> hd;      // recurso HD -> ruta
};

void setHd(std::map<std::string, std::string>& hd, const std::string& name, const std::string& src) {
    for (auto it = hd.begin(); it != hd.end();) if (it->first != name && hdKey(it->first) == hdKey(name)) it = hd.erase(it); else ++it;
    hd[name] = src;
}

class Patcher {
public:
    Patcher(Library& l, std::vector<std::unique_ptr<Package>>& b, BuildResult& r) : lib(l), base(b), res(r) {}
    std::map<std::string, Replacement> files;

    const HedEntry* find(const std::string& name, Package** pk) {
        Md5 m = md5(name);
        for (auto& p : base) if (auto* e = p->find(m)) { *pk = p.get(); return e; }
        return nullptr;
    }
    bool inGame(const std::string& n) { Package* p; return find(n, &p) || (files.count(n) && !files[n].original.empty()); }
    void warn(const std::string& s) {
        if (std::find(res.warnings.begin(), res.warnings.end(), s) == res.warnings.end()) res.warnings.push_back(s);
    }

    bool apply(const Mod& m) {
        int used = 0;
        for (auto& a : m.assets) {
            if (!a.game.empty() && a.game != lib.paths.g->id) continue;
            if (a.collectionOptional && !lib.optionalOn(m, a.name)) continue;
            if (a.platform == "ps2") continue;
            std::vector<std::string> names = a.multi;
            names.insert(names.begin(), a.name);
            for (auto& n : names) {
                if (n.empty()) continue;
                try { used += one(m, a, n); }
                catch (const Cancelled&) { throw; }
                catch (const std::exception& e) { warn(m.title + ": " + n + ": " + e.what()); }
            }
        }
        return used > 0;
    }

private:
    Library& lib;
    std::vector<std::unique_ptr<Package>>& base;
    BuildResult& res;
    int spill = 0;

    std::string sourcePath(const Mod& m, const AssetFile& a) {
        if (a.source.empty()) throw Error(T("no tiene 'source'"));
        return own(m, a.source[0].name);
    }
    std::string own(const Mod& m, const std::string& n) {
        if (!safeRelative(n)) throw Error(T("ruta no permitida: ") + n);
        std::string p = m.path + "/" + n;
        if (!fileExists(p)) throw Error(T("el mod no contiene ") + n);
        return p;
    }
    // Contenido actual (con los mods ya aplicados) de un archivo del juego
    Bytes current(const std::string& name) {
        auto it = files.find(name);
        if (it != files.end() && !it->second.original.empty()) return readFile(it->second.original);
        return gameData(name);
    }
    Bytes gameData(const std::string& name) {
        Package* pk;
        auto* e = find(name, &pk);
        if (!e) throw Error(T("no existe en el juego: ") + name);
        return pk->read(*e).original();
    }
    std::string store(const Bytes& b) {
        std::string p = lib.paths.work() + fmt("/%05d.bin", spill++);
        writeFile(p, b.data(), b.size());
        return p;
    }

    Bytes patch(const Mod& m, const AssetFile& a, const Bytes& in) {
        if (a.method == "bbsarc") {
            std::vector<ArcEntry> es;
            if (isArc(in)) es = readArc(in);
            for (auto& s : a.source) {
                auto it = std::find_if(es.begin(), es.end(), [&](auto& e) { return e.name == s.name; });
                if (it == es.end()) { ArcEntry e; e.name = s.name; es.push_back(e); it = es.end() - 1; }
                else if (it->directory) throw Error(T("no se puede modificar un enlace dentro del .arc: ") + s.name);
                it->data = patch(m, s, it->data);
            }
            return writeArc(es);
        }
        if (a.method == "kh1ardresource") {
            Bytes b = in;
            for (auto& s : a.source) {
                patchArdNames(b, readIndexedNames(readFile(own(m, s.name))));
            }
            return b;
        }
        if (a.method == "binarc" || a.method == "bar") {
            Bar bar;
            if (isBar(in)) bar = readBar(in); else bar.motionset = a.motionset;
            for (auto& s : a.source) {
                int type = barType(s.type);
                if (type < 0) throw Error(T("tipo de BAR desconocido: ") + s.type);
                size_t i = bar.entries.size();
                if (!s.name.empty()) { for (i = 0; i < bar.entries.size(); i++) if (bar.entries[i].name == s.name && bar.entries[i].type == type) break; }
                else if (s.index >= 0 && s.index < (int)bar.entries.size()) i = s.index;
                if (i == bar.entries.size()) { BarEntry e; e.name = s.name; e.type = type; bar.entries.push_back(e); }
                bar.entries[i].data = patch(m, s, bar.entries[i].data);
            }
            return writeBar(bar);
        }
        if (a.method == "kh2msg") {
            Bytes b = in;
            for (auto& s : a.source) b = patchMessages(b, readFile(own(m, s.name)), s.language);
            return b;
        }
        if (a.method == "listpatch") {
            Bytes b = in;
            for (auto& s : a.source) {
                if (!knownList(s.type)) throw Error(T("tabla no admitida: ") + s.type);
                b = patchList(b, s.type, readFile(own(m, s.name)));
            }
            return b;
        }
        if (a.method == "imd" || a.method == "imgd") return makeImgd(readFile(sourcePath(m, a)), !a.source.empty() && a.source[0].swizzled);
        if (a.method == "imz" || a.method == "imgz") {
            std::vector<std::pair<int, Bytes>> v;
            for (auto& s : a.source) v.push_back({s.index, makeImgd(readFile(own(m, s.name)), s.swizzled)});
            return patchImgz(in, v);
        }
        if (a.method == "fac") {
            std::vector<Bytes> v;
            for (auto& s : a.source) v.push_back(makeImgd(readFile(own(m, s.name)), s.swizzled));
            return joinFac(v);
        }
        if (isForeignMethod(a.method, *lib.paths.g)) throw Error(T("la app no admite el método ") + a.method);
        if (!a.source.empty() && a.source[0].type == "internal") return gameData(a.source[0].name);
        return readFile(sourcePath(m, a));      // copy, y lo desconocido tambien (como OpenKH)
    }

    bool one(const Mod& m, const AssetFile& a, const std::string& name) {
        if (isScript(name)) return false;             // ya se avisa en la ficha del mod
        if (!safeRelative(name)) throw Error(T("ruta no permitida"));
        if (a.required && !inGame(name)) return false;

        if (startsWith(name, "raw/")) { files[name.substr(4)].raw = sourcePath(m, a); return true; }
        if (startsWith(name, "remastered/")) {
            // remastered/<archivo del juego>/<recurso HD, que puede llevar carpetas>
            std::string rest = name.substr(11);
            for (size_t p = rest.rfind('/'); p != std::string::npos && p > 0; p = rest.rfind('/', p - 1)) {
                std::string g = rest.substr(0, p);
                if (inGame(g)) { setHd(files[g].hd, rest.substr(p + 1), sourcePath(m, a)); return true; }
            }
            // Puede que el archivo lo añada otra entrada del mismo mod: se resuelve al escribir
            size_t p = rest.rfind('/');
            if (p == std::string::npos) throw Error(T("ruta de recurso HD incompleta"));
            setHd(files[rest.substr(0, p)].hd, rest.substr(p + 1), sourcePath(m, a));
            return true;
        }
        std::string src;
        if (a.method == "bbsarc" || a.method == "kh1ardresource" || a.method == "binarc" || a.method == "bar" || a.method == "kh2msg" || a.method == "listpatch" || a.method == "imz" || a.method == "imgz") {
            if (!inGame(name)) {
                // En KH2 los mods repiten el archivo para cada idioma y región, y ninguna versión los lleva todos
                if (!a.multi.empty()) return false;
                for (const char* r : {"/jp/", "/us/", "/it/", "/sp/", "/gr/", "/fr/", "/fm/", "/uk/"}) if (name.find(r) != std::string::npos && lib.paths.g == findGame("kh2")) return false;
                throw Error(T("no existe en el juego"));
            }
            src = store(patch(m, a, current(name)));
        } else if (a.method == "imd" || a.method == "imgd" || a.method == "fac") {
            src = store(patch(m, a, {}));
        } else if (isForeignMethod(a.method, *lib.paths.g) || (!a.source.empty() && a.source[0].type == "internal")) {
            src = store(patch(m, a, {}));
        } else src = sourcePath(m, a);
        auto& f = files[name];
        f.original = src;
        f.raw.clear();                          // gana el ultimo mod aplicado
        return true;
    }
};

const std::string* findHd(std::map<std::string, std::string>& hd, const std::string& name, std::string& used) {
    auto it = hd.find(name);
    if (it == hd.end()) for (auto i = hd.begin(); i != hd.end(); ++i) if (toLower(i->first) == toLower(name)) { it = i; break; }
    auto image = [](const std::string& n) { std::string e = extensionOf(n); return e == ".png" || e == ".dds"; };
    if (it == hd.end() && image(name))      // la misma textura en otro formato (.png por .dds)
        for (auto i = hd.begin(); i != hd.end(); ++i)
            if (image(i->first) && toLower(stemOf(i->first)) == toLower(stemOf(name)) && i->first.find('/') == name.find('/')) { it = i; break; }
    if (it == hd.end()) return nullptr;
    used = it->first;
    return &it->second;
}
void setName(RemEntry& e, const std::string& n) {
    if (n.size() > 31) throw Error(T("nombre de recurso HD demasiado largo: ") + n);
    memset(e.name, 0, 32);
    memcpy(e.name, n.data(), n.size());
}

// Construye y escribe un archivo del juego. Devuelve bytes escritos.
int32_t writeAsset(File& out, int64_t pos, const std::string& name, Replacement& r, Package* pk, const HedEntry* e, int32_t& actual, BuildResult& res, const Game& g) {
    const bool bbs = !strcmp(g.id, "bbs"), kh2 = !strcmp(g.id, "kh2");
    if (!r.raw.empty() && r.original.empty() && r.hd.empty()) {
        Bytes b = readFile(r.raw);
        actual = rd<int32_t>(b, 0);
        b.resize(align16(b.size()), 0xCD);
        out.write(b.data(), b.size());
        return (int32_t)b.size();
    }
    Asset a;
    if (e) a = pk->read(*e);
    else if (r.original.empty()) throw Error(T("no existe en el juego"));
    else a.header = {0, 0, 0, -1};

    EgsKey oldKey(a.header);
    AssetHeader h = a.header;
    Bytes body = a.rawOriginal;
    body.resize(align16(body.size()), 0xCD);
    std::vector<RemEntry> rem = a.rem;
    std::vector<int> src(rem.size());           // índice del recurso original; -1 = nuevo
    for (size_t i = 0; i < src.size(); i++) src[i] = i;

    bool changed = !r.original.empty();
    Bytes now;
    if (changed) {
        now = readFile(r.original);
        if (now.size() > 0x7fffff00) throw Error(T("archivo demasiado grande"));
        Bytes old = e ? a.original() : Bytes();
        std::vector<TextureSlot> table = bbs ? takeTextureTable(now) : std::vector<TextureSlot>();
        std::vector<int32_t> tex = bbs ? scanTextures(now) : std::vector<int32_t>();
        if (!table.empty()) {
            // El archivo dice donde va cada textura: manda sobre lo que se pueda deducir
            std::vector<RemEntry> list; std::vector<int> from;
            for (auto& t : table) {
                RemEntry n{}; int k = -1; std::string used;
                for (size_t i = 0; i < rem.size(); i++) if (toLower(rem[i].str()) == toLower(t.name)) { k = i; n = rem[i]; }
                if (k < 0) {
                    if (!findHd(r.hd, t.name, used)) { res.warnings.push_back(name + T(": falta el recurso HD ") + t.name); continue; }
                    setName(n, t.name);
                }
                n.originalOffset = t.offset;
                list.push_back(n); from.push_back(k);
            }
            rem = list; src = from;
        } else if (rem.empty() && !r.hd.empty() && r.hd.size() == tex.size()) {
            // Archivo nuevo con sus texturas HD: el juego las lista por nombre, en orden de aparicion
            for (auto& x : r.hd) { RemEntry n{}; setName(n, x.first); n.originalOffset = tex[rem.size()]; rem.push_back(n); src.push_back(-1); }
        } else if (kh2) {
            // Cada recurso sigue a su textura, que se reconoce por el número del final del nombre: -3.dds, US_menu_2ld3.png...
            std::vector<int32_t> was, slots;
            try { was = scanKh2(name, old); slots = scanKh2(name, now); } catch (const std::exception&) { was.clear(); slots.clear(); }    // no se entiende: se queda como estaba
            auto number = [](const std::string& n) {
                size_t e = n.rfind('.'), p = e;
                if (e == std::string::npos || n.find('/') != std::string::npos) return -1;
                while (p && isdigit((uint8_t)n[p - 1])) p--;
                return p == e || e - p > 6 ? -1 : atoi(n.c_str() + p);
            };
            for (size_t i = 0; i < rem.size() && !slots.empty();) {
                int k = number(rem[i].str());
                // Lo que el juego añade a la posición (marcas y desplazamientos pequeños) se conserva
                int32_t extra = k >= 0 && k < (int)was.size() ? rem[i].originalOffset - was[k] : 0;
                if (k < 0 || k >= (int)was.size() || rem[i].originalOffset == -1 || (extra & 0x1fffffff) > 15) { i++; continue; }
                if (k >= (int)slots.size() || slots[k] == -1) { rem.erase(rem.begin() + i); src.erase(src.begin() + i); }      // esa textura ya no existe
                else rem[i++].originalOffset = slots[k] + extra;
            }
            // Las que trae el mod y no estaban
            std::vector<std::string> files;
            for (auto& x : r.hd) files.push_back(x.first);
            std::stable_sort(files.begin(), files.end(), [&](auto& a, auto& b) { return number(a) < number(b); });
            for (auto& f : files) {
                bool there = false;
                for (auto& x : rem) there |= hdKey(x.str()) == hdKey(f);
                if (there || slots.empty()) continue;
                int k = number(f);
                RemEntry n{};
                if (k >= 0 && k < (int)slots.size() && slots[k] != -1) n.originalOffset = slots[k];
                else if (k < 0 && std::count(slots.begin(), slots.end(), -1)) n.originalOffset = -1;        // un sonido
                else continue;
                // Una textura para todos los idiomas sustituye a las que había para cada uno
                for (size_t i = 0; k >= 0 && i < rem.size();) {
                    if (number(rem[i].str()) == k && rem[i].originalOffset == n.originalOffset) { rem.erase(rem.begin() + i); src.erase(src.begin() + i); }
                    else i++;
                }
                setName(n, f);
                rem.push_back(n); src.push_back(-1);
            }
        } else if (bbs) {       // en los demás juegos cada recurso conserva su posición, como hace OpenKH
            for (size_t i = 0; i < rem.size();) {
                int32_t o = remapTexture(old, now, rem[i].originalOffset);
                if (o < 0) { rem.erase(rem.begin() + i); src.erase(src.begin() + i); }  // esa textura ya no existe
                else rem[i++].originalOffset = o;
            }
        }
        h.decompressed = (int32_t)now.size();
        h.remastered = (int32_t)rem.size();
        body = packBlob(now, h.compressed);
    }
    EgsKey key(h);
    bool rekey = memcmp(key.x, oldKey.x, 16) != 0;
    if (changed && h.compressed > -2) key.apply(body);

    // Cabeceras
    std::set<std::string> usedNames;
    int64_t offset = (int64_t)rem.size() * 48 + 16 + h.decompressed;
    std::vector<Bytes> blobs(rem.size());
    int32_t total = (int32_t)(16 + rem.size() * 48 + body.size());
    for (size_t i = 0; i < rem.size(); i++) {
        std::string used;
        const std::string* p = findHd(r.hd, rem[i].str(), used);
        if (p) {
            Bytes d = readFile(*p);
            usedNames.insert(used);
            if (used != rem[i].str() && toLower(used) != toLower(rem[i].str())) setName(rem[i], used);
            rem[i].compressed = extensionOf(used) == ".png" ? -1 : (src[i] < 0 || rem[i].compressed >= 0 ? 0 : rem[i].compressed);
            rem[i].decompressed = (int32_t)d.size();
            blobs[i] = packBlob(d, rem[i].compressed);
            if (rem[i].compressed > -2) key.apply(blobs[i]);
            res.hd++;
        } else {
            blobs[i] = pk->readRem(a, src[i]);
            if (rekey && rem[i].compressed > -2) { oldKey.apply(blobs[i]); key.apply(blobs[i]); }
        }
        if (offset > 0x7fffffff) throw Error(T("demasiados recursos HD"));
        rem[i].offset = (int32_t)offset;
        offset += rem[i].decompressed;
        total += (int32_t)blobs[i].size();
    }
    for (auto& x : r.hd) if (!usedNames.count(x.first)) res.warnings.push_back(name + T(": el juego no usa el recurso HD ") + x.first + T("; se omite"));
    if (!changed && usedNames.empty()) throw Error(T("ningún recurso HD coincide"));

    out.seek(pos);          // `out` puede ser tambien de donde se acaba de leer
    out.write(&h, 16);
    if (!rem.empty()) out.write(rem.data(), rem.size() * 48);
    out.write(body.data(), body.size());
    for (auto& b : blobs) out.write(b.data(), b.size());
    actual = h.decompressed;
    return total;
}
}

BuildResult Library::build(const Progress& cb, bool fromScratch) {
    BuildResult res;
    auto step = [&](const std::string& s, float v) { if (!cb(s, v)) throw Cancelled(); };
    step(T("Preparando..."), 0);
    save();
    mkdirs(paths.contents);
    const bool adopted = installState() == InstallState::Foreign;
    adoptForeign();

    std::string clash;
    for (auto& c : conflicts()) {
        res.warnings.push_back(fmt(T("%s y %s cambian lo mismo en %d archivo(s): se usa %s"), titleOf(c.winner).c_str(), titleOf(c.loser).c_str(), (int)c.files.size(), titleOf(c.winner).c_str()));
        clash += T("\nChoque: gana ") + titleOf(c.winner) + T(", pierde ") + titleOf(c.loser) + "\n";
        for (auto& f : c.files) clash += "  " + f + "\n";
    }
    std::vector<const Mod*> on;
    for (auto& m : mods) if (m.enabled && m.error.empty() && m.fits()) on.push_back(&m);
    for (auto& m : mods) if (m.enabled && !m.error.empty()) res.warnings.push_back(m.title + ": " + m.error);
    if (on.empty()) { restore(); return res; }
    bool anyAsset = false;
    for (auto* m : on) for (auto& a : m->assets) anyAsset |= !isScript(a.name);
    if (!anyAsset) {        // solo archivos sueltos: no hace falta tocar los pkg
        restorePackage();
        deploy(on, res, cb);
        res.mods = (int)on.size();
        markApplied(false);
        step(T("Listo"), 1);
        return res;
    }

    std::vector<std::unique_ptr<Package>> base;
    try { base = openBase(); }
    catch (...) { if (adopted) restorePackage(); throw; }       // deja puesto el mod que ya habia
    {
        std::string who;
        for (auto* m : on) {
            bool lacks = false;
            for (auto& n : gameFiles(*m, false)) {
                Md5 k = md5(n);
                for (auto& q : base) if (auto* e = q->find(k)) { lacks |= !q->has(*e); break; }
            }
            if (lacks) who += (who.empty() ? "" : ", ") + m->title;
        }
        if (!who.empty()) {
            if (adopted) restorePackage();      // deja puesto el mod que ya habia
            throw NeedGame(T("Falta leer del juego los archivos que usa: ") + who + T(". Abre la app una vez con R sobre el icono de KINGDOM HEARTS y vuelve a pulsar +. No se ha cambiado nada."));
        }
    }
    keepUsed(base, cb);
    removeTree(paths.work());
    mkdirs(paths.work());
    struct Clean { std::string p; ~Clean() { removeTree(p); } } clean{paths.work()};

    // 1. Resolver que archivos cambian. El primero de la lista manda, asi que se aplica el ultimo.
    Patcher p(*this, base, res);
    for (size_t i = on.size(); i-- > 0;) {
        step(T("Leyendo ") + on[i]->title, 0.05f + 0.15f * (on.size() - 1 - i) / on.size());
        if (p.apply(*on[i]) || !on[i]->loose.empty()) res.mods++;
        else p.warn(on[i]->title + T(": no aporta ningún archivo que funcione en Switch"));
    }
    if (p.files.empty()) throw Error(T("Los mods activados no cambian ningún archivo de este juego en Switch.") + (res.warnings.empty() ? "" : " " + res.warnings[0]));

    // 2. Punto de partida: copia integra del pkg original, a la que se añaden los cambios al final
    Package& first = *base[0];
    std::string pkgOut = paths.firstPkg(), hedOut = paths.firstHed();
    State st = readState(paths.state());
    bool reuse = !fromScratch && st.ok && st.base == hex(first.hedMd5) && st.baseSize == first.pkgSize && fileSize(pkgOut) >= first.pkgSize;
    std::string target = reuse ? pkgOut : pkgOut + ".tmp";
    int64_t need = (reuse ? 0 : first.pkgSize) + (64 << 20), avail = freeSpace(paths.contents);
    if (avail >= 0 && avail < need) throw Error(fmt(T("Falta espacio en la SD: hacen falta %d MB libres."), (int)(need >> 20)));

    const bool own = reuse && first.pkgPath == pkgOut;      // se lee y se escribe el mismo archivo
    if (!fileExists(paths.original()) || fileMd5(paths.original()) != hex(first.hedMd5)) replaceChecked(paths.original(), readFile(first.hedPath));

    std::vector<HedEntry> hed = first.entries;
    std::map<Md5, size_t> index;
    for (size_t i = 0; i < hed.size(); i++) index.emplace(hed[i].name, i);

    try {
        File out;
        if (reuse) {
            remove(hedOut.c_str());     // sin .hed propio el juego usa el suyo, que sigue siendo válido con este pkg
            if (own) first.share(&out);
            out.open(target, "r+b");
            out.truncate(first.pkgSize);
        } else {
            out.open(target, "wb");
            File in(first.pkgPath, "rb");
            copyRange(in, out, first.pkgSize, [&](int64_t d) { step(T("Copiando el paquete original"), 0.2f + 0.4f * d / first.pkgSize); });
        }
        int64_t pos = first.pkgSize;
        out.seek(pos);
        if (pos & 15) { uint8_t z[16] = {}; out.write(z, 16 - (pos & 15)); pos = align16(pos); }
        std::vector<std::string> done;
        size_t n = 0;
        for (auto& f : p.files) {
            step(T("Escribiendo ") + f.first, 0.6f + 0.3f * n++ / p.files.size());
            Package* pk = nullptr;
            const HedEntry* e = p.find(f.first, &pk);
            HedEntry ne{md5(f.first), pos, 0, 0};
            try { ne.dataLength = writeAsset(out, pos, f.first, f.second, pk, e, ne.actualLength, res, *paths.g); }
            catch (const std::exception& ex) {
                p.warn(f.first + ": " + ex.what());
                out.seek(pos);          // descarta lo que hubiera a medias
                continue;
            }
            pos += ne.dataLength;
            if (pos > MaxPkg) throw Error(T("El paquete supera los 4 GB. Desactiva algún mod."));
            auto it = index.find(ne.name);
            if (it == index.end()) { index.emplace(ne.name, hed.size()); hed.push_back(ne); } else hed[it->second] = ne;
            (e ? res.replaced : res.added)++;
            done.push_back(f.first);
        }
        if (done.empty()) throw Error(T("No se ha podido aplicar ningún archivo. Mira log.txt."));
        out.seek(pos);
        out.truncate(pos);
        out.close();
        first.share(nullptr);           // cerrado: ya no se lee mas y puede que haya que sustituirlo

        // 3. Comprobar lo escrito antes de activarlo
        std::string hedTmp = hedOut + ".tmp";
        writeFile(hedTmp, hed.data(), hed.size() * sizeof(HedEntry));
        {
            Package chk;
            chk.open(hedTmp, target);
            n = 0;
            for (auto& name : done) {
                step(T("Comprobando"), 0.9f + 0.09f * n++ / done.size());
                auto* e = chk.find(md5(name));
                Asset a = chk.read(*e);
                if ((int32_t)a.original().size() != e->actualLength) throw Error(T("La comprobación ha fallado en ") + name);
                EgsKey k(a.header);
                for (size_t i = 0; i < a.rem.size(); i++) decodeBlob(chk.readRem(a, i), a.rem[i].compressed, a.rem[i].decompressed, k);
            }
        }
        // 4. Activar. El estado se guarda antes para reconocer siempre el resultado como nuestro.
        std::string s = hex(md5(hed.data(), hed.size() * sizeof(HedEntry))) + "\n" + hex(first.hedMd5) + "\n" + fmt("%lld\n", (long long)first.pkgSize);
        remove(hedOut.c_str());
        writeFile(paths.state(), s.data(), s.size());
        if (!reuse) moveFile(target, pkgOut);
        moveFile(hedTmp, hedOut);
    } catch (...) {
        if (!reuse) remove(target.c_str());
        remove((hedOut + ".tmp").c_str());
        throw;
    }

    deploy(on, res, cb);
    markApplied(true);
    dropCopies();
    std::string log = fmt(T("%d mods, %d archivos cambiados, %d nuevos, %d recursos HD, %d archivos en atmosphere\n"), res.mods, res.replaced, res.added, res.hd, res.loose);
    for (auto& f : p.files) log += "  " + f.first + "\n";
    if (!res.warnings.empty()) log += T("\nAvisos:\n");
    for (auto& w : res.warnings) log += "  " + w + "\n";
    log += clash;
    writeFile(paths.log(), log.data(), log.size());
    step(T("Listo"), 1);
    return res;
}

void Library::restore() {
    BuildResult r;
    restorePackage();
    deploy({}, r, [](const std::string&, float) { return true; });
    remove(paths.applied().c_str());
}

// Archivos sueltos de los mods (subsdk, .ips, romfs). deployed.txt guarda "<md5> <b|-> <ruta>";
// "b" indica que habia un archivo anterior, guardado en previous/files para devolverlo.
static bool isConfig(const std::string& p) {
    std::string e = extensionOf(p);
    return p.find("/romfs/") != std::string::npos && (e == ".txt" || e == ".ini" || e == ".cfg" || e == ".json" || e == ".toml");
}
static void copyFile(const std::string& from, const std::string& to) {
    mkdirs(to.substr(0, to.rfind('/')));
    {
        File in(from, "rb"), out(to + ".tmp", "wb");
        int64_t n = in.size();
        in.seek(0);
        copyRange(in, out, n, [](int64_t) {});
        out.close();
    }
    moveFile(to + ".tmp", to);
}
static void moveInto(const std::string& from, const std::string& to) { mkdirs(to.substr(0, to.rfind('/'))); moveFile(from, to); }

void Library::deploy(const std::vector<const Mod*>& on, BuildResult& res, const Progress& cb) {
    struct Entry { std::string md5; bool backup = false; };
    std::map<std::string, Entry> old, now;
    for (auto& l : readLines(paths.deployed())) if (l.size() > 35) old[l.substr(35)] = {l.substr(0, 32), l[33] == 'b'};
    std::map<std::string, std::pair<std::string, const Mod*>> want;    // destino -> origen
    for (size_t i = on.size(); i-- > 0;)
        for (auto& f : on[i]->loose) {
            want[f] = {on[i]->path + "/" + f, on[i]};
        }
    if (old.empty() && want.empty()) return;
    if (paths.sd.empty()) { if (!want.empty()) res.warnings.push_back(T("Los archivos de atmosphere no se han instalado")); return; }
    std::string bak = paths.previous() + "/files/", sd = paths.sd + "/";
    auto store = [&](const std::map<std::string, Entry>& m) {
        std::string s;
        for (auto& e : m) s += e.second.md5 + " " + (e.second.backup ? "b " : "- ") + e.first + "\n";
        writeFile(paths.deployed(), s.data(), s.size());
    };
    // 1. Quitar lo que ya no lleva ningun mod
    now = old;
    for (auto& o : old) {
        if (want.count(o.first)) continue;
        std::string t = sd + o.first;
        if (fileExists(t)) {
            if (fileMd5(t) == o.second.md5) remove(t.c_str());
            else moveInto(t, isConfig(o.first) ? paths.saved() + "/" + o.first : paths.previous() + "/changed/" + o.first);   // lo cambio el usuario
        }
        if (o.second.backup && fileExists(bak + o.first)) moveInto(bak + o.first, t);
        now.erase(o.first);
        store(now);
        for (std::string d = t.substr(0, t.rfind('/')); d.size() > paths.sd.size() + 30; d = d.substr(0, d.rfind('/')))
            if (!listDir(d).empty() || rmdir(d.c_str())) break;     // carpetas que quedan vacias
    }
    // 2. Poner lo nuevo
    size_t i = 0;
    for (auto& w : want) {
        if (!cb(T("Instalando ") + w.first, 0.97f + 0.03f * i++ / want.size())) throw Cancelled();
        std::string t = sd + w.first, m = fileMd5(w.second.first);
        auto o = old.find(w.first);
        bool ours = o != old.end(), there = fileExists(t);
        Entry e{m, ours && o->second.backup};
        std::string cur = there ? fileMd5(t) : "";
        if (isConfig(w.first)) {
            // Los ajustes del usuario mandan sobre los del mod
            if (!there && fileExists(paths.saved() + "/" + w.first)) { moveInto(paths.saved() + "/" + w.first, t); now[w.first] = e; store(now); res.loose++; continue; }
            if (there && (!ours || cur != o->second.md5)) { if (!ours) { copyFile(t, bak + w.first); e.backup = true; } now[w.first] = e; store(now); res.loose++; continue; }
        }
        if (there && !ours) {
            moveInto(t, bak + w.first);
            e.backup = true;
            cur.clear();
        }
        now[w.first] = e;
        store(now);         // antes de escribir: si se corta, se sabra que es nuestro
        if (cur != m) copyFile(w.second.first, t);
        res.loose++;
    }
}

void Library::restorePackage() {
    auto s = installState();
    if (s == InstallState::Foreign) return;
    remove(paths.firstHed().c_str());
    // Si se guardan los originales, el paquete se recorta y se aparta en vez de borrarlo: asi se pueden poner otros mods sin leer el juego
    State st = readState(paths.state());
    std::string pkg = paths.firstPkg(), o = paths.base() + "/" + paths.g->first(), old = paths.previous() + "/" + paths.g->first();
    if (s != InstallState::None && keepOriginals() && !hasPrevious() && !fileExists(o + ".hed") && fileExists(paths.original()) && fileMd5(paths.original()) == st.base && fileSize(pkg) >= st.baseSize) {
        mkdirs(paths.base());
        moveFile(pkg, o + ".pkg");
        { File f(o + ".pkg", "r+b"); f.truncate(st.baseSize); f.close(); }
        Bytes h = readFile(paths.original());
        writeFile(o + ".hed", h.data(), h.size());
    } else if (s != InstallState::None) remove(pkg.c_str());
    remove(paths.state().c_str());
    if (hasPrevious()) {
        mkdirs(paths.contents);
        moveFile(old + ".pkg", pkg);
        moveFile(old + ".hed", paths.firstHed());
    }
}

std::vector<std::string> Library::gameFiles(const Mod& m, bool all) const {
    std::vector<std::string> r;
    std::function<void(const AssetFile&)> inner = [&](const AssetFile& a) {
        for (auto& s : a.source) { if (s.type == "internal") r.push_back(s.name); inner(s); }
    };
    for (auto& a : m.assets) {
        if ((!a.game.empty() && a.game != paths.g->id) || a.platform == "ps2" || (!all && a.collectionOptional && !optionalOn(m, a.name))) continue;
        inner(a);
        std::vector<std::string> names = a.multi;
        names.push_back(a.name);
        for (auto& n : names) {
            if (n.empty() || startsWith(n, "raw/")) continue;
            if (!startsWith(n, "remastered/")) { r.push_back(n); continue; }
            for (size_t p = n.rfind('/'); p != std::string::npos && p > 10; p = n.rfind('/', p - 1)) r.push_back(n.substr(11, p - 11));
        }
    }
    return r;
}

// Con el juego a mano y si el usuario lo ha pedido, guarda en la SD los originales que usan los mods instalados (activos o no). Asi se puede volver a
// aplicar, actualizar o cambiar de perfil sin leer el juego. Lo que ya no usa ningun mod se borra.
void Library::keepUsed(std::vector<std::unique_ptr<Package>>& base, const Progress& cb) {
    if (!keepOriginals()) return;
    std::map<Md5, std::pair<Package*, const HedEntry*>> want;
    for (auto& m : mods) if (m.error.empty() && m.fits())
        for (auto& n : gameFiles(m, true)) {
            Md5 k = md5(n);
            for (auto& p : base) if (auto* e = p->find(k)) { want[k] = {p.get(), e}; break; }
        }
    for (size_t i = 1; i < base.size(); i++) {
        Package& p = *base[i];
        if (locate(p.label.c_str()).second != "juego") continue;
        std::string dir = paths.kept() + "/" + p.label, hed = dir + ".hed";
        Bytes now = readFile(p.hedPath);
        if (!fileExists(hed) || readFile(hed) != now) { removeTree(dir); remove(hed.c_str()); }     // el juego se ha actualizado
        mkdirs(dir);
        std::set<std::string> names;
        std::vector<const HedEntry*> todo;
        int64_t bytes = 0;
        for (auto& w : want) if (w.second.first == &p) {
            std::string f = Package::keptFile(dir, *w.second.second);
            names.insert(f);
            if (fileSize(f) != w.second.second->dataLength) { todo.push_back(w.second.second); bytes += w.second.second->dataLength; }
        }
        for (auto& f : listDir(dir)) if (!names.count(dir + "/" + f.name)) remove((dir + "/" + f.name).c_str());
        int64_t avail = freeSpace(paths.root);
        if (avail >= 0 && avail < bytes + (512 << 20)) continue;    // con poco sitio se sigue leyendo del juego
        for (size_t k = 0; k < todo.size(); k++) {
            if (!cb(T("Guardando los originales que usan tus mods"), 0.05f + 0.04f * (i - 1 + (float)k / todo.size()) / (base.size() - 1))) throw Cancelled();
            p.keep(*todo[k], dir);
        }
        if (!fileExists(hed)) writeFile(hed, now.data(), now.size());
    }
}

int64_t Library::keptSize() const {
    int64_t n = 0;
    for (size_t i = 1; i < paths.g->packages.size(); i++) {
        std::string d = paths.kept() + "/" + paths.g->packages[i];
        n += std::max<int64_t>(0, fileSize(d + ".hed"));
        for (auto& f : listDir(d)) n += std::max<int64_t>(0, fileSize(d + "/" + f.name));
    }
    return n;
}

void Library::setKeepOriginals(bool on, const Progress& cb) {
    if (!on) {
        remove(paths.keepFlag().c_str());
        removeTree(paths.kept());
        dropCopies();
        return;
    }
    writeFile(paths.keepFlag(), "1", 1);
    if (paths.game.empty()) return;             // se guardaran la proxima vez que se aplique con el juego a mano
    auto base = openBase();
    keepUsed(base, cb);
}

void Library::extractBase(const Progress& cb) {
    if (paths.game.empty()) throw Error(T("Para esto hay que leer el juego. Abre la app con R sobre el icono de KINGDOM HEARTS."));
    int64_t total = 0, before = 0;
    for (auto pk : paths.g->packages) {
        int64_t n = fileSize(paths.game + "/" + pk + ".pkg");
        if (n > MaxPkg) throw Error(T("Un paquete de este juego pasa de 4 GB y no cabe en una tarjeta en FAT32. Usa Menú > Ajustes > Guardar los originales."));
        total += std::max<int64_t>(0, n);
    }
    int64_t avail = freeSpace(paths.root);
    if (avail >= 0 && avail < total + (64 << 20)) throw Error(fmt(T("Hacen falta %d MB libres en la SD."), (int)(total >> 20)));
    State st = readState(paths.state());
    for (auto pk : paths.g->packages) {
        std::string g = paths.game + "/" + pk, o = paths.base() + "/" + pk;
        Bytes h = readFile(g + ".hed");
        bool ours = st.ok && hex(md5(h.data(), h.size())) == st.hed;
        std::string from = g + ".pkg"; int64_t size = 0;
        if (ours && locate(pk).second == Own) { h = readFile(paths.original()); from = paths.contents + "/" + pk + ".pkg"; size = st.baseSize; }
        else if (ours) throw Error(T("El juego se está leyendo con mods puestos. Usa 'Quitar todos los mods' antes."));
        remove((o + ".hed").c_str());
        try {
            File in(from, "rb"), out(o + ".pkg", "wb");
            int64_t n = size ? size : in.size();
            in.seek(0);
            copyRange(in, out, n, [&](int64_t d) { if (!cb(std::string(T("Copiando ")) + pk, (float)(before + d) / total)) throw Cancelled(); });
            out.close();
            before += n;
        } catch (...) { remove((o + ".pkg").c_str()); throw; }
        writeFile(o + ".hed", h.data(), h.size());  // el índice al final: sin el no se considera válido
    }
}

// ---------------------------------------------------------------- permiso de lectura

// De una vez para los cuatro juegos de la colección: así no hay que volver a tocar el cargador al añadir otro
static const std::vector<uint64_t> Programs = {0x010090C022978004, 0x010090C022978001, 0x010090C022978002, 0x010090C022978003};
// `now` es `original` más nuestro permiso: el de ahora o el de la 0.8.1, que era solo para BBS
static bool sameLoader(const Bytes& original, const Bytes& now) {
    for (size_t n : {Programs.size(), (size_t)1}) {
        Bytes b = original;
        hblAllow(b, {Programs.begin(), Programs.begin() + n});
        if (b == now) return true;
    }
    return false;
}

Library::Access Library::access() const {
    if (paths.sd.empty()) return Access::Unknown;
    try { return hblCanRead(readFile(hblPath(paths.sd)), paths.g->program()) ? Access::Granted : Access::Missing; }
    catch (const std::exception&) { return Access::Unknown; }
}

void Library::grantAccess() {
    std::string p = hblPath(paths.sd);
    Bytes old = readFile(p), now = old;
    const bool ours = canRevoke();
    if (ours) now = readFile(paths.hblCopy());          // ya lo cambiamos nosotros: se parte otra vez del original
    hblAllow(now, Programs);
    if (now == old) return;
    if (!ours) replaceChecked(paths.hblCopy(), old);
    replaceChecked(p, now);
}

// Solo si el cargador sigue siendo el que cambiamos: tras actualizar Atmosphère la copia ya no vale
bool Library::canRevoke() const {
    try {
        return !paths.sd.empty() && sameLoader(readFile(paths.hblCopy()), readFile(hblPath(paths.sd)));
    } catch (const std::exception&) { return false; }
}

void Library::revokeAccess() {
    if (!canRevoke()) throw Error(T("El cargador de homebrew ha cambiado desde entonces y no hay nada que deshacer."));
    replaceChecked(hblPath(paths.sd), readFile(paths.hblCopy()));
}

// ---------------------------------------------------------------- instalar

static std::string cleanName(const std::string& s) {
    std::string r;
    for (char c : s) r += strchr("<>:\"/\\|?*", c) || (unsigned char)c < 32 ? '_' : c;
    r = trim(r);
    while (!r.empty() && r.back() == '.') r.pop_back();
    return r.empty() ? "mod" : r;
}

const Game* Library::installZip(const std::string& src, const std::string& id, const std::string& repo, const Progress& cb) {
    std::string dest = paths.mods() + "/" + id, tmp = dest + ".tmp";
    const Game* of = paths.g;
    try {
        Zip z(src);
        // Raíz del mod: donde está mod.yml, o donde empiezan las carpetas de paquete (bbs_first...) o atmosphere
        std::string prefix; bool found = false;
        auto consider = [&](const std::string& p) { if (!found || p.size() < prefix.size()) prefix = p; found = true; };
        for (auto& e : z.entries) if (e.name == "mod.yml" || endsWith(e.name, "/mod.yml")) consider(e.name.substr(0, e.name.size() - 7));
        if (!found)
            for (auto& e : z.entries)
                for (auto& t : packageFolders()) {
                    size_t p = e.name.find(t + "/");
                    if (p != std::string::npos && (p == 0 || e.name[p - 1] == '/')) consider(e.name.substr(0, p));
                }
        if (!found) {
            throw Error(T("no contiene mod.yml ni carpetas de paquete (bbs_first, kh1_first...) o atmosphere"));
        }
        int64_t total = 1, done = 0;
        for (auto& e : z.entries) total += e.size;
        int64_t avail = freeSpace(paths.root);
        if (avail >= 0 && avail < total + (16 << 20)) throw Error(T("no hay espacio en la SD"));
        removeTree(tmp);
        std::string last;
        for (auto& e : z.entries) {
            if (!startsWith(e.name, prefix.c_str()) || e.name.back() == '/') continue;
            std::string rel = e.name.substr(prefix.size());
            if (!safeRelative(rel)) throw Error(T("ruta no permitida: ") + rel);
            std::string o = tmp + "/" + rel, dir = o.substr(0, o.rfind('/'));
            if (dir != last) { mkdirs(dir); last = dir; }
            z.extract(e, o, [&](int64_t n) { done += n; if (!cb(id, (float)done / total)) throw Cancelled(); });
            if (e.size < 1024 && e.size > 40) {     // GitHub no incluye en el zip los archivos de Git LFS
                Bytes b = readFile(o);
                if (!memcmp(b.data(), "version https://git-lfs", 23)) throw Error(T("usa Git LFS y GitHub no incluye esos archivos en la descarga (") + rel + ")");
            }
        }
        if (!repo.empty()) {
            std::string s = repo + "\n" + (z.comment.size() == 40 ? z.comment : "?") + "\n";
            writeFile(tmp + "/" + SourceFile, s.data(), s.size());
        }
        // Un mod de otro juego va a la carpeta del suyo
        if (!loadMod(tmp, id, *of).fits()) for (auto& g : games()) if (loadMod(tmp, id, g).fits()) { of = &g; break; }
        dest = paths.mods(*of) + "/" + id;
        mkdirs(dest.substr(0, dest.rfind('/')));
        removeTree(dest);
        if (rename(tmp.c_str(), dest.c_str())) throw Error(T("no se puede crear la carpeta del mod"));
    } catch (...) { removeTree(tmp); throw; }
    return of;
}

std::vector<std::string> Library::installZips(const Progress& cb) {
    std::vector<std::string> report;
    for (auto& it : listDir(paths.install())) {
        std::string ext = extensionOf(it.name), src = paths.install() + "/" + it.name;
        if (it.isDir || (ext != ".zip" && !endsWith(ext, "pcpatch"))) continue;
        try {
            const Game* of = installZip(src, cleanName(stemOf(it.name)), "", [&](const std::string&, float v) { return cb(T("Instalando ") + it.name, v); });
            mkdirs(paths.install() + "/done");
            moveFile(src, paths.install() + "/done/" + it.name);
            report.push_back(T("Instalado: ") + it.name + (of == paths.g ? "" : std::string(" (") + of->title + ")"));
        } catch (const Cancelled&) { throw; }
        catch (const std::exception& e) { report.push_back(it.name + ": " + e.what()); }
    }
    save();
    load();
    return report;
}
