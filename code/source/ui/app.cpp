#include "../core/update.h"
#include "../core/version.h"
#include "app.h"
#include <algorithm>
#include <cmath>
#include <cstring>
#include <utility>

namespace {
const Color Line{78, 78, 88}, Text{244, 242, 236}, Muted{182, 182, 192}, Soft{232, 232, 240}, Navy{8, 22, 74},
            Gold{236, 200, 118}, Dark{18, 18, 40}, Good{134, 222, 176}, Bad{255, 142, 132};
const int MsgRows = 11, RowH = 78, ListTop = 146, ListBottom = 648, ListW = 700, Rows = (ListBottom - ListTop) / RowH;
}

static std::string sizeText(int64_t n);
static std::string profileTitle(const std::string& name) { return name == "Principal" ? T("Main") : name; }

App::App(Host& h, Paths p) : host(h), lib(std::move(p)) {}

void App::start() {
    auto last = readLines(lib.paths.gameFile());
    if (!last.empty()) if (auto* g = findGame(last[0])) lib.paths.g = g;
    host.busy(true);
    backdrop(); host.present(canvas);       // something to see while the card is read
    host.openGame(lib.paths);
    try { lib.prepareFolders(); refresh(); try { lib.updateModule(); } catch (const std::exception&) {} }      // the next time it is applied it says what is wrong
    catch (const std::exception& e) { host.busy(false); message(T("The SD card can't be used"), {e.what()}, true); startCheck = false; return; }
    host.busy(false);
    if (state == InstallState::Incomplete)
        message(T("The last build didn't finish"), {T("Press + to build again, or use Settings > Remove all mods."), T("Don't start the game until you do.")}, true);
    else if (!nx2 && !baseError.empty() && lib.access() == Library::Access::Missing) noGame();      // if the permission is already there, a warning when applying is enough
}

void App::askUpdate(const std::string& version) {
    ask(fmt(T("Update to %s?"), version.c_str()), fmt(T("There is a new version of OpenKH-NX. You have %s now. Your mods, profiles and settings aren't touched."), APP_VERSION), [this] {
        run(T("Updating the app"), [&](const Progress& cb) {
            AppRelease next = fetchApp(net(), cb);
            if (!newerVersion(next.version, APP_VERSION)) { message(T("The app is up to date"), {fmt(T("You have %s, the latest release."), APP_VERSION)}); return; }
            replaceChecked(lib.paths.self, next.nro);
            message(T("App updated"), {fmt(T("Close the app and open it again to use %s."), next.version.c_str())});
        });
    });
}

void App::updateApp() {
    std::string version;
    run(T("Looking for a new version"), [&](const Progress& cb) {
        cb("", 0);
        version = latestVersion(net());
        if (version.empty()) version = fetchApp(net(), cb).version;
        if (!newerVersion(version, APP_VERSION)) message(T("The app is up to date"), {fmt(T("You have %s, the latest release."), APP_VERSION)});
    });
    if (screen != Screen::Message) askUpdate(version);
}

void App::checkMods(const Progress& cb, std::vector<std::string>& warnings) {
    Github g(lib, net());
    for (auto& h : g.heads(lib.sources(), cb)) heads[h.first] = h.second;
    warnings = g.warnings;
}

// Once, when the app opens. It never gets in the way: without a connection, or if something fails, nothing is said
void App::openingCheck() {
    startCheck = false;
    if (!host.online()) return;
    check = std::make_unique<Check>();
    check->mods = lib.sources();
    Check* c = check.get();
    Host* h = &host;
    Library* l = &lib;              // Github only uses it for installing
    try {
        check->run = std::thread([c, h, l] {
            auto net = [h](const std::string& name) { return h->connect(name); };
            try {
                c->version = latestVersion(net);
                if (!c->stop) c->heads = Github(*l, net).heads(c->mods, [c](const std::string&, float) { return !c->stop; });
            } catch (const std::exception&) {}
            c->done = true;
        });
    } catch (const std::exception&) { check.reset(); }
}

void App::stopCheck() {
    if (!check) return;
    if (!check->done) { check->stop = true; host.refuse(true); }
    check->run.join();
    host.refuse(false);
    check.reset();
}

void App::endCheck() {
    check->run.join();
    const auto c = std::move(check);
    for (auto& h : c->heads) heads[h.first] = h.second;
    markOutdated();
    dirty = true;
    if (newerVersion(c->version, APP_VERSION)) askUpdate(c->version);
}

void App::markOutdated() {
    outdated.clear();
    if (!heads.empty()) for (auto& m : lib.sources()) { auto h = heads.find(toLower(m.repo)); if (h != heads.end() && h->second != m.commit) outdated.insert(m.game); }
}

void App::lookForUpdates() {
    run(T("Looking for updates"), [&](const Progress& cb) {
        std::vector<std::string> w, l;
        checkMods(cb, w);
        for (auto& m : lib.mods) if (newer(m)) l.push_back("• " + m.title);
        for (auto& m : lib.sources()) if (m.game != lib.paths.g && heads.count(toLower(m.repo)) && heads[toLower(m.repo)] != m.commit) l.push_back("• " + m.repo + " (" + m.game->title + ")");
        if (!l.empty()) { l.insert(l.begin(), T("These have a new version:")); l.push_back(""); l.push_back(T("Select the mod in the list, press − and choose Update.")); }
        else if (w.empty()) l.push_back(T("All the GitHub mods are up to date."));
        const bool failed = l.empty();
        for (auto& x : w) l.push_back("• " + x);
        message(T("Updates"), l, failed);
    });
}

// Each game has its own mods, profiles and packages; changing game doesn't touch what is applied in the others
static const std::vector<const Game*>& shownGames();
void App::useGame(const Game& g) {
    run(T("Opening ") + std::string(g.title), [&](const Progress& cb) {
        cb("", 0);
        game.reset(); nodes.clear(); catalog = Catalog(); found.clear(); search.clear(); profs.clear(); preview = Image();
        sel = top = catSel = profSel = 0;
        lib.paths.g = &g;
        host.openGame(lib.paths);
        lib.prepareFolders();
        writeFile(lib.paths.gameFile(), g.id, strlen(g.id));
    });
    if (home == Screen::Profiles) profs = lib.profiles();
    if (screen == Screen::Message) return;      // a warning came up
    if (home == Screen::Catalog) openCatalog();
    else if (home == Screen::Profiles) openProfiles(lib.profile);
    else if (!nx2 && !baseError.empty() && lib.access() == Library::Access::Missing) noGame();
}

std::string App::here(std::string t) const {
    const std::string a = "/switch/openkh-nx/";
    size_t i = nx2 ? t.find(a) : std::string::npos;
    return i == std::string::npos ? t : t.replace(i, a.size(), "/switch/openkh-nx2/");
}

void App::waitGame() {
    std::vector<std::string> l;
    if (const std::string e = lib.moduleError(); !e.empty()) { l.push_back(T("The last time, the game couldn't copy them. Check that the SD card has free space. The error was: ") + e); l.push_back(""); }
    l.push_back(fmt(T("Your mods change files of %s that aren't on the SD card yet. The game itself copies them when it starts. It is only needed when you add a mod that changes new files:"), lib.paths.g->title));
    l.push_back("");
    if (lib.gameOpen() != Library::GameOpen::No) l.push_back(T("1. The game is open now, and that way it doesn't copy anything: close it completely from the HOME menu (X on its icon) and start it again."));
    else l.push_back(T("1. Leave the app and start the game normally, without holding R."));
    l.push_back(T("2. Wait for the title screen. It can stay black while it copies: don't close it."));
    l.push_back(T("3. Close the game, open this app again and press +."));
    message(T("Open the game once"), l);
}

