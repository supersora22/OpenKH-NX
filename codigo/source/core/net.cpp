#include "net.h"
#include <cstring>

namespace {
struct Reader {
    Stream& s; uint8_t buf[32768]; size_t pos = 0, len = 0;
    explicit Reader(Stream& st) : s(st) {}
    bool fill() { if (pos < len) return true; pos = 0; len = s.read(buf, sizeof buf); return len > 0; }
    std::string line() {
        std::string r;
        while (fill()) {
            char c = buf[pos++];
            if (c == '\n') { if (!r.empty() && r.back() == '\r') r.pop_back(); return r; }
            if (r.size() > 16384) break;
            r += c;
        }
        throw Error(T("Respuesta incompleta del servidor"));
    }
};
}

void httpGet(const Connector& net, const std::string& first, const Sink& sink) {
    std::string url = first;
    for (int hop = 0; hop < 6; hop++) {
        if (!startsWith(url, "https://")) throw Error(T("Solo se admiten direcciones https"));
        size_t p = url.find('/', 8);
        std::string host = url.substr(8, p == std::string::npos ? p : p - 8), path = p == std::string::npos ? "/" : url.substr(p);
        if (host.empty() || host.find_first_of("@: \r\n") != std::string::npos || path.find_first_of(" \r\n") != std::string::npos) throw Error(T("Dirección no válida: ") + url);
        auto c = net(host);
        std::string q = "GET " + path + " HTTP/1.1\r\nHost: " + host + "\r\nUser-Agent: OpenKH-NX\r\nAccept: */*\r\nConnection: close\r\n\r\n";
        c->write(q.data(), q.size());
        auto r = std::make_unique<Reader>(*c);
        std::string st = r->line();
        int code = st.size() > 12 && startsWith(st, "HTTP/1.") ? atoi(st.c_str() + 9) : 0;
        int64_t length = -1; bool chunked = false; std::string location;
        for (std::string l = r->line(); !l.empty(); l = r->line()) {
            size_t d = l.find(':');
            if (d == std::string::npos) continue;
            std::string k = toLower(l.substr(0, d)), v = trim(l.substr(d + 1));
            if (k == "content-length") length = atoll(v.c_str());
            else if (k == "transfer-encoding") chunked = toLower(v).find("chunked") != std::string::npos;
            else if (k == "location") location = v;
        }
        if (code >= 300 && code < 400 && !location.empty()) {
            url = location[0] == '/' ? "https://" + host + location : location;
            continue;
        }
        if (code != 200)
            throw HttpError(code, code == 404 ? T("No existe o es privado") : code == 403 || code == 429 ? T("GitHub ha limitado las descargas; prueba dentro de un rato") : fmt(T("El servidor ha respondido con el error %d"), code));
        auto body = [&](int64_t n) {        // n < 0: hasta el cierre
            while (n) {
                if (!r->fill()) { if (n < 0) return; throw Error(T("La descarga se ha cortado")); }
                size_t k = r->len - r->pos;
                if (n > 0 && (int64_t)k > n) k = n;
                sink(r->buf + r->pos, k, chunked ? -1 : length);
                r->pos += k;
                if (n > 0) n -= k;
            }
        };
        if (!chunked) { body(length); return; }
        for (;;) {
            std::string l = r->line();
            char* end;
            unsigned long long n = strtoull(l.c_str(), &end, 16);
            if (end == l.c_str() || n > 1ull << 40) throw Error(T("Respuesta no válida del servidor"));
            if (!n) return;
            body((int64_t)n);
            r->line();
        }
    }
    throw Error(T("Demasiadas redirecciones"));
}

std::string httpText(const Connector& net, const std::string& url, size_t limit) {
    std::string s;
    httpGet(net, url, [&](const uint8_t* d, size_t n, int64_t) { if (s.size() + n > limit) throw Error(T("Respuesta demasiado grande")); s.append((const char*)d, n); });
    return s;
}
