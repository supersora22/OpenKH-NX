#pragma once
// Mods en repositorios publicos de GitHub y catalogos con el formato de OpenKH/mods-manager-feed.
#include "builder.h"
#include "net.h"

struct CatalogMod { std::string repo, title, author, description; bool installed = false, update = false, scripts = false; };

// "usuario/repo" o "usuario/repo@rama" a partir de lo que se escriba (tambien una direccion de github.com). Vacio si no vale.
std::string parseRepo(const std::string& text);
std::vector<std::string> parseCatalog(const std::string& json, const std::string& game);
std::vector<std::string> parseHidden(const std::string& json);         // "hidden" del catálogo: repositorios que no se enseñan
struct RepoFile { std::string path, sha; int64_t size = 0; };
std::vector<RepoFile> parseTree(const std::string& json);              // archivos de una versión. Lanza Error si la lista no está entera
struct TaggedRepo { std::string repo; std::vector<std::string> topics; };
std::vector<TaggedRepo> parseSearch(const std::string& json);          // respuesta del buscador de GitHub

class Github {
public:
    Github(Library& l, Connector n) : lib(l), net(std::move(n)) {}
    std::vector<std::string> warnings;
    std::string branch = "nswitch-mod";                     // si un etiquetado tiene esta rama, el mod de Switch es el de ella
    std::string topic = "openkhnx-mod";                     // etiqueta con la que un repositorio aparece solo en Descargar
    std::vector<CatalogMod> catalog(const Progress& cb);
    int addCatalog(const std::string& text);                // lo comprueba y lo guarda; devuelve cuántos mods tiene
    std::string headCommit(const std::string& repo);        // ultima version publicada
    std::vector<std::string> updates(const Progress& cb);   // repos instalados con version nueva
    const Game* install(const std::string& repo, const Progress& cb);
    std::string summary;                                    // tras instalar: lo que se ha bajado, si solo han sido los cambios
private:
    bool installChanges(const Mod& m, const Progress& cb);  // false si es mejor bajarlo entero
    Library& lib;
    Connector net;
};
