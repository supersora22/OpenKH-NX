#include "builder.h"
#include "hbl.h"
#include "bbs.h"
#include "cvbl.h"
#include "kh1.h"
#include "kh2.h"
#include "zip.h"
#include <algorithm>
#include <cstring>
#include <unistd.h>

// Methods that start from the contents of the game's file. The others replace it
static bool changesOriginal(const std::string& method) {
    for (const char* x : {"bbsarc", "kh1ardresource", "binarc", "bar", "kh2msg", "listpatch", "imz", "imgz"}) if (method == x) return true;
    return false;
}

static const int64_t MaxPkg = 0xFFF00000;   // FAT32 limit

// ---------------------------------------------------------------- library

void Library::prepareFolders() {
    for (auto& d : {paths.mods(), paths.install(), paths.base(), paths.profiles()}) mkdirs(d);
    gameClean = !paths.game.empty() && !fileExists(paths.firstHed()) && !fileExists(paths.firstPkg());
    if (!nx2 && !keepOriginals()) removeTree(paths.kept());
    dropCopies();
}

void Library::load() {
    loads_++;
    mods.clear();
    optional.clear();
    std::vector<Mod> found;
    // mods/<game>/<mod> or, as in OpenKH, mods/<game>/<author>/<mod>
    for (auto& a : listDir(paths.mods())) {
        if (!a.isDir || endsWith(a.name, ".tmp")) continue;      // .tmp: a download that was cut off
        std::string p = paths.mods() + "/" + a.name;
        if (isModFolder(p)) { found.push_back(loadMod(p, a.name, *paths.g)); continue; }
        for (auto& b : listDir(p))
            if (b.isDir && !endsWith(b.name, ".tmp") && isModFolder(p + "/" + b.name)) found.push_back(loadMod(p + "/" + b.name, a.name + "/" + b.name, *paths.g));
    }
    missing.clear();

    auto p = readLines(paths.activeProfile());
    profile = p.empty() ? "Principal" : p[0];
    // Loose list from earlier versions (or copied from the PC Mod Manager): imported into the active profile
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

std::vector<ModSource> Library::sources() const {
    std::vector<ModSource> r;
    for (auto& g : games()) {
        const std::string root = paths.mods(g);
        auto add = [&](const std::string& id) {
            auto l = readLines(root + "/" + id + "/" + SourceFile);
            if (!l.empty()) r.push_back({&g, id, l[0], l.size() > 1 ? l[1] : ""});
            return !l.empty();
        };
        for (auto& a : listDir(root)) {
            if (!a.isDir || endsWith(a.name, ".tmp") || add(a.name)) continue;
            for (auto& b : listDir(root + "/" + a.name)) if (b.isDir && !endsWith(b.name, ".tmp")) add(a.name + "/" + b.name);
        }
    }
    return r;
}

// ---------------------------------------------------------------- profiles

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
    if (!fileExists(profileFile(name))) throw Error(T("There is no profile ") + name);
    save();
    std::string n = name + "\n";
    writeFile(paths.activeProfile(), n.data(), n.size());
    load();
}

std::string Library::newProfileName(const std::string& n, const std::string& except) const {
    std::string c = cleanName(trim(n));
    for (size_t i = 0, k = 0; i < c.size(); i++) if (((uint8_t)c[i] & 0xC0) != 0x80 && ++k > 32) { c = trim(c.substr(0, i)); break; }
    for (auto& p : listDir(paths.profiles()))
        if (toLower(p.name) == toLower(c + ".txt") && p.name != except + ".txt") throw Error(T("There is already a profile called ") + c);
    if (toLower(c) != toLower(except) && fileExists(profileFile(c))) throw Error(T("There is already a profile called ") + c);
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
    // in two steps, because the SD card doesn't tell upper case from lower case
    std::string tmp = paths.root + "/profile.tmp";
    moveFile(profileFile(from), tmp);
    moveFile(tmp, profileFile(n));
    if (from == profile) { profile = n; save(); }
    return n;
}
void Library::deleteProfile(const std::string& name) {
    if (name == profile) throw Error(T("It's the active profile. Switch to another one first."));
    remove(profileFile(name).c_str());
}

void Library::removeMod(const std::string& id) {
    for (auto& m : mods) if (m.id == id) { removeTree(m.path); break; }
    load();
    missing.erase(std::remove(missing.begin(), missing.end(), id), missing.end());
    save();
}

// ---------------------------------------------------------------- state

namespace {
struct State {
    std::string hed;        // md5 of the index we generated
    std::string base;       // md5 of the original index we used
    int64_t baseSize = 0;   // size of the original pkg we used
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
        // Versions before 0.9.5 didn't correct the models: those mods have to be applied again
        for (auto& a : m.assets) if (extensionOf(a.name) == ".cvbl") { s += "cvbl\n"; break; }
        for (auto& o : optional) if (startsWith(o, (m.id + "|").c_str())) s += o + "\n";
    }
    return hex(md5(s));
}
void Library::markApplied(bool package) {
    if (nx2) remove((paths.data() + "/module.txt").c_str());       // from here on, if there is one, it is from after applying
    std::string s = signature() + (package ? "\npkg\n" : "\n-\n");
    writeFile(paths.applied(), s.data(), s.size());
}
bool Library::upToDate(InstallState s) const {
    auto l = readLines(paths.applied());
    if (s == InstallState::Incomplete) return false;
    if (l.size() < 2) return enabledCount() == 0 && s != InstallState::Ours;
    if (s == InstallState::Ours && gameUpdated()) return false;
    return l[0] == signature() && (l[1] != "pkg" || s == InstallState::Ours);
}

void Library::adoptForeign() {
    if (installState() != InstallState::Foreign) return;
    const std::string dir = paths.previous(), hed = std::string("/") + paths.g->first() + ".hed", pkg = std::string("/") + paths.g->first() + ".pkg";
    mkdirs(dir);
    if (hasPrevious()) {    // the previous copy is kept too, just in case
        mkdirs(dir + "/old");
        for (auto& e : {pkg, hed}) if (fileExists(dir + e)) moveFile(dir + e, dir + "/old" + e);
    }
    moveFile(paths.contents + hed, dir + hed);
    moveFile(paths.contents + pkg, dir + pkg);
    remove(paths.state().c_str());
}

static const char* const Own = "installed package", * const Kept = "saved files";

// Writes next to the file, checks what was written and only then replaces it
void replaceChecked(const std::string& p, const Bytes& b) {
    std::string t = p + ".tmp";
    try {
        writeFile(t, b.data(), b.size());
        if (readFile(t) != b) throw Error(T("The SD card didn't save the file correctly. Nothing was changed."));
    } catch (...) { remove(t.c_str()); throw; }
    moveFile(t, p);
}

