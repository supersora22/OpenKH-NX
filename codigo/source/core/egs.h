#pragma once
// Formato .hed/.pkg de KH HD 1.5+2.5. La versión de Switch usa el mismo que la de PC.
// Basado en OpenKh.Egs (https://github.com/OpenKH/OpenKh, licencia Apache 2.0).
#include "util.h"
#include <map>

struct HedEntry { Md5 name; int64_t offset; int32_t dataLength; int32_t actualLength; };
static_assert(sizeof(HedEntry) == 32);

struct AssetHeader {
    int32_t decompressed;
    int32_t remastered;     // numero de recursos HD
    int32_t compressed;     // -2: tal cual, -1: solo cifrado, >=0: tamaño comprimido y cifrado
    int32_t date;
};
struct RemEntry {
    char name[32];
    int32_t offset;         // relativo al archivo descomprimido
    int32_t originalOffset; // textura SD a la que sustituye
    int32_t decompressed;
    int32_t compressed;
    std::string str() const { return std::string(name, strnlen(name, 32)); }
private:
    static size_t strnlen(const char* s, size_t n) { size_t i = 0; while (i < n && s[i]) i++; return i; }
};
static_assert(sizeof(RemEntry) == 48);

struct EgsKey {             // el cifrado se reduce a un XOR de 16 bytes sobre los primeros 256
    explicit EgsKey(const AssetHeader& seed);
    void apply(Bytes& data) const;
    uint8_t x[16];
};

Bytes zCompress(const Bytes& in);
Bytes zDecompress(const Bytes& in, size_t expected);
Bytes decodeBlob(Bytes raw, int32_t compressed, int32_t decompressed, const EgsKey& key);
// Devuelve el bloque listo para escribir (alineado a 16) y actualiza `compressed`.
Bytes packBlob(const Bytes& data, int32_t& compressed);

struct Asset {
    AssetHeader header{};
    std::vector<RemEntry> rem;
    Bytes rawOriginal;                  // bloque tal como esta en el pkg
    int64_t remStart = 0;               // posicion en el pkg del primer recurso HD
    Md5 name{};
    Bytes original() const;
};

// Hace falta algo del juego que no está guardado en la SD
struct NeedGame : Error { using Error::Error; };

class Package {
public:
    // limit: tamaño del paquete original cuando detrás lleva añadidos nuestros mods (0 = el archivo entero)
    void open(const std::string& hed, const std::string& pkg, size_t buffer = 128 * 1024, int64_t limit = 0);
    void share(File* f) { pkg_.close(); shared_ = f; }       // leer a través de otro archivo ya abierto: la consola no deja abrir dos veces el que se escribe
    const HedEntry* find(const Md5& n) const;
    Asset read(const HedEntry& e, bool withData = true);
    Bytes readRem(const Asset& a, size_t index);   // bloque HD en bruto
    // Copia parcial: el índice completo y solo algunas entradas, un archivo por entrada en `dir`
    void openKept(const std::string& hed, const std::string& dir);
    bool partial() const { return !kept_.empty(); }
    static std::string keptFile(const std::string& dir, const HedEntry& e) { return dir + "/" + hex(e.name) + ".bin"; }
    bool has(const HedEntry& e) const { return !partial() || fileSize(keptFile(kept_, e)) == e.dataLength; }
    void keep(const HedEntry& e, const std::string& dir);   // guarda una entrada en `dir`
    std::vector<HedEntry> entries;
    std::string label;
    std::string hedPath, pkgPath;
    int64_t pkgSize = 0;
    Md5 hedMd5{};
private:
    void load(const std::string& hed);
    void select(const Md5& name);
    std::string kept_;
    Md5 current_{};
    std::map<Md5, size_t> index_;
    File pkg_, *shared_ = nullptr;
    File& file() { return shared_ ? *shared_ : pkg_; }
};
