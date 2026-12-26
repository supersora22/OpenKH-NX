#include "extract.h"
#include "bbs_names.inc"
#include "kh1_names.inc"
#include "kh2_names.inc"
#include <algorithm>
#include <set>

static std::string hashOf(const std::string& p) { Bytes b = readFile(p); return hex(md5(b.data(), b.size())); }

GameFiles::GameFiles(const Paths& p, const Progress& cb) : out_(p.extracted()) {
    if (!cb(T("Preparando los nombres"), 0.1f)) throw Cancelled();
    std::map<Md5, std::string> names;
    {
        Bytes t = p.g == findGame("kh2") ? zDecompress(Bytes(NamesKh2Z, NamesKh2Z + sizeof NamesKh2Z), NamesKh2Size) : p.g == findGame("kh1") ? zDecompress(Bytes(NamesKh1Z, NamesKh1Z + sizeof NamesKh1Z), NamesKh1Size) : zDecompress(Bytes(NamesZ, NamesZ + sizeof NamesZ), NamesSize);
        for (auto a = t.begin(); a < t.end();) {
            auto b = std::find(a, t.end(), '\n');
            std::string s(a, b);
            if (!s.empty()) names.emplace(md5(s), s);
            a = b == t.end() ? b : b + 1;
        }
    }
    // Siempre el juego original: ni mods compilados ni paquetes puestos a mano
    std::string built;
    auto st = readLines(p.state());
    if (!st.empty()) built = st[0];
    std::set<Md5> seen;
    const auto& pk = p.g->packages;
    for (int i = 0; i < (int)pk.size(); i++) {
        if (!cb(std::string(T("Leyendo ")) + pk[i], 0.3f + 0.6f * i / pk.size())) throw Cancelled();
        std::string f;
        for (auto& d : {p.game, p.base()})
            if (f.empty() && !d.empty() && fileExists(d + "/" + pk[i] + ".hed") && fileExists(d + "/" + pk[i] + ".pkg")) f = d + "/" + pk[i];
        if (f.empty()) throw Error(T("Para esto hay que leer el juego. Abre la app con R sobre el icono de KINGDOM HEARTS."));
        std::string hed = f + ".hed", pkg = f + ".pkg"; int64_t limit = 0;
        // Con nuestros mods puestos, el original es el principio del paquete instalado
        if (st.size() >= 3 && hashOf(hed) == built && fileExists(p.original()) && hashOf(p.original()) == st[1]) { hed = p.original(); limit = atoll(st[2].c_str()); }
        pkgs_.push_back(std::make_unique<Package>());
        pkgs_[i]->open(hed, pkg, 128 * 1024, limit);
        if (!built.empty() && hex(pkgs_[i]->hedMd5) == built) throw Error(T("El juego se está leyendo con los mods ya puestos. Usa 'Quitar todos los mods' y vuelve a abrir la app."));
        headers_.push_back(std::make_unique<Package>());    // con poco búfer, para leer solo cabeceras
        headers_[i]->open(hed, pkg, 4096, limit);
        auto& es = pkgs_[i]->entries;
        for (size_t k = 0; k < es.size(); k++) {
            if (es[k].dataLength < 16 || !seen.insert(es[k].name).second) continue;
            auto it = names.find(es[k].name);
            std::string n = it == names.end() ? "sin_nombre/" + hex(es[k].name) + ".dat" : normPath(it->second);
            if (safeRelative(n)) items_.push_back({n, i, k});
        }
    }
    std::sort(items_.begin(), items_.end(), [](auto& a, auto& b) { return a.name < b.name; });
}

std::pair<size_t, size_t> GameFiles::range(const std::string& x) const {
    auto a = std::lower_bound(items_.begin(), items_.end(), x, [](const Item& i, const std::string& s) { return i.name < s; });
    auto b = a;
    bool dir = x.empty() || x.back() == '/';
    while (b != items_.end() && (dir ? startsWith(b->name, x.c_str()) : b->name == x)) ++b;
    return {a - items_.begin(), b - items_.begin()};
}

std::vector<GameFiles::Node> GameFiles::list(const std::string& dir) const {
    std::vector<Node> dirs, files;
    Node all;
    all.isAll = true;
    auto r = range(dir);
    for (size_t i = r.first; i < r.second; i++) {
        auto& it = items_[i];
        int64_t size = pkgs_[it.pkg]->entries[it.entry].actualLength;
        std::string n = it.name.substr(dir.size());
        size_t s = n.find('/');
        bool d = s != std::string::npos;
        if (d) n.resize(s);
        auto& v = d ? dirs : files;
        if (v.empty() || v.back().name != n) { Node x; x.name = n; x.isDir = d; v.push_back(x); }
        v.back().count++; v.back().size += size;
        all.count++; all.size += size;
    }
    std::vector<Node> o{all};
    o.insert(o.end(), dirs.begin(), dirs.end());
    o.insert(o.end(), files.begin(), files.end());
    return o;
}