// Removes the copy of the original first package kept by versions 0.6.7 to 0.7.1, if it is no longer needed.
// If all the packages are there, the user put them, and they aren't touched.
void Library::dropCopies() {
    std::string o = paths.base() + "/" + paths.g->first();
    if (!fileExists(o + ".hed") && !fileExists(o + ".pkg")) return;
    if (keepOriginals() && installState() != InstallState::Ours) return;       // this is what is left after removing the mods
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
    if (nx2) {
        if (fileExists(paths.kept() + n + ".hed") && fileSize(paths.kept() + n + ".len") == 8) return {paths.kept() + n, Kept};
        return {"", ""};
    }
    if (!strcmp(pk, paths.g->first())) c.push_back({paths.previous() + n, "mod installed by hand"});
    else c.push_back({paths.contents + n, "mod installed by hand"});
    c.push_back({paths.base() + n, "copy on the SD card"});
    if (!paths.game.empty()) c.insert(c.end() - (gameClean ? 1 : 0), {paths.game + n, "game"});
    // With our mods in place the game is read already modified: the original is at the start of the installed package
    auto own = [&] {
        if (strcmp(pk, paths.g->first()) || gameClean) return false;
        State s = readState(paths.state());
        return s.ok && fileExists(paths.original()) && fileMd5(paths.original()) == s.base && fileSize(paths.contents + n + ".pkg") >= s.baseSize;
    };
    for (auto& x : c) {
        if (x.second == "game" && own()) break;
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
        // Not set aside yet: the next build will do it
        if (!strcmp(pk, paths.g->first()) && (!nx2 || l.first.empty()) && installState() == InstallState::Foreign) l = {"x", "mod installed by hand"};
        if (l.first.empty()) missing += (missing.empty() ? "" : ", ") + std::string(pk);
        else from.insert(T(l.second == Own ? "game" : l.second.c_str()));
    }
    if (!missing.empty()) throw Error(T("I can't read the game"));
    if (nx2) return T("the copy the game saved");
    for (auto& f : from) s += (s.empty() ? "" : " + ") + f;
    return s;
}

std::vector<std::unique_ptr<Package>> Library::openBase() {
    std::vector<std::unique_ptr<Package>> r;
    for (auto pk : paths.g->packages) {
        auto l = locate(pk);
        if (l.first.empty() && nx2) { askOriginals(); throw NeedGame(T("The originals your mods use aren't on the card yet.")); }
        if (l.first.empty())
            throw Error(T("I can't read the game. Press + in the mod list to see how to fix it."));
        r.push_back(std::make_unique<Package>());
        if (l.second == Kept) r.back()->openKept(l.first + ".hed", l.first);
        else if (l.second == Own) r.back()->open(paths.original(), l.first + ".pkg", 128 * 1024, readState(paths.state()).baseSize);
        else r.back()->open(l.first + ".hed", l.first + ".pkg");
        if (r.size() == 1 && l.second == "game" && !gameClean && !readState(paths.state()).ok) throw Error(T("You've just removed the mods. Close the app and open it again holding R on the KINGDOM HEARTS icon to apply others."));
        r.back()->label = pk;
    }
    // If the mounted romfs already has our patch, building on top would pile up mods.
    State s = readState(paths.state());
    if (!nx2 && s.ok && hex(r[0]->hedMd5) == s.hed)
        throw Error(T("The game is being read with the mods already in. Use 'Remove all mods', close the app and open it again."));
    return r;
}

// ---------------------------------------------------------------- conflicts

std::string Library::titleOf(const std::string& id) const {
    for (auto& m : mods) if (m.id == id) return m.title;
    return id;
}

// Identity of an HD asset: upper case doesn't matter, nor whether the texture is .png or .dds
static std::string hdKey(const std::string& n) {
    std::string e = extensionOf(n), l = toLower(n);
    return e == ".png" || e == ".dds" ? l.substr(0, l.size() - 4) : l;
}

std::vector<Conflict> Library::conflicts(const std::function<bool()>& go) const {
    struct Owner { const Mod* mod; std::string source, shown; };
    std::map<std::string, Owner> live;      // "game file|part" -> who set it last
    std::map<std::pair<const Mod*, const Mod*>, std::vector<std::string>> hits;
    auto sameData = [&](const std::string& a, const std::string& b) {
        if (a.empty() || b.empty()) return false;
        auto known = same_.find({a, b});
        if (known != same_.end() && known->second.load == loads_) return known->second.same;
        int64_t da = 0, db = 0;
        const int64_t n = fileSize(a, &da);
        if (n < 0 || n != fileSize(b, &db)) return false;
        if (known != same_.end() && known->second.size == n && known->second.dateA == da && known->second.dateB == db) { known->second.load = loads_; return known->second.same; }
        if (go && !go()) throw Cancelled();
        const bool r = equalFiles(a, b);
        same_[{a, b}] = {n, da, db, r, loads_};
        return r;
    };
    auto put = [&](const Mod* m, const std::string& key, const std::string& src, const std::string& shown) {
        auto it = live.find(key);
        if (it != live.end() && it->second.mod != m && !sameData(it->second.source, src)) hits[{m, it->second.mod}].push_back(shown);
        live[key] = {m, src, shown};
    };
    for (size_t i = mods.size(); i-- > 0;) {        // from lowest to highest priority, as when building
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
                if (a.method == "kh2msg" || a.method == "listpatch") continue;       // they add up with what others change
                if (a.method == "binarc" || a.method == "bar") {
                    for (auto& s : a.source) if (s.method != "kh2msg" && s.method != "listpatch" && s.method != "binarc" && s.method != "bar") {
                        std::string part = s.name.empty() ? fmt("%d", s.index) : s.name;
                        put(m, g + "|" + part + "." + s.type, s.source.empty() ? "" : m->path + "/" + s.source[0].name, g + " > " + part + " (" + s.type + ")");
                    }
                    continue;
                }
                if (a.method == "kh1ardresource") {      // each slot of the asset list is a part
                    for (auto& s : a.source) try {
                        for (auto& x : readIndexedNames(readFile(m->path + "/" + s.name))) put(m, g + fmt("|%d", x.first), "", g + fmt(" > %d", x.first));
                    } catch (const std::exception&) {}      // it will warn when applying
                    continue;
                }
                if (a.method == "bbsarc") {
                    for (auto& s : a.source) put(m, g + "|" + s.name, s.source.empty() ? "" : m->path + "/" + s.source[0].name, g + " > " + s.name);
                    continue;
                }
                // A whole file also overrides what other mods changed inside it
                for (auto it = live.lower_bound(g + "|"); it != live.end() && startsWith(it->first, (g + "|").c_str());) {
                    if (it->second.mod != m && it->first != g + "|" && !sameData(it->second.source, src)) hits[{m, it->second.mod}].push_back(it->second.shown);
                    if (it->first == g + "|") ++it; else it = live.erase(it);
                }
                put(m, g + "|", src, g);
            }
        }
        for (auto& f : m->loose) put(m, ":" + toLower(loosePlace(f)), m->path + "/" + f, f);
    }
    std::vector<Conflict> r;
    for (auto& h : hits) r.push_back({h.first.first->id, h.first.second->id, h.second});
    auto pos = [&](const std::string& id) { size_t i = 0; while (i < mods.size() && mods[i].id != id) i++; return i; };
    std::sort(r.begin(), r.end(), [&](auto& a, auto& b) { return std::make_pair(pos(a.winner), pos(a.loser)) < std::make_pair(pos(b.winner), pos(b.loser)); });
    return r;
}

