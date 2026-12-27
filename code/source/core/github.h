#pragma once
// Mods in public GitHub repositories, and catalogues in the format of OpenKH/mods-manager-feed.
#include "builder.h"
#include "net.h"

struct CatalogMod { std::string repo, title, author, description; bool installed = false, update = false, scripts = false; };

// "user/repo" or "user/repo@branch" from whatever is typed (a github.com address too). Empty if it isn't valid.
std::string parseRepo(const std::string& text);
std::vector<std::string> parseCatalog(const std::string& json, const std::string& game);
std::vector<std::string> parseHidden(const std::string& json);         // the catalogue's "hidden": repositories that aren't shown
struct RepoFile { std::string path, sha; int64_t size = 0; };
std::vector<RepoFile> parseTree(const std::string& json);              // files of a version. Throws Error if the list isn't complete
struct TaggedRepo { std::string repo; std::vector<std::string> topics; };
std::vector<TaggedRepo> parseSearch(const std::string& json);          // answer from GitHub's search

class Github {
public:
    Github(Library& l, Connector n) : lib(l), net(std::move(n)) {}
    std::vector<std::string> warnings;
    std::string branch = "nswitch-mod";                     // if a tagged repository has this branch, the Switch mod is the one in it
    std::string topic = "openkhnx-mod";                     // topic that makes a repository show up in Download by itself
    std::vector<CatalogMod> catalog(const Progress& cb);
    int addCatalog(const std::string& text);                // checks it and saves it; returns how many mods it has
    std::string headCommit(const std::string& repo);        // latest published version
    std::vector<std::string> updates(const Progress& cb);   // installed repos with a new version
    const Game* install(const std::string& repo, const Progress& cb);
    std::string summary;                                    // after installing: what was downloaded, if it was only the changes
private:
    bool installChanges(const Mod& m, const Progress& cb);  // false if it is better to download it whole
    Library& lib;
    Connector net;
};
