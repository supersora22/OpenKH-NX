#pragma once
#include "../core/builder.h"
#include "../core/extract.h"
#include "../core/github.h"
#include "canvas.h"

enum Button : uint32_t { BtnA = 1, BtnB = 2, BtnX = 4, BtnY = 8, BtnL = 16, BtnR = 32, BtnPlus = 64, BtnMinus = 128, BtnUp = 256, BtnDown = 512, BtnZL = 1024, BtnZR = 2048, BtnLeft = 4096, BtnRight = 8192,
    BtnPadLeft = 16384, BtnPadRight = 32768 };        // solo la cruceta: con la palanca se cambiaría de juego sin querer

// Lo que la aplicacion necesita de la consola
struct Host {
    virtual ~Host() = default;
    virtual void present(Canvas& c) = 0;
    virtual bool cancelRequested() = 0;     // se consulta durante las operaciones largas
    virtual void busy(bool on) = 0;         // evita que la consola se duerma
    virtual double seconds() = 0;
    virtual std::string openGame(Paths& p) = 0;    // prepara la lectura de p.g y rellena p.game y p.contents. Devuelve el motivo si no se puede
    virtual std::string keyboard(const std::string& title, const std::string& guide) = 0;   // vacio = cancelado
    virtual std::unique_ptr<Stream> connect(const std::string& host) = 0;
};

class App {
public:
    App(Host& h, Paths p);
    bool frame(uint32_t pressed);           // false = salir
    Canvas canvas{1280, 720};
    void start();                           // tras cargar las fuentes
private:
    enum class Screen { List, Menu, Confirm, Message, Options, Files, Catalog, Profiles };
    Host& host;
    Library lib;
    Screen screen = Screen::List;
    int sel = 0, top = 0, menuSel = 0, optSel = 0, scroll = 0;
    bool dirty = true, quit = false, upToDate = false;
    std::string baseText, baseError;
    InstallState state = InstallState::None;

    std::string msgTitle; std::vector<std::string> msgLines; bool msgBad = false;
    std::string askTitle, askText; std::function<void()> askYes; bool askOnYes = true, askDanger = false;

    std::string previewFor; Image preview; double selTime = 0;

    // explorador de archivos del juego
    std::unique_ptr<GameFiles> game; std::string dir; std::vector<GameFiles::Node> nodes; int fileSel = 0; bool withHd = true;
    Screen back = Screen::List;
    void openFiles(); void enterDir(const std::string& d, const std::string& select); void extractSelected(); void drawFiles();

    // GitHub
    std::vector<CatalogMod> catalog; int catSel = 0;
    void openCatalog(); void installRepo(const std::string& repo); void checkUpdates(); void drawCatalog();

    std::vector<Library::Profile> profs; int profSel = 0;
    void openProfiles(const std::string& select); void profileInput(uint32_t b); void drawProfiles(); void header(int tab);

    // Tema
    Image logo;
    std::vector<uint32_t> night;                // fondo ya dibujado
    int skin = 0;                               // boton de la pestaña actual, ver button()
    struct Sprite { std::vector<uint32_t> px; };    // color premultiplicado y transparencia
    std::map<std::string, Sprite> sprites;
    void cached(const std::string& key, Rect area, const std::function<void()>& paint);
    void drawButton(Rect r, int skin); void drawBar(Rect r); void drawPanel(Rect r, const std::string& title); void drawAlert(Rect r, const std::string& title);
    void backdrop(); void panel(Rect r, const std::string& title = "");
    void alertCard(Rect r, const std::string& title); void goldTitle(int x, int y, int size, const std::string& s, int maxW); int goldWidth(const std::string& s, int size);
    void button(Rect r, int skin); void bar(Rect r); void star(float x, float y, float r, Color c, bool glow);
    void lightLine(int x, int y, int w); void giftIcon(int x, int y); void peopleIcon(int x, int y); void row(Rect r, bool selected); void toggle(int x, int y, bool on);
    void scrollbar(int x, int y, int h, int first, int vis, int n); void keyIcon(int x, int y, float s, Color c);
    std::vector<Conflict> clashes;
    void changed();                             // tras tocar la lista
    void showClashes();

    // Textos que no caben: se deslizan solos
    double animStart = 0, wake = 0;             // último botón; cuándo toca volver a dibujar (0 = nunca)
    int detailsH = 0;
    int slide(int extra, int speed);
    void line(int x, int y, int size, Color c, const std::string& s, int maxW, bool selected);

    void updateApp();
    void useGame(const Game& g);
    void gameBar();
    void noGame();                              // explica por qué no se lee el juego y cómo arreglarlo
    void refresh();
    void draw();
    void drawList(); void drawDetails(); void drawMenu(); void drawConfirm(); void drawMessage(); void drawOptions();
    void hints(const std::vector<std::pair<std::string, std::string>>& h);
    int chip(int x, int y, const std::string& s, Color fg, Color bg);
    void ask(const std::string& t, const std::string& s, std::function<void()> yes, bool danger = false);
    void message(const std::string& t, const std::vector<std::string>& l, bool bad = false);
    void run(const std::string& title, const std::function<void(const Progress&)>& job);
    void build(bool scratch);
    void move(int d);
    struct MenuItem { std::string title, text; std::function<void()> go; };
    bool settings = false;                      // el menú muestra los ajustes
    std::vector<MenuItem> menuItems();
    std::vector<const AssetFile*> optionalAssets();
};