// ---------------------------------------------------------------- building

namespace {
struct Replacement {
    std::string original, raw;                  // paths on the SD card; empty = left alone
    std::map<std::string, std::string> hd;      // HD asset -> path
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
        if (a.source.empty()) throw Error(T("has no 'source'"));
        return own(m, a.source[0].name);
    }
    std::string own(const Mod& m, const std::string& n) {
        if (!safeRelative(n)) throw Error(T("path not allowed: ") + n);
        std::string p = m.path + "/" + n;
        if (!fileExists(p)) throw Error(T("the mod doesn't contain ") + n);
        return p;
    }
    // Current contents of a game file (with the mods applied so far)
    Bytes current(const std::string& name) {
        auto it = files.find(name);
        if (it != files.end() && !it->second.original.empty()) return readFile(it->second.original);
        return gameData(name);
    }
    Bytes gameData(const std::string& name) {
        Package* pk;
        auto* e = find(name, &pk);
        if (!e) throw Error(T("not in the game: ") + name);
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
                else if (it->directory) throw Error(T("a link inside the .arc can't be changed: ") + s.name);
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
                if (type < 0) throw Error(T("unknown BAR type: ") + s.type);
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
                if (!knownList(s.type)) throw Error(T("unsupported table: ") + s.type);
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
        if (isForeignMethod(a.method, *lib.paths.g)) throw Error(T("the app doesn't support the method ") + a.method);
        if (!a.source.empty() && a.source[0].type == "internal") return gameData(a.source[0].name);
        return readFile(sourcePath(m, a));      // copy, and unknown methods too (like OpenKH)
    }

    bool one(const Mod& m, const AssetFile& a, const std::string& name) {
        if (isScript(name)) return false;             // the mod's details already warn about it
        if (!safeRelative(name)) throw Error(T("path not allowed"));
        if (a.required && !inGame(name)) return false;

        if (startsWith(name, "raw/")) { files[name.substr(4)].raw = sourcePath(m, a); return true; }
        if (startsWith(name, "remastered/")) {
            // remastered/<game file>/<HD asset, which can include folders>
            std::string rest = name.substr(11);
            for (size_t p = rest.rfind('/'); p != std::string::npos && p > 0; p = rest.rfind('/', p - 1)) {
                std::string g = rest.substr(0, p);
                if (inGame(g)) { setHd(files[g].hd, rest.substr(p + 1), sourcePath(m, a)); return true; }
            }
            // Another entry of the same mod may add the file: it is resolved when writing
            size_t p = rest.rfind('/');
            if (p == std::string::npos) throw Error(T("incomplete HD asset path"));
            setHd(files[rest.substr(0, p)].hd, rest.substr(p + 1), sourcePath(m, a));
            return true;
        }
        std::string src;
        if (changesOriginal(a.method)) {
            if (!inGame(name)) {
                // In KH2 mods repeat the file for every language and region, and no version has all of them
                if (!a.multi.empty()) return false;
                for (const char* r : {"/jp/", "/us/", "/it/", "/sp/", "/gr/", "/fr/", "/fm/", "/uk/"}) if (name.find(r) != std::string::npos && lib.paths.g == findGame("kh2")) return false;
                throw Error(T("not in the game"));
            }
            src = store(patch(m, a, current(name)));
        } else if (a.method == "imd" || a.method == "imgd" || a.method == "fac") {
            src = store(patch(m, a, {}));
        } else if (isForeignMethod(a.method, *lib.paths.g) || (!a.source.empty() && a.source[0].type == "internal")) {
            src = store(patch(m, a, {}));
        } else src = sourcePath(m, a);
        auto& f = files[name];
        f.original = src;
        f.raw.clear();                          // the last mod applied wins
        return true;
    }
};

const std::string* findHd(std::map<std::string, std::string>& hd, const std::string& name, std::string& used) {
    auto it = hd.find(name);
    if (it == hd.end()) for (auto i = hd.begin(); i != hd.end(); ++i) if (toLower(i->first) == toLower(name)) { it = i; break; }
    auto image = [](const std::string& n) { std::string e = extensionOf(n); return e == ".png" || e == ".dds"; };
    if (it == hd.end() && image(name))      // the same texture in another format (.png instead of .dds)
        for (auto i = hd.begin(); i != hd.end(); ++i)
            if (image(i->first) && toLower(stemOf(i->first)) == toLower(stemOf(name)) && i->first.find('/') == name.find('/')) { it = i; break; }
    if (it == hd.end()) return nullptr;
    used = it->first;
    return &it->second;
}
void setName(RemEntry& e, const std::string& n) {
    if (n.size() > 31) throw Error(T("HD asset name too long: ") + n);
    memset(e.name, 0, 32);
    memcpy(e.name, n.data(), n.size());
}

