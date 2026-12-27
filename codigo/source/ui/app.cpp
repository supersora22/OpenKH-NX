#include "../core/update.h"
#include "../core/version.h"
#include "app.h"
#include <algorithm>
#include <cmath>
#include <cstring>

namespace {
const Color Line{78, 78, 88}, Text{244, 242, 236}, Muted{182, 182, 192}, Soft{232, 232, 240}, Navy{8, 22, 74},
            Gold{236, 200, 118}, Dark{18, 18, 40}, Good{134, 222, 176}, Bad{255, 142, 132};
const int MsgRows = 11, RowH = 78, ListTop = 146, ListBottom = 648, ListW = 700, Rows = (ListBottom - ListTop) / RowH;
}

static std::string sizeText(int64_t n);

App::App(Host& h, Paths p) : host(h), lib(std::move(p)) {}

void App::start() {
    auto last = readLines(lib.paths.gameFile());
    if (!last.empty()) if (auto* g = findGame(last[0])) lib.paths.g = g;
    host.openGame(lib.paths);
    try { lib.prepareFolders(); refresh(); }
    catch (const std::exception& e) { message(T("No se puede usar la tarjeta SD"), {e.what()}, true); return; }
    if (state == InstallState::Incomplete)
        message(T("La última compilación quedó a medias"), {T("Pulsa + para compilar de nuevo, o usa Menú > Quitar todos los mods."), T("No arranques el juego hasta hacerlo.")}, true);
    else if (!baseError.empty() && lib.access() == Library::Access::Missing) noGame();      // si ya hay permiso, basta con avisar al aplicar
}

void App::updateApp() {
    auto next = std::make_shared<AppRelease>();
    run(T("Buscando una versión nueva"), [&](const Progress& cb) {
        *next = fetchApp([this](const std::string& h) { return host.connect(h); }, cb);
        if (!newerVersion(next->version, APP_VERSION)) message(T("La app está al día"), {fmt(T("Tienes la %s, la última publicada."), APP_VERSION)});
    });
    if (next->version.empty() || !newerVersion(next->version, APP_VERSION)) { back = Screen::Menu; return; }
    ask(fmt(T("¿Actualizar a la %s?"), next->version.c_str()), fmt(T("Ahora tienes la %s. Tus mods, perfiles y ajustes no se tocan."), APP_VERSION), [this, next] {
        run(T("Actualizando la app"), [&](const Progress&) {
            replaceChecked(lib.paths.self, next->nro);
            message(T("App actualizada"), {fmt(T("Cierra la app y vuelve a abrirla para usar la %s."), next->version.c_str())});
        });
        back = Screen::Menu;
    });
    back = Screen::Menu;
}

// Cada juego tiene sus mods, perfiles y paquetes; cambiar no toca lo que ya está aplicado en los demás
static const std::vector<const Game*>& shownGames();
void App::useGame(const Game& g) {
    const Screen tab = screen;
    run(T("Abriendo ") + std::string(g.title), [&](const Progress& cb) {
        cb("", 0);
        game.reset(); nodes.clear(); catalog.clear(); profs.clear(); preview = Image();
        sel = top = catSel = profSel = 0;
        lib.paths.g = &g;
        host.openGame(lib.paths);
        lib.prepareFolders();
        writeFile(lib.paths.gameFile(), g.id, strlen(g.id));
    });
    if (screen != Screen::List) return;         // ha salido un aviso
    if (tab == Screen::Catalog) openCatalog();
    else if (tab == Screen::Profiles) openProfiles(lib.profile);
    else if (!baseError.empty() && lib.access() == Library::Access::Missing) noGame();
}

void App::noGame() {
    if (lib.access() == Library::Access::Missing) {
        ask(T("¿Leer archivos de la colección?"), "", [this] {
            run(T("Dando permiso"), [&](const Progress&) {
                lib.grantAccess();
                message(T("Permiso añadido"), {T("1. Cierra la app y KINGDOM HEARTS."), T("2. Mantén R sobre el icono del juego hasta que salga el menú homebrew."), T("3. Abre OpenKH-NX."), "",
                    T("Si el menú homebrew dejara de abrirse, copia desde el PC /switch/openkh-nx/hbl-original.nsp encima de /atmosphere/hbl.nsp")});
            });
        }, true);
        return;
    }
    message(T("Hay que leer el juego"), {fmt(T("Para aplicar mods tengo que leer %s."), lib.paths.g->title), "", T("1. Cierra la app y KINGDOM HEARTS."), T("2. Mantén R sobre el icono del juego hasta que salga el menú homebrew."),
        T("3. Abre OpenKH-NX y pulsa +."), "", T("Si cambias de mods a menudo, activa Menú > Ajustes > Guardar los originales y no hará falta R cada vez.")}, true);
}

void App::refresh() {
    lib.load();
    state = lib.installState();
    changed();
    baseError.clear(); baseText.clear();
    try { baseText = lib.describeBase(); } catch (const std::exception& e) { baseError = e.what(); }
    sel = std::clamp(sel, 0, std::max(0, (int)lib.mods.size() - 1));
    previewFor.clear(); preview = Image();
    selTime = host.seconds();
    dirty = true;
}

