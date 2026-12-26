#pragma once
// Lectura de mod.yml con la misma estructura que OpenKh.Patcher.
#include "util.h"

struct AssetFile {
    std::string name, method, platform, type, game;
    std::vector<std::string> multi;
    std::vector<AssetFile> source;
    bool required = false, collectionOptional = false;
};

static const char* const SourceFile = "openkh-nx.source";     // repositorio y commit

struct Mod {
    std::string id;             // carpeta relativa, p. ej. "autor/mod"
    std::string path;
    std::string title, author, description, game;
    bool isCollection = false;
    std::vector<std::string> collectionGames;
    std::vector<AssetFile> assets;
    std::string error;          // si no se pudo leer
    bool isPcPatch = false;     // carpeta con bbs_first/original/...
    bool enabled = false;
    std::string repo, commit;           // si se bajo de GitHub
    std::vector<std::string> loose;     // archivos de la carpeta atmosphere/ (rutas desde la raiz de la SD)
    std::vector<std::string> rejected;  // los que no se permiten

    bool forBbs() const;
    // Avisos que se conocen sin compilar (scripts Lua, métodos de otros juegos...)
    std::vector<std::string> notes() const;
};

bool isModFolder(const std::string& path);
Mod parseMod(const Bytes& yml, const std::string& id);
bool looseAllowed(const std::string& path);         // que puede instalar un mod fuera de los pkg
Mod loadMod(const std::string& path, const std::string& id);
bool isForeignMethod(const std::string& m);     // métodos de KH1/KH2 que en BBS no tienen sentido
bool isScript(const std::string& name);