// Builds and writes a game file. Returns the bytes written.
int32_t writeAsset(File& out, int64_t at, const std::string& name, Replacement& r, Package* pk, const HedEntry* e, int32_t& actual, BuildResult& res, const Game& g) {
    const bool bbs = !strcmp(g.id, "bbs"), kh2 = !strcmp(g.id, "kh2"), kh1 = !strcmp(g.id, "kh1");
    if (!r.raw.empty() && r.original.empty() && r.hd.empty()) {
        Bytes b = readFile(r.raw);
        actual = rd<int32_t>(b, 0);
        b.resize(align16(b.size()), 0xCD);
        out.write(b.data(), b.size());
        return (int32_t)b.size();
    }
    Asset a;
    if (e) a = pk->read(*e);
    else if (r.original.empty()) throw Error(T("not in the game"));
    else a.header = {0, 0, 0, -1};

    EgsKey oldKey(a.header);
    AssetHeader h = a.header;
    Bytes body = a.rawOriginal;
    body.resize(align16(body.size()), 0xCD);
    std::vector<RemEntry> rem = a.rem;
    std::vector<int> src(rem.size());           // index of the original asset; -1 = new
    for (size_t i = 0; i < src.size(); i++) src[i] = i;

    bool changed = !r.original.empty();
    Bytes now;
    if (changed) {
        now = readFile(r.original);
        if (now.size() > 0x7fffff00) throw Error(T("file too big"));
        Bytes old = e && !a.small ? a.original() : Bytes();         // small: there are no HD assets to move
        std::vector<TextureSlot> table = bbs ? takeTextureTable(now) : std::vector<TextureSlot>();
        std::vector<int32_t> tex = bbs ? scanTextures(now) : std::vector<int32_t>();
        if (!table.empty()) {
            // The file says where each texture goes: that overrides anything we could work out
            std::vector<RemEntry> list; std::vector<int> from;
            for (auto& t : table) {
                RemEntry n{}; int k = -1; std::string used;
                for (size_t i = 0; i < rem.size(); i++) if (toLower(rem[i].str()) == toLower(t.name)) { k = i; n = rem[i]; }
                if (k < 0) {
                    if (!findHd(r.hd, t.name, used)) { res.warnings.push_back(name + T(": missing the HD asset ") + t.name); continue; }
                    setName(n, t.name);
                }
                n.originalOffset = t.offset;
                list.push_back(n); from.push_back(k);
            }
            rem = list; src = from;
        } else if (rem.empty() && !r.hd.empty() && r.hd.size() == tex.size()) {
            // New file with its HD textures: the game lists them by name, in order of appearance
            for (auto& x : r.hd) { RemEntry n{}; setName(n, x.first); n.originalOffset = tex[rem.size()]; rem.push_back(n); src.push_back(-1); }
        } else if (kh2) {
            // Each asset follows its texture, recognised by the number at the end of the name: -3.dds, US_menu_2ld3.png...
            std::vector<int32_t> was, slots;
            try { was = scanKh2(name, old); slots = scanKh2(name, now); } catch (const std::exception&) { was.clear(); slots.clear(); }    // not understood: left as it was
            auto number = [](const std::string& n) {
                size_t e = n.rfind('.'), p = e;
                if (e == std::string::npos || n.find('/') != std::string::npos) return -1;
                while (p && isdigit((uint8_t)n[p - 1])) p--;
                return p == e || e - p > 6 ? -1 : atoi(n.c_str() + p);
            };
            for (size_t i = 0; i < rem.size() && !slots.empty();) {
                int k = number(rem[i].str());
                // What the game adds to the position (flags and small offsets) is kept
                int32_t extra = k >= 0 && k < (int)was.size() ? rem[i].originalOffset - was[k] : 0;
                if (k < 0 || k >= (int)was.size() || rem[i].originalOffset == -1 || (extra & 0x1fffffff) > 15) { i++; continue; }
                if (k >= (int)slots.size() || slots[k] == -1) { rem.erase(rem.begin() + i); src.erase(src.begin() + i); }      // that texture no longer exists
                else rem[i++].originalOffset = slots[k] + extra;
            }
            // The ones the mod brings that weren't there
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
                else if (k < 0 && std::count(slots.begin(), slots.end(), -1)) n.originalOffset = -1;        // a sound
                else continue;
                // One texture for every language replaces the ones there were for each
                for (size_t i = 0; k >= 0 && i < rem.size();) {
                    if (number(rem[i].str()) == k && rem[i].originalOffset == n.originalOffset) { rem.erase(rem.begin() + i); src.erase(src.begin() + i); }
                    else i++;
                }
                setName(n, f);
                rem.push_back(n); src.push_back(-1);
            }
        } else if (bbs) {       // in the other games every asset keeps its position, as OpenKH does
            for (size_t i = 0; i < rem.size();) {
                int32_t o = remapTexture(old, now, rem[i].originalOffset);
                if (o < 0) { rem.erase(rem.begin() + i); src.erase(src.begin() + i); }  // that texture no longer exists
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

    // Headers
    std::set<std::string> usedNames;
    int64_t offset = (int64_t)rem.size() * 48 + 16 + h.decompressed;
    std::vector<Bytes> blobs(rem.size());
    int32_t total = (int32_t)(16 + rem.size() * 48 + body.size());
    for (size_t i = 0; i < rem.size(); i++) {
        std::string used;
        const std::string* p = findHd(r.hd, rem[i].str(), used);
        if (p) {
            Bytes d = readFile(*p);
            if (kh1 && extensionOf(used) == ".cvbl") fixStrips(d);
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
        if (offset > 0x7fffffff) throw Error(T("too many HD assets"));
        rem[i].offset = (int32_t)offset;
        offset += rem[i].decompressed;
        total += (int32_t)blobs[i].size();
    }
    for (auto& x : r.hd) if (!usedNames.count(x.first)) res.warnings.push_back(name + T(": the game doesn't use the HD asset ") + x.first + T("; skipped"));
    if (!changed && usedNames.empty()) throw Error(T("no HD asset matches"));

    out.seek(at);           // `out` can also be where it has just been read from
    out.write(&h, 16);
    if (!rem.empty()) out.write(rem.data(), rem.size() * 48);
    out.write(body.data(), body.size());
    for (auto& b : blobs) out.write(b.data(), b.size());
    actual = h.decompressed;
    return total;
}
}

// Checked before touching anything: with the game open the old package can't be replaced, and it would be left without mods
static void needClosed(const Library& l) {
    if (l.gameOpen() == Library::GameOpen::Packages) throw Error(T("The game is open or suspended, and it doesn't let its mods be changed. Close it completely from the HOME menu (X on its icon) and try again. Nothing was changed."));
}

BuildResult Library::build(const Progress& cb, bool fromScratch) {
    BuildResult res;
    auto step = [&](const std::string& s, float v) { if (!cb(s, v)) throw Cancelled(); };
    step(T("Getting ready..."), 0);
    needClosed(*this);
    save();
    mkdirs(paths.contents);
    const bool adopted = installState() == InstallState::Foreign;
    adoptForeign();

    if (waitingGame()) throw NeedGame(T("The originals your mods use aren't on the card yet."));       // known without looking at every file
    step(T("Comparing the mods..."), 0.01f);
    std::string clash;
    for (auto& c : conflicts([&] { return cb(T("Comparing the mods..."), 0.01f); })) {
        res.warnings.push_back(fmt(T("%s and %s change the same thing in %d file(s): %s is used"), titleOf(c.winner).c_str(), titleOf(c.loser).c_str(), (int)c.files.size(), titleOf(c.winner).c_str()));
        clash += T("\nConflict: winner ") + titleOf(c.winner) + T(", loser ") + titleOf(c.loser) + "\n";
        for (auto& f : c.files) clash += "  " + f + "\n";
    }
    std::vector<const Mod*> on;
    for (auto& m : mods) if (m.enabled && m.error.empty() && m.fits()) on.push_back(&m);
    for (auto& m : mods) if (m.enabled && !m.error.empty()) res.warnings.push_back(m.title + ": " + m.error);
    if (on.empty()) { restore(); return res; }
    bool anyAsset = false;
    for (auto* m : on) for (auto& a : m->assets) anyAsset |= !isScript(a.name);
    if (!anyAsset) {        // loose files only: no need to touch the pkg files
        restorePackage();
        if (nx2) installModule();       // it also gives the game the loose files
        deploy(on, res, cb);
        res.mods = (int)on.size();
        markApplied(false);
        step(T("Done"), 1);
        return res;
    }

    std::vector<std::unique_ptr<Package>> base;
    try { base = openBase(); }
    catch (...) { if (adopted) restorePackage(); throw; }       // puts back the mod that was already there
    {
        std::string who;
        std::set<std::string> whole;
        for (auto* m : on) gameFiles(*m, false, &whole);
        for (auto* m : on) {
            bool lacks = false;
            for (auto& n : gameFiles(*m, false)) {
                Md5 k = md5(n);
                for (auto& q : base) if (auto* e = q->find(k)) { lacks |= !q->has(*e, !nx2 || whole.count(n)); break; }
            }
            if (lacks) who += (who.empty() ? "" : ", ") + m->title;
        }
        if (!who.empty() && nx2) { askOriginals(); throw NeedGame(T("The originals your mods use aren't on the card yet.")); }
        if (!who.empty()) {
            if (adopted) restorePackage();      // puts back the mod that was already there
            throw NeedGame(T("These use files that haven't been read from the game yet: ") + who + T(". Open the app once holding R on the KINGDOM HEARTS icon and press + again. Nothing was changed."));
        }
    }
    keepUsed(base, cb);
    removeTree(paths.work());
    mkdirs(paths.work());
    struct Clean { std::string p; ~Clean() { removeTree(p); } } clean{paths.work()};

    // 1. Work out which files change. The first one in the list wins, so it is applied last.
    Patcher p(*this, base, res);
    for (size_t i = on.size(); i-- > 0;) {
        step(T("Reading ") + on[i]->title, 0.05f + 0.15f * (on.size() - 1 - i) / on.size());
        if (p.apply(*on[i]) || !on[i]->loose.empty()) res.mods++;
        else p.warn(on[i]->title + T(": doesn't add any file that works on Switch"));
    }
    if (p.files.empty()) throw Error(T("The mods that are on don't change any file of this game on Switch.") + (res.warnings.empty() ? "" : " " + res.warnings[0]));

    // 2. Starting point: a full copy of the original pkg, with the changes added at the end
    Package& first = *base[0];
    if (nx2) first.pkgSize = rd<int64_t>(readFile(paths.kept() + "/" + paths.g->first() + ".len"), 0);
    const int64_t shift = nx2 ? first.pkgSize : 0;      // on Switch 2 only what goes after the original is written: the module joins them
    std::string pkgOut = paths.firstPkg(), hedOut = paths.firstHed();
    State st = readState(paths.state());
    bool reuse = !nx2 && !fromScratch && st.ok && st.base == hex(first.hedMd5) && st.baseSize == first.pkgSize && fileSize(pkgOut) >= first.pkgSize;
    std::string target = reuse ? pkgOut : pkgOut + ".tmp";
    int64_t need = (reuse || nx2 ? 0 : first.pkgSize) + (64 << 20), avail = freeSpace(paths.contents);
    if (avail >= 0 && avail < need) throw Error(fmt(T("Not enough space on the SD card: %d MB free are needed."), (int)(need >> 20)));

    const bool own = reuse && first.pkgPath == pkgOut;      // reading and writing the same file
    if (!fileExists(paths.original()) || fileMd5(paths.original()) != hex(first.hedMd5)) replaceChecked(paths.original(), readFile(first.hedPath));

    std::vector<HedEntry> hed = first.entries;
    std::map<Md5, size_t> index;
    for (size_t i = 0; i < hed.size(); i++) index.emplace(hed[i].name, i);

    try {
        File out;
        if (reuse) {
            remove(hedOut.c_str());     // without a .hed of its own the game uses its original one, which is still valid with this pkg
            if (own) first.share(&out);
            out.open(target, "r+b");
            out.truncate(first.pkgSize);
        } else {
            out.open(target, "wb");
            if (!nx2) {
            File in(first.pkgPath, "rb");
            copyRange(in, out, first.pkgSize, [&](int64_t d) { step(T("Copying the original package"), 0.2f + 0.4f * d / first.pkgSize); });
            }
        }
        int64_t pos = first.pkgSize;
        out.seek(pos - shift);
        if (pos & 15) { uint8_t z[16] = {}; out.write(z, 16 - (pos & 15)); pos = align16(pos); }
        std::vector<std::string> done;
        size_t n = 0;
        for (auto& f : p.files) {
            step(T("Writing ") + f.first, 0.6f + 0.3f * n++ / p.files.size());
            Package* pk = nullptr;
            const HedEntry* e = p.find(f.first, &pk);
            HedEntry ne{md5(f.first), pos, 0, 0};
            try { ne.dataLength = writeAsset(out, pos - shift, f.first, f.second, pk, e, ne.actualLength, res, *paths.g); }
            catch (const std::exception& ex) {
                p.warn(f.first + ": " + ex.what());
                out.seek(pos - shift);  // discards anything left half done
                continue;
            }
            pos += ne.dataLength;
            if (pos - shift > MaxPkg) throw Error(T("The package is over 4 GB. Turn off some mod."));
            auto it = index.find(ne.name);
            if (it == index.end()) { index.emplace(ne.name, hed.size()); hed.push_back(ne); } else hed[it->second] = ne;
            (e ? res.replaced : res.added)++;
            done.push_back(f.first);
        }
        if (done.empty()) throw Error(T("No file could be applied. See log.txt."));
        out.seek(pos - shift);
        out.truncate(pos - shift);
        out.close();
        first.share(nullptr);           // closed: it isn't read any more and may have to be replaced

        // 3. Check what was written before activating it
        std::string hedTmp = hedOut + ".tmp";
        writeFile(hedTmp, hed.data(), hed.size() * sizeof(HedEntry));
        {
            Package chk;
            if (nx2) chk.openRest(hedTmp, target, shift); else chk.open(hedTmp, target);
            n = 0;
            for (auto& name : done) {
                step(T("Checking"), 0.9f + 0.09f * n++ / done.size());
                auto* e = chk.find(md5(name));
                Asset a = chk.read(*e);
                if ((int32_t)a.original().size() != e->actualLength) throw Error(T("The check failed in ") + name);
                EgsKey k(a.header);
                for (size_t i = 0; i < a.rem.size(); i++) decodeBlob(chk.readRem(a, i), a.rem[i].compressed, a.rem[i].decompressed, k);
            }
        }
        // 4. Activate. The state is saved first, so that the result is always recognised as ours.
        std::string s = hex(md5(hed.data(), hed.size() * sizeof(HedEntry))) + "\n" + hex(first.hedMd5) + "\n" + fmt("%lld\n", (long long)first.pkgSize);
        remove(hedOut.c_str());
        writeFile(paths.state(), s.data(), s.size());
        if (nx2) remove((paths.contents + "/info.bin").c_str());
        if (!reuse) moveFile(target, pkgOut);
        moveFile(hedTmp, hedOut);
        if (nx2) {      // last: without it the module doesn't use the other two
            struct { char magic[8]; uint64_t hash; int64_t base, rest, hed; } info = {{'O', 'K', 'N', 'X', 'O', 'U', 'T', '1'}, 0xcbf29ce484222325, shift, fileSize(pkgOut), fileSize(hedOut)};
            for (uint8_t c : readFile(first.hedPath)) info.hash = (info.hash ^ c) * 0x100000001b3;
            writeFile(paths.contents + "/info.bin", &info, sizeof info);
        }
    } catch (...) {
        if (!reuse) remove(target.c_str());
        remove((hedOut + ".tmp").c_str());
        throw;
    }

    if (nx2) installModule();
    deploy(on, res, cb);
    markApplied(true);
    dropCopies();
    std::string log = fmt(T("%d mods, %d files changed, %d new, %d HD assets, %d loose files\n"), res.mods, res.replaced, res.added, res.hd, res.loose);
    for (auto& f : p.files) log += "  " + f.first + "\n";
    if (!res.warnings.empty()) log += T("\nWarnings:\n");
    for (auto& w : res.warnings) log += "  " + w + "\n";
    log += clash;
    writeFile(paths.log(), log.data(), log.size());
    step(T("Done"), 1);
    return res;
}

void Library::restore() {
    needClosed(*this);
    BuildResult r;
    restorePackage();
    deploy({}, r, [](const std::string&, float) { return true; });
    remove(paths.applied().c_str());
}

// Loose files from the mods (subsdk, .ips, romfs). deployed.txt keeps "<md5> <b|-> <path>";
// "b" means there was a file before, kept in previous/files so it can be put back.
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
    std::map<std::string, std::pair<std::string, const Mod*>> want;    // destination -> source
    for (size_t i = on.size(); i-- > 0;)
        for (auto& f : on[i]->loose) {
            want[loosePlace(f)] = {on[i]->path + "/" + f, on[i]};
        }
    if (old.empty() && want.empty()) return;
    if (paths.sd.empty()) { if (!want.empty()) res.warnings.push_back(T("The loose files weren't installed")); return; }
    std::string bak = paths.previous() + "/files/", sd = paths.sd + "/";
    auto store = [&](const std::map<std::string, Entry>& m) {
        std::string s;
        for (auto& e : m) s += e.second.md5 + " " + (e.second.backup ? "b " : "- ") + e.first + "\n";
        writeFile(paths.deployed(), s.data(), s.size());
    };
    // 1. Remove what no mod has any more
    now = old;
    for (auto& o : old) {
        if (want.count(o.first)) continue;
        std::string t = sd + o.first;
        if (fileExists(t)) {
            if (fileMd5(t) == o.second.md5) remove(t.c_str());
            else moveInto(t, isConfig(o.first) ? paths.saved() + "/" + o.first : paths.previous() + "/changed/" + o.first);   // the user changed it
        }
        if (o.second.backup && fileExists(bak + o.first)) moveInto(bak + o.first, t);
        now.erase(o.first);
        store(now);
        for (std::string d = t.substr(0, t.rfind('/')); d.size() > paths.sd.size() + 30; d = d.substr(0, d.rfind('/')))
            if (!listDir(d).empty() || rmdir(d.c_str())) break;     // folders left empty
    }
    // 2. Put the new files
    size_t i = 0;
    for (auto& w : want) {
        if (!cb(T("Installing ") + w.first, 0.97f + 0.03f * i++ / want.size())) throw Cancelled();
        std::string t = sd + w.first, m = fileMd5(w.second.first);
        auto o = old.find(w.first);
        bool ours = o != old.end(), there = fileExists(t);
        Entry e{m, ours && o->second.backup};
        std::string cur = there ? fileMd5(t) : "";
        if (isConfig(w.first)) {
            // The user's settings override the mod's
            if (!there && fileExists(paths.saved() + "/" + w.first)) { moveInto(paths.saved() + "/" + w.first, t); now[w.first] = e; store(now); res.loose++; continue; }
            if (there && (!ours || cur != o->second.md5)) { if (!ours) { copyFile(t, bak + w.first); e.backup = true; } now[w.first] = e; store(now); res.loose++; continue; }
        }
        if (there && !ours) {
            moveInto(t, bak + w.first);
            e.backup = true;
            cur.clear();
        }
        now[w.first] = e;
        store(now);         // before writing: if it is cut off, we will know it is ours
        if (cur != m) copyFile(w.second.first, t);
        res.loose++;
    }
}

void Library::restorePackage() {
    auto s = installState();
    if (s == InstallState::Foreign) return;
    if (nx2) remove((paths.contents + "/info.bin").c_str());
    remove(paths.firstHed().c_str());
    // If the originals are kept, the package is trimmed and set aside instead of deleted: that way other mods can be applied without reading the game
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

std::vector<std::string> Library::gameFiles(const Mod& m, bool all, std::set<std::string>* whole) const {
    std::vector<std::string> r;
    auto need = [&](const std::string& n) { r.push_back(n); if (whole) whole->insert(n); };
    std::function<void(const AssetFile&)> inner = [&](const AssetFile& a) {
        for (auto& s : a.source) { if (s.type == "internal") need(s.name); inner(s); }
    };
    for (auto& a : m.assets) {
        if ((!a.game.empty() && a.game != paths.g->id) || a.platform == "ps2" || (!all && a.collectionOptional && !optionalOn(m, a.name))) continue;
        inner(a);
        std::vector<std::string> names = a.multi;
        names.push_back(a.name);
        for (auto& n : names) {
            if (n.empty() || startsWith(n, "raw/")) continue;
            if (!startsWith(n, "remastered/")) { if (changesOriginal(a.method)) need(n); else r.push_back(n); continue; }
            for (size_t p = n.rfind('/'); p != std::string::npos && p > 10; p = n.rfind('/', p - 1)) need(n.substr(11, p - 11));
        }
    }
    return r;
}

// With the game at hand, and if the user asked for it, saves to the SD card the originals used by the installed mods (on or off). That makes it possible to
// apply again, update or change profile without reading the game. Whatever no mod uses any more is deleted.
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
        if (locate(p.label.c_str()).second != "game") continue;
        std::string dir = paths.kept() + "/" + p.label, hed = dir + ".hed";
        Bytes now = readFile(p.hedPath);
        if (!fileExists(hed) || readFile(hed) != now) { removeTree(dir); remove(hed.c_str()); }     // the game was updated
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
        if (avail >= 0 && avail < bytes + (512 << 20)) continue;    // when space is short, it is still read from the game
        for (size_t k = 0; k < todo.size(); k++) {
            if (!cb(T("Saving the originals your mods use"), 0.05f + 0.04f * (i - 1 + (float)k / todo.size()) / (base.size() - 1))) throw Cancelled();
            p.keep(*todo[k], dir);
        }
        if (!fileExists(hed)) writeFile(hed, now.data(), now.size());
    }
}

