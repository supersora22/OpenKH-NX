#pragma once
// Asset list (models and animations) of KH1's .ard files. Based on OpenKh.Kh1/Ard.cs.
#include "util.h"
#include <map>

// Changes the names of the given slots in place. Throws Error if it isn't an .ard or they don't fit.
void patchArdNames(Bytes& ard, const std::map<int, std::string>& names);
// "number: name", one per line (simple YAML)
std::map<int, std::string> readIndexedNames(const Bytes& yml);