void App::noGame() {
    if (nx2) {
        try { lib.askOriginals(); waitGame(); } catch (const std::exception& e) { message(T("It couldn't be completed"), {e.what()}, true); }
        return;
    }
    if (lib.access() == Library::Access::Missing) {
        ask(T("Read the collection's files?"), "", [this] {
            run(T("Granting permission"), [&](const Progress&) {
                lib.grantAccess();
                message(T("Permission added"), {T("1. Close the app and KINGDOM HEARTS."), T("2. Hold R on the game's icon until the homebrew menu appears."), T("3. Open OpenKH-NX."), "",
                    T("If the homebrew menu ever stops opening, use a PC to copy /switch/openkh-nx/hbl-original.nsp over /atmosphere/hbl.nsp")});
            });
        }, true);
        return;
    }
    message(T("The game has to be read"), {fmt(T("To apply mods I need to read %s."), lib.paths.g->title), "", T("1. Close the app and KINGDOM HEARTS."), T("2. Hold R on the game's icon until the homebrew menu appears."),
        T("3. Open OpenKH-NX and press +."), "", T("If you change mods often, turn on Settings > Keep the originals and you won't need R every time.")}, true);
}

void App::refresh() {
    lib.load();
    state = lib.installState();
    changed();
    baseError.clear(); baseText.clear();
    try { baseText = lib.describeBase(); } catch (const std::exception& e) { baseError = e.what(); }
    kept = nx2 && baseError.empty() ? -1 : 0;
    sel = std::clamp(sel, 0, std::max(0, (int)lib.mods.size() - 1));
    markOutdated();
    previewFor.clear(); preview = Image();
    selTime = host.seconds();
    dirty = true;
}

void App::message(const std::string& t, const std::vector<std::string>& l, bool bad) {
    msgTitle = t; msgLines.clear(); msgBad = bad; scroll = 0; back = home;
    for (auto& s : l) {
        if (s.empty()) msgLines.push_back("");
        for (auto& w : canvas.wrap(s, 24, 960)) msgLines.push_back(w);
    }
    screen = Screen::Message; dirty = true;
}
void App::ask(const std::string& t, const std::string& s, std::function<void()> y, bool danger) { back = home; askDanger = danger; askOnYes = !danger; askTitle = t; askText = s; askYes = std::move(y); screen = Screen::Confirm; dirty = true; }

void App::run(const std::string& title, const std::function<void(const Progress&)>& job) {
    host.busy(true);
    double last = -1;
    auto cb = [&](const std::string& what, float v) {
        double now = host.seconds();
        if (now - last < 0.05 && v < 1) return true;
        last = now;
        canvas.noClip();
        backdrop();
        panel({160, 240, 960, 240}, title);
        canvas.textFit(200, 330, 22, Muted, what, 880);
                // A key moving towards its lock
        int px = 252 + (int)(780 * std::clamp(v, 0.f, 1.f));
        canvas.rect({200, 387, 850, 4}, Line, 2);
        canvas.rect({200, 387, std::max(4, px - 240), 4}, Gold, 2);
        canvas.paint({1046, 366, 40, 48}, Gold, [](float x, float y) { return std::fabs(std::hypot(x - 1066, y - 389) - 17) - 1.5f; });
        canvas.paint({1046, 366, 40, 48}, Gold, [](float x, float y) { float a = std::hypot(x - 1066, y - 384) - 5; float b = std::max(std::fabs(x - 1066) - 2 - (y - 384) * .18f, std::fabs(y - 391) - 7); return std::min(a, b); });
        keyIcon(px, 389, 1.15f, Gold);
        canvas.text(200, 428, 22, Muted, T("Don't turn off the console. Hold B to cancel."));
        host.present(canvas);
        return !host.cancelRequested();
    };
    screen = home;
    try { job(cb); }
    catch (const NeedGame& e) { if (nx2) waitGame(); else message(T("It couldn't be completed"), {e.what()}, true); }
    catch (const Cancelled&) { message(T("Cancelled"), {T("The operation wasn't completed.")}); }
    catch (const std::exception& e) { message(T("It couldn't be completed"), {e.what()}, true); }
    host.busy(false);
    try { refresh(); } catch (const std::exception& e) { message(T("Error reading the SD card"), {e.what()}, true); }
    if (state == InstallState::Incomplete) msgLines.push_back(T("Build again before starting the game."));
}

void App::build(bool scratch) {
    run(T("Building mods"), [&](const Progress& cb) {
        auto r = lib.build(cb, scratch);
        std::vector<std::string> l;
        if (!r.mods) l.push_back(T("No mods are on: the game is left without mods from this app."));
        else l.push_back(fmt(T("Mods applied: %d. Files changed: %d. New: %d. HD assets: %d."), r.mods, r.replaced, r.added, r.hd));
        if (r.loose) l.push_back(fmt(T("Loose files installed: %d."), r.loose));
        if (lib.gameOpen() != Library::GameOpen::No) l.push_back(T("The game is open now: close it completely from the HOME menu (X on its icon) before starting it again. The mods are only loaded when it starts."));
        else l.push_back(T("Leave the app and start the game normally, without holding R."));
        if (!r.warnings.empty()) { l.push_back(""); l.push_back(fmt(T("Warnings (%d), saved in log.txt:"), (int)r.warnings.size())); for (auto& w : r.warnings) l.push_back("• " + w); }
        message(r.warnings.empty() ? T("Done") : T("Done, with warnings"), l);
    });
}

void App::move(int d) {
    auto& m = lib.mods;
    int to = sel + d;
    if (m.empty() || !m[sel].enabled || to < 0 || to >= (int)m.size() || !m[to].enabled) return;
    std::swap(m[sel], m[to]);
    sel = to;
    lib.save();
    changed();
}

std::vector<const AssetFile*> App::optionalAssets() {
    std::vector<const AssetFile*> r;
    if (sel < (int)lib.mods.size()) for (auto& a : lib.mods[sel].assets) if (a.collectionOptional) r.push_back(&a);
    return r;
}

void App::apply() {
    if (!nx2 && !baseError.empty()) noGame();       // on Switch 2 building says it if there is something missing
    else if (state == InstallState::Foreign)
        ask(T("There's already a mod installed by hand"), fmt(T("You have your own %s in atmosphere. I'll keep it in the app's previous folder and put your mods on top, without losing the one you use."), lib.paths.g->first()), [this] { build(false); });
    else build(false);
}

// What has to do with the selected mod
std::vector<App::MenuItem> App::modItems() {
    std::vector<MenuItem> v;
    const bool any = !lib.mods.empty(), git = any && !lib.mods[sel].repo.empty();
    if (any) v.push_back({T("Apply the mods"), upToDate ? T("They are already applied. The same as +") : T("Puts the ones that are on into the game. The same as +"), [this] { apply(); }});
    if (any) v.push_back({T("Update the selected mod"), !git ? T("It wasn't installed from GitHub") : (newer(lib.mods[sel]) ? std::string(T("New version")) + ": " : std::string()) + lib.mods[sel].title, [this, git] {
        if (git) installRepo(lib.mods[sel].repo); else screen = Screen::Menu;
    }});
    v.push_back({T("Look for updates"), T("For the mods you installed from GitHub"), [this] { lookForUpdates(); }});
    if (any) v.push_back({T("Delete the selected mod"), lib.mods[sel].title, [this] {
        ask(T("Delete \"") + lib.mods[sel].title + "\"?", T("Its folder is deleted from the SD card. This can't be undone."), [this] {
            std::string id = lib.mods[sel].id;
            run(T("Deleting"), [&](const Progress&) { lib.removeMod(id); });
        }, true);
    }});
    return v;
}