int64_t Library::keptSize() const {
    int64_t n = 0;
    for (size_t i = nx2 ? 0 : 1; i < paths.g->packages.size(); i++) {
        std::string d = paths.kept() + "/" + paths.g->packages[i];
        if (!nx2) n += std::max<int64_t>(0, fileSize(d + ".hed"));
        n += folderSize(d);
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
    if (paths.game.empty()) return;             // they will be saved the next time mods are applied with the game at hand
    auto base = openBase();
    keepUsed(base, cb);
}

// ---------------------------------------------------------------- Switch 2

static const uint8_t Module[] = {
#include "module_nx2.inc"
};
static const char ModuleMark[] = "OpenKH-NX";

void Library::installModule() {
    if (paths.sd.empty()) return;
    const Bytes now(Module, Module + sizeof Module);
    const std::string p = paths.modules() + "/subsdk9";
    if (fileExists(p)) {
        Bytes b = readFile(p);
        if (b == now) return;
        if (std::search(b.begin(), b.end(), ModuleMark, ModuleMark + sizeof ModuleMark - 1) == b.end())
            throw Error(fmt(T("There is a module from another mod in %s. Remove it to use the app."), p.c_str()));
    }
    mkdirs(paths.modules());
    replaceChecked(p, now);
}

void Library::updateModule() {
    const std::string p = paths.modules() + "/subsdk9";
    if (!nx2 || paths.sd.empty() || !fileExists(p)) return;
    Bytes b = readFile(p);
    if (std::search(b.begin(), b.end(), ModuleMark, ModuleMark + sizeof ModuleMark - 1) != b.end()) installModule();
}

Library::GameOpen Library::gameOpen() const {
    if (!nx2) return GameOpen::No;
    auto busy = [](const std::string& p) {      // the console doesn't open for writing what another program has open
        if (!fileExists(p)) return false;
        FILE* f = fopen(p.c_str(), "r+b");
        if (f) fclose(f);
        return !f;
    };
    return busy(paths.firstPkg()) ? GameOpen::Packages : busy(paths.data() + "/module.txt") ? GameOpen::Yes : GameOpen::No;
}

bool Library::waitingGame() const {
    if (!nx2 || !fileExists(paths.need())) return false;
    const Bytes b = readFile(paths.need());
    std::set<Md5> asked;
    for (size_t i = 16; i + 16 <= b.size(); i += 16) { Md5 n; memcpy(n.data(), &b[i], 16); asked.insert(n); }
    std::vector<Package> index;                     // some may have been copied already
    for (auto pk : paths.g->packages) {
        auto l = locate(pk);
        if (l.first.empty()) return true;
        index.emplace_back();
        index.back().openKept(l.first + ".hed", l.first);
    }
    std::set<std::string> whole;
    std::vector<std::string> names;
    for (auto& m : mods) if (m.enabled && m.error.empty() && m.fits()) for (auto& n : gameFiles(m, false, &whole)) names.push_back(n);
    for (auto& n : names) {
        const Md5 k = md5(n);
        if (!asked.count(k)) continue;
        for (auto& q : index) if (auto* e = q.find(k)) { if (!q.has(*e, whole.count(n))) return true; break; }
    }
    return false;
}

Library::Started Library::lastStart(std::vector<std::string>* lines) const {
    auto all = readLines(paths.data() + "/module.txt");
    Started r = all.empty() ? Started::None : Started::Off;
    for (auto& l : all) if (l == "mods on" || startsWith(l, "from the card: ")) r = Started::On;
    if (lines) *lines = all;
    return r;
}

void Library::dropOriginals() { for (auto pk : paths.g->packages) removeTree(paths.kept() + "/" + pk); }

std::string Library::moduleError() const {
    std::string r;
    if (nx2) for (auto& l : readLines(paths.data() + "/module.txt")) if (startsWith(l, "error ")) r = l.substr(6);
    return r;
}

bool Library::gameUpdated() const {
    const std::string hed = paths.kept() + "/" + paths.g->first() + ".hed", len = paths.kept() + "/" + paths.g->first() + ".len", info = paths.contents + "/info.bin";
    if (!nx2 || !fileExists(hed) || fileSize(len) != 8 || fileSize(info) != 40) return nx2;
    return fileMd5(hed) != readState(paths.state()).base || rd<int64_t>(readFile(len), 0) != rd<int64_t>(readFile(info), 16);
}

int Library::askOriginals() {
    std::set<std::string> names, whole;
    for (auto& m : mods) if (m.error.empty() && m.fits()) for (auto& n : gameFiles(m, true, &whole)) names.insert(n);
    std::set<Md5> want[2];                          // the whole file, or only its header
    for (auto& n : names) want[!whole.count(n)].insert(md5(n));
    std::vector<Package> index;
    for (auto pk : paths.g->packages) {
        auto l = locate(pk);
        if (l.first.empty()) break;
        index.emplace_back();
        index.back().openKept(l.first + ".hed", l.first);
        index.back().label = pk;
    }
    const bool known = index.size() == paths.g->packages.size();
    Bytes b{'O', 'K', 'N', 'X', 'N', 'E', 'E', 'D', 0, 0, 0, 0, 0, 0, 0, 0};
    uint32_t n[2] = {0, 0};
    std::vector<std::set<std::string>> used(index.size());
    for (int light = 0; light < 2; light++) for (auto& w : want[light]) {
        if (known) {
            size_t i = 0;
            const HedEntry* e = nullptr;
            while (i < index.size() && !(e = index[i].find(w))) i++;
            if (!e) continue;                       // not in the game: there is nothing to copy
            if (light && index[i].hasSmall(w)) continue;
            used[i].insert(hex(w) + ".bin");
            if (index[i].has(*e)) continue;
        }
        if (n[0] + n[1] < 16384) { b.insert(b.end(), w.begin(), w.end()); n[light]++; }      // what the module takes at once
    }
    if (known) for (size_t i = 0; i < index.size(); i++)        // whatever no mod uses any more
        for (auto& f : listDir(paths.kept() + "/" + index[i].label)) if (!used[i].count(f.name)) remove((paths.kept() + "/" + index[i].label + "/" + f.name).c_str());
    if (known && !n[0] && !n[1]) { remove(paths.need().c_str()); return 0; }
    memcpy(&b[8], n, 8);
    mkdirs(paths.data());
    writeFile(paths.need(), b.data(), b.size());
    installModule();
    return known ? int(n[0] + n[1]) : -1;
}

void Library::extractBase(const Progress& cb) {
    if (paths.game.empty()) throw Error(T("This needs to read the game. Open the app holding R on the KINGDOM HEARTS icon."));
    int64_t total = 0, before = 0;
    for (auto pk : paths.g->packages) {
        int64_t n = fileSize(paths.game + "/" + pk + ".pkg");
        if (n > MaxPkg) throw Error(T("One of this game's packages is over 4 GB and doesn't fit on a FAT32 card. Use Settings > Keep the originals."));
        total += std::max<int64_t>(0, n);
    }
    int64_t avail = freeSpace(paths.root);
    if (avail >= 0 && avail < total + (64 << 20)) throw Error(fmt(T("%d MB free are needed on the SD card."), (int)(total >> 20)));
    State st = readState(paths.state());
    for (auto pk : paths.g->packages) {
        std::string g = paths.game + "/" + pk, o = paths.base() + "/" + pk;
        Bytes h = readFile(g + ".hed");
        bool ours = st.ok && hex(md5(h.data(), h.size())) == st.hed;
        std::string from = g + ".pkg"; int64_t size = 0;
        if (ours && locate(pk).second == Own) { h = readFile(paths.original()); from = paths.contents + "/" + pk + ".pkg"; size = st.baseSize; }
        else if (ours) throw Error(T("The game is being read with mods in. Use 'Remove all mods' first."));
        remove((o + ".hed").c_str());
        try {
            File in(from, "rb"), out(o + ".pkg", "wb");
            int64_t n = size ? size : in.size();
            in.seek(0);
            copyRange(in, out, n, [&](int64_t d) { if (!cb(std::string(T("Copying ")) + pk, (float)(before + d) / total)) throw Cancelled(); });
            out.close();
            before += n;
        } catch (...) { remove((o + ".pkg").c_str()); throw; }
        writeFile(o + ".hed", h.data(), h.size());  // the index goes last: without it, the copy isn't considered valid
    }
}

// ---------------------------------------------------------------- read permission

// For the four games of the collection at once: that way the loader doesn't have to be touched again when another one is added
static const std::vector<uint64_t> Programs = {0x010090C022978004, 0x010090C022978001, 0x010090C022978002, 0x010090C022978003};
// `now` is `original` plus our permission: the current one, or the one from 0.8.1, which was only for BBS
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
    if (ours) now = readFile(paths.hblCopy());          // we already changed it: start from the original again
    hblAllow(now, Programs);
    if (now == old) return;
    if (!ours) replaceChecked(paths.hblCopy(), old);
    replaceChecked(p, now);
}

