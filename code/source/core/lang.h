#pragma once
#include <string>
#include <vector>

// Language of the app. The texts are in English in the code, inside T(), and every other language is a table in source/languages.
struct Language { const char* code; const char* name; };
const std::vector<Language>& languages();
const std::string& language();
void setLanguage(const std::string& code);      // if it isn't known, nothing changes
// Translation of `en`. If there is none, returns the same text (and the same pointer).
const char* T(const char* en) __attribute__((format_arg(1)));
