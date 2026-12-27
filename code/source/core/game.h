#pragma once
// Games of the collection the app can handle.
#include <cstdint>
#include <string>
#include <vector>

// The version for Switch 2 with kaiHEN. There the app can't read the games: a module that each game loads (module-nx2) leaves on the
// card the originals the app asks for, and gives the game the files the app builds. It is a compile-time matter, but a variable
// lets the desktop version test both.
extern bool nx2;
static const char* const Nx2Folder = "0400b08022a58000";        // kaiHEN uses one folder for the whole collection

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