std::vector<App::MenuItem> App::settingItems() {
    std::vector<MenuItem> v;
    v.push_back({T("Read the mods folder again"), here("/switch/openkh-nx/mods/") + lib.paths.g->id, [this] { run(T("Reading"), [&](const Progress&) {}); }});
    if (!nx2) v.push_back({T("Build from scratch"), T("Copies the original package again (slower)"), [this] { if (baseError.empty()) build(true); else noGame(); }});
    v.push_back({T("Remove all mods"), lib.hasPrevious() ? T("Goes back to the mod you had installed by hand") : T("Leaves the game as the original"), [this] {
        ask(T("Remove all mods?"), T("This deletes what this app built. Your mods stay on the SD card and you can build them again."), [this] {
            run(T("Restoring"), [&](const Progress&) { lib.restore(); message(T("Done"), {T("This app's mods have been removed.")}); });
        }, true);
    }});
    if (nx2 && (state == InstallState::Ours || lib.lastStart() != Library::Started::None)) {
        const auto s = lib.lastStart();
        v.push_back({T("Did the game load the mods?"), s == Library::Started::On ? T("Yes, the last time it was opened") : s == Library::Started::Off ? T("No. A: see why") : T("It hasn't been opened since you applied them"), [this] {
            std::vector<std::string> log, l;
            const auto s = lib.lastStart(&log);
            if (s == Library::Started::On) l.push_back(T("Yes. If you don't notice them, look at log.txt: it says what each mod changed."));
            else if (s == Library::Started::Off) l.push_back(T("No. Close the game completely, apply the mods again and open it. If it goes on like this, send what is below to the author of the app."));
            else { l.push_back(T("The game hasn't left any note since you applied the mods. If you have opened it:"));
                l.push_back(T("• It was suspended: close it completely from the HOME menu (X on its icon) and open it again."));
                l.push_back(T("• Or kaiHEN wasn't running: turn it on after starting the console, and open the game again.")); }
            if (!log.empty()) { l.push_back(""); l.push_back("module.txt:"); for (auto& x : log) l.push_back(x); }
            message(T("Did the game load the mods?"), l, s == Library::Started::Off);
        }});
    }
    if (!nx2) {
    v.push_back({T("Extract game files"), T("Only for making mods. Not needed to use them"), [this] { openFiles(); }});
    v.push_back({lib.keepOriginals() ? T("Keep the originals: Yes") : T("Keep the originals: No"),
                 lib.keepOriginals() ? fmt(T("They take %d MB. Lets you apply mods without R"), (int)((lib.keptSize() + (1 << 20) - 1) >> 20)) : T("Turn on to apply mods and switch profiles without R"), [this] {
        run(T("Saving the originals"), [&](const Progress& cb) {
            bool on = !lib.keepOriginals();
            lib.setKeepOriginals(on, cb);
            if (!on) message(T("Originals deleted"), {T("To apply mods you'll have to open the app holding R on the KINGDOM HEARTS icon.")});
            else if (lib.paths.game.empty()) message(T("Option turned on"), {T("They'll be saved the next time you open the app holding R on the KINGDOM HEARTS icon and press +.")});
            else message(T("Originals saved"), {fmt(T("They take %d MB: only what the mods you have now use."), (int)((lib.keptSize() + (1 << 20) - 1) >> 20)), T("You can now apply them and switch profiles without R."), T("A new mod will need R once.")});
        });
    }});
    v.push_back({T("Copy the packages to the SD card"), fmt(T("Optional: takes %s; lets you open the app without R"), sizeText((int64_t)lib.paths.g->megas << 20).c_str()), [this] {
        ask(T("Copy the packages to the SD?"), fmt(T("It needs about %s free and takes several minutes."), sizeText((int64_t)lib.paths.g->megas << 20).c_str()), [this] {
            run(T("Copying the game"), [&](const Progress& cb) { lib.extractBase(cb); message(T("Done"), {T("You can now open the app from the album too.")}); });
        });
    }});
    if (lib.canRevoke()) v.push_back({T("Remove the read permission"), T("Puts /atmosphere/hbl.nsp back as it was"), [this] {
        ask(T("Remove the permission?"), T("The homebrew loader goes back to how it was. The app won't be able to read the game until you grant it again."), [this] {
            run(T("Removing the permission"), [&](const Progress&) { lib.revokeAccess(); message(T("Done"), {T("The homebrew loader is the original one again.")}); });
        }, true);
    }});
    else v.push_back({T("Check that the game can be read"), baseError.empty() ? T("Read from: ") + baseText : std::string(T("It can't be read right now")), [this] {
        if (!baseError.empty()) noGame(); else message(T("The game reads fine"), {T("Read from: ") + baseText});
    }});
    }
    if (kept < 0) kept = (int)((lib.keptSize() + (1 << 20) - 1) >> 20);
    if (kept) v.push_back({T("Delete the saved originals"), fmt(T("They take %d MB. The mods already applied keep working"), kept), [this] {
        ask(T("Delete the saved originals?"), T("To apply mods again you'll have to open the game once first."), [this] {
            run(T("Deleting"), [&](const Progress&) { lib.dropOriginals(); });
        }, true);
    }});
    int next = 0;
    const auto& all = languages();
    for (int i = 0; i < (int)all.size(); i++) if (language() == all[i].code) next = (i + 1) % all.size();
    std::string others;
    for (auto& l : all) if (language() != l.code) others += (others.empty() ? "" : ", ") + std::string(l.name);
    v.push_back({"Idioma / Language: " + std::string(all[(next + all.size() - 1) % all.size()].name), "A: " + std::string(all[next].name), [this, next] {
        std::string c = languages()[next].code;
        stopCheck();                    // its thread reads the texts too
        setLanguage(c);
        try { writeFile(lib.paths.languageFile(), c.data(), c.size()); } catch (const std::exception& e) { message(T("It couldn't be completed"), {e.what()}, true); return; }
        refresh();
    }});
    v.push_back({T("Update the app"), fmt(T("You have %s. Looks for a new one on GitHub"), APP_VERSION), [this] { updateApp(); }});
    return v;
}

// An error that nobody expected is shown instead of closing the app
bool App::guarded(uint32_t b) {
    try { return step(b); }
    catch (const std::exception& e) {
        host.busy(false);
        compare = false;
        message(T("It couldn't be completed"), {e.what()}, true);
        return true;
    }
}

