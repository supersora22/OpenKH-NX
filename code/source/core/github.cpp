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
    else if (b != std::string::npos) {      // github.com/user/repo/tree/branch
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

// "user/repo@branch" -> "user/repo" and the reference GitHub understands
static std::string repoPath(const std::string& r) { return r.substr(0, r.find('@')); }
static std::string repoRef(const std::string& r) { size_t p = r.find('@'); return p == std::string::npos ? "HEAD" : "refs/heads/" + r.substr(p + 1); }
static std::string rawUrl(const std::string& r, const char* file) { return "https://raw.githubusercontent.com/" + repoPath(r) + "/" + repoRef(r) + "/" + file; }

namespace {
// Walks the JSON and hands over each value with its path
struct Json {
    const std::string& s; size_t i = 0; std::function<void(const std::vector<std::string>& path, const std::string& text)> found;
    [[noreturn]] void bad() { throw Error(fmt(T("The catalogue has a mistake (position %d)"), (int)i)); }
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
    if (!whole) throw Error(T("GitHub didn't return the whole file list"));
    r.erase(std::remove_if(r.begin(), r.end(), [](auto& x) { return x.size < 0; }), r.end());      // folders
    return r;
}
std::vector<TaggedRepo> parseSearch(const std::string& json) {
    std::vector<TaggedRepo> r;
    readJson(json, [&](const std::vector<std::string>& path, const std::string& v) {
        if (path.size() < 3 || path[0] != "items") return;
        if (path.size() == 3 && path[2] == "full_name") r.push_back({parseRepo(v), {}, ""});
        else if (path.size() == 4 && path[2] == "topics" && !r.empty()) r.back().topics.push_back(v);
        else if (path.size() == 3 && path[2] == "description" && !r.empty() && v != "null") r.back().about = v;
    });
    r.erase(std::remove_if(r.begin(), r.end(), [](auto& x) { return x.repo.empty(); }), r.end());
    return r;
}

static bool same(const std::string& a, const std::string& b) { return toLower(a) == toLower(b); }

static std::string catalogUrl(const std::string& l) {
    if (startsWith(l, "https://") && endsWith(l, ".json")) return l;
    std::string p = parseRepo(l);
    if (p.empty()) throw Error(T("not user/repository"));
    return rawUrl(p, "downloadable-mods.json");
}

int Github::addCatalog(const std::string& text) {
    std::string l = trim(text), url = catalogUrl(l);
    if (url != l) l = parseRepo(l);
    int n = (int)parseCatalog(httpText(net, url), lib.paths.g->id).size();    // if it can't be read, it isn't saved
    std::string s;
    for (auto& x : readLines(lib.paths.catalogs())) { if (toLower(x) == toLower(l)) return n; s += x + "\n"; }
    s += l + "\n";
    writeFile(lib.paths.catalogs(), s.data(), s.size());
    return n;
}

// Only letters and digits, in lower case and without accents
static std::string plain(const std::string& s) {
    static const char Latin[] = "aaaaaaaceeeeiiiidnooooo ouuuuypsaaaaaaaceeeeiiiidnooooo ouuuuypy";       // U+00C0 to U+00FF
    std::string r;
    for (size_t i = 0; i < s.size(); i++) {
        const unsigned char c = s[i];
        if (c == 0xC3 && i + 1 < s.size() && ((unsigned char)s[i + 1] & 0xC0) == 0x80) { const char l = Latin[(unsigned char)s[++i] & 63]; if (l != ' ') r += l; }
        else if (c >= 'A' && c <= 'Z') r += (char)(c + 32);
        else if (c >= 0x80 || (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9')) r += (char)c;
    }
    return r;
}
bool matches(const std::string& text, const std::string& words) {
    const std::string t = plain(text);
    for (size_t i = 0; i < words.size();) {
        size_t e = std::min(words.find(' ', i), words.size());
        if (t.find(plain(words.substr(i, e - i))) == std::string::npos) return false;
        i = e + 1;
    }
    return true;
}
bool matches(const CatalogMod& m, const std::string& words) { return matches(m.title + " " + m.repo + " " + m.author + " " + m.description, words); }

Catalog Github::catalog(const Progress& cb) {
    Catalog r;
    std::string file = lib.paths.catalogs();
    auto lines = readLines(file);
    // Lists that earlier versions added by themselves: mods are found by their topic now. The PC one is only removed as 0.3.0 left it
    const bool pcOnly = lines.size() == 2 && startsWith(lines[0], "# Catálogos") && lines[1] == "OpenKH/mods-manager-feed";
    auto retired = [&](const std::string& l) { return same(l, "supersora22/nswitch-kh-mods") || (pcOnly && l[0] != '#'); };
    if (std::any_of(lines.begin(), lines.end(), retired)) {
        std::string d = "# Mod catalogues for Switch, one per line: user/repository with downloadable-mods.json. Delete a line to remove it.\n";
        for (auto& l : lines) if (l[0] != '#' && !retired(l)) d += l + "\n";
        writeFile(file, d.data(), d.size());
    }
    auto step = [&](const std::string& s, float v) { if (!cb(s, v)) throw Cancelled(); };
    std::vector<std::string> repos, hidden;
    int good = 0; std::string last;
    for (auto& l : readLines(file)) {
        if (l[0] == '#') continue;
        step(T("Catalogue ") + l, 0.02f);
        try {
            const std::string json = httpText(net, catalogUrl(l));
            for (auto& x : parseHidden(json)) hidden.push_back(x);
            for (auto& x : parseCatalog(json, lib.paths.g->id)) if (std::none_of(repos.begin(), repos.end(), [&](auto& y) { return same(x, y); })) repos.push_back(x);
            good++;
        } catch (const std::exception& e) { last = l + ": " + e.what(); warnings.push_back(last); }
    }
    // The ones tagged on GitHub by their authors, as OpenKH does with openkh-mod. They go after the ones in the lists
    for (auto& x : repos) r.pending.push_back({x, "", true});
    step(T("Searching GitHub"), 0.4f);
    try {
        const size_t Page = 100;            // the most GitHub gives at once, up to 1000 in total
        for (int page = 1; page <= 10; page++) {
            auto found = parseSearch(httpText(net, "https://api.github.com/search/repositories?q=topic:" + topic + "+fork:true&sort=updated&per_page=" + std::to_string(Page) + "&page=" + std::to_string(page)));
            for (auto& t : found) {
                auto is = [&](const std::string& x) { return same(repoPath(x), t.repo); };      // in a list it can have @branch
                if (std::any_of(r.pending.begin(), r.pending.end(), [&](auto& x) { return is(x.repo); }) || std::any_of(hidden.begin(), hidden.end(), is)) continue;
                // The game topics are optional, and save reading the details of mods for other games
                bool mine = false, other = false;
                for (auto& g : t.topics) for (const char* k : {"bbs", "kh1", "kh2", "kh3d", "ddd", "recom"}) if (g == k) (g == lib.paths.g->id ? mine : other) = true;
                if (mine || !other) r.pending.push_back({t.repo, t.about, false});
            }
            good++;
            if (found.size() < Page) break;
            step(T("Searching GitHub"), 0.4f + 0.06f * page);
        }
    } catch (const Cancelled&) { throw; }
    catch (const std::exception& e) { last = std::string(T("GitHub search: ")) + e.what(); warnings.push_back(last); }
    if (!good && !last.empty()) throw Error(last);
    return r;
}

void Github::readMore(Catalog& c, const std::string& words, const Progress& cb) {
    std::vector<Catalog::Pending> lost;     // the connection failed with them
    auto giveBack = [&] { c.pending.insert(c.pending.begin(), lost.begin(), lost.end()); lost.clear(); };
    auto like = [&](const Catalog::Pending& p) { return matches(p.repo + " " + p.about, words); };
    // When nothing looks like it any more, the rest are read: the title in mod.yml can be different
    const bool alike = !words.empty() && std::any_of(c.pending.begin(), c.pending.end(), like);
    for (int got = 0; got < Batch;) {
        auto next = alike ? std::find_if(c.pending.begin(), c.pending.end(), like) : c.pending.begin();
        if (next == c.pending.end()) break;
        if (!cb(next->repo, (float)got / Batch)) { giveBack(); throw Cancelled(); }
        const Catalog::Pending p = *next;
        c.pending.erase(next);
        CatalogMod m;
        m.repo = m.title = p.repo;
        bool ok = p.listed;             // tagged ones, only if they have a mod.yml for this game
        try {
            std::string y;
            if (!p.listed) {
                // The Switch branch comes first. The main one is only used if GitHub answers that it doesn't exist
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
            lost.clear();
        } catch (const HttpError&) { lost.clear(); }        // no details: the repository name is shown
        catch (const std::exception&) {
            lost.push_back(p);
            if (lost.size() == 2) { giveBack(); throw; }    // no connection: don't wait for all of them
            if (!p.listed) continue;
            lost.clear();
        }
        for (auto& x : lib.mods) m.installed |= same(x.repo, m.repo);
        if (!ok) continue;
        c.mods.push_back(m);
        got++;
    }
}

std::string Github::headCommit(const std::string& repo) {
    // The same thing git asks for; it doesn't use up the API limit. Lines "...<40 hex> <ref>" followed by \0 or \n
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
    if (sha.empty() && any && ref != " HEAD") throw Error(T("there is no branch ") + repo.substr(repo.find('@') + 1) + T(" in ") + repoPath(repo));
    if (sha.size() != 40 || sha.find_first_not_of("0123456789abcdef") != std::string::npos) throw Error(T("can't check the version of ") + repo);
    return sha;
}

std::map<std::string, std::string> Github::heads(const std::vector<ModSource>& mods, const Progress& cb) {
    std::map<std::string, std::string> r;
    int failed = 0;
    for (size_t i = 0; i < mods.size(); i++) {
        const std::string key = toLower(mods[i].repo);
        if (r.count(key)) continue;
        if (!cb(mods[i].repo, (float)i / mods.size())) throw Cancelled();
        try { r[key] = headCommit(mods[i].repo); failed = 0; }
        catch (const std::exception& e) {
            warnings.push_back(mods[i].repo + ": " + e.what());
            if (!dynamic_cast<const HttpError*>(&e) && ++failed == 2) break;      // no connection: don't wait for all of them
        }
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

// Compares what is on the SD card with GitHub's file list and downloads only what differs
bool Github::installChanges(const Mod& m, const Progress& cb) {
    const std::string text = T("Comparing with GitHub");
    if (!cb(text, 0)) throw Cancelled();
    const std::string commit = headCommit(m.repo);
    std::vector<RepoFile> files = parseTree(httpText(net, "https://api.github.com/repos/" + repoPath(m.repo) + "/git/trees/" + commit + "?recursive=1", 32 << 20));
    // The root of the mod is the folder with mod.yml, the same as when installing it from the zip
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
        if (!safeRelative(f.path)) throw Error(T("path not allowed: ") + f.path);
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
    // Each loose file is a connection: with many changes the whole zip is faster
    if (bytes + (int64_t)need.size() * (3 << 19) >= total && need.size() > 3) return false;
    int64_t avail = freeSpace(lib.paths.root);
    if (avail >= 0 && avail < bytes + (16 << 20)) throw Error(T("There's no space on the SD card to download it"));

    // Everything is downloaded and checked separately first; the mod isn't touched until then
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
            if (!cb(fmt(T("Downloading changes: %d of %d (%.1f MB)"), (int)i + 1, (int)need.size(), got / 1048576.0), 0.3f + 0.65f * (float)got / (bytes + 1))) throw Cancelled();
        });
        w.close();
        if (h.hex() != f.sha) throw Error(T("The download arrived damaged: ") + f.path);
        if (start == "version https://git-lfs") throw Error(T("it uses Git LFS and GitHub leaves those files out of the download (") + f.path + ")");
        i++; tries = 0;
    } catch (const Cancelled&) { throw; }
    catch (const std::exception&) { if (++tries == 3) throw; }      // a single cut doesn't force downloading everything
    // If it is cut off from here on, the version "?" makes the next update repair it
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
    summary = need.empty() && !gone ? T("You already had the latest version: there was nothing to download.") : fmt(T("Only the changes were downloaded: %d file(s), %.1f MB."), (int)need.size(), bytes / 1048576.0);
    return true;
}

const Game* Github::install(const std::string& repo, const Progress& cb) {
    summary.clear();
    for (auto& m : lib.mods) if (same(m.repo, repo) && m.error.empty()) {
        const Mod old = m;
        bool done = false;
        try { done = installChanges(old, cb); }
        catch (const Cancelled&) { throw; }
        catch (const std::exception& e) { warnings.push_back(e.what()); }       // without GitHub's list: the whole mod is downloaded, like the first time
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
            if (got > 0xF0000000LL) throw Error(T("The mod is too big"));
            if (avail >= 0 && got * 2 + (32 << 20) > avail) throw Error(T("There's no space on the SD card to download it"));
            f.write(d, n);
            // GitHub doesn't usually give the size: the bar is only a rough guide
            float v = total > 0 ? (float)got / total : 1 - 1 / (1 + got / 3e7f);
            if (!cb(fmt(T("Downloading %s (%.1f MB)"), repo.c_str(), got / 1048576.0), 0.7f * v)) throw Cancelled();
        });
        f.close();
    }
    std::string id = repo;      // each branch is a different mod, in its own folder
    for (size_t i = id.find('@'); i < id.size(); i++) if (id[i] == '/') id[i] = '_';
    const Game* of = lib.installZip(zip, id, repo, [&](const std::string&, float v) { return cb(T("Unpacking ") + repo, 0.7f + 0.3f * v); });
    lib.save();
    lib.load();
    return of;
}
