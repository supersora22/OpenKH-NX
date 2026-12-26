#pragma once
// Explorador y extractor de los archivos originales, con la estructura de OpenKH (original/ y remastered/).
#include "builder.h"

struct ExtractResult { int files = 0, skipped = 0, hd = 0; std::vector<std::string> warnings; };

class GameFiles {
public:
    GameFiles(const Paths& p, const Progress& cb);
    struct Node { std::string name; bool isDir = false, isAll = false; int count = 0; int64_t size = 0; };
    std::vector<Node> list(const std::string& dir) const;   // dir vacio o terminado en '/'
    // what: archivo, carpeta terminada en '/', o vacio para todo
    ExtractResult extract(const std::string& what, bool hd, const Progress& cb);
private:
    struct Item { std::string name; int pkg; size_t entry; };
    std::vector<Item> items_;       // ordenados por nombre
    std::vector<std::unique_ptr<Package>> pkgs_, headers_;
    std::string out_;
    std::pair<size_t, size_t> range(const std::string& prefix) const;
};