void App::message(const std::string& t, const std::vector<std::string>& l, bool bad) {
    msgTitle = t; msgLines.clear(); msgBad = bad; scroll = 0; back = Screen::List;
    for (auto& s : l) {
        if (s.empty()) msgLines.push_back("");
        for (auto& w : canvas.wrap(s, 24, 960)) msgLines.push_back(w);
    }
    screen = Screen::Message; dirty = true;
}
void App::ask(const std::string& t, const std::string& s, std::function<void()> y, bool danger) { back = Screen::List; askDanger = danger; askOnYes = !danger; askTitle = t; askText = s; askYes = std::move(y); screen = Screen::Confirm; dirty = true; }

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
                // Una llave que avanza hasta su cerradura
        int px = 252 + (int)(780 * std::clamp(v, 0.f, 1.f));
        canvas.rect({200, 387, 850, 4}, Line, 2);
        canvas.rect({200, 387, std::max(4, px - 240), 4}, Gold, 2);
        canvas.paint({1046, 366, 40, 48}, Gold, [](float x, float y) { return std::fabs(std::hypot(x - 1066, y - 389) - 17) - 1.5f; });
        canvas.paint({1046, 366, 40, 48}, Gold, [](float x, float y) { float a = std::hypot(x - 1066, y - 384) - 5; float b = std::max(std::fabs(x - 1066) - 2 - (y - 384) * .18f, std::fabs(y - 391) - 7); return std::min(a, b); });
        keyIcon(px, 389, 1.15f, Gold);
        canvas.text(200, 428, 22, Muted, T("No apagues la consola. Mantén B para cancelar."));
        host.present(canvas);
        return !host.cancelRequested();
    };
    screen = Screen::List;
    try { job(cb); }
    catch (const Cancelled&) { message(T("Cancelado"), {T("No se ha completado la operación.")}); }
    catch (const std::exception& e) { message(T("No se ha podido completar"), {e.what()}, true); }
    host.busy(false);
    try { refresh(); } catch (const std::exception& e) { message(T("Error al leer la tarjeta SD"), {e.what()}, true); }
    if (state == InstallState::Incomplete) msgLines.push_back(T("Vuelve a compilar antes de arrancar el juego."));
}