bool App::step(uint32_t b) {
    int before = sel;
    if (b) { dirty = true; lastInput = host.seconds(); }
    if (compare && !b && shown) findClashes();
    if (startCheck && !b && shown && screen == home) openingCheck();
    if (check && check->done && !b && screen == home && host.seconds() - lastInput > 1) endCheck();      // not under a button being pressed
    // Tabs: Mods, Profile, Download, Settings
    if ((b & (BtnZL | BtnZR)) && screen == home) {
        int t = home == Screen::List ? 0 : home == Screen::Profiles ? 1 : home == Screen::Catalog ? 2 : 3;
        t = (t + (b & BtnZR ? 1 : 3)) % 4;
        if (t == 0) show(Screen::List); else if (t == 1) openProfiles(lib.profile); else if (t == 2) openCatalog(); else show(Screen::Settings);
        b = 0;
    }
    if ((b & (BtnPadLeft | BtnPadRight)) && screen == home) {
        const auto& v = shownGames();
        size_t at = std::find(v.begin(), v.end(), lib.paths.g) - v.begin();
        useGame(*v[(at + (b & BtnPadRight ? 1 : v.size() - 1)) % v.size()]);
        b = 0;
    }
    int n = lib.mods.size();
    auto step = [&](int& v, int count) { if (count < 1) return; if (b & BtnUp) v = (v + count - 1) % count; if (b & BtnDown) v = (v + 1) % count; };
    switch (screen) {
    case Screen::List:
        step(sel, n);
        if ((b & BtnA) && n) {
            // When turned on it goes to the end of the active ones; when turned off, to the start of the inactive ones
            Mod m = lib.mods[sel];
            if (!m.enabled && (!m.error.empty() || !m.fits())) { message(m.title, m.notes(), true); break; }
            m.enabled = !m.enabled;
            lib.mods.erase(lib.mods.begin() + sel);
            int k = lib.enabledCount();
            lib.mods.insert(lib.mods.begin() + k, m);
            lib.save();
            changed();
        }
        if (b & BtnL) move(-1);
        if (b & BtnR) move(1);
        if (b & BtnX) { showClashes(); break; }
        if ((b & BtnY) && !optionalAssets().empty()) { screen = Screen::Options; optSel = 0; }
        if (b & BtnMinus) { screen = Screen::Menu; menuSel = 0; }
        if (b & BtnPlus) apply();
        if (b & BtnB) quit = true;
        break;
    case Screen::Menu: {
        auto it = modItems();
        step(menuSel, it.size());
        if (b & BtnA) { screen = home; it[menuSel].go(); }
        else if (b & (BtnB | BtnMinus)) screen = home;
        break;
    }
    case Screen::Settings: {
        auto it = settingItems();
        step(setSel, it.size());
        if (b & BtnA) it[setSel].go();
        else if (b & BtnB) show(Screen::List);
        break;
    }
    case Screen::Confirm:
        if (b & (BtnLeft | BtnRight | BtnUp | BtnDown)) askOnYes = !askOnYes;
        if ((b & BtnA) && askOnYes) { screen = home; auto f = askYes; f(); }
        else if (b & (BtnA | BtnB)) screen = back;
        break;
    case Screen::Message:
        if (b & BtnUp) scroll = std::max(0, scroll - 1);
        if (b & BtnDown) scroll = std::min(std::max(0, (int)msgLines.size() - MsgRows), scroll + 1);
        if (b & (BtnA | BtnB)) screen = back;
        break;
    case Screen::Files:
        step(fileSel, nodes.size());
        if (b & BtnL) fileSel = std::max(0, fileSel - 10);
        if (b & BtnR) fileSel = std::min((int)nodes.size() - 1, fileSel + 10);
        if ((b & BtnA) && nodes[fileSel].isDir) enterDir(dir + nodes[fileSel].name + "/", "");
        else if (b & (BtnX | BtnA)) extractSelected();
        else if (b & BtnY) withHd = !withHd;
        else if (b & BtnB) {
            if (dir.empty()) { screen = home; game.reset(); nodes.clear(); break; }
            std::string d = dir.substr(0, dir.size() - 1);
            size_t p = d.rfind('/');
            enterDir(p == std::string::npos ? "" : d.substr(0, p + 1), p == std::string::npos ? d : d.substr(p + 1));
        }
        break;
    case Screen::Profiles:
        step(profSel, profs.size());
        profileInput(b);
        break;
    case Screen::Catalog:
        step(catSel, catCount());
        if (b & BtnA) {
            const int mod = catSel - catFirst();
            if (catSel == 0) askSearch();
            else if (mod >= (int)found.size()) readMore();
            else if (mod >= 0) installRepo(catalog.mods[found[mod]].repo);
            else if (catSel == 1) {
                std::string t = host.keyboard(T("GitHub repository"), T("user/repository or user/repository@branch"));
                if (trim(t).empty()) break;
                std::string p = parseRepo(t);
                if (p.empty()) { message(T("Not a GitHub repository"), {T("Write it as user/repository, or user/repository@branch for a specific branch.")}, true); }
                else installRepo(p);
            } else if (catSel == 2) {
                std::string t = host.keyboard(T("Mod catalogue"), T("user/repository with downloadable-mods.json"));
                if (trim(t).empty()) break;
                bool ok = false;
                run(T("Reading the catalogue"), [&](const Progress& cb) {
                    cb(t, 0);
                    Github g(lib, net());
                    g.addCatalog(t);
                    ok = true;
                });
                if (ok) { catalog = Catalog(); openCatalog(); }
            } else installZips();
        } else if (b & BtnX) askSearch();
        else if (b & BtnY) { catalog = Catalog(); openCatalog(); }
        else if ((b & BtnB) && !search.empty()) searchMods("");
        else if (b & BtnB) show(Screen::List);
        break;
    case Screen::Options: {
        auto o = optionalAssets();
        step(optSel, o.size());
        if ((b & BtnA) && !o.empty()) {
            std::string k = lib.mods[sel].id + "|" + o[optSel]->name;
            if (!lib.optional.erase(k)) lib.optional.insert(k);
            lib.save();
            changed();
        }
        if (b & (BtnB | BtnY)) screen = home;
        break;
    }
    }
    if (sel != before) selTime = host.seconds();
    if (b) animStart = host.seconds();
    // The image is loaded when the selection stops on a mod, so that scrolling isn't slowed down
    if (n && sel < (int)lib.mods.size() && previewFor != lib.mods[sel].id && host.seconds() - selTime > 0.2) {
        auto& m = lib.mods[sel];
        previewFor = m.id;
        preview = Image();
        for (const char* f : {"/preview.png", "/icon.png"}) {
            preview = fitImage(loadImage(m.path + f), 448, 220);
            if (preview.ok()) break;
        }
        dirty = true;
    }
    if (wake > 0 && host.seconds() >= wake) dirty = true;
    if (dirty) { wake = 0; draw(); host.present(canvas); dirty = false; shown = true; }
    return !quit;
}

// ---------------------------------------------------------------- drawing

int App::chip(int x, int y, const std::string& s, Color fg, Color bg) {
    int w = canvas.measure(s, 20) + 24;
    canvas.rect({x, y, w, 32}, bg, 16);
    canvas.text(x + 12, y + 4, 20, fg, s);
    return w;
}
void App::hints(const std::vector<std::pair<std::string, std::string>>& h) {
    if (covered) return;
    canvas.rect({0, 660, 1280, 60}, {14, 14, 15, 235});
    lightLine(0, 660, 1280);
    int x = 40;
    for (auto& k : h) {
        int w = std::max(30, canvas.measure(k.first, 20) + 18);
        canvas.rect({x, 676, w, 30}, {26, 26, 32}, 15);
        canvas.frame({x, 676, w, 30}, Gold, 15, 2);
        canvas.text(x + (w - canvas.measure(k.first, 19)) / 2, 680, 19, Text, k.first);
        x += w + 10;
        x += canvas.text(x, 678, 22, Text, k.second) + 28;
    }
}

// Sway of what doesn't fit: wait, move to the end, wait and start again
int App::slide(int extra, int speed) {
    const double now = host.seconds(), wait = 1.2, end = 2.0, go = (double)extra / speed;
    double t = std::max(0.0, now - animStart);
    t -= (int)(t / (wait + go + end)) * (wait + go + end);
    double next = t < wait ? wait - t : t < wait + go ? 0.03 : wait + go + end - t;
    if (wake <= 0 || now + next < wake) wake = now + next;
    return (int)(std::clamp((t - wait) / go, 0.0, 1.0) * extra);
}
// Mod title in the title font: smaller if it is long, and in several lines if that isn't enough
int App::bigTitle(int x, int y, const std::string& s, int maxW) {
    int size = 32;
    while (size > 25 && canvas.measureTitle(s, size) > maxW) size--;
    std::vector<std::string> l{""};
    size_t i = 0;
    while (i < s.size()) {
        size_t e = std::min(s.find(' ', i), s.size());
        std::string w = s.substr(i, e - i), t = l.back().empty() ? w : l.back() + " " + w;
        if (canvas.measureTitle(t, size) > maxW && !l.back().empty()) l.push_back(w); else l.back() = t;
        i = e + 1;
    }
    for (size_t k = 0; k < l.size(); k++) if (int ly = y + (int)k * (size + 6); ly > ListTop - 2 * size && ly < ListBottom) canvas.title(x, ly, size, Gold, l[k], maxW);
    return (int)(l.size() - 1) * (size + 6) + size + 10;
}
// Single line of text: if it doesn't fit, it slides when selected and otherwise ends in an ellipsis
void App::line(int x, int y, int size, Color c, const std::string& s, int maxW, bool selected) {
    // Titles first get a little smaller
    if (size > 22) { int full = size; while (size > 20 && canvas.measure(s, size) > maxW) size--; y += (full - size) * 2 / 3; }
    int w = selected ? canvas.measure(s, size) : 0;
    if (w <= maxW) { canvas.textFit(x, y, size, c, s, maxW); return; }
    int off = slide(w - maxW, 70);
    canvas.clip({x, y - 6, maxW, size * 2});
    canvas.text(x - off, y, size, c, s);
    canvas.noClip();
}

