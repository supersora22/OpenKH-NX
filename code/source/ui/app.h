#pragma once
#include "../core/builder.h"
#include "../core/extract.h"
#include "../core/github.h"
#include "canvas.h"
#include <atomic>
#include <thread>

enum Button : uint32_t { BtnA = 1, BtnB = 2, BtnX = 4, BtnY = 8, BtnL = 16, BtnR = 32, BtnPlus = 64, BtnMinus = 128, BtnUp = 256, BtnDown = 512, BtnZL = 1024, BtnZR = 2048, BtnLeft = 4096, BtnRight = 8192,
    BtnPadLeft = 16384, BtnPadRight = 32768 };        // D-pad only: with the stick the game would be changed by accident

// What the app needs from the console
struct Host {
    virtual ~Host() = default;
    virtual void present(Canvas& c) = 0;
    virtual bool cancelRequested() = 0;     // checked during long operations
    virtual void busy(bool on) = 0;         // keeps the console from sleeping
    virtual double seconds() = 0;
    virtual bool online() = 0;              // there is an Internet connection
    virtual std::string openGame(Paths& p) = 0;    // gets ready to read p.g and fills in p.game and p.contents. Returns the reason if it can't
    virtual std::string keyboard(const std::string& title, const std::string& guide) = 0;   // empty = cancelled
    virtual std::unique_ptr<Stream> connect(const std::string& host) = 0;     // from any thread, but only one connection at a time
    virtual void refuse(bool on) { (void)on; }      // on: cuts the open connection and lets no other one start
};

class App {
public:
    App(Host& h, Paths p);
    ~App() { stopCheck(); }
    bool frame(uint32_t pressed) { return guarded(pressed); }           // false = exit
    Canvas canvas{1280, 720};
    void start();                           // after loading the fonts
private:
    bool guarded(uint32_t pressed); bool step(uint32_t pressed);
    enum class Screen { List, Menu, Confirm, Message, Options, Files, Catalog, Profiles, Settings };
    Host& host;
    Library lib;
    Screen screen = Screen::List, home = Screen::List;      // what is shown, and the tab it belongs to
    void show(Screen tab) { home = screen = tab; dirty = true; }
    int sel = 0, top = 0, menuSel = 0, optSel = 0, scroll = 0;
    bool dirty = true, quit = false, upToDate = false, waiting = false;     // waiting: the game has to be opened once
    std::string baseText, baseError;
    int kept = -1;                              // Switch 2: MB of originals on the card; -1 = not looked at yet
    InstallState state = InstallState::None;

    std::string msgTitle; std::vector<std::string> msgLines; bool msgBad = false;
    std::string askTitle, askText; std::function<void()> askYes; bool askOnYes = true, askDanger = false;

    std::string previewFor; Image preview; double selTime = 0;

    // game file browser
    std::unique_ptr<GameFiles> game; std::string dir; std::vector<GameFiles::Node> nodes; int fileSel = 0; bool withHd = true;
    Screen back = Screen::List;
    void openFiles(); void enterDir(const std::string& d, const std::string& select); void extractSelected(); void drawFiles();

    // GitHub
    Catalog catalog; int catSel = 0;
    std::string search; std::vector<int> found;     // what is searched, and which mods of the catalogue are shown
    static const int CatRows = 4;                   // rows before the mods; while searching only the first one is left
    int catFirst() const { return search.empty() ? CatRows : 1; }
    int catCount() const { return catFirst() + (int)found.size() + !catalog.pending.empty(); }     // the last one is "Load more"
    void filter(); void readMore(); void askSearch(); void searchMods(const std::string& words);
    void openCatalog(); void installRepo(std::string repo); void askEarly(std::vector<std::string>& l); void installZips(); void drawCatalog();