void App::build(bool scratch) {
    run(T("Compilando mods"), [&](const Progress& cb) {
        auto r = lib.build(cb, scratch);
        std::vector<std::string> l;
        if (!r.mods) l.push_back(T("No hay mods activados: el juego queda sin mods de esta app."));
        else l.push_back(fmt(T("Mods aplicados: %d. Archivos cambiados: %d. Nuevos: %d. Recursos HD: %d."), r.mods, r.replaced, r.added, r.hd));
        if (r.loose) l.push_back(fmt(T("Archivos instalados en atmosphere: %d."), r.loose));
        l.push_back(T("Sal de la app y arranca el juego de forma normal, sin mantener R."));
        if (!r.warnings.empty()) { l.push_back(""); l.push_back(fmt(T("Avisos (%d), guardados en log.txt:"), (int)r.warnings.size())); for (auto& w : r.warnings) l.push_back("• " + w); }
        message(r.warnings.empty() ? T("Listo") : T("Listo, con avisos"), l);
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

std::vector<App::MenuItem> App::menuItems() {
    if (settings) {
        int next = 0;
        const auto& all = languages();
        for (int i = 0; i < (int)all.size(); i++) if (language() == all[i].code) next = (i + 1) % all.size();
        std::string others;
        for (auto& l : all) if (language() != l.code) others += (others.empty() ? "" : ", ") + std::string(l.name);
        std::vector<MenuItem> v;
        v.push_back({"Idioma / Language: " + std::string(all[(next + all.size() - 1) % all.size()].name), "A: " + std::string(all[next].name), [this, next] {
            std::string c = languages()[next].code;
            setLanguage(c);
            try { writeFile(lib.paths.languageFile(), c.data(), c.size()); } catch (const std::exception& e) { message(T("No se ha podido completar"), {e.what()}, true); return; }
            refresh();
            screen = Screen::Menu;
        }});
        v.push_back({T("Actualizar la app"), fmt(T("Tienes la %s. Busca una nueva en GitHub"), APP_VERSION), [this] { updateApp(); }});
        v.push_back({lib.keepOriginals() ? T("Guardar los originales: Sí") : T("Guardar los originales: No"),
                     lib.keepOriginals() ? fmt(T("Ocupan %d MB. Permite aplicar mods sin abrir con R"), (int)((lib.keptSize() + (1 << 20) - 1) >> 20)) : T("Actívalo para aplicar mods y cambiar de perfil sin R"), [this] {
            run(T("Guardando los originales"), [&](const Progress& cb) {
                bool on = !lib.keepOriginals();
                lib.setKeepOriginals(on, cb);
                if (!on) message(T("Originales borrados"), {T("Para aplicar mods habrá que abrir la app con R sobre el icono de KINGDOM HEARTS.")});
                else if (lib.paths.game.empty()) message(T("Opción activada"), {T("Se guardarán la próxima vez que abras la app con R sobre el icono de KINGDOM HEARTS y pulses +.")});
                else message(T("Originales guardados"), {fmt(T("Ocupan %d MB: solo lo que usan los mods que tienes ahora."), (int)((lib.keptSize() + (1 << 20) - 1) >> 20)), T("Ya puedes aplicarlos y cambiar de perfil sin abrir con R."), T("Con un mod nuevo hará falta R una vez.")});
            });
            back = Screen::Menu;
        }});
        v.push_back({T("Copiar los paquetes a la SD"), fmt(T("Opcional: ocupa %s; sirve para abrir la app sin R"), sizeText((int64_t)lib.paths.g->megas << 20).c_str()), [this] {
            ask(T("¿Copiar los paquetes a la SD?"), fmt(T("Hacen falta unos %s libres y tarda varios minutos."), sizeText((int64_t)lib.paths.g->megas << 20).c_str()), [this] {
                run(T("Copiando el juego"), [&](const Progress& cb) { lib.extractBase(cb); message(T("Hecho"), {T("Ya puedes abrir la app también desde el álbum.")}); });
                back = Screen::Menu;
            });
            back = Screen::Menu;
        }});
        if (lib.canRevoke()) v.push_back({T("Quitar el permiso de lectura"), T("Deja /atmosphere/hbl.nsp como estaba"), [this] {
            ask(T("¿Quitar el permiso?"), T("El cargador de homebrew queda como antes. La app no podrá leer el juego hasta que se lo vuelvas a dar."), [this] {
                run(T("Quitando el permiso"), [&](const Progress&) { lib.revokeAccess(); message(T("Hecho"), {T("El cargador de homebrew vuelve a ser el original.")}); });
                back = Screen::Menu;
            }, true);
            back = Screen::Menu;
        }});
        else v.push_back({T("Comprobar la lectura del juego"), baseError.empty() ? T("Se lee de: ") + baseText : std::string(T("Ahora mismo no se puede leer")), [this] {
            if (!baseError.empty()) noGame(); else message(T("El juego se lee bien"), {T("Se lee de: ") + baseText});
            back = Screen::Menu;
        }});
        return v;
    }
    return {{T("Instalar mods en .zip"), T("Lee /switch/openkh-nx/install (.zip o .pcpatch de cada juego)"), [this] {
                run(T("Instalando mods"), [&](const Progress& cb) {
                    auto r = lib.installZips(cb);
                    if (r.empty()) r.push_back(T("No hay ningún .zip en /switch/openkh-nx/install"));
                    else r.push_back(T("Los mods nuevos aparecen desactivados al final de la lista."));
                    message(T("Instalar mods"), r);
                });
            }},
            {T("Extraer archivos del juego"), T("Solo para crear mods. Para usarlos no hace falta"), [this] { openFiles(); }},
            {T("Quitar todos los mods"), lib.hasPrevious() ? T("Vuelve al mod que tenías instalado a mano") : T("El juego queda como el original"), [this] {
                ask(T("¿Quitar todos los mods?"), T("Se borra lo compilado por esta app. Tus mods siguen en la SD y puedes volver a compilarlos."), [this] {
                    run(T("Restaurando"), [&](const Progress&) { lib.restore(); message(T("Hecho"), {T("Se han quitado los mods de esta app.")}); });
                }, true);
            }},
            {T("Compilar desde cero"), T("Vuelve a copiar el paquete original (más lento)"), [this] { if (baseError.empty()) build(true); else noGame(); }},
            {T("Borrar el mod seleccionado"), lib.mods.empty() ? T("No hay mods") : lib.mods[sel].title, [this] {
                if (lib.mods.empty()) return;
                ask(T("¿Borrar \"") + lib.mods[sel].title + "\"?", T("Se borra su carpeta de la SD. No se puede deshacer."), [this] {
                    std::string id = lib.mods[sel].id;
                    run(T("Borrando"), [&](const Progress&) { lib.removeMod(id); });
                }, true);
            }},
            {T("Volver a leer la carpeta de mods"), std::string("/switch/openkh-nx/mods/") + lib.paths.g->id, [this] { run(T("Leyendo"), [&](const Progress&) {}); }},
            {T("Ajustes"), T("Idioma, actualizaciones y lectura del juego"), [this] { settings = true; menuSel = 0; screen = Screen::Menu; }}};
}

bool App::frame(uint32_t b) {
    int before = sel;
    if (b) dirty = true;
    // Pestañas: Mods, Perfil, Descargar
    if ((b & (BtnZL | BtnZR)) && (screen == Screen::List || screen == Screen::Profiles || screen == Screen::Catalog)) {
        int t = screen == Screen::List ? 0 : screen == Screen::Profiles ? 1 : 2;
        t = (t + (b & BtnZR ? 1 : 2)) % 3;
        if (t == 0) screen = Screen::List; else if (t == 1) openProfiles(lib.profile); else openCatalog();
        b = 0;
    }
    if ((b & (BtnPadLeft | BtnPadRight)) && (screen == Screen::List || screen == Screen::Profiles || screen == Screen::Catalog)) {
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
            // Al activar pasa al final de los activos; al desactivar, al principio de los inactivos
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
        if (b & BtnMinus) { screen = Screen::Menu; menuSel = 0; settings = false; }
        if (b & BtnPlus) {
            if (!baseError.empty()) noGame();
            else if (state == InstallState::Foreign)
                ask(T("Ya hay un mod instalado a mano"), fmt(T("Tienes un %s propio en atmosphere. Lo guardaré en la carpeta previous de la app y pondré tus mods encima, sin perder el que ya usas."), lib.paths.g->first()), [this] { build(false); });
            else build(false);
        }
        if (b & BtnB) quit = true;
        break;
    case Screen::Menu: {
        step(menuSel, menuItems().size());
        if (b & BtnA) { auto go = menuItems()[menuSel].go; screen = Screen::List; go(); }
        else if ((b & BtnB) && settings) { settings = false; menuSel = (int)menuItems().size() - 1; }
        else if (b & (BtnB | BtnMinus)) screen = Screen::List;
        break;
    }
    case Screen::Confirm:
        if (b & (BtnLeft | BtnRight | BtnUp | BtnDown)) askOnYes = !askOnYes;
        if ((b & BtnA) && askOnYes) { screen = Screen::List; auto f = askYes; f(); }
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
            if (dir.empty()) { screen = Screen::List; game.reset(); nodes.clear(); break; }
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
        step(catSel, catalog.size() + 3);
        if (b & BtnA) {
            if (catSel == 0) {
                std::string t = host.keyboard(T("Repositorio de GitHub"), T("usuario/repositorio o usuario/repositorio@rama"));
                if (trim(t).empty()) break;
                std::string p = parseRepo(t);
                if (p.empty()) { message(T("No es un repositorio de GitHub"), {T("Escríbelo como usuario/repositorio, o usuario/repositorio@rama para una rama concreta.")}, true); back = Screen::Catalog; }
                else installRepo(p);
            } else if (catSel == 1) checkUpdates();
            else if (catSel == 2) {
                std::string t = host.keyboard(T("Catálogo de mods"), T("usuario/repositorio con downloadable-mods.json"));
                if (trim(t).empty()) break;
                bool ok = false;
                run(T("Leyendo el catálogo"), [&](const Progress& cb) {
                    cb(t, 0);
                    Github g(lib, [this](const std::string& h) { return host.connect(h); });
                    g.addCatalog(t);
                    ok = true;
                });
                if (ok) { catalog.clear(); openCatalog(); } else back = Screen::Catalog;
            } else installRepo(catalog[catSel - 3].repo);
        } else if (b & BtnY) { catalog.clear(); openCatalog(); }
        else if (b & BtnB) screen = Screen::List;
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
        if (b & (BtnB | BtnY)) screen = Screen::List;
        break;
    }
    }
    if (sel != before) selTime = host.seconds();
    if (b) animStart = host.seconds();
    // La imagen se carga al detenerse en un mod, para no frenar el desplazamiento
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
    if (dirty) { wake = 0; draw(); host.present(canvas); dirty = false; }
    return !quit;
}

// ---------------------------------------------------------------- dibujo

int App::chip(int x, int y, const std::string& s, Color fg, Color bg) {
    int w = canvas.measure(s, 20) + 24;
    canvas.rect({x, y, w, 32}, bg, 16);
    canvas.text(x + 12, y + 4, 20, fg, s);
    return w;
}
void App::hints(const std::vector<std::pair<std::string, std::string>>& h) {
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

// Vaivén de lo que no cabe: espera, avanza hasta el final, espera y vuelve a empezar
int App::slide(int extra, int speed) {
    const double now = host.seconds(), wait = 1.2, end = 2.0, go = (double)extra / speed;
    double t = std::max(0.0, now - animStart);
    t -= (int)(t / (wait + go + end)) * (wait + go + end);
    double next = t < wait ? wait - t : t < wait + go ? 0.03 : wait + go + end - t;
    if (wake <= 0 || now + next < wake) wake = now + next;
    return (int)(std::clamp((t - wait) / go, 0.0, 1.0) * extra);
}
// Texto de una línea: si no cabe, se desliza cuando está elegido y si no acaba en puntos suspensivos
void App::line(int x, int y, int size, Color c, const std::string& s, int maxW, bool selected) {
    int w = selected ? canvas.measure(s, size) : 0;
    if (w <= maxW) { canvas.textFit(x, y, size, c, s, maxW); return; }
    int off = slide(w - maxW, 70);
    canvas.clip({x, y - 6, maxW, size * 2});
    canvas.text(x - off, y, size, c, s);
    canvas.noClip();
}

void App::draw() {
    canvas.noClip();
    skin = screen == Screen::Profiles ? 1 : screen == Screen::Catalog ? 2 : screen == Screen::Files ? 3 : 0;
    backdrop();
    if (screen == Screen::Files) { drawFiles(); return; }
    if (screen == Screen::Catalog) { drawCatalog(); return; }
    if (screen == Screen::Profiles) { drawProfiles(); return; }
    header(0);
    drawList();
    drawDetails();
    if (screen == Screen::List) {
        std::vector<std::pair<std::string, std::string>> h;
        if (!lib.mods.empty()) {
            h.push_back({"A", lib.mods[sel].enabled ? T("Desactivar") : T("Activar")});
            if (lib.mods[sel].enabled) h.push_back({"L / R", T("Prioridad")});
            if (!optionalAssets().empty()) h.push_back({"Y", T("Opciones")});
            for (auto& c : clashes) if (c.winner == lib.mods[sel].id || c.loser == lib.mods[sel].id) { h.push_back({"X", T("Ver choques")}); break; }
        }
        h.push_back({"+", T("Aplicar")}); h.push_back({"−", T("Menú")}); h.push_back({"B", T("Salir")});
        hints(h);
        return;
    }
    canvas.rect({0, 0, 1280, 720}, {5, 7, 14, 190});
    if (screen == Screen::Menu) drawMenu();
    else if (screen == Screen::Confirm) drawConfirm();
    else if (screen == Screen::Message) drawMessage();
    else drawOptions();
}

void App::drawList() {
    int n = lib.mods.size();
    if (!n) {
        canvas.title(40, 160, 36, Gold, T("Aún no tienes mods"));
        int y = 222;
        for (auto& l : canvas.wrap(T("Ve a la pestaña Descargar (ZR) para bajar mods de GitHub, o copia un .zip a /switch/openkh-nx/install y pulsa − para instalarlo."), 22, ListW - 60)) { canvas.text(40, y, 22, Muted, l); y += 32; }
        return;
    }
    const bool here = screen == Screen::List;       // debajo de un cuadro no se mueve nada
    if (sel < top) top = sel;
    if (sel >= top + Rows) top = sel - Rows + 1;
    top = std::clamp(top, 0, std::max(0, n - Rows));
    for (int i = top; i < std::min(n, top + Rows); i++) {
        auto& m = lib.mods[i];
        int y = ListTop + (i - top) * RowH;
        Rect r{30, y, ListW - 20, RowH - 8};
        row(r, i == sel);
        // interruptor
        toggle(66, y + 20, m.enabled);
        bool bad = !m.error.empty() || !m.fits();
        int right = 30 + r.w - 20;
        if (m.enabled) { std::string k = fmt(T("%d.º"), i + 1); int w = canvas.measure(k, 22); canvas.text(right - w, y + 22, 22, i == sel ? Navy : Gold, k); right -= w + 14;
            for (auto& c : clashes) if (c.loser == m.id) { int q = canvas.measure(T("Choca"), 20); canvas.text(right - q, y + 24, 20, i == sel ? Navy : Bad, T("Choca")); right -= q + 14; break; } }
        else if (!m.notes().empty()) { int w = canvas.measure(bad ? "Error" : T("Aviso"), 20); canvas.text(right - w, y + 24, 20, i == sel ? Navy : bad ? Bad : Gold, bad ? "Error" : T("Aviso")); right -= w + 14; }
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
    if (lib.mods.empty()) {
        canvas.text(X, y, 22, Muted, T("Archivos del juego"));
        for (auto& l : canvas.wrap(baseError.empty() ? T("Se leen de: ") + baseText : baseError + T(". Pulsa + para ver cómo arreglarlo."), 22, W - 20)) { y += 32; canvas.text(X, y, 22, baseError.empty() ? Text : Bad, l); }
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
    canvas.title(X, y - 2, 32, Gold, m.title, W - 20);
    y += 42;
    if (!m.author.empty()) para(T("De ") + m.author, 20, Muted);
    y += 10;
    for (auto& c : clashes) {
        if (c.loser == m.id) { para(lib.titleOf(c.winner) + fmt(T(" le pisa %d archivo(s). Súbelo por encima si quieres que gane este."), (int)c.files.size()), 20, Bad); y += 6; }
        if (c.winner == m.id) { para(fmt(T("Gana en %d archivo(s) a "), (int)c.files.size()) + lib.titleOf(c.loser), 20, Good); y += 6; }
    }
    for (auto& s : m.notes()) { para(s, 20, m.error.empty() && m.fits() ? Gold : Bad); y += 6; }
    if (!m.repo.empty()) para("github.com/" + m.repo, 20, Muted);
    if (!m.assets.empty()) { para(fmt(T("Archivos en el mod: %d"), (int)m.assets.size()), 20, Muted); y += 6; }
    para(m.description, 21, Text);
    canvas.noClip();
    if (y - y0 != detailsH) { detailsH = y - y0; if (detailsH > view) wake = host.seconds(); }     // la altura se sabe al terminar
}

void App::drawMenu() {
    auto it = menuItems();
    const int step = it.size() > 7 ? 74 : 78, h = 24 + (int)it.size() * step, y0 = 326 - h / 2;
    panel({240, y0, 800, h});
    for (int i = 0; i < (int)it.size(); i++) {
        Rect r{260, y0 + 12 + i * step, 760, 72};
        if (i == menuSel) row(r, true);
        canvas.text(322, r.y + 7, 25, Text, it[i].title);
        line(322, r.y + 40, 20, i == menuSel ? Soft : Muted, it[i].text, 670, i == menuSel);
    }
    hints({{"A", T("Elegir")}, {"B", T("Volver")}});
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
    const char* names[2] = {T("Sí"), T("No")};
    skin = askDanger ? 1 : 0;
    for (int i = 0; i < 2; i++) {
        bool on = askOnYes == (i == 0);
        Rect r{i ? 660 : 360, y, 260, 52};
        row(r, on);
        canvas.text(r.x + (r.w - canvas.measure(names[i], 25)) / 2, r.y + 11, 25, on ? Text : Muted, names[i]);
    }
    hints({{T("Izq. / Der."), T("Cambiar")}, {"A", T("Elegir")}, {"B", T("No")}});
}
void App::drawMessage() {
    int n = std::min(MsgRows, (int)msgLines.size()), h = 176 + n * 36;
    Rect box{120, 340 - h / 2, 1040, h};
    if (msgBad) alertCard(box, msgTitle); else panel(box, msgTitle);
    int y = 340 - h / 2 + 28;
    y += 58;
    for (int i = scroll; i < scroll + n && i < (int)msgLines.size(); i++, y += 36) canvas.text(160, y, 24, Text, msgLines[i]);
    // Aceptar, dentro del cuadro y abajo a la derecha
    Rect ok{box.x + box.w - 236, box.y + box.h - 72, 206, 48};
    button(ok, msgBad ? 1 : 0);
    canvas.text(ok.x + (ok.w - canvas.measure(T("Aceptar"), 24)) / 2, ok.y + 10, 24, Text, T("Aceptar"));
    std::vector<std::pair<std::string, std::string>> k;
    if ((int)msgLines.size() > n) k.push_back({T("Arriba / Abajo"), fmt(T("Ver más (%d de %d)"), scroll + n, (int)msgLines.size())});
    hints(k);
}
void App::drawOptions() {
    auto o = optionalAssets();
    panel({160, 80, 960, 560}, T("Opciones de ") + lib.mods[sel].title);
    int vis = 8, first = std::clamp(optSel - vis / 2, 0, std::max(0, (int)o.size() - vis));
    for (int i = first; i < std::min((int)o.size(), first + vis); i++) {
        Rect r{180, 160 + (i - first) * 58, 920, 52};
        bool on = lib.optionalOn(lib.mods[sel], o[i]->name);
        if (i == optSel) row(r, true);
        toggle(200, r.y + 11, on);
        line(272, r.y + 11, 23, Text, o[i]->name, 800, i == optSel);
    }
    hints({{"A", T("Cambiar")}, {"B", T("Volver")}});
}

// ---------------------------------------------------------------- explorador del juego

static std::string sizeText(int64_t n) {
    if (n >= 1LL << 30) { std::string s = fmt("%.1f GB", n / 1073741824.0); if (language() == "es") s[s.find('.')] = ','; return s; }
    return n >= 1 << 20 ? fmt("%d MB", (int)(n >> 20)) : fmt("%d KB", (int)((n + 1023) >> 10));
}

void App::openFiles() {
    run(T("Leyendo el juego"), [&](const Progress& cb) { game = std::make_unique<GameFiles>(lib.paths, cb); });
    if (screen == Screen::Message) { game.reset(); return; }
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
        run(T("Extrayendo"), [&](const Progress& cb) {
            auto r = game->extract(what, withHd, cb);
            std::vector<std::string> l{fmt(T("Escritos: %d. Ya estaban: %d. Texturas y recursos HD: %d."), r.files, r.skipped, r.hd),
                                       fmt(T("Están en /switch/openkh-nx/extracted/%s (carpetas original y remastered)."), lib.paths.g->id)};
            for (auto& w : r.warnings) l.push_back("• " + w);
            message(r.warnings.empty() ? T("Extracción terminada") : T("Extracción terminada, con avisos"), l);
        });
        if (screen == Screen::List) screen = Screen::Files;
        back = Screen::Files;
    };
    if (n.count < 200) { go(); return; }
    ask(T("¿Extraer ") + (what.empty() ? std::string(T("todo el juego")) : what.substr(0, what.size() - n.isDir - (n.isAll ? 1 : 0))) + "?",
        fmt(T("Son %d archivos, %s"), n.count, sizeText(n.size).c_str()) + (withHd ? T(", más sus texturas HD (con el juego entero son muchos GB).") : T(", sin texturas HD.")) +
        T(" Puede tardar bastante. Si cancelas, la próxima vez sigue por donde iba."), go);
    back = Screen::Files;
}

void App::drawFiles() {
    canvas.title(40, 24, 38, Text, T("Archivos del juego"));
    line(40 + canvas.measureTitle(T("Archivos del juego"), 38) + 20, 35, 22, Muted, "/" + dir, 560, true);
    std::string s = withHd ? T("Con texturas HD") : T("Sin texturas HD");
    chip(1240 - canvas.measure(s, 20) - 24, 32, s, Dark, withHd ? Gold : Muted);
    lightLine(0, 88, 1280);
    panel({16, 94, 1244, 562});
    const int vis = 11, h = 50, n = nodes.size();
    int first = std::clamp(fileSel - vis / 2, 0, std::max(0, n - vis));
    for (int i = first; i < std::min(n, first + vis); i++) {
        auto& e = nodes[i];
        Rect r{30, 100 + (i - first) * h, 1200, h - 4};
        if (i == fileSel) row(r, true);
        std::string info = e.isDir || e.isAll ? fmt(T("%d archivos · "), e.count) + sizeText(e.size) : sizeText(e.size);
        int w = canvas.measure(info, 20);
        canvas.text(1200 - w, r.y + 11, 20, i == fileSel ? Soft : Muted, info);
        std::string t = e.isAll ? (dir.empty() ? T("Todo el juego") : T("Toda esta carpeta")) : e.isDir ? e.name + "/" : e.name;
        line(74, r.y + 9, 23, e.isAll && i != fileSel ? Gold : Text, t, 1090 - w, i == fileSel);
    }
    if (n > vis) {
        scrollbar(1242, 100, vis * h - 4, first, vis, n);
    }
    std::vector<std::pair<std::string, std::string>> k;
    if (n && nodes[fileSel].isDir) k.push_back({"A", T("Abrir")});
    k.push_back({"X", T("Extraer")}); k.push_back({"Y", withHd ? T("Quitar HD") : T("Incluir HD")});
    k.push_back({"L / R", T("Saltar 10")}); k.push_back({"B", dir.empty() ? T("Volver") : T("Subir")});
    hints(k);
}

// ---------------------------------------------------------------- GitHub

void App::openCatalog() {
    if (catalog.empty()) {
        std::vector<std::string> w;
        run(T("Leyendo los catálogos"), [&](const Progress& cb) {
            Github g(lib, [this](const std::string& h) { return host.connect(h); });
            catalog = g.catalog(cb);
            w = g.warnings;
        });
        // Aunque falle el catálogo se puede escribir un repositorio a mano
        if (screen == Screen::List && !w.empty()) message(T("Algún catálogo no se ha podido leer"), w);
    }
    catSel = std::min(catSel, (int)catalog.size() + 2);
    if (screen == Screen::Message) back = Screen::Catalog; else screen = Screen::Catalog;
}

void App::installRepo(const std::string& repo) {
    run(T("Descargando de GitHub"), [&](const Progress& cb) {
        Github g(lib, [this](const std::string& h) { return host.connect(h); });
        const Game* of = g.install(repo, cb);
        std::vector<std::string> l;
        if (of != lib.paths.g) l.push_back(fmt(T("Es un mod de %s. Cambia de juego con la cruceta (izquierda o derecha) para activarlo."), of->title));
        for (auto& m : lib.mods) if (toLower(m.repo) == toLower(repo)) {
            l.push_back(m.title);
            l.push_back(m.enabled ? T("Ya estaba activado: pulsa + en la lista para aplicar la versión nueva.") : T("Actívalo en la lista con A y pulsa + para aplicarlo."));
            for (auto& n : m.notes()) l.push_back("• " + n);
        }
        if (!g.summary.empty()) l.push_back(g.summary);
        for (auto& w : g.warnings) l.push_back(T("Se ha bajado entero porque no se han podido bajar solo los cambios: ") + w);
        for (auto& c : catalog) if (toLower(c.repo) == toLower(repo)) { c.installed = true; c.update = false; }
        message(g.summary.empty() ? T("Mod instalado") : T("Mod actualizado"), l);
    });
    back = Screen::Catalog;
    if (screen == Screen::List) screen = Screen::Catalog;
}

void App::checkUpdates() {
    run(T("Buscando actualizaciones"), [&](const Progress& cb) {
        Github g(lib, [this](const std::string& h) { return host.connect(h); });
        auto u = g.updates(cb);
        std::vector<std::string> l;
        for (auto& r : u) {
            bool listed = false;
            for (auto& c : catalog) if (toLower(c.repo) == toLower(r)) listed = c.update = c.installed = true;
            if (!listed) { CatalogMod c; c.repo = c.title = r; for (auto& m : lib.mods) if (m.repo == r) { c.title = m.title; c.author = m.author; } c.installed = c.update = true; catalog.insert(catalog.begin(), c); }
            l.push_back("• " + r);
        }
        l.insert(l.begin(), u.empty() ? T("Todos los mods de GitHub están al día.") : T("Tienen versión nueva. Elígelos en la lista y pulsa A para actualizarlos:"));
        for (auto& w : g.warnings) l.push_back("• " + w);
        message(T("Actualizaciones"), l);
    });
    back = Screen::Catalog;
}

void App::drawCatalog() {
    header(2);
    const int vis = Rows, h = RowH, n = catalog.size() + 3;
    int first = std::clamp(catSel - vis / 2, 0, std::max(0, n - vis));
    for (int i = first; i < std::min(n, first + vis); i++) {
        Rect r{30, ListTop + (i - first) * h, 1200, h - 8};
        row(r, i == catSel);
        std::string t, d; int right = 1196;
        if (i == 0) { t = T("Escribir usuario/repositorio"); d = T("Para instalar cualquier mod público de GitHub. Admite usuario/repositorio@rama"); }
        else if (i == 1) { t = T("Buscar actualizaciones"); d = T("De los mods que instalaste desde GitHub"); }
        else if (i == 2) { t = T("Añadir un catálogo"); d = catalog.empty() ? T("Aún no tienes ninguno. Los mods de tu lista aparecerán aquí") : T("Otra lista de mods publicada en GitHub"); }
        else {
            auto& c = catalog[i - 3];
            t = c.title;
            d = c.repo + (c.description.empty() ? "" : " · " + c.description);
            for (auto& ch : d) if (ch == '\n') ch = ' ';
            std::string s = c.update ? T("Versión nueva") : c.installed ? T("Instalado") : c.scripts ? T("Lleva scripts de PC") : "";
            if (!s.empty()) { int w = canvas.measure(s, 20); canvas.text(right - w, r.y + 11, 20, i == catSel ? Text : c.installed && !c.update ? Good : Gold, s); right -= w + 16; }
        }
        if (i > 2 && i != catSel) giftIcon(r.x + 40, r.y + r.h / 2 + 1);
        const int L = i > 2 ? 100 : 78;
        line(L, r.y + 8, 25, i < 3 && i != catSel ? Gold : Text, t, right - L, i == catSel);
        line(L, r.y + 40, 20, i == catSel ? Soft : Muted, d, 1194 - L, i == catSel);
    }
    if (n > vis) {
        scrollbar(1242, ListTop, vis * h - 8, first, vis, n);
    }
    bool mod = catSel > 2;
    hints({{"A", mod ? (catalog[catSel - 3].update ? T("Actualizar") : catalog[catSel - 3].installed ? T("Volver a bajar") : T("Descargar")) : T("Elegir")}, {"Y", T("Recargar")}, {"B", T("Volver")}});
}

// ---------------------------------------------------------------- pestañas y perfiles

void App::header(int tab) {

    canvas.image(logo, 14, 7);
    canvas.title(100, 24, 38, Text, "OpenKH-NX");
    std::string s; Color bg = Good;
    if (!baseError.empty()) { s = T("Para aplicar, abre con R"); bg = Gold; }
    else if (state == InstallState::Incomplete) { s = T("Compilación incompleta"); bg = Bad; }
    else if (!upToDate) { s = T("Cambios sin aplicar"); bg = Gold; }
    else if (state == InstallState::Foreign) { s = T("Mod instalado a mano"); bg = Muted; }
    else if (!lib.enabledCount()) { s = T("Juego original"); bg = Muted; }
    else s = T("Mods aplicados");
    int right = 1240 - canvas.measure(s, 20) - 24;
    chip(right, 32, s, Dark, bg);
    int x = 100 + canvas.measureTitle("OpenKH-NX", 38) + 26;
    auto key = [&](const char* k) { canvas.frame({x, 33, 40, 28}, Muted, 8, 2); canvas.text(x + (40 - canvas.measure(k, 18)) / 2, 36, 18, Muted, k); x += 52; };
    key("ZL");
    const std::string profile = T(lib.profile.c_str());       // el de serie, "Principal", se traduce al mostrarlo
    std::string names[3] = {"Mods", T("Perfil: ") + profile, T("Descargar")};
    int room = right - 24 - 52 - x - canvas.measure(names[0], 23) - canvas.measure(names[2], 23) - 5 * 28 - 70;
    if (canvas.measure(names[1], 23) > room) names[1] = T("Perfil");      // no cabe con el nombre
    for (int i = 0; i < 3; i++) {
        int w = i == 1 ? std::min(canvas.measure(names[1], 23), room) : canvas.measure(names[i], 23);
        if (i == tab) {
            x += 16;
            Rect p{x, 24, w + 64, 44};
            button(p, i);
            canvas.textFit(p.x + (p.w - w) / 2, 32, 23, Text, names[i], w + 2);
            x += p.w + 12;
            continue;
        }
        canvas.textFit(x + 14, 32, 23, Muted, names[i], w);
        x += w + 28;
    }
    x += 12;
    key("ZR");
    lightLine(0, 88, 1280);
    gameBar();
}

// Los juegos, en el orden de la colección. Siempre a la vista: se cambia con la cruceta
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
    }
}

void App::openProfiles(const std::string& select) {
    profs = lib.profiles();
    profSel = std::clamp(profSel, 0, std::max(0, (int)profs.size() - 1));
    for (int i = 0; i < (int)profs.size(); i++) if (profs[i].name == select) profSel = i;
    screen = Screen::Profiles;
    dirty = true;
}

void App::profileInput(uint32_t b) {
    if (b & BtnB) { screen = Screen::List; return; }
    if (profs.empty()) return;
    std::string cur = profs[profSel].name;
    bool active = profs[profSel].active;
    try {
        if (b & BtnA) {
            if (active) { screen = Screen::List; return; }
            lib.useProfile(cur);
            refresh();
            openProfiles(cur);
            if (!upToDate && baseError.empty()) {
                ask(T("Perfil ") + cur + T(" activado"), lib.enabledCount() ? T("¿Quieres aplicar ahora sus mods al juego?") : T("Este perfil no lleva mods. ¿Quieres dejar el juego sin mods ahora?"), [this] {
                    build(false);
                    back = Screen::Profiles;
                });
                back = Screen::Profiles;
            }
        } else if (b & (BtnX | BtnY)) {
            bool copy = b & BtnY;
            std::string t = host.keyboard(copy ? T("Copiar el perfil ") + cur : T("Perfil nuevo"), T("Nombre del perfil"));
            if (trim(t).empty()) return;
            openProfiles(lib.createProfile(t, copy ? cur : ""));
        } else if (b & BtnR) {
            std::string t = host.keyboard(T("Cambiar el nombre de ") + cur, T("Nombre del perfil"));
            if (trim(t).empty()) return;
            openProfiles(lib.renameProfile(cur, t));
        } else if (b & BtnMinus) {
            if (active) { message(T("No se puede borrar"), {T("Es el perfil activo. Cambia antes a otro.")}); back = Screen::Profiles; return; }
            ask(T("¿Borrar el perfil ") + cur + "?", T("Los mods no se borran de la SD."), [this, cur] { lib.deleteProfile(cur); openProfiles(lib.profile); }, true);
            back = Screen::Profiles;
        }
    } catch (const std::exception& e) { message(T("No se ha podido completar"), {e.what()}, true); back = Screen::Profiles; }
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
        if (p.active) { int w = canvas.measure(T("Activo"), 20); canvas.text(right - w, r.y + 11, 20, i == profSel ? Text : Good, T("Activo")); right -= w + 16; }
        if (i != profSel) peopleIcon(r.x + 42, r.y + r.h / 2);
        line(100, r.y + 8, 25, Text, T(p.name.c_str()), right - 100, i == profSel);
        std::string d = p.mods.empty() ? T("Sin mods") : fmt("%d mods: ", (int)p.mods.size());
        if (p.mods.size() == 1) d = "1 mod: ";
        for (size_t k = 0; k < p.mods.size(); k++) d += (k ? ", " : "") + p.mods[k];
        int x = 100;
        if (p.missing) x += canvas.text(x, r.y + 40, 20, Gold, fmt(T("Faltan %d en la SD"), p.missing)) + 16;
        line(x, r.y + 40, 20, i == profSel ? Soft : Muted, d, 1194 - x, i == profSel);
    }
    if (n > vis) {
        scrollbar(1242, ListTop, vis * h - 8, first, vis, n);
    }
    bool act = n && profs[profSel].active;
    std::vector<std::pair<std::string, std::string>> k{{"A", act ? T("Ver sus mods") : T("Usar")}, {"X", T("Nuevo")}, {"Y", T("Copiar")}, {"R", T("Cambiar nombre")}};
    if (!act) k.push_back({"−", T("Borrar")});
    k.push_back({"B", T("Volver")});
    hints(k);
}

// ---------------------------------------------------------------- choques

void App::changed() {
    upToDate = lib.upToDate();
    clashes = lib.conflicts();
}

void App::showClashes() {
    if (lib.mods.empty()) return;
    const std::string& id = lib.mods[sel].id;
    std::vector<std::string> l;
    for (auto& c : clashes) {
        if (c.winner != id && c.loser != id) continue;
        if (!l.empty()) l.push_back("");
        l.push_back(T("Gana ") + lib.titleOf(c.winner) + T(" y pierde ") + lib.titleOf(c.loser) + ":");
        for (auto& f : c.files) l.push_back("• " + f);
    }
    if (l.empty()) return;
    l.push_back("");
    l.push_back(T("Para cambiar quién gana, mueve los mods con L y R."));
    message(T("Choques de ") + lib.mods[sel].title, l);
}
