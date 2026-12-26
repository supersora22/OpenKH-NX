#include "lang.h"
#include <cstring>
#include <unordered_map>

namespace {
struct Entry { const char* es; const char* to; };
const Entry En[] = {
#include "../idiomas/en.inc"
};
std::string current = "es";
std::unordered_map<std::string, const char*> table;
}

// Para añadir un idioma: su tabla arriba, una linea aqui y otra en setLanguage
const std::vector<Language>& languages() { static const std::vector<Language> l{{"es", "Español"}, {"en", "English"}}; return l; }
const std::string& language() { return current; }
void setLanguage(const std::string& c) {
    if (c == "es") table.clear();
    else if (c == "en") { table.clear(); for (auto& e : En) table.emplace(e.es, e.to); }
    else return;
    current = c;
}
const char* T(const char* es) {
    if (table.empty()) return es;
    auto it = table.find(es);
    return it == table.end() ? es : it->second;
}
