#pragma once
// Reads mod.yml with the same structure as OpenKh.Patcher.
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

static const char* const SourceFile = "openkh-nx.source";     // repository and commit

struct Mod {
    std::string id;             // relative folder, e.g. "author/mod"
    std::string path;
    std::string title, author, description, game;
    bool isCollection = false;
    std::vector<std::string> collectionGames;
    std::vector<AssetFile> assets;
    std::string error;          // if it couldn't be read
    bool isPcPatch = false;     // folder with <package>/original/...
    const Game* target = &games()[0];   // game whose folder it is in
    bool enabled = false;
    std::string repo, commit;           // if it was downloaded from GitHub
    std::vector<std::string> loose;     // files in the atmosphere/ folder (paths from the root of the SD card)
    std::vector<std::string> rejected;  // the ones that aren't allowed

    bool fits() const;          // it works for that game
    // Warnings known without building (Lua scripts, methods from other games...)
    std::vector<std::string> notes() const;
};

bool isModFolder(const std::string& path);
Mod parseMod(const Bytes& yml, const std::string& id);
std::string loosePlace(const std::string& path);    // where a mod's loose file goes on the card
bool looseAllowed(const std::string& path);         // what a mod can install outside the pkg files
Mod loadMod(const std::string& path, const std::string& id, const Game& g);
std::vector<std::string> packageFolders();      // folders that identify a mod without mod.yml
bool isForeignMethod(const std::string& m, const Game& g);     // methods from other games, or that the app doesn't have
bool isScript(const std::string& name);
