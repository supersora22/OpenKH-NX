#pragma once
// Actualizacion de la propia app desde las Releases de su repositorio.
#include "builder.h"
#include "net.h"

struct AppRelease { std::string version; Bytes nro; };
AppRelease fetchApp(const Connector& net, const Progress& cb);     // baja la ultima version publicada y la comprueba
std::string nroVersion(const Bytes& nro);                          // lanza Error si no es un .nro completo de esta app
bool newerVersion(const std::string& a, const std::string& b);     // a es posterior a b
