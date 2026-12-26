#include "zip.h"
#include <cstring>
#include <zlib.h>

Zip::Zip(const std::string& path) : f_(path, "rb") {
    int64_t size = f_.size();
    size_t tail = (size_t)std::min<int64_t>(size, 65557);
    Bytes b(tail);
    f_.seek(size - tail);
    f_.read(b.data(), tail);
    int64_t p = (int64_t)tail - 22;
    while (p >= 0 && memcmp(&b[p], "PK\5\6", 4)) p--;
    if (p < 0) throw Error(T("No es un .zip válido (los .rar y .7z no sirven)"));
    size_t cl = rd<uint16_t>(b, p + 20);
    if (p + 22 + cl <= tail) comment.assign((char*)&b[0] + p + 22, cl);
    int n = rd<uint16_t>(b, p + 10);
    uint32_t cdSize = rd<uint32_t>(b, p + 12), cdOff = rd<uint32_t>(b, p + 16);
    if (n == 0xffff || cdOff == 0xffffffff) throw Error(T("Zip64 no admitido"));
    if ((int64_t)cdOff + cdSize > size) throw Error(T("Zip incompleto"));
    Bytes c(cdSize);
    f_.seek(cdOff);
    f_.read(c.data(), cdSize);
    size_t q = 0;
    while (n-- > 0) {
        if (rd<uint32_t>(c, q) != 0x02014b50) throw Error(T("Zip corrupto"));
        ZipEntry e;
        e.flags = rd<uint16_t>(c, q + 8); e.method = rd<uint16_t>(c, q + 10); e.crc = rd<uint32_t>(c, q + 16);
        e.compressed = rd<uint32_t>(c, q + 20); e.size = rd<uint32_t>(c, q + 24); e.header = rd<uint32_t>(c, q + 42);
        size_t nl = rd<uint16_t>(c, q + 28), skip = nl + rd<uint16_t>(c, q + 30) + rd<uint16_t>(c, q + 32);
        if (q + 46 + nl > c.size()) throw Error(T("Zip corrupto"));
        e.name = normPath(std::string((char*)&c[q] + 46, nl));
        entries.push_back(e);
        q += 46 + skip;
    }
}

void Zip::extract(const ZipEntry& e, const std::string& dest, const std::function<void(int64_t)>& tick) {
    if (e.flags & 1) throw Error(T("El zip tiene contraseña"));
    if (e.method != 0 && e.method != 8) throw Error(T("Compresión de zip no admitida en ") + e.name);
    uint8_t h[30];
    f_.seek(e.header);
    f_.read(h, 30);
    if (memcmp(h, "PK\3\4", 4)) throw Error(T("Zip corrupto"));
    f_.seek(e.header + 30 + (h[26] | h[27] << 8) + (h[28] | h[29] << 8));
    File out(dest, "wb");
    Bytes in(256 * 1024), buf(512 * 1024);
    int64_t left = e.compressed, total = 0;
    uint32_t crc = 0;
    z_stream z{};
    if (e.method == 8 && inflateInit2(&z, -15) != Z_OK) throw Error(T("zlib no disponible"));
    struct End { z_stream* z; bool on; ~End() { if (on) inflateEnd(z); } } end{&z, e.method == 8};
    auto put = [&](const uint8_t* d, size_t n) {
        total += n;
        if (total > e.size) throw Error(T("Zip corrupto: ") + e.name);
        crc = crc32(crc, d, n);
        out.write(d, n);
        tick(n);
    };
    int r = Z_OK;
    while (left > 0 && r != Z_STREAM_END) {
        size_t n = (size_t)std::min<int64_t>(left, in.size());
        f_.read(in.data(), n);
        left -= n;
        if (e.method == 0) { put(in.data(), n); continue; }
        z.next_in = in.data(); z.avail_in = n;
        do {
            z.next_out = buf.data(); z.avail_out = buf.size();
            r = inflate(&z, Z_NO_FLUSH);
            if (r != Z_OK && r != Z_STREAM_END && r != Z_BUF_ERROR) throw Error(T("Zip corrupto: ") + e.name);
            put(buf.data(), buf.size() - z.avail_out);
        } while (r != Z_STREAM_END && (z.avail_in || !z.avail_out));
    }
    if (total != e.size || crc != e.crc) throw Error(T("Zip corrupto: ") + e.name);
    out.close();
}
