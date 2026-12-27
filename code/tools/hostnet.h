// TLS connection with OpenSSL for testing on a PC (uses HTTPS_PROXY if it is set)
#pragma once
#include "../source/core/net.h"
#include <cstring>
#include <netdb.h>
#include <openssl/err.h>
#include <openssl/ssl.h>
#include <openssl/x509v3.h>
#include <unistd.h>
struct HostTls : Stream { int fd = -1; SSL* s = nullptr;
  ~HostTls() override { if (s) SSL_free(s); if (fd >= 0) close(fd); }
  void write(const void* d, size_t n) override { if (SSL_write(s, d, n) != (int)n) throw Error("Network error while sending"); }
  size_t read(void* d, size_t n) override { int r = SSL_read(s, d, n); return r > 0 ? r : 0; } };
inline std::unique_ptr<Stream> hostConnect(const std::string& host) {
    static SSL_CTX* ctx = [] { auto* c = SSL_CTX_new(TLS_client_method()); SSL_CTX_set_default_verify_paths(c); SSL_CTX_set_verify(c, SSL_VERIFY_PEER, nullptr); return c; }();
    auto t = std::make_unique<HostTls>();
    std::string h = host, port = "443"; const char* px = getenv("HTTPS_PROXY");
    if (px) { std::string p = px; p = p.substr(p.find("//") + 2); p = p.substr(0, p.find('/')); size_t a = p.rfind('@'); if (a != std::string::npos) throw Error("proxies with a password are not supported"); h = p.substr(0, p.rfind(':')); port = p.substr(p.rfind(':') + 1); }
    addrinfo hint{}, *ai = nullptr; hint.ai_socktype = SOCK_STREAM;
    if (getaddrinfo(h.c_str(), port.c_str(), &hint, &ai)) throw Error("DNS " + h);
    t->fd = socket(ai->ai_family, SOCK_STREAM, 0); int r = connect(t->fd, ai->ai_addr, ai->ai_addrlen); freeaddrinfo(ai); if (r) throw Error("connect " + h);
    if (px) { std::string q = "CONNECT " + host + ":443 HTTP/1.1\r\nHost: " + host + ":443\r\n\r\n", a; if (::write(t->fd, q.data(), q.size()) < 0) throw Error("proxy"); char c; while (a.find("\r\n\r\n") == std::string::npos && ::read(t->fd, &c, 1) == 1) a += c; if (a.find(" 200 ") == std::string::npos) throw Error("proxy: " + a.substr(0, 40)); }
    t->s = SSL_new(ctx); SSL_set_tlsext_host_name(t->s, host.c_str()); SSL_set1_host(t->s, host.c_str()); SSL_set_fd(t->s, t->fd);
    if (SSL_connect(t->s) != 1) throw Error("certificate or TLS: " + host);
    return t;
}
