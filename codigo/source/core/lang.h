#pragma once
#include <string>
#include <vector>

// Idioma de la app. Los textos estan en español en el codigo, dentro de T(), y cada idioma es una tabla en source/idiomas.
struct Language { const char* code; const char* name; };
const std::vector<Language>& languages();
const std::string& language();
void setLanguage(const std::string& code);      // si no se conoce, no cambia nada
// Traduccion de `es`. Si no la hay, devuelve el mismo texto (y el mismo puntero).
const char* T(const char* es) __attribute__((format_arg(1)));
