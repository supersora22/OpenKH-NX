#include "lang.h"
#include <cstring>
#include <unordered_map>

namespace {
struct Entry { const char* en; const char* to; };
const Entry Es[] = {
#include "../languages/es.inc"
};
std::string current = "en";
std::unordered_map<std::string, const char*> table;
}

// To add a language: its table above, a line here and another in setLanguage
const std::vector<Language>& languages() { static const std::vector<Language> l{{"es", "Español"}, {"en", "English"}}; return l; }
const std::string& language() { return current; }
void setLanguage(const std::string& c) {
    if (c == "en") table.clear();
    else if (c == "es") { table.clear(); for (auto& e : Es) table.emplace(e.en, e.to); }
    else return;
    current = c;
}
const char* T(const char* en) {
    if (table.empty()) return en;
    auto it = table.find(en);
    return it == table.end() ? en : it->second;
}
