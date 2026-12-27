#pragma once
// Minimal HTTPS client: GET with redirects, to download mods from GitHub.
#include "util.h"
#include <functional>
#include <memory>

struct Stream {                         // TLS connection, already verified
    virtual ~Stream() = default;
    virtual void write(const void* d, size_t n) = 0;
    virtual size_t read(void* d, size_t n) = 0;     // 0 = end
};
using Connector = std::function<std::unique_ptr<Stream>(const std::string& host)>;

struct HttpError : Error { int status; HttpError(int s, const std::string& m) : Error(m), status(s) {} };

// sink gets the body in chunks; total is -1 if the server doesn't say
using Sink = std::function<void(const uint8_t* d, size_t n, int64_t total)>;
void httpGet(const Connector& net, const std::string& url, const Sink& sink);
std::string httpLocation(const Connector& net, const std::string& url);      // where it redirects to, without following it; empty if it doesn't
std::string httpText(const Connector& net, const std::string& url, size_t limit = 4 << 20);