// Only if the loader is still the one we changed: after updating Atmosphère the copy is no longer valid
bool Library::canRevoke() const {
    try {
        return !paths.sd.empty() && sameLoader(readFile(paths.hblCopy()), readFile(hblPath(paths.sd)));
    } catch (const std::exception&) { return false; }
}

void Library::revokeAccess() {
    if (!canRevoke()) throw Error(T("The homebrew loader has changed since then and there's nothing to undo."));
    replaceChecked(hblPath(paths.sd), readFile(paths.hblCopy()));
}

// ---------------------------------------------------------------- installing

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
        // Root of the mod: where mod.yml is, or where the package folders (bbs_first...) or atmosphere start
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
            throw Error(T("it has no mod.yml and no package (bbs_first, kh1_first...), atmosphere or kaihen folders"));
        }
        int64_t total = 1, done = 0;
        for (auto& e : z.entries) total += e.size;
        int64_t avail = freeSpace(paths.root);
        if (avail >= 0 && avail < total + (16 << 20)) throw Error(T("there's no space on the SD card"));
        removeTree(tmp);
        std::string last;
        for (auto& e : z.entries) {
            if (!startsWith(e.name, prefix.c_str()) || e.name.back() == '/') continue;
            std::string rel = e.name.substr(prefix.size());
            if (!safeRelative(rel)) throw Error(T("path not allowed: ") + rel);
            std::string o = tmp + "/" + rel, dir = o.substr(0, o.rfind('/'));
            if (dir != last) { mkdirs(dir); last = dir; }
            z.extract(e, o, [&](int64_t n) { done += n; if (!cb(id, (float)done / total)) throw Cancelled(); });
            if (e.size < 1024 && e.size > 40) {     // GitHub doesn't include Git LFS files in the zip
                Bytes b = readFile(o);
                if (!memcmp(b.data(), "version https://git-lfs", 23)) throw Error(T("it uses Git LFS and GitHub leaves those files out of the download (") + rel + ")");
            }
        }
        if (!repo.empty()) {
            std::string s = repo + "\n" + (z.comment.size() == 40 ? z.comment : "?") + "\n";
            writeFile(tmp + "/" + SourceFile, s.data(), s.size());
        }
        // A mod for another game goes to that game's folder
        if (!loadMod(tmp, id, *of).fits()) for (auto& g : games()) if (loadMod(tmp, id, g).fits()) { of = &g; break; }
        dest = paths.mods(*of) + "/" + id;
        mkdirs(dest.substr(0, dest.rfind('/')));
        removeTree(dest);
        if (rename(tmp.c_str(), dest.c_str())) throw Error(T("the mod's folder can't be created"));
    } catch (...) { removeTree(tmp); throw; }
    return of;
}

std::vector<std::string> Library::installZips(const Progress& cb) {
    std::vector<std::string> report;
    for (auto& it : listDir(paths.install())) {
        std::string ext = extensionOf(it.name), src = paths.install() + "/" + it.name;
        if (it.isDir || (ext != ".zip" && !endsWith(ext, "pcpatch"))) continue;
        try {
            const Game* of = installZip(src, cleanName(stemOf(it.name)), "", [&](const std::string&, float v) { return cb(T("Installing ") + it.name, v); });
            mkdirs(paths.install() + "/done");
            moveFile(src, paths.install() + "/done/" + it.name);
            report.push_back(T("Installed: ") + it.name + (of == paths.g ? "" : std::string(" (") + of->title + ")"));
        } catch (const Cancelled&) { throw; }
        catch (const std::exception& e) { report.push_back(it.name + ": " + e.what()); }
    }
    save();
    load();
    return report;
}
