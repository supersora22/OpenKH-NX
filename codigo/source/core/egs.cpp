#include "egs.h"
#include <cstring>
#include <zlib.h>

static const uint8_t MasterKey[256] = {
#include "egs_key.inc"
};

EgsKey::EgsKey(const AssetHeader& h) {
    static const uint8_t sc[10] = {1, 2, 4, 8, 16, 32, 64, 128, 0x1B, 0x36};
    uint8_t seed[16], k[0xB0];
    memcpy(seed, &h, 16);
    for (int i = 0; i < 16; i++) k[i] = seed[i] ? seed[i] : i;
    for (int i = 0; i < 40; i++) {
        uint8_t f[4]; memcpy(f, k + 12 + i * 4, 4);
        if (i % 4 == 0) {
            uint8_t g[4] = {(uint8_t)(MasterKey[f[1]] ^ sc[i / 4]), MasterKey[f[2]], MasterKey[f[3]], MasterKey[f[0]]};
            memcpy(f, g, 4);
        }
        for (int j = 0; j < 4; j++) k[16 + i * 4 + j] = k[i * 4 + j] ^ f[j];
    }
    memset(x, 0, 16);
    for (int p = 0; p < 11; p++) for (int j = 0; j < 16; j++) x[j] ^= k[p * 16 + j];
}
void EgsKey::apply(Bytes& d) const {
    for (size_t i = 0; i < d.size() && i < 256; i++) d[i] ^= x[i & 15];
}

Bytes zCompress(const Bytes& in) {
    uLongf n = compressBound(in.size());
    Bytes out(n);
    if (compress2(out.data(), &n, in.data(), in.size(), Z_DEFAULT_COMPRESSION) != Z_OK) throw Error(T("Error al comprimir"));
    out.resize(n);
    return out;
}
Bytes zDecompress(const Bytes& in, size_t expected) {
    Bytes out(expected);
    z_stream z{};
    if (inflateInit(&z) != Z_OK) throw Error(T("zlib no disponible"));
    uint8_t dummy;
    z.next_in = const_cast<Bytef*>(in.data()); z.avail_in = in.size();
    z.next_out = expected ? out.data() : &dummy; z.avail_out = expected;
    int r = inflate(&z, Z_FINISH);
    size_t got = z.total_out;
    inflateEnd(&z);
    if ((r != Z_STREAM_END && r != Z_BUF_ERROR && r != Z_OK) || got != expected) throw Error(T("Datos comprimidos corruptos en el paquete"));
    return out;
}
Bytes decodeBlob(Bytes raw, int32_t comp, int32_t dec, const EgsKey& key) {
    if (comp > -2) key.apply(raw);
    if (comp >= 0) return zDecompress(raw, dec);
    raw.resize(dec);
    return raw;
}
Bytes packBlob(const Bytes& data, int32_t& comp) {
    Bytes out = comp >= 0 ? zCompress(data) : data;
    out.resize(align16(out.size()), comp >= 0 ? 0 : 0xCD);
    if (comp >= 0) comp = (int32_t)out.size();
    return out;
}

Bytes Asset::original() const { return decodeBlob(rawOriginal, header.compressed, header.decompressed, EgsKey(header)); }

void Package::load(const std::string& hed) {
    Bytes h = readFile(hed);
    if (h.empty() || h.size() % 32) throw Error(T("Índice no válido: ") + hed);
    entries.resize(h.size() / 32);
    memcpy(entries.data(), h.data(), h.size());
    hedPath = hed;
    hedMd5 = md5(h.data(), h.size());
    index_.clear();
    for (size_t i = 0; i < entries.size(); i++) index_.emplace(entries[i].name, i);
}
void Package::open(const std::string& hed, const std::string& pkg, size_t buffer, int64_t limit) {
    load(hed);
    kept_.clear();
    pkg_.open(pkg, "rb", buffer);
    pkgSize = pkg_.size();
    if (limit && pkgSize < limit) throw Error(T("Paquete incompleto: ") + pkg);
    if (limit) pkgSize = limit;
    pkgPath = pkg;
    for (auto& e : entries)
        if (e.offset < 0 || e.dataLength < 0 || e.offset + e.dataLength > pkgSize)
            throw Error(T("El .hed y el .pkg no corresponden entre si: ") + pkg);
}
void Package::openKept(const std::string& hed, const std::string& dir) {
    load(hed);
    kept_ = dir; pkgPath = dir; pkgSize = 0; current_ = {};
}
void Package::select(const Md5& name) {
    if (!partial() || (pkgSize && current_ == name)) return;
    auto* e = find(name);
    if (!e || !has(*e)) throw NeedGame(T("Hace falta leer el juego."));
    pkg_.open(keptFile(kept_, *e), "rb");
    pkgSize = pkg_.size();
    current_ = name;
}
void Package::keep(const HedEntry& e, const std::string& dir) {
    std::string p = keptFile(dir, e);
    if (partial() || fileSize(p) == e.dataLength) return;
    try {
        File out(p + ".tmp", "wb");
        Bytes b(1 << 20);
        file().seek(e.offset);
        for (int64_t left = e.dataLength; left > 0;) {
            size_t k = (size_t)std::min<int64_t>(left, b.size());
            file().read(b.data(), k);
            out.write(b.data(), k);
            left -= k;
        }
        out.close();
        moveFile(p + ".tmp", p);
    } catch (...) { remove((p + ".tmp").c_str()); throw; }
}
const HedEntry* Package::find(const Md5& n) const {
    auto it = index_.find(n);
    return it == index_.end() ? nullptr : &entries[it->second];
}
Asset Package::read(const HedEntry& e, bool withData) {
    Asset a;
    if (e.dataLength < 16) throw Error(T("Entrada vacia en ") + pkgPath);
    a.name = e.name;
    select(e.name);
    const int64_t start = partial() ? 0 : e.offset;
    file().seek(start);
    file().read(&a.header, 16);
    int32_t n = a.header.remastered < 0 ? 0 : a.header.remastered;
    int32_t size = a.header.compressed >= 0 ? a.header.compressed : a.header.decompressed;
    if (a.header.decompressed < 0 || size < 0 || 16 + (int64_t)n * 48 + size > e.dataLength)
        throw Error(T("Entrada corrupta en ") + pkgPath);
    a.rem.resize(n);
    if (n) file().read(a.rem.data(), n * sizeof(RemEntry));
    int64_t data = start + 16 + (int64_t)n * 48;
    a.remStart = data + align16(size);
    if (withData) { a.rawOriginal.resize(size); file().read(a.rawOriginal.data(), size); }
    return a;
}
Bytes Package::readRem(const Asset& a, size_t index) {
    select(a.name);
    int64_t pos = a.remStart;
    auto sz = [&](size_t i) { return align16(a.rem[i].compressed >= 0 ? a.rem[i].compressed : a.rem[i].decompressed); };
    for (size_t i = 0; i < index; i++) pos += sz(i);
    if (pos + (int64_t)sz(index) > pkgSize) throw Error(T("Recurso HD corrupto en ") + pkgPath);
    Bytes b(sz(index));
    file().seek(pos);
    file().read(b.data(), b.size());
    return b;
}