    // Updates: looked for when the app opens, and from the Mods tab
    std::map<std::string, std::string> heads;   // latest commit of each repository, from the last time they were checked
    std::set<const Game*> outdated;             // games with mods to update
    bool startCheck = true, shown = false;
    bool newer(const Mod& m) const { auto it = heads.find(toLower(m.repo)); return it != heads.end() && it->second != m.commit; }
    void checkMods(const Progress& cb, std::vector<std::string>& warnings); void lookForUpdates(); void askUpdate(const std::string& version);

    // The check when the app opens runs in its own thread, so it never makes anyone wait. Only `run` belongs to it until `done`
    struct Check { std::vector<ModSource> mods; std::string version; std::map<std::string, std::string> heads; std::atomic<bool> stop{false}, done{false}; std::thread run; };
    std::unique_ptr<Check> check;
    double lastInput = 0;
    void openingCheck(); void stopCheck(); void endCheck(); void markOutdated();
    Connector net() { return [this](const std::string& h) { stopCheck(); return host.connect(h); }; }

    std::vector<Library::Profile> profs; int profSel = 0;
    void openProfiles(const std::string& select); void profileInput(uint32_t b); void drawProfiles(); void header(int tab);
    int setSel = 0;
    void drawSettings();

    // Theme
    Image logo;
    std::vector<uint32_t> night;                // background already drawn
    int skin = 0;                               // button of the current tab, see button()
    struct Sprite { std::vector<uint32_t> px; };    // premultiplied colour and transparency
    std::map<std::string, Sprite> sprites;
    void cached(const std::string& key, Rect area, const std::function<void()>& paint);
    void drawButton(Rect r, int skin); void drawBar(Rect r); void drawPanel(Rect r, const std::string& title); void drawAlert(Rect r, const std::string& title);
    void backdrop(); void panel(Rect r, const std::string& title = "");
    void alertCard(Rect r, const std::string& title); void goldTitle(int x, int y, int size, const std::string& s, int maxW); int goldWidth(const std::string& s, int size);
    void button(Rect r, int skin); void bar(Rect r); void star(float x, float y, float r, Color c, bool glow);
    void lightLine(int x, int y, int w); void giftIcon(int x, int y); void peopleIcon(int x, int y); void row(Rect r, bool selected); void toggle(int x, int y, bool on);
    void scrollbar(int x, int y, int h, int first, int vis, int n); void keyIcon(int x, int y, float s, Color c);
    std::vector<Conflict> clashes; bool compare = false;    // compare: they have to be looked for again
    void findClashes();
    void changed();                             // after changing the list
    void showClashes();

    // Texts that don't fit: they slide by themselves
    double animStart = 0, wake = 0;             // last button; when to draw again (0 = never)
    int detailsH = 0;
    int slide(int extra, int speed);
    void line(int x, int y, int size, Color c, const std::string& s, int maxW, bool selected);
    int bigTitle(int x, int y, const std::string& s, int maxW);        // returns the height

    void updateApp();
    void useGame(const Game& g);
    void gameBar();
    void noGame();                              // explains why the game can't be read and how to fix it
    void waitGame();                            // Switch 2: the game has to be opened once so that the module copies the originals
    std::string here(std::string text) const;   // with the real folder of the app
    void refresh();
    void draw();
    void drawMods(); void drawList(); void drawDetails(); void drawMenu(); void drawConfirm(); void drawMessage(); void drawOptions();
    bool covered = false;                       // drawing the tab that is behind a box
    void hints(const std::vector<std::pair<std::string, std::string>>& h);
    int chip(int x, int y, const std::string& s, Color fg, Color bg);
    void ask(const std::string& t, const std::string& s, std::function<void()> yes, bool danger = false);
    void message(const std::string& t, const std::vector<std::string>& l, bool bad = false);
    void run(const std::string& title, const std::function<void(const Progress&)>& job);
    void apply(); void build(bool scratch);
    void move(int d);
    struct MenuItem { std::string title, text; std::function<void()> go; };
    std::vector<MenuItem> modItems(), settingItems();       // the selected mod's menu, and the Settings tab
    std::vector<const AssetFile*> optionalAssets();
};
