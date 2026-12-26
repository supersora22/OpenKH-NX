#pragma once
#include "egs.h"
#include "game.h"
#include "mod.h"
#include <functional>
#include <memory>
#include <set>

struct Paths {
    std::string root;       // sdmc:/switch/openkh-nx
    std::string contents;   // sdmc:/atmosphere/contents/<programa>/romfs
    const Game* g = &games()[0];
    // Lo de cada juego va aparte. BBS se queda en la raiz, donde ha estado siempre
    std::string data() const { return g == &games()[0] ? root : root + "/juegos/" + g->id; }
    std::string mods(const Game& of) const { return root + "/mods/" + of.id; }
    std::string firstHed() const { return contents + "/" + g->first() + ".hed"; }
    std::string firstPkg() const { return contents + "/" + g->first() + ".pkg"; }
    std::string gameFile() const { return root + "/juego.txt"; }         // el ultimo juego elegido
    std::string sd;         // raiz de la tarjeta, "sdmc:"; vacio = no instalar archivos sueltos
    std::string game;       // "game:" con el romfs original montado; vacío si no hay
    std::string mods() const { return mods(*g); }
    std::string install() const { return root + "/install"; }
    std::string base() const { return root + "/base/" + g->id; }
    std::string original() const { return data() + "/original.hed"; }   // índice del primer paquete original (26 KB); su contenido va dentro del paquete instalado
    std::string kept() const { return (g == &games()[0] ? root + "/base" : data()) + "/usados"; }     // originales que usan los mods, si se ha pedido guardarlos
    std::string keepFlag() const { return root + "/guardar-originales.txt"; }
    std::string previous() const { return data() + "/previous"; }
    std::string extracted() const { return root + "/extracted/" + g->id; }
    std::string work() const { return data() + "/work"; }
    std::string enabledList() const { return data() + (g == &games()[0] ? "/mods-BBS.txt" : "/mods.txt"); }
    std::string optionalList() const { return data() + (g == &games()[0] ? "/collection-BBS.txt" : "/collection.txt"); }
    std::string profiles() const { return data() + "/profiles"; }
    std::string activeProfile() const { return data() + "/profile.txt"; }
    std::string catalogs() const { return root + "/catalogs.txt"; }
    std::string applied() const { return data() + "/applied.txt"; }
    std::string deployed() const { return data() + "/deployed.txt"; }
    std::string saved() const { return data() + "/saved"; }
    std::string state() const { return data() + "/state.txt"; }
    std::string hblCopy() const { return root + "/hbl-original.nsp"; }     // el cargador de homebrew antes de darle permiso
    std::string self;                       // el .nro que se está ejecutando
    std::string languageFile() const { return root + "/idioma.txt"; }
    std::string log() const { return root + "/log.txt"; }
};

// progreso 0..1; devolver false cancela
using Progress = std::function<bool(const std::string& what, float value)>;

struct BuildResult {
    int loose = 0, mods = 0, replaced = 0, added = 0, hd = 0;
    std::vector<std::string> warnings;
};

struct Conflict { std::string winner, loser; std::vector<std::string> files; };    // ids de mod

enum class InstallState { None, Ours, Incomplete, Foreign };

class Library {
public:
    explicit Library(Paths p) : paths(std::move(p)) {}
    Paths paths;
    std::vector<Mod> mods;          // el primero tiene la prioridad mas alta
    std::set<std::string> optional; // "mod|archivo" activados en las colecciones

    // Perfiles: cada uno guarda sus mods activos, el orden y las opciones. El activo se guarda solo.
    struct Profile { std::string name; bool active = false; std::vector<std::string> mods; int missing = 0; };
    std::string profile;                // nombre del activo
    std::vector<Profile> profiles() const;
    void useProfile(const std::string& name);
    std::string createProfile(const std::string& name, const std::string& copyOf);   // copyOf vacio: sin mods. Devuelve el nombre final
    std::string renameProfile(const std::string& from, const std::string& to);
    void deleteProfile(const std::string& name);

    // Archivos que cambian a la vez dos mods activos, y cual se queda. Solo lee los mod.yml.
    std::vector<Conflict> conflicts() const;
    std::string titleOf(const std::string& id) const;
    // El juego se lee a traves de Atmosphère, que le aplica los mods instalados: solo es el original si al abrir no habia un primer paquete propio
    bool gameClean = false;

    void prepareFolders();
    void load();
    void save();
    bool optionalOn(const Mod& m, const std::string& asset) const { return optional.count(m.id + "|" + asset) > 0; }

    InstallState installState() const;
    bool upToDate() const;          // lo aplicado coincide con la lista actual
    int enabledCount() const { int n = 0; for (auto& m : mods) n += m.enabled; return n; }
    bool hasPrevious() const { return fileExists(paths.previous() + "/" + paths.g->first() + ".hed"); }
    // Descripcion de donde salen los archivos originales; lanza Error si faltan
    std::string describeBase();

    BuildResult build(const Progress& cb, bool fromScratch = false);
    void restore();                                         // quita lo compilado
    enum class Access { Unknown, Missing, Granted };
    Access access() const;                                  // permiso de los homebrew para leer los juegos
    void grantAccess();
    bool canRevoke() const;
    void revokeAccess();
    // Guardar en la SD los originales que usan los mods, para volver a aplicar sin leer el juego. Desactivado de serie.
    bool keepOriginals() const { return fileExists(paths.keepFlag()); }
    void setKeepOriginals(bool on, const Progress& cb);
    int64_t keptSize() const;
    void extractBase(const Progress& cb);                   // copia los pkg del juego a la SD
    std::vector<std::string> installZips(const Progress& cb); // devuelve un resumen por archivo
    // Instala un zip en mods/<juego>/<id>. repo vacio si no viene de GitHub. Devuelve el juego al que pertenece.
    const Game* installZip(const std::string& zip, const std::string& id, const std::string& repo, const Progress& cb);
    void removeMod(const std::string& id);

private:
    std::vector<std::string> missing;   // mods del perfil que ahora no estan en la SD
    std::string profileFile(const std::string& n) const { return paths.profiles() + "/" + n + ".txt"; }
    std::string newProfileName(const std::string& n, const std::string& except) const;
    std::string signature() const;
    void adoptForeign();
    void dropCopies();
    void keepUsed(std::vector<std::unique_ptr<Package>>& base, const Progress& cb);
    std::vector<std::string> gameFiles(const Mod& m, bool all) const;     // nombres del juego que toca un mod
    void restorePackage();
    void deploy(const std::vector<const Mod*>& on, BuildResult& res, const Progress& cb);
    void markApplied(bool package);
    std::vector<std::unique_ptr<Package>> openBase();
    std::pair<std::string, std::string> locate(const char* pkg) const;
};

void replaceChecked(const std::string& path, const Bytes& data);     // escribe al lado, comprueba y sustituye
