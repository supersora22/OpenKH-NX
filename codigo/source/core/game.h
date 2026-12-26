#pragma once
// Juegos de la colección que sabe manejar la app.
#include <cstdint>
#include <string>
#include <vector>

struct Game {
    const char* id;                         // como en mod.yml: "bbs", "kh1", "kh2"
    const char* title;
    uint8_t index;                          // programa dentro de la colección
    int megas;                              // lo que ocupan sus paquetes
    std::vector<const char*> packages;      // el primero manda sobre los demás, y es el que se regenera
    const char* first() const { return packages[0]; }
    uint64_t program() const { return 0x010090C022978000 + index; }
    std::string folder() const { return "010090C02297800" + std::to_string(index); }
};

const std::vector<Game>& games();
const Game* findGame(const std::string& id);        // nullptr si la app no lo maneja