void App::draw() {
    canvas.noClip();
    const bool box = screen == Screen::Menu || screen == Screen::Options || screen == Screen::Confirm || screen == Screen::Message;
    const Screen under = !box ? screen : screen == Screen::Menu || screen == Screen::Options ? Screen::List : back;
    skin = under == Screen::Profiles ? 1 : under == Screen::Catalog ? 2 : under == Screen::Files || under == Screen::Settings ? 3 : 0;
    backdrop();
    covered = box;
    if (under == Screen::Files) drawFiles();
    else if (under == Screen::Catalog) drawCatalog();
    else if (under == Screen::Profiles) drawProfiles();
    else if (under == Screen::Settings) drawSettings();
    else drawMods();
    covered = false;
    if (!box) return;
    skin = 0;
    canvas.rect({0, 0, 1280, 720}, {5, 7, 14, 190});
    if (screen == Screen::Menu) drawMenu();
    else if (screen == Screen::Confirm) drawConfirm();
    else if (screen == Screen::Message) drawMessage();
    else drawOptions();
}

void App::drawMods() {
    header(0);
    drawList();
    drawDetails();
    std::vector<std::pair<std::string, std::string>> h;
    if (!lib.mods.empty()) {
        h.push_back({"A", lib.mods[sel].enabled ? T("Turn off") : T("Turn on")});
        if (lib.mods[sel].enabled) h.push_back({"L / R", T("Priority")});
        if (!optionalAssets().empty()) h.push_back({"Y", T("Options")});
        for (auto& c : clashes) if (c.winner == lib.mods[sel].id || c.loser == lib.mods[sel].id) { h.push_back({"X", T("See conflicts")}); break; }
    }
    h.push_back({"+", T("Apply")}); h.push_back({"−", T("Menu")}); h.push_back({"B", T("Exit")});
    hints(h);
}

void App::drawList() {
    int n = lib.mods.size();
    if (!n) {
        canvas.title(40, 160, 36, Gold, T("You don't have any mods yet"));
        int y = 222;
        for (auto& l : canvas.wrap(here(T("Go to the Download tab (ZR) to get mods from GitHub, or copy a .zip to /switch/openkh-nx/install/ and install it from that same tab.")), 22, ListW - 60)) { canvas.text(40, y, 22, Muted, l); y += 32; }
        return;
    }
    const bool here = screen == Screen::List;       // nothing moves under a box
    if (sel < top) top = sel;
    if (sel >= top + Rows) top = sel - Rows + 1;
    top = std::clamp(top, 0, std::max(0, n - Rows));
    for (int i = top; i < std::min(n, top + Rows); i++) {
        auto& m = lib.mods[i];
        int y = ListTop + (i - top) * RowH;
        Rect r{30, y, ListW - 20, RowH - 8};
        row(r, i == sel);
        // switch
        toggle(66, y + 20, m.enabled);
        bool bad = !m.error.empty() || !m.fits();
        int right = 30 + r.w - 20;
        if (m.enabled) { std::string k = fmt(T("#%d"), i + 1); int w = canvas.measure(k, 22); canvas.text(right - w, y + 22, 22, i == sel ? Navy : Gold, k); right -= w + 14;
            for (auto& c : clashes) if (c.loser == m.id) { int q = canvas.measure(T("Conflict"), 20); canvas.text(right - q, y + 24, 20, i == sel ? Navy : Bad, T("Conflict")); right -= q + 14; break; } }
        else if (!m.notes().empty()) { int w = canvas.measure(bad ? "Error" : T("Warning"), 20); canvas.text(right - w, y + 24, 20, i == sel ? Navy : bad ? Bad : Gold, bad ? "Error" : T("Warning")); right -= w + 14; }
        if (newer(m)) { int w = canvas.measure(T("New version"), 20); canvas.text(right - w, y + 24, 20, i == sel ? Navy : Good, T("New version")); right -= w + 14; }
        line(136, y + 8, 25, m.enabled || i == sel ? Text : Muted, m.title, right - 136, here && i == sel);
        line(136, y + 40, 20, i == sel ? Soft : Muted, m.author.empty() ? m.id : m.author, right - 136, here && i == sel);
    }
    if (n > Rows) {
        scrollbar(ListW + 18, ListTop, ListBottom - ListTop - 8, top, Rows, n);
    }
}

void App::drawDetails() {
    const int X = 760, W = 480;
    panel({X - 16, ListTop, W + 12, ListBottom - ListTop - 8});
    int y = ListTop + 16;
    const int end = ListBottom - 24, view = end - y;
    canvas.clip({X - 16, ListTop + 8, W + 12, ListBottom - ListTop - 24});
    if (lib.mods.empty() && nx2) { canvas.noClip(); return; }
    if (lib.mods.empty()) {
        canvas.text(X, y, 22, Muted, T("Game files"));
        for (auto& l : canvas.wrap(baseError.empty() ? T("Read from: ") + baseText : baseError + T(". Press + to see how to fix it."), 22, W - 20)) { y += 32; canvas.text(X, y, 22, baseError.empty() ? Text : Bad, l); }
        canvas.noClip();
        return;
    }
    auto& m = lib.mods[sel];
    const int off = detailsH > view && screen == Screen::List ? slide(detailsH - view, 24) : 0, y0 = y - off;
    y = y0;
    if (preview.ok() && previewFor == m.id) { canvas.image(preview, X + (W - 20 - preview.w) / 2, y); y += preview.h + 16; }
    auto para = [&](const std::string& s, int size, Color c) {
        for (auto& l : canvas.wrap(s, size, W - 20)) {
            if (y > ListTop - 2 * size && y < ListBottom) canvas.text(X, y, size, c, l);
            y += size * 14 / 10;
        }
    };
    y += bigTitle(X, y - 2, m.title, W - 20);
    if (!m.author.empty()) para(T("By ") + m.author, 20, Muted);
    y += 10;
    if (newer(m)) { para(T("New version available. Press − to update it."), 20, Gold); y += 6; }
    for (auto& c : clashes) {
        if (c.loser == m.id) { para(lib.titleOf(c.winner) + fmt(T(" overrides %d file(s). Move this one above it if you want this one to win."), (int)c.files.size()), 20, Bad); y += 6; }
        if (c.winner == m.id) { para(fmt(T("Wins %d file(s) over "), (int)c.files.size()) + lib.titleOf(c.loser), 20, Good); y += 6; }
    }
    for (auto& s : m.notes()) { para(s, 20, m.error.empty() && m.fits() ? Gold : Bad); y += 6; }
    if (!m.repo.empty()) para("github.com/" + m.repo, 20, Muted);
    if (!m.assets.empty()) { para(fmt(T("Files in the mod: %d"), (int)m.assets.size()), 20, Muted); y += 6; }
    para(m.description, 21, Text);
    canvas.noClip();
    if (y - y0 != detailsH) { detailsH = y - y0; if (detailsH > view) wake = host.seconds(); }     // the height is known at the end
}

