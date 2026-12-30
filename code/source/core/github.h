#pragma once
// Mods in public GitHub repositories, and catalogues in the format of OpenKH/mods-manager-feed.
#include "builder.h"
#include "net.h"
#include <map>

struct CatalogMod { std::string repo, title, author, description; bool installed = false, scripts = false; };
// Reading the details of a mod takes a connection or two, so they are read in batches
struct Catalog {
    struct Pending { std::string repo, about; bool listed = false; };      // about: GitHub's description. listed: from a catalogue, not from its topic
    std::vector<CatalogMod> mods;
    std::vector<Pending> pending;           // not read yet
    bool empty() const { return mods.empty() && pending.empty(); }
};
// Whether every word of `words` is in `text`. Capitals, accents and signs don't count: "final form" finds FinalFormSora
bool matches(const std::string& text, const std::string& words);
bool matches(const CatalogMod& m, const std::string& words);

// "user/repo" or "user/repo@branch" from whatever is typed (a github.com address too). Empty if it isn't valid.
std::string parseRepo(const std::string& text);
std::vector<std::string> parseCatalog(const std::string& json, const std::string& game);
std::vector<std::string> parseHidden(const std::string& json);         // the catalogue's "hidden": repositories that aren't shown
struct RepoFile { std::string path, sha; int64_t size = 0; };
std::vector<RepoFile> parseTree(const std::string& json);              // files of a version. Throws Error if the list isn't complete
struct TaggedRepo { std::string repo; std::vector<std::string> topics; std::string about; };
std::vector<TaggedRepo> parseSearch(const std::string& json);          // answer from GitHub's search

class Github {
public:
    Github(Library& l, Connector n) : lib(l), net(std::move(n)) {}
    std::vector<std::string> warnings;
    std::string branch = "nswitch-mod";                     // if a tagged repository has this branch, the Switch mod is the one in it
    std::string topic = "openkhnx-mod";                     // topic that makes a repository show up in Download by itself
    static const int Batch = 20;
    Catalog catalog(const Progress& cb);                    // finds the mods, without reading any
    // Reads the next ones until it has `Batch` more for this game. With `words`, first the ones that look like what is searched
    void readMore(Catalog& c, const std::string& words, const Progress& cb);
    int addCatalog(const std::string& text);                // checks it and saves it; returns how many mods it has
    std::string headCommit(const std::string& repo);        // latest published version
    std::map<std::string, std::string> heads(const std::vector<ModSource>& mods, const Progress& cb);     // repository in lower case -> its latest commit
    const Game* install(const std::string& repo, const Progress& cb);
    std::string summary;                                    // after installing: what was downloaded, if it was only the changes
private:
    bool installChanges(const Mod& m, const Progress& cb);  // false if it is better to download it whole
    Library& lib;
    Connector net;
};
