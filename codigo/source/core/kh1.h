#pragma once
// Lista de recursos (modelos y animaciones) de los .ard de KH1. Basado en OpenKh.Kh1/Ard.cs.
#include "util.h"
#include <map>

// Cambia en su sitio los nombres de los huecos indicados. Lanza Error si no es un .ard o no caben.
void patchArdNames(Bytes& ard, const std::map<int, std::string>& names);
// "numero: nombre", una por línea (YAML sencillo)
std::map<int, std::string> readIndexedNames(const Bytes& yml);