void App::drawMenu() {
    auto it = modItems();
    const int step = it.size() > 7 ? 74 : 78, h = 24 + (int)it.size() * step, y0 = 326 - h / 2;
    panel({240, y0, 800, h});
    for (int i = 0; i < (int)it.size(); i++) {
        Rect r{260, y0 + 12 + i * step, 760, 72};
        if (i == menuSel) row(r, true);
        canvas.text(322, r.y + 7, 25, Text, it[i].title);
        line(322, r.y + 40, 20, i == menuSel ? Soft : Muted, it[i].text, 670, i == menuSel);
    }
    hints({{"A", T("Choose")}, {"B", T("Back")}});
}
void App::drawConfirm() {
    auto l = askText.empty() ? std::vector<std::string>() : canvas.wrap(askText, 24, 720);
    const int w = std::clamp(goldWidth(askTitle, 34) + 110, 800, 1200);
    int h = 196 + (int)l.size() * 36;
    panel({640 - w / 2, 360 - h / 2, w, h}, askTitle);
    int y = 360 - h / 2 + 32;
    y += 56;
    for (auto& s : l) { canvas.text(280, y, 24, Muted, s); y += 36; }
    y += 14;
    const char* names[2] = {T("Yes"), T("No")};
    skin = askDanger ? 1 : 0;
    for (int i = 0; i < 2; i++) {
        bool on = askOnYes == (i == 0);
        Rect r{i ? 660 : 360, y, 260, 52};
        row(r, on);
        canvas.text(r.x + (r.w - canvas.measure(names[i], 25)) / 2, r.y + 11, 25, on ? Text : Muted, names[i]);
    }
    hints({{T("Left / Right"), T("Change")}, {"A", T("Choose")}, {"B", T("No")}});
}
void App::drawMessage() {
    int n = std::min(MsgRows, (int)msgLines.size()), h = 176 + n * 36;
    Rect box{120, 340 - h / 2, 1040, h};
    if (msgBad) alertCard(box, msgTitle); else panel(box, msgTitle);
    int y = 340 - h / 2 + 28;
    y += 58;
    for (int i = scroll; i < scroll + n && i < (int)msgLines.size(); i++, y += 36) canvas.text(160, y, 24, Text, msgLines[i]);
    // OK, inside the box at the bottom right
    Rect ok{box.x + box.w - 236, box.y + box.h - 72, 206, 48};
    button(ok, msgBad ? 1 : 0);
    canvas.text(ok.x + (ok.w - canvas.measure(T("OK"), 24)) / 2, ok.y + 10, 24, Text, T("OK"));
    std::vector<std::pair<std::string, std::string>> k;
    if ((int)msgLines.size() > n) k.push_back({T("Up / Down"), fmt(T("See more (%d of %d)"), scroll + n, (int)msgLines.size())});
    hints(k);
}
void App::drawOptions() {
    auto o = optionalAssets();
    panel({160, 80, 960, 560}, T("Options of ") + lib.mods[sel].title);
    int vis = 8, first = std::clamp(optSel - vis / 2, 0, std::max(0, (int)o.size() - vis));
    for (int i = first; i < std::min((int)o.size(), first + vis); i++) {
        Rect r{180, 160 + (i - first) * 58, 920, 52};
        bool on = lib.optionalOn(lib.mods[sel], o[i]->name);
        if (i == optSel) row(r, true);
        toggle(200, r.y + 11, on);
        line(272, r.y + 11, 23, Text, o[i]->name, 800, i == optSel);
    }
    hints({{"A", T("Change")}, {"B", T("Back")}});
}

// ---------------------------------------------------------------- game browser

static std::string sizeText(int64_t n) {
    if (n >= 1LL << 30) { std::string s = fmt("%.1f GB", n / 1073741824.0); if (language() == "es") s[s.find('.')] = ','; return s; }
    return n >= 1 << 20 ? fmt("%d MB", (int)(n >> 20)) : fmt("%d KB", (int)((n + 1023) >> 10));
}

void App::openFiles() {
    run(T("Reading the game"), [&](const Progress& cb) { game = std::make_unique<GameFiles>(lib.paths, cb); });
    if (!game || screen == Screen::Message) { game.reset(); return; }
    enterDir("", "");
    screen = Screen::Files;
}
void App::enterDir(const std::string& d, const std::string& select) {
    dir = d;
    nodes = game->list(d);
    fileSel = 0;
    for (int i = 0; i < (int)nodes.size(); i++) if (nodes[i].name == select) fileSel = i;
}
void App::extractSelected() {
    auto n = nodes[fileSel];
    std::string what = dir + n.name + (n.isDir ? "/" : "");
    if (n.isAll) what = dir;
    auto go = [this, what] {
        run(T("Extracting"), [&](const Progress& cb) {
            auto r = game->extract(what, withHd, cb);
            std::vector<std::string> l{fmt(T("Written: %d. Already there: %d. HD textures and assets: %d."), r.files, r.skipped, r.hd),
                                       fmt(T("They are in /switch/openkh-nx/extracted/%s (folders original and remastered)."), lib.paths.g->id)};
            for (auto& w : r.warnings) l.push_back("• " + w);
            message(r.warnings.empty() ? T("Extraction finished") : T("Extraction finished, with warnings"), l);
        });
        if (screen != Screen::Message) screen = Screen::Files;
        back = Screen::Files;
    };
    if (n.count < 200) { go(); return; }
    ask(T("Extract ") + (what.empty() ? std::string(T("the whole game")) : what.substr(0, what.size() - n.isDir - (n.isAll ? 1 : 0))) + "?",
        fmt(T("%d files, %s"), n.count, sizeText(n.size).c_str()) + (withHd ? T(", plus their HD textures (many GB for the whole game).") : T(", without HD textures.")) +
        T(" It can take a while. If you cancel, next time it carries on where it left off."), go);
    back = Screen::Files;
}

void App::drawFiles() {
    canvas.title(40, 24, 38, Text, T("Game files"));
    line(40 + canvas.measureTitle(T("Game files"), 38) + 20, 35, 22, Muted, "/" + dir, 560, true);
    std::string s = withHd ? T("With HD textures") : T("Without HD textures");
    chip(1240 - canvas.measure(s, 20) - 24, 32, s, Dark, withHd ? Gold : Muted);
    lightLine(0, 88, 1280);
    panel({16, 94, 1244, 562});
    const int vis = 11, h = 50, n = nodes.size();
    int first = std::clamp(fileSel - vis / 2, 0, std::max(0, n - vis));
    for (int i = first; i < std::min(n, first + vis); i++) {
        auto& e = nodes[i];
        Rect r{30, 100 + (i - first) * h, 1200, h - 4};
        if (i == fileSel) row(r, true);
        std::string info = e.isDir || e.isAll ? fmt(T("%d files · "), e.count) + sizeText(e.size) : sizeText(e.size);
        int w = canvas.measure(info, 20);
        canvas.text(1200 - w, r.y + 11, 20, i == fileSel ? Soft : Muted, info);
        std::string t = e.isAll ? (dir.empty() ? T("The whole game") : T("This whole folder")) : e.isDir ? e.name + "/" : e.name;
        line(74, r.y + 9, 23, e.isAll && i != fileSel ? Gold : Text, t, 1090 - w, i == fileSel);
    }
    if (n > vis) {
        scrollbar(1242, 100, vis * h - 4, first, vis, n);
    }
    std::vector<std::pair<std::string, std::string>> k;
    if (n && nodes[fileSel].isDir) k.push_back({"A", T("Open")});
    k.push_back({"X", T("Extract")}); k.push_back({"Y", withHd ? T("Without HD") : T("Include HD")});
    k.push_back({"L / R", T("Skip 10")}); k.push_back({"B", dir.empty() ? T("Back") : T("Up")});
    hints(k);
}

// ---------------------------------------------------------------- GitHub

void App::openCatalog() {
    show(Screen::Catalog);
    if (catalog.empty()) {
        std::vector<std::string> w;
        run(T("Reading the catalogues"), [&](const Progress& cb) {
            Github g(lib, net());
            try {
                catalog = g.catalog([&](const std::string& t, float v) { return cb(t, 0.2f * v); });
                g.readMore(catalog, search, [&](const std::string& t, float v) { return cb(t, 0.2f + 0.8f * v); });
            } catch (...) { filter(); throw; }
            w = g.warnings;
        });
        // Even if the catalogue fails, a repository can be typed by hand
        if (screen != Screen::Message && !w.empty()) message(T("Some catalogue couldn't be read"), w);
    }
    filter();
}

// Which mods are shown
void App::filter() {
    found.clear();
    for (int i = 0; i < (int)catalog.mods.size(); i++) if (matches(catalog.mods[i], search)) found.push_back(i);
    catSel = std::clamp(catSel, 0, catCount() - 1);
}

void App::readMore() {
    run(T("Reading the catalogues"), [&](const Progress& cb) { Github(lib, net()).readMore(catalog, search, cb); });
    filter();       // the first new one is where "Load more" was
}

void App::askSearch() {
    std::string t = trim(host.keyboard(T("Search mods"), T("Title, author or repository")));
    if (!t.empty()) searchMods(t);
}

