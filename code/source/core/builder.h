#pragma once
#include "egs.h"
#include "game.h"
#include "mod.h"
#include <functional>
#include <memory>
#include <set>

struct Paths {
    std::string root;       // sdmc:/switch/openkh-nx
    std::string contents;   // sdmc:/atmosphere/contents/<program>/romfs, or games/<id>/out on Switch 2
    const Game* g = &games()[0];
    // Each game's data is kept apart. BBS stays in the root, where it has always been
    // On Switch 2 the names below games/<id>/ are the ones module-nx2 uses
    std::string data() const { return nx2 ? root + "/games/" + g->id : g == &games()[0] ? root : root + "/juegos/" + g->id; }
    std::string mods(const Game& of) const { return root + "/mods/" + of.id; }
    std::string firstHed() const { return contents + "/" + g->first() + ".hed"; }
    std::string firstPkg() const { return contents + "/" + g->first() + ".pkg"; }
    std::string gameFile() const { return root + "/juego.txt"; }         // the last game chosen
    std::string sd;         // root of the card, "sdmc:"; empty = don't install loose files
    std::string game;       // "game:" with the original romfs mounted; empty if there isn't one
    std::string mods() const { return mods(*g); }
    std::string install() const { return root + "/install"; }
    std::string base() const { return root + "/base/" + g->id; }
    std::string original() const { return data() + "/original.hed"; }   // index of the original first package (26 KB); its contents are inside the installed package
    std::string kept() const { return nx2 ? data() + "/originals" : (g == &games()[0] ? root + "/base" : data()) + "/usados"; }     // originals used by the mods, if the user asked to keep them
    std::string keepFlag() const { return root + "/guardar-originales.txt"; }
    std::string previous() const { return data() + "/previous"; }
    std::string extracted() const { return root + "/extracted/" + g->id; }
    std::string work() const { return data() + "/work"; }
    std::string enabledList() const { return data() + (g == &games()[0] && !nx2 ? "/mods-BBS.txt" : "/mods.txt"); }
    std::string optionalList() const { return data() + (g == &games()[0] && !nx2 ? "/collection-BBS.txt" : "/collection.txt"); }
    std::string profiles() const { return data() + "/profiles"; }
    std::string activeProfile() const { return data() + "/profile.txt"; }
    std::string catalogs() const { return root + "/catalogs.txt"; }
    std::string applied() const { return data() + "/applied.txt"; }
    std::string deployed() const { return data() + "/deployed.txt"; }
    std::string saved() const { return data() + "/saved"; }
    std::string state() const { return data() + "/state.txt"; }
    std::string hblCopy() const { return root + "/hbl-original.nsp"; }     // the homebrew loader before giving it permission
    std::string self;                       // the .nro that is running
    std::string languageFile() const { return root + "/idioma.txt"; }
    std::string log() const { return root + "/log.txt"; }
    std::string need() const { return data() + "/need.bin"; }              // Switch 2: what the module has to copy
    std::string modules() const { return sd + "/kaihen/contents/" + Nx2Folder + "/exefs"; }
};

// progress 0..1; returning false cancels
using Progress = std::function<bool(const std::string& what, float value)>;

struct BuildResult {
    int loose = 0, mods = 0, replaced = 0, added = 0, hd = 0;
    std::vector<std::string> warnings;
};

struct Conflict { std::string winner, loser; std::vector<std::string> files; };    // mod ids

enum class InstallState { None, Ours, Incomplete, Foreign };

struct ModSource { const Game* game; std::string id, repo, commit; };      // installed mod that came from GitHub

class Library {
public:
    explicit Library(Paths p) : paths(std::move(p)) {}
    Paths paths;
    std::vector<Mod> mods;          // the first one has the highest priority
    std::set<std::string> optional; // "mod|file" turned on in collections

    // Profiles: each one keeps its active mods, their order and the options. The active one is saved automatically.
    struct Profile { std::string name; bool active = false; std::vector<std::string> mods; int missing = 0; };
    std::string profile;                // name of the active one
    std::vector<Profile> profiles() const;
    void useProfile(const std::string& name);
    std::string createProfile(const std::string& name, const std::string& copyOf);   // empty copyOf: no mods. Returns the final name
    std::string renameProfile(const std::string& from, const std::string& to);
    void deleteProfile(const std::string& name);

