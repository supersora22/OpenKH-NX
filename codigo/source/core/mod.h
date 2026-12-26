#pragma once
// Lectura de mod.yml con la misma estructura que OpenKh.Patcher.
#include "game.h"
#include "util.h"

struct AssetFile {
    std::string name, method, platform, type, game, language;
    int index = 0, motionset = 0;
    bool swizzled = false;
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
    bool isPcPatch = false;     // carpeta con <paquete>/original/...
    const Game* target = &games()[0];   // juego en cuya carpeta está
    bool enabled = false;
    std::string repo, commit;           // si se bajo de GitHub
    std::vector<std::string> loose;     // archivos de la carpeta atmosphere/ (rutas desde la raiz de la SD)
    std::vector<std::string> rejected;  // los que no se permiten

    bool fits() const;          // sirve para ese juego
    // Avisos que se conocen sin compilar (scripts Lua, métodos de otros juegos...)
    std::vector<std::string> notes() const;
};

bool isModFolder(const std::string& path);
Mod parseMod(const Bytes& yml, const std::string& id);
bool looseAllowed(const std::string& path);         // que puede instalar un mod fuera de los pkg
Mod loadMod(const std::string& path, const std::string& id, const Game& g);
std::vector<std::string> packageFolders();      // carpetas por las que se reconoce un mod sin mod.yml
bool isForeignMethod(const std::string& m, const Game& g);     // métodos de otros juegos, o que la app no tiene
bool isScript(const std::string& name);
