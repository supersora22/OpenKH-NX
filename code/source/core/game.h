#pragma once
// Games of the collection the app can handle.
#include <cstdint>
#include <string>
#include <vector>

struct Game {
    const char* id;                         // as in mod.yml: "bbs", "kh1", "kh2"
    const char* title;
    uint8_t index;                          // program inside the collection
    int megas;                              // how much its packages take
    std::vector<const char*> packages;      // the first one overrides the others, and is the one that is rebuilt
    const char* first() const { return packages[0]; }
    uint64_t program() const { return 0x010090C022978000 + index; }
    std::string folder() const { return "010090C02297800" + std::to_string(index); }
};

const std::vector<Game>& games();
const Game* findGame(const std::string& id);        // nullptr if the app doesn't handle it
