#pragma once
// Cliente HTTPS minimo: GET con redirecciones, para bajar mods de GitHub.
#include "util.h"
#include <functional>
#include <memory>

struct Stream {                         // conexion TLS ya verificada
    virtual ~Stream() = default;
    virtual void write(const void* d, size_t n) = 0;
    virtual size_t read(void* d, size_t n) = 0;     // 0 = fin
};
using Connector = std::function<std::unique_ptr<Stream>(const std::string& host)>;

struct HttpError : Error { int status; HttpError(int s, const std::string& m) : Error(m), status(s) {} };

// sink recibe el cuerpo por trozos; total es -1 si el servidor no lo dice
using Sink = std::function<void(const uint8_t* d, size_t n, int64_t total)>;
void httpGet(const Connector& net, const std::string& url, const Sink& sink);
std::string httpText(const Connector& net, const std::string& url, size_t limit = 4 << 20);