void App::searchMods(const std::string& words) {
    search = words;
    catSel = 0;
    dirty = true;
    // The ones that haven't been read yet and look like it
    if (!words.empty() && std::any_of(catalog.pending.begin(), catalog.pending.end(), [&](auto& p) { return matches(p.repo + " " + p.about, words); })) readMore();
    filter();
    if (!words.empty() && !found.empty()) catSel = 1;
}

// Switch 2: asks for the originals as soon as there is a new mod, so that the next time the game is opened it copies them
void App::askEarly(std::vector<std::string>& l) {
    if (!nx2) return;
    try { if (lib.askOriginals()) l.push_back(T("Before applying it, open the game once and wait for the title screen, so that it copies the originals the mod needs.")); }
    catch (const std::exception& e) { l.push_back(e.what()); }
}

void App::installRepo(std::string repo) {       // a copy: installing reloads the list it may come from
    run(T("Downloading from GitHub"), [&](const Progress& cb) {
        Github g(lib, net());
        const bool had = std::any_of(lib.mods.begin(), lib.mods.end(), [&](auto& m) { return toLower(m.repo) == toLower(repo); });
        const Game* of = g.install(repo, cb);
        std::vector<std::string> l;
        if (of != lib.paths.g) l.push_back(fmt(T("It's a mod for %s. Switch games with the D-pad (left or right) to turn it on."), of->title));
        for (auto& m : lib.mods) if (toLower(m.repo) == toLower(repo)) {
            l.push_back(m.title);
            l.push_back(m.enabled ? T("It was already on: press + in the list to apply the new version.") : T("Turn it on in the list with A and press + to apply it."));
            for (auto& n : m.notes()) l.push_back("• " + n);
        }
        for (auto& m : lib.sources()) if (toLower(m.repo) == toLower(repo)) heads[toLower(repo)] = m.commit;
        if (!g.summary.empty()) l.push_back(g.summary);
        for (auto& w : g.warnings) l.push_back(T("It was downloaded whole because the changes alone couldn't be downloaded: ") + w);
        for (auto& c : catalog.mods) if (toLower(c.repo) == toLower(repo)) c.installed = true;
        askEarly(l);
        message(had ? T("Mod updated") : T("Mod installed"), l);
    });
}

void App::installZips() {
    run(T("Installing mods"), [&](const Progress& cb) {
        auto r = lib.installZips(cb);
        if (r.empty()) r.push_back(here(T("There is no .zip in /switch/openkh-nx/install/")));
        else r.push_back(T("New mods show up turned off at the end of the list."));
        askEarly(r);
        message(T("Install mods"), r);
    });
}

void App::drawCatalog() {
    header(2);
    const int vis = Rows, h = RowH, n = catCount(), start = catFirst(), end = start + (int)found.size();
    int first = std::clamp(catSel - vis / 2, 0, std::max(0, n - vis));
    for (int i = first; i < std::min(n, first + vis); i++) {
        Rect r{30, ListTop + (i - first) * h, 1200, h - 8};
        row(r, i == catSel);
        std::string t, d; int right = 1196;
        const bool mod = i >= start && i < end;
        if (i == 0 && search.empty()) { t = T("Search mods"); d = T("By title, author or repository"); }
        else if (i == 0) { t = T("Search: ") + search; d = found.empty() ? T("No mod matches. A: search for something else. B: see them all") : fmt(T("Results: %d. A: search for something else. B: see them all"), (int)found.size()); }
        else if (i >= end) { t = T("Load more"); d = fmt(search.empty() ? T("%d repositories left") : T("Looks in the %d repositories left"), (int)catalog.pending.size()); }
        else if (!mod && i == 1) { t = T("Type user/repository"); d = T("To install any public mod from GitHub. Also takes user/repository@branch"); }
        else if (!mod && i == 2) { t = T("Add a catalogue"); d = catalog.empty() ? T("You don't have any yet. The mods in your list will show up here") : T("Another list of mods published on GitHub"); }
        else if (!mod) { t = T("Install mods from .zip"); d = here(T("Reads /switch/openkh-nx/install/ (.zip or each game's .pcpatch)")); }
        else {
            auto& c = catalog.mods[found[i - start]];
            t = c.title;
            d = c.repo + (c.description.empty() ? "" : " · " + c.description);
            for (auto& ch : d) if (ch == '\n') ch = ' ';
            const bool update = std::any_of(lib.mods.begin(), lib.mods.end(), [&](auto& m) { return toLower(m.repo) == toLower(c.repo) && newer(m); });
            std::string s = update ? T("New version") : c.installed ? T("Installed") : c.scripts ? T("Has PC scripts") : "";
            if (!s.empty()) { int w = canvas.measure(s, 20); canvas.text(right - w, r.y + 11, 20, i == catSel ? Text : c.installed && !update ? Good : Gold, s); right -= w + 16; }
        }
        if (mod && i != catSel) giftIcon(r.x + 40, r.y + r.h / 2 + 1);
        const int L = mod ? 100 : 78;
        line(L, r.y + 8, 25, !mod && i != catSel ? Gold : Text, t, right - L, screen == Screen::Catalog && i == catSel);
        line(L, r.y + 40, 20, i == catSel ? Soft : Muted, d, 1194 - L, screen == Screen::Catalog && i == catSel);
    }
    if (n > vis) {
        scrollbar(1242, ListTop, vis * h - 8, first, vis, n);
    }
    const bool mod = catSel >= start && catSel < end;
    hints({{"A", mod ? (catalog.mods[found[catSel - start]].installed ? T("Update") : T("Download")) : T("Choose")}, {"X", T("Search")}, {"Y", T("Reload")}, {"B", search.empty() ? T("Back") : T("See all")}});
}

// ---------------------------------------------------------------- tabs and profiles

void App::header(int tab) {

    canvas.image(logo, 14, 7);
    canvas.title(100, 24, 38, Text, "OpenKH-NX");
    std::string s; Color bg = Good;
    if (!baseError.empty() && !(nx2 && lib.mods.empty())) { s = nx2 ? T("Open the game once") : T("To apply, open with R"); bg = Gold; }
    else if (state == InstallState::Incomplete) { s = T("Incomplete build"); bg = Bad; }
    else if (waiting) { s = T("Open the game once"); bg = Gold; }
    else if (!upToDate) { s = T("Changes not applied"); bg = Gold; }
    else if (state == InstallState::Foreign) { s = T("Mod installed by hand"); bg = Muted; }
    else if (!lib.enabledCount()) { s = T("Original game"); bg = Muted; }
    else s = T("Mods applied");
    int right = 1240 - canvas.measure(s, 20) - 24;
    chip(right, 32, s, Dark, bg);
    int x = 100 + canvas.measureTitle("OpenKH-NX", 38) + 26;
    auto key = [&](const char* k) { canvas.frame({x, 33, 40, 28}, Muted, 8, 2); canvas.text(x + (40 - canvas.measure(k, 18)) / 2, 36, 18, Muted, k); x += 52; };
    key("ZL");
    const std::string profile = profileTitle(lib.profile);       // the built-in one, "Principal", is translated when shown
    std::string names[4] = {"Mods", T("Profile: ") + profile, T("Download"), T("Settings")};
    // What is left for the profile's tab. If not even its name fits, all the tabs get a little smaller
    int size = 23, room = 0;
    for (;; size--) {
        room = right - 14 - x - 232 - canvas.measure(names[0], size) - canvas.measure(names[2], size) - canvas.measure(names[3], size);
        if (size == 17 || canvas.measure(T("Profile"), size) <= room) break;
    }
    if (canvas.measure(names[1], size) > room) names[1] = T("Profile");      // the profile's name doesn't fit
    for (int i = 0; i < 4; i++) {
        int w = i == 1 ? std::min(canvas.measure(names[1], size), room) : canvas.measure(names[i], size);
        const int y = 32 + (23 - size) / 2;
        if (i == tab) {
            x += 14;
            Rect p{x, 24, w + 64, 44};
            button(p, i);
            canvas.textFit(p.x + (p.w - w) / 2, y, size, Text, names[i], w + 2);
            x += p.w + 10;
            continue;
        }
        canvas.textFit(x + 14, y, size, Muted, names[i], w);
        x += w + 28;
    }
    x += 12;
    key("ZR");
    lightLine(0, 88, 1280);
    gameBar();
}