ExtractResult GameFiles::extract(const std::string& what, bool hd, const Progress& cb) {
    ExtractResult res;
    auto r = range(what);
    size_t n = r.second - r.first, k = 0;
    if (!n) throw Error(T("No existe en el juego: ") + what);

    // 1. Qué falta por extraer y cuánto ocupa. Se leen en el orden del paquete, que es más rápido.
    struct Job { const Item* it; bool orig; std::vector<size_t> rem; int64_t bytes; };
    std::vector<const Item*> order;
    for (size_t i = r.first; i < r.second; i++) order.push_back(&items_[i]);
    std::sort(order.begin(), order.end(), [&](auto* a, auto* b) { return a->pkg != b->pkg ? a->pkg < b->pkg : a->entry < b->entry; });
    std::vector<Job> jobs;
    int64_t total = 0, onDisk = 0, done = 0;
    auto hdName = [](const RemEntry& e) { return normPath(e.str()); };
    for (auto* it : order) {
        if (!cb(T("Calculando el tamaño"), 0.05f * k++ / n)) throw Cancelled();
        try {
            auto& pk = *headers_[it->pkg];
            Asset a = pk.read(pk.entries[it->entry], false);
            Job j{it, fileSize(out_ + "/original/" + it->name) != a.header.decompressed, {}, 0};
            if (j.orig) { j.bytes += a.header.decompressed; onDisk += a.header.decompressed + 32768; }
            else res.skipped++;
            for (size_t i = 0; hd && i < a.rem.size(); i++) {
                std::string h = hdName(a.rem[i]);
                if (!safeRelative(h) || fileSize(out_ + "/remastered/" + it->name + "/" + h) == a.rem[i].decompressed) continue;
                j.rem.push_back(i);
                j.bytes += a.rem[i].decompressed; onDisk += a.rem[i].decompressed + 32768;
            }
            if (!j.orig && j.rem.empty()) continue;
            total += j.bytes;
            jobs.push_back(std::move(j));
        } catch (const std::exception& e) { res.warnings.push_back(it->name + ": " + e.what()); }
    }
    mkdirs(out_);
    int64_t avail = freeSpace(out_);
    if (avail >= 0 && avail < onDisk + (64 << 20))
        throw Error(fmt(T("Falta espacio en la SD: hacen falta unos %d MB y hay %d MB libres."), (int)((onDisk >> 20) + 64), (int)(avail >> 20)));

    // 2. Escribir
    std::string lastDir;
    auto put = [&](const std::string& path, const Bytes& b) {
        std::string d = path.substr(0, path.rfind('/'));
        if (d != lastDir) { mkdirs(d); lastDir = d; }
        try { writeFile(path, b.data(), b.size()); }
        catch (...) { remove(path.c_str()); throw; }
        done += b.size();
    };
    for (auto& j : jobs) {
        auto step = [&] { if (!cb(j.it->name, 0.05f + 0.95f * (total ? (double)done / total : 1))) throw Cancelled(); };
        step();
        auto& pk = *pkgs_[j.it->pkg];
        Asset a;
        Bytes orig;
        // Un archivo dañado se avisa y se sigue; un fallo al escribir en la SD lo detiene todo
        try { a = pk.read(pk.entries[j.it->entry], j.orig); if (j.orig) orig = a.original(); }
        catch (const std::exception& e) { res.warnings.push_back(j.it->name + ": " + e.what()); continue; }
        if (j.orig) { put(out_ + "/original/" + j.it->name, orig); res.files++; }
        EgsKey key(a.header);
        for (size_t i : j.rem) {
            step();
            Bytes b;
            try { b = decodeBlob(pk.readRem(a, i), a.rem[i].compressed, a.rem[i].decompressed, key); }
            catch (const std::exception& e) { res.warnings.push_back(j.it->name + "/" + a.rem[i].str() + ": " + e.what()); continue; }
            put(out_ + "/remastered/" + j.it->name + "/" + hdName(a.rem[i]), b);
            res.hd++;
        }
    }
    cb(T("Listo"), 1);
    return res;
}