    std::vector<ModSource> sources() const;     // the ones of every game
    // Files changed by two active mods at once, and which one stays. It only reads the mod.yml files.
    // go: asked before comparing each pair of files; false stops it with Cancelled. What was compared is remembered, so it can go on later
    std::vector<Conflict> conflicts(const std::function<bool()>& go = nullptr) const;
    std::string titleOf(const std::string& id) const;
    // The game is read through Atmosphère, which applies the installed mods: it is only the original if there was no first package of its own when the app opened
    bool gameClean = false;

    void prepareFolders();
    void load();
    void save();
    bool optionalOn(const Mod& m, const std::string& asset) const { return optional.count(m.id + "|" + asset) > 0; }

    InstallState installState() const;
    bool upToDate(InstallState now) const;          // what is applied matches the current list
    int enabledCount() const { int n = 0; for (auto& m : mods) n += m.enabled; return n; }
    bool hasPrevious() const { return fileExists(paths.previous() + "/" + paths.g->first() + ".hed"); }
    // Describes where the original files come from; throws Error if any are missing
    std::string describeBase();

    BuildResult build(const Progress& cb, bool fromScratch = false);
    void restore();                                         // removes what was built
    enum class Access { Unknown, Missing, Granted };
    Access access() const;                                  // permission for homebrew to read the games
    void grantAccess();
    bool canRevoke() const;
    void revokeAccess();
    // Keep on the SD card the originals the mods use, to apply again without reading the game. Off by default.
    bool keepOriginals() const { return !nx2 && fileExists(paths.keepFlag()); }
    void setKeepOriginals(bool on, const Progress& cb);
    int64_t keptSize() const;
    void extractBase(const Progress& cb);                   // copies the game's pkg files to the SD card
    std::vector<std::string> installZips(const Progress& cb); // returns a summary for each file
    // Installs a zip into mods/<game>/<id>. repo is empty if it doesn't come from GitHub. Returns the game it belongs to.
    const Game* installZip(const std::string& zip, const std::string& id, const std::string& repo, const Progress& cb);
    void removeMod(const std::string& id);
    // Switch 2: asks the module for the originals the installed mods use and aren't on the card. Returns how many (-1: it doesn't know yet)
    int askOriginals();
    void installModule();
    void dropOriginals();                                   // the pieces; the indexes stay
    void updateModule();                                    // Switch 2: puts this version's module if there is an older one
    // Switch 2: the game keeps its files open while it runs, even suspended. Packages: the one with the mods can't be replaced
    enum class GameOpen { No, Yes, Packages };
    GameOpen gameOpen() const;
    bool waitingGame() const;                               // Switch 2: the mods that are on need originals the game hasn't copied yet
    // Switch 2: what the module did the last time the game was opened. None: it hasn't been opened since the mods were applied
    enum class Started { None, On, Off };
    Started lastStart(std::vector<std::string>* lines = nullptr) const;
    std::string moduleError() const;                        // why it couldn't copy everything the last time, or empty
    bool gameUpdated() const;                               // Switch 2: what was built is for another version of the game

private:
    struct Compared { int64_t size, dateA, dateB; bool same; int load; };   // load: the last one it was checked in
    int loads_ = 0;
    mutable std::map<std::pair<std::string, std::string>, Compared> same_;  // files of two mods already compared, while they don't change
    std::vector<std::string> missing;   // mods of the profile that aren't on the SD card now
    std::string profileFile(const std::string& n) const { return paths.profiles() + "/" + n + ".txt"; }
    std::string newProfileName(const std::string& n, const std::string& except) const;
    std::string signature() const;
    void adoptForeign();
    void dropCopies();
    void keepUsed(std::vector<std::unique_ptr<Package>>& base, const Progress& cb);
    // whole: gets the ones whose original contents are needed. For the others, which are replaced, the header is enough
    std::vector<std::string> gameFiles(const Mod& m, bool all, std::set<std::string>* whole = nullptr) const;     // names of the game files a mod touches
    void restorePackage();
    void deploy(const std::vector<const Mod*>& on, BuildResult& res, const Progress& cb);
    void markApplied(bool package);
    std::vector<std::unique_ptr<Package>> openBase();
    std::pair<std::string, std::string> locate(const char* pkg) const;
};

void replaceChecked(const std::string& path, const Bytes& data);     // writes next to it, checks and replaces