// The games, in the collection's order. Always visible: changed with the D-pad
static const std::vector<const Game*>& shownGames() {
    static const std::vector<const Game*> v = {findGame("kh1"), findGame("kh2"), findGame("bbs")};
    return v;
}
void App::gameBar() {
    const auto& v = shownGames();
    const int y = 97, h = 40, x0 = 72, gap = 10, w = (1280 - 2 * x0 - gap * ((int)v.size() - 1)) / (int)v.size();
    for (int side : {-1, 1}) {
        const int cx = side < 0 ? 46 : 1234, cy = y + h / 2;
        canvas.paint({cx - 14, cy - 14, 28, 28}, Gold, [=](float px, float py) { float a = (px - cx) * side, b = std::fabs(py - cy); return std::max(-a - 6, a * .75f + b * .66f - 6); });
    }
    for (size_t i = 0; i < v.size(); i++) {
        const bool on = v[i] == lib.paths.g;
        Rect r{x0 + (int)i * (w + gap), y, w, h};
        canvas.rect(r, on ? Color{88, 68, 24, 235} : Color{20, 24, 38, 200}, 8);
        canvas.frame(r, on ? Gold : Line, 8, on ? 2 : 1);
        int tw = std::min(canvas.measure(v[i]->title, 22), w - 24);
        canvas.textFit(r.x + (w - tw) / 2, y + 7, 22, on ? Text : Muted, v[i]->title, tw + 2);
        if (outdated.count(v[i])) canvas.rect({r.x + w - 28, r.y + 14, 12, 12}, Good, 6);        // it has mods to update
    }
}

void App::openProfiles(const std::string& select) {
    profs = lib.profiles();
    profSel = std::clamp(profSel, 0, std::max(0, (int)profs.size() - 1));
    for (int i = 0; i < (int)profs.size(); i++) if (profs[i].name == select) profSel = i;
    show(Screen::Profiles);
}

void App::profileInput(uint32_t b) {
    if (b & BtnB) { show(Screen::List); return; }
    if (profs.empty()) return;
    std::string cur = profs[profSel].name;
    bool active = profs[profSel].active;
    try {
        if (b & BtnA) {
            if (active) { show(Screen::List); return; }
            lib.useProfile(cur);
            refresh();
            openProfiles(cur);
            if (!upToDate && baseError.empty()) {
                ask(T("Profile ") + cur + T(" turned on"), lib.enabledCount() ? T("Do you want to apply its mods to the game now?") : T("This profile has no mods. Do you want to leave the game without mods now?"), [this] { build(false); });
            }
        } else if (b & (BtnX | BtnY)) {
            bool copy = b & BtnY;
            std::string t = host.keyboard(copy ? T("Copy the profile ") + cur : T("New profile"), T("Profile name"));
            if (trim(t).empty()) return;
            openProfiles(lib.createProfile(t, copy ? cur : ""));
        } else if (b & BtnR) {
            std::string t = host.keyboard(T("Rename ") + cur, T("Profile name"));
            if (trim(t).empty()) return;
            openProfiles(lib.renameProfile(cur, t));
        } else if (b & BtnMinus) {
            if (active) { message(T("It can't be deleted"), {T("It's the active profile. Switch to another one first.")}); return; }
            ask(T("Delete the profile ") + cur + "?", T("The mods aren't deleted from the SD card."), [this, cur] { lib.deleteProfile(cur); openProfiles(lib.profile); }, true);
        }
    } catch (const std::exception& e) { message(T("It couldn't be completed"), {e.what()}, true); }
}

void App::drawProfiles() {
    header(1);
    const int vis = Rows, h = RowH, n = profs.size();
    int first = std::clamp(profSel - vis / 2, 0, std::max(0, n - vis));
    for (int i = first; i < std::min(n, first + vis); i++) {
        auto& p = profs[i];
        Rect r{30, ListTop + (i - first) * h, 1200, h - 8};
        row(r, i == profSel);
        int right = 1196;
        if (p.active) { int w = canvas.measure(T("Active"), 20); canvas.text(right - w, r.y + 11, 20, i == profSel ? Text : Good, T("Active")); right -= w + 16; }
        if (i != profSel) peopleIcon(r.x + 42, r.y + r.h / 2);
        line(100, r.y + 8, 25, Text, profileTitle(p.name), right - 100, i == profSel);
        std::string d = p.mods.empty() ? T("No mods") : fmt("%d mods: ", (int)p.mods.size());
        if (p.mods.size() == 1) d = "1 mod: ";
        for (size_t k = 0; k < p.mods.size(); k++) d += (k ? ", " : "") + p.mods[k];
        int x = 100;
        if (p.missing) x += canvas.text(x, r.y + 40, 20, Gold, fmt(T("%d missing from the SD card"), p.missing)) + 16;
        line(x, r.y + 40, 20, i == profSel ? Soft : Muted, d, 1194 - x, i == profSel);
    }
    if (n > vis) {
        scrollbar(1242, ListTop, vis * h - 8, first, vis, n);
    }
    bool act = n && profs[profSel].active;
    std::vector<std::pair<std::string, std::string>> k{{"A", act ? T("See its mods") : T("Use")}, {"X", T("New")}, {"Y", T("Copy")}, {"R", T("Rename")}};
    if (!act) k.push_back({"−", T("Delete")});
    k.push_back({"B", T("Back")});
    hints(k);
}

// ---------------------------------------------------------------- settings

void App::drawSettings() {
    header(3);
    auto it = settingItems();
    const int vis = Rows, h = RowH, n = it.size();
    setSel = std::min(setSel, n - 1);
    int first = std::clamp(setSel - vis / 2, 0, std::max(0, n - vis));
    for (int i = first; i < std::min(n, first + vis); i++) {
        Rect r{30, ListTop + (i - first) * h, 1200, h - 8};
        const bool on = i == setSel;
        row(r, on);
        line(78, r.y + 8, 25, Text, it[i].title, 1100, on && screen == Screen::Settings);
        line(78, r.y + 40, 20, on ? Soft : Muted, it[i].text, 1100, on && screen == Screen::Settings);
    }
    if (n > vis) scrollbar(1242, ListTop, vis * h - 8, first, vis, n);
    hints({{"A", T("Choose")}, {"B", T("Back")}});
}

// ---------------------------------------------------------------- conflicts

void App::changed() {
    upToDate = lib.upToDate(state);
    try { waiting = !upToDate && lib.waitingGame(); } catch (const std::exception&) { waiting = false; }
    clashes.clear();
    compare = true;                 // it can take a while: first the list is shown
}

void App::findClashes() {
    // A bit in each frame, so that the app doesn't freeze while many files are compared
    const double until = host.seconds() + 0.1;
    bool any = false;           // at least one each time, or a slow card would never let it finish
    try { clashes = lib.conflicts([&] { return !std::exchange(any, true) || host.seconds() < until; }); }
    catch (const Cancelled&) { return; }
    compare = false;
    dirty = true;
}

void App::showClashes() {
    if (lib.mods.empty()) return;
    if (compare) { message(T("Conflicts of ") + lib.mods[sel].title, {T("The mods are still being compared. Try again in a few seconds.")}); return; }
    const std::string& id = lib.mods[sel].id;
    std::vector<std::string> l;
    for (auto& c : clashes) {
        if (c.winner != id && c.loser != id) continue;
        if (!l.empty()) l.push_back("");
        l.push_back(T("Winner: ") + lib.titleOf(c.winner) + T(", loser: ") + lib.titleOf(c.loser) + ":");
        for (auto& f : c.files) l.push_back("• " + f);
    }
    if (l.empty()) return;
    l.push_back("");
    l.push_back(T("To change who wins, move the mods with L and R."));
    message(T("Conflicts of ") + lib.mods[sel].title, l);
}
